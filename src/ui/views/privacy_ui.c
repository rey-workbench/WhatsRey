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
    gtk_widget_add_css_class(l, "set-sec"); gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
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
GtkWidget *ui_build_settings_view(void) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(outer, "wa-sidebar"); gtk_widget_set_size_request(outer, 320, -1);
    GtkWidget *tit = gtk_label_new("Pengaturan");
    gtk_widget_add_css_class(tit, "sidebar-title"); gtk_label_set_xalign(GTK_LABEL(tit), 0.0f);
    gtk_widget_set_margin_top(tit, 14); gtk_widget_set_margin_bottom(tit, 10); gtk_widget_set_margin_start(tit, 16);
    gtk_box_append(GTK_BOX(outer), tit);
    GtkWidget *sw = gtk_scrolled_window_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_widget_set_margin_start(vb, 12); gtk_widget_set_margin_end(vb, 12); gtk_widget_set_margin_bottom(vb, 16);
    GtkWidget *c0 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8); gtk_widget_add_css_class(c0, "set-card");
    gtk_box_append(GTK_BOX(c0), mk_sec("TAMPILAN"));
    gtk_box_append(GTK_BOX(c0), mk_sw_row("Mode Terang (Light)", -1, ui_is_light_mode(), G_CALLBACK(on_light_chg)));
    gtk_box_append(GTK_BOX(vb), c0);
    GtkWidget *c1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10); gtk_widget_add_css_class(c1, "set-card");
    gtk_box_append(GTK_BOX(c1), mk_sec("PRIVASI & BLUR (HOVER UNTUK LIHAT)"));
    static const char *LBL[5] = {"Blur isi pesan", "Blur preview chat", "Blur nama kontak", "Blur foto & video", "Blur foto profil"};
    uint8_t *fl = ui_privacy_flags();
    for (int i = 0; i < 5; ++i) gtk_box_append(GTK_BOX(c1), mk_sw_row(LBL[i], i, fl[i], G_CALLBACK(on_sw_chg)));
    GtkWidget *ball = gtk_button_new_with_label("Toggle Semua Blur (Alt+X)");
    gtk_widget_add_css_class(ball, "wa-chip"); g_signal_connect(ball, "clicked", G_CALLBACK(on_toggle_all_btn), NULL);
    gtk_box_append(GTK_BOX(c1), ball); gtk_box_append(GTK_BOX(vb), c1);
    GtkWidget *c2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8); gtk_widget_add_css_class(c2, "set-card");
    gtk_box_append(GTK_BOX(c2), mk_sec("KUNCI LAYAR KATA SANDI"));
    g_pw_ent = gtk_password_entry_new(); gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(g_pw_ent), TRUE);
    gtk_widget_add_css_class(g_pw_ent, "wa-search"); g_object_set(g_pw_ent, "placeholder-text", "Sandi baru (kosong = hapus)", NULL);
    g_pw_st = gtk_label_new(ui_privacy_has_pass() ? "Status: Sandi aktif" : "Status: Tidak dikunci");
    gtk_widget_add_css_class(g_pw_st, "chat-sub"); gtk_label_set_xalign(GTK_LABEL(g_pw_st), 0.0f);
    GtkWidget *pr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *bs = gtk_button_new_with_label("Simpan"), *bl = gtk_button_new_with_label("Kunci (Ctrl+Shift+L)");
    gtk_widget_add_css_class(bs, "auth-btn"); gtk_widget_add_css_class(bl, "wa-chip");
    g_signal_connect(bs, "clicked", G_CALLBACK(on_save_pw), NULL); g_signal_connect(bl, "clicked", G_CALLBACK(on_lock_now), NULL);
    gtk_box_append(GTK_BOX(pr), bs); gtk_box_append(GTK_BOX(pr), bl);
    gtk_box_append(GTK_BOX(c2), g_pw_ent); gtk_box_append(GTK_BOX(c2), g_pw_st); gtk_box_append(GTK_BOX(c2), pr);
    gtk_box_append(GTK_BOX(vb), c2);
    GtkWidget *c3 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8); gtk_widget_add_css_class(c3, "set-card");
    gtk_box_append(GTK_BOX(c3), mk_sec("SISTEM & SESI"));
    GtkWidget *sr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *blog = gtk_button_new_with_label("Protocol Logs"), *brst = gtk_button_new_with_label("Reset Session");
    gtk_widget_add_css_class(blog, "wa-chip"); gtk_widget_add_css_class(brst, "wa-chip");
    g_signal_connect(blog, "clicked", G_CALLBACK(ui_on_toggle_logs), NULL); g_signal_connect(brst, "clicked", G_CALLBACK(ui_on_reset_session), NULL);
    gtk_box_append(GTK_BOX(sr), blog); gtk_box_append(GTK_BOX(sr), brst);
    gtk_box_append(GTK_BOX(c3), sr); gtk_box_append(GTK_BOX(vb), c3);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), vb); gtk_box_append(GTK_BOX(outer), sw);
    return outer;
}
