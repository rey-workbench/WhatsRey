#include "ui/internal.h"
#ifndef _WIN32
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
typedef struct { GtkPicture *pic; GdkTexture *tex; } vframe_t;
typedef struct { GtkPicture *pic; char path[512], th[520]; int mw, mh; } vpost_t;
static gboolean on_vid_frame(gpointer d) {
    vframe_t *vf = d;
    gtk_picture_set_paintable(vf->pic, GDK_PAINTABLE(vf->tex));
    g_object_unref(vf->tex); g_object_unref(vf->pic); free(vf); return G_SOURCE_REMOVE;
}
static int read_exact(int fd, uint8_t *buf, size_t n, volatile int *stop) {
    size_t got = 0;
    while (got < n && !*stop) {
        ssize_t r = read(fd, buf + got, n - got);
        if (r <= 0) return -1;
        got += (size_t)r;
    }
    return *stop ? -1 : 0;
}
static int read_ppm_hdr(int fd, int *w, int *h, volatile int *stop) {
    char hdr[64]; size_t pos = 0; int nl = 0, maxv = 0;
    while (pos < sizeof(hdr) - 1 && !*stop) {
        char c; if (read(fd, &c, 1) <= 0) return -1;
        hdr[pos++] = c; if (c == '\n' && ++nl == 3) break;
    }
    hdr[pos] = '\0';
    return (sscanf(hdr, "P6 %d %d %d", w, h, &maxv) == 3 && *w > 0 && *h > 0 && *w <= 1920 && *h <= 1920) ? 0 : -1;
}
int ui_vid_read_frame(int fd, GtkPicture *pic, volatile int *stop) {
    int w = 0, h = 0;
    if (read_ppm_hdr(fd, &w, &h, stop) != 0) return -1;
    size_t sz = (size_t)w * (size_t)h * 3;
    uint8_t *rgb = malloc(sz);
    if (!rgb || read_exact(fd, rgb, sz, stop) != 0) { free(rgb); return -1; }
    GBytes *gb = g_bytes_new_take(rgb, sz);
    vframe_t *vf = malloc(sizeof(*vf)); vf->pic = g_object_ref(pic);
    vf->tex = gdk_memory_texture_new(w, h, GDK_MEMORY_R8G8B8, gb, (gsize)w * 3);
    g_bytes_unref(gb); g_idle_add(on_vid_frame, vf); return 0;
}
static void devnull(int mask) {
    int dn = open("/dev/null", O_RDWR); if (dn < 0) return;
    if (mask & 1) dup2(dn, STDIN_FILENO);
    if (mask & 2) dup2(dn, STDOUT_FILENO);
    if (mask & 4) dup2(dn, STDERR_FILENO);
    close(dn);
}
int ui_vid_spawn(const char *path, int mw, int mh, int muted, int loop, pid_t *vp, pid_t *ap) {
    int pfd[2]; if (pipe(pfd) != 0) return -1;
    char vf[128];
    snprintf(vf, sizeof(vf), "fps=15,scale=%d:%d:force_original_aspect_ratio=decrease,pad=ceil(iw/2)*2:ceil(ih/2)*2", mw, mh);
    if ((*vp = fork()) == 0) {
        dup2(pfd[1], STDOUT_FILENO); close(pfd[0]); close(pfd[1]); devnull(5);
        if (loop) execlp("ffmpeg", "ffmpeg", "-nostdin", "-re", "-stream_loop", "-1", "-loglevel", "quiet", "-i", path, "-vf", vf, "-f", "image2pipe", "-vcodec", "ppm", "-", (char *)NULL);
        else execlp("ffmpeg", "ffmpeg", "-nostdin", "-re", "-loglevel", "quiet", "-i", path, "-vf", vf, "-f", "image2pipe", "-vcodec", "ppm", "-", (char *)NULL);
        _exit(127);
    }
    close(pfd[1]); *ap = 0;
    if (!muted && (*ap = fork()) == 0) {
        devnull(7); execlp("ffplay", "ffplay", "-nodisp", "-autoexit", "-loglevel", "quiet", "-vn", path, (char *)NULL); _exit(127);
    }
    return pfd[0];
}
static gboolean on_poster_done(gpointer d) {
    vpost_t *vp = d;
    GdkTexture *t = ui_load_thumb_tex(vp->th, vp->mw, vp->mh);
    if (t && GTK_IS_PICTURE(vp->pic)) {
        gtk_picture_set_paintable(vp->pic, GDK_PAINTABLE(t));
        if (vp->mw <= 240) gtk_widget_set_size_request(GTK_WIDGET(vp->pic), gdk_texture_get_width(t), gdk_texture_get_height(t));
    }
    g_object_unref(vp->pic); free(vp); return G_SOURCE_REMOVE;
}
static void *poster_thr(void *arg) {
    vpost_t *vp = arg;
    pid_t p = fork();
    if (p == 0) { devnull(7); execlp("ffmpeg", "ffmpeg", "-y", "-nostdin", "-loglevel", "quiet", "-i", vp->path, "-frames:v", "1", "-vf", "scale=240:-2", vp->th, (char *)NULL); _exit(127); }
    if (p > 0) waitpid(p, NULL, 0);
    g_idle_add(on_poster_done, vp); return NULL;
}
void ui_vid_poster_async(const char *path, GtkPicture *pic, int mw, int mh) {
    char th[520]; snprintf(th, sizeof(th), "%s.jpg", path);
    if (g_file_test(th, G_FILE_TEST_EXISTS)) {
        GdkTexture *t = ui_load_thumb_tex(th, mw, mh);
        if (t) {
            gtk_picture_set_paintable(pic, GDK_PAINTABLE(t));
            if (mw <= 240) gtk_widget_set_size_request(GTK_WIDGET(pic), gdk_texture_get_width(t), gdk_texture_get_height(t));
        }
        return;
    }
    vpost_t *vp = calloc(1, sizeof(*vp)); if (!vp) return;
    vp->pic = g_object_ref(pic); vp->mw = mw; vp->mh = mh;
    snprintf(vp->path, sizeof(vp->path), "%s", path); snprintf(vp->th, sizeof(vp->th), "%s", th);
    pthread_t thd; if (pthread_create(&thd, NULL, poster_thr, vp) == 0) pthread_detach(thd);
    else { g_object_unref(vp->pic); free(vp); }
}
#endif
