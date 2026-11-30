#include "ui/internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void on_open_media(GtkButton *b, gpointer d) {
    (void)d;
    const char *path = g_object_get_data(G_OBJECT(b), "mpath");
    if (!path || !path[0]) return;
    if (fork() == 0) { execlp("xdg-open", "xdg-open", path, (char *)NULL); _exit(127); }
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

GtkWidget *ui_make_media_widget(const wa_chat_msg_t *m) {
    if (!m->media_path[0] || !g_file_test(m->media_path, G_FILE_TEST_EXISTS)) return NULL;
    if (strncmp(m->text, "[Gambar]", 8) == 0) {
        GtkWidget *pic = gtk_picture_new_for_filename(m->media_path);
        gtk_widget_set_size_request(pic, 240, 170);
        return pic;
    }
    if (strncmp(m->text, "[Audio]", 7) == 0 || strncmp(m->text, "[Voice Note]", 12) == 0) {
        GtkWidget *b = gtk_button_new_with_label(strncmp(m->text, "[Voice", 6) == 0 ? "▶ Voice Note" : "▶ Putar Audio");
        gtk_widget_add_css_class(b, "wa-chip");
        g_object_set_data_full(G_OBJECT(b), "mpath", strdup(m->media_path), free);
        g_signal_connect(b, "clicked", G_CALLBACK(on_open_media), NULL);
        return b;
    }
    return NULL;
}

void ui_format_jid(const char *jid, char *out, size_t cap) {
    snprintf(out, cap, "%s", jid);
    char *at = strchr(out, '@'); if (at) *at = '\0';
    char *col = strchr(out, ':'); if (col) *col = '\0';
}

GtkWidget *ui_make_avatar(const char *pp_path, int size) {
    GtkWidget *slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(slot, size, size);
    gtk_widget_set_hexpand(slot, FALSE); gtk_widget_set_vexpand(slot, FALSE);
    gtk_widget_set_halign(slot, GTK_ALIGN_START); gtk_widget_set_valign(slot, GTK_ALIGN_CENTER);
    gtk_widget_set_overflow(slot, GTK_OVERFLOW_HIDDEN);
    int has_pp = pp_path && g_file_test(pp_path, G_FILE_TEST_EXISTS);
    GtkWidget *img = has_pp ? gtk_image_new_from_file(pp_path) : gtk_image_new_from_icon_name("avatar-default-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(img), has_pp ? size : size / 2);
    gtk_widget_set_size_request(img, size, size);
    gtk_widget_set_halign(img, GTK_ALIGN_CENTER); gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(slot, has_pp ? "avatar" : "avatar-default");
    gtk_box_append(GTK_BOX(slot), img);
    return slot;
}
