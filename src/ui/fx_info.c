#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "ui/fx_info.h"
#include "core/plugins.h"
#include "scanner/gamedesc.h"

static pthread_mutex_t s_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_c = PTHREAD_COND_INITIALIZER;
static bool s_started = false, s_want = false;
static GameEntry s_req;            /* copy: the list may change under us */
static char s_req_key[512], s_done_key[512], s_done_pt[48];

static void *worker(void *arg) {
    static GameEntry g;
    static char key[512];
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&s_m);
        while (!s_want) pthread_cond_wait(&s_c, &s_m);
        s_want = false;
        g = s_req;
        memcpy(key, s_req_key, sizeof(key));
        pthread_mutex_unlock(&s_m);
        char pt[48] = "";
        if (!plugin_get_playtime(g.name, pt, sizeof(pt))) pt[0] = '\0';
        gamedesc_preload(&g);
        pthread_mutex_lock(&s_m);
        memcpy(s_done_key, key, sizeof(key));
        memcpy(s_done_pt, pt, sizeof(pt));
        pthread_mutex_unlock(&s_m);
    }
    return NULL;
}

bool fx_info_ready(const GameEntry *g, char *pt, size_t max) {
    char key[512];
    snprintf(key, sizeof(key), "%d|%s", g->app_type, g->game_path);
    if (!s_started) {
        pthread_t t;
        if (pthread_create(&t, NULL, worker, NULL) != 0) return false;
        pthread_detach(t);
        s_started = true;
    }
    pthread_mutex_lock(&s_m);
    bool ok = strcmp(key, s_done_key) == 0;
    if (ok) snprintf(pt, max, "%s", s_done_pt);
    else if (strcmp(key, s_req_key) != 0) {
        memcpy(s_req_key, key, sizeof(key));
        s_req = *g;
        s_want = true;
        pthread_cond_signal(&s_c);
    }
    pthread_mutex_unlock(&s_m);
    return ok;
}
