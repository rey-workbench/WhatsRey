#include "ui/internal.h"
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>

static int g_rec_on = 0, g_rec_ticks = 0;
static guint g_rec_timer = 0;
static GtkWidget *g_rec_bar = NULL, *g_comp_pill = NULL;
static GtkLabel *g_rec_lbl = NULL;
static char g_vn_path[512] = {0};

static gboolean on_rec_tick(gpointer d) {
    (void)d;
    if (!g_rec_on) { g_rec_timer = 0; return G_SOURCE_REMOVE; }
    int sec = ++g_rec_ticks / 4;
    char buf[16]; snprintf(buf, sizeof(buf), "%d:%02d", sec / 60, sec % 60);
    if (g_rec_lbl) gtk_label_set_text(g_rec_lbl, buf);
    return G_SOURCE_CONTINUE;
}

static void stop_rec(int send) {
    if (g_rec_on) {
        mciSendStringA("stop wn", NULL, 0, NULL);
        if (send && g_vn_path[0]) {
            char cmd[600]; snprintf(cmd, sizeof(cmd), "save wn \"%s\"", g_vn_path);
            mciSendStringA(cmd, NULL, 0, NULL);
        }
        mciSendStringA("close wn", NULL, 0, NULL);
        g_rec_on = 0;
    }
    if (g_rec_timer) { g_source_remove(g_rec_timer); g_rec_timer = 0; }
    if (g_rec_bar) gtk_widget_set_visible(g_rec_bar, FALSE);
    if (g_comp_pill) gtk_widget_set_visible(g_comp_pill, TRUE);
    if (send && g_ui.active_jid[0] && g_ui.media_cb && g_file_test(g_vn_path, G_FILE_TEST_EXISTS))
        g_ui.media_cb(g_ui.active_jid, g_vn_path, 1, NULL);
    else if (g_vn_path[0]) remove(g_vn_path);
}

static void on_rec_cancel(GtkButton *b, gpointer d) { (void)b; (void)d; stop_rec(0); }
static void on_rec_send(GtkButton *b, gpointer d) { (void)b; (void)d; stop_rec(1); }

GtkWidget *ui_build_rec_bar(GtkWidget *pill) {
    g_comp_pill = pill;
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(bar, "wa-composer"); gtk_widget_set_hexpand(bar, TRUE);
    gtk_widget_set_visible(bar, FALSE);
    GtkWidget *sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_set_hexpand(sp, TRUE);
    GtkWidget *del = gtk_button_new_from_icon_name("wa-delete-symbolic");
    gtk_widget_add_css_class(del, "icon-btn"); gtk_widget_set_tooltip_text(del, "Batal");
    g_signal_connect(del, "clicked", G_CALLBACK(on_rec_cancel), NULL);
    GtkWidget *dot = gtk_label_new("\xE2\x97\x8F"); gtk_widget_add_css_class(dot, "rec-dot");
    GtkWidget *tm = gtk_label_new("0:00"); gtk_widget_add_css_class(tm, "bubble-text");
    GtkWidget *snd = gtk_button_new_from_icon_name("wa-send-symbolic");
    gtk_widget_add_css_class(snd, "send-btn"); gtk_widget_set_tooltip_text(snd, "Kirim Voice Note");
    g_signal_connect(snd, "clicked", G_CALLBACK(on_rec_send), NULL);
    gtk_box_append(GTK_BOX(bar), sp); gtk_box_append(GTK_BOX(bar), del);
    gtk_box_append(GTK_BOX(bar), dot); gtk_box_append(GTK_BOX(bar), tm); gtk_box_append(GTK_BOX(bar), snd);
    g_rec_bar = bar; g_rec_lbl = GTK_LABEL(tm);
    return bar;
}

void ui_on_voice_clicked(GtkButton *btn, gpointer data) {
    (void)btn; (void)data;
    if (!g_ui.active_jid[0] || !g_ui.media_cb) return;
    if (g_rec_on) { stop_rec(1); return; }
    snprintf(g_vn_path, sizeof(g_vn_path), "%s/whatsrey_vn.wav", g_get_tmp_dir());
    remove(g_vn_path);
    if (mciSendStringA("open new type waveaudio alias wn", NULL, 0, NULL) != 0) return;
    if (mciSendStringA("record wn", NULL, 0, NULL) != 0) { mciSendStringA("close wn", NULL, 0, NULL); return; }
    g_rec_on = 1; g_rec_ticks = 0;
    if (g_rec_lbl) gtk_label_set_text(g_rec_lbl, "0:00");
    if (g_comp_pill) gtk_widget_set_visible(g_comp_pill, FALSE);
    if (g_rec_bar) gtk_widget_set_visible(g_rec_bar, TRUE);
    g_rec_timer = g_timeout_add(250, on_rec_tick, NULL);
}
#endif
