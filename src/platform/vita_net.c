#include <psp2/kernel/threadmgr.h>
#include "platform/vita_net.h"
#include "platform/img_opt.h"
#include "platform/dxt_cache.h"
#include "platform/async_tex.h"
#include "platform/vita_sys.h"
#include <psp2/sysmodule.h>
#include <psp2/kernel/rng.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/io/fcntl.h>
#include <bearssl.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static bool s_net_inited = false;
static uint8_t *s_net_mem = NULL;
static SceUID s_net_mtx = -1;
static SceUID s_bake_mtx = -1;
static char s_last_err[192] = "";
static void net_lock(void) { if (s_net_mtx >= 0) sceKernelLockMutex(s_net_mtx, 1, NULL); }
static void net_unlock(void) { if (s_net_mtx >= 0) sceKernelUnlockMutex(s_net_mtx, 1); }
static void bake_lock(void) { if (s_bake_mtx >= 0) sceKernelLockMutex(s_bake_mtx, 1, NULL); }
static void bake_unlock(void) { if (s_bake_mtx >= 0) sceKernelUnlockMutex(s_bake_mtx, 1); }
typedef struct {
    char host[128];
    SceNetInAddr addr;
    bool valid;
} DnsCacheEntry;
static DnsCacheEntry s_dns_cache[8];
static int s_dns_next = 0;
void net_clear_last_error(void) {
    s_last_err[0] = '\0';
}
const char *net_get_last_error(void) {
    return s_last_err;
}
void net_init(void) {
    if (s_net_inited) return;
    s_net_inited = true;
    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    SceNetInitParam net_param;
    size_t mem_sz = 1 * 1024 * 1024;
    s_net_mem = (uint8_t *)malloc(mem_sz);
    if (s_net_mem) {
        net_param.memory = s_net_mem;
        net_param.size = (int)mem_sz;
        net_param.flags = 0;
        sceNetInit(&net_param);
    }
    sceNetCtlInit();
    if (s_net_mtx < 0) s_net_mtx = sceKernelCreateMutex("mf_net_mtx", 0, 0, NULL);
    if (s_bake_mtx < 0) s_bake_mtx = sceKernelCreateMutex("mf_bake_mtx", 0, 0, NULL);
    memset(s_dns_cache, 0, sizeof(s_dns_cache));
    s_dns_next = 0;
}
void net_shutdown(void) {
    if (!s_net_inited) return;
    sceNetCtlTerm();
    sceNetTerm();
    if (s_net_mtx >= 0) { sceKernelDeleteMutex(s_net_mtx); s_net_mtx = -1; }
    if (s_bake_mtx >= 0) { sceKernelDeleteMutex(s_bake_mtx); s_bake_mtx = -1; }
    free(s_net_mem);
    s_net_mem = NULL;
    s_net_inited = false;
}
bool net_is_wifi_enabled(void) {
    if (!s_net_inited) net_init();
    int state = 0;
    if (sceNetCtlInetGetState(&state) < 0) return false;
    return state == 3;
}
typedef struct {
    const br_x509_class *vtable;
    br_x509_decoder_context dc;
    int cert_idx;
    bool has_pkey;
    br_x509_pkey pkey;
} NoAnchorX509;
static void na_start_chain(const br_x509_class **ctx, const char *server_name) {
    (void)server_name;
    NoAnchorX509 *xc = (NoAnchorX509 *)ctx;
    xc->cert_idx = 0;
    xc->has_pkey = false;
    memset(&xc->pkey, 0, sizeof(xc->pkey));
}
static void na_start_cert(const br_x509_class **ctx, uint32_t length) {
    (void)length;
    NoAnchorX509 *xc = (NoAnchorX509 *)ctx;
    if (xc->cert_idx == 0) {
        br_x509_decoder_init(&xc->dc, NULL, NULL);
    }
}
static void na_append(const br_x509_class **ctx, const unsigned char *buf, size_t len) {
    NoAnchorX509 *xc = (NoAnchorX509 *)ctx;
    if (xc->cert_idx == 0) {
        br_x509_decoder_push(&xc->dc, buf, len);
    }
}
static void na_end_cert(const br_x509_class **ctx) {
    NoAnchorX509 *xc = (NoAnchorX509 *)ctx;
    if (xc->cert_idx == 0) {
        br_x509_pkey *pk = br_x509_decoder_get_pkey(&xc->dc);
        if (pk) {
            xc->pkey = *pk;
            xc->has_pkey = true;
        }
    }
    xc->cert_idx++;
}
static unsigned na_end_chain(const br_x509_class **ctx) {
    NoAnchorX509 *xc = (NoAnchorX509 *)ctx;
    return xc->has_pkey ? 0 : BR_ERR_X509_EMPTY_CHAIN;
}
static const br_x509_pkey *na_get_pkey(const br_x509_class *const *ctx, unsigned *usages) {
    const NoAnchorX509 *xc = (const NoAnchorX509 *)ctx;
    if (!xc->has_pkey) return NULL;
    if (usages) *usages = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN;
    return &xc->pkey;
}
static const br_x509_class s_na_x509_vtable = {
    sizeof(NoAnchorX509),
    na_start_chain,
    na_start_cert,
    na_append,
    na_end_cert,
    na_end_chain,
    na_get_pkey
};
typedef struct {
    int sock;
    bool use_tls;
    br_ssl_client_context sc;
    NoAnchorX509 xc;
    unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
    br_sslio_context ioc;
    uint8_t rbuf[4096];
    size_t rpos;
    size_t rlen;
} HttpConn;
static int sock_read_cb(void *ctx, unsigned char *buf, size_t len) {
    int sock = *(int *)ctx;
    for (;;) {
        int r = sceNetRecv(sock, buf, (unsigned int)len, 0);
        if (r > 0) return r;
        if (r == 0) return -1;
        return -1;
    }
}
static int sock_write_cb(void *ctx, const unsigned char *buf, size_t len) {
    int sock = *(int *)ctx;
    for (;;) {
        int w = sceNetSend(sock, buf, (unsigned int)len, 0);
        if (w > 0) return w;
        return -1;
    }
}
static bool resolve_host_ipv4(const char *host, SceNetInAddr *out_addr) {
    if (!host || !host[0] || !out_addr) return false;
    if (sceNetInetPton(SCE_NET_AF_INET, host, out_addr) == 1) {
        return true;
    }
    net_lock();
    for (int i = 0; i < 8; i++) {
        if (s_dns_cache[i].valid && strcmp(s_dns_cache[i].host, host) == 0) {
            *out_addr = s_dns_cache[i].addr;
            net_unlock();
            return true;
        }
    }
    net_unlock();
    int rid = sceNetResolverCreate("mf_dns", NULL, 0);
    if (rid < 0) {
        snprintf(s_last_err, sizeof(s_last_err), "dns_create=0x%08X", (unsigned int)rid);
        return false;
    }
    int r = sceNetResolverStartNtoa(rid, host, out_addr, 0, 0, 0);
    sceNetResolverDestroy(rid);
    if (r < 0) {
        snprintf(s_last_err, sizeof(s_last_err), "dns_%s=0x%08X", host, (unsigned int)r);
        return false;
    }
    net_lock();
    DnsCacheEntry *e = &s_dns_cache[s_dns_next];
    s_dns_next = (s_dns_next + 1) % 8;
    snprintf(e->host, sizeof(e->host), "%s", host);
    e->addr = *out_addr;
    e->valid = true;
    net_unlock();
    return true;
}
static HttpConn *http_conn_open(const char *host, unsigned short port, bool use_tls) {
    SceNetInAddr addr;
    if (!resolve_host_ipv4(host, &addr)) return NULL;
    int sock = sceNetSocket("mf_http", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    if (sock < 0) {
        snprintf(s_last_err, sizeof(s_last_err), "sock=0x%08X", (unsigned int)sock);
        return NULL;
    }
    int snd_to = 10 * 1000 * 1000;
    int rcv_to = 8 * 1000 * 1000;
    sceNetSetsockopt(sock, SCE_NET_SOL_SOCKET, SCE_NET_SO_SNDTIMEO, &snd_to, sizeof(snd_to));
    sceNetSetsockopt(sock, SCE_NET_SOL_SOCKET, SCE_NET_SO_RCVTIMEO, &rcv_to, sizeof(rcv_to));
    SceNetSockaddrIn sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_len = sizeof(sin);
    sin.sin_family = SCE_NET_AF_INET;
    sin.sin_port = sceNetHtons(port);
    sin.sin_addr = addr;
    int cr = sceNetConnect(sock, (const SceNetSockaddr *)&sin, sizeof(sin));
    if (cr < 0) {
        snprintf(s_last_err, sizeof(s_last_err), "connect=0x%08X", (unsigned int)cr);
        sceNetSocketClose(sock);
        return NULL;
    }
    HttpConn *c = (HttpConn *)calloc(1, sizeof(HttpConn));
    if (!c) {
        sceNetSocketClose(sock);
        return NULL;
    }
    c->sock = sock;
    c->use_tls = use_tls;
    if (use_tls) {
        br_x509_minimal_context tmp_xc;
        br_ssl_client_init_full(&c->sc, &tmp_xc, NULL, 0);
        c->xc.vtable = &s_na_x509_vtable;
        br_ssl_engine_set_x509(&c->sc.eng, &c->xc.vtable);
        unsigned char seed[32];
        if (sceKernelGetRandomNumber(seed, sizeof(seed)) < 0) {
            uint64_t t = sys_get_time_ms();
            for (size_t i = 0; i < sizeof(seed); i++) {
                seed[i] = (unsigned char)((t >> ((i % 8) * 8)) ^ (i * 0x5AU + 0xA5U));
            }
        }
        br_ssl_engine_inject_entropy(&c->sc.eng, seed, sizeof(seed));
        br_ssl_engine_set_buffer(&c->sc.eng, c->iobuf, sizeof(c->iobuf), 1);
        br_ssl_client_reset(&c->sc, host, 0);
        br_sslio_init(&c->ioc, &c->sc.eng, sock_read_cb, &c->sock, sock_write_cb, &c->sock);
    }
    return c;
}
static void http_conn_close(HttpConn *c) {
    if (!c) return;
    if (c->sock >= 0) {
        sceNetSocketClose(c->sock);
        c->sock = -1;
    }
    free(c);
}

#define KA_POOL_SIZE 6
#define KA_IDLE_MAX_MS 25000ULL
typedef struct {
    HttpConn *conn;
    char host[128];
    unsigned short port;
    bool use_tls;
    uint64_t last_used_ms;
    bool valid;
} KaSlot;
static KaSlot s_ka_pool[KA_POOL_SIZE];

static HttpConn *ka_take(const char *host, unsigned short port, bool use_tls) {
    uint64_t now = sys_get_time_ms();
    net_lock();
    for (int i = 0; i < KA_POOL_SIZE; i++) {
        if (!s_ka_pool[i].valid) continue;
        if (now - s_ka_pool[i].last_used_ms > KA_IDLE_MAX_MS) {
            HttpConn *stale = s_ka_pool[i].conn;
            memset(&s_ka_pool[i], 0, sizeof(KaSlot));
            net_unlock();
            http_conn_close(stale);
            net_lock();
            continue;
        }
        if (s_ka_pool[i].port == port &&
            s_ka_pool[i].use_tls == use_tls &&
            strcmp(s_ka_pool[i].host, host) == 0) {
            HttpConn *c = s_ka_pool[i].conn;
            memset(&s_ka_pool[i], 0, sizeof(KaSlot));
            c->rpos = 0;
            c->rlen = 0;
            net_unlock();
            return c;
        }
    }
    net_unlock();
    return NULL;
}

static void ka_put(HttpConn *c, const char *host, unsigned short port, bool use_tls) {
    if (!c || c->sock < 0) {
        http_conn_close(c);
        return;
    }
    net_lock();
    int slot = -1;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < KA_POOL_SIZE; i++) {
        if (!s_ka_pool[i].valid) { slot = i; break; }
        if (s_ka_pool[i].last_used_ms < oldest) {
            oldest = s_ka_pool[i].last_used_ms;
            slot = i;
        }
    }
    HttpConn *evict = NULL;
    if (s_ka_pool[slot].valid) {
        evict = s_ka_pool[slot].conn;
    }
    s_ka_pool[slot].conn = c;
    snprintf(s_ka_pool[slot].host, sizeof(s_ka_pool[slot].host), "%s", host);
    s_ka_pool[slot].port = port;
    s_ka_pool[slot].use_tls = use_tls;
    s_ka_pool[slot].last_used_ms = sys_get_time_ms();
    s_ka_pool[slot].valid = true;
    net_unlock();
    if (evict) http_conn_close(evict);
}
static bool http_conn_write_all(HttpConn *c, const void *buf, size_t len) {
    if (c->use_tls) {
        if (br_sslio_write_all(&c->ioc, buf, len) < 0 || br_sslio_flush(&c->ioc) < 0) {
            int err = br_ssl_engine_last_error(&c->sc.eng);
            snprintf(s_last_err, sizeof(s_last_err), "tls_write=%d", err);
            return false;
        }
        return true;
    }
    const uint8_t *p = (const uint8_t *)buf;
    while (len > 0) {
        int w = sceNetSend(c->sock, p, (unsigned int)len, 0);
        if (w <= 0) {
            snprintf(s_last_err, sizeof(s_last_err), "tcp_write=0x%08X", (unsigned int)w);
            return false;
        }
        p += (size_t)w;
        len -= (size_t)w;
    }
    return true;
}
static int http_conn_read_raw(HttpConn *c, uint8_t *buf, size_t max_len) {
    if (c->use_tls) {
        int r = br_sslio_read(&c->ioc, buf, max_len);
        if (r < 0) {
            int err = br_ssl_engine_last_error(&c->sc.eng);
            if (err != BR_ERR_OK) {
                snprintf(s_last_err, sizeof(s_last_err), "tls_read=%d", err);
                return -1;
            }
            return 0;
        }
        return r;
    }
    int r = sceNetRecv(c->sock, buf, (unsigned int)max_len, 0);
    if (r < 0) {
        snprintf(s_last_err, sizeof(s_last_err), "tcp_read=0x%08X", (unsigned int)r);
        return -1;
    }
    return r;
}
static int http_conn_read_buffered(HttpConn *c, uint8_t *dst, size_t max_len) {
    if (c->rpos < c->rlen) {
        size_t avail = c->rlen - c->rpos;
        size_t take = avail < max_len ? avail : max_len;
        memcpy(dst, c->rbuf + c->rpos, take);
        c->rpos += take;
        return (int)take;
    }
    return http_conn_read_raw(c, dst, max_len);
}
static bool http_conn_read_line(HttpConn *c, char *line, size_t max_len) {
    size_t out = 0;
    while (1) {
        if (c->rpos >= c->rlen) {
            int r = http_conn_read_raw(c, c->rbuf, sizeof(c->rbuf));
            if (r <= 0) {
                if (out == 0) return false;
                break;
            }
            c->rpos = 0;
            c->rlen = (size_t)r;
        }
        char ch = (char)c->rbuf[c->rpos++];
        if (ch == '\n') break;
        if (ch != '\r' && out + 1 < max_len) {
            line[out++] = ch;
        }
    }
    line[out] = '\0';
    return true;
}
static bool parse_url(const char *url, bool *out_tls, char *host, size_t host_sz,
                      unsigned short *out_port, char *path, size_t path_sz) {
    const char *p = url;
    if (strncmp(p, "https://", 8) == 0) {
        *out_tls = true;
        *out_port = 443;
        p += 8;
    } else if (strncmp(p, "http://", 7) == 0) {
        *out_tls = false;
        *out_port = 80;
        p += 7;
    } else {
        return false;
    }
    const char *slash = strchr(p, '/');
    const char *qmark = strchr(p, '?');
    const char *host_end = slash;
    if (qmark && (!host_end || qmark < host_end)) host_end = qmark;
    if (!host_end) host_end = p + strlen(p);
    const char *colon = memchr(p, ':', (size_t)(host_end - p));
    size_t hlen = colon ? (size_t)(colon - p) : (size_t)(host_end - p);
    if (hlen == 0 || hlen >= host_sz) return false;
    memcpy(host, p, hlen);
    host[hlen] = '\0';
    if (colon) {
        int pv = atoi(colon + 1);
        if (pv > 0 && pv <= 65535) *out_port = (unsigned short)pv;
    }
    if (*host_end == '/') {
        snprintf(path, path_sz, "%s", host_end);
    } else if (*host_end == '?') {
        snprintf(path, path_sz, "/%s", host_end);
    } else {
        snprintf(path, path_sz, "/");
    }
    return true;
}
static bool starts_with_ci(const char *s, const char *prefix) {
    while (*prefix) {
        if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return false;
        s++; prefix++;
    }
    return true;
}
typedef bool (*BodySinkFn)(void *ctx, const uint8_t *data, size_t len);
static NetProgressCb s_prog_cb = NULL;
static int s_prog_thid = 0;
static volatile bool s_net_cancel = false;
void net_set_progress_cb(NetProgressCb cb) {
    s_prog_cb = cb;
    s_prog_thid = sceKernelGetThreadId();
}
void net_clear_cancel(void) { s_net_cancel = false; }
void net_request_cancel(void) { s_net_cancel = true; }
bool net_is_cancelled(void) { return s_net_cancel; }
static void net_report(size_t got, int64_t total) {
    if (s_prog_cb && sceKernelGetThreadId() == s_prog_thid) s_prog_cb(got, total);
}
static bool http_execute_get(const char *start_url, const char *auth_bearer,
                             BodySinkFn sink, void *sink_ctx) {
    if (!start_url || !start_url[0]) return false;
    if (!s_net_inited) net_init();
    char cur_url[1024];
    snprintf(cur_url, sizeof(cur_url), "%s", start_url);
    char orig_host[128] = "";
    for (int hop = 0; hop < 5; hop++) {
        bool use_tls = true;
        char host[128], path[896];
        unsigned short port = 443;
        if (!parse_url(cur_url, &use_tls, host, sizeof(host), &port, path, sizeof(path))) {
            snprintf(s_last_err, sizeof(s_last_err), "bad_url");
            return false;
        }
        if (hop == 0) snprintf(orig_host, sizeof(orig_host), "%s", host);
        bool reused = false;
        HttpConn *c = NULL;
        char req_buf[1600];
        bool send_auth = (auth_bearer && auth_bearer[0] && strcmp(host, orig_host) == 0);
        int req_len;
        if (send_auth) {
            req_len = snprintf(req_buf, sizeof(req_buf),
                               "GET %s HTTP/1.1\r\n"
                               "Host: %s\r\n"
                               "User-Agent: Mozilla/5.0 (PlayStation Vita) ModernFlow/0.57\r\n"
                               "Accept: */*\r\n"
                               "Accept-Encoding: identity\r\n"
                               "Authorization: Bearer %s\r\n"
                               "Connection: keep-alive\r\n\r\n",
                               path, host, auth_bearer);
        } else {
            req_len = snprintf(req_buf, sizeof(req_buf),
                               "GET %s HTTP/1.1\r\n"
                               "Host: %s\r\n"
                               "User-Agent: Mozilla/5.0 (PlayStation Vita) ModernFlow/0.57\r\n"
                               "Accept: */*\r\n"
                               "Accept-Encoding: identity\r\n"
                               "Connection: keep-alive\r\n\r\n",
                               path, host);
        }
        if (req_len <= 0 || (size_t)req_len >= sizeof(req_buf)) {
            return false;
        }
        char line[1024];
        bool got_status = false;
        for (int attempt = 0; attempt < 2; attempt++) {
            c = (attempt == 0) ? ka_take(host, port, use_tls) : NULL;
            reused = (c != NULL);
            if (!c) {
                c = http_conn_open(host, port, use_tls);
                if (!c) return false;
            }
            if (!http_conn_write_all(c, req_buf, (size_t)req_len)) {
                http_conn_close(c);
                c = NULL;
                if (reused) continue;
                return false;
            }
            if (!http_conn_read_line(c, line, sizeof(line))) {
                http_conn_close(c);
                c = NULL;
                if (reused) continue;
                if (!s_last_err[0]) snprintf(s_last_err, sizeof(s_last_err), "no_status_line");
                return false;
            }
            got_status = true;
            break;
        }
        if (!got_status || !c) return false;
        int status = 0;
        const char *sp = strchr(line, ' ');
        if (sp) status = atoi(sp + 1);
        int64_t content_len = -1;
        bool chunked = false;
        bool server_close = false;
        char location[1024] = "";
        while (http_conn_read_line(c, line, sizeof(line))) {
            if (line[0] == '\0') break;
            if (starts_with_ci(line, "Content-Length:")) {
                const char *v = line + 15;
                while (*v == ' ' || *v == '\t') v++;
                content_len = strtoll(v, NULL, 10);
            } else if (starts_with_ci(line, "Transfer-Encoding:")) {
                if (strstr(line, "chunked") || strstr(line, "Chunked")) chunked = true;
            } else if (starts_with_ci(line, "Connection:")) {
                if (strstr(line, "close") || strstr(line, "Close")) server_close = true;
            } else if (starts_with_ci(line, "Location:")) {
                const char *v = line + 9;
                while (*v == ' ' || *v == '\t') v++;
                snprintf(location, sizeof(location), "%s", v);
            }
        }
        if ((status == 301 || status == 302 || status == 303 || status == 307 || status == 308) && location[0]) {
            http_conn_close(c);
            if (strncmp(location, "http://", 7) == 0 || strncmp(location, "https://", 8) == 0) {
                snprintf(cur_url, sizeof(cur_url), "%s", location);
            } else if (location[0] == '/') {
                snprintf(cur_url, sizeof(cur_url), "%s://%s%s", use_tls ? "https" : "http", host, location);
            } else {
                snprintf(cur_url, sizeof(cur_url), "%s://%s/%s", use_tls ? "https" : "http", host, location);
            }
            continue;
        }
        if (status < 200 || status >= 300) {
            snprintf(s_last_err, sizeof(s_last_err), "http=%d host=%s", status, host);
            bool drained = false;
            if (!server_close && !s_net_cancel) {
                uint8_t dbuf[2048];
                if (content_len == 0) {
                    drained = true;
                } else if (content_len > 0 && content_len <= 16384) {
                    int64_t rem = content_len;
                    drained = true;
                    while (rem > 0) {
                        size_t want = (rem < (int64_t)sizeof(dbuf)) ? (size_t)rem : sizeof(dbuf);
                        int r = http_conn_read_buffered(c, dbuf, want);
                        if (r <= 0) { drained = false; break; }
                        rem -= (int64_t)r;
                    }
                } else if (chunked) {
                    size_t total_d = 0;
                    drained = true;
                    while (drained) {
                        if (!http_conn_read_line(c, line, sizeof(line))) { drained = false; break; }
                        char *semi = strchr(line, ';');
                        if (semi) *semi = '\0';
                        unsigned long csz = strtoul(line, NULL, 16);
                        if (csz == 0) {
                            while (http_conn_read_line(c, line, sizeof(line)) && line[0] != '\0') {}
                            break;
                        }
                        total_d += (size_t)csz;
                        if (total_d > 16384) { drained = false; break; }
                        size_t rem = (size_t)csz;
                        while (rem > 0) {
                            size_t want = rem < sizeof(dbuf) ? rem : sizeof(dbuf);
                            int r = http_conn_read_buffered(c, dbuf, want);
                            if (r <= 0) { drained = false; break; }
                            rem -= (size_t)r;
                        }
                        if (!drained) break;
                        http_conn_read_line(c, line, sizeof(line));
                    }
                }
            }
            if (drained && !server_close && !s_net_cancel) {
                ka_put(c, host, port, use_tls);
            } else {
                http_conn_close(c);
            }
            return false;
        }
        bool ok = true;
        bool body_framed = (chunked || content_len >= 0);
        uint8_t buf[8192];
        size_t got = 0;
        if (chunked) {
            while (ok) {
                if (!http_conn_read_line(c, line, sizeof(line))) { ok = false; break; }
                char *semi = strchr(line, ';');
                if (semi) *semi = '\0';
                unsigned long csz = strtoul(line, NULL, 16);
                if (csz == 0) {
                    /* Drain trailing chunk headers / empty line for keep-alive reuse */
                    while (http_conn_read_line(c, line, sizeof(line)) && line[0] != '\0') {}
                    break;
                }
                size_t rem = (size_t)csz;
                while (rem > 0) {
                    size_t want = rem < sizeof(buf) ? rem : sizeof(buf);
                    int r = http_conn_read_buffered(c, buf, want);
                    if (r <= 0) { ok = false; break; }
                    if (!sink(sink_ctx, buf, (size_t)r)) { ok = false; break; }
                    got += (size_t)r;
                    net_report(got, content_len);
                    if (s_net_cancel) { ok = false; break; }
                    rem -= (size_t)r;
                }
                if (!ok) break;
                http_conn_read_line(c, line, sizeof(line));
            }
        } else if (content_len >= 0) {
            int64_t rem = content_len;
            while (rem > 0) {
                size_t want = (rem < (int64_t)sizeof(buf)) ? (size_t)rem : sizeof(buf);
                int r = http_conn_read_buffered(c, buf, want);
                if (r <= 0) { ok = false; break; }
                if (!sink(sink_ctx, buf, (size_t)r)) { ok = false; break; }
                    got += (size_t)r;
                    net_report(got, content_len);
                if (s_net_cancel) { ok = false; break; }
                rem -= (int64_t)r;
            }
        } else {
            while (1) {
                int r = http_conn_read_buffered(c, buf, sizeof(buf));
                if (r < 0) {
                    break;
                }
                if (r == 0) break;
                if (!sink(sink_ctx, buf, (size_t)r)) { ok = false; break; }
                    got += (size_t)r;
                    net_report(got, content_len);
                if (s_net_cancel) { ok = false; break; }
            }
        }
        if (ok && body_framed && !server_close && !s_net_cancel) {
            ka_put(c, host, port, use_tls);
        } else {
            http_conn_close(c);
        }
        return ok;
    }
    snprintf(s_last_err, sizeof(s_last_err), "too_many_redirects");
    return false;
}
static bool has_valid_image_magic(const uint8_t *hdr, size_t n) {
    if (n < 8) return false;
    if (hdr[0] == 0x89 && hdr[1] == 0x50 && hdr[2] == 0x4E && hdr[3] == 0x47 &&
        hdr[4] == 0x0D && hdr[5] == 0x0A && hdr[6] == 0x1A && hdr[7] == 0x0A) {
        return true;
    }
    if (hdr[0] == 0xFF && hdr[1] == 0xD8 && hdr[2] == 0xFF) return true;
    if (hdr[0] == 'B' && hdr[1] == 'M') return true;
    return false;
}
typedef struct {
    SceUID fd;
    bool require_image;
    uint8_t first_hdr[16];
    size_t first_hdr_len;
    size_t total;
} FileSinkCtx;
static bool file_sink_cb(void *ctx, const uint8_t *data, size_t len) {
    FileSinkCtx *fs = (FileSinkCtx *)ctx;
    if (fs->first_hdr_len < sizeof(fs->first_hdr)) {
        size_t take = sizeof(fs->first_hdr) - fs->first_hdr_len;
        if (len < take) take = len;
        memcpy(fs->first_hdr + fs->first_hdr_len, data, take);
        fs->first_hdr_len += take;
        if (fs->require_image && fs->first_hdr_len >= 8 &&
            !has_valid_image_magic(fs->first_hdr, fs->first_hdr_len)) {
            snprintf(s_last_err, sizeof(s_last_err), "not_valid_image");
            return false;
        }
    }
    if (fs->total + len > 12 * 1024 * 1024) {
        snprintf(s_last_err, sizeof(s_last_err), "file_too_large");
        return false;
    }
    if (sceIoWrite(fs->fd, data, (SceSize)len) != (int)len) {
        snprintf(s_last_err, sizeof(s_last_err), "io_write_fail");
        return false;
    }
    fs->total += len;
    return true;
}
static bool download_internal(const char *url, const char *dest_path, bool require_image) {
    if (!url || !url[0] || !dest_path || !dest_path[0]) return false;
    char tmp_path[544];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", dest_path);
    FileSinkCtx fs;
    memset(&fs, 0, sizeof(fs));
    fs.require_image = require_image;
    fs.fd = sceIoOpen(tmp_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fs.fd < 0) {
        snprintf(s_last_err, sizeof(s_last_err), "io_open=0x%08X", (unsigned int)fs.fd);
        return false;
    }
    bool ok = http_execute_get(url, NULL, file_sink_cb, &fs);
    sceIoClose(fs.fd);
    if (!ok || fs.total == 0 || (require_image && !has_valid_image_magic(fs.first_hdr, fs.first_hdr_len))) {
        sys_delete_file(tmp_path);
        return false;
    }
    sys_delete_file(dest_path);
    if (!sys_rename(tmp_path, dest_path)) {
        sys_copy_file(tmp_path, dest_path);
        sys_delete_file(tmp_path);
    }
    return true;
}
bool net_download_image(const char *url, const char *dest_path) {
    bool ok = download_internal(url, dest_path, true);
    if (ok) {
        bake_lock();
        dxt_cache_invalidate(dest_path);
        if (dxt_cache_eligible_path(dest_path)) {
            uint32_t w = 0, h = 0;
            uint8_t *rgba = async_tex_decode_rgba(dest_path, &w, &h);
            if (rgba) {
                dxt_cache_save_from_rgba(dest_path, rgba, w, h);
                free(rgba);
            }
        }
        bake_unlock();
    }
    return ok;
}
typedef struct {
    char *buf;
    size_t len;
    size_t cap;
    bool hit_limit;
} MemSinkCtx;
static bool mem_sink_cb(void *ctx, const uint8_t *data, size_t len) {
    MemSinkCtx *ms = (MemSinkCtx *)ctx;
    const size_t MAX_BODY = 512 * 1024;
    if (ms->len >= MAX_BODY - 1) {
        ms->hit_limit = true;
        return true;
    }
    size_t take = len;
    if (ms->len + take > MAX_BODY - 1) {
        take = (MAX_BODY - 1) - ms->len;
        ms->hit_limit = true;
    }
    if (ms->len + take + 1 > ms->cap) {
        size_t ncap = ms->cap ? ms->cap * 2 : 16384;
        while (ncap < ms->len + take + 1) ncap *= 2;
        if (ncap > MAX_BODY) ncap = MAX_BODY;
        char *nb = (char *)realloc(ms->buf, ncap);
        if (!nb) return false;
        ms->buf = nb;
        ms->cap = ncap;
    }
    memcpy(ms->buf + ms->len, data, take);
    ms->len += take;
    ms->buf[ms->len] = '\0';
    return true;
}
char *net_http_get_string(const char *url, const char *auth_bearer, size_t *out_len) {
    if (out_len) *out_len = 0;
    MemSinkCtx ms;
    memset(&ms, 0, sizeof(ms));
    bool ok = http_execute_get(url, auth_bearer, mem_sink_cb, &ms);
    if (!ok || !ms.buf || ms.len == 0) {
        free(ms.buf);
        return NULL;
    }
    if (out_len) *out_len = ms.len;
    return ms.buf;
}
char *net_http_post_ocr_jpeg(const char *url, const char *ocr_apikey,
                             const uint8_t *jpeg_buf, size_t jpeg_len, size_t *out_len) {
    if (out_len) *out_len = 0;
    if (!url || !url[0] || !jpeg_buf || jpeg_len == 0) return NULL;
    if (!s_net_inited) net_init();
    bool use_tls = true;
    char host[128], path[896];
    unsigned short port = 443;
    if (!parse_url(url, &use_tls, host, sizeof(host), &port, path, sizeof(path))) {
        snprintf(s_last_err, sizeof(s_last_err), "bad_url");
        return NULL;
    }
    const char *boundary = "----ModernFlowOCRBoundary7f9a";
    char part_pre[512];
    int pre_len = snprintf(part_pre, sizeof(part_pre),
        "--%s\r\n"
        "Content-Disposition: form-data; name=\"apikey\"\r\n\r\n%s\r\n"
        "--%s\r\n"
        "Content-Disposition: form-data; name=\"OCREngine\"\r\n\r\n2\r\n"
        "--%s\r\n"
        "Content-Disposition: form-data; name=\"scale\"\r\n\r\ntrue\r\n"
        "--%s\r\n"
        "Content-Disposition: form-data; name=\"file\"; filename=\"key.jpg\"\r\n"
        "Content-Type: image/jpeg\r\n\r\n",
        boundary, (ocr_apikey && ocr_apikey[0]) ? ocr_apikey : "helloworld",
        boundary, boundary, boundary);
    char part_post[96];
    int post_len = snprintf(part_post, sizeof(part_post), "\r\n--%s--\r\n", boundary);
    if (pre_len <= 0 || post_len <= 0) return NULL;
    size_t body_len = (size_t)pre_len + jpeg_len + (size_t)post_len;
    char hdr[1024];
    int hdr_len = snprintf(hdr, sizeof(hdr),
        "POST %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "User-Agent: Mozilla/5.0 (PlayStation Vita) ModernFlow/0.57\r\n"
        "Accept: application/json\r\n"
        "Accept-Encoding: identity\r\n"
        "apikey: %s\r\n"
        "Content-Type: multipart/form-data; boundary=%s\r\n"
        "Content-Length: %lu\r\n"
        "Connection: close\r\n\r\n",
        path, host, (ocr_apikey && ocr_apikey[0]) ? ocr_apikey : "helloworld",
        boundary, (unsigned long)body_len);
    if (hdr_len <= 0 || (size_t)hdr_len >= sizeof(hdr)) return NULL;
    HttpConn *c = http_conn_open(host, port, use_tls);
    if (!c) return NULL;
    if (!http_conn_write_all(c, hdr, (size_t)hdr_len) ||
        !http_conn_write_all(c, part_pre, (size_t)pre_len) ||
        !http_conn_write_all(c, jpeg_buf, jpeg_len) ||
        !http_conn_write_all(c, part_post, (size_t)post_len)) {
        http_conn_close(c);
        return NULL;
    }
    char line[1024];
    if (!http_conn_read_line(c, line, sizeof(line))) {
        http_conn_close(c);
        return NULL;
    }
    int status = 0;
    const char *sp = strchr(line, ' ');
    if (sp) status = atoi(sp + 1);
    int64_t content_len = -1;
    bool chunked = false;
    while (http_conn_read_line(c, line, sizeof(line))) {
        if (line[0] == '\0') break;
        if (starts_with_ci(line, "Content-Length:")) {
            const char *v = line + 15;
            while (*v == ' ' || *v == '\t') v++;
            content_len = strtoll(v, NULL, 10);
        } else if (starts_with_ci(line, "Transfer-Encoding:")) {
            if (strstr(line, "chunked") || strstr(line, "Chunked")) chunked = true;
        }
    }
    if (status < 200 || status >= 300) {
        snprintf(s_last_err, sizeof(s_last_err), "http=%d host=%s", status, host);
        http_conn_close(c);
        return NULL;
    }
    MemSinkCtx ms;
    memset(&ms, 0, sizeof(ms));
    bool ok = true;
    uint8_t buf[4096];
    if (chunked) {
        while (ok) {
            if (!http_conn_read_line(c, line, sizeof(line))) { ok = false; break; }
            char *semi = strchr(line, ';');
            if (semi) *semi = '\0';
            unsigned long csz = strtoul(line, NULL, 16);
            if (csz == 0) break;
            size_t rem = (size_t)csz;
            while (rem > 0) {
                size_t want = rem < sizeof(buf) ? rem : sizeof(buf);
                int r = http_conn_read_buffered(c, buf, want);
                if (r <= 0 || !mem_sink_cb(&ms, buf, (size_t)r)) { ok = false; break; }
                rem -= (size_t)r;
            }
            if (!ok) break;
            http_conn_read_line(c, line, sizeof(line));
        }
    } else if (content_len >= 0) {
        int64_t rem = content_len;
        while (rem > 0) {
            size_t want = (rem < (int64_t)sizeof(buf)) ? (size_t)rem : sizeof(buf);
            int r = http_conn_read_buffered(c, buf, want);
            if (r <= 0 || !mem_sink_cb(&ms, buf, (size_t)r)) { ok = false; break; }
            rem -= (int64_t)r;
        }
    } else {
        while (1) {
            int r = http_conn_read_buffered(c, buf, sizeof(buf));
            if (r <= 0) break;
            if (!mem_sink_cb(&ms, buf, (size_t)r)) { ok = false; break; }
        }
    }
    http_conn_close(c);
    if (!ok || !ms.buf || ms.len == 0) {
        free(ms.buf);
        return NULL;
    }
    if (out_len) *out_len = ms.len;
    return ms.buf;
}
void net_url_encode_segment(const char *src, char *dst, size_t max_len) {
    if (!dst || max_len == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    static const char hex[] = "0123456789ABCDEF";
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 4 < max_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[j++] = (char)c;
        } else {
            dst[j++] = '%';
            dst[j++] = hex[(c >> 4) & 0xF];
            dst[j++] = hex[c & 0xF];
        }
    }
    dst[j] = '\0';
}
