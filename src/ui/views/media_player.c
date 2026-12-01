#include "ui/internal.h"
#include <stdio.h>

static GtkMediaStream *g_playing_audio = NULL;
typedef struct { GtkMediaStream *ms; GtkWidget *btn, *col; char path[512]; } aud_ctx_t;

static void on_aud_free(gpointer d) {
    aud_ctx_t *c = d;
    if (c->ms) {
        if (g_playing_audio == c->ms) g_playing_audio = NULL;
        gtk_media_stream_set_playing(c->ms, FALSE);
        g_object_unref(c->ms);
    }
    free(c);
}

static void on_aud_state(GObject *o, GParamSpec *p, gpointer d) {
    (void)p;
    GtkMediaStream *ms = GTK_MEDIA_STREAM(o);
    GtkButton *b = d;
    gboolean pl = gtk_media_stream_get_playing(ms);
    gtk_button_set_icon_name(b, pl ? "media-playback-pause-symbolic" : "media-playback-start-symbolic");
    if (!pl && g_playing_audio == ms) g_playing_audio = NULL;
}

static void on_aud_time(GObject *o, GParamSpec *p, gpointer d) {
    (void)p;
    GtkMediaStream *ms = GTK_MEDIA_STREAM(o);
    GtkWidget *col = d;
    GtkProgressBar *pb = g_object_get_data(G_OBJECT(col), "pb");
    GtkLabel *tm = g_object_get_data(G_OBJECT(col), "tm");
    gint64 ts = gtk_media_stream_get_timestamp(ms), dur = gtk_media_stream_get_duration(ms);
    if (pb) gtk_progress_bar_set_fraction(pb, dur > 0 ? (double)ts / (double)dur : 0.0);
    gint64 s = (ts > 0 ? ts : dur) / G_USEC_PER_SEC;
    char buf[16]; snprintf(buf, sizeof(buf), "%d:%02d", (int)(s / 60), (int)(s % 60));
    if (tm) gtk_label_set_text(tm, buf);
}

static void on_aud_ended(GObject *o, GParamSpec *p, gpointer d) {
    (void)p; (void)d;
    GtkMediaStream *ms = GTK_MEDIA_STREAM(o);
    if (gtk_media_stream_get_ended(ms)) {
        gtk_media_stream_set_playing(ms, FALSE);
        gtk_media_stream_seek(ms, 0);
    }
}

static void on_aud_toggle(GtkButton *b, gpointer d) {
    (void)b;
    aud_ctx_t *c = d;
    if (!c->ms) {
        c->ms = gtk_media_file_new_for_filename(c->path);
        g_signal_connect_object(c->ms, "notify::playing", G_CALLBACK(on_aud_state), c->btn, 0);
        g_signal_connect_object(c->ms, "notify::timestamp", G_CALLBACK(on_aud_time), c->col, 0);
        g_signal_connect_object(c->ms, "notify::duration", G_CALLBACK(on_aud_time), c->col, 0);
        g_signal_connect_object(c->ms, "notify::ended", G_CALLBACK(on_aud_ended), c->btn, 0);
    }
    gboolean play = !gtk_media_stream_get_playing(c->ms);
    if (play && g_playing_audio && g_playing_audio != c->ms)
        gtk_media_stream_set_playing(g_playing_audio, FALSE);
    if (play) g_playing_audio = c->ms;
    gtk_media_stream_set_playing(c->ms, play);
}

GtkWidget *ui_make_audio_player(const char *path, const char *pp_path) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_size_request(row, 230, -1);
    aud_ctx_t *c = calloc(1, sizeof(*c));
    snprintf(c->path, sizeof(c->path), "%s", path);
    g_object_set_data_full(G_OBJECT(row), "actx", c, on_aud_free);
    GtkWidget *b = gtk_button_new_from_icon_name("media-playback-start-symbolic");
    gtk_widget_add_css_class(b, "icon-btn"); c->btn = b;
    g_signal_connect(b, "clicked", G_CALLBACK(on_aud_toggle), c);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_widget_set_hexpand(col, TRUE); gtk_widget_set_valign(col, GTK_ALIGN_CENTER); c->col = col;
    GtkWidget *pb = gtk_progress_bar_new(), *tm = gtk_label_new("0:00");
    gtk_widget_add_css_class(tm, "bubble-time"); gtk_label_set_xalign(GTK_LABEL(tm), 0.0f);
    g_object_set_data(G_OBJECT(col), "pb", pb); g_object_set_data(G_OBJECT(col), "tm", tm);
    gtk_box_append(GTK_BOX(col), pb); gtk_box_append(GTK_BOX(col), tm);
    GtkWidget *ov = gtk_overlay_new(), *mic = gtk_image_new_from_icon_name("audio-input-microphone-symbolic");
    gtk_widget_add_css_class(mic, "ptt-mic-badge");
    gtk_widget_set_halign(mic, GTK_ALIGN_START); gtk_widget_set_valign(mic, GTK_ALIGN_END);
    gtk_overlay_set_child(GTK_OVERLAY(ov), ui_make_avatar(pp_path, 38));
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), mic);
    gtk_box_append(GTK_BOX(row), b); gtk_box_append(GTK_BOX(row), col); gtk_box_append(GTK_BOX(row), ov);
    return row;
}

void ui_play_notif_sound(void) {
    static GtkMediaStream *snd = NULL;
    if (!snd) {
        if (!g_file_test("assets/notification.mp3", G_FILE_TEST_EXISTS)) return;
        snd = gtk_media_file_new_for_filename("assets/notification.mp3");
    }
    gtk_media_stream_seek(snd, 0);
    gtk_media_stream_set_playing(snd, TRUE);
}
