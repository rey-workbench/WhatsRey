use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::noise::{free, NoiseCtx};
use crate::signal::encrypt::signal_encrypt;
use crate::signal::text::signal_encode_text_msg;
use crate::signal::WaSignalSession;
use crate::store::chat_actions::store_set_msg_sender;
use crate::store::chat_messages::store_add_message_ex;
use crate::store::session_io::{session_load_sig, session_save_sig};
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use super::events::{wa_emit_refresh, wa_make_bin_node, wa_make_enc_to_node, wa_rand_u32, wa_send_node};

#[no_mangle]
pub unsafe extern "C" fn wa_send_status_text(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession, text: *const c_char) {
    if text.is_null() || *text == 0 || (*sess).username == 0 { return; }
    let mid = CString::new(format!("3EB0{:08X}", wa_rand_u32())).unwrap_or_default();
    let me = CString::new(format!("{}@s.whatsapp.net", (*sess).username)).unwrap_or_default();
    let (mut pt, mut pt_len) = (ptr::null_mut(), 0usize);
    if signal_encode_text_msg(text, &mut pt, &mut pt_len) != 0 { return; }
    let (msg, parts) = (wa_node_new(c"message".as_ptr()), wa_node_new(c"participants".as_ptr()));
    wa_node_set_attr(msg, c"id".as_ptr(), mid.as_ptr());
    wa_node_set_attr(msg, c"to".as_ptr(), c"status@broadcast".as_ptr());
    wa_node_set_attr(msg, c"type".as_ptr(), c"text".as_ptr());
    let (mut sig, mut ct, mut cl, mut pk) = (core::mem::zeroed::<WaSignalSession>(), ptr::null_mut(), 0usize, 0);
    if session_load_sig(me.as_ptr(), &mut sig) == 0 && signal_encrypt(&mut sig, &(*sess).ident_kp, (*sess).reg_id, pt, pt_len, &mut ct, &mut cl, &mut pk) == 0 {
        session_save_sig(me.as_ptr(), &sig);
        wa_node_add_child(parts, wa_make_enc_to_node(me.as_ptr(), ct, cl, pk));
        free(ct as *mut c_void);
    }
    wa_node_add_child(msg, parts); wa_send_node(noise, ws, msg); wa_node_free(msg); free(pt as *mut c_void);
    store_add_message_ex(c"status@broadcast".as_ptr(), mid.as_ptr(), 1, 0, 1, text);
    store_set_msg_sender(mid.as_ptr(), c"Status saya".as_ptr());
    wa_emit_refresh();
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_community_subgroups(noise: *mut NoiseCtx, ws: *mut c_void, gid: *const c_char) {
    if gid.is_null() { return; }
    let g = CStr::from_ptr(gid).to_str().unwrap_or("");
    if !g.contains("@g.us") { return; }
    let id = CString::new(format!("csub_{g}")).unwrap_or_default();
    let (iq, sg) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"sub_groups".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), gid); wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"w:g2".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), id.as_ptr());
    wa_node_add_child(iq, sg); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_newsletter_follow(noise: *mut NoiseCtx, ws: *mut c_void, jid: *const c_char, follow: c_int) {
    if jid.is_null() { return; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    if !j.contains("@newsletter") { return; }
    let id = CString::new(format!("mex_{:08X}", wa_rand_u32())).unwrap_or_default();
    let q = format!("{{\"variables\":{{\"newsletter_id\":\"{j}\"}}}}");
    let iq = wa_node_new(c"iq".as_ptr());
    let qn = wa_make_bin_node(c"query".as_ptr(), q.as_ptr(), q.len());
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"w:mex".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), id.as_ptr());
    wa_node_set_attr(qn, c"query_id".as_ptr(), if follow != 0 { c"9926858900771186".as_ptr() } else { c"7238632346214362".as_ptr() });
    wa_node_add_child(iq, qn); wa_send_node(noise, ws, iq); wa_node_free(iq);
}
