#include "internal.h"

static const char WA_DARK_CSS[] =
    "window { background: #111b21; color: #e9edef; }"
    ".wa-rail { background: #161717; border-right: 1px solid #222e35; padding: 10px 6px; }"
    ".rail-btn { background: transparent; color: #aebac1; border: none; border-radius: 20px; min-width: 40px; min-height: 40px; padding: 0; }"
    ".rail-btn:hover { background: #242626; color: #e9edef; }"
    ".rail-active { background: #2a2f32; color: #e9edef; }"
    ".rail-badge { background: #25d366; color: #111b21; font-size: 10px; font-weight: 700; border-radius: 9px; padding: 1px 5px; }"
    ".wa-sidebar { background: #161717; border-right: 1px solid #222e35; }"
    ".sidebar-title { font-size: 20px; font-weight: 700; color: #e9edef; }"
    ".icon-btn { background: transparent; color: #aebac1; border: none; border-radius: 18px; min-width: 34px; min-height: 34px; padding: 0; }"
    ".icon-btn:hover { background: #242626; color: #e9edef; }"
    ".new-chat-btn { background: #25d366; color: #111b21; border: none; border-radius: 18px; min-width: 34px; min-height: 34px; padding: 0; }"
    ".new-chat-btn:hover { background: #2fe070; }"
    ".wa-search { background: #242626; color: #e9edef; border: none; border-radius: 20px; padding: 6px 14px; min-height: 34px; }"
    ".wa-chip { background: #242626; color: #8696a0; border: none; border-radius: 16px; padding: 4px 12px; font-size: 12px; font-weight: 600; min-height: 28px; }"
    ".wa-chip:hover { background: #2f3333; color: #e9edef; }"
    ".wa-chip-active { background: #103529; color: #25d366; }"
    ".wa-list { background: transparent; }"
    ".wa-list row { background: transparent; border-radius: 10px; margin: 1px 8px; padding: 0; }"
    ".wa-list row:hover { background: #202424; }"
    ".wa-list row:selected { background: #2a2f32; }"
    ".contact-name { font-size: 14px; font-weight: 600; color: #e9edef; }"
    ".contact-preview { font-size: 12px; color: #8696a0; }"
    ".contact-time { font-size: 11px; color: #8696a0; }"
    ".avatar { border-radius: 999px; }"
    ".avatar-default { background: #2a3942; color: #8696a0; border-radius: 999px; }"
    ".wa-chat-hdr { background: #161717; border-bottom: 1px solid #222e35; padding: 6px 16px; min-height: 54px; }"
    ".chat-title { font-size: 15px; font-weight: 600; color: #e9edef; }"
    ".chat-sub { font-size: 12px; color: #8696a0; }"
    ".wa-chat-bg { background: transparent; }"
    ".wa-chat-bg viewport { background: transparent; }"
    ".date-pill { background: #182229; color: #8696a0; font-size: 12px; font-weight: 600; border-radius: 8px; padding: 5px 12px; margin: 8px 0; }"
    ".bubble-me { background: #144d37; color: #e9edef; border-radius: 10px 2px 10px 10px; padding: 7px 11px; }"
    ".bubble-them { background: #242626; color: #e9edef; border-radius: 2px 10px 10px 10px; padding: 7px 11px; }"
    ".bubble-text { font-size: 14px; color: #e9edef; }"
    ".bubble-time { font-size: 10px; color: #aebac1; opacity: 0.8; }"
    ".wa-composer-wrap { background: #0b141a; padding: 8px 14px 12px 14px; }"
    ".wa-composer { background: #242626; border-radius: 24px; padding: 4px 10px; }"
    ".wa-input { background: transparent; color: #e9edef; border: none; box-shadow: none; font-size: 14px; }"
    ".send-btn { background: #25d366; color: #111b21; border: none; border-radius: 18px; min-width: 34px; min-height: 34px; padding: 0; }"
    ".send-btn:hover { background: #2fe070; }"
    ".sync-bar { background: #103529; border-radius: 8px; padding: 6px 10px; margin: 4px 10px; }"
    ".sync-lbl { font-size: 12px; color: #25d366; }"
    ".sync-pb progress { background: #25d366; border-radius: 4px; }"
    ".sync-pb trough { background: #202c33; border-radius: 4px; min-height: 4px; }"
    ".qr-card { background: #1f2c34; border-radius: 12px; padding: 12px; margin: 8px 12px; }"
    ".wa-logs { background: #0b141a; color: #8696a0; border-top: 1px solid #222e35; font-size: 11px; }";

void ui_apply_theme(void) {
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, WA_DARK_CSS);
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
}
