#include "ui/internal.h"
#ifndef _WIN32
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    GtkWidget *ov, *pic, *bplay, *bmute, *bfs, *fs_win;
    char path[512];
    int mw, mh, fd, running, muted;
    pid_t vpid, apid;
    volatile int stop;
    pthread_t th;
} vid_ctx_t;

static gboolean on_vid_eof(gpointer d) {
    GtkWidget *b = d;
    gtk_button_set_icon_name(GTK_BUTTON(b), "media-playback-start-symbolic");
    g_object_unref(b); return G_SOURCE_REMOVE;
}

static void *vid_reader(void *arg) {
    vid_ctx_t *ctx = arg;
    while (!ctx->stop && ui_vid_read_frame(ctx->fd, GTK_PICTURE(ctx->pic), &ctx->stop) == 0) {}
    if (!ctx->stop) {
        if (ctx->vpid > 0) { waitpid(ctx->vpid, NULL, 0); ctx->vpid = 0; }
        if (ctx->apid > 0) { kill(ctx->apid, SIGKILL); waitpid(ctx->apid, NULL, 0); ctx->apid = 0; }
        ctx->running = 0; g_idle_add(on_vid_eof, g_object_ref(ctx->bplay));
    }
    return NULL;
}

static void stop_vid(vid_ctx_t *ctx) {
    if (!ctx->running) return;
    ctx->stop = 1;
    if (ctx->vpid > 0) { kill(ctx->vpid, SIGKILL); waitpid(ctx->vpid, NULL, 0); ctx->vpid = 0; }
    if (ctx->apid > 0) { kill(ctx->apid, SIGKILL); waitpid(ctx->apid, NULL, 0); ctx->apid = 0; }
    if (ctx->fd >= 0) { close(ctx->fd); ctx->fd = -1; }
    pthread_join(ctx->th, NULL); ctx->running = 0;
    gtk_button_set_icon_name(GTK_BUTTON(ctx->bplay), "media-playback-start-symbolic");
}

static void on_vid_free(gpointer d) { stop_vid(d); free(d); }

static void start_vid(vid_ctx_t *ctx) {
    if (ctx->running) return;
    ctx->stop = 0;
    ctx->fd = ui_vid_spawn(ctx->path, ctx->mw, ctx->mh, ctx->muted, &ctx->vpid, &ctx->apid);
    if (ctx->fd < 0) return;
    ctx->running = 1;
    gtk_button_set_icon_name(GTK_BUTTON(ctx->bplay), "media-playback-stop-symbolic");
    pthread_create(&ctx->th, NULL, vid_reader, ctx);
}

static void on_play(GtkButton *b, gpointer d) { (void)b; vid_ctx_t *c = d; if (c->running) stop_vid(c); else start_vid(c); }

static void on_mute(GtkButton *b, gpointer d) {
    (void)b; vid_ctx_t *c = d; c->muted = !c->muted;
    gtk_button_set_icon_name(GTK_BUTTON(c->bmute), c->muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic");
    if (c->muted && c->apid > 0) { kill(c->apid, SIGKILL); waitpid(c->apid, NULL, 0); c->apid = 0; }
}

static GtkWidget *make_vid_view(const char *path, int mw, int mh, GtkWidget *fs_win);
static void on_fs(GtkButton *b, gpointer d) {
    (void)b; vid_ctx_t *c = d;
    if (c->fs_win) { gtk_window_destroy(GTK_WINDOW(c->fs_win)); return; }
    stop_vid(c);
    GtkWidget *w = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(w), "Video"); gtk_window_fullscreen(GTK_WINDOW(w));
    gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(gtk_widget_get_root(c->ov)));
    gtk_window_set_modal(GTK_WINDOW(w), TRUE);
    gtk_window_set_child(GTK_WINDOW(w), make_vid_view(c->path, 960, 540, w));
    gtk_window_present(GTK_WINDOW(w));
}

static GtkWidget *make_vid_view(const char *path, int mw, int mh, GtkWidget *fs_win) {
    vid_ctx_t *ctx = calloc(1, sizeof(*ctx));
    ctx->fd = -1; ctx->mw = mw; ctx->mh = mh; ctx->fs_win = fs_win;
    snprintf(ctx->path, sizeof(ctx->path), "%s", path);
    char th[520]; snprintf(th, sizeof(th), "%s.jpg", path);
    if (!g_file_test(th, G_FILE_TEST_EXISTS)) {
        pid_t p = fork();
        if (p == 0) { execlp("ffmpeg", "ffmpeg", "-y", "-loglevel", "quiet", "-i", path, "-frames:v", "1", "-vf", "scale=240:-2", th, (char *)NULL); _exit(127); }
        if (p > 0) waitpid(p, NULL, 0);
    }
    GdkTexture *tex = ui_load_thumb_tex(th, mw, mh);
    ctx->pic = tex ? gtk_picture_new_for_paintable(GDK_PAINTABLE(tex)) : gtk_picture_new();
    if (!fs_win) gtk_widget_set_size_request(ctx->pic, tex ? gdk_texture_get_width(tex) : mw, tex ? gdk_texture_get_height(tex) : mh);
    gtk_widget_add_css_class(ctx->pic, "bubble-img"); gtk_widget_set_overflow(ctx->pic, GTK_OVERFLOW_HIDDEN);
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_add_css_class(bar, "vid-bar"); gtk_widget_set_halign(bar, GTK_ALIGN_CENTER); gtk_widget_set_valign(bar, GTK_ALIGN_END);
    ctx->bplay = gtk_button_new_from_icon_name("media-playback-start-symbolic"); gtk_widget_add_css_class(ctx->bplay, "icon-btn");
    ctx->bmute = gtk_button_new_from_icon_name("audio-volume-high-symbolic"); gtk_widget_add_css_class(ctx->bmute, "icon-btn");
    ctx->bfs = gtk_button_new_from_icon_name(fs_win ? "view-restore-symbolic" : "view-fullscreen-symbolic"); gtk_widget_add_css_class(ctx->bfs, "icon-btn");
    g_signal_connect(ctx->bplay, "clicked", G_CALLBACK(on_play), ctx); g_signal_connect(ctx->bmute, "clicked", G_CALLBACK(on_mute), ctx);
    g_signal_connect(ctx->bfs, "clicked", G_CALLBACK(on_fs), ctx);
    gtk_box_append(GTK_BOX(bar), ctx->bplay); gtk_box_append(GTK_BOX(bar), ctx->bmute); gtk_box_append(GTK_BOX(bar), ctx->bfs);
    ctx->ov = gtk_overlay_new(); gtk_overlay_set_child(GTK_OVERLAY(ctx->ov), ctx->pic); gtk_overlay_add_overlay(GTK_OVERLAY(ctx->ov), bar);
    g_object_set_data_full(G_OBJECT(ctx->ov), "vctx", ctx, on_vid_free);
    if (fs_win) start_vid(ctx);
    return ctx->ov;
}
GtkWidget *ui_make_video_player(const char *path) { return make_vid_view(path, 240, 170, NULL); }
#else
GtkWidget *ui_make_video_player(const char *path) { GtkWidget *v = gtk_video_new_for_filename(path); gtk_widget_set_size_request(v, 240, 170); return v; }
#endif
