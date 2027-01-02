use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::noise::NoiseCtx;
use crate::signal::outbound::signal_init_outbound;
use crate::signal::WaSignalSession;
use crate::store::chat_contacts::{store_update_contact_name, store_upsert_contact};
use crate::store::chat_merge::store_merge_jid;
use crate::store::chat_state::set_buf;
use crate::store::session_io::session_save_sig;
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_find_child, wa_node_get_attr};
use crate::wabinary::WaNode;
use super::devices::wa_md_set_devices;
use super::events::{g_wa_pending, wa_emit_refresh};
use super::group::wa_group_flush_pending;
use super::lid::{hist_lid_add, hist_pn_to_lid};
use super::media_send::wa_send_media_file;
use super::tx_msg::{wa_resend_encrypted_text, wa_send_encrypted_text};

unsafe fn read_be_u(p: *const u8, len: usize) -> u32 {
    let mut v = 0u32;
    for i in 0..len.min(4) { v = (v << 8) | (*p.add(i) as u32); }
    v
}

unsafe fn init_sig_user(usr: *const WaNode, sess: *const WaSession, sig: *mut WaSignalSession) -> c_int {
    let (reg_n, id_n, skey_n, key_n) = (wa_node_find_child(usr, c"registration".as_ptr()), wa_node_find_child(usr, c"identity".as_ptr()), wa_node_find_child(usr, c"skey".as_ptr()), wa_node_find_child(usr, c"key".as_ptr()));
    let (sid_n, sval_n) = (wa_node_find_child(skey_n, c"id".as_ptr()), wa_node_find_child(skey_n, c"value".as_ptr()));
    if reg_n.is_null() || id_n.is_null() || (*id_n).content_len < 32 || sid_n.is_null() || sval_n.is_null() || (*sval_n).content_len < 32 { return -1; }
    let (mut has_pk, mut r_pkid, mut r_pkpub) = (0, 0u32, [0u8; 32]);
    if !key_n.is_null() {
        let (kid_n, kval_n) = (wa_node_find_child(key_n, c"id".as_ptr()), wa_node_find_child(key_n, c"value".as_ptr()));
        if !kid_n.is_null() && !kval_n.is_null() && (*kval_n).content_len >= 32 {
            has_pk = 1; r_pkid = read_be_u((*kid_n).content, (*kid_n).content_len);
            ptr::copy_nonoverlapping((*kval_n).content, r_pkpub.as_mut_ptr(), 32);
        }
    }
    signal_init_outbound(sig, &(*sess).ident_kp, read_be_u((*reg_n).content, (*reg_n).content_len), (*id_n).content,
        read_be_u((*sid_n).content, (*sid_n).content_len), (*sval_n).content, has_pk, r_pkid, r_pkpub.as_ptr())
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_getkey_result(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode, sess: *const WaSession) {
    let iq_id = wa_node_get_attr(node, c"id".as_ptr());
    let (is_self, is_grp) = (!iq_id.is_null() && CStr::from_ptr(iq_id) == c"getkey_self", !iq_id.is_null() && CStr::from_ptr(iq_id) == c"getkey_grp");
    let pend = &mut *ptr::addr_of_mut!(g_wa_pending);
    if !is_self && !is_grp && pend.active == 0 { return; }
    let lst = wa_node_find_child(node, c"list".as_ptr());
    if lst.is_null() { if !is_self && !is_grp { pend.active = 0; } return; }
    if is_self || is_grp {
        for i in 0..(*lst).child_count {
            let u = *(*lst).children.add(i);
            if u.is_null() || CStr::from_ptr((*u).tag) != c"user" { continue; }
            let uj = wa_node_get_attr(u, c"jid".as_ptr());
            let mut sig = core::mem::zeroed::<WaSignalSession>();
            if !uj.is_null() && init_sig_user(u, sess, &mut sig) == 0 { session_save_sig(uj, &sig); }
        }
        if is_grp { wa_group_flush_pending(noise, ws, sess, 0); }
        return;
    }
    let usr = wa_node_find_child(lst, c"user".as_ptr());
    let mut sig = core::mem::zeroed::<WaSignalSession>();
    if !usr.is_null() && init_sig_user(usr, sess, &mut sig) == 0 {
        if pend.is_media != 0 { wa_send_media_file(noise, ws, sess, pend.jid.as_ptr(), &mut sig, pend.filepath.as_ptr(), pend.is_ptt, pend.text.as_ptr()); }
        else if pend.resend_id[0] != 0 { wa_resend_encrypted_text(noise, ws, sess, pend.jid.as_ptr(), &mut sig, pend.resend_id.as_ptr(), pend.text.as_ptr()); }
        else { wa_send_encrypted_text(noise, ws, sess, pend.jid.as_ptr(), &mut sig, pend.text.as_ptr()); }
    }
    pend.active = 0;
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_usync_result(node: *const WaNode) {
    let lst = wa_node_find_child(wa_node_find_child(node, c"usync".as_ptr()), c"list".as_ptr());
    if lst.is_null() { return; }
    for i in 0..(*lst).child_count {
        let u = *(*lst).children.add(i); let jid = wa_node_get_attr(u, c"jid".as_ptr()); if jid.is_null() { continue; }
        let js = CStr::from_ptr(jid).to_str().unwrap_or("");
        let name = wa_node_get_attr(wa_node_find_child(wa_node_find_child(u, c"business".as_ptr()), c"verified_name".as_ptr()), c"name".as_ptr());
        let lid = wa_node_get_attr(wa_node_find_child(u, c"lid".as_ptr()), c"val".as_ptr());
        if !lid.is_null() && *lid != 0 && js.contains("@s.whatsapp.net") { hist_lid_add(lid, jid); store_merge_jid(lid, jid); }
        if !name.is_null() && *name != 0 { store_update_contact_name(jid, name); if !lid.is_null() { store_update_contact_name(lid, name); } }
        else if !lid.is_null() && js.contains("@s.whatsapp.net") { if let Ok(cpn) = CString::new(js.split('@').next().unwrap_or(js)) { store_upsert_contact(lid, cpn.as_ptr()); } }
        let dl = wa_node_find_child(wa_node_find_child(u, c"devices".as_ptr()), c"device-list".as_ptr());
        if !dl.is_null() && js.contains('@') {
            let (mut devs, mut dn) = ([[0 as c_char; 96]; 8], 0);
            let base = if !lid.is_null() && *lid != 0 { lid } else { let l = hist_pn_to_lid(jid); if !l.is_null() { l } else { jid } };
            let (user, dom) = CStr::from_ptr(base).to_str().unwrap_or("").split_once('@').unwrap_or(("", "s.whatsapp.net"));
            for k in 0..(*dl).child_count {
                if dn >= 8 { break; }
                let did = wa_node_get_attr(*(*dl).children.add(k), c"id".as_ptr());
                if !did.is_null() && CStr::from_ptr(did) != c"0" { set_buf(&mut devs[dn], &format!("{user}:{}@{dom}", CStr::from_ptr(did).to_str().unwrap_or(""))); dn += 1; }
            }
            if dn > 0 { wa_md_set_devices(jid, devs.as_ptr(), dn); }
        }
    }
    wa_emit_refresh();
}
