#include "ui/internal.h"
#include "config/app.h"
#include <stdio.h>
#include <string.h>

static GtkWidget *g_sub_tit = NULL, *g_sub_box = NULL;

static void on_sub_back(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "settings");
}
static void clear_vbox(GtkWidget *box) {
    for (GtkWidget *c = gtk_widget_get_first_child(box); c;) {
        GtkWidget *nx = gtk_widget_get_next_sibling(c); gtk_box_remove(GTK_BOX(box), c); c = nx;
    }
}
static void on_test_notif(GtkButton *b, gpointer d) { (void)b; (void)d; ui_gtk_notify(APP_NAME, "Notifikasi uji coba berhasil!"); }
static void add_nav_row(const char *ico, const char *k, const char *v) {
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(r, "att-item");
    GtkWidget *im = gtk_image_new_from_icon_name(ico), *ch = gtk_image_new_from_icon_name("wa-chevron-right-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(im), 20); gtk_image_set_pixel_size(GTK_IMAGE(ch), 18);
    gtk_widget_add_css_class(im, "contact-preview"); gtk_widget_add_css_class(ch, "contact-preview");
    GtkWidget *l1 = gtk_label_new(k), *l2 = gtk_label_new(v);
    gtk_widget_add_css_class(l1, "chat-title"); gtk_label_set_xalign(GTK_LABEL(l1), 0.0f);
    gtk_widget_add_css_class(l2, "contact-preview"); gtk_label_set_xalign(GTK_LABEL(l2), 0.0f);
    gtk_widget_set_hexpand(vb, TRUE); gtk_box_append(GTK_BOX(vb), l1); gtk_box_append(GTK_BOX(vb), l2);
    gtk_box_append(GTK_BOX(r), im); gtk_box_append(GTK_BOX(r), vb); gtk_box_append(GTK_BOX(r), ch);
    gtk_box_append(GTK_BOX(g_sub_box), r);
}
static int g_notif_on[4] = {1, 1, 0, 1};
static void on_notif_sw(GObject *s, GParamSpec *p, gpointer d) { (void)p; g_notif_on[GPOINTER_TO_INT(d) & 3] = gtk_switch_get_active(GTK_SWITCH(s)) ? 1 : 0; }
static void add_sw_row(const char *ico, const char *k, int idx) {
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14), *im = gtk_image_new_from_icon_name(ico);
    GtkWidget *l = gtk_label_new(k), *sw = gtk_switch_new();
    gtk_image_set_pixel_size(GTK_IMAGE(im), 20); gtk_widget_add_css_class(im, "contact-preview");
    gtk_widget_add_css_class(l, "chat-title"); gtk_label_set_xalign(GTK_LABEL(l), 0.0f); gtk_widget_set_hexpand(l, TRUE);
    gtk_switch_set_active(GTK_SWITCH(sw), g_notif_on[idx & 3]); gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    g_signal_connect(sw, "notify::active", G_CALLBACK(on_notif_sw), GINT_TO_POINTER(idx));
    gtk_box_append(GTK_BOX(r), im); gtk_box_append(GTK_BOX(r), l); gtk_box_append(GTK_BOX(r), sw);
    gtk_box_append(GTK_BOX(g_sub_box), r);
}
static void add_key_row(const char *desc, const char *keys) {
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6), *l1 = gtk_label_new(desc);
    gtk_widget_add_css_class(l1, "contact-name"); gtk_label_set_xalign(GTK_LABEL(l1), 0.0f); gtk_widget_set_hexpand(l1, TRUE);
    gtk_box_append(GTK_BOX(r), l1);
    char buf[64]; snprintf(buf, sizeof(buf), "%s", keys);
    for (char *p = buf; p && *p;) {
        char *sep = strchr(p, '+'); if (sep) *sep = '\0';
        GtkWidget *k = gtk_label_new(p); gtk_widget_add_css_class(k, "wa-chip");
        gtk_box_append(GTK_BOX(r), k); p = sep ? sep + 1 : NULL;
    }
    gtk_box_append(GTK_BOX(g_sub_box), r);
}
void ui_open_settings_sub(int page) {
    if (!g_sub_box || !g_sub_tit) return;
    clear_vbox(g_sub_box);
    static const char *T[4] = {"Profil", "Akun", "Notifikasi", "Pintasan keyboard"};
    gtk_label_set_text(GTK_LABEL(g_sub_tit), T[page & 3]);
    if (page == 0) {
        GtkWidget *av = ui_make_avatar(NULL, 96); gtk_widget_set_halign(av, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_top(av, 8); gtk_widget_set_margin_bottom(av, 12);
        gtk_box_append(GTK_BOX(g_sub_box), av);
        add_nav_row("wa-account-symbolic", "Nama", APP_NAME);
        add_nav_row("wa-chat-symbolic", "Info", "WhatsApp MD Native C11");
    } else if (page == 1) {
        add_nav_row("wa-lock-symbolic", "Keamanan", "Signal Double Ratchet + Noise XX");
        add_nav_row("wa-key-symbolic", "Sesi lokal", WA_DB_FILE " (mode 0600)");
    } else if (page == 2) {
        add_sw_row("wa-chat-symbolic", "Pesan", 0);
        add_sw_row("wa-communities-symbolic", "Grup", 1);
        add_sw_row("wa-status-symbolic", "Status", 2);
        add_sw_row("wa-call-symbolic", "Telepon", 3);
        GtkWidget *tr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8), *tl = gtk_label_new("Kirim notifikasi uji coba"), *tb = gtk_button_new_with_label("Kirim");
        gtk_widget_add_css_class(tl, "chat-title"); gtk_label_set_xalign(GTK_LABEL(tl), 0.0f); gtk_widget_set_hexpand(tl, TRUE);
        gtk_widget_add_css_class(tb, "wa-chip-active"); gtk_widget_add_css_class(tb, "wa-chip");
        g_signal_connect(tb, "clicked", G_CALLBACK(on_test_notif), NULL);
        gtk_box_append(GTK_BOX(tr), tl); gtk_box_append(GTK_BOX(tr), tb); gtk_box_append(GTK_BOX(g_sub_box), tr);
    } else {
        add_key_row("Cari obrolan", "Ctrl+K"); add_key_row("Obrolan baru", "Ctrl+N");
        add_key_row("Toggle semua blur", "Alt+X"); add_key_row("Kunci layar", "Ctrl+Shift+L");
        add_key_row("Protocol logs", "Ctrl+L"); add_key_row("Tutup obrolan / batal", "Esc");
    }
    if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "set_sub");
}
GtkWidget *ui_build_settings_sub(void) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(outer, "wa-sidebar"); gtk_widget_set_size_request(outer, 320, -1);
    gtk_widget_set_margin_top(hdr, 12); gtk_widget_set_margin_bottom(hdr, 6); gtk_widget_set_margin_start(hdr, 12);
    GtkWidget *bk = gtk_button_new_from_icon_name("wa-arrow-back-symbolic"), *ti = gtk_label_new("");
    gtk_widget_add_css_class(bk, "icon-btn"); gtk_widget_add_css_class(ti, "chat-title");
    g_signal_connect(bk, "clicked", G_CALLBACK(on_sub_back), NULL);
    g_sub_tit = ti; gtk_box_append(GTK_BOX(hdr), bk); gtk_box_append(GTK_BOX(hdr), ti); gtk_box_append(GTK_BOX(outer), hdr);
    GtkWidget *sw = gtk_scrolled_window_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC); gtk_widget_set_vexpand(sw, TRUE);
    gtk_widget_set_margin_start(vb, 16); gtk_widget_set_margin_end(vb, 16); gtk_widget_set_margin_bottom(vb, 16);
    g_sub_box = vb; gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), vb); gtk_box_append(GTK_BOX(outer), sw);
    return outer;
}
