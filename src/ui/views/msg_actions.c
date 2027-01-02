#include "ui/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { int act, from_me; char id[64], text[128], emoji[16]; GtkWidget *pop; } act_ctx_t;
typedef struct { int from_me, built; char id[64], text[128], reaction[16]; GtkWidget *act, *rb; } hov_ctx_t;

static void on_act_click(GtkButton *btn, gpointer data) {
    act_ctx_t *c = data; if (c->pop) gtk_popover_popdown(GTK_POPOVER(c->pop));
    if (c->act == 99) { gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(btn)), c->text); return; }
    if (c->act == 98) { ui_star_toggle(c->id); ui_defer_render_messages(); return; }
    if (c->act == 4) { ui_show_delete_dialog(c->id, c->from_me); return; } else if (c->act == 1 || c->act == 3) ui_set_composer_mode(c->act, c->id, c->from_me, c->text);
    else if (g_ui.action_cb && g_ui.active_jid[0])
        g_ui.action_cb(g_ui.active_jid, c->act, c->id, c->from_me, c->emoji);
}
static void free_ctx(gpointer d, GClosure *cl) { (void)cl; free(d); }
static void add_act_item(GtkBox *box, GtkWidget *pop, const char *ico, const char *lbl,
                         const char *css, const hov_ctx_t *h, int act, const char *emo) {
    GtkWidget *b = gtk_button_new(); gtk_widget_add_css_class(b, css);
    if (ico) {
        GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12), *im = gtk_image_new_from_icon_name(ico);
        gtk_image_set_pixel_size(GTK_IMAGE(im), 16); gtk_widget_set_valign(im, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(r), im); gtk_box_append(GTK_BOX(r), gtk_label_new(lbl)); gtk_button_set_child(GTK_BUTTON(b), r);
    } else gtk_button_set_label(GTK_BUTTON(b), lbl);
    act_ctx_t *c = calloc(1, sizeof(*c)); c->act = act; c->from_me = h->from_me; c->pop = pop;
    snprintf(c->id, sizeof(c->id), "%s", h->id); snprintf(c->text, sizeof(c->text), "%.127s", h->text);
    if (emo) snprintf(c->emoji, sizeof(c->emoji), "%s", emo);
    g_signal_connect_data(b, "clicked", G_CALLBACK(on_act_click), c, free_ctx, 0); gtk_box_append(box, b);
}
static GtkWidget *make_react_card(GtkWidget *pop, const hov_ctx_t *h) {
    GtkWidget *erow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2); gtk_widget_add_css_class(erow, "wa-react-card");
    static const char *EM[6] = {"\xF0\x9F\x91\x8D", "\xE2\x9D\xA4\xEF\xB8\x8F", "\xF0\x9F\x98\x82",
                                "\xF0\x9F\x98\xAE", "\xF0\x9F\x98\xA2", "\xF0\x9F\x99\x8F"};
    for (int i = 0; i < 6; ++i) {
        add_act_item(GTK_BOX(erow), pop, NULL, EM[i], "emoji-btn", h, 2, EM[i]);
        if (h->reaction[0] && strcmp(h->reaction, EM[i]) == 0)
            gtk_widget_add_css_class(gtk_widget_get_last_child(erow), "react-active");
    }
    return erow;
}
static void ensure_popovers(hov_ctx_t *h) {
    if (h->built) return;
    h->built = 1;
    GtkWidget *rpop = gtk_popover_new(), *mpop = gtk_popover_new();
    gtk_popover_set_has_arrow(GTK_POPOVER(rpop), FALSE); gtk_widget_add_css_class(rpop, "msg-pop"); gtk_popover_set_position(GTK_POPOVER(rpop), GTK_POS_TOP);
    gtk_popover_set_child(GTK_POPOVER(rpop), make_react_card(rpop, h)); gtk_menu_button_set_popover(GTK_MENU_BUTTON(h->rb), rpop);
    gtk_popover_set_has_arrow(GTK_POPOVER(mpop), FALSE); gtk_widget_add_css_class(mpop, "msg-pop"); gtk_popover_set_position(GTK_POPOVER(mpop), GTK_POS_TOP);
    GtkWidget *wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6), *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(col, "wa-menu-card"); gtk_widget_set_halign(col, h->from_me ? GTK_ALIGN_END : GTK_ALIGN_START);
    add_act_item(GTK_BOX(col), mpop, "wa-reply-symbolic", "Balas", "msg-menu-item", h, 1, NULL);
    add_act_item(GTK_BOX(col), mpop, "wa-copy-symbolic", "Salin", "msg-menu-item", h, 99, NULL);
    add_act_item(GTK_BOX(col), mpop, "wa-info-symbolic", ui_star_is(h->id) ? "Hapus bintang" : "Bintangi", "msg-menu-item", h, 98, NULL);
    if (h->from_me) {
        add_act_item(GTK_BOX(col), mpop, "wa-edit-symbolic", "Edit", "msg-menu-item", h, 3, NULL);
        GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL); gtk_widget_add_css_class(sep, "wa-menu-sep"); gtk_box_append(GTK_BOX(col), sep);
        add_act_item(GTK_BOX(col), mpop, "wa-delete-symbolic", "Hapus", "msg-menu-item", h, 4, NULL);
    }
    gtk_box_append(GTK_BOX(wrap), make_react_card(mpop, h)); gtk_box_append(GTK_BOX(wrap), col);
    gtk_popover_set_child(GTK_POPOVER(mpop), wrap); gtk_menu_button_set_popover(GTK_MENU_BUTTON(h->act), mpop);
}
static void on_row_rclick(GtkGestureClick *g, int n, double x, double y, gpointer d) { (void)n; (void)x; (void)y; hov_ctx_t *h = d; gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED); ensure_popovers(h); gtk_menu_button_popup(GTK_MENU_BUTTON(h->act)); }
static void on_row_enter(GtkEventControllerMotion *c, double x, double y, gpointer d) { (void)c; (void)x; (void)y; hov_ctx_t *h = d; ensure_popovers(h); gtk_widget_set_opacity(h->act, 1.0); gtk_widget_set_opacity(h->rb, 1.0); }
static void on_row_leave(GtkEventControllerMotion *c, gpointer d) {
    (void)c; hov_ctx_t *h = d;
    if (gtk_menu_button_get_active(GTK_MENU_BUTTON(h->act)) || gtk_menu_button_get_active(GTK_MENU_BUTTON(h->rb))) return;
    gtk_widget_set_opacity(h->act, 0.0); gtk_widget_set_opacity(h->rb, 0.0);
}
static GtkWidget *make_icon_mbtn(const char *ico) {
    GtkWidget *mb = gtk_menu_button_new(), *im = gtk_image_new_from_icon_name(ico);
    gtk_image_set_pixel_size(GTK_IMAGE(im), 16); gtk_widget_set_valign(im, GTK_ALIGN_CENTER); gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), im);
    gtk_widget_add_css_class(mb, "msg-react-btn"); gtk_widget_set_valign(mb, GTK_ALIGN_CENTER); return mb;
}
GtkWidget *ui_wrap_bubble_hover(GtkWidget *bubble, const wa_chat_msg_t *m) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_halign(row, m->from_me ? GTK_ALIGN_END : GTK_ALIGN_START);
    if (m->from_me) gtk_widget_set_margin_start(row, 80); else gtk_widget_set_margin_end(row, 80);
    if (!m->id[0]) { gtk_box_append(GTK_BOX(row), bubble); return row; }
    GtkWidget *ov = gtk_overlay_new(), *act = make_icon_mbtn("wa-arrow-drop-down-symbolic"), *rb = make_icon_mbtn("wa-mood-symbolic");
    gtk_widget_set_valign(ov, GTK_ALIGN_CENTER); gtk_overlay_set_child(GTK_OVERLAY(ov), bubble);
    if (m->reaction[0]) {
        GtkWidget *rp = gtk_label_new(m->reaction); gtk_widget_add_css_class(rp, "react-pill");
        gtk_widget_set_valign(rp, GTK_ALIGN_END); gtk_widget_set_halign(rp, m->from_me ? GTK_ALIGN_END : GTK_ALIGN_START);
        if (m->from_me) gtk_widget_set_margin_end(rp, 6); else gtk_widget_set_margin_start(rp, 6);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), rp);
    }
    gtk_widget_set_opacity(act, 0.0); gtk_widget_set_opacity(rb, 0.0);
    if (m->from_me) { gtk_box_append(GTK_BOX(row), act); gtk_box_append(GTK_BOX(row), rb); gtk_box_append(GTK_BOX(row), ov); }
    else { gtk_box_append(GTK_BOX(row), ov); gtk_box_append(GTK_BOX(row), rb); gtk_box_append(GTK_BOX(row), act); }
    hov_ctx_t *h = calloc(1, sizeof(*h)); h->from_me = m->from_me; h->act = act; h->rb = rb;
    snprintf(h->id, sizeof(h->id), "%s", m->id); snprintf(h->text, sizeof(h->text), "%.127s", m->text);
    snprintf(h->reaction, sizeof(h->reaction), "%s", m->reaction);
    g_object_set_data_full(G_OBJECT(row), "hctx", h, free);
    GtkEventController *mc = gtk_event_controller_motion_new();
    g_signal_connect(mc, "enter", G_CALLBACK(on_row_enter), h); g_signal_connect(mc, "leave", G_CALLBACK(on_row_leave), h);
    gtk_widget_add_controller(row, mc);
    GtkGesture *rc = gtk_gesture_click_new(); gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rc), 3);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(rc), GTK_PHASE_CAPTURE);
    g_signal_connect(rc, "pressed", G_CALLBACK(on_row_rclick), h); gtk_widget_add_controller(bubble, GTK_EVENT_CONTROLLER(rc));
    return row;
}
