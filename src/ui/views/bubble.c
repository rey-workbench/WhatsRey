#include "ui/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void on_open_media(GtkButton *b, gpointer d) {
    (void)d;
    const char *path = g_object_get_data(G_OBJECT(b), "mpath");
    if (!path || !path[0]) return;
    GFile *file = g_file_new_for_path(path);
    char *uri = g_file_get_uri(file);
    g_app_info_launch_default_for_uri(uri, NULL, NULL);
    g_free(uri);
    g_object_unref(file);
}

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
    (void)n; (void)x; (void)y; const char *path = d; if (!path || !path[0]) return;
    GtkWidget *w = gtk_window_new(), *pic = gtk_picture_new_for_filename(path);
    gtk_window_set_title(GTK_WINDOW(w), "Preview"); gtk_window_set_default_size(GTK_WINDOW(w), 820, 620);
    gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(gtk_widget_get_root(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g)))));
    gtk_window_set_modal(GTK_WINDOW(w), TRUE); gtk_picture_set_can_shrink(GTK_PICTURE(pic), TRUE);
    gtk_window_set_child(GTK_WINDOW(w), pic); gtk_window_present(GTK_WINDOW(w));
}

GtkWidget *ui_make_media_widget(const wa_chat_msg_t *m) {
    int has_f = (m->media_path[0] && g_file_test(m->media_path, G_FILE_TEST_EXISTS));
    if (has_f && strncmp(m->text, "[Gambar]", 8) == 0) {
        GdkTexture *tex = ui_load_thumb_tex(m->media_path, 240, 170);
        GtkWidget *pic = tex ? gtk_picture_new_for_paintable(GDK_PAINTABLE(tex)) : gtk_picture_new_for_filename(m->media_path);
        gtk_widget_set_size_request(pic, 240, 170);
        gtk_widget_set_cursor_from_name(pic, "pointer");
        GtkGesture *g = gtk_gesture_click_new();
        g_signal_connect_data(g, "released", G_CALLBACK(on_zoom_img), strdup(m->media_path), free_str, 0);
        gtk_widget_add_controller(pic, GTK_EVENT_CONTROLLER(g));
        return pic;
    }
    if (strncmp(m->text, "[Audio]", 7) == 0 || strncmp(m->text, "[Voice Note]", 12) == 0) {
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10); gtk_widget_set_size_request(row, 230, -1);
        GtkWidget *b = gtk_button_new_from_icon_name(has_f ? "media-playback-start-symbolic" : "folder-download-symbolic");
        gtk_widget_add_css_class(b, "icon-btn");
        if (has_f) { g_object_set_data_full(G_OBJECT(b), "mpath", strdup(m->media_path), free); g_signal_connect(b, "clicked", G_CALLBACK(on_open_media), NULL); }
        GtkWidget *trk = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_add_css_class(trk, "ptt-track"); gtk_widget_set_hexpand(trk, TRUE); gtk_widget_set_valign(trk, GTK_ALIGN_CENTER);
        char pp[576]; store_jid_path("pp_", g_ui.active_jid, ".jpg", pp, sizeof(pp));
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
