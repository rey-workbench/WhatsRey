#include "ui/internal.h"

static GtkWidget *make_rail_btn(const char *icon, const char *tip, int active) {
    GtkWidget *btn = gtk_button_new_from_icon_name(icon);
    gtk_widget_set_tooltip_text(btn, tip);
    gtk_widget_add_css_class(btn, "rail-btn");
    if (active) gtk_widget_add_css_class(btn, "rail-active");
    return btn;
}

static GtkWidget *g_rail_chat = NULL, *g_rail_set = NULL;

static void switch_side(const char *page) {
    if (!g_ui.side_stack) return;
    gtk_stack_set_visible_child_name(GTK_STACK(g_ui.side_stack), page);
    int is_set = strcmp(page, "settings") == 0;
    if (g_rail_chat) { if (is_set) gtk_widget_remove_css_class(g_rail_chat, "rail-active"); else gtk_widget_add_css_class(g_rail_chat, "rail-active"); }
    if (g_rail_set) { if (is_set) gtk_widget_add_css_class(g_rail_set, "rail-active"); else gtk_widget_remove_css_class(g_rail_set, "rail-active"); }
}
static void on_chat_tab(GtkButton *b, gpointer d) { (void)b; (void)d; switch_side("chats"); }
static void on_set_tab(GtkButton *b, gpointer d) { (void)b; (void)d; switch_side("settings"); }
static void on_lock_btn(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (ui_privacy_has_pass()) ui_privacy_lock(); else switch_side("settings");
}

GtkWidget *ui_build_rail(void) {
    GtkWidget *rail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(rail, "wa-rail");
    gtk_widget_set_size_request(rail, 56, -1);

    GtkWidget *ov = gtk_overlay_new();
    GtkWidget *btn_chat = make_rail_btn("mail-unread-symbolic", "Obrolan", 1);
    g_rail_chat = btn_chat; g_signal_connect(btn_chat, "clicked", G_CALLBACK(on_chat_tab), NULL);
    gtk_overlay_set_child(GTK_OVERLAY(ov), btn_chat);
    GtkWidget *badge = gtk_label_new("0");
    gtk_widget_add_css_class(badge, "rail-badge");
    gtk_widget_set_halign(badge, GTK_ALIGN_END);
    gtk_widget_set_valign(badge, GTK_ALIGN_START);
    gtk_widget_set_visible(badge, FALSE);
    g_ui.lbl_badge = GTK_LABEL(badge);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), badge);
    gtk_box_append(GTK_BOX(rail), ov);

    gtk_box_append(GTK_BOX(rail), make_rail_btn("call-start-symbolic", "Panggilan", 0));
    gtk_box_append(GTK_BOX(rail), make_rail_btn("emblem-synchronizing-symbolic", "Status", 0));
    gtk_box_append(GTK_BOX(rail), make_rail_btn("system-users-symbolic", "Grup", 0));

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(rail), spacer);

    GtkWidget *btn_lock = make_rail_btn("changes-prevent-symbolic", "Kunci Layar (Ctrl+Shift+L)", 0);
    g_signal_connect(btn_lock, "clicked", G_CALLBACK(on_lock_btn), NULL);
    gtk_box_append(GTK_BOX(rail), btn_lock);

    GtkWidget *btn_priv = make_rail_btn("emblem-system-symbolic", "Pengaturan", 0);
    g_rail_set = btn_priv; g_signal_connect(btn_priv, "clicked", G_CALLBACK(on_set_tab), NULL);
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
