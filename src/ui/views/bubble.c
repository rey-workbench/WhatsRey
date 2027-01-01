#include "ui/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

GtkWidget *ui_make_doc_card(const char *raw) {
    const char *sep = strstr(raw, " | ");
    char fname[128], sub[96] = "Dokumen";
    if (sep) {
        size_t n = (size_t)(sep - raw) < sizeof(fname) - 1 ? (size_t)(sep - raw) : sizeof(fname) - 1;
        memcpy(fname, raw, n); fname[n] = '\0'; snprintf(sub, sizeof(sub), "%s", sep + 3);
    } else snprintf(fname, sizeof(fname), "%s", raw);
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(card, "doc-card");
    GtkWidget *ico = gtk_image_new_from_icon_name("text-x-generic-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(ico), 28);
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *l1 = gtk_label_new(fname), *l2 = gtk_label_new(sub);
    gtk_widget_add_css_class(l1, "contact-name"); gtk_widget_add_css_class(l2, "contact-time");
    gtk_label_set_xalign(GTK_LABEL(l1), 0.0f); gtk_label_set_xalign(GTK_LABEL(l2), 0.0f);
    gtk_box_append(GTK_BOX(vb), l1); gtk_box_append(GTK_BOX(vb), l2);
    gtk_box_append(GTK_BOX(card), ico); gtk_box_append(GTK_BOX(card), vb);
    return card;
}

static void free_str(gpointer d, GClosure *c) { (void)c; free(d); }
static void on_zoom_img(GtkGestureClick *g, int n, double x, double y, gpointer d) {
    (void)n; (void)x; (void)y;
    GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
    ui_show_image_viewer(GTK_WINDOW(gtk_widget_get_root(w)), d);
}

typedef struct { GtkPicture *pic; char path[192]; int lim; } img_job_t;
static gboolean load_img_idle(gpointer d) {
    img_job_t *j = d;
    if (GTK_IS_PICTURE(j->pic) && gtk_widget_get_parent(GTK_WIDGET(j->pic))) {
        GdkTexture *t = ui_load_thumb_tex(j->path, j->lim, j->lim);
        if (t) { gtk_picture_set_paintable(j->pic, GDK_PAINTABLE(t)); gtk_widget_set_size_request(GTK_WIDGET(j->pic), gdk_texture_get_width(t), gdk_texture_get_height(t)); }
    }
    g_object_unref(j->pic); free(j); return G_SOURCE_REMOVE;
}
GtkWidget *ui_make_media_widget(const wa_chat_msg_t *m) {
    int has_f = (m->media_path[0] && g_file_test(m->media_path, G_FILE_TEST_EXISTS)), is_stk = (strncmp(m->text, "[Stiker]", 8) == 0);
    if (has_f && (strncmp(m->text, "[Gambar]", 8) == 0 || is_stk)) {
        int lim = is_stk ? 150 : 330; GdkTexture *tex = ui_peek_thumb_tex(m->media_path);
        GtkWidget *pic = tex ? gtk_picture_new_for_paintable(GDK_PAINTABLE(tex)) : gtk_picture_new();
        gtk_picture_set_content_fit(GTK_PICTURE(pic), is_stk ? GTK_CONTENT_FIT_CONTAIN : GTK_CONTENT_FIT_COVER);
        gtk_widget_set_size_request(pic, tex ? gdk_texture_get_width(tex) : (is_stk ? 150 : 300), tex ? gdk_texture_get_height(tex) : (is_stk ? 150 : 200));
        if (!tex) { img_job_t *j = calloc(1, sizeof(*j)); if (j) { j->pic = GTK_PICTURE(g_object_ref(pic)); j->lim = lim; snprintf(j->path, sizeof(j->path), "%s", m->media_path); g_idle_add(load_img_idle, j); } }
        gtk_widget_add_css_class(pic, "bubble-img"); gtk_widget_set_overflow(pic, GTK_OVERFLOW_HIDDEN);
        gtk_widget_set_cursor_from_name(pic, "pointer");
        GtkGesture *g = gtk_gesture_click_new();
        g_signal_connect_data(g, "released", G_CALLBACK(on_zoom_img), strdup(m->media_path), free_str, 0);
        gtk_widget_add_controller(pic, GTK_EVENT_CONTROLLER(g));
        return pic;
    }
    if (has_f && (strncmp(m->text, "[Video]", 7) == 0 || strncmp(m->text, "[GIF]", 5) == 0))
        return ui_make_video_player(m->media_path, strncmp(m->text, "[GIF]", 5) == 0);
    if (strncmp(m->text, "[Audio]", 7) == 0 || strncmp(m->text, "[Voice Note]", 12) == 0) {
        char pp[576]; store_jid_path("pp_", g_ui.active_jid, ".jpg", pp, sizeof(pp));
        if (has_f) return ui_make_audio_player(m->media_path, pp);
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10); gtk_widget_set_size_request(row, 230, -1);
        GtkWidget *b = gtk_button_new_from_icon_name("folder-download-symbolic");
        gtk_widget_add_css_class(b, "icon-btn");
        GtkWidget *trk = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_add_css_class(trk, "ptt-track"); gtk_widget_set_hexpand(trk, TRUE); gtk_widget_set_valign(trk, GTK_ALIGN_CENTER);
        GtkWidget *ov = gtk_overlay_new(), *mic = gtk_image_new_from_icon_name("audio-input-microphone-symbolic");
        gtk_widget_add_css_class(mic, "ptt-mic-badge"); gtk_widget_set_halign(mic, GTK_ALIGN_START); gtk_widget_set_valign(mic, GTK_ALIGN_END);
        gtk_overlay_set_child(GTK_OVERLAY(ov), ui_make_avatar(pp, 38)); gtk_overlay_add_overlay(GTK_OVERLAY(ov), mic);
        gtk_box_append(GTK_BOX(row), b); gtk_box_append(GTK_BOX(row), trk); gtk_box_append(GTK_BOX(row), ov);
        return row;
    }
    return NULL;
}

void ui_set_composer_mode(int mode, const char *msg_id, int from_me, const char *preview) {
    g_ui.reply_id[0] = '\0'; g_ui.edit_id[0] = '\0'; g_ui.reply_from_me = from_me;
    if (mode == 1 && msg_id) snprintf(g_ui.reply_id, sizeof(g_ui.reply_id), "%s", msg_id);
    if (mode == 3 && msg_id) snprintf(g_ui.edit_id, sizeof(g_ui.edit_id), "%s", msg_id);
    if (!g_ui.box_reply_bar || !g_ui.lbl_reply_bar) return;
    if (mode == 0) { gtk_widget_set_visible(g_ui.box_reply_bar, FALSE); return; }
    GtkWidget *tit = g_object_get_data(G_OBJECT(g_ui.box_reply_bar), "rtit");
    GtkWidget *bar = g_object_get_data(G_OBJECT(g_ui.box_reply_bar), "rbar");
    int me_accent = (mode == 3 || from_me);
    if (bar) { if (me_accent) gtk_widget_add_css_class(bar, "wa-reply-me"); else gtk_widget_remove_css_class(bar, "wa-reply-me"); }
    if (tit) {
        char who[128] = "Anda";
        if (mode == 3) snprintf(who, sizeof(who), "Edit pesan");
        else if (!from_me && store_get_contact_name(g_ui.active_jid, who, sizeof(who)) != 0)
            ui_format_jid(g_ui.active_jid, who, sizeof(who));
        gtk_label_set_text(GTK_LABEL(tit), who);
        if (me_accent) gtk_widget_add_css_class(tit, "reply-title-me"); else gtk_widget_remove_css_class(tit, "reply-title-me");
    }
    gtk_label_set_text(g_ui.lbl_reply_bar, preview ? preview : "");
    gtk_widget_set_visible(g_ui.box_reply_bar, TRUE);
    if (mode == 3 && g_ui.ent_msg && preview)
        gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_ui.ent_msg)), preview, -1);
    if (g_ui.ent_msg) gtk_widget_grab_focus(g_ui.ent_msg);
}
