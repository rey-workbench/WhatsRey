#include "ui_internal.h"

#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static gboolean scroll_chat_bottom(gpointer data) {
    (void)data;
    if (!g_ui.sw_chat) return G_SOURCE_REMOVE;
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(g_ui.sw_chat);
    gtk_adjustment_set_value(adj, gtk_adjustment_get_upper(adj));
    return G_SOURCE_REMOVE;
}

void ui_render_chat_messages(void) {
    if (!g_ui.box_chat) return;
    GtkWidget *ch = gtk_widget_get_first_child(GTK_WIDGET(g_ui.box_chat));
    while (ch) {
        GtkWidget *nx = gtk_widget_get_next_sibling(ch);
        gtk_box_remove(g_ui.box_chat, ch);
        ch = nx;
    }
    if (!g_ui.active_jid[0]) return;

    wa_chat_msg_t *msgs = malloc(256 * sizeof(*msgs));
    if (!msgs) return;
    size_t n = store_get_messages(g_ui.active_jid, msgs, 256);
    for (size_t i = 0; i < n; ++i) {
        struct tm tm_val;
        time_t t = (time_t)msgs[i].ts;
        localtime_r(&t, &tm_val);
        char tstr[16];
        snprintf(tstr, sizeof(tstr), "%02d:%02d", tm_val.tm_hour, tm_val.tm_min);

        GtkWidget *bubble = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_add_css_class(bubble, msgs[i].from_me ? "bubble-me" : "bubble-them");
        gtk_widget_set_halign(bubble, msgs[i].from_me ? GTK_ALIGN_END : GTK_ALIGN_START);
        if (msgs[i].from_me) gtk_widget_set_margin_start(bubble, 80);
        else gtk_widget_set_margin_end(bubble, 80);

        GtkWidget *lbl_txt = gtk_label_new(msgs[i].text);
        gtk_label_set_wrap(GTK_LABEL(lbl_txt), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(lbl_txt), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(lbl_txt), 52);
        gtk_label_set_xalign(GTK_LABEL(lbl_txt), 0.0f);
        gtk_label_set_selectable(GTK_LABEL(lbl_txt), TRUE);

        GtkWidget *lbl_ts = gtk_label_new(tstr);
        gtk_widget_add_css_class(lbl_ts, "bubble-time");
        gtk_widget_set_halign(lbl_ts, GTK_ALIGN_END);

        gtk_box_append(GTK_BOX(bubble), lbl_txt);
        gtk_box_append(GTK_BOX(bubble), lbl_ts);
        gtk_box_append(g_ui.box_chat, bubble);
    }
    free(msgs);
    g_idle_add(scroll_chat_bottom, NULL);
}

void ui_update_chat_header(void) {
    if (!g_ui.lbl_chat_hdr || !g_ui.active_jid[0]) return;
    char disp[128];
    int has_name = (store_get_contact_name(g_ui.active_jid, disp, sizeof(disp)) == 0);
    if (!has_name) ui_format_jid(g_ui.active_jid, disp, sizeof(disp));
    gtk_label_set_text(g_ui.lbl_chat_hdr, disp);
    if (!has_name && g_ui.lookup_cb) g_ui.lookup_cb(g_ui.active_jid);
    if (g_ui.img_chat_hdr) {
        char pp_path[576];
        store_jid_path("pp_", g_ui.active_jid, ".jpg", pp_path, sizeof(pp_path));
        if (g_file_test(pp_path, G_FILE_TEST_EXISTS)) {
            gtk_image_set_from_file(g_ui.img_chat_hdr, pp_path);
            gtk_image_set_pixel_size(g_ui.img_chat_hdr, 36);
            gtk_widget_remove_css_class(GTK_WIDGET(g_ui.img_chat_hdr), "avatar-default");
            gtk_widget_add_css_class(GTK_WIDGET(g_ui.img_chat_hdr), "avatar");
        } else {
            gtk_image_set_from_icon_name(g_ui.img_chat_hdr, "avatar-default-symbolic");
            gtk_image_set_pixel_size(g_ui.img_chat_hdr, 20);
            gtk_widget_remove_css_class(GTK_WIDGET(g_ui.img_chat_hdr), "avatar");
            gtk_widget_add_css_class(GTK_WIDGET(g_ui.img_chat_hdr), "avatar-default");
            if (g_ui.pp_cb) g_ui.pp_cb(g_ui.active_jid);
        }
        gtk_widget_set_size_request(GTK_WIDGET(g_ui.img_chat_hdr), 36, 36);
        gtk_widget_set_visible(GTK_WIDGET(g_ui.img_chat_hdr), TRUE);
    }
}

void ui_select_chat(const char *jid) {
    if (!jid || !jid[0]) return;
    snprintf(g_ui.active_jid, sizeof(g_ui.active_jid), "%s", jid);
    ui_update_chat_header();
    ui_render_chat_messages();
}
