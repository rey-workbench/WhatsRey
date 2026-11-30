#include "ui_gtk.h"
#include "qrcodegen.h"
#include "store/store.h"

#include <dirent.h>
#include <gtk/gtk.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static struct {
    GtkLabel *lbl_status;
    GtkLabel *lbl_chat_hdr;
    GtkEntry *ent_qr;
    GtkEntry *ent_add_jid;
    GtkEntry *ent_msg;
    GtkWidget *qr_area;
    GtkListBox *lb_contacts;
    GtkTextView *tv_chat;
    GtkTextView *tv_logs;
    uint8_t qr_modules[qrcodegen_BUFFER_LEN_MAX];
    bool has_qr;
    char active_jid[128];
    wa_worker_fn worker;
    void *worker_arg;
    wa_send_fn send_cb;
    wa_lookup_fn lookup_cb;
} g_app = {0};

typedef struct {
    int kind; /* 0=state, 1=qr, 2=log, 3=refresh */
    char a[512];
    char b[128];
} ui_msg_t;

void ui_gtk_set_send_cb(wa_send_fn cb) { g_app.send_cb = cb; }
void ui_gtk_set_lookup_cb(wa_lookup_fn cb) { g_app.lookup_cb = cb; }

static void render_chat_messages(void) {
    if (!g_app.tv_chat) return;
    GtkTextBuffer *tb = gtk_text_view_get_buffer(g_app.tv_chat);
    gtk_text_buffer_set_text(tb, "", 0);
    if (!g_app.active_jid[0]) return;

    wa_chat_msg_t msgs[256];
    size_t n = store_get_messages(g_app.active_jid, msgs, 256);
    GtkTextIter end;
    for (size_t i = 0; i < n; ++i) {
        struct tm tm_val;
        time_t t = (time_t)msgs[i].ts;
        localtime_r(&t, &tm_val);
        char line[640];
        snprintf(line, sizeof(line), "[%02d:%02d] %s: %s\n",
                 tm_val.tm_hour, tm_val.tm_min,
                 msgs[i].from_me ? "Me" : "Them", msgs[i].text);
        gtk_text_buffer_get_end_iter(tb, &end);
        gtk_text_buffer_insert(tb, &end, line, -1);
    }
}

static void render_contacts_list(void) {
    if (!g_app.lb_contacts) return;
    GtkWidget *child = gtk_widget_get_first_child(GTK_WIDGET(g_app.lb_contacts));
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_list_box_remove(g_app.lb_contacts, child);
        child = next;
    }

    wa_contact_t contacts[STORE_MAX_CONTACTS];
    size_t n = store_get_contacts(contacts, STORE_MAX_CONTACTS);
    for (size_t i = 0; i < n; ++i) {
        char label[420];
        const char *title = contacts[i].name[0] ? contacts[i].name : contacts[i].jid;
        snprintf(label, sizeof(label), "%s\n%s", title,
                 contacts[i].last_msg[0] ? contacts[i].last_msg : contacts[i].jid);
        GtkWidget *lbl = gtk_label_new(label);
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
        gtk_widget_set_margin_top(lbl, 6);
        gtk_widget_set_margin_bottom(lbl, 6);
        gtk_widget_set_margin_start(lbl, 8);
        gtk_widget_set_margin_end(lbl, 8);

        GtkWidget *row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), lbl);
        g_object_set_data_full(G_OBJECT(row), "jid", strdup(contacts[i].jid), free);
        gtk_list_box_append(g_app.lb_contacts, row);
    }
}

static gboolean on_idle_msg(gpointer data) {
    ui_msg_t *m = data;
    if (m->kind == 0 && g_app.lbl_status) {
        char buf[680];
        if (m->b[0]) snprintf(buf, sizeof(buf), "Status: %s (%s)", m->a, m->b);
        else snprintf(buf, sizeof(buf), "Status: %s", m->a);
        gtk_label_set_text(g_app.lbl_status, buf);
    } else if (m->kind == 1 && g_app.ent_qr) {
        gtk_editable_set_text(GTK_EDITABLE(g_app.ent_qr), m->a);
        if (m->a[0]) {
            uint8_t tmp[qrcodegen_BUFFER_LEN_MAX];
            g_app.has_qr = qrcodegen_encodeText(
                m->a, tmp, g_app.qr_modules, qrcodegen_Ecc_LOW,
                qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
                qrcodegen_Mask_AUTO, true);
        } else {
            g_app.has_qr = false;
        }
        if (g_app.qr_area) {
            gtk_widget_set_visible(g_app.qr_area, g_app.has_qr);
            gtk_widget_queue_draw(g_app.qr_area);
        }
    } else if (m->kind == 2 && g_app.tv_logs) {
        GtkTextBuffer *tb = gtk_text_view_get_buffer(g_app.tv_logs);
        GtkTextIter end;
        gtk_text_buffer_get_end_iter(tb, &end);
        gtk_text_buffer_insert(tb, &end, m->a, -1);
        gtk_text_buffer_insert(tb, &end, "\n", 1);
    } else if (m->kind == 3) {
        render_contacts_list();
        render_chat_messages();
    }
    free(m);
    return G_SOURCE_REMOVE;
}

static void post_msg(int kind, const char *a, const char *b) {
    ui_msg_t *m = calloc(1, sizeof(*m));
    if (!m) return;
    m->kind = kind;
    if (a) snprintf(m->a, sizeof(m->a), "%s", a);
    if (b) snprintf(m->b, sizeof(m->b), "%s", b);
    g_idle_add(on_idle_msg, m);
}

void ui_gtk_set_state(const char *state, const char *jid) { post_msg(0, state, jid); }
void ui_gtk_set_qr(const char *qr_payload) { post_msg(1, qr_payload, NULL); }
void ui_gtk_log(const char *line) { post_msg(2, line, NULL); }
void ui_gtk_refresh_chats(void) { post_msg(3, NULL, NULL); }

static void select_chat(const char *jid) {
    if (!jid || !jid[0]) return;
    snprintf(g_app.active_jid, sizeof(g_app.active_jid), "%s", jid);
    if (g_app.lbl_chat_hdr) {
        char hdr[160];
        snprintf(hdr, sizeof(hdr), "Chat: %s", g_app.active_jid);
        gtk_label_set_text(g_app.lbl_chat_hdr, hdr);
    }
    render_chat_messages();
}

static void on_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
    (void)box;
    (void)user_data;
    if (!row) return;
    const char *jid = g_object_get_data(G_OBJECT(row), "jid");
    if (jid) select_chat(jid);
}

static void on_add_chat(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g_app.ent_add_jid) return;
    const char *raw = gtk_editable_get_text(GTK_EDITABLE(g_app.ent_add_jid));
    if (!raw || !raw[0]) return;
    char jid[128];
    if (strchr(raw, '@')) snprintf(jid, sizeof(jid), "%s", raw);
    else snprintf(jid, sizeof(jid), "%s@s.whatsapp.net", raw);

    store_upsert_contact(jid, NULL);
    select_chat(jid);
    render_contacts_list();
    if (g_app.lookup_cb) g_app.lookup_cb(jid);
    gtk_editable_set_text(GTK_EDITABLE(g_app.ent_add_jid), "");
}

static void send_current_msg(void) {
    if (!g_app.ent_msg || !g_app.send_cb || !g_app.active_jid[0]) return;
    const char *msg = gtk_editable_get_text(GTK_EDITABLE(g_app.ent_msg));
    if (!msg || !msg[0]) return;
    g_app.send_cb(g_app.active_jid, msg);
    gtk_editable_set_text(GTK_EDITABLE(g_app.ent_msg), "");
}

static void on_send_btn(GtkButton *btn, gpointer user_data) {
    (void)btn; (void)user_data;
    send_current_msg();
}

static void on_msg_activate(GtkEntry *ent, gpointer user_data) {
    (void)ent; (void)user_data;
    send_current_msg();
}

static void on_copy_qr(GtkButton *btn, gpointer user_data) {
    (void)user_data;
    if (!g_app.ent_qr) return;
    const char *txt = gtk_editable_get_text(GTK_EDITABLE(g_app.ent_qr));
    GdkClipboard *cb = gtk_widget_get_clipboard(GTK_WIDGET(btn));
    gdk_clipboard_set_text(cb, txt ? txt : "");
}

static void on_reset_sess(GtkButton *btn, gpointer user_data) {
    (void)btn; (void)user_data;
    const char *files[] = {"session.bin", "prekeys.bin", "adv_account.bin"};
    char path[576];
    for (size_t i = 0; i < 3; ++i) {
        remove(files[i]);
        store_path(files[i], path, sizeof(path));
        remove(path);
    }
    store_path("", path, sizeof(path));
    DIR *d = opendir(path);
    if (d) {
        struct dirent *ent;
        char spath[640];
        while ((ent = readdir(d)) != NULL) {
            if (strncmp(ent->d_name, "sig_", 4) == 0) {
                store_path(ent->d_name, spath, sizeof(spath));
                remove(spath);
            }
        }
        closedir(d);
    }
    store_clear();
    g_app.active_jid[0] = '\0';
    ui_gtk_set_state("RESET", "");
    ui_gtk_set_qr("");
    ui_gtk_refresh_chats();
    ui_gtk_log("session & store cleared (restart app to re-pair)");
}

static void on_draw_qr(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data) {
    (void)area; (void)data;
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_paint(cr);
    if (!g_app.has_qr) return;

    int sz = qrcodegen_getSize(g_app.qr_modules);
    int border = 2;
    int total = sz + 2 * border;
    int dim = width < height ? width : height;
    double cell = (double)dim / (double)total;
    double ox = ((double)width - cell * total) / 2.0;
    double oy = ((double)height - cell * total) / 2.0;

    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    for (int y = 0; y < sz; ++y) {
        for (int x = 0; x < sz; ++x) {
            if (qrcodegen_getModule(g_app.qr_modules, x, y)) {
                cairo_rectangle(cr, ox + (x + border) * cell, oy + (y + border) * cell,
                                cell + 0.3, cell + 0.3);
            }
        }
    }
    cairo_fill(cr);
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    (void)user_data;
    GtkWidget *win = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(win), "wa-baileys (Native C11)");
    gtk_window_set_default_size(GTK_WINDOW(win), 880, 600);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(vbox, 10);
    gtk_widget_set_margin_bottom(vbox, 10);
    gtk_widget_set_margin_start(vbox, 10);
    gtk_widget_set_margin_end(vbox, 10);
    gtk_window_set_child(GTK_WINDOW(win), vbox);

    /* Top bar: status + QR entry + buttons */
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *lbl = gtk_label_new("Status: INIT");
    gtk_widget_set_halign(lbl, GTK_ALIGN_START);
    g_app.lbl_status = GTK_LABEL(lbl);

    GtkWidget *ent_qr = gtk_entry_new();
    gtk_editable_set_editable(GTK_EDITABLE(ent_qr), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ent_qr), "QR payload...");
    gtk_widget_set_hexpand(ent_qr, TRUE);
    g_app.ent_qr = GTK_ENTRY(ent_qr);

    GtkWidget *btn_copy = gtk_button_new_with_label("Copy QR");
    g_signal_connect(btn_copy, "clicked", G_CALLBACK(on_copy_qr), NULL);
    GtkWidget *btn_reset = gtk_button_new_with_label("Reset Session");
    g_signal_connect(btn_reset, "clicked", G_CALLBACK(on_reset_sess), NULL);

    gtk_box_append(GTK_BOX(top), lbl);
    gtk_box_append(GTK_BOX(top), ent_qr);
    gtk_box_append(GTK_BOX(top), btn_copy);
    gtk_box_append(GTK_BOX(top), btn_reset);
    gtk_box_append(GTK_BOX(vbox), top);

    /* QR canvas (hidden once connected) */
    GtkWidget *area = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), 240);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 240);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), on_draw_qr, NULL, NULL);
    gtk_widget_set_halign(area, GTK_ALIGN_CENTER);
    gtk_widget_set_visible(area, FALSE);
    g_app.qr_area = area;
    gtk_box_append(GTK_BOX(vbox), area);

    /* 2-Pane Split: Contacts (left) | Chat (right) */
    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_set_vexpand(paned, TRUE);
    gtk_paned_set_position(GTK_PANED(paned), 270);

    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *add_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *e_add = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(e_add), "628xxx...");
    gtk_widget_set_hexpand(e_add, TRUE);
    g_app.ent_add_jid = GTK_ENTRY(e_add);
    GtkWidget *b_add = gtk_button_new_with_label("+ Chat");
    g_signal_connect(b_add, "clicked", G_CALLBACK(on_add_chat), NULL);
    gtk_box_append(GTK_BOX(add_box), e_add);
    gtk_box_append(GTK_BOX(add_box), b_add);
    gtk_box_append(GTK_BOX(left), add_box);

    GtkWidget *c_scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(c_scroll, TRUE);
    GtkWidget *lb = gtk_list_box_new();
    g_signal_connect(lb, "row-selected", G_CALLBACK(on_row_selected), NULL);
    g_app.lb_contacts = GTK_LIST_BOX(lb);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(c_scroll), lb);
    gtk_box_append(GTK_BOX(left), c_scroll);
    gtk_paned_set_start_child(GTK_PANED(paned), left);

    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *ch_hdr = gtk_label_new("Pilih kontak atau + Chat");
    gtk_widget_set_halign(ch_hdr, GTK_ALIGN_START);
    g_app.lbl_chat_hdr = GTK_LABEL(ch_hdr);
    gtk_box_append(GTK_BOX(right), ch_hdr);

    GtkWidget *m_scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(m_scroll, TRUE);
    GtkWidget *tv_chat = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv_chat), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tv_chat), GTK_WRAP_WORD_CHAR);
    g_app.tv_chat = GTK_TEXT_VIEW(tv_chat);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(m_scroll), tv_chat);
    gtk_box_append(GTK_BOX(right), m_scroll);

    GtkWidget *send_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *emsg = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(emsg), "Ketik pesan (Enter untuk kirim)...");
    gtk_widget_set_hexpand(emsg, TRUE);
    g_signal_connect(emsg, "activate", G_CALLBACK(on_msg_activate), NULL);
    g_app.ent_msg = GTK_ENTRY(emsg);
    GtkWidget *b_send = gtk_button_new_with_label("Send");
    g_signal_connect(b_send, "clicked", G_CALLBACK(on_send_btn), NULL);
    gtk_box_append(GTK_BOX(send_box), emsg);
    gtk_box_append(GTK_BOX(send_box), b_send);
    gtk_box_append(GTK_BOX(right), send_box);
    gtk_paned_set_end_child(GTK_PANED(paned), right);
    gtk_box_append(GTK_BOX(vbox), paned);

    /* Collapsible Protocol Logs */
    GtkWidget *exp = gtk_expander_new("Protocol Logs");
    GtkWidget *l_scroll = gtk_scrolled_window_new();
    gtk_widget_set_size_request(l_scroll, -1, 110);
    GtkWidget *tv_logs = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv_logs), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv_logs), TRUE);
    g_app.tv_logs = GTK_TEXT_VIEW(tv_logs);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(l_scroll), tv_logs);
    gtk_expander_set_child(GTK_EXPANDER(exp), l_scroll);
    gtk_box_append(GTK_BOX(vbox), exp);

    render_contacts_list();
    gtk_window_present(GTK_WINDOW(win));

    if (g_app.worker) {
        pthread_t th;
        if (pthread_create(&th, NULL, g_app.worker, g_app.worker_arg) == 0) {
            pthread_detach(th);
        }
    }
}

int ui_gtk_run(int argc, char **argv, wa_worker_fn worker, void *arg) {
    g_app.worker = worker;
    g_app.worker_arg = arg;
    GtkApplication *app = gtk_application_new("com.bms.wabaileys", G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
    int rc = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return rc;
}
