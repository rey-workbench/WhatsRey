#include "ui/internal.h"

static GtkWidget *g_btn_mic = NULL, *g_btn_send = NULL;

static void on_msg_changed(GtkEditable *ed, gpointer data) {
    (void)data;
    const char *t = gtk_editable_get_text(ed);
    int has_txt = (t && t[0] != '\0');
    if (g_btn_mic) gtk_widget_set_visible(g_btn_mic, !has_txt);
    if (g_btn_send) gtk_widget_set_visible(g_btn_send, has_txt);
}

GtkWidget *ui_build_composer(void) {
    GtkWidget *wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(wrap, "wa-composer-wrap");

    GtkWidget *pill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(pill, "wa-composer");
    gtk_widget_set_hexpand(pill, TRUE);

    GtkWidget *btn_att = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(btn_att), "mail-attachment-symbolic");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(btn_att), ui_build_attach_popover());
    gtk_widget_add_css_class(btn_att, "icon-btn");
    gtk_widget_set_tooltip_text(btn_att, "Lampirkan");

    GtkWidget *btn_emo = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(btn_emo), "face-smile-symbolic");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(btn_emo), ui_build_emoji_popover());
    gtk_widget_add_css_class(btn_emo, "icon-btn");
    gtk_widget_set_tooltip_text(btn_emo, "Emoji");

    GtkWidget *entry = gtk_entry_new();
    gtk_widget_add_css_class(entry, "wa-input");
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Ketik pesan");
    gtk_widget_set_hexpand(entry, TRUE);
    g_signal_connect(entry, "activate", G_CALLBACK(ui_on_msg_activate), NULL);
    g_signal_connect(entry, "changed", G_CALLBACK(on_msg_changed), NULL);
    g_ui.ent_msg = GTK_ENTRY(entry);

    GtkWidget *btn_mic = gtk_button_new_from_icon_name("audio-input-microphone-symbolic");
    gtk_widget_add_css_class(btn_mic, "icon-btn");
    gtk_widget_set_tooltip_text(btn_mic, "Rekam / Kirim Voice Note");
    g_signal_connect(btn_mic, "clicked", G_CALLBACK(ui_on_voice_clicked), NULL);
    g_btn_mic = btn_mic;

    GtkWidget *btn_send = gtk_button_new_from_icon_name("mail-send-symbolic");
    gtk_widget_add_css_class(btn_send, "send-btn");
    gtk_widget_set_tooltip_text(btn_send, "Kirim");
    gtk_widget_set_visible(btn_send, FALSE);
    g_signal_connect(btn_send, "clicked", G_CALLBACK(ui_on_send_btn), NULL);
    g_btn_send = btn_send;

    gtk_box_append(GTK_BOX(pill), btn_att); gtk_box_append(GTK_BOX(pill), btn_emo);
    gtk_box_append(GTK_BOX(pill), entry);
    gtk_box_append(GTK_BOX(pill), btn_mic); gtk_box_append(GTK_BOX(pill), btn_send);
    gtk_box_append(GTK_BOX(wrap), pill);
    return wrap;
}
