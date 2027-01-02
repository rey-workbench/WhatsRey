use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use std::sync::Mutex;
use crate::noise::{free, NoiseCtx};
use crate::signal::{encrypt::signal_encrypt, sender_key::{signal_sk_encode_dist, signal_sk_encrypt, signal_sk_keygen}, text::signal_encode_text_msg, WaSenderKey, WaSignalSession};
use crate::store::chat_messages::store_add_message_ex;
use crate::store::chat_state::buf_str;
use crate::store::session_io::{session_load_adv_acc, session_load_sig, session_load_sk, session_save_sig, session_save_sk};
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use super::devices::wa_md_get_devices;
use super::events::{wa_emit_refresh, wa_make_bin_node, wa_make_enc_to_node, wa_rand_u32, wa_send_node};
use super::group_meta::{wa_group_find, wa_send_group_meta, WaGrpCache};

static GRP_PEND: Mutex<Option<(String, String)>> = Mutex::new(None);

unsafe fn collect_targets(gc: &WaGrpCache, sess: &WaSession) -> Vec<CString> {
    let mut out = Vec::new();
    if gc.count == 0 { return out; }
    if sess.username != 0 && !buf_str(&gc.members[0]).contains("@lid") {
        if let Ok(c) = CString::new(format!("{}@s.whatsapp.net", sess.username)) { out.push(c); }
    }
    for i in 0..gc.count {
        if out.len() >= 128 { break; }
        let m = buf_str(&gc.members[i]);
        if let Ok(cm) = CString::new(m) {
            let mut devs = [[0 as c_char; 96]; 8];
            let dn = wa_md_get_devices(cm.as_ptr(), devs.as_mut_ptr(), 8);
            out.push(cm);
            for k in 0..dn {
                if out.len() >= 128 { break; }
                if let Ok(cd) = CString::new(buf_str(&devs[k])) { out.push(cd); }
            }
        }
    }
    out
}

unsafe fn send_group_now(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession, group_jid: *const c_char, text: *const c_char, fetch_missing: bool) {
    let gc = &*wa_group_find(group_jid);
    if gc.count == 0 && fetch_missing {
        let mut gp = GRP_PEND.lock().unwrap();
        if gp.is_none() { *gp = Some((CStr::from_ptr(group_jid).to_string_lossy().into_owned(), CStr::from_ptr(text).to_string_lossy().into_owned())); drop(gp); wa_send_group_meta(noise, ws, group_jid); return; }
    }
    let tgts = collect_targets(gc, &*sess);
    if fetch_missing && !tgts.is_empty() {
        let (iq, ky) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"key".as_ptr()));
        wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
        wa_node_set_attr(iq, c"xmlns".as_ptr(), c"encrypt".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"getkey_grp".as_ptr());
        for t in &tgts {
            let mut sig = core::mem::zeroed::<WaSignalSession>();
            if session_load_sig(t.as_ptr(), &mut sig) != 0 { let us = wa_node_new(c"user".as_ptr()); wa_node_set_attr(us, c"jid".as_ptr(), t.as_ptr()); wa_node_add_child(ky, us); }
        }
        if (*ky).child_count > 0 {
            let mut gp = GRP_PEND.lock().unwrap();
            if gp.is_none() { *gp = Some((CStr::from_ptr(group_jid).to_string_lossy().into_owned(), CStr::from_ptr(text).to_string_lossy().into_owned())); drop(gp); wa_node_add_child(iq, ky); wa_send_node(noise, ws, iq); wa_node_free(iq); return; }
        }
        wa_node_free(ky); wa_node_free(iq);
    }
    let mut sk = core::mem::zeroed::<WaSenderKey>();
    if session_load_sk(group_jid, c"me".as_ptr(), &mut sk) != 0 && signal_sk_keygen(&mut sk) != 0 { return; }
    let (mut pt, mut pt_len, mut ct, mut ct_len, mut dist, mut dlen) = (ptr::null_mut(), 0usize, ptr::null_mut(), 0usize, ptr::null_mut(), 0usize);
    if signal_encode_text_msg(text, &mut pt, &mut pt_len) != 0 { return; }
    let rc = signal_sk_encrypt(&mut sk, pt, pt_len, &mut ct, &mut ct_len); free(pt as *mut c_void);
    if rc != 0 { return; }
    session_save_sk(group_jid, c"me".as_ptr(), &sk);

    let mid = CString::new(format!("3EB0{:08X}", wa_rand_u32())).unwrap_or_default();
    let msg = wa_node_new(c"message".as_ptr());
    wa_node_set_attr(msg, c"id".as_ptr(), mid.as_ptr()); wa_node_set_attr(msg, c"to".as_ptr(), group_jid); wa_node_set_attr(msg, c"type".as_ptr(), c"text".as_ptr());
    let enc = wa_make_bin_node(c"enc".as_ptr(), ct, ct_len); free(ct as *mut c_void);
    wa_node_set_attr(enc, c"v".as_ptr(), c"2".as_ptr()); wa_node_set_attr(enc, c"type".as_ptr(), c"skmsg".as_ptr()); wa_node_add_child(msg, enc);
    let mut any_pk = false;
    if !tgts.is_empty() && signal_sk_encode_dist(&sk, group_jid, &mut dist, &mut dlen) == 0 {
        let parts = wa_node_new(c"participants".as_ptr());
        for t in &tgts {
            let (mut sig, mut dct, mut dcl, mut pk) = (core::mem::zeroed::<WaSignalSession>(), ptr::null_mut(), 0usize, 0);
            if session_load_sig(t.as_ptr(), &mut sig) == 0 && signal_encrypt(&mut sig, &(*sess).ident_kp, (*sess).reg_id, dist, dlen, &mut dct, &mut dcl, &mut pk) == 0 {
                session_save_sig(t.as_ptr(), &sig); wa_node_add_child(parts, wa_make_enc_to_node(t.as_ptr(), dct, dcl, pk));
                if pk != 0 { any_pk = true; } free(dct as *mut c_void);
            }
        }
        if (*parts).child_count > 0 { wa_node_add_child(msg, parts); } else { wa_node_free(parts); }
        free(dist as *mut c_void);
    }
    if any_pk { let mut abuf = [0u8; 1024]; let alen = session_load_adv_acc(abuf.as_mut_ptr(), 1024); if alen > 0 { wa_node_add_child(msg, wa_make_bin_node(c"device-identity".as_ptr(), abuf.as_ptr(), alen)); } }
    wa_send_node(noise, ws, msg); wa_node_free(msg);
    store_add_message_ex(group_jid, mid.as_ptr(), 1, 0, 1, text); wa_emit_refresh();
}

#[no_mangle] pub unsafe extern "C" fn wa_send_group_text(n: *mut NoiseCtx, w: *mut c_void, s: *const WaSession, g: *const c_char, t: *const c_char) { send_group_now(n, w, s, g, t, true); }
#[no_mangle]
pub unsafe extern "C" fn wa_group_flush_pending(n: *mut NoiseCtx, w: *mut c_void, s: *const WaSession, fetch_missing: c_int) {
    let pend = GRP_PEND.lock().unwrap().take();
    if let Some((g, t)) = pend {
        if let (Ok(cg), Ok(ct)) = (CString::new(g), CString::new(t)) { send_group_now(n, w, s, cg.as_ptr(), ct.as_ptr(), fetch_missing != 0); }
    }
}
