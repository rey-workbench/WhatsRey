#include "ui/internal.h"
#include "config/app.h"

static void on_open_addons(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "addons");
}

static void on_open_sub(GtkButton *b, gpointer d) { (void)b; ui_open_settings_sub(GPOINTER_TO_INT(d)); }
static void on_set_search(GtkEditable *ed, gpointer d) {
    const char *q = gtk_editable_get_text(ed); GtkWidget *vb = d;
    for (GtkWidget *c = gtk_widget_get_first_child(vb); c; c = gtk_widget_get_next_sibling(c)) {
        const char *t = g_object_get_data(G_OBJECT(c), "stitle");
        if (t) gtk_widget_set_visible(c, !q || !q[0] || g_str_match_string(q, t, TRUE));
    }
}
static GtkWidget *make_set_item(const char *icon, const char *title, const char *sub, int danger, GCallback cb, gpointer d) {
    GtkWidget *b = gtk_button_new(), *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    g_object_set_data(G_OBJECT(b), "stitle", (gpointer)title);
    gtk_widget_add_css_class(b, "att-item");
    GtkWidget *im = gtk_image_new_from_icon_name(icon);
    gtk_image_set_pixel_size(GTK_IMAGE(im), 22); gtk_widget_set_valign(im, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(im, danger ? "rec-dot" : "contact-preview");
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2), *lt = gtk_label_new(title);
    gtk_widget_add_css_class(lt, danger ? "rec-dot" : "chat-title"); gtk_label_set_xalign(GTK_LABEL(lt), 0.0f);
    gtk_box_append(GTK_BOX(vb), lt);
    if (sub && sub[0]) {
        GtkWidget *ls = gtk_label_new(sub); gtk_widget_add_css_class(ls, "contact-preview");
        gtk_label_set_xalign(GTK_LABEL(ls), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(ls), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(vb), ls);
    }
    gtk_widget_set_hexpand(vb, TRUE); gtk_widget_set_valign(vb, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(hb), im); gtk_box_append(GTK_BOX(hb), vb);
    gtk_button_set_child(GTK_BUTTON(b), hb);
    if (cb) g_signal_connect(b, "clicked", cb, d);
    return b;
}

GtkWidget *ui_build_settings_menu(void) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(outer, "wa-sidebar"); gtk_widget_set_size_request(outer, 320, -1);
    GtkWidget *tit = gtk_label_new(APP_NAME); gtk_widget_add_css_class(tit, "sidebar-title");
    gtk_label_set_xalign(GTK_LABEL(tit), 0.0f); gtk_widget_set_margin_top(tit, 12);
    gtk_widget_set_margin_bottom(tit, 4); gtk_widget_set_margin_start(tit, 16);
    gtk_box_append(GTK_BOX(outer), tit);
    GtkWidget *ent = gtk_entry_new(); gtk_widget_add_css_class(ent, "wa-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(ent), "Cari");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(ent), GTK_ENTRY_ICON_PRIMARY, "wa-search-symbolic");
    gtk_widget_set_margin_start(ent, 12); gtk_widget_set_margin_end(ent, 12);
    gtk_box_append(GTK_BOX(outer), ent);
    GtkWidget *sw = gtk_scrolled_window_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    g_signal_connect(ent, "changed", G_CALLBACK(on_set_search), vb);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE); gtk_widget_set_margin_start(vb, 8); gtk_widget_set_margin_end(vb, 8);
    GtkWidget *av = ui_make_avatar(NULL, 96); gtk_widget_set_halign(av, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(av, 12); gtk_widget_set_margin_bottom(av, 12);
    gtk_box_append(GTK_BOX(vb), av);
    gtk_box_append(GTK_BOX(vb), make_set_item("wa-account-symbolic", "Profil", "Nama, foto profil, nama pengguna", 0, G_CALLBACK(on_open_sub), GINT_TO_POINTER(0)));
    gtk_box_append(GTK_BOX(vb), make_set_item("wa-key-symbolic", "Akun", "Notifikasi keamanan, info akun", 0, G_CALLBACK(on_open_sub), GINT_TO_POINTER(1)));
    gtk_box_append(GTK_BOX(vb), make_set_item("wa-lock-symbolic", "Privasi", "Kontak diblokir, pesan sementara", 0, G_CALLBACK(on_open_addons), NULL));
    gtk_box_append(GTK_BOX(vb), make_set_item("wa-chat-symbolic", "Chat", "Tema, wallpaper, pengaturan obrolan", 0, G_CALLBACK(on_open_addons), NULL));
    gtk_box_append(GTK_BOX(vb), make_set_item("wa-notif-symbolic", "Notifikasi", "Pesan, grup, telepon, suara", 0, G_CALLBACK(on_open_sub), GINT_TO_POINTER(2)));
    gtk_box_append(GTK_BOX(vb), make_set_item("wa-keyboard-symbolic", "Pintasan keyboard", "Tindakan cepat", 0, G_CALLBACK(on_open_sub), GINT_TO_POINTER(3)));
    gtk_box_append(GTK_BOX(vb), make_set_item("emblem-system-symbolic", "Addons", "Privasi blur, kunci layar, tema, log", 0, G_CALLBACK(on_open_addons), NULL));
    gtk_box_append(GTK_BOX(vb), make_set_item("wa-logout-symbolic", "Logout", NULL, 1, G_CALLBACK(ui_on_reset_session), NULL));
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), vb); gtk_box_append(GTK_BOX(outer), sw);
    return outer;
}
