#include "ui/internal.h"
#include "emoji_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { int cat; char glyph[32], name[64]; } em_entry_t;
static em_entry_t *g_ems = NULL;
static size_t g_ems_n = 0;
static GtkWidget *g_em_grid = NULL, *g_em_lbl = NULL, *g_em_tabs[9] = {0};
static int g_em_cat = 0;
static void load_emojis(void) {
    if (g_ems) return;
    FILE *f = fopen("assets/emojis.tsv", "r");
    if (!f) return;
    g_ems = calloc(2048, sizeof(*g_ems));
    if (!g_ems) { fclose(f); return; }
    char line[192];
    while (g_ems_n < 2048 && fgets(line, sizeof(line), f)) {
        char *t1 = strchr(line, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        if (!t1 || !t2) continue;
        *t1 = *t2 = '\0';
        char *nl = strpbrk(t2 + 1, "\r\n"); if (nl) *nl = '\0';
        g_ems[g_ems_n].cat = atoi(line);
        snprintf(g_ems[g_ems_n].glyph, 32, "%s", t1 + 1);
        snprintf(g_ems[g_ems_n].name, 64, "%s", t2 + 1);
        g_ems_n++;
    }
    fclose(f);
}
static void on_em_pick(GtkButton *b, gpointer d) {
    (void)d; const char *em = gtk_button_get_label(b);
    if (!g_ui.ent_msg || !em) return;
    gtk_text_buffer_insert_at_cursor(gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_ui.ent_msg)), em, -1);
    gtk_widget_grab_focus(g_ui.ent_msg);
}
static void add_em_btn(const char *em, const char *tip, int idx) {
    GtkWidget *b = gtk_button_new_with_label(em);
    gtk_widget_add_css_class(b, "emoji-btn");
    if (tip && tip[0]) gtk_widget_set_tooltip_text(b, tip);
    g_signal_connect(b, "clicked", G_CALLBACK(on_em_pick), NULL);
    gtk_grid_attach(GTK_GRID(g_em_grid), b, idx % 8, idx / 8, 1, 1);
}
static void render_grid(const char *q) {
    if (!g_em_grid) return;
    load_emojis();
    for (GtkWidget *c = gtk_widget_get_first_child(g_em_grid); c;) {
        GtkWidget *nx = gtk_widget_get_next_sibling(c); gtk_grid_remove(GTK_GRID(g_em_grid), c); c = nx;
    }
    int idx = 0;
    if (g_ems_n > 0) {
        gtk_label_set_text(GTK_LABEL(g_em_lbl), (q && q[0]) ? "Hasil Pencarian" : WA_EMOJI_CATS[g_em_cat].title);
        for (size_t i = 0; i < g_ems_n; ++i) {
            if (q && q[0]) { if (idx < 96 && g_str_match_string(q, g_ems[i].name, TRUE)) add_em_btn(g_ems[i].glyph, g_ems[i].name, idx++); }
            else if (g_ems[i].cat == g_em_cat) add_em_btn(g_ems[i].glyph, g_ems[i].name, idx++);
        }
        return;
    }
    gtk_label_set_text(GTK_LABEL(g_em_lbl), WA_EMOJI_CATS[g_em_cat].title);
    for (int i = 0; i < 32; ++i) add_em_btn(WA_EMOJI_CATS[g_em_cat].items[i], NULL, i);
}
static void on_tab_click(GtkButton *b, gpointer d) {
    (void)b; g_em_cat = GPOINTER_TO_INT(d);
    for (int i = 0; i < 9; ++i) {
        if (i == g_em_cat) gtk_widget_add_css_class(g_em_tabs[i], "em-tab-active");
        else gtk_widget_remove_css_class(g_em_tabs[i], "em-tab-active");
    }
    render_grid(NULL);
}
static void on_em_search(GtkEditable *ed, gpointer d) { (void)d; render_grid(gtk_editable_get_text(ed)); }
static void on_em_map(GtkWidget *w, gpointer d) { (void)w; (void)d; if (g_em_grid && !gtk_widget_get_first_child(g_em_grid)) render_grid(NULL); }

GtkWidget *ui_build_emoji_popover(void) {
    GtkWidget *pop = gtk_popover_new(), *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE); gtk_widget_add_css_class(pop, "msg-pop");
    GtkWidget *tabs = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_widget_add_css_class(vb, "wa-pop-box"); gtk_widget_set_size_request(vb, 340, 340);
    for (int i = 0; i < 9; ++i) {
        GtkWidget *t = gtk_button_new_with_label(WA_EMOJI_CATS[i].icon);
        gtk_widget_add_css_class(t, "em-tab"); gtk_widget_set_hexpand(t, TRUE);
        if (i == 0) gtk_widget_add_css_class(t, "em-tab-active");
        g_signal_connect(t, "clicked", G_CALLBACK(on_tab_click), GINT_TO_POINTER(i));
        g_em_tabs[i] = t; gtk_box_append(GTK_BOX(tabs), t);
    }
    gtk_box_append(GTK_BOX(vb), tabs);
    GtkWidget *s = gtk_entry_new(); gtk_widget_add_css_class(s, "wa-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(s), "Cari Emoji");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(s), GTK_ENTRY_ICON_PRIMARY, "wa-search-symbolic");
    g_signal_connect(s, "changed", G_CALLBACK(on_em_search), NULL); gtk_box_append(GTK_BOX(vb), s);
    g_em_lbl = gtk_label_new(WA_EMOJI_CATS[0].title); gtk_widget_add_css_class(g_em_lbl, "search-section");
    gtk_label_set_xalign(GTK_LABEL(g_em_lbl), 0.0f); gtk_box_append(GTK_BOX(vb), g_em_lbl);
    GtkWidget *sw = gtk_scrolled_window_new(); gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE); g_em_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(g_em_grid), 2); gtk_grid_set_column_spacing(GTK_GRID(g_em_grid), 2);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), g_em_grid); gtk_box_append(GTK_BOX(vb), sw);
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2); gtk_widget_add_css_class(bar, "em-pill-bar"); gtk_widget_set_halign(bar, GTK_ALIGN_CENTER);
    GtkWidget *b1 = gtk_button_new_from_icon_name("wa-mood-symbolic"), *b2 = gtk_button_new_from_icon_name("wa-gif-symbolic"), *b3 = gtk_button_new_from_icon_name("wa-sticker-symbolic");
    gtk_widget_add_css_class(b1, "em-pill"); gtk_widget_add_css_class(b1, "em-pill-active"); gtk_widget_add_css_class(b2, "em-pill"); gtk_widget_add_css_class(b3, "em-pill");
    gtk_box_append(GTK_BOX(bar), b1); gtk_box_append(GTK_BOX(bar), b2); gtk_box_append(GTK_BOX(bar), b3); gtk_box_append(GTK_BOX(vb), bar);
    g_signal_connect(pop, "map", G_CALLBACK(on_em_map), NULL); gtk_popover_set_child(GTK_POPOVER(pop), vb); return pop;
}