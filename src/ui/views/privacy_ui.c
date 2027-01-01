#include "ui/internal.h"
#include <stdlib.h>

static GtkWidget *g_pw_ent = NULL, *g_pw_st = NULL, *g_sws[5] = {0};

static void on_light_chg(GtkSwitch *sw, GParamSpec *p, gpointer d) { (void)p; (void)d; ui_set_light_mode(gtk_switch_get_active(sw)); }
static void on_sw_chg(GtkSwitch *sw, GParamSpec *p, gpointer d) {
    (void)p;
    ui_privacy_flags()[GPOINTER_TO_INT(d)] = gtk_switch_get_active(sw) ? 1 : 0;
    ui_privacy_save();
}

static void on_toggle_all_btn(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    ui_privacy_toggle_all();
    uint8_t *fl = ui_privacy_flags();
    for (int i = 0; i < 5; ++i) if (g_sws[i]) gtk_switch_set_active(GTK_SWITCH(g_sws[i]), fl[i] != 0);
}

static void on_save_pw(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    const char *t = g_pw_ent ? gtk_editable_get_text(GTK_EDITABLE(g_pw_ent)) : "";
    ui_privacy_set_pass(t);
    if (g_pw_ent) gtk_editable_set_text(GTK_EDITABLE(g_pw_ent), "");
    if (g_pw_st) gtk_label_set_text(GTK_LABEL(g_pw_st), ui_privacy_has_pass() ? "Status: Sandi aktif" : "Status: Tidak dikunci");
}

static void on_lock_now(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (!ui_privacy_has_pass()) { if (g_pw_st) gtk_label_set_text(GTK_LABEL(g_pw_st), "Set kata sandi dulu"); return; }
    ui_privacy_lock();
}

static GtkWidget *mk_sec(const char *t) {
    GtkWidget *l = gtk_label_new(t);
    gtk_widget_add_css_class(l, "chat-sub"); gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    gtk_widget_set_margin_top(l, 6);
    return l;
}

static GtkWidget *mk_sw_row(const char *lbl, int idx, int on, GCallback cb) {
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8), *l = gtk_label_new(lbl), *s = gtk_switch_new();
    gtk_widget_add_css_class(l, "contact-name"); gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    gtk_widget_set_hexpand(l, TRUE); gtk_widget_set_valign(s, GTK_ALIGN_CENTER);
    gtk_switch_set_active(GTK_SWITCH(s), on != 0);
    g_signal_connect(s, "notify::active", cb, GINT_TO_POINTER(idx));
    if (idx >= 0 && idx < 5) g_sws[idx] = s;
    gtk_box_append(GTK_BOX(r), l); gtk_box_append(GTK_BOX(r), s);
    return r;
}
static void on_addons_back(GtkButton *b, gpointer d) { (void)b; (void)d; if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), "settings"); }
GtkWidget *ui_build_settings_view(void) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(outer, "wa-sidebar"); gtk_widget_set_size_request(outer, 320, -1);
    gtk_widget_set_margin_top(hdr, 12); gtk_widget_set_margin_bottom(hdr, 6); gtk_widget_set_margin_start(hdr, 12);
    GtkWidget *bk = gtk_button_new_from_icon_name("wa-arrow-back-symbolic"), *tit = gtk_label_new("Addons");
    gtk_widget_add_css_class(bk, "icon-btn"); gtk_widget_add_css_class(tit, "chat-title"); g_signal_connect(bk, "clicked", G_CALLBACK(on_addons_back), NULL);
    gtk_box_append(GTK_BOX(hdr), bk); gtk_box_append(GTK_BOX(hdr), tit); gtk_box_append(GTK_BOX(outer), hdr);
    GtkWidget *sw = gtk_scrolled_window_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC); gtk_widget_set_vexpand(sw, TRUE);
    gtk_widget_set_margin_start(vb, 16); gtk_widget_set_margin_end(vb, 16); gtk_widget_set_margin_bottom(vb, 16);
    gtk_box_append(GTK_BOX(vb), mk_sec("Tampilan"));
    gtk_box_append(GTK_BOX(vb), mk_sw_row("Mode Terang (Light)", -1, ui_is_light_mode(), G_CALLBACK(on_light_chg)));
    GtkWidget *s1 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL); gtk_widget_add_css_class(s1, "wa-menu-sep"); gtk_box_append(GTK_BOX(vb), s1);
    gtk_box_append(GTK_BOX(vb), mk_sec("Privasi & Blur (hover untuk lihat)"));
    static const char *LBL[5] = {"Blur isi pesan", "Blur preview chat", "Blur nama kontak", "Blur foto & video", "Blur foto profil"};
    uint8_t *fl = ui_privacy_flags();
    for (int i = 0; i < 5; ++i) gtk_box_append(GTK_BOX(vb), mk_sw_row(LBL[i], i, fl[i], G_CALLBACK(on_sw_chg)));
    GtkWidget *ball = gtk_button_new_with_label("Toggle Semua Blur (Alt+X)");
    gtk_widget_add_css_class(ball, "wa-chip"); g_signal_connect(ball, "clicked", G_CALLBACK(on_toggle_all_btn), NULL);
    gtk_box_append(GTK_BOX(vb), ball);
    GtkWidget *s2 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL); gtk_widget_add_css_class(s2, "wa-menu-sep"); gtk_box_append(GTK_BOX(vb), s2);
    gtk_box_append(GTK_BOX(vb), mk_sec("Kunci layar"));
    g_pw_ent = gtk_password_entry_new(); gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(g_pw_ent), TRUE);
    gtk_widget_add_css_class(g_pw_ent, "wa-search"); g_object_set(g_pw_ent, "placeholder-text", "Sandi baru (kosong = hapus)", NULL);
    g_pw_st = gtk_label_new(ui_privacy_has_pass() ? "Status: Sandi aktif" : "Status: Tidak dikunci");
    gtk_widget_add_css_class(g_pw_st, "chat-sub"); gtk_label_set_xalign(GTK_LABEL(g_pw_st), 0.0f);
    GtkWidget *pr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *bs = gtk_button_new_with_label("Simpan"), *bl = gtk_button_new_with_label("Kunci (Ctrl+Shift+L)");
    gtk_widget_add_css_class(bs, "auth-btn"); gtk_widget_add_css_class(bl, "wa-chip");
    g_signal_connect(bs, "clicked", G_CALLBACK(on_save_pw), NULL); g_signal_connect(bl, "clicked", G_CALLBACK(on_lock_now), NULL);
    gtk_box_append(GTK_BOX(pr), bs); gtk_box_append(GTK_BOX(pr), bl);
    gtk_box_append(GTK_BOX(vb), g_pw_ent); gtk_box_append(GTK_BOX(vb), g_pw_st); gtk_box_append(GTK_BOX(vb), pr);
    GtkWidget *s3 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL); gtk_widget_add_css_class(s3, "wa-menu-sep"); gtk_box_append(GTK_BOX(vb), s3);
    gtk_box_append(GTK_BOX(vb), mk_sec("Sistem"));
    GtkWidget *blog = gtk_button_new_with_label("Protocol Logs");
    gtk_widget_add_css_class(blog, "wa-chip"); g_signal_connect(blog, "clicked", G_CALLBACK(ui_on_toggle_logs), NULL);
    gtk_box_append(GTK_BOX(vb), blog);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), vb); gtk_box_append(GTK_BOX(outer), sw);
    return outer;
}
