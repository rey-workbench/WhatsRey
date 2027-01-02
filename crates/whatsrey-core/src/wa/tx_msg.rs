use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::noise::xeddsa::noise_xeddsa_sign;
use crate::noise::{free, NoiseCtx};
use crate::signal::{actions::{signal_encode_action_msg, signal_encode_reply_msg}, encrypt::signal_encrypt, text::signal_encode_text_msg, WaSignalSession};
use crate::store::{chat_actions::{store_edit_msg, store_set_msg_extra, store_set_msg_reaction}, chat_messages::{store_add_message_ex, store_get_messages}, chat_state::{buf_str, WaChatMsg}, prekeys::{g_prekeys, session_save_prekeys}, session_io::{session_load_adv_acc, session_save_sig}, WaSession, WA_PREKEY_COUNT};
use crate::wabinary::node::{wa_node_add_child, wa_node_find_child, wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr};
use super::devices_fanout::wa_md_append_fanout;
use super::events::{wa_emit_refresh, wa_make_bin_node, wa_make_enc_to_node, wa_rand_u32, wa_send_node};
use super::lid::hist_pn_to_lid;
use super::rx_receipt::wa_note_tx;

#[no_mangle]
pub unsafe extern "C" fn wa_upload_prekeys(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession) {
    let iq = wa_node_new(c"iq".as_ptr());
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"encrypt".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"upload_pk_1".as_ptr());
    let (reg_be, kt) = ((*sess).reg_id.to_be_bytes(), 0x05u8);
    wa_node_add_child(iq, wa_make_bin_node(c"registration".as_ptr(), reg_be.as_ptr(), 4)); wa_node_add_child(iq, wa_make_bin_node(c"type".as_ptr(), &kt, 1));
    wa_node_add_child(iq, wa_make_bin_node(c"identity".as_ptr(), (*sess).ident_kp.pub_key.as_ptr(), 32));
    let (list, pks) = (wa_node_new(c"list".as_ptr()), &mut *ptr::addr_of_mut!(g_prekeys));
    for i in 0..WA_PREKEY_COUNT {
        let (k, id_be) = (wa_node_new(c"key".as_ptr()), &pks.keys[i].id.to_be_bytes()[1..4]);
        wa_node_add_child(k, wa_make_bin_node(c"id".as_ptr(), id_be.as_ptr(), 3)); wa_node_add_child(k, wa_make_bin_node(c"value".as_ptr(), pks.keys[i].kp.pub_key.as_ptr(), 32));
        wa_node_add_child(list, k);
    }
    wa_node_add_child(iq, list);
    let (mut skey_msg, mut skey_sig) = ([0x05u8; 33], [0u8; 64]); skey_msg[1..33].copy_from_slice(&(*sess).skey_kp.pub_key);
    noise_xeddsa_sign((*sess).ident_kp.priv_key.as_ptr(), skey_msg.as_ptr(), 33, skey_sig.as_mut_ptr());
    let (skey, sid_be) = (wa_node_new(c"skey".as_ptr()), &(*sess).skey_id.to_be_bytes()[1..4]);
    wa_node_add_child(skey, wa_make_bin_node(c"id".as_ptr(), sid_be.as_ptr(), 3)); wa_node_add_child(skey, wa_make_bin_node(c"value".as_ptr(), (*sess).skey_kp.pub_key.as_ptr(), 32));
    wa_node_add_child(skey, wa_make_bin_node(c"signature".as_ptr(), skey_sig.as_ptr(), 64)); wa_node_add_child(iq, skey);
    wa_send_node(noise, ws, iq); wa_node_free(iq); pks.uploaded = 1; session_save_prekeys();
}

unsafe fn send_pb_stanza(
    noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession, to_jid: *const c_char,
    sig: *mut WaSignalSession, mtype: *const c_char, edit_attr: *const c_char, pt: *const u8, pt_len: usize, mid: &mut String,
) -> bool {
    let (mut ct, mut ct_len, mut is_pk) = (ptr::null_mut(), 0usize, 0);
    if signal_encrypt(sig, &(*sess).ident_kp, (*sess).reg_id, pt, pt_len, &mut ct, &mut ct_len, &mut is_pk) != 0 { return false; }
    session_save_sig(to_jid, sig);
    if mid.is_empty() { *mid = format!("3EB0{:08X}", wa_rand_u32()); }
    let cmid = CString::new(mid.as_str()).unwrap_or_default();
    let wire_to = { let l = hist_pn_to_lid(to_jid); if !l.is_null() { l } else { to_jid } };
    let (msg, parts) = (wa_node_new(c"message".as_ptr()), wa_node_new(c"participants".as_ptr()));
    wa_node_set_attr(msg, c"id".as_ptr(), cmid.as_ptr()); wa_node_set_attr(msg, c"to".as_ptr(), wire_to); wa_node_set_attr(msg, c"type".as_ptr(), mtype);
    if !edit_attr.is_null() { wa_node_set_attr(msg, c"edit".as_ptr(), edit_attr); }
    wa_node_add_child(parts, wa_make_enc_to_node(wire_to, ct, ct_len, is_pk)); free(ct as *mut c_void);
    wa_md_append_fanout(parts, sess, to_jid, pt, pt_len); wa_node_add_child(msg, parts);
    for i in 0..(*parts).child_count {
        if is_pk != 0 { break; }
        let et = wa_node_get_attr(wa_node_find_child(*(*parts).children.add(i), c"enc".as_ptr()), c"type".as_ptr());
        if !et.is_null() && CStr::from_ptr(et) == c"pkmsg" { is_pk = 1; }
    }
    if is_pk != 0 { let mut abuf = [0u8; 1024]; let alen = session_load_adv_acc(abuf.as_mut_ptr(), 1024); if alen > 0 { wa_node_add_child(msg, wa_make_bin_node(c"device-identity".as_ptr(), abuf.as_ptr(), alen)); } }
    wa_send_node(noise, ws, msg); wa_node_free(msg); true
}

unsafe fn send_text_id(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession, to_jid: *const c_char, sig: *mut WaSignalSession, resend_id: *const c_char, text: *const c_char) {
    let (mut pt, mut pt_len) = (ptr::null_mut(), 0usize);
    let mut mid = if !resend_id.is_null() && *resend_id != 0 { CStr::from_ptr(resend_id).to_string_lossy().into_owned() } else { String::new() };
    if signal_encode_text_msg(text, &mut pt, &mut pt_len) != 0 { return; }
    let ok = send_pb_stanza(noise, ws, sess, to_jid, sig, c"text".as_ptr(), ptr::null(), pt, pt_len, &mut mid);
    free(pt as *mut c_void);
    if !ok || (!resend_id.is_null() && *resend_id != 0) { return; }
    let cmid = CString::new(mid).unwrap_or_default();
    wa_note_tx(cmid.as_ptr(), to_jid, text);
    store_add_message_ex(to_jid, cmid.as_ptr(), 1, 0, 1, text); wa_emit_refresh();
}

#[no_mangle] pub unsafe extern "C" fn wa_send_encrypted_text(n: *mut NoiseCtx, w: *mut c_void, s: *const WaSession, j: *const c_char, g: *mut WaSignalSession, t: *const c_char) { send_text_id(n, w, s, j, g, ptr::null(), t); }
#[no_mangle] pub unsafe extern "C" fn wa_resend_encrypted_text(n: *mut NoiseCtx, w: *mut c_void, s: *const WaSession, j: *const c_char, g: *mut WaSignalSession, id: *const c_char, t: *const c_char) { send_text_id(n, w, s, j, g, id, t); }

#[no_mangle]
pub unsafe extern "C" fn wa_send_encrypted_action(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession, to_jid: *const c_char, sig: *mut WaSignalSession, act: c_int, target_id: *const c_char, from_me: c_int, arg: *const c_char) {
    let (mut pt, mut pt_len, mut mid) = ([0u8; 1536], 0usize, String::new());
    let me_s = if act == 1 && from_me != 0 && (*sess).username != 0 { Some(CString::new(format!("{}@s.whatsapp.net", (*sess).username)).unwrap_or_default()) } else { None };
    let rj = me_s.as_ref().map_or(to_jid, |c| c.as_ptr());
    let mut qt = CString::new("").unwrap();
    if act == 1 && !target_id.is_null() && *target_id != 0 {
        let tid = CStr::from_ptr(target_id).to_str().unwrap_or("");
        let mut ms = vec![core::mem::zeroed::<WaChatMsg>(); 256]; let n = store_get_messages(to_jid, ms.as_mut_ptr(), 256);
        if let Some(m) = ms[..n].iter().rev().find(|m| buf_str(&m.id) == tid) { if let Ok(c) = CString::new(buf_str(&m.text).chars().take(255).collect::<String>()) { qt = c; } }
    }
    let rc = if act == 1 { signal_encode_reply_msg(rj, from_me, target_id, arg, qt.as_ptr(), pt.as_mut_ptr(), 1536, &mut pt_len) }
    else { signal_encode_action_msg(act, rj, from_me, target_id, arg, pt.as_mut_ptr(), 1536, &mut pt_len) };
    let ea = if act == 4 { c"7".as_ptr() } else if act == 3 { c"1".as_ptr() } else { ptr::null() };
    if rc != 0 || !send_pb_stanza(noise, ws, sess, to_jid, sig, if act == 2 { c"reaction".as_ptr() } else { c"text".as_ptr() }, ea, pt.as_ptr(), pt_len, &mut mid) { return; }
    let cmid = CString::new(mid).unwrap_or_default();
    if act == 1 { store_add_message_ex(to_jid, cmid.as_ptr(), 1, 0, 1, if arg.is_null() { c"".as_ptr() } else { arg }); store_set_msg_extra(cmid.as_ptr(), ptr::null(), if !target_id.is_null() && *target_id != 0 { target_id } else { c"Membalas pesan".as_ptr() }); }
    else if act == 2 { store_set_msg_reaction(target_id, arg); } else { store_edit_msg(target_id, if act == 3 { arg } else { c"[Pesan dihapus]".as_ptr() }); }
    wa_emit_refresh();
}
