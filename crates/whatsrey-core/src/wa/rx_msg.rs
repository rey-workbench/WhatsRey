use core::ffi::{c_char, c_int, c_void, CStr}; use core::ptr; use std::ffi::CString;
use crate::noise::{free, NoiseCtx};
use crate::signal::{
    actions::signal_extract_msg_action, decrypt::signal_decrypt_msg, history::{signal_extract_history_notif, WaHistoryNotif},
    media_dec::signal_extract_media_msg, pkmsg::signal_decrypt_pkmsg, sender_key::{signal_sk_decrypt, signal_sk_parse_dist},
    text::{signal_decode_text_msg, signal_extract_device_sent_jid}, WaMediaDesc, WaSenderKey, WaSignalSession,
};
use crate::store::{
    chat_actions::{store_edit_msg, store_set_msg_extra, store_set_msg_reaction},
    chat_contacts::{store_get_contact_name, store_inc_unread, store_upsert_contact},
    chat_messages::store_add_message_ex, chat_presence::store_set_presence, chat_state::buf_str, prekeys::g_prekeys,
    session_io::{session_del_sig, session_load_sig, session_load_sk, session_save_sig, session_save_sk}, WaSession, WA_PREKEY_COUNT,
};
use crate::wabinary::{node::{wa_node_add_child, wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr}, WaNode};
use super::{
    as_keys::{wa_handle_appstate_msg, wa_request_appstate_sync}, events::{wa_emit_notify, wa_emit_refresh, wa_make_bin_node, wa_send_node},
    group_meta::wa_set_group_sender, lid::{hist_lid_add, hist_resolve_jid, wa_upsert_pushname}, media_recv::wa_download_media_async, sync::wa_process_history_sync,
};

unsafe fn notify_in(target: *const c_char, notify: *const c_char, body: *const c_char) {
    store_upsert_contact(target, ptr::null()); store_set_presence(target, 1, 0);
    if !CStr::from_ptr(target).to_str().unwrap_or("").contains("@g.us") { wa_upsert_pushname(target, notify); }
    store_inc_unread(target, 1);
    let mut dn = [0 as c_char; 128];
    let title = if store_get_contact_name(target, dn.as_mut_ptr(), 128) == 0 { dn.as_ptr() } else if !notify.is_null() && *notify != 0 { notify } else { target };
    wa_emit_notify(title, body);
}

unsafe fn handle_decrypted(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession, chat_jid: *const c_char, msg_id: *const c_char, sender: *const c_char, notify: *const c_char, ts: i64, pt: *const u8, pt_len: usize) {
    let (mut text, mut dest_jid, mut tid, mut act_arg) = ([0 as c_char; 2048], [0 as c_char; 128], [0 as c_char; 96], [0 as c_char; 256]);
    let (mut act, mut md) = (0 as c_int, core::mem::zeroed::<WaMediaDesc>());
    let dsm = signal_extract_device_sent_jid(pt, pt_len, dest_jid.as_mut_ptr(), 128) == 0;
    let is_self = (*sess).username != 0 && !sender.is_null() && {
        let rs = CStr::from_ptr(hist_resolve_jid(sender)).to_str().unwrap_or("");
        let me = (*sess).username.to_string();
        rs.strip_prefix(&me).map_or(false, |r| r.starts_with('@') || r.starts_with(':'))
    };
    let from_me = (dsm || is_self) as c_int;
    let target = if dsm { hist_resolve_jid(dest_jid.as_ptr()) } else { chat_jid };
    if signal_extract_msg_action(pt, pt_len, &mut act, tid.as_mut_ptr(), 96, act_arg.as_mut_ptr(), 256) == 0 && act >= 2 {
        if act == 2 { store_set_msg_reaction(tid.as_ptr(), act_arg.as_ptr()); } else { store_edit_msg(tid.as_ptr(), if act == 3 { act_arg.as_ptr() } else { c"[Pesan dihapus]".as_ptr() }); }
        wa_emit_refresh();
    } else if signal_extract_media_msg(pt, pt_len, &mut md) == 0 {
        const LBL: [&str; 7] = ["[Gambar]", "[Dokumen]", "[Audio]", "[Voice Note]", "[Video]", "[Stiker]", "[GIF]"];
        let t = if (0..=6).contains(&md.mtype) { md.mtype as usize } else { 1 };
        let (fn_s, cap_s) = (buf_str(&md.filename), buf_str(&md.caption));
        let cp = CString::new(if t == 1 && !fn_s.is_empty() { format!("[Dokumen] {fn_s}") } else if !cap_s.is_empty() { format!("{} {cap_s}", LBL[t]) } else { LBL[t].to_string() }).unwrap_or_default();
        if from_me == 0 { notify_in(target, notify, cp.as_ptr()); }
        store_add_message_ex(target, msg_id, from_me, ts, if from_me != 0 { 2 } else { 0 }, cp.as_ptr());
        wa_set_group_sender(target, msg_id, sender, notify, from_me); wa_download_media_async(msg_id, &md); wa_emit_refresh();
    } else if signal_decode_text_msg(pt, pt_len, text.as_mut_ptr(), 2048) == 0 {
        if from_me == 0 { notify_in(target, notify, text.as_ptr()); }
        store_add_message_ex(target, msg_id, from_me, ts, if from_me != 0 { 2 } else { 0 }, text.as_ptr()); wa_set_group_sender(target, msg_id, sender, notify, from_me);
        if act == 1 { store_set_msg_extra(msg_id, ptr::null(), if act_arg[0] != 0 { act_arg.as_ptr() } else if tid[0] != 0 { tid.as_ptr() } else { c"Pesan dibalas".as_ptr() }); }
        wa_emit_refresh();
    } else { let mut hn = core::mem::zeroed::<WaHistoryNotif>(); if signal_extract_history_notif(pt, pt_len, &mut hn) == 0 { wa_process_history_sync(&hn); } else if wa_handle_appstate_msg(pt, pt_len) == 0 { wa_request_appstate_sync(noise, ws); } }
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_incoming_message(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode, sess: *const WaSession) {
    let (from, msg_id, part, notify) = (wa_node_get_attr(node, c"from".as_ptr()), wa_node_get_attr(node, c"id".as_ptr()), wa_node_get_attr(node, c"participant".as_ptr()), wa_node_get_attr(node, c"notify".as_ptr()));
    let (ts_str, sender_pn, part_pn, sender) = (wa_node_get_attr(node, c"t".as_ptr()), wa_node_get_attr(node, c"sender_pn".as_ptr()), wa_node_get_attr(node, c"participant_pn".as_ptr()), if !part.is_null() { part } else { from });
    if from.is_null() || msg_id.is_null() || sender.is_null() { return; }
    let fs = CStr::from_ptr(from).to_str().unwrap_or(""); if fs.contains("status@broadcast") || fs.contains("@newsletter") { return; }
    let ts: i64 = if !ts_str.is_null() { CStr::from_ptr(ts_str).to_str().unwrap_or("0").parse().unwrap_or(0) } else { 0 };
    let chat_jid = if !sender_pn.is_null() && *sender_pn != 0 && part.is_null() { sender_pn } else { from };
    if !sender_pn.is_null() && *sender_pn != 0 && part.is_null() && CStr::from_ptr(from) != CStr::from_ptr(sender_pn) { hist_lid_add(from, sender_pn); }
    if !part.is_null() && !part_pn.is_null() && *part_pn != 0 { hist_lid_add(part, part_pn); }
    let mut any_ok = false;
    for i in 0..(*node).child_count {
        let enc = *(*node).children.add(i);
        if enc.is_null() || CStr::from_ptr((*enc).tag) != c"enc" || (*enc).content.is_null() || (*enc).content_len == 0 { continue; }
        let etype = wa_node_get_attr(enc, c"type".as_ptr()); if etype.is_null() { continue; }
        let es = CStr::from_ptr(etype).to_str().unwrap_or("");
        let (mut sig, mut sk, mut pt, mut pt_len, mut rc, mut is_sk, mut sig_key) = (core::mem::zeroed::<WaSignalSession>(), core::mem::zeroed::<WaSenderKey>(), ptr::null_mut(), 0usize, -1, false, sender);
        if es == "pkmsg" { rc = signal_decrypt_pkmsg(&mut sig, &(*sess).ident_kp, &(*sess).skey_kp, (*ptr::addr_of!(g_prekeys)).keys.as_ptr(), WA_PREKEY_COUNT, (*enc).content, (*enc).content_len, &mut pt, &mut pt_len); }
        else if es == "msg" {
            let alt = if !sender_pn.is_null() && *sender_pn != 0 { sender_pn } else { hist_resolve_jid(sender) };
            if session_load_sig(sender, &mut sig) != 0 && !alt.is_null() && *alt != 0 && CStr::from_ptr(alt) != CStr::from_ptr(sender) && session_load_sig(alt, &mut sig) == 0 { sig_key = alt; }
            if sig.has_recv_ratchet != 0 || sig.send_n > 0 || sig.recv_n > 0 || sig.pending_pkmsg != 0 { rc = signal_decrypt_msg(&mut sig, &(*sess).ident_kp, (*enc).content, (*enc).content_len, &mut pt, &mut pt_len); }
        } else if es == "skmsg" && session_load_sk(from, sender, &mut sk) == 0 { rc = signal_sk_decrypt(&mut sk, (*enc).content, (*enc).content_len, &mut pt, &mut pt_len); is_sk = true; }
        if rc == 0 {
            any_ok = true;
            if is_sk { session_save_sk(from, sender, &sk); } else { session_save_sig(sig_key, &sig); if !sender_pn.is_null() && *sender_pn != 0 && CStr::from_ptr(sig_key) != CStr::from_ptr(sender_pn) { session_save_sig(sender_pn, &sig); } }
            let mut sk_gid = [0 as c_char; 128]; if !is_sk && signal_sk_parse_dist(pt, pt_len, sk_gid.as_mut_ptr(), 128, &mut sk) == 0 { session_save_sk(sk_gid.as_ptr(), sender, &sk); }
            let eff = if !part_pn.is_null() && *part_pn != 0 { part_pn } else if !sender_pn.is_null() && *sender_pn != 0 { sender_pn } else { sender };
            handle_decrypted(noise, ws, sess, chat_jid, msg_id, eff, notify, ts, pt, pt_len); free(pt as *mut c_void);
        } else if es == "msg" { session_del_sig(sig_key); }
    }
    let rcpt = wa_node_new(c"receipt".as_ptr());
    wa_node_set_attr(rcpt, c"to".as_ptr(), from); wa_node_set_attr(rcpt, c"id".as_ptr(), msg_id); wa_node_set_attr(rcpt, c"type".as_ptr(), if any_ok { c"delivery".as_ptr() } else { c"retry".as_ptr() });
    if !part.is_null() { wa_node_set_attr(rcpt, c"participant".as_ptr(), part); }
    if !any_ok {
        let rt = wa_node_new(c"retry".as_ptr()); wa_node_set_attr(rt, c"count".as_ptr(), c"1".as_ptr()); wa_node_set_attr(rt, c"id".as_ptr(), msg_id); wa_node_set_attr(rt, c"v".as_ptr(), c"1".as_ptr());
        if !ts_str.is_null() { wa_node_set_attr(rt, c"t".as_ptr(), ts_str); }
        wa_node_add_child(rcpt, rt); wa_node_add_child(rcpt, wa_make_bin_node(c"registration".as_ptr(), (*sess).reg_id.to_be_bytes().as_ptr(), 4));
    }
    wa_send_node(noise, ws, rcpt); wa_node_free(rcpt);
}
