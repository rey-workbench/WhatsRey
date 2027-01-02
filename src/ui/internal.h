#ifndef UI_INTERNAL_H
#define UI_INTERNAL_H

#include "ui.h"
#include "qrcodegen.h"
#include "store/store.h"

#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    GtkLabel *lbl_status, *lbl_chat_hdr, *lbl_chat_sub, *lbl_sync, *lbl_badge, *lbl_pair_code, *lbl_auth_status;
    GtkImage *img_chat_hdr;
    GtkEntry *ent_search, *ent_add_jid;
    GtkWidget *ent_msg;
    GtkWidget *root_stack, *side_stack, *chat_stack, *box_add_bar, *sync_bar, *qr_area, *logs_revealer, *box_reply_bar;
    GtkLabel *lbl_reply_bar;
    GtkWidget *chip_all, *chip_groups, *chip_direct;
    GtkSpinner *sync_spin;
    GtkProgressBar *sync_pb;
    GtkListBox *lb_contacts;
    GtkBox *box_chat;
    GtkScrolledWindow *sw_chat;
    GtkTextView *tv_logs;

    uint8_t qr_modules[qrcodegen_BUFFER_LEN_MAX];
    bool has_qr;
    bool rendering_contacts;
    char active_jid[128], reply_id[96], edit_id[96];
    int reply_from_me;
    char search_query[128];
    int filter_mode; /* 0=all, 1=groups, 2=direct */
    guint sync_timer;

    wa_worker_fn worker; void *worker_arg;
    wa_send_fn send_cb; wa_media_fn media_cb;
    wa_lookup_fn lookup_cb, pp_cb, presence_cb, read_cb, pair_code_cb;
    wa_chatstate_fn chatstate_cb; wa_action_fn action_cb;
    wa_reset_fn reset_cb; wa_resolve_jid_fn resolve_jid_cb; wa_group_members_fn group_members_cb;
} ui_app_t;

extern ui_app_t g_ui;
static inline const char *ui_resolve_jid(const char *j) { return (g_ui.resolve_jid_cb && j) ? g_ui.resolve_jid_cb(j) : j; }

void ui_apply_theme(void); void ui_apply_light_css(void); int ui_is_light_mode(void); void ui_set_light_mode(int on); void ui_redraw_chat_bg(void);
GtkWidget *ui_build_auth_view(void); GtkWidget *ui_build_loading_view(void); GtkWidget *ui_build_lock_view(void); GtkWidget *ui_build_settings_menu(void); GtkWidget *ui_build_settings_sub(void); void ui_open_settings_sub(int page); void ui_settings_notif_fill(GtkWidget *box); void ui_draft_save(const char *jid, const char *txt); int ui_draft_load(const char *jid, char *out, size_t cap); int ui_pin_is(const char *jid); void ui_pin_toggle(const char *jid); int ui_star_is(const char *msg_id); void ui_star_toggle(const char *msg_id); int ui_cfg_flag_get(const char *key, int def_val); void ui_cfg_flag_set(const char *key, int val); GtkWidget *ui_maybe_link_preview(const char *text); int ui_msel_active(void); void ui_msel_add_check(GtkWidget *row, const char *msg_id, int from_me); void ui_msel_toggle(void); void ui_show_delete_dialog(const char *single_id, int single_from_me); GtkWidget *ui_build_settings_view(void); GtkWidget *ui_build_sidebar_menu(void); GtkWidget *ui_build_chat_menu(void); void ui_attach_contact_rclick(GtkWidget *row); GtkWidget *ui_build_contact_info_view(void); void ui_open_contact_info(const char *jid); void ui_privacy_init(GtkWidget *win); void ui_privacy_save(void); uint8_t *ui_privacy_flags(void); int ui_privacy_has_pass(void); void ui_privacy_set_pass(const char *pw); void ui_privacy_toggle_all(void); int ui_privacy_is_locked(void); void ui_privacy_lock(void);
GtkWidget *ui_build_rail(void);
GtkWidget *ui_build_sidebar(void); GtkWidget *ui_build_new_chat_view(void); void ui_open_new_chat(void);
GtkWidget *ui_build_calls_view(void); GtkWidget *ui_build_status_view(void); void ui_refresh_calls(void); void ui_refresh_status(void);
GtkWidget *ui_build_channels_view(void); GtkWidget *ui_build_communities_view(void); void ui_refresh_channels(void); void ui_refresh_communities(void);
GtkWidget *ui_build_chat_header(void);
GtkWidget *ui_build_chat_bg(void);
GtkWidget *ui_make_tick_widget(int status);
GtkWidget *ui_make_doc_card(const char *raw);
GtkWidget *ui_make_media_widget(const wa_chat_msg_t *m); GtkWidget *ui_make_quote_card(const wa_chat_msg_t *m, const wa_chat_msg_t *msgs, size_t n); void ui_pack_bubble_body(GtkWidget *b, const wa_chat_msg_t *m, GtkWidget *mw, GtkWidget *lp, GtkWidget *meta, int doc, int img, int vert);
GtkWidget *ui_make_msg_label(const char *text); GtkWidget *ui_make_msg_body(const char *text); void ui_set_formatted_text(GtkLabel *lbl, const char *text, int links); GtkWidget *ui_make_sender_label(const char *sender); GtkWidget *ui_make_sender_avatar(const char *sender);
GtkWidget *ui_wrap_bubble_hover(GtkWidget *bubble, const wa_chat_msg_t *m);
void ui_set_composer_mode(int mode, const char *msg_id, int from_me, const char *preview);
GtkWidget *ui_build_chat_view(void); gboolean ui_scroll_chat_bottom(gpointer data); void ui_attach_scroll_fab(GtkWidget *ov, GtkScrolledWindow *sw);
GtkWidget *ui_build_composer(void);
GtkWidget *ui_build_emoji_popover(void);
GtkWidget *ui_build_attach_popover(void);
void ui_open_media_file(GtkWidget *ref, const char *path);
void ui_attach_drop_target(GtkWidget *target);
int ui_try_paste_media(GtkWidget *ref); int ui_composer_shortcut(GtkWidget *tv, guint kv, GdkModifierType st);
GtkWidget *ui_make_audio_player(const char *path, const char *pp_path); void ui_duck_internal_audio(double vol); void ui_play_notif_sound(void); void ui_format_notif(const char *t, const char *b, char *to, size_t tc, char *bo, size_t bc);
GtkWidget *ui_make_video_player(const char *path, int is_gif);
#ifndef _WIN32
int ui_vid_read_frame(int fd, GtkPicture *pic, volatile int *stop); int ui_vid_spawn(const char *path, int mw, int mh, int muted, int loop, pid_t *vp, pid_t *ap); void ui_vid_poster_async(const char *path, GtkPicture *pic, int mw, int mh);
#endif
void ui_show_media_preview(GtkWindow *parent, const char *filepath); void ui_show_image_viewer(GtkWindow *parent, const char *path);
GtkWidget *ui_build_rec_bar(GtkWidget *pill);
void ui_on_voice_clicked(GtkButton *btn, gpointer data);
GtkWidget *ui_make_avatar(const char *pp_path, int size);
GdkTexture *ui_load_thumb_tex(const char *path, int max_w, int max_h); GdkTexture *ui_peek_thumb_tex(const char *path);

void ui_format_jid(const char *jid, char *out, size_t cap);
void ui_fmt_contact_time(int64_t ts, char *out, size_t cap);
void ui_render_contacts(void); const char *ui_contact_preview(const wa_contact_t *c, int *st, int *typ, const char **ico);
void ui_render_search_results(void);
void ui_render_messages(void); void ui_defer_render_messages(void); void ui_expand_chat_limit(void);
void ui_update_chat_header(void);
void ui_select_chat(const char *jid);

void ui_install_log_filter(void); void ui_on_reset_session(GtkButton *btn, gpointer data);
void ui_on_toggle_add(GtkButton *btn, gpointer data);
void ui_on_toggle_logs(GtkButton *btn, gpointer data);
void ui_on_add_chat(GtkButton *btn, gpointer data);
void ui_on_search_changed(GtkEditable *ed, gpointer data);
void ui_on_search_icon(GtkEntry *e, GtkEntryIconPosition pos, gpointer data);
void ui_on_filter_chip(GtkButton *btn, gpointer data);
void ui_on_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data);
void ui_on_send_btn(GtkButton *btn, gpointer data);
void ui_on_draw_qr(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data);
gboolean ui_on_key_pressed(GtkEventControllerKey *c, guint key, guint kc, GdkModifierType mod, gpointer d);

#endif
