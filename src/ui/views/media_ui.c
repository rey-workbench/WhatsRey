#include "ui/internal.h"
#ifndef _WIN32
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t g_rec_pid = 0;
static guint g_rec_timer = 0;
static int g_rec_ticks = 0;
static GtkWidget *g_rec_bar = NULL, *g_comp_pill = NULL, *g_rec_wave = NULL;
static GtkLabel *g_rec_lbl = NULL;
static const char VN_TMP_PATH[] = "/tmp/whatsrey_vn.ogg";

static void draw_rec_wave(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer d) {
    (void)a; (void)d;
    int bars = 26; double gap = (double)w / bars, cy = h / 2.0;
    for (int i = 0; i < bars; ++i) {
        int p = (g_rec_ticks + i * 3) % 10;
        int tri = p < 5 ? p : 10 - p;
        double bh = 3.0 + (i < (g_rec_ticks % bars) + 4 ? (tri / 5.0) * (h * 0.42) : 0.0);
        cairo_set_source_rgba(cr, 0.68, 0.73, 0.76, bh > 3.5 ? 0.9 : 0.35);
        cairo_rectangle(cr, i * gap + 1.0, cy - bh / 2.0, 2.2, bh);
        cairo_fill(cr);
    }
}

static gboolean on_rec_tick(gpointer d) {
    (void)d;
    if (g_rec_pid <= 0) { g_rec_timer = 0; return G_SOURCE_REMOVE; }
    g_rec_ticks++;
    int sec = g_rec_ticks / 4;
    char buf[16]; snprintf(buf, sizeof(buf), "%d:%02d", sec / 60, sec % 60);
    if (g_rec_lbl) gtk_label_set_text(g_rec_lbl, buf);
    if (g_rec_wave) gtk_widget_queue_draw(g_rec_wave);
    return G_SOURCE_CONTINUE;
}

static void stop_rec(int send) {
    if (g_rec_pid > 0) { kill(g_rec_pid, SIGINT); waitpid(g_rec_pid, NULL, 0); g_rec_pid = 0; }
    if (g_rec_timer) { g_source_remove(g_rec_timer); g_rec_timer = 0; }
    if (g_rec_bar) gtk_widget_set_visible(g_rec_bar, FALSE);
    if (g_comp_pill) gtk_widget_set_visible(g_comp_pill, TRUE);
    if (send && g_ui.active_jid[0] && g_ui.media_cb && g_file_test(VN_TMP_PATH, G_FILE_TEST_EXISTS))
        g_ui.media_cb(g_ui.active_jid, VN_TMP_PATH, 1, NULL);
    else remove(VN_TMP_PATH);
}

static void on_rec_cancel(GtkButton *b, gpointer d) { (void)b; (void)d; stop_rec(0); }
static void on_rec_send(GtkButton *b, gpointer d) { (void)b; (void)d; stop_rec(1); }

GtkWidget *ui_build_rec_bar(GtkWidget *pill) {
    g_comp_pill = pill;
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(bar, "wa-composer"); gtk_widget_set_hexpand(bar, TRUE);
    gtk_widget_set_visible(bar, FALSE);
    GtkWidget *sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_set_hexpand(sp, TRUE);
    GtkWidget *del = gtk_button_new_from_icon_name("user-trash-symbolic");
    gtk_widget_add_css_class(del, "icon-btn"); gtk_widget_set_tooltip_text(del, "Batal");
    g_signal_connect(del, "clicked", G_CALLBACK(on_rec_cancel), NULL);
    GtkWidget *dot = gtk_label_new("\xE2\x97\x8F"); gtk_widget_add_css_class(dot, "rec-dot");
    GtkWidget *tm = gtk_label_new("0:00"); gtk_widget_add_css_class(tm, "bubble-text");
    GtkWidget *wv = gtk_drawing_area_new(); gtk_widget_set_size_request(wv, 130, 26);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(wv), draw_rec_wave, NULL, NULL);
    GtkWidget *snd = gtk_button_new_from_icon_name("mail-send-symbolic");
    gtk_widget_add_css_class(snd, "send-btn"); gtk_widget_set_tooltip_text(snd, "Kirim Voice Note");
    g_signal_connect(snd, "clicked", G_CALLBACK(on_rec_send), NULL);
    gtk_box_append(GTK_BOX(bar), sp); gtk_box_append(GTK_BOX(bar), del);
    gtk_box_append(GTK_BOX(bar), dot); gtk_box_append(GTK_BOX(bar), tm);
    gtk_box_append(GTK_BOX(bar), wv); gtk_box_append(GTK_BOX(bar), snd);
    g_rec_bar = bar; g_rec_lbl = GTK_LABEL(tm); g_rec_wave = wv;
    return bar;
}

void ui_on_voice_clicked(GtkButton *btn, gpointer data) {
    (void)btn; (void)data;
    if (!g_ui.active_jid[0] || !g_ui.media_cb) return;
    if (g_rec_pid > 0) { stop_rec(1); return; }
    remove(VN_TMP_PATH);
    pid_t pid = fork();
    if (pid == 0) {
        execlp("parecord", "parecord", "--file-format=ogg", "--channels=1", "--rate=16000", VN_TMP_PATH, (char *)NULL);
        execlp("arecord", "arecord", "-f", "cd", VN_TMP_PATH, (char *)NULL);
        _exit(127);
    }
    if (pid > 0) {
        g_rec_pid = pid; g_rec_ticks = 0;
        if (g_rec_lbl) gtk_label_set_text(g_rec_lbl, "0:00");
        if (g_comp_pill) gtk_widget_set_visible(g_comp_pill, FALSE);
        if (g_rec_bar) gtk_widget_set_visible(g_rec_bar, TRUE);
        g_rec_timer = g_timeout_add(250, on_rec_tick, NULL);
    }
}
#endif
