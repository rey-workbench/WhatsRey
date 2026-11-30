#include "ui_internal.h"

GtkWidget *ui_build_top_bar(void) {
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *lbl = gtk_label_new("Status: INIT");
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    g_ui.lbl_status = GTK_LABEL(lbl);

    GtkWidget *ent_qr = gtk_entry_new();
    gtk_editable_set_editable(GTK_EDITABLE(ent_qr), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ent_qr), "QR payload...");
    gtk_widget_set_hexpand(ent_qr, TRUE);
    g_ui.ent_qr = GTK_ENTRY(ent_qr);

    GtkWidget *btn_copy = gtk_button_new_with_label("Copy QR");
    g_signal_connect(btn_copy, "clicked", G_CALLBACK(ui_on_copy_qr), NULL);
    GtkWidget *btn_reset = gtk_button_new_with_label("Reset Session");
    g_signal_connect(btn_reset, "clicked", G_CALLBACK(ui_on_reset_sess), NULL);

    gtk_box_append(GTK_BOX(top), lbl);
    gtk_box_append(GTK_BOX(top), ent_qr);
    gtk_box_append(GTK_BOX(top), btn_copy);
    gtk_box_append(GTK_BOX(top), btn_reset);
    return top;
}

GtkWidget *ui_build_sync_bar(void) {
    GtkWidget *sbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(sbar, "sync-bar");
    GtkWidget *spin = gtk_spinner_new();
    GtkWidget *slbl = gtk_label_new("Connecting...");
    GtkWidget *spb = gtk_progress_bar_new();
    gtk_widget_add_css_class(spb, "sync-pb");
    gtk_widget_set_hexpand(spb, TRUE);
    gtk_widget_set_valign(spb, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(sbar), spin);
    gtk_box_append(GTK_BOX(sbar), slbl);
    gtk_box_append(GTK_BOX(sbar), spb);
    gtk_widget_set_visible(sbar, FALSE);
    g_ui.sync_bar = sbar;
    g_ui.sync_spin = GTK_SPINNER(spin);
    g_ui.sync_lbl = GTK_LABEL(slbl);
    g_ui.sync_pb = GTK_PROGRESS_BAR(spb);
    return sbar;
}
