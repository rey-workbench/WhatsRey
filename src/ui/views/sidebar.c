#include "ui/internal.h"
#include "config/app.h"

static void on_lb_press(GtkGestureClick *g, int n, double x, double y, gpointer d) {
    (void)g; (void)n; (void)x; (void)d;
    GtkListBoxRow *r = gtk_list_box_get_row_at_y(g_ui.lb_contacts, (int)y);
    if (!r) return;
    gtk_list_box_select_row(g_ui.lb_contacts, r);
    const char *jid = g_object_get_data(G_OBJECT(r), "jid");
    if (jid) ui_select_chat(jid);
}
static GtkWidget *make_chip(const char *label, int mode, int active) {
    GtkWidget *b = gtk_button_new_with_label(label); gtk_widget_add_css_class(b, "wa-chip");
    if (active) gtk_widget_add_css_class(b, "wa-chip-active");
    g_signal_connect(b, "clicked", G_CALLBACK(ui_on_filter_chip), GINT_TO_POINTER(mode)); return b;
}
GtkWidget *ui_build_sidebar(void) {
    GtkWidget *side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(side, "wa-sidebar"); gtk_widget_set_size_request(side, 320, -1);
    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_top(hdr, 12); gtk_widget_set_margin_start(hdr, 16);
    gtk_widget_set_margin_end(hdr, 12); gtk_widget_set_margin_bottom(hdr, 4);
    GtkWidget *title = gtk_label_new(APP_NAME);
    gtk_widget_add_css_class(title, "sidebar-title"); gtk_widget_set_hexpand(title, TRUE);
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    GtkWidget *btn_more = gtk_menu_button_new(); gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(btn_more), "wa-more-vert-symbolic");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(btn_more), ui_build_sidebar_menu()); gtk_widget_add_css_class(btn_more, "icon-btn"); gtk_widget_set_valign(btn_more, GTK_ALIGN_CENTER);
    GtkWidget *btn_add = gtk_button_new_from_icon_name("wa-new-chat-symbolic");
    gtk_widget_add_css_class(btn_add, "new-chat-btn"); gtk_widget_set_valign(btn_add, GTK_ALIGN_CENTER); gtk_widget_set_tooltip_text(btn_add, "Obrolan baru");
    g_signal_connect(btn_add, "clicked", G_CALLBACK(ui_on_toggle_add), NULL);
    gtk_box_append(GTK_BOX(hdr), title); gtk_box_append(GTK_BOX(hdr), btn_more); gtk_box_append(GTK_BOX(hdr), btn_add); gtk_box_append(GTK_BOX(side), hdr);
    GtkWidget *search = gtk_entry_new();
    gtk_widget_add_css_class(search, "wa-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(search), "Cari atau mulai obrolan baru");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(search), GTK_ENTRY_ICON_PRIMARY, "system-search-symbolic");
    gtk_widget_set_margin_start(search, 12); gtk_widget_set_margin_end(search, 12);
    g_signal_connect(search, "changed", G_CALLBACK(ui_on_search_changed), NULL);
    g_signal_connect(search, "icon-release", G_CALLBACK(ui_on_search_icon), NULL);
    g_ui.ent_search = GTK_ENTRY(search); gtk_box_append(GTK_BOX(side), search);
    GtkWidget *chips = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(chips, 12); gtk_widget_set_margin_end(chips, 12);
    g_ui.chip_all = make_chip("Semua", 0, 1); g_ui.chip_direct = make_chip("Belum dibaca", 2, 0); g_ui.chip_groups = make_chip("Grup", 1, 0);
    GtkWidget *ch_more = gtk_button_new_from_icon_name("wa-arrow-drop-down-symbolic"); gtk_widget_add_css_class(ch_more, "wa-chip");
    gtk_box_append(GTK_BOX(chips), g_ui.chip_all); gtk_box_append(GTK_BOX(chips), g_ui.chip_direct);
    gtk_box_append(GTK_BOX(chips), g_ui.chip_groups); gtk_box_append(GTK_BOX(chips), ch_more); gtk_box_append(GTK_BOX(side), chips);
    GtkWidget *add_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(add_bar, 12); gtk_widget_set_margin_end(add_bar, 12);
    GtkWidget *e_add = gtk_entry_new();
    gtk_widget_add_css_class(e_add, "wa-search"); gtk_widget_set_hexpand(e_add, TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(e_add), "628xxx..."); g_ui.ent_add_jid = GTK_ENTRY(e_add);
    GtkWidget *b_go = gtk_button_new_with_label("Chat");
    gtk_widget_add_css_class(b_go, "wa-chip-active"); gtk_widget_add_css_class(b_go, "wa-chip");
    g_signal_connect(b_go, "clicked", G_CALLBACK(ui_on_add_chat), NULL);
    gtk_box_append(GTK_BOX(add_bar), e_add); gtk_box_append(GTK_BOX(add_bar), b_go);
    gtk_widget_set_visible(add_bar, FALSE); g_ui.box_add_bar = add_bar; gtk_box_append(GTK_BOX(side), add_bar);
    GtkWidget *sw = gtk_scrolled_window_new(), *lb = gtk_list_box_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE); gtk_widget_add_css_class(lb, "wa-list");
    gtk_widget_set_focus_on_click(lb, FALSE);
    g_signal_connect(lb, "row-selected", G_CALLBACK(ui_on_row_selected), NULL);
    GtkGesture *clk = gtk_gesture_click_new();
    g_signal_connect(clk, "pressed", G_CALLBACK(on_lb_press), NULL);
    gtk_widget_add_controller(lb, GTK_EVENT_CONTROLLER(clk));
    g_ui.lb_contacts = GTK_LIST_BOX(lb); gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), lb);
    gtk_box_append(GTK_BOX(side), sw); return side;
}
static gboolean focus_composer_idle(gpointer d) {
    (void)d;
    if (g_ui.ent_msg && gtk_widget_get_mapped(g_ui.ent_msg)) gtk_widget_grab_focus(g_ui.ent_msg);
    return G_SOURCE_REMOVE;
}
void ui_select_chat(const char *jid) {
    if (!jid || !jid[0]) return;
    if (strcmp(g_ui.active_jid, jid) == 0) { g_idle_add(focus_composer_idle, NULL); return; }
    if (g_ui.active_jid[0] && g_ui.ent_msg) {
        GtkTextBuffer *tb = gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_ui.ent_msg));
        GtkTextIter s, e; gtk_text_buffer_get_bounds(tb, &s, &e);
        char *cur = gtk_text_buffer_get_text(tb, &s, &e, FALSE);
        ui_draft_save(g_ui.active_jid, cur); g_free(cur);
    }
    snprintf(g_ui.active_jid, sizeof(g_ui.active_jid), "%s", jid);
    if (g_ui.ent_msg) {
        char dr[512] = ""; ui_draft_load(jid, dr, sizeof(dr));
        gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_ui.ent_msg)), dr, -1);
    }
    ui_update_chat_header(); ui_render_messages(); g_idle_add(focus_composer_idle, NULL);
    char disp[128], pp[576], gm[8] = {0};
    if (strstr(jid, "@g.us") && g_ui.group_members_cb) g_ui.group_members_cb(jid, gm, sizeof(gm));
    if ((store_get_contact_name(jid, disp, sizeof(disp)) != 0 || (strstr(jid, "@g.us") && !gm[0])) && g_ui.lookup_cb) g_ui.lookup_cb(jid);
    store_jid_path("pp_", jid, ".jpg", pp, sizeof(pp));
    if (!g_file_test(pp, G_FILE_TEST_EXISTS) && g_ui.pp_cb) g_ui.pp_cb(jid);
    if (g_ui.presence_cb) g_ui.presence_cb(jid);
    if (g_ui.read_cb) g_ui.read_cb(jid);
}
