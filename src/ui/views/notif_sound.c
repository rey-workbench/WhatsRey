#include "ui/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <pthread.h>
#include <time.h>
#include <unistd.h>

typedef struct { int id, pa; double vol; } duck_item_t;
static volatile int g_ducking = 0;

static void msleep(long ms) { struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L}; nanosleep(&ts, NULL); }
static void set_vol(const duck_item_t *it, double v) {
    char cmd[96];
    if (it->pa) snprintf(cmd, sizeof(cmd), "pactl set-sink-input-volume %d %d%% >/dev/null 2>&1", it->id, (int)(v * 100.0 + 0.5));
    else snprintf(cmd, sizeof(cmd), "wpctl set-volume %d %.2f >/dev/null 2>&1", it->id, v);
    if (system(cmd) < 0) {}
}
static double wp_get_vol(int id) {
    char cmd[64], buf[128]; snprintf(cmd, sizeof(cmd), "LC_ALL=C wpctl get-volume %d 2>/dev/null", id);
    FILE *fp = popen(cmd, "r"); if (!fp) return -1.0;
    double v = -1.0; if (fgets(buf, sizeof(buf), fp)) sscanf(buf, "Volume: %lf", &v);
    pclose(fp); return v;
}
static size_t collect_wp(duck_item_t *out, size_t max_out) {
    FILE *fp = popen("LC_ALL=C wpctl status 2>/dev/null", "r"); if (!fp) return 0;
    char line[256]; int in_a = 0, in_s = 0; size_t cnt = 0;
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "Audio", 5) == 0) { in_a = 1; in_s = 0; continue; }
        if (in_a && (strncmp(line, "Video", 5) == 0 || strncmp(line, "Settings", 8) == 0)) break;
        if (!in_a) continue;
        if (strstr(line, "Streams:")) { in_s = 1; continue; }
        if (!in_s || strchr(line, '>') || strchr(line, '<')) continue;
        const char *p = line; while (*p && (*p < '0' || *p > '9')) p++;
        int id = 0;
        if (*p && sscanf(p, "%d.", &id) == 1 && id > 0 && !strstr(p, "WhatsRey") && !strstr(p, "whatsrey")) {
            double v = wp_get_vol(id);
            if (v > 0.25 && cnt < max_out) out[cnt++] = (duck_item_t){id, 0, v};
        }
    }
    pclose(fp); return cnt;
}
static size_t collect_pa(duck_item_t *out, size_t max_out) {
    FILE *fp = popen("LC_ALL=C pactl list sink-inputs 2>/dev/null", "r"); if (!fp) return 0;
    char line[256], mypid[32]; snprintf(mypid, sizeof(mypid), "\"%d\"", (int)getpid());
    int cid = -1, cvol = -1, self = 0; size_t cnt = 0;
    while (fgets(line, sizeof(line), fp)) {
        int id = -1;
        if (sscanf(line, "Sink Input #%d", &id) == 1) {
            if (cid >= 0 && !self && cvol > 25 && cnt < max_out) out[cnt++] = (duck_item_t){cid, 1, cvol / 100.0};
            cid = id; cvol = -1; self = 0;
        } else if (cid >= 0 && cvol < 0 && strstr(line, "Volume:")) {
            const char *p = strchr(line, '%');
            if (p) { while (p > line && p[-1] >= '0' && p[-1] <= '9') p--; cvol = atoi(p); }
        } else if (cid >= 0 && strstr(line, "application.process.id") && strstr(line, mypid)) self = 1;
    }
    if (cid >= 0 && !self && cvol > 25 && cnt < max_out) out[cnt++] = (duck_item_t){cid, 1, cvol / 100.0};
    pclose(fp); return cnt;
}
static void apply_k(const duck_item_t *it, size_t n, double k) {
    for (size_t i = 0; i < n; ++i) { double v = it[i].vol * k; set_vol(&it[i], v < 0.08 ? 0.08 : v); }
}
static void *duck_thread(void *arg) {
    (void)arg; duck_item_t items[16]; size_t n = collect_wp(items, 16);
    if (n == 0) n = collect_pa(items, 16);
    if (n > 0) {
        apply_k(items, n, 0.35); msleep(680);
        static const double UP[4] = {0.52, 0.72, 0.88, 1.0};
        for (int s = 0; s < 4; ++s) { apply_k(items, n, UP[s]); msleep(55); }
    }
    __sync_lock_release(&g_ducking); return NULL;
}
#endif
static gboolean play_snd_cb(gpointer d) { gtk_media_stream_seek(d, 0); gtk_media_stream_set_playing(d, TRUE); return G_SOURCE_REMOVE; }
static void on_notif_ended(GObject *o, GParamSpec *p, gpointer d) { (void)p; (void)d; if (gtk_media_stream_get_ended(GTK_MEDIA_STREAM(o))) ui_duck_internal_audio(1.0); }
void ui_play_notif_sound(void) {
    static GtkMediaStream *snd = NULL;
    if (!snd) {
        if (!g_file_test("assets/notification.mp3", G_FILE_TEST_EXISTS)) return;
        snd = gtk_media_file_new_for_filename("assets/notification.mp3");
        g_signal_connect(snd, "notify::ended", G_CALLBACK(on_notif_ended), NULL);
    }
    ui_duck_internal_audio(0.25);
#ifndef _WIN32
    if (__sync_bool_compare_and_swap(&g_ducking, 0, 1)) {
        pthread_t th;
        if (pthread_create(&th, NULL, duck_thread, NULL) == 0) pthread_detach(th);
        else __sync_lock_release(&g_ducking);
    }
    g_timeout_add(70, play_snd_cb, snd);
#else
    play_snd_cb(snd);
#endif
}
