#include "ui_internal.h"

GtkWidget *ui_build_paned(void) {
    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_vexpand(paned, TRUE);
    gtk_paned_set_position(GTK_PANED(paned), 270);

    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *add_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *e_add = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(e_add), "628xxx...");
    gtk_widget_set_hexpand(e_add, TRUE);
    g_ui.ent_add_jid = GTK_ENTRY(e_add);
    GtkWidget *b_add = gtk_button_new_with_label("+ Chat");
    g_signal_connect(b_add, "clicked", G_CALLBACK(ui_on_add_chat), NULL);
    gtk_box_append(GTK_BOX(add_box), e_add);
    gtk_box_append(GTK_BOX(add_box), b_add);
    gtk_box_append(GTK_BOX(left), add_box);

    GtkWidget *c_scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(c_scroll, TRUE);
    GtkWidget *lb = gtk_list_box_new();
    g_signal_connect(lb, "row-selected", G_CALLBACK(ui_on_row_selected), NULL);
    g_ui.lb_contacts = GTK_LIST_BOX(lb);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(c_scroll), lb);
    gtk_box_append(GTK_BOX(left), c_scroll);
    gtk_paned_set_start_child(GTK_PANED(paned), left);

    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *hdr_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *hdr_img = gtk_image_new();
    gtk_image_set_pixel_size(GTK_IMAGE(hdr_img), 32);
    gtk_widget_add_css_class(hdr_img, "avatar");
    gtk_widget_set_visible(hdr_img, FALSE);
    g_ui.img_chat_hdr = GTK_IMAGE(hdr_img);
    GtkWidget *ch_hdr = gtk_label_new("Pilih kontak atau + Chat");
    gtk_widget_set_halign(ch_hdr, GTK_ALIGN_START);
    g_ui.lbl_chat_hdr = GTK_LABEL(ch_hdr);
    gtk_box_append(GTK_BOX(hdr_box), hdr_img);
    gtk_box_append(GTK_BOX(hdr_box), ch_hdr);
    gtk_box_append(GTK_BOX(right), hdr_box);

    GtkWidget *m_scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(m_scroll, TRUE);
    g_ui.sw_chat = GTK_SCROLLED_WINDOW(m_scroll);
    GtkWidget *box_chat = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_top(box_chat, 8); gtk_widget_set_margin_bottom(box_chat, 8);
    gtk_widget_set_margin_start(box_chat, 8); gtk_widget_set_margin_end(box_chat, 8);
    g_ui.box_chat = GTK_BOX(box_chat);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(m_scroll), box_chat);
    gtk_box_append(GTK_BOX(right), m_scroll);

    GtkWidget *send_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *emsg = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(emsg), "Ketik pesan (Enter untuk kirim)...");
    gtk_widget_set_hexpand(emsg, TRUE);
    g_signal_connect(emsg, "activate", G_CALLBACK(ui_on_msg_activate), NULL);
    g_ui.ent_msg = GTK_ENTRY(emsg);
    GtkWidget *b_send = gtk_button_new_with_label("Send");
    g_signal_connect(b_send, "clicked", G_CALLBACK(ui_on_send_btn), NULL);
    gtk_box_append(GTK_BOX(send_box), emsg);
    gtk_box_append(GTK_BOX(send_box), b_send);
    gtk_box_append(GTK_BOX(right), send_box);
    gtk_paned_set_end_child(GTK_PANED(paned), right);
    return paned;
}
