#ifndef UI_INTERNAL_H
#define UI_INTERNAL_H

#include "qrcodegen.h"
#include "ui_gtk.h"

#include <gtk/gtk.h>
#include <stdbool.h>

typedef struct {
    GtkLabel *lbl_status;
    GtkLabel *lbl_chat_hdr;
    GtkImage *img_chat_hdr;
    GtkEntry *ent_qr;
    GtkEntry *ent_add_jid;
    GtkEntry *ent_msg;
    GtkWidget *qr_area;
    GtkWidget *sync_bar;
    GtkSpinner *sync_spin;
    GtkLabel *sync_lbl;
    GtkProgressBar *sync_pb;
    guint sync_timer;
    GtkListBox *lb_contacts;
    GtkBox *box_chat;
    GtkScrolledWindow *sw_chat;
    GtkTextView *tv_logs;
    uint8_t qr_modules[qrcodegen_BUFFER_LEN_MAX];
    bool has_qr;
    char active_jid[128];
    wa_worker_fn worker;
    void *worker_arg;
    wa_send_fn send_cb;
    wa_lookup_fn lookup_cb;
    wa_lookup_fn pp_cb;
} ui_app_t;

extern ui_app_t g_ui;

void ui_format_jid(const char *jid, char *out, size_t cap);
GtkWidget *ui_make_avatar_box(const char *pp_path);
void ui_render_contacts_list(void);
void ui_update_chat_header(void);
void ui_render_chat_messages(void);
void ui_select_chat(const char *jid);

void ui_on_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data);
void ui_on_add_chat(GtkButton *btn, gpointer data);
void ui_on_send_btn(GtkButton *btn, gpointer data);
void ui_on_msg_activate(GtkEntry *ent, gpointer data);
void ui_on_copy_qr(GtkButton *btn, gpointer data);
void ui_on_reset_sess(GtkButton *btn, gpointer data);
void ui_on_draw_qr(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data);

GtkWidget *ui_build_top_bar(void);
GtkWidget *ui_build_sync_bar(void);
GtkWidget *ui_build_paned(void);

#endif
