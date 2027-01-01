#include "ui/internal.h"
#include <stdlib.h>
#include <string.h>

gboolean ui_scroll_chat_bottom(gpointer data) {
    (void)data;
    if (!g_ui.sw_chat) return G_SOURCE_REMOVE;
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(g_ui.sw_chat);
    gtk_adjustment_set_value(adj, gtk_adjustment_get_upper(adj));
    return G_SOURCE_REMOVE;
}

static void on_vadj_changed(GtkAdjustment *adj, gpointer d) {
    GtkWidget *btn = d;
    double rem = gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj) - gtk_adjustment_get_value(adj);
    gtk_widget_set_visible(btn, rem > 80.0);
}

static void on_scroll_down_clicked(GtkButton *b, gpointer d) {
    (void)b;
    GtkAdjustment *adj = d;
    gtk_adjustment_set_value(adj, gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj));
}

void ui_attach_scroll_fab(GtkWidget *ov, GtkScrolledWindow *sw) {
    GtkWidget *btn = gtk_button_new_from_icon_name("go-down-symbolic");
    gtk_widget_add_css_class(btn, "scroll-down-btn");
    gtk_widget_set_tooltip_text(btn, "Ke pesan terbaru");
    gtk_widget_set_halign(btn, GTK_ALIGN_END);
    gtk_widget_set_valign(btn, GTK_ALIGN_END);
    gtk_widget_set_visible(btn, FALSE);
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(sw);
    g_signal_connect(btn, "clicked", G_CALLBACK(on_scroll_down_clicked), adj);
    g_signal_connect_object(adj, "value-changed", G_CALLBACK(on_vadj_changed), btn, 0);
    g_signal_connect_object(adj, "changed", G_CALLBACK(on_vadj_changed), btn, 0);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), btn);
}

GtkWidget *ui_build_chat_view(void) {
    GtkWidget *ov = gtk_overlay_new(), *sw = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(ov, TRUE); gtk_widget_set_vexpand(ov, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(ov), ui_build_chat_bg());
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_add_css_class(sw, "wa-chat-bg"); gtk_widget_set_hexpand(sw, TRUE); gtk_widget_set_vexpand(sw, TRUE);
    g_ui.sw_chat = GTK_SCROLLED_WINDOW(sw);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(box, TRUE); gtk_widget_set_halign(box, GTK_ALIGN_FILL);
    gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 12);
    gtk_widget_set_margin_start(box, 24); gtk_widget_set_margin_end(box, 24);
    g_ui.box_chat = GTK_BOX(box); gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), sw); ui_attach_scroll_fab(ov, GTK_SCROLLED_WINDOW(sw));
    return ov;
}

static guint g_typ_tmr = 0;
static gboolean on_typ_expire(gpointer d) {
    (void)d; g_typ_tmr = 0; ui_render_contacts(); ui_update_chat_header(); return G_SOURCE_REMOVE;
}
const char *ui_contact_preview(const wa_contact_t *c, int *st, int *typ, const char **ico) {
    int ps = WA_PRES_UNKNOWN; int64_t ls = 0; *typ = 0; *st = 0; if (ico) *ico = NULL;
    if (store_get_presence(c->jid, &ps, &ls) == 0 && (ps == WA_PRES_COMPOSING || ps == WA_PRES_RECORDING)) {
        if (!g_typ_tmr) g_typ_tmr = g_timeout_add_seconds(16, on_typ_expire, NULL);
        *typ = 1; return ps == WA_PRES_RECORDING ? "merekam audio..." : "mengetik...";
    }
    *st = store_get_last_msg_status(c->jid); const char *m = c->last_msg;
    static const struct { const char *p; size_t n; const char *l, *ic; } mp[] = {
        {"[Gambar]", 8, "Foto", "image-x-generic-symbolic"}, {"[Video]", 7, "Video", "video-x-generic-symbolic"}, {"[GIF]", 5, "GIF", "video-x-generic-symbolic"},
        {"[Voice", 6, "Pesan suara", "audio-input-microphone-symbolic"}, {"[PTT]", 5, "Pesan suara", "audio-input-microphone-symbolic"},
        {"[Audio]", 7, "Audio", "audio-x-generic-symbolic"}, {"[Stiker]", 8, "Stiker", "face-smile-symbolic"}, {"[Dokumen]", 9, "Dokumen", "text-x-generic-symbolic"} };
    for (size_t i = 0; i < 8; ++i) if (strncmp(m, mp[i].p, mp[i].n) == 0) { if (ico) *ico = mp[i].ic; return mp[i].l; }
    return m;
}

static void on_read_more(GtkButton *b, gpointer d) {
    const char *full = g_object_get_data(G_OBJECT(b), "full");
    if (full && GTK_IS_LABEL(d)) ui_set_formatted_text(GTK_LABEL(d), full, 1);
    gtk_widget_set_visible(GTK_WIDGET(b), FALSE);
}

GtkWidget *ui_make_msg_body(const char *text) {
    if (!text) return ui_make_msg_label("");
    size_t len = strlen(text), cut = 0; int nl = 0;
    for (size_t i = 0; i < len; ++i) {
        if (text[i] == '\n') nl++;
        if (!cut && (i >= 420 || nl >= 11)) cut = i;
    }
    if (!cut || len - cut < 40) return ui_make_msg_label(text);
    while (cut > 0 && ((unsigned char)text[cut] & 0xC0) == 0x80) cut--;
    char prev[480]; size_t n = cut < sizeof(prev) - 5 ? cut : sizeof(prev) - 5;
    memcpy(prev, text, n); memcpy(prev + n, "...", 4);
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *lt = ui_make_msg_label(prev);
    GtkWidget *bm = gtk_button_new_with_label("Baca selengkapnya");
    gtk_widget_add_css_class(bm, "auth-link"); gtk_widget_set_halign(bm, GTK_ALIGN_START);
    g_object_set_data_full(G_OBJECT(bm), "full", strdup(text), free);
    g_signal_connect(bm, "clicked", G_CALLBACK(on_read_more), lt);
    gtk_box_append(GTK_BOX(vb), lt); gtk_box_append(GTK_BOX(vb), bm);
    return vb;
}
