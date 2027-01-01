#include "ui/internal.h"

static const char WA_LIGHT_CSS[] =
    "window.light-mode { background: #f0f2f5; color: #111b21; }"
    ".light-mode .wa-rail { background: #f7f5f3; border-right: 1px solid #e2e5e7; }"
    ".light-mode .rail-btn { color: #54656f; } .light-mode .rail-btn:hover { background: rgba(0,0,0,0.06); color: #111b21; }"
    ".light-mode .rail-active { background: #e7e9eb; color: #111b21; }"
    ".light-mode .wa-sidebar { background: #ffffff; border-right: 1px solid #e2e5e7; }"
    ".light-mode .sidebar-title, .light-mode .contact-name, .light-mode .chat-title, .light-mode .bubble-text { color: #111b21; }"
    ".light-mode .contact-preview, .light-mode .contact-time, .light-mode .chat-sub, .light-mode .bubble-time, .light-mode .search-section { color: #54656f; }"
    ".light-mode .icon-btn, .light-mode .icon-btn > button { color: #54656f; } .light-mode .icon-btn:hover, .light-mode .icon-btn > button:hover { background: rgba(0,0,0,0.06); color: #111b21; }"
    ".light-mode .wa-search { background: #f0f2f5; color: #111b21; } .light-mode .wa-search:focus-within { border: 1.5px solid #00a884; }"
    ".light-mode .wa-chip { background: transparent; color: #54656f; border: 1px solid #d9dee0; } .light-mode .wa-chip:hover { background: #f0f2f5; color: #111b21; }"
    ".light-mode .wa-chip-active { background: #d9fdd3; color: #008069; border-color: transparent; }"
    ".light-mode .wa-list row:hover { background: #f5f6f6; } .light-mode .wa-list row:selected { background: #f0f2f5; }"
    ".light-mode .wa-chat-hdr { background: #ffffff; border-bottom: 1px solid #e2e5e7; }"
    ".light-mode .date-pill { background: #ffffff; color: #54656f; box-shadow: 0 1px 2px rgba(0,0,0,0.08); }"
    ".light-mode .bubble-me { background: #d9fdd3; color: #111b21; box-shadow: 0 1px 2px rgba(0,0,0,0.06); }"
    ".light-mode .bubble-them { background: #ffffff; color: #111b21; box-shadow: 0 1px 2px rgba(0,0,0,0.08); }"
    ".light-mode .bubble-quote { background: rgba(0,0,0,0.05); color: #54656f; }"
    ".light-mode .wa-composer-wrap, .light-mode .wa-reply-outer { background: #f0f2f5; }"
    ".light-mode .wa-composer, .light-mode .wa-input, .light-mode .wa-input text { background: #ffffff; color: #111b21; }"
    ".light-mode .wa-reply-bar { background: #e9edef; } .light-mode .reply-preview { color: #54656f; }"
    ".light-mode .wa-preview-win { background: #ffffff; color: #111b21; } .light-mode .set-card { background: #f7f5f3; } .light-mode .set-sec { color: #008069; }"
    ".light-mode .preview-card { background: #f0f2f5; } .light-mode .doc-card { background: rgba(0,0,0,0.06); }"
    ".light-mode .scroll-down-btn { background: #ffffff; color: #54656f; border: 1px solid #d9dee0; }"
    ".light-mode .wa-logs { background: #f7f5f3; color: #54656f; border-top: 1px solid #e2e5e7; }"
    ".light-mode .avatar-default { background: #dfe5e7; color: #54656f; }"
    ".light-mode .load-bg { background: #f0f2f5; } .light-mode .load-title { color: #41525d; } .light-mode .sync-pb trough { background: #d1d7db; }"
    ".light-mode .load-out-btn { background: #ffffff; color: #111b21; box-shadow: 0 1px 4px rgba(0,0,0,0.08); } .light-mode .load-out-btn:hover { background: #f5f6f6; }"
    ".light-mode switch { background: #cfd5d8; } .light-mode switch:checked { background: #00a884; }";

static gboolean on_widget_realize(GSignalInvocationHint *h, guint n, const GValue *p, gpointer d) {
    (void)h; (void)n; (void)d;
    GtkWidget *w = GTK_WIDGET(g_value_get_object(&p[0]));
    if (GTK_IS_BUTTON(w) || GTK_IS_MENU_BUTTON(w) || GTK_IS_SWITCH(w) ||
        (GTK_IS_LIST_BOX_ROW(w) && gtk_list_box_row_get_activatable(GTK_LIST_BOX_ROW(w))))
        gtk_widget_set_cursor_from_name(w, "pointer");
    return TRUE;
}

void ui_apply_light_css(void) {
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, WA_LIGHT_CSS);
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
    g_object_unref(css);
    g_signal_add_emission_hook(g_signal_lookup("realize", GTK_TYPE_WIDGET), 0, on_widget_realize, NULL, NULL);
}
