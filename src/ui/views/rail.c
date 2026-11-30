#include "ui/internal.h"

static GtkWidget *make_rail_btn(const char *icon, const char *tip, int active) {
    GtkWidget *btn = gtk_button_new_from_icon_name(icon);
    gtk_widget_set_tooltip_text(btn, tip);
    gtk_widget_add_css_class(btn, "rail-btn");
    if (active) gtk_widget_add_css_class(btn, "rail-active");
    return btn;
}

GtkWidget *ui_build_rail(void) {
    GtkWidget *rail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(rail, "wa-rail");
    gtk_widget_set_size_request(rail, 56, -1);

    GtkWidget *ov = gtk_overlay_new();
    GtkWidget *btn_chat = make_rail_btn("mail-unread-symbolic", "Obrolan", 1);
    gtk_overlay_set_child(GTK_OVERLAY(ov), btn_chat);
    GtkWidget *badge = gtk_label_new("0");
    gtk_widget_add_css_class(badge, "rail-badge");
    gtk_widget_set_halign(badge, GTK_ALIGN_END);
    gtk_widget_set_valign(badge, GTK_ALIGN_START);
    gtk_widget_set_visible(badge, FALSE);
    g_ui.lbl_badge = GTK_LABEL(badge);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), badge);
    gtk_box_append(GTK_BOX(rail), ov);

    gtk_box_append(GTK_BOX(rail), make_rail_btn("call-start-symbolic", "Panggilan", 0));
    gtk_box_append(GTK_BOX(rail), make_rail_btn("emblem-synchronizing-symbolic", "Status", 0));
    gtk_box_append(GTK_BOX(rail), make_rail_btn("system-users-symbolic", "Grup", 0));

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(rail), spacer);

    GtkWidget *btn_logs = make_rail_btn("utilities-terminal-symbolic", "Protocol Logs", 0);
    g_signal_connect(btn_logs, "clicked", G_CALLBACK(ui_on_toggle_logs), NULL);
    gtk_box_append(GTK_BOX(rail), btn_logs);

    GtkWidget *btn_reset = make_rail_btn("view-refresh-symbolic", "Reset Session", 0);
    g_signal_connect(btn_reset, "clicked", G_CALLBACK(ui_on_reset_session), NULL);
    gtk_box_append(GTK_BOX(rail), btn_reset);

    return rail;
}
