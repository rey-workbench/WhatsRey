#include "ui/internal.h"
#include "config/compat.h"
#include "store/store.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static GtkWidget *g_hdr_avatar_slot = NULL;

static void on_hdr_info(GtkGestureClick *g, int n, double x, double y, gpointer d) { (void)g; (void)n; (void)x; (void)y; (void)d; if (g_ui.active_jid[0]) ui_open_contact_info(g_ui.active_jid); }
static void on_hdr_call(GtkButton *b, gpointer d) { (void)b; (void)d; ui_gtk_notify("WhatsRey", "Panggilan WebRTC belum didukung"); }
static void on_hdr_search(GtkButton *b, gpointer d) { (void)b; (void)d; if (g_ui.ent_search) gtk_widget_grab_focus(GTK_WIDGET(g_ui.ent_search)); }
static GtkWidget *hdr_icon_btn(const char *icon, const char *tip, GCallback cb) {
    GtkWidget *b = gtk_button_new_from_icon_name(icon);
    gtk_widget_add_css_class(b, "icon-btn"); gtk_widget_set_tooltip_text(b, tip);
    gtk_widget_set_halign(b, GTK_ALIGN_CENTER); gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    if (cb) g_signal_connect(b, "clicked", cb, NULL);
    return b;
}

static void fmt_presence(const char *jid, char *out, size_t cap) {
    int st = WA_PRES_UNKNOWN; int64_t ls = 0; out[0] = '\0';
    if (store_get_presence(jid, &st, &ls) != 0) return;
    if (st == WA_PRES_AVAILABLE) snprintf(out, cap, "online");
    else if (st == WA_PRES_COMPOSING) snprintf(out, cap, "mengetik...");
    else if (st == WA_PRES_RECORDING) snprintf(out, cap, "merekam audio...");
    else if (st == WA_PRES_UNAVAILABLE && ls > 0) {
        time_t now = time(NULL), t = (time_t)ls; struct tm tn, tv;
        wa_localtime(&now, &tn); wa_localtime(&t, &tv);
        if (tn.tm_year == tv.tm_year && tn.tm_yday == tv.tm_yday) snprintf(out, cap, "terakhir dilihat hari ini pukul %02d:%02d", tv.tm_hour, tv.tm_min);
        else if (tn.tm_year == tv.tm_year && tn.tm_yday == tv.tm_yday + 1) snprintf(out, cap, "terakhir dilihat kemarin pukul %02d:%02d", tv.tm_hour, tv.tm_min);
        else snprintf(out, cap, "terakhir dilihat %02d/%02d/%04d pukul %02d:%02d", tv.tm_mday, tv.tm_mon + 1, tv.tm_year + 1900, tv.tm_hour, tv.tm_min);
    }
}

GtkWidget *ui_build_chat_header(void) {
    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(hdr, "wa-chat-hdr");
    gtk_widget_set_size_request(hdr, -1, 56);
    gtk_widget_set_vexpand(hdr, FALSE);

    GtkWidget *slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(slot, 38, 38);
    gtk_widget_set_hexpand(slot, FALSE); gtk_widget_set_vexpand(slot, FALSE);
    gtk_widget_set_halign(slot, GTK_ALIGN_START); gtk_widget_set_valign(slot, GTK_ALIGN_CENTER);
    gtk_widget_set_overflow(slot, GTK_OVERFLOW_HIDDEN);
    gtk_widget_add_css_class(slot, "avatar-default");
    gtk_widget_set_visible(slot, FALSE);
    GtkWidget *img = gtk_image_new_from_icon_name("avatar-default-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(img), 20); gtk_widget_set_size_request(img, 38, 38);
    gtk_widget_set_halign(img, GTK_ALIGN_CENTER); gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(slot), img);
    g_hdr_avatar_slot = slot; g_ui.img_chat_hdr = GTK_IMAGE(img);
    gtk_box_append(GTK_BOX(hdr), slot);

    GtkWidget *titles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_hexpand(titles, TRUE); gtk_widget_set_valign(titles, GTK_ALIGN_CENTER);
    GtkWidget *name = gtk_label_new("Pilih obrolan"), *sub = gtk_label_new("");
    gtk_widget_add_css_class(name, "chat-title"); gtk_widget_add_css_class(sub, "chat-sub");
    gtk_label_set_xalign(GTK_LABEL(name), 0.0f); gtk_widget_set_halign(name, GTK_ALIGN_FILL);
    gtk_label_set_xalign(GTK_LABEL(sub), 0.0f); gtk_widget_set_halign(sub, GTK_ALIGN_FILL);
    gtk_label_set_ellipsize(GTK_LABEL(sub), PANGO_ELLIPSIZE_END);
    g_ui.lbl_chat_hdr = GTK_LABEL(name); g_ui.lbl_chat_sub = GTK_LABEL(sub); g_ui.lbl_status = GTK_LABEL(sub);
    gtk_box_append(GTK_BOX(titles), name); gtk_box_append(GTK_BOX(titles), sub);
    gtk_widget_set_cursor_from_name(titles, "pointer");
    GtkGesture *hg = gtk_gesture_click_new(); g_signal_connect(hg, "released", G_CALLBACK(on_hdr_info), NULL);
    gtk_widget_add_controller(titles, GTK_EVENT_CONTROLLER(hg));
    gtk_box_append(GTK_BOX(hdr), titles);

    gtk_box_append(GTK_BOX(hdr), hdr_icon_btn("wa-videocam-symbolic", "Telepon video", G_CALLBACK(on_hdr_call)));
    gtk_box_append(GTK_BOX(hdr), hdr_icon_btn("wa-call-symbolic", "Telepon suara", G_CALLBACK(on_hdr_call)));
    gtk_box_append(GTK_BOX(hdr), hdr_icon_btn("wa-search-symbolic", "Cari di obrolan", G_CALLBACK(on_hdr_search)));
    GtkWidget *cm = gtk_menu_button_new(); gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(cm), "wa-more-vert-symbolic");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(cm), ui_build_chat_menu()); gtk_widget_add_css_class(cm, "icon-btn"); gtk_widget_set_valign(cm, GTK_ALIGN_CENTER); gtk_box_append(GTK_BOX(hdr), cm);
    return hdr;
}

void ui_update_chat_header(void) {
    if (!g_ui.lbl_chat_hdr || !g_ui.active_jid[0]) return;
    char disp[128], psub[256];
    int has_name = (store_get_contact_name(g_ui.active_jid, disp, sizeof(disp)) == 0);
    if (!has_name) ui_format_jid(g_ui.active_jid, disp, sizeof(disp));
    gtk_label_set_text(g_ui.lbl_chat_hdr, disp);
    if (strstr(g_ui.active_jid, "@g.us")) { if (g_ui.group_members_cb) g_ui.group_members_cb(g_ui.active_jid, psub, sizeof(psub)); else psub[0] = '\0'; }
    else fmt_presence(g_ui.active_jid, psub, sizeof(psub));
    if (g_ui.lbl_chat_sub) {
        gtk_label_set_text(g_ui.lbl_chat_sub, psub);
        gtk_widget_set_visible(GTK_WIDGET(g_ui.lbl_chat_sub), psub[0] != '\0');
    }
    if (g_ui.img_chat_hdr && g_hdr_avatar_slot) {
        char pp[576]; store_jid_path("pp_", g_ui.active_jid, ".jpg", pp, sizeof(pp));
        GdkTexture *tex = ui_load_thumb_tex(pp, 48, 48);
        if (tex) gtk_image_set_from_paintable(g_ui.img_chat_hdr, GDK_PAINTABLE(tex));
        else gtk_image_set_from_icon_name(g_ui.img_chat_hdr, "avatar-default-symbolic");
        gtk_image_set_pixel_size(g_ui.img_chat_hdr, tex ? 38 : 20);
        gtk_widget_remove_css_class(g_hdr_avatar_slot, tex ? "avatar-default" : "avatar");
        gtk_widget_add_css_class(g_hdr_avatar_slot, tex ? "avatar" : "avatar-default");
        gtk_widget_set_visible(g_hdr_avatar_slot, TRUE);
    }
}
