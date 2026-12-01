#include "store/session.h"
#include "store/store.h"
#include "../test_data.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void test_store_roundtrip(void) {
    store_clear();
    store_upsert_contact("628111@s.whatsapp.net", "Budi");
    store_add_message_ex("628111@s.whatsapp.net", "MSG1", 1, 1700000000, WA_STATUS_PENDING, "halo dunia");
    store_add_message("628111@s.whatsapp.net", 0, 1700000005, "hai");
    assert(store_update_msg_status("MSG1", WA_STATUS_READ) == 1);
    assert(store_update_msg_status("MSG1", WA_STATUS_DELIVERY_ACK) == 0);

    wa_contact_t cs[8];
    assert(store_get_contacts(cs, 8) == 1);
    assert(strcmp(cs[0].name, "Budi") == 0);
    assert(strcmp(cs[0].last_msg, "hai") == 0);

    wa_chat_msg_t ms[8];
    assert(store_get_messages("628111@s.whatsapp.net", ms, 8) == 2);
    assert(ms[0].from_me == 1 && ms[0].status == WA_STATUS_READ && strcmp(ms[0].text, "halo dunia") == 0);
    assert(store_search_messages("HALO", ms, 8) == 1 && strcmp(ms[0].id, "MSG1") == 0);
    store_inc_unread("628111@s.whatsapp.net", 2);
    assert(store_get_contacts(cs, 8) == 1 && cs[0].unread == 2);
    store_mark_read("628111@s.whatsapp.net");
    assert(store_get_contacts(cs, 8) == 1 && cs[0].unread == 0);
    store_set_msg_extra("MSG1", "/tmp/a.jpg", "prev");
    store_set_msg_reaction("MSG1", "\xF0\x9F\x91\x8D");
    store_edit_msg("MSG1", "halo edited");
    assert(store_get_messages("628111@s.whatsapp.net", ms, 8) == 2);
    assert(strcmp(ms[0].media_path, "/tmp/a.jpg") == 0 && strcmp(ms[0].quoted, "prev") == 0);
    assert(strcmp(ms[0].reaction, "\xF0\x9F\x91\x8D") == 0 && strcmp(ms[0].text, "halo edited") == 0);
    store_clear();
}

static void test_session_permissions_and_clear(void) {
    wa_session_t s = {.magic = WA_SESSION_MAGIC, .version = 1, .username = 628111ULL, .device = 1};
    assert(session_save(&s) == 0);

    char path[576];
    store_path(WA_DB_FILE, path, sizeof(path));
    struct stat st;
    assert(stat(path, &st) == 0);
#ifndef _WIN32
    assert((st.st_mode & 0777) == 0600);
#endif

    s.device = 2;
    assert(session_save(&s) == 0);
    wa_session_t loaded = {0};
    assert(session_load(&loaded) == 0);
    assert(loaded.username == 628111ULL && loaded.device == 2);

    session_clear();
    assert(session_load(&loaded) != 0);
}

static void test_merge_jid(void) {
    store_clear();
    store_upsert_contact("111@lid", "Budi");
    store_add_message("111@lid", 0, 1700000001, "hai");
    store_add_message("628111@s.whatsapp.net", 0, 1700000001, "hai");
    store_add_message("628111@s.whatsapp.net", 1, 1700000002, "halo");
    store_merge_jid("111@lid", "628111@s.whatsapp.net");

    wa_contact_t cs[8];
    assert(store_get_contacts(cs, 8) == 1);
    assert(strcmp(cs[0].jid, "628111@s.whatsapp.net") == 0);
    assert(strcmp(cs[0].name, "Budi") == 0);

    wa_chat_msg_t ms[8];
    assert(store_get_messages("628111@s.whatsapp.net", ms, 8) == 2);
    store_clear();
}

static void test_latest_messages(void) {
    store_clear();
    store_add_message("628111@s.whatsapp.net", 0, 1700000010, "old");
    store_add_message("628111@s.whatsapp.net", 1, 1700000030, "newest");
    store_add_message("628111@s.whatsapp.net", 0, 1700000020, "mid");
    wa_chat_msg_t ms[2];
    assert(store_get_messages("628111@s.whatsapp.net", ms, 2) == 2);
    assert(strcmp(ms[0].text, "mid") == 0 && strcmp(ms[1].text, "newest") == 0);
    assert(store_get_last_msg_status("628111@s.whatsapp.net") == WA_STATUS_SERVER_ACK);
    store_clear();
}
int main(void) {
    test_data_home(); store_init();
    test_store_roundtrip(); test_session_permissions_and_clear();
    test_merge_jid(); test_latest_messages();
    printf("integration tests passed!\n");
    return 0;
}
