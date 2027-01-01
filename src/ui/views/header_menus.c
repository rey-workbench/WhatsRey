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
static void on_m_settings(GtkButton *b, gpointer d) { (void)b; (void)d; if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "settings"); }
static void on_m_addons(GtkButton *b, gpointer d) { (void)b; (void)d; if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "addons"); }
static void on_m_close_chat(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    g_ui.active_jid[0] = '\0'; ui_update_chat_header(); ui_render_messages();
}
static void on_m_mark_read(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (g_ui.active_jid[0] && g_ui.read_cb) g_ui.read_cb(g_ui.active_jid);
    ui_render_contacts();
}
static void on_m_info(GtkButton *b, gpointer d) { (void)b; (void)d; if (g_ui.active_jid[0]) ui_open_contact_info(g_ui.active_jid); }
static void on_m_msel(GtkButton *b, gpointer d) { (void)b; (void)d; ui_msel_toggle(); }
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
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-info-symbolic", "Info kontak", G_CALLBACK(on_m_info), NULL));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-search-symbolic", "Cari di obrolan", G_CALLBACK(on_m_focus_search), NULL));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "object-select-symbolic", ui_msel_active() ? "Hapus pesan terpilih" : "Pilih pesan", G_CALLBACK(on_m_msel), NULL));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "object-select-symbolic", "Tandai sudah dibaca", G_CALLBACK(on_m_mark_read), NULL));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "emblem-system-symbolic", "Tema obrolan", G_CALLBACK(on_m_addons), NULL));
    gtk_box_append(GTK_BOX(vb), mk_sep());
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "window-close-symbolic", "Tutup obrolan", G_CALLBACK(on_m_close_chat), NULL));
    gtk_popover_set_child(GTK_POPOVER(pop), vb); return pop;
}

static void on_row_rc_read(GtkButton *b, gpointer d) {
    (void)b; const char *jid = d; if (jid && g_ui.read_cb) g_ui.read_cb(jid);
    ui_render_contacts();
}
static void on_row_rc_pin(GtkButton *b, gpointer d) { (void)b; if (d) { ui_pin_toggle((const char *)d); ui_render_contacts(); } }
static void on_row_rc_info(GtkButton *b, gpointer d) { (void)b; if (d) ui_open_contact_info((const char *)d); }
static void on_row_rclick_pop(GtkGestureClick *g, int n, double x, double y, gpointer d) {
    (void)g; (void)n; GtkWidget *row = d; const char *jid = g_object_get_data(G_OBJECT(row), "jid");
    if (!jid) return;
    GtkWidget *pop = gtk_popover_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE); gtk_widget_add_css_class(pop, "msg-pop");
    gtk_widget_add_css_class(vb, "wa-menu-card"); gtk_widget_set_parent(pop, row);
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-chat-symbolic", ui_pin_is(jid) ? "Lepas sematan" : "Sematkan chat", G_CALLBACK(on_row_rc_pin), (gpointer)jid));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-chat-symbolic", "Tandai sudah dibaca", G_CALLBACK(on_row_rc_read), (gpointer)jid));
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-info-symbolic", "Info kontak", G_CALLBACK(on_row_rc_info), (gpointer)jid));
    gtk_box_append(GTK_BOX(vb), mk_sep());
    gtk_box_append(GTK_BOX(vb), mk_pop_item(pop, "wa-close-symbolic", "Tutup obrolan", G_CALLBACK(on_m_close_chat), NULL));
    gtk_popover_set_child(GTK_POPOVER(pop), vb);
    GdkRectangle rect = {(int)x, (int)y, 1, 1}; gtk_popover_set_pointing_to(GTK_POPOVER(pop), &rect);
    g_signal_connect(pop, "closed", G_CALLBACK(gtk_widget_unparent), NULL); gtk_popover_popup(GTK_POPOVER(pop));
}
void ui_attach_contact_rclick(GtkWidget *row) {
    GtkGesture *rc = gtk_gesture_click_new(); gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rc), 3);
    g_signal_connect(rc, "pressed", G_CALLBACK(on_row_rclick_pop), row); gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(rc));
}
