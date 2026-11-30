#include "ui/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { int act, from_me; char id[96], text[128], emoji[16]; GtkWidget *pop; } act_ctx_t;
static void on_act_click(GtkButton *btn, gpointer data) {
    act_ctx_t *c = data; if (c->pop) gtk_popover_popdown(GTK_POPOVER(c->pop));
    if (c->act == 99) { gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(btn)), c->text); return; }
    if (c->act == 1 || c->act == 3) ui_set_composer_mode(c->act, c->id, c->from_me, c->text);
    else if (g_ui.action_cb && g_ui.active_jid[0])
        g_ui.action_cb(g_ui.active_jid, c->act, c->id, c->from_me, c->emoji);
}
static void free_ctx(gpointer d, GClosure *cl) { (void)cl; free(d); }
static void add_act_item(GtkBox *box, GtkWidget *pop, const char *ico, const char *lbl,
                         const char *css, const wa_chat_msg_t *m, int act, const char *emo) {
    GtkWidget *b = gtk_button_new(); gtk_widget_add_css_class(b, css);
    if (ico) {
        GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        gtk_box_append(GTK_BOX(r), gtk_image_new_from_icon_name(ico));
        gtk_box_append(GTK_BOX(r), gtk_label_new(lbl)); gtk_button_set_child(GTK_BUTTON(b), r);
    } else gtk_button_set_label(GTK_BUTTON(b), lbl);
    act_ctx_t *c = calloc(1, sizeof(*c)); c->act = act; c->from_me = m->from_me; c->pop = pop;
    snprintf(c->id, sizeof(c->id), "%s", m->id); snprintf(c->text, sizeof(c->text), "%.127s", m->text);
    if (emo) snprintf(c->emoji, sizeof(c->emoji), "%s", emo);
    g_signal_connect_data(b, "clicked", G_CALLBACK(on_act_click), c, free_ctx, 0); gtk_box_append(box, b);
}
static GtkWidget *make_react_card(GtkWidget *pop, const wa_chat_msg_t *m) {
    GtkWidget *erow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2); gtk_widget_add_css_class(erow, "wa-react-card");
    static const char *EM[6] = {"\xF0\x9F\x91\x8D", "\xE2\x9D\xA4\xEF\xB8\x8F", "\xF0\x9F\x98\x82",
                                "\xF0\x9F\x98\xAE", "\xF0\x9F\x98\xA2", "\xF0\x9F\x99\x8F"};
    for (int i = 0; i < 6; ++i) {
        add_act_item(GTK_BOX(erow), pop, NULL, EM[i], "emoji-btn", m, 2, EM[i]);
        if (m->reaction[0] && strcmp(m->reaction, EM[i]) == 0)
            gtk_widget_add_css_class(gtk_widget_get_last_child(erow), "react-active");
    }
    return erow;
}
static GtkWidget *make_react_btn(const wa_chat_msg_t *m) {
    GtkWidget *mb = gtk_menu_button_new(), *pop = gtk_popover_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "face-smile-symbolic");
    gtk_widget_add_css_class(mb, "msg-react-btn"); gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE); gtk_widget_add_css_class(pop, "msg-pop");
    gtk_popover_set_position(GTK_POPOVER(pop), GTK_POS_TOP);
    gtk_popover_set_child(GTK_POPOVER(pop), make_react_card(pop, m));
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop); return mb;
}
static GtkWidget *make_menu_btn(const wa_chat_msg_t *m) {
    GtkWidget *mb = gtk_menu_button_new(), *pop = gtk_popover_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "pan-down-symbolic");
    gtk_widget_add_css_class(mb, "msg-hover-btn");
    gtk_widget_add_css_class(mb, m->from_me ? "msg-hover-me" : "msg-hover-them");
    gtk_widget_set_halign(mb, GTK_ALIGN_END); gtk_widget_set_valign(mb, GTK_ALIGN_START);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE); gtk_widget_add_css_class(pop, "msg-pop");
    gtk_popover_set_position(GTK_POPOVER(pop), GTK_POS_TOP);
    GtkWidget *wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6), *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(col, "wa-menu-card");
    gtk_widget_set_halign(col, m->from_me ? GTK_ALIGN_END : GTK_ALIGN_START);
    add_act_item(GTK_BOX(col), pop, "mail-reply-sender-symbolic", "Balas", "msg-menu-item", m, 1, NULL);
    add_act_item(GTK_BOX(col), pop, "edit-copy-symbolic", "Salin", "msg-menu-item", m, 99, NULL);
    if (m->from_me) {
        add_act_item(GTK_BOX(col), pop, "document-edit-symbolic", "Edit", "msg-menu-item", m, 3, NULL);
        GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL); gtk_widget_add_css_class(sep, "wa-menu-sep");
        gtk_box_append(GTK_BOX(col), sep);
        add_act_item(GTK_BOX(col), pop, "user-trash-symbolic", "Hapus", "msg-menu-item", m, 4, NULL);
    }
    gtk_box_append(GTK_BOX(wrap), make_react_card(pop, m)); gtk_box_append(GTK_BOX(wrap), col);
    gtk_popover_set_child(GTK_POPOVER(pop), wrap); gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}
static void on_row_enter(GtkEventControllerMotion *c, double x, double y, gpointer d) {
    (void)c; (void)x; (void)y; GtkWidget *b = GTK_WIDGET(d); gtk_widget_set_opacity(b, 1.0);
    GtkWidget *rb = g_object_get_data(G_OBJECT(b), "rb"); if (rb) gtk_widget_set_opacity(rb, 1.0);
}
static void on_row_leave(GtkEventControllerMotion *c, gpointer d) {
    (void)c; GtkWidget *b = GTK_WIDGET(d), *rb = g_object_get_data(G_OBJECT(b), "rb");
    if ((GTK_IS_MENU_BUTTON(b) && gtk_menu_button_get_active(GTK_MENU_BUTTON(b))) ||
        (rb && GTK_IS_MENU_BUTTON(rb) && gtk_menu_button_get_active(GTK_MENU_BUTTON(rb)))) return;
    gtk_widget_set_opacity(b, 0.0); if (rb) gtk_widget_set_opacity(rb, 0.0);
}
GtkWidget *ui_wrap_bubble_hover(GtkWidget *bubble, const wa_chat_msg_t *m) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(row, m->from_me ? GTK_ALIGN_END : GTK_ALIGN_START);
    if (m->from_me) gtk_widget_set_margin_start(row, 80); else gtk_widget_set_margin_end(row, 80);
    if (!m->id[0]) { gtk_box_append(GTK_BOX(row), bubble); return row; }
    GtkWidget *ov = gtk_overlay_new(), *act = make_menu_btn(m), *rb = make_react_btn(m);
    gtk_overlay_set_child(GTK_OVERLAY(ov), bubble); gtk_overlay_add_overlay(GTK_OVERLAY(ov), act);
    if (m->reaction[0]) {
        GtkWidget *rp = gtk_label_new(m->reaction); gtk_widget_add_css_class(rp, "react-pill");
        gtk_widget_set_valign(rp, GTK_ALIGN_END); gtk_widget_set_halign(rp, m->from_me ? GTK_ALIGN_END : GTK_ALIGN_START);
        if (m->from_me) gtk_widget_set_margin_end(rp, 6); else gtk_widget_set_margin_start(rp, 6);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), rp);
    }
    gtk_widget_set_opacity(act, 0.0); gtk_widget_set_opacity(rb, 0.0); g_object_set_data(G_OBJECT(act), "rb", rb);
    if (m->from_me) { gtk_box_append(GTK_BOX(row), rb); gtk_box_append(GTK_BOX(row), ov); }
    else { gtk_box_append(GTK_BOX(row), ov); gtk_box_append(GTK_BOX(row), rb); }
    GtkEventController *mc = gtk_event_controller_motion_new();
    g_signal_connect(mc, "enter", G_CALLBACK(on_row_enter), act); g_signal_connect(mc, "leave", G_CALLBACK(on_row_leave), act);
    gtk_widget_add_controller(row, mc); return row;
}
