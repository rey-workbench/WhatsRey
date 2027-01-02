#include "internal.h"
#include "config/app.h"
#include <pthread.h>
ui_app_t g_ui = {0};

static GtkWidget *build_logs_drawer(void) {
    GtkWidget *rev = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(rev), GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP);
    gtk_revealer_set_reveal_child(GTK_REVEALER(rev), FALSE);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_widget_set_size_request(sw, -1, 120);
    GtkWidget *tv = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv), TRUE);
    gtk_widget_add_css_class(tv, "wa-logs");
    g_ui.tv_logs = GTK_TEXT_VIEW(tv);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), tv);
    gtk_revealer_set_child(GTK_REVEALER(rev), sw);
    g_ui.logs_revealer = rev;
    return rev;
}

static void on_win_focus(GtkWindow *w, GParamSpec *p, gpointer d) {
    (void)p; (void)d;
    if (g_ui.presence_cb) g_ui.presence_cb(gtk_window_is_active(w) ? "available" : "unavailable");
}

static void on_activate(GtkApplication *app, gpointer data) {
    (void)data;
    GtkWindow *existing = gtk_application_get_active_window(app);
    if (existing) { gtk_window_present(existing); return; }
    ui_apply_theme();
    gtk_icon_theme_add_search_path(gtk_icon_theme_get_for_display(gdk_display_get_default()), "assets");
    gtk_window_set_default_icon_name(APP_ID);

    GtkWidget *win = gtk_application_window_new(app);
    gtk_window_set_hide_on_close(GTK_WINDOW(win), ui_cfg_flag_get("cfg:tray", 1));
    gtk_window_set_title(GTK_WINDOW(win), APP_NAME); gtk_window_set_icon_name(GTK_WINDOW(win), APP_ID);
    gtk_window_set_default_size(GTK_WINDOW(win), 1120, 720);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_window_set_child(GTK_WINDOW(win), root);
    GtkWidget *main_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_vexpand(main_row, TRUE);
    gtk_box_append(GTK_BOX(main_row), ui_build_rail());
    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_hexpand(paned, TRUE);
    gtk_widget_set_vexpand(paned, TRUE);
    gtk_paned_set_position(GTK_PANED(paned), 340);
    ui_privacy_init(win);
    GtkWidget *side_st = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(side_st), ui_build_sidebar(), "chats");
    gtk_stack_add_named(GTK_STACK(side_st), ui_build_new_chat_view(), "new_chat");
    gtk_stack_add_named(GTK_STACK(side_st), ui_build_calls_view(), "calls"); gtk_stack_add_named(GTK_STACK(side_st), ui_build_status_view(), "status");
    gtk_stack_add_named(GTK_STACK(side_st), ui_build_channels_view(), "channels"); gtk_stack_add_named(GTK_STACK(side_st), ui_build_communities_view(), "communities");
    gtk_stack_add_named(GTK_STACK(side_st), ui_build_settings_menu(), "settings"); gtk_stack_add_named(GTK_STACK(side_st), ui_build_settings_sub(), "set_sub"); gtk_stack_add_named(GTK_STACK(side_st), ui_build_settings_view(), "addons");
    g_ui.side_stack = side_st; gtk_paned_set_start_child(GTK_PANED(paned), side_st);
    gtk_paned_set_resize_start_child(GTK_PANED(paned), FALSE); gtk_paned_set_shrink_start_child(GTK_PANED(paned), FALSE);
    GtkWidget *chat_col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_widget_set_hexpand(chat_col, TRUE); gtk_widget_set_vexpand(chat_col, TRUE);
    gtk_box_append(GTK_BOX(chat_col), ui_build_chat_header()); gtk_box_append(GTK_BOX(chat_col), ui_build_chat_view()); gtk_box_append(GTK_BOX(chat_col), ui_build_composer()); ui_attach_drop_target(chat_col);
    GtkWidget *rpaned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL), *ci = ui_build_contact_info_view();
    gtk_widget_set_hexpand(rpaned, TRUE); gtk_widget_set_vexpand(rpaned, TRUE); gtk_widget_set_visible(ci, FALSE);
    gtk_paned_set_start_child(GTK_PANED(rpaned), chat_col); gtk_paned_set_resize_start_child(GTK_PANED(rpaned), TRUE); gtk_paned_set_shrink_start_child(GTK_PANED(rpaned), FALSE);
    gtk_paned_set_end_child(GTK_PANED(rpaned), ci); gtk_paned_set_resize_end_child(GTK_PANED(rpaned), FALSE); gtk_paned_set_shrink_end_child(GTK_PANED(rpaned), FALSE); g_ui.chat_stack = ci; gtk_paned_set_end_child(GTK_PANED(paned), rpaned);
    GtkWidget *stack = gtk_stack_new(); gtk_widget_set_vexpand(stack, TRUE);
    gtk_stack_add_named(GTK_STACK(stack), ui_build_auth_view(), "auth");
    gtk_stack_add_named(GTK_STACK(stack), ui_build_loading_view(), "loading");
    gtk_stack_add_named(GTK_STACK(stack), main_row, "app");
    gtk_stack_add_named(GTK_STACK(stack), ui_build_lock_view(), "lock");
    g_ui.root_stack = stack;
    gtk_box_append(GTK_BOX(main_row), paned); gtk_box_append(GTK_BOX(root), stack); gtk_box_append(GTK_BOX(root), build_logs_drawer());

    ui_render_contacts();
    GtkListBoxRow *first = gtk_list_box_get_row_at_index(g_ui.lb_contacts, 0);
    if (first) gtk_list_box_select_row(g_ui.lb_contacts, first);
    gtk_stack_set_visible_child_name(GTK_STACK(stack), first ? "loading" : "auth");
    if (ui_privacy_has_pass()) ui_privacy_lock();
    g_signal_connect(win, "notify::is-active", G_CALLBACK(on_win_focus), NULL);
    GtkEventController *kc = gtk_event_controller_key_new();
    g_signal_connect(kc, "key-pressed", G_CALLBACK(ui_on_key_pressed), NULL); gtk_widget_add_controller(win, kc);
    gtk_window_present(GTK_WINDOW(win));

    if (g_ui.worker) {
        pthread_t th;
        if (pthread_create(&th, NULL, g_ui.worker, g_ui.worker_arg) == 0) pthread_detach(th);
    }
}

int ui_gtk_run(int argc, char **argv, wa_worker_fn worker, void *arg) {
    g_set_prgname(APP_NAME); ui_install_log_filter();
    g_setenv("GDK_DISABLE", "gl,vulkan", FALSE);
    g_setenv("GSK_RENDERER", "cairo", FALSE);
    g_ui.worker = worker;
    g_ui.worker_arg = arg;
    GtkApplication *app = gtk_application_new(APP_ID, G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
    int st = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return st;
}
