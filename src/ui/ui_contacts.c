#include "ui_internal.h"

#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ui_format_jid(const char *jid, char *out, size_t cap) {
    snprintf(out, cap, "%s", jid);
    char *at = strchr(out, '@');
    if (at) *at = '\0';
    char *col = strchr(out, ':');
    if (col) *col = '\0';
}

GtkWidget *ui_make_avatar_box(const char *pp_path) {
    GtkWidget *slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(slot, 36, 36);
    gtk_widget_set_halign(slot, GTK_ALIGN_START);
    gtk_widget_set_valign(slot, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(slot, FALSE);
    gtk_widget_set_vexpand(slot, FALSE);
    gtk_widget_set_overflow(slot, GTK_OVERFLOW_HIDDEN);

    int has_pp = pp_path && g_file_test(pp_path, G_FILE_TEST_EXISTS);
    GtkWidget *img = has_pp ? gtk_image_new_from_file(pp_path)
                            : gtk_image_new_from_icon_name("avatar-default-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(img), has_pp ? 36 : 20);
    gtk_widget_set_hexpand(img, TRUE);
    gtk_widget_set_vexpand(img, TRUE);
    gtk_widget_set_halign(img, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(slot, has_pp ? "avatar" : "avatar-default");
    gtk_box_append(GTK_BOX(slot), img);
    return slot;
}

void ui_render_contacts_list(void) {
    if (!g_ui.lb_contacts) return;
    GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(g_ui.lb_contacts));
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_list_box_remove(g_ui.lb_contacts, child);
        child = next;
    }

    wa_contact_t *contacts = malloc(STORE_MAX_CONTACTS * sizeof(*contacts));
    if (!contacts) return;
    size_t n = store_get_contacts(contacts, STORE_MAX_CONTACTS);
    for (size_t i = 0; i < n; ++i) {
        char disp[128], pp_path[576], label[420];
        if (contacts[i].name[0]) snprintf(disp, sizeof(disp), "%s", contacts[i].name);
        else ui_format_jid(contacts[i].jid, disp, sizeof(disp));
        store_jid_path("pp_", contacts[i].jid, ".jpg", pp_path, sizeof(pp_path));

        GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_set_halign(hbox, GTK_ALIGN_FILL);
        gtk_widget_set_hexpand(hbox, TRUE);
        gtk_widget_set_margin_top(hbox, 6);
        gtk_widget_set_margin_bottom(hbox, 6);
        gtk_widget_set_margin_start(hbox, 8);
        gtk_widget_set_margin_end(hbox, 8);
        gtk_box_append(GTK_BOX(hbox), ui_make_avatar_box(pp_path));

        snprintf(label, sizeof(label), "%s\n%s", disp, contacts[i].last_msg);
        GtkWidget *lbl = gtk_label_new(label);
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
        gtk_widget_set_halign(lbl, GTK_ALIGN_FILL);
        gtk_widget_set_hexpand(lbl, TRUE);
        gtk_box_append(GTK_BOX(hbox), lbl);

        GtkWidget *row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), hbox);
        g_object_set_data_full(G_OBJECT(row), "jid", strdup(contacts[i].jid), free);
        gtk_list_box_append(g_ui.lb_contacts, row);
    }
    free(contacts);
}
