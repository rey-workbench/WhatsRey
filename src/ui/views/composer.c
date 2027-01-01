#include "ui/internal.h"

static GtkWidget *g_btn_mic = NULL, *g_btn_send = NULL, *g_ph_lbl = NULL;

static gboolean on_tv_key(GtkEventControllerKey *c, guint kv, guint kc, GdkModifierType st, gpointer d) {
    (void)c; (void)kc; (void)d;
    if (ui_composer_shortcut(g_ui.ent_msg, kv, st)) return TRUE;
    if ((kv != GDK_KEY_Return && kv != GDK_KEY_KP_Enter) || (st & GDK_SHIFT_MASK)) return FALSE;
    return (ui_on_send_btn(NULL, NULL), TRUE);
}

static void on_msg_changed(GtkTextBuffer *tb, gpointer data) {
    (void)data;
    static int last_state = -1;
    int has_txt = gtk_text_buffer_get_char_count(tb) > 0;
    if (g_btn_mic) gtk_widget_set_visible(g_btn_mic, !has_txt);
    if (g_btn_send) gtk_widget_set_visible(g_btn_send, has_txt);
    if (g_ph_lbl) gtk_widget_set_visible(g_ph_lbl, !has_txt);
    if (g_ui.active_jid[0] && g_ui.chatstate_cb && has_txt != last_state) {
        last_state = has_txt;
        g_ui.chatstate_cb(g_ui.active_jid, has_txt);
    }
}

static void on_cancel_reply(GtkButton *b, gpointer d) { (void)b; (void)d; ui_set_composer_mode(0, NULL, 0, NULL); }

GtkWidget *ui_build_composer(void) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *rout = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(rout, "wa-reply-outer"); gtk_widget_set_visible(rout, FALSE);
    GtkWidget *rbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(rbar, "wa-reply-bar"); gtk_widget_set_hexpand(rbar, TRUE);
    GtkWidget *rcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2); gtk_widget_set_hexpand(rcol, TRUE);
    GtkWidget *rtit = gtk_label_new("Membalas"); gtk_widget_add_css_class(rtit, "reply-title"); gtk_label_set_xalign(GTK_LABEL(rtit), 0.0f);
    GtkWidget *rlbl = gtk_label_new(""); gtk_widget_add_css_class(rlbl, "reply-preview"); gtk_label_set_xalign(GTK_LABEL(rlbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(rlbl), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(rcol), rtit); gtk_box_append(GTK_BOX(rcol), rlbl);
    GtkWidget *rcls = gtk_button_new_from_icon_name("wa-close-symbolic");
    gtk_widget_add_css_class(rcls, "icon-btn"); gtk_widget_set_valign(rcls, GTK_ALIGN_CENTER);
    g_signal_connect(rcls, "clicked", G_CALLBACK(on_cancel_reply), NULL);
    gtk_box_append(GTK_BOX(rbar), rcol); gtk_box_append(GTK_BOX(rbar), rcls);
    gtk_box_append(GTK_BOX(rout), rbar);
    g_object_set_data(G_OBJECT(rout), "rtit", rtit); g_object_set_data(G_OBJECT(rout), "rbar", rbar);
    g_ui.box_reply_bar = rout; g_ui.lbl_reply_bar = GTK_LABEL(rlbl);
    gtk_box_append(GTK_BOX(outer), rout);
    GtkWidget *wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0), *pill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(wrap, "wa-composer-wrap"); gtk_widget_add_css_class(pill, "wa-composer"); gtk_widget_set_hexpand(pill, TRUE);
    GtkWidget *btn_att = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(btn_att), "wa-attach-symbolic");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(btn_att), ui_build_attach_popover());
    gtk_widget_add_css_class(btn_att, "icon-btn");
    gtk_widget_set_tooltip_text(btn_att, "Lampirkan"); gtk_widget_set_valign(btn_att, GTK_ALIGN_CENTER);
    GtkWidget *btn_emo = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(btn_emo), "wa-sticker-smiley-symbolic");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(btn_emo), ui_build_emoji_popover());
    gtk_widget_add_css_class(btn_emo, "icon-btn");
    gtk_widget_set_tooltip_text(btn_emo, "Emoji"); gtk_widget_set_valign(btn_emo, GTK_ALIGN_CENTER);
    GtkWidget *tv = gtk_text_view_new(), *sw = gtk_scrolled_window_new();
    gtk_widget_add_css_class(tv, "wa-input");
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tv), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(tv), 6); gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(tv), 6);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_EXTERNAL);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 96);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), tv); gtk_widget_set_hexpand(sw, TRUE);
    GtkWidget *iov = gtk_overlay_new(); gtk_widget_set_hexpand(iov, TRUE); gtk_widget_set_valign(iov, GTK_ALIGN_CENTER); gtk_overlay_set_child(GTK_OVERLAY(iov), sw);
    g_ph_lbl = gtk_label_new("Ketik pesan"); gtk_widget_add_css_class(g_ph_lbl, "wa-ph"); gtk_widget_set_halign(g_ph_lbl, GTK_ALIGN_START); gtk_widget_set_valign(g_ph_lbl, GTK_ALIGN_CENTER); gtk_widget_set_can_target(g_ph_lbl, FALSE); gtk_overlay_add_overlay(GTK_OVERLAY(iov), g_ph_lbl);
    GtkEventController *kc = gtk_event_controller_key_new();
    g_signal_connect(kc, "key-pressed", G_CALLBACK(on_tv_key), NULL);
    gtk_widget_add_controller(tv, kc);
    g_signal_connect(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), "changed", G_CALLBACK(on_msg_changed), NULL);
    g_ui.ent_msg = tv;
#ifndef _WIN32
    GtkWidget *btn_mic = gtk_button_new_from_icon_name("audio-input-microphone-symbolic");
    gtk_widget_add_css_class(btn_mic, "icon-btn");
    gtk_widget_set_tooltip_text(btn_mic, "Rekam / Kirim Voice Note"); gtk_widget_set_valign(btn_mic, GTK_ALIGN_CENTER);
    g_signal_connect(btn_mic, "clicked", G_CALLBACK(ui_on_voice_clicked), NULL);
    g_btn_mic = btn_mic;
#endif
    GtkWidget *btn_send = gtk_button_new_from_icon_name("wa-send-symbolic");
    gtk_widget_add_css_class(btn_send, "send-btn");
    gtk_widget_set_tooltip_text(btn_send, "Kirim");
    gtk_widget_set_visible(btn_send, FALSE); gtk_widget_set_valign(btn_send, GTK_ALIGN_CENTER);
    g_signal_connect(btn_send, "clicked", G_CALLBACK(ui_on_send_btn), NULL);
    g_btn_send = btn_send;

    gtk_box_append(GTK_BOX(pill), btn_att); gtk_box_append(GTK_BOX(pill), btn_emo); gtk_box_append(GTK_BOX(pill), iov);
#ifndef _WIN32
    gtk_box_append(GTK_BOX(pill), btn_mic);
#endif
    gtk_box_append(GTK_BOX(pill), btn_send);
    gtk_box_append(GTK_BOX(wrap), pill);
#ifndef _WIN32
    gtk_box_append(GTK_BOX(wrap), ui_build_rec_bar(pill));
#endif
    gtk_box_append(GTK_BOX(outer), wrap); ui_attach_drop_target(outer);
    return outer;
}
