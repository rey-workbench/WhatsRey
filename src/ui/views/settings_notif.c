#include "ui/internal.h"
#include "config/app.h"

typedef struct { const char *title, *sub; } notif_opt_t;
static const notif_opt_t OPTS[7] = {
    {"Notifikasi pesan", "Tampilkan notifikasi untuk pesan masuk"},
    {"Tampilkan pratinjau", "Tampilkan teks pesan di dalam notifikasi"},
    {"Suara notifikasi", "Putar suara saat pesan baru diterima"},
    {"Notifikasi grup", "Tampilkan notifikasi untuk pesan dari grup"},
    {"Suara panggilan", "Putar nada dering saat ada panggilan masuk"},
    {"Auto-download media", "Unduh foto, video, dan audio otomatis"},
    {"Minimize ke tray", "Tetap online di background saat jendela ditutup"},
};
static const char *CFG_KEYS[2] = {"cfg:autodl", "cfg:tray"};
static int g_on[7] = {1, 1, 1, 1, 1, 1, 1};

static void on_toggle(GObject *s, GParamSpec *p, gpointer d) {
    (void)p; int idx = GPOINTER_TO_INT(d) % 7, v = gtk_switch_get_active(GTK_SWITCH(s)) ? 1 : 0;
    g_on[idx] = v;
    if (idx >= 5) ui_cfg_flag_set(CFG_KEYS[idx - 5], v);
}
static void add_row(GtkWidget *grp, int i) {
    if (gtk_widget_get_first_child(grp)) {
        GtkWidget *sep = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_add_css_class(sep, "wa-menu-sep");
        gtk_box_append(GTK_BOX(grp), sep);
    }
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12), *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *t = gtk_label_new(OPTS[i].title), *s = gtk_label_new(OPTS[i].sub), *sw = gtk_switch_new();
    gtk_widget_add_css_class(r, "set-row"); gtk_widget_add_css_class(t, "chat-title"); gtk_widget_add_css_class(s, "contact-preview");
    gtk_label_set_xalign(GTK_LABEL(t), 0.0f); gtk_label_set_xalign(GTK_LABEL(s), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(s), TRUE); gtk_widget_set_hexpand(col, TRUE);
    gtk_switch_set_active(GTK_SWITCH(sw), g_on[i]); gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    g_signal_connect(sw, "notify::active", G_CALLBACK(on_toggle), GINT_TO_POINTER(i));
    gtk_box_append(GTK_BOX(col), t); gtk_box_append(GTK_BOX(col), s);
    gtk_box_append(GTK_BOX(r), col); gtk_box_append(GTK_BOX(r), sw); gtk_box_append(GTK_BOX(grp), r);
}
static void on_test(GtkButton *b, gpointer d) { (void)b; (void)d; ui_gtk_notify(APP_NAME, "Notifikasi uji coba berhasil!"); }

void ui_settings_notif_fill(GtkWidget *box) {
    GtkWidget *sub = gtk_label_new("Kelola notifikasi, auto-download, dan tray");
    gtk_widget_add_css_class(sub, "contact-preview"); gtk_label_set_xalign(GTK_LABEL(sub), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(sub), TRUE); gtk_box_append(GTK_BOX(box), sub);
    GtkWidget *g1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), *g2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(g1, "set-group"); gtk_widget_add_css_class(g2, "set-group");
    g_on[5] = ui_cfg_flag_get(CFG_KEYS[0], 1); g_on[6] = ui_cfg_flag_get(CFG_KEYS[1], 1);
    for (int i = 0; i < 3; ++i) add_row(g1, i);
    for (int i = 3; i < 7; ++i) add_row(g2, i);
    GtkWidget *tb = gtk_button_new_with_label("Kirim notifikasi uji coba");
    gtk_widget_add_css_class(tb, "wa-chip"); gtk_widget_set_halign(tb, GTK_ALIGN_START);
    g_signal_connect(tb, "clicked", G_CALLBACK(on_test), NULL);
    gtk_box_append(GTK_BOX(box), g1); gtk_box_append(GTK_BOX(box), g2); gtk_box_append(GTK_BOX(box), tb);
}
