#include "ui/internal.h"

#include <ctype.h>
#include <string.h>

typedef struct { const char *cat_icon, *title; const char *items[24]; } emoji_cat_t;

static const emoji_cat_t CATS[] = {
    {"😀", "Smiley & Orang", {"😀","😃","😄","😁","😆","🥹","😅","😂","🤣","🥲","😊","😇","🙂","🙃","😉","😌","😍","🥰","😘","😭","😡","🤔","😎","🥳"}},
    {"👍", "Gestur & Hati",  {"👍","👎","🙏","🤝","👏","🙌","💪","🫡","👋","👌","✌️","🤞","❤️","🧡","💛","💚","💙","💜","🖤","💔","🔥","✨","💯","🎉"}},
    {"🐶", "Alam & Hewan",   {"🐶","🐱","🐭","🐹","🐰","🦊","🐻","🐼","🐨","🐯","🦁","🐮","🌸","🌺","🌻","🌹","🌲","🍀","🌙","⭐","☀️","🌈","⚡","❄️"}},
    {"🍕", "Makanan",        {"🍕","🍔","🍟","🌭","🍿","🧂","🥓","🥚","🍳","🧇","🥞","🍞","🥐","🥨","🥯","🧀","🥗","🍜","🍣","🍰","☕","🍵","🧋","🍺"}},
    {"⚽", "Aktivitas",      {"⚽","🏀","🏈","⚾","🎾","🏐","🎱","🏓","🏸","🥊","🎮","🎲","🎯","🎵","🎶","🎸","🎹","🎤","🎧","🎬","🎨","🏆","🥇","🚀"}},
    {"📄", "Objek & Simbol", {"📄","📁","📎","📷","📹","📞","💻","📱","⌚","💡","🔑","🔒","✅","❌","⚠️","ℹ️","💬","🔔","📌","📅","🕒","💰","💳","🎁"}}
};

static GtkWidget *g_em_grid = NULL, *g_em_lbl = NULL, *g_em_tabs[6] = {0};
static int g_em_cat = 0;

static void on_em_pick(GtkButton *b, gpointer d) {
    (void)d;
    if (!g_ui.ent_msg) return;
    const char *em = gtk_button_get_label(b);
    if (!em) return;
    int pos = gtk_editable_get_position(GTK_EDITABLE(g_ui.ent_msg));
    gtk_editable_insert_text(GTK_EDITABLE(g_ui.ent_msg), em, -1, &pos);
    gtk_editable_set_position(GTK_EDITABLE(g_ui.ent_msg), pos);
    gtk_widget_grab_focus(GTK_WIDGET(g_ui.ent_msg));
}

static void add_em_btn(const char *em, int idx) {
    GtkWidget *b = gtk_button_new_with_label(em);
    gtk_widget_add_css_class(b, "emoji-btn");
    g_signal_connect(b, "clicked", G_CALLBACK(on_em_pick), NULL);
    gtk_grid_attach(GTK_GRID(g_em_grid), b, idx % 8, idx / 8, 1, 1);
}

static void render_emoji_grid(const char *query) {
    if (!g_em_grid) return;
    for (GtkWidget *c = gtk_widget_get_first_child(g_em_grid); c;) {
        GtkWidget *nx = gtk_widget_get_next_sibling(c);
        gtk_grid_remove(GTK_GRID(g_em_grid), c); c = nx;
    }
    int idx = 0;
    if (query && query[0]) {
        gtk_label_set_text(GTK_LABEL(g_em_lbl), "Hasil Pencarian");
        for (int c = 0; c < 6; ++c)
            if (g_str_match_string(query, CATS[c].title, TRUE))
                for (int i = 0; i < 24; ++i) add_em_btn(CATS[c].items[i], idx++);
    } else {
        gtk_label_set_text(GTK_LABEL(g_em_lbl), CATS[g_em_cat].title);
        for (int i = 0; i < 24; ++i) add_em_btn(CATS[g_em_cat].items[i], i);
    }
}

static void on_tab_click(GtkButton *b, gpointer d) {
    (void)b; g_em_cat = GPOINTER_TO_INT(d);
    for (int i = 0; i < 6; ++i) {
        if (i == g_em_cat) gtk_widget_add_css_class(g_em_tabs[i], "em-tab-active");
        else gtk_widget_remove_css_class(g_em_tabs[i], "em-tab-active");
    }
    render_emoji_grid(NULL);
}

static void on_em_search(GtkEditable *ed, gpointer d) { (void)d; render_emoji_grid(gtk_editable_get_text(ed)); }

GtkWidget *ui_build_emoji_popover(void) {
    GtkWidget *pop = gtk_popover_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6), *tabs = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_add_css_class(vb, "wa-pop-box"); gtk_widget_set_size_request(vb, 330, 290);
    for (int i = 0; i < 6; ++i) {
        GtkWidget *t = gtk_button_new_with_label(CATS[i].cat_icon);
        gtk_widget_add_css_class(t, "em-tab"); gtk_widget_set_hexpand(t, TRUE);
        if (i == 0) gtk_widget_add_css_class(t, "em-tab-active");
        g_signal_connect(t, "clicked", G_CALLBACK(on_tab_click), GINT_TO_POINTER(i));
        g_em_tabs[i] = t; gtk_box_append(GTK_BOX(tabs), t);
    }
    gtk_box_append(GTK_BOX(vb), tabs);

    GtkWidget *s = gtk_entry_new();
    gtk_widget_add_css_class(s, "wa-search"); gtk_entry_set_placeholder_text(GTK_ENTRY(s), "Cari Emoji");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(s), GTK_ENTRY_ICON_PRIMARY, "system-search-symbolic");
    g_signal_connect(s, "changed", G_CALLBACK(on_em_search), NULL); gtk_box_append(GTK_BOX(vb), s);

    g_em_lbl = gtk_label_new(CATS[0].title);
    gtk_widget_add_css_class(g_em_lbl, "search-section"); gtk_label_set_xalign(GTK_LABEL(g_em_lbl), 0.0f);
    gtk_box_append(GTK_BOX(vb), g_em_lbl);

    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE); g_em_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(g_em_grid), 2); gtk_grid_set_column_spacing(GTK_GRID(g_em_grid), 2);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), g_em_grid); gtk_box_append(GTK_BOX(vb), sw);
    render_emoji_grid(NULL); gtk_popover_set_child(GTK_POPOVER(pop), vb);
    return pop;
}
