#include "ui/internal.h"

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

GtkWidget *ui_build_chat_view(void) {
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_widget_add_css_class(sw, "wa-chat-bg");
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_widget_set_hexpand(sw, TRUE);
    g_ui.sw_chat = GTK_SCROLLED_WINDOW(sw);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 12);
    gtk_widget_set_margin_start(box, 24); gtk_widget_set_margin_end(box, 24);
    g_ui.box_chat = GTK_BOX(box);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    return sw;
}

void ui_render_messages(void) {
    if (!g_ui.box_chat) return;
    for (GtkWidget *c = gtk_widget_get_first_child(GTK_WIDGET(g_ui.box_chat)); c;) {
        GtkWidget *nx = gtk_widget_get_next_sibling(c);
        gtk_box_remove(g_ui.box_chat, c);
        c = nx;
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

        GtkWidget *bubble = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_add_css_class(bubble, msgs[i].from_me ? "bubble-me" : "bubble-them");
        gtk_widget_set_halign(bubble, msgs[i].from_me ? GTK_ALIGN_END : GTK_ALIGN_START);
        if (msgs[i].from_me) gtk_widget_set_margin_start(bubble, 96);
        else gtk_widget_set_margin_end(bubble, 96);

        GtkWidget *lbl_txt = gtk_label_new(msgs[i].text);
        gtk_widget_add_css_class(lbl_txt, "bubble-text");
        gtk_label_set_wrap(GTK_LABEL(lbl_txt), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(lbl_txt), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(lbl_txt), 54);
        gtk_label_set_xalign(GTK_LABEL(lbl_txt), 0.0f);
        gtk_label_set_selectable(GTK_LABEL(lbl_txt), TRUE);

        GtkWidget *lbl_ts = gtk_label_new(tstr);
        gtk_widget_add_css_class(lbl_ts, "bubble-time");
        gtk_widget_set_valign(lbl_ts, GTK_ALIGN_END);

        gtk_box_append(GTK_BOX(bubble), lbl_txt);
        gtk_box_append(GTK_BOX(bubble), lbl_ts);
        gtk_box_append(g_ui.box_chat, bubble);
    }
    free(msgs);
    g_idle_add(scroll_chat_bottom, NULL);
}

void ui_select_chat(const char *jid) {
    if (!jid || !jid[0]) return;
    snprintf(g_ui.active_jid, sizeof(g_ui.active_jid), "%s", jid);
    ui_update_chat_header();
    ui_render_messages();
}
