#include "ui/internal.h"

#include "store/store.h"

#include <stdio.h>

static GtkWidget *hdr_icon_btn(const char *icon, const char *tip) {
    GtkWidget *b = gtk_button_new_from_icon_name(icon);
    gtk_widget_add_css_class(b, "icon-btn");
    gtk_widget_set_tooltip_text(b, tip);
    return b;
}

GtkWidget *ui_build_chat_header(void) {
    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(hdr, "wa-chat-hdr");

    GtkWidget *img = gtk_image_new_from_icon_name("avatar-default-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(img), 22);
    gtk_widget_set_size_request(img, 38, 38);
    gtk_widget_add_css_class(img, "avatar-default");
    gtk_widget_set_visible(img, FALSE);
    g_ui.img_chat_hdr = GTK_IMAGE(img);
    gtk_box_append(GTK_BOX(hdr), img);

    GtkWidget *titles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_hexpand(titles, TRUE);
    gtk_widget_set_valign(titles, GTK_ALIGN_CENTER);
    GtkWidget *name = gtk_label_new("Pilih obrolan");
    gtk_widget_add_css_class(name, "chat-title");
    gtk_label_set_xalign(GTK_LABEL(name), 0.0f);
    g_ui.lbl_chat_hdr = GTK_LABEL(name);
    GtkWidget *sub = gtk_label_new("INIT");
    gtk_widget_add_css_class(sub, "chat-sub");
    gtk_label_set_xalign(GTK_LABEL(sub), 0.0f);
    g_ui.lbl_chat_sub = GTK_LABEL(sub);
    g_ui.lbl_status = GTK_LABEL(sub);
    gtk_box_append(GTK_BOX(titles), name);
    gtk_box_append(GTK_BOX(titles), sub);
    gtk_box_append(GTK_BOX(hdr), titles);

    gtk_box_append(GTK_BOX(hdr), hdr_icon_btn("camera-video-symbolic", "Video Call"));
    gtk_box_append(GTK_BOX(hdr), hdr_icon_btn("call-start-symbolic", "Voice Call"));
    gtk_box_append(GTK_BOX(hdr), hdr_icon_btn("system-search-symbolic", "Cari di obrolan"));
    return hdr;
}

void ui_update_chat_header(void) {
    if (!g_ui.lbl_chat_hdr || !g_ui.active_jid[0]) return;
    char disp[128];
    int has_name = (store_get_contact_name(g_ui.active_jid, disp, sizeof(disp)) == 0);
    if (!has_name) ui_format_jid(g_ui.active_jid, disp, sizeof(disp));
    gtk_label_set_text(g_ui.lbl_chat_hdr, disp);
    if (g_ui.lbl_chat_sub) gtk_label_set_text(g_ui.lbl_chat_sub, "online");
    if (!has_name && g_ui.lookup_cb) g_ui.lookup_cb(g_ui.active_jid);
    if (g_ui.img_chat_hdr) {
        char pp[576];
        store_jid_path("pp_", g_ui.active_jid, ".jpg", pp, sizeof(pp));
        if (g_file_test(pp, G_FILE_TEST_EXISTS)) {
            gtk_image_set_from_file(g_ui.img_chat_hdr, pp);
            gtk_image_set_pixel_size(g_ui.img_chat_hdr, 38);
            gtk_widget_remove_css_class(GTK_WIDGET(g_ui.img_chat_hdr), "avatar-default");
            gtk_widget_add_css_class(GTK_WIDGET(g_ui.img_chat_hdr), "avatar");
        } else {
            gtk_image_set_from_icon_name(g_ui.img_chat_hdr, "avatar-default-symbolic");
            gtk_image_set_pixel_size(GTK_IMAGE(g_ui.img_chat_hdr), 20);
            gtk_widget_remove_css_class(GTK_WIDGET(g_ui.img_chat_hdr), "avatar");
            gtk_widget_add_css_class(GTK_WIDGET(g_ui.img_chat_hdr), "avatar-default");
            if (g_ui.pp_cb) g_ui.pp_cb(g_ui.active_jid);
        }
        gtk_widget_set_visible(GTK_WIDGET(g_ui.img_chat_hdr), TRUE);
    }
}
