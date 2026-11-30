#include "ui/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int act, from_me; char id[96], text[128], emoji[16]; GtkWidget *pop; } act_ctx_t;

void ui_set_composer_mode(int mode, const char *msg_id, int from_me, const char *preview) {
    g_ui.reply_id[0] = '\0'; g_ui.edit_id[0] = '\0'; g_ui.reply_from_me = from_me;
    if (mode == 1 && msg_id) snprintf(g_ui.reply_id, sizeof(g_ui.reply_id), "%s", msg_id);
    if (mode == 3 && msg_id) snprintf(g_ui.edit_id, sizeof(g_ui.edit_id), "%s", msg_id);
    if (!g_ui.box_reply_bar || !g_ui.lbl_reply_bar) return;
    if (mode == 0) { gtk_widget_set_visible(g_ui.box_reply_bar, FALSE); return; }
    char buf[160];
    snprintf(buf, sizeof(buf), "%s: %.100s", mode == 3 ? "Edit pesan" : "Membalas", preview ? preview : "");
    gtk_label_set_text(g_ui.lbl_reply_bar, buf);
    gtk_widget_set_visible(g_ui.box_reply_bar, TRUE);
    if (mode == 3 && g_ui.ent_msg && preview) gtk_editable_set_text(GTK_EDITABLE(g_ui.ent_msg), preview);
    if (g_ui.ent_msg) gtk_widget_grab_focus(GTK_WIDGET(g_ui.ent_msg));
}

static void on_act_click(GtkButton *btn, gpointer data) {
    (void)btn;
    act_ctx_t *c = data;
    if (c->pop) gtk_popover_popdown(GTK_POPOVER(c->pop));
    if (c->act == 1 || c->act == 3) ui_set_composer_mode(c->act, c->id, c->from_me, c->text);
    else if (g_ui.action_cb && g_ui.active_jid[0])
        g_ui.action_cb(g_ui.active_jid, c->act, c->id, c->from_me, c->emoji);
}

static void free_ctx(gpointer d, GClosure *cl) { (void)cl; free(d); }

static void add_act_item(GtkBox *box, GtkWidget *pop, const char *lbl,
                         const wa_chat_msg_t *m, int act, const char *emo) {
    GtkWidget *b = gtk_button_new_with_label(lbl);
    gtk_widget_add_css_class(b, "icon-btn");
    act_ctx_t *c = calloc(1, sizeof(*c));
    c->act = act; c->from_me = m->from_me; c->pop = pop;
    snprintf(c->id, sizeof(c->id), "%s", m->id);
    snprintf(c->text, sizeof(c->text), "%.127s", m->text);
    if (emo) snprintf(c->emoji, sizeof(c->emoji), "%s", emo);
    g_signal_connect_data(b, "clicked", G_CALLBACK(on_act_click), c, free_ctx, 0);
    gtk_box_append(box, b);
}

GtkWidget *ui_make_action_btn(const wa_chat_msg_t *m) {
    if (!m || !m->id[0]) return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *mb = gtk_menu_button_new(), *pop = gtk_popover_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    gtk_widget_add_css_class(mb, "icon-btn");
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *erow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    static const char *EM[5] = {"\xF0\x9F\x91\x8D", "\xE2\x9D\xA4\xEF\xB8\x8F",
                                "\xF0\x9F\x98\x82", "\xF0\x9F\x98\xAE", "\xF0\x9F\x99\x8F"};
    for (int i = 0; i < 5; ++i) add_act_item(GTK_BOX(erow), pop, EM[i], m, 2, EM[i]);
    gtk_box_append(GTK_BOX(col), erow);
    add_act_item(GTK_BOX(col), pop, "Balas", m, 1, NULL);
    if (m->from_me) {
        add_act_item(GTK_BOX(col), pop, "Edit", m, 3, NULL);
        add_act_item(GTK_BOX(col), pop, "Hapus untuk semua", m, 4, NULL);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), col);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}
