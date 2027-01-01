#include "ui/internal.h"
#include "store/store.h"
#include <stdio.h>

static GtkWidget *mk_pop_item(GtkWidget *pop, const char *ico, const char *lbl, GCallback cb, gpointer data) {
    GtkWidget *b = gtk_button_new(), *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(b, "msg-menu-item"); gtk_widget_set_halign(b, GTK_ALIGN_FILL);
    GtkWidget *im = gtk_image_new_from_icon_name(ico), *lt = gtk_label_new(lbl);
    gtk_image_set_pixel_size(GTK_IMAGE(im), 18); gtk_widget_set_valign(im, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(im, "contact-preview"); gtk_label_set_xalign(GTK_LABEL(lt), 0.0f);
    gtk_box_append(GTK_BOX(r), im); gtk_box_append(GTK_BOX(r), lt); gtk_button_set_child(GTK_BUTTON(b), r);
    if (cb) g_signal_connect(b, "clicked", cb, data);
    g_signal_connect_swapped(b, "clicked", G_CALLBACK(gtk_popover_popdown), pop);
    return b;
}
static GtkWidget *mk_sep(void) {
    GtkWidget *s = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL); gtk_widget_add_css_class(s, "wa-menu-sep"); return s;
}
static void on_m_settings(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "settings");
}
static void on_m_addons(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "addons");
}
static void on_m_close_chat(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    g_ui.active_jid[0] = '\0'; ui_update_chat_header(); ui_render_messages();
}
static void on_m_mark_read(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (g_ui.active_jid[0] && g_ui.read_cb) g_ui.read_cb(g_ui.active_jid);
    ui_render_contacts();
}
static void on_m_info(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (!g_ui.active_jid[0]) return;
    char nm[128], msg[256];
    if (store_get_contact_name(g_ui.active_jid, nm, sizeof(nm)) != 0) ui_format_jid(g_ui.active_jid, nm, sizeof(nm));
    snprintf(msg, sizeof(msg), "%s\n%s", nm, g_ui.active_jid);
    ui_gtk_notify("Info kontak", msg);
}
static void on_m_focus_search(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (g_ui.ent_search) gtk_widget_grab_focus(GTK_WIDGET(g_ui.ent_search));
}

GtkWidget *ui_build_sidebar_menu(void) {
    GtkWidget *pop = gtk_popover_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE); gtk_widget_add_css_class(pop, "msg-pop");
    gtk_widget_add_css_class(vb, "wa-menu-card");
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-new-chat-symbolic", "Obrolan baru", G_CALLBACK(ui_on_toggle_add), NULL));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "emblem-system-symbolic", "Pengaturan", G_CALLBACK(on_m_settings), NULL));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-lock-symbolic", "Addons", G_CALLBACK(on_m_addons), NULL));
    gtk_box_append(GTK_BOX(vb), mk_sep());
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-logout-symbolic", "Logout", G_CALLBACK(ui_on_reset_session), NULL));
    gtk_popover_set_child(GTK_POPOVER(pop), vb); return pop;
}

GtkWidget *ui_build_chat_menu(void) {
    GtkWidget *pop = gtk_popover_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE); gtk_widget_add_css_class(pop, "msg-pop");
    gtk_widget_add_css_class(vb, "wa-menu-card");
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-account-symbolic", "Info kontak", G_CALLBACK(on_m_info), NULL));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-search-symbolic", "Cari di obrolan", G_CALLBACK(on_m_focus_search), NULL));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "object-select-symbolic", "Tandai sudah dibaca", G_CALLBACK(on_m_mark_read), NULL));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "emblem-system-symbolic", "Tema obrolan", G_CALLBACK(on_m_addons), NULL));
    gtk_box_append(GTK_BOX(vb), mk_sep());
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "window-close-symbolic", "Tutup obrolan", G_CALLBACK(on_m_close_chat), NULL));
    gtk_popover_set_child(GTK_POPOVER(pop), vb); return pop;
}
