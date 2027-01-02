use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::noise::{free, NoiseCtx};
use crate::signal::actions::{signal_encode_action_msg, signal_encode_reply_msg};
use crate::signal::sender_key::{signal_sk_encrypt, signal_sk_keygen};
use crate::signal::WaSenderKey;
use crate::store::chat_actions::{store_edit_msg, store_set_msg_extra, store_set_msg_reaction};
use crate::store::chat_messages::{store_add_message_ex, store_get_messages};
use crate::store::chat_state::{buf_str, WaChatMsg};
use crate::store::session_io::{session_load_sk, session_save_sk};
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use super::events::{wa_emit_refresh, wa_make_bin_node, wa_rand_u32, wa_send_node};

#[no_mangle]
pub unsafe extern "C" fn wa_send_group_action(
    noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession,
    group_jid: *const c_char, act: c_int, target_id: *const c_char, from_me: c_int, arg: *const c_char,
) {
    let mut sk: WaSenderKey = core::mem::zeroed();
    if session_load_sk(group_jid, c"me".as_ptr(), &mut sk) != 0 && signal_sk_keygen(&mut sk) != 0 { return; }
    let (mut pt, mut pt_len, mut ct, mut ct_len) = ([0u8; 1536], 0usize, ptr::null_mut(), 0usize);
    let me_s = if act == 1 && from_me != 0 && (*sess).username != 0 {
        Some(CString::new(format!("{}@s.whatsapp.net", (*sess).username)).unwrap_or_default())
    } else { None };
    let rj = me_s.as_ref().map_or(group_jid, |c| c.as_ptr());
    let mut qt = CString::new("").unwrap();
    if act == 1 && !target_id.is_null() && *target_id != 0 {
        let tid = CStr::from_ptr(target_id).to_str().unwrap_or("");
        let mut ms = vec![core::mem::zeroed::<WaChatMsg>(); 256];
        let n = store_get_messages(group_jid, ms.as_mut_ptr(), 256);
        if let Some(m) = ms[..n].iter().rev().find(|m| buf_str(&m.id) == tid) {
            let s: String = buf_str(&m.text).chars().take(255).collect();
            if let Ok(c) = CString::new(s) { qt = c; }
        }
    }
    let rc = if act == 1 { signal_encode_reply_msg(rj, from_me, target_id, arg, qt.as_ptr(), pt.as_mut_ptr(), 1536, &mut pt_len) }
    else { signal_encode_action_msg(act, rj, from_me, target_id, arg, pt.as_mut_ptr(), 1536, &mut pt_len) };
    if rc != 0 || signal_sk_encrypt(&mut sk, pt.as_ptr(), pt_len, &mut ct, &mut ct_len) != 0 { return; }
    session_save_sk(group_jid, c"me".as_ptr(), &sk);

    let mid = CString::new(format!("3EB0{:08X}", wa_rand_u32())).unwrap_or_default();
    let msg = wa_node_new(c"message".as_ptr());
    wa_node_set_attr(msg, c"id".as_ptr(), mid.as_ptr()); wa_node_set_attr(msg, c"to".as_ptr(), group_jid);
    wa_node_set_attr(msg, c"type".as_ptr(), if act == 2 { c"reaction".as_ptr() } else { c"text".as_ptr() });
    if act == 3 || act == 4 { wa_node_set_attr(msg, c"edit".as_ptr(), if act == 4 { c"7".as_ptr() } else { c"1".as_ptr() }); }
    let enc = wa_make_bin_node(c"enc".as_ptr(), ct, ct_len); free(ct as *mut c_void);
    wa_node_set_attr(enc, c"v".as_ptr(), c"2".as_ptr()); wa_node_set_attr(enc, c"type".as_ptr(), c"skmsg".as_ptr());
    wa_node_add_child(msg, enc); wa_send_node(noise, ws, msg); wa_node_free(msg);

    if act == 1 {
        store_add_message_ex(group_jid, mid.as_ptr(), 1, 0, 1, if arg.is_null() { c"".as_ptr() } else { arg });
        store_set_msg_extra(mid.as_ptr(), ptr::null(), if !target_id.is_null() && *target_id != 0 { target_id } else { c"Membalas pesan".as_ptr() });
    } else if act == 2 { store_set_msg_reaction(target_id, arg); }
    else { store_edit_msg(target_id, if act == 3 { arg } else { c"[Pesan dihapus]".as_ptr() }); }
    wa_emit_refresh();
}
