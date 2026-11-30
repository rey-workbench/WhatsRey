#include "ui/internal.h"

#include <stdio.h>
#include <string.h>

GtkWidget *ui_make_doc_card(const char *raw) {
    const char *sep = strstr(raw, " | ");
    char fname[128], sub[96] = "Dokumen";
    if (sep) {
        size_t n = (size_t)(sep - raw) < sizeof(fname) - 1 ? (size_t)(sep - raw) : sizeof(fname) - 1;
        memcpy(fname, raw, n); fname[n] = '\0';
        snprintf(sub, sizeof(sub), "%s", sep + 3);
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
