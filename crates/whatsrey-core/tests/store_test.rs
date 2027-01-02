use core::mem::zeroed;
use whatsrey_core::store::chat_actions::{store_edit_msg, store_set_msg_reaction};
use whatsrey_core::store::chat_contacts::store_upsert_contact;
use whatsrey_core::store::chat_merge::store_merge_jid;
use whatsrey_core::store::chat_messages::{store_add_message_ex, store_get_messages};
use whatsrey_core::store::chat_pack::{store_clear, store_delete_msg, store_init};
use whatsrey_core::store::chat_presence::{store_get_presence, store_set_presence};
use whatsrey_core::store::chat_state::{buf_str, WaChatMsg};

#[test]
fn store_crud_merge_and_presence() {
    let tmp = std::env::temp_dir().join(format!("whatsrey_test_{}", std::process::id()));
    std::env::set_var("XDG_DATA_HOME", &tmp);
    unsafe {
        store_init();
        store_clear();
        store_upsert_contact(c"111@lid".as_ptr(), c"Alice".as_ptr());
        store_add_message_ex(c"111@lid".as_ptr(), c"M1".as_ptr(), 1, 1000, 2, c"hello".as_ptr());
        store_edit_msg(c"M1".as_ptr(), c"edited".as_ptr());
        store_set_msg_reaction(c"M1".as_ptr(), c"👍".as_ptr());
        store_merge_jid(c"111@lid".as_ptr(), c"62811@s.whatsapp.net".as_ptr());

        let mut msgs = [zeroed::<WaChatMsg>(); 4];
        let n = store_get_messages(c"62811@s.whatsapp.net".as_ptr(), msgs.as_mut_ptr(), 4);
        assert_eq!(n, 1);
        assert_eq!(buf_str(&msgs[0].text), "edited");
        assert_eq!(buf_str(&msgs[0].reaction), "👍");

        store_delete_msg(c"M1".as_ptr());
        assert_eq!(store_get_messages(c"62811@s.whatsapp.net".as_ptr(), msgs.as_mut_ptr(), 4), 0);

        store_set_presence(c"62811:0@s.whatsapp.net".as_ptr(), 1, 0);
        let (mut st, mut ls) = (0, 0i64);
        assert_eq!(store_get_presence(c"62811@s.whatsapp.net".as_ptr(), &mut st, &mut ls), 0);
        assert_eq!(st, 1);
        store_clear();
    }
    let _ = std::fs::remove_dir_all(&tmp);
}
