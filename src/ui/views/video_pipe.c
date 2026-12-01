#include "ui/internal.h"
#ifndef _WIN32
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct { GtkPicture *pic; GdkTexture *tex; } vframe_t;

static gboolean on_vid_frame(gpointer d) {
    vframe_t *vf = d;
    gtk_picture_set_paintable(vf->pic, GDK_PAINTABLE(vf->tex));
    g_object_unref(vf->tex); g_object_unref(vf->pic); free(vf);
    return G_SOURCE_REMOVE;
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
        char c;
        if (read(fd, &c, 1) <= 0) return -1;
        hdr[pos++] = c;
        if (c == '\n' && ++nl == 3) break;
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
    vframe_t *vf = malloc(sizeof(*vf));
    vf->pic = g_object_ref(pic);
    vf->tex = gdk_memory_texture_new(w, h, GDK_MEMORY_R8G8B8, gb, (gsize)w * 3);
    g_bytes_unref(gb);
    g_idle_add(on_vid_frame, vf);
    return 0;
}

static void devnull(int mask) {
    int dn = open("/dev/null", O_RDWR); if (dn < 0) return;
    if (mask & 1) dup2(dn, STDIN_FILENO);
    if (mask & 2) dup2(dn, STDOUT_FILENO);
    if (mask & 4) dup2(dn, STDERR_FILENO);
    close(dn);
}

int ui_vid_spawn(const char *path, int mw, int mh, int muted, pid_t *vp, pid_t *ap) {
    int pfd[2]; if (pipe(pfd) != 0) return -1;
    char vf[128];
    snprintf(vf, sizeof(vf), "fps=15,scale=%d:%d:force_original_aspect_ratio=decrease,pad=ceil(iw/2)*2:ceil(ih/2)*2", mw, mh);
    if ((*vp = fork()) == 0) {
        dup2(pfd[1], STDOUT_FILENO); close(pfd[0]); close(pfd[1]); devnull(5);
        execlp("ffmpeg", "ffmpeg", "-nostdin", "-re", "-loglevel", "quiet", "-i", path,
               "-vf", vf, "-f", "image2pipe", "-vcodec", "ppm", "-", (char *)NULL);
        _exit(127);
    }
    close(pfd[1]);
    *ap = 0;
    if (!muted && (*ap = fork()) == 0) {
        devnull(7);
        execlp("ffplay", "ffplay", "-nodisp", "-autoexit", "-loglevel", "quiet", "-vn", path, (char *)NULL);
        _exit(127);
    }
    return pfd[0];
}

GdkTexture *ui_vid_poster(const char *path, int mw, int mh) {
    char th[520]; snprintf(th, sizeof(th), "%s.jpg", path);
    if (!g_file_test(th, G_FILE_TEST_EXISTS)) {
        pid_t p = fork();
        if (p == 0) { devnull(7); execlp("ffmpeg", "ffmpeg", "-y", "-nostdin", "-loglevel", "quiet", "-i", path, "-frames:v", "1", "-vf", "scale=240:-2", th, (char *)NULL); _exit(127); }
        if (p > 0) waitpid(p, NULL, 0);
    }
    return ui_load_thumb_tex(th, mw, mh);
}
#endif
