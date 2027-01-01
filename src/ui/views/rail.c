#include "ui/internal.h"

static GtkWidget *make_rail_btn(const char *icon, const char *tip, int active) {
    GtkWidget *btn = gtk_button_new_from_icon_name(icon);
    gtk_widget_set_tooltip_text(btn, tip); gtk_widget_add_css_class(btn, "rail-btn");
    gtk_widget_set_halign(btn, GTK_ALIGN_CENTER); gtk_widget_set_valign(btn, GTK_ALIGN_CENTER);
    if (active) gtk_widget_add_css_class(btn, "rail-active");
    return btn;
}

static GtkWidget *g_rbtns[6] = {0};

static void set_rail_active(int idx) {
    for (int i = 0; i < 6; ++i) {
        if (!g_rbtns[i]) continue;
        if (i == idx) gtk_widget_add_css_class(g_rbtns[i], "rail-active");
        else gtk_widget_remove_css_class(g_rbtns[i], "rail-active");
    }
}
static void switch_side(const char *page, int idx) {
    if (g_ui.side_stack) gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), page);
    set_rail_active(idx);
}
static void on_chat_tab(GtkButton *b, gpointer d) { (void)b; (void)d; g_ui.filter_mode = 0; if (g_ui.ent_search) gtk_editable_set_text(GTK_EDITABLE(g_ui.ent_search), ""); switch_side("chats", 0); ui_render_contacts(); }
static void on_call_tab(GtkButton *b, gpointer d) { (void)b; (void)d; ui_refresh_calls(); switch_side("calls", 1); }
static void on_status_tab(GtkButton *b, gpointer d) { (void)b; (void)d; ui_refresh_status(); switch_side("status", 2); }
static void on_chan_tab(GtkButton *b, gpointer d) { (void)b; (void)d; ui_refresh_channels(); switch_side("channels", 3); }
static void on_grp_tab(GtkButton *b, gpointer d) { (void)b; (void)d; ui_refresh_communities(); switch_side("communities", 4); }
static void on_set_tab(GtkButton *b, gpointer d) { (void)b; (void)d; switch_side("settings", 5); }
static void on_lock_btn(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (ui_privacy_has_pass()) ui_privacy_lock(); else switch_side("settings", 5);
}

GtkWidget *ui_build_rail(void) {
    GtkWidget *rail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(rail, "wa-rail");
    gtk_widget_set_size_request(rail, 56, -1);

    GtkWidget *ov = gtk_overlay_new();
    GtkWidget *btn_chat = make_rail_btn("wa-chat-symbolic", "Obrolan", 1);
    g_rbtns[0] = btn_chat; g_signal_connect(btn_chat, "clicked", G_CALLBACK(on_chat_tab), NULL);
    gtk_overlay_set_child(GTK_OVERLAY(ov), btn_chat);
    GtkWidget *badge = gtk_label_new("0");
    gtk_widget_add_css_class(badge, "rail-badge");
    gtk_widget_set_halign(badge, GTK_ALIGN_END);
    gtk_widget_set_valign(badge, GTK_ALIGN_START);
    gtk_widget_set_visible(badge, FALSE);
    g_ui.lbl_badge = GTK_LABEL(badge);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), badge);
    gtk_box_append(GTK_BOX(rail), ov);

    GtkWidget *bc = make_rail_btn("wa-call-symbolic", "Panggilan", 0); g_rbtns[1] = bc; g_signal_connect(bc, "clicked", G_CALLBACK(on_call_tab), NULL); gtk_box_append(GTK_BOX(rail), bc);
    GtkWidget *bs = make_rail_btn("wa-status-symbolic", "Status", 0); g_rbtns[2] = bs; g_signal_connect(bs, "clicked", G_CALLBACK(on_status_tab), NULL); gtk_box_append(GTK_BOX(rail), bs);
    GtkWidget *bch = make_rail_btn("wa-channels-symbolic", "Saluran", 0); g_rbtns[3] = bch; g_signal_connect(bch, "clicked", G_CALLBACK(on_chan_tab), NULL); gtk_box_append(GTK_BOX(rail), bch);
    GtkWidget *bg = make_rail_btn("wa-communities-symbolic", "Komunitas", 0); g_rbtns[4] = bg; g_signal_connect(bg, "clicked", G_CALLBACK(on_grp_tab), NULL); gtk_box_append(GTK_BOX(rail), bg);

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(rail), spacer);

    GtkWidget *btn_lock = make_rail_btn("changes-prevent-symbolic", "Kunci Layar (Ctrl+Shift+L)", 0);
    g_signal_connect(btn_lock, "clicked", G_CALLBACK(on_lock_btn), NULL);
    gtk_box_append(GTK_BOX(rail), btn_lock);

    GtkWidget *btn_priv = make_rail_btn("emblem-system-symbolic", "Pengaturan", 0);
    g_rbtns[5] = btn_priv; g_signal_connect(btn_priv, "clicked", G_CALLBACK(on_set_tab), NULL);
    gtk_box_append(GTK_BOX(rail), btn_priv);

    return rail;
}

gboolean ui_on_key_pressed(GtkEventControllerKey *c, guint key, guint kc, GdkModifierType mod, gpointer d) {
    (void)c; (void)kc; (void)d;
    if (ui_privacy_is_locked()) return FALSE;
    int ctrl = (mod & GDK_CONTROL_MASK) != 0, alt = (mod & GDK_ALT_MASK) != 0, sh = (mod & GDK_SHIFT_MASK) != 0;
    if (alt && (key == GDK_KEY_x || key == GDK_KEY_X)) { ui_privacy_toggle_all(); return TRUE; }
    if (ctrl && sh && (key == GDK_KEY_l || key == GDK_KEY_L)) { ui_privacy_lock(); return TRUE; }
    if (key == GDK_KEY_Escape) {
        if (g_ui.reply_id[0] || g_ui.edit_id[0]) ui_set_composer_mode(0, NULL, 0, NULL);
        else if (g_ui.search_query[0] && g_ui.ent_search) gtk_editable_set_text(GTK_EDITABLE(g_ui.ent_search), "");
        else if (g_ui.active_jid[0]) { g_ui.active_jid[0] = '\0'; ui_update_chat_header(); ui_render_messages(); }
        return TRUE;
    }
    if (ctrl && (key == GDK_KEY_f || key == GDK_KEY_k || key == GDK_KEY_slash) && g_ui.ent_search) { gtk_widget_grab_focus(GTK_WIDGET(g_ui.ent_search)); return TRUE; }
    if (ctrl && key == GDK_KEY_n) { ui_on_toggle_add(NULL, NULL); return TRUE; }
    if (ctrl && (key == GDK_KEY_v || key == GDK_KEY_V) && ui_try_paste_media(g_ui.ent_msg)) return TRUE;
    if (ctrl && key == GDK_KEY_l) { ui_on_toggle_logs(NULL, NULL); return TRUE; }
    return FALSE;
}
