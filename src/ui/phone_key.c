#include "ui/phone_key.h"
#include "ui/ui_common.h"
#include "core/config.h"
#include "core/lang.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_net.h"
#include "platform/vita_sys.h"
#include "scanner/steamgrid.h"
#include <psp2/net/net.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define PHONE_KEY_PORT 8088
#define QR_MAX_SIZE 29


typedef struct {
    int size;
    uint8_t mod[QR_MAX_SIZE][QR_MAX_SIZE];
    uint8_t func[QR_MAX_SIZE][QR_MAX_SIZE];
} QrMatrix;

static uint8_t gf_mul(uint8_t a, uint8_t b) {
    uint8_t p = 0;
    for (int i = 0; i < 8; i++) {
        if (b & 1) p ^= a;
        uint8_t hi = (uint8_t)(a & 0x80);
        a <<= 1;
        if (hi) a ^= 0x1D;
        b >>= 1;
    }
    return p;
}

static void rs_encode(const uint8_t *data, int data_len, uint8_t *ecc, int ecc_len) {
    uint8_t gen[32];
    memset(gen, 0, sizeof(gen));
    gen[0] = 1;
    int gdeg = 0;
    uint8_t root = 1;
    for (int i = 0; i < ecc_len; i++) {
        for (int j = gdeg; j >= 0; j--) {
            gen[j + 1] ^= gf_mul(gen[j], root);
        }
        gdeg++;
        root = gf_mul(root, 2);
    }
    memset(ecc, 0, (size_t)ecc_len);
    for (int i = 0; i < data_len; i++) {
        uint8_t factor = (uint8_t)(data[i] ^ ecc[0]);
        memmove(ecc, ecc + 1, (size_t)(ecc_len - 1));
        ecc[ecc_len - 1] = 0;
        for (int j = 0; j < ecc_len; j++) {
            ecc[j] ^= gf_mul(gen[j + 1], factor);
        }
    }
}

static void qr_set_func(QrMatrix *q, int x, int y, int v) {
    if (x < 0 || y < 0 || x >= q->size || y >= q->size) return;
    q->func[y][x] = 1;
    q->mod[y][x] = (uint8_t)(v ? 1 : 0);
}

static void qr_draw_finder(QrMatrix *q, int ox, int oy) {
    for (int dy = -1; dy <= 7; dy++) {
        for (int dx = -1; dx <= 7; dx++) {
            int x = ox + dx, y = oy + dy;
            if (x < 0 || y < 0 || x >= q->size || y >= q->size) continue;
            int dark = 0;
            if (dx >= 0 && dx <= 6 && dy >= 0 && dy <= 6) {
                if (dx == 0 || dx == 6 || dy == 0 || dy == 6 ||
                    (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4)) dark = 1;
            }
            qr_set_func(q, x, y, dark);
        }
    }
}

static void qr_draw_align(QrMatrix *q, int cx, int cy) {
    for (int dy = -2; dy <= 2; dy++) {
        for (int dx = -2; dx <= 2; dx++) {
            int dark = (abs(dx) == 2 || abs(dy) == 2 || (dx == 0 && dy == 0)) ? 1 : 0;
            qr_set_func(q, cx + dx, cy + dy, dark);
        }
    }
}

static uint16_t qr_format_bits(int mask) {
    uint32_t data = ((1u << 3) | (uint32_t)(mask & 7));
    uint32_t rem = data << 10;
    for (int i = 14; i >= 10; i--) {
        if (rem & (1u << i)) rem ^= (0x537u << (i - 10));
    }
    return (uint16_t)(((data << 10) | rem) ^ 0x5412u);
}

static void qr_write_format(QrMatrix *q, int mask) {
    uint16_t bits = qr_format_bits(mask);
    for (int i = 0; i <= 5; i++) qr_set_func(q, 8, i, (bits >> i) & 1);
    qr_set_func(q, 8, 7, (bits >> 6) & 1);
    qr_set_func(q, 8, 8, (bits >> 7) & 1);
    qr_set_func(q, 7, 8, (bits >> 8) & 1);
    for (int i = 9; i < 15; i++) qr_set_func(q, 14 - i, 8, (bits >> i) & 1);
    for (int i = 0; i < 8; i++) qr_set_func(q, q->size - 1 - i, 8, (bits >> i) & 1);
    for (int i = 8; i < 15; i++) qr_set_func(q, 8, q->size - 15 + i, (bits >> i) & 1);
    qr_set_func(q, 8, q->size - 8, 1);
}

static bool qr_encode_url(const char *text, QrMatrix *out) {
    memset(out, 0, sizeof(*out));
    int len = (int)strlen(text);
    int ver = 0, data_cw = 0, ecc_cw = 0, align_pos = 0;
    if (len <= 32) {
        ver = 2; out->size = 25; data_cw = 34; ecc_cw = 10; align_pos = 18;
    } else if (len <= 53) {
        ver = 3; out->size = 29; data_cw = 55; ecc_cw = 15; align_pos = 22;
    } else {
        return false;
    }
    (void)ver;
    uint8_t cw[72];
    memset(cw, 0, sizeof(cw));
    int bit = 0;
    uint8_t mode = 4;
    for (int i = 3; i >= 0; i--) { if (mode & (1 << i)) cw[bit >> 3] |= (uint8_t)(1 << (7 - (bit & 7))); bit++; }
    for (int i = 7; i >= 0; i--) { if (len & (1 << i)) cw[bit >> 3] |= (uint8_t)(1 << (7 - (bit & 7))); bit++; }
    for (int c = 0; c < len; c++) {
        uint8_t ch = (uint8_t)text[c];
        for (int i = 7; i >= 0; i--) { if (ch & (1 << i)) cw[bit >> 3] |= (uint8_t)(1 << (7 - (bit & 7))); bit++; }
    }
    int total_bits = data_cw * 8;
    int term = total_bits - bit;
    if (term > 4) term = 4;
    bit += term;
    while (bit & 7) bit++;
    int idx = bit >> 3;
    static const uint8_t pad[2] = { 0xEC, 0x11 };
    for (int p = 0; idx < data_cw; idx++, p ^= 1) cw[idx] = pad[p];
    rs_encode(cw, data_cw, cw + data_cw, ecc_cw);
    int total_cw = data_cw + ecc_cw;

    qr_draw_finder(out, 0, 0);
    qr_draw_finder(out, out->size - 7, 0);
    qr_draw_finder(out, 0, out->size - 7);
    for (int i = 8; i < out->size - 8; i++) {
        qr_set_func(out, i, 6, (i % 2) == 0);
        qr_set_func(out, 6, i, (i % 2) == 0);
    }
    qr_draw_align(out, align_pos, align_pos);
    qr_write_format(out, 0);

    int bi = 0;
    int max_bi = total_cw * 8;
    for (int right = out->size - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int vert = 0; vert < out->size; vert++) {
            for (int j = 0; j < 2; j++) {
                int x = right - j;
                bool upward = (((right + 1) & 2) == 0);
                int y = upward ? (out->size - 1 - vert) : vert;
                if (!out->func[y][x] && bi < max_bi) {
                    int b = (cw[bi >> 3] >> (7 - (bi & 7))) & 1;
                    if (((x + y) & 1) == 0) b ^= 1;
                    out->mod[y][x] = (uint8_t)b;
                    bi++;
                }
            }
        }
    }
    return true;
}


static const char k_phone_html[] =
"<!DOCTYPE html><html lang='en'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>ModernFlow API Key</title>"
"<style>"
"*{box-sizing:border-box;margin:0;padding:0}"
"body{min-height:100vh;display:flex;align-items:center;justify-content:center;padding:20px;"
"font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;color:#f5f7fc;"
"background:radial-gradient(circle at 20% 0%,#1a2c4d 0%,#0b0f19 52%,#06080f 100%)}"
".card{width:100%;max-width:420px;background:rgba(20,26,40,.92);border:1px solid rgba(255,255,255,.12);"
"border-radius:20px;padding:26px 24px;box-shadow:0 24px 60px rgba(0,0,0,.55)}"
".brand{display:flex;align-items:center;gap:12px;margin-bottom:14px}"
".brand h1{font-size:20px;font-weight:700;letter-spacing:.2px}"
".st{display:flex;align-items:center;gap:8px;padding:8px 12px;border-radius:10px;font-size:12px;font-weight:600;margin-bottom:14px;border:1px solid transparent}"
".st .dot{width:8px;height:8px;border-radius:50%;flex-shrink:0}"
".st.on{background:rgba(38,166,91,.14);border-color:rgba(38,166,91,.35);color:#9ef0bd}"
".st.on .dot{background:#34d075}"
".st.off{background:rgba(229,57,53,.14);border-color:rgba(229,57,53,.38);color:#ffb3b1}"
".st.off .dot{background:#ff5f5a}"
".st.done{background:rgba(74,178,255,.16);border-color:rgba(74,178,255,.4);color:#9ed4ff}"
".st.done .dot{background:#4ab2ff}"
".btn:disabled{opacity:.45;cursor:not-allowed}"
".sub{font-size:13px;color:#9eb0cc;line-height:1.45;margin-bottom:18px}"
"label{display:block;font-size:12px;color:#b8c7de;margin-bottom:6px;font-weight:600}"
"input[type=text]{width:100%;padding:12px 14px;border-radius:12px;border:1px solid rgba(255,255,255,.16);"
"background:rgba(9,13,22,.85);color:#fff;font-size:14px;outline:none}"
"input[type=text]:focus{border-color:#4ab2ff}"
".filebtn{display:block;text-align:center;margin-top:12px;padding:11px;border-radius:12px;"
"border:1px dashed rgba(74,178,255,.45);color:#8ecbff;font-size:13px;cursor:pointer;background:rgba(0,112,209,.08)}"
".filebtn input{display:none}"
".btn{width:100%;margin-top:16px;padding:13px;border:0;border-radius:12px;font-size:15px;font-weight:700;"
"color:#fff;background:linear-gradient(135deg,#0070d1,#2f9aff);cursor:pointer}"
".msg{margin-top:14px;padding:10px 12px;border-radius:10px;font-size:13px;display:none}"
".ok{display:block;background:rgba(38,166,91,.18);border:1px solid rgba(38,166,91,.45);color:#9ef0bd}"
".err{display:block;background:rgba(229,57,53,.18);border:1px solid rgba(229,57,53,.45);color:#ffb3b1}"
"</style></head><body><div class='card'>"
"<div class='brand'><img src='/logo.png' width='40' height='40' alt='ModernFlow' style='border-radius:50%;display:block;flex-shrink:0'>"
"<div><h1>ModernFlow</h1><div style='font-size:11px;color:#8ea4c8'>PS Vita Key Transfer</div></div></div>"
"<div id='st' class='st on'><span id='dot' class='dot'></span><span id='stxt'>Connected to PS Vita (waiting for key)</span></div>"
"<p class='sub'>Paste your SteamGridDB API key below or pick a <b>.txt</b> file from your phone. "
"It is sent directly to your PS Vita over local Wi-Fi.</p>"
"<label for='k'>SteamGridDB API Key</label>"
"<input id='k' type='text' placeholder='Paste API key here' autocomplete='off' spellcheck='false'>"
"<label class='filebtn'>Choose .txt file<input id='f' type='file' accept='.txt,text/plain'></label>"
"<button class='btn' id='s'>Send to PS Vita</button>"
"<div id='m' class='msg'></div>"
"</div><script>"
"const k=document.getElementById('k'),f=document.getElementById('f'),s=document.getElementById('s'),m=document.getElementById('m'),st=document.getElementById('st'),stxt=document.getElementById('stxt');"
"let saved=false,timer=null;"
"function setStatus(cls,txt,dis){st.className='st '+cls;stxt.textContent=txt;s.disabled=!!dis;}"
"function show(t,ok){m.textContent=t;m.className='msg '+(ok?'ok':'err');}"
"function ping(){if(saved)return;const ac=window.AbortController?new AbortController():null;"
"const tid=ac?setTimeout(()=>ac.abort(),1800):null;"
"fetch('/ping',{cache:'no-store',signal:ac?ac.signal:undefined})"
".then(r=>{if(tid)clearTimeout(tid);if(saved)return;if(r.ok)setStatus('on','Connected to PS Vita (waiting for key)',false);else setStatus('off','PS Vita not on QR screen',true);})"
".catch(()=>{if(tid)clearTimeout(tid);if(saved)return;setStatus('off','PS Vita not on QR screen',true);});}"
"ping();timer=setInterval(ping,2500);"
"f.onchange=()=>{const file=f.files[0];if(!file)return;const r=new FileReader();"
"r.onload=()=>{const line=(r.result||'').split(/\\r?\\n/)[0].trim();k.value=line;"
"show('Loaded key from '+file.name+'. Tap Send to PS Vita.',true);};r.readAsText(file);};"
"s.onclick=()=>{const v=k.value.trim();if(v.length<16){show('Please enter a valid SteamGridDB API key.',false);return;}"
"fetch('/save',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:'key='+encodeURIComponent(v)})"
".then(r=>{if(r.ok){saved=true;if(timer)clearInterval(timer);setStatus('done','Key sent to PS Vita',true);show('Key saved to PS Vita! You can close this page.',true);}"
"else{show('Invalid key or save failed.',false);}})"
".catch(()=>{setStatus('off','PS Vita not on QR screen',true);show('Could not reach PS Vita. Keep the QR screen open.',false);});};"
"</script></body></html>";

static void url_decode_form(const char *src, char *dst, size_t max_len) {
    size_t i = 0, j = 0;
    while (src[i] && src[i] != '&' && j + 1 < max_len) {
        if (src[i] == '+') { dst[j++] = ' '; i++; }
        else if (src[i] == '%' && src[i + 1] && src[i + 2] &&
                 isxdigit((unsigned char)src[i + 1]) && isxdigit((unsigned char)src[i + 2])) {
            char hx[3] = { src[i + 1], src[i + 2], 0 };
            dst[j++] = (char)strtoul(hx, NULL, 16);
            i += 3;
        } else {
            dst[j++] = src[i++];
        }
    }
    dst[j] = '\0';
}

static bool valid_key_str(const char *k) {
    size_t len = strlen(k);
    if (len < 16 || len > 128) return false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)k[i];
        if (c <= 0x20 || c >= 0x7F) return false;
    }
    return true;
}

static void send_http_resp(int csock, const char *status, const char *ctype, const void *body, size_t blen) {
    char hdr[256];
    int hlen = snprintf(hdr, sizeof(hdr),
                        "HTTP/1.1 %s\r\n"
                        "Content-Type: %s\r\n"
                        "Content-Length: %lu\r\n"
                        "Cache-Control: no-store\r\n"
                        "Connection: close\r\n\r\n",
                        status, ctype, (unsigned long)blen);
    if (hlen > 0) {
        size_t sent = 0;
        while (sent < (size_t)hlen) {
            int w = sceNetSend(csock, hdr + sent, (unsigned int)((size_t)hlen - sent), 0);
            if (w <= 0) break;
            sent += (size_t)w;
        }
    }
    const uint8_t *bp = (const uint8_t *)body;
    size_t bsent = 0;
    while (bp && bsent < blen) {
        int w = sceNetSend(csock, bp + bsent, (unsigned int)(blen - bsent), 0);
        if (w <= 0) break;
        bsent += (size_t)w;
    }
}

static int start_server_socket(void) {
    int s = sceNetSocket("mf_key_srv", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    if (s < 0) return -1;
    int one = 1;
    sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEADDR, &one, sizeof(one));
    sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
    SceNetSockaddrIn addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_len = sizeof(addr);
    addr.sin_family = SCE_NET_AF_INET;
    addr.sin_port = sceNetHtons(PHONE_KEY_PORT);
    addr.sin_addr.s_addr = SCE_NET_INADDR_ANY;
    if (sceNetBind(s, (SceNetSockaddr *)&addr, sizeof(addr)) < 0 || sceNetListen(s, 4) < 0) {
        sceNetSocketClose(s);
        return -1;
    }
    return s;
}

bool ui_phone_sgdb_key_popup(void) {
    if (!net_is_wifi_enabled()) {
        ui_no_connection_popup();
        return false;
    }
    char ip[64] = "";
    if (!net_get_local_ip(ip, sizeof(ip))) {
        ui_themed_alert("Phone QR Transfer", "Could not detect your PS Vita Wi-Fi IP.\nCheck your Wi-Fi connection and try again.");
        return false;
    }
    char url[96];
    snprintf(url, sizeof(url), "http://%s:%d", ip, PHONE_KEY_PORT);
    QrMatrix qr;
    if (!qr_encode_url(url, &qr)) {
        ui_themed_alert("Phone QR Transfer", "Could not build QR code for this IP address.");
        return false;
    }
    int srv = start_server_socket();
    if (srv < 0) {
        ui_themed_alert("Phone QR Transfer", "Could not start local server on port 8088.\nClose any other transfer apps and try again.");
        return false;
    }

    size_t logo_sz = 0;
    uint8_t *logo_buf = (uint8_t *)sys_read_file_all("app0:/sce_sys/icon0.png", &logo_sz);
    bool saved = false;
    char req[2048];
    uint64_t open_ms = sys_get_time_ms();
    while (!saved) {
        for (int acc = 0; acc < 4 && !saved; acc++) {
            SceNetSockaddrIn caddr;
            unsigned int clen = sizeof(caddr);
            int cs = sceNetAccept(srv, (SceNetSockaddr *)&caddr, &clen);
            if (cs < 0) break;
            int n = 0;
            for (int tries = 0; tries < 25 && n < (int)sizeof(req) - 1; tries++) {
                int r = sceNetRecv(cs, req + n, (unsigned int)(sizeof(req) - 1 - n), 0);
                if (r > 0) {
                    n += r;
                    req[n] = '\0';
                    char *hdr_end = strstr(req, "\r\n\r\n");
                    if (hdr_end) {
                        if (strncmp(req, "GET ", 4) == 0) break;
                        const char *cl = strstr(req, "Content-Length:");
                        if (!cl) cl = strstr(req, "content-length:");
                        int need = cl ? atoi(cl + 15) : 0;
                        if ((int)(n - (hdr_end + 4 - req)) >= need) break;
                    }
                } else {
                    sys_sleep_ms(10);
                }
            }
            req[n] = '\0';
            if (strncmp(req, "POST /save", 10) == 0) {
                char *body = strstr(req, "\r\n\r\n");
                body = body ? (body + 4) : "";
                char *kp = strstr(body, "key=");
                char key[160] = "";
                if (kp) url_decode_form(kp + 4, key, sizeof(key));
                else snprintf(key, sizeof(key), "%s", body);
                size_t kl = strlen(key);
                while (kl > 0 && (key[kl - 1] == '\r' || key[kl - 1] == '\n' || key[kl - 1] == ' ')) key[--kl] = '\0';
                if (valid_key_str(key)) {
                    sgdb_set_api_key(key);
                    const char *ok_msg = "OK";
                    send_http_resp(cs, "200 OK", "text/plain", ok_msg, 2);
                    saved = true;
                } else {
                    const char *bad_msg = "Invalid key";
                    send_http_resp(cs, "400 Bad Request", "text/plain", bad_msg, strlen(bad_msg));
                }
            } else if (strncmp(req, "GET /ping", 9) == 0) {
                send_http_resp(cs, "200 OK", "text/plain", "OK", 2);
            } else if (strncmp(req, "GET /logo.png", 13) == 0 || strncmp(req, "GET /favicon.ico", 16) == 0) {
                if (logo_buf && logo_sz > 0) {
                    send_http_resp(cs, "200 OK", "image/png", logo_buf, logo_sz);
                } else {
                    send_http_resp(cs, "404 Not Found", "text/plain", "", 0);
                }
            } else {
                send_http_resp(cs, "200 OK", "text/html; charset=utf-8", k_phone_html, sizeof(k_phone_html) - 1);
            }
            sceNetSocketClose(cs);
        }
        if (saved) break;

        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed()) {
            audio_play_click();
            break;
        }

        UiPopupPalette pal;
        ui_popup_palette(&pal);
        float t = ui_ease_out_cubic((float)(sys_get_time_ms() - open_ms) / 180.0f);
        float pw = 660.0f, ph = 336.0f;
        float px = (SCREEN_W - pw) * 0.5f;
        float py = (SCREEN_H - ph) * 0.5f;

        gfx_begin_frame();
        ui_draw_background(NULL, 0.62f);
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, ui_alpha_mul(pal.backdrop, t));
        ui_ps5_round_rect(px + 4.0f, py + 6.0f, px + pw + 6.0f, py + ph + 8.0f, pal.radius + 2, ui_alpha_mul(pal.shadow, t));
        ui_ps5_round_rect(px - 1.0f, py - 1.0f, px + pw + 1.0f, py + ph + 1.0f, pal.radius + 1, ui_alpha_mul(pal.border, t));
        ui_ps5_round_rect(px, py, px + pw, py + ph, pal.radius, ui_alpha_mul(pal.panel, t));

        gfx_draw_text_center(SCREEN_W * 0.5f, py + 20.0f, 22, ui_alpha_mul(pal.ink_primary, t), lang_get(LK_Send_Key_From_Phone));
        gfx_fill_rect(px + 28.0f, py + 54.0f, pw - 56.0f, 1.0f, ui_alpha_mul(pal.divider, t));

        int mod_px = (qr.size <= 25) ? 6 : 5;
        int quiet = 4;
        float qbox = (float)((qr.size + quiet * 2) * mod_px);
        float qx = px + 34.0f;
        float qy = py + 72.0f + ((ph - 134.0f) - qbox) * 0.5f;
        ui_ps5_round_rect(qx, qy, qx + qbox, qy + qbox, 10, ui_alpha_mul(gfx_rgba(255, 255, 255, 255), t));
        unsigned int black = ui_alpha_mul(gfx_rgba(10, 12, 16, 255), t);
        for (int my = 0; my < qr.size; my++) {
            for (int mx = 0; mx < qr.size; mx++) {
                if (qr.mod[my][mx]) {
                    gfx_fill_rect(qx + (float)((mx + quiet) * mod_px),
                                  qy + (float)((my + quiet) * mod_px),
                                  (float)mod_px, (float)mod_px, black);
                }
            }
        }

        float rx = qx + qbox + 28.0f;
        float rw = (px + pw - 28.0f) - rx;
        float ty = qy + 8.0f;
        gfx_draw_text(rx, ty, 17, ui_alpha_mul(pal.ink_primary, t), lang_get(LK_Phone_Step1));
        gfx_draw_text(rx, ty + 28.0f, 17, ui_alpha_mul(pal.ink_primary, t), lang_get(LK_Phone_Step2));
        float pill_y = ty + 62.0f, pill_h = 36.0f;
        ui_ps5_round_rect(rx, pill_y, rx + rw, pill_y + pill_h, 10, ui_alpha_mul(pal.surface, t));
        ui_ps5_round_rect(rx, pill_y, rx + rw, pill_y + pill_h, 10, ui_alpha_mul(pal.sel_border, 0.35f * t));
        float uw = (float)gfx_text_width(url, 16);
        gfx_draw_text(rx + (rw - uw) * 0.5f, GFX_TEXT_MID(pill_y + pill_h * 0.5f, 16), 16, ui_alpha_mul(pal.ink_primary, t), url);
        gfx_draw_text_wrapped(rx, pill_y + 52.0f, rw, 20.0f, 15, ui_alpha_mul(pal.ink_muted, t),
                              "3. Paste your SteamGridDB key or upload a .txt file, then tap Send to PS Vita.", 3);

        vita2d_texture *f_ic[1] = { g_app.cfg.setSwap_X_O_buttons ? g_ui_assets.btn_x : g_ui_assets.btn_o };
        const char *f_lb[1] = { lang_get(LK_Cancel) };
        ui_draw_pill_hint_bar(SCREEN_W * 0.5f, py + ph - 46.0f, 30.0f, f_ic, f_lb, 1, &pal, t);
        gfx_end_frame();
    }

    sceNetSocketClose(srv);
    free(logo_buf);
    if (saved) {
        audio_play_click();
        ui_themed_alert("SteamGridDB API Key", lang_get(LK_API_Key_Saved_Msg));
    }
    return saved;
}
