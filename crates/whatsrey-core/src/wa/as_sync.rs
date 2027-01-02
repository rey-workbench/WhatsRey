use core::ffi::c_void;
use core::ptr;
use std::ffi::CString;
use crate::net::http::tls_http_get;
use crate::noise::free;
use crate::signal::cbc::{signal_aes_cbc_decrypt, signal_decrypt_media};
use crate::signal::kdf::signal_hkdf_info;
use crate::store::chat_contacts::{store_begin_batch, store_end_batch, store_update_contact_name};
use crate::store::chat_merge::store_merge_jid;
use crate::wabinary::node::wa_node_find_child;
use crate::wabinary::WaNode;
use crate::wire::read::{pb_read_varint, pb_skip_field};
use super::as_keys::as_read_inner;
use super::as_store::as_find_key;
use super::events::wa_emit_refresh;

unsafe fn parse_contact_action(buf: *const u8, len: usize, idx_jid: &str) {
    let (mut full, mut first, mut lid, mut pn, mut pos) = (String::new(), String::new(), String::new(), String::new(), 0usize);
    while pos < len {
        let (mut tag, mut blen) = (0u64, 0u64);
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { break; }
        let (f, w) = ((tag >> 3) as u32, (tag & 7) as u8);
        if w == 2 && matches!(f, 1 | 2 | 3 | 5) {
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { break; }
            let s = core::str::from_utf8(core::slice::from_raw_parts(buf.add(pos), (blen as usize).min(127))).unwrap_or("").to_string();
            match f { 1 => full = s, 2 => first = s, 3 => lid = s, _ => pn = s }
            pos += blen as usize;
        } else if pb_skip_field(buf, len, &mut pos, w) != 0 { break; }
    }
    let name = if !full.is_empty() { &full } else { &first };
    if name.is_empty() { return; }
    if !lid.is_empty() && !lid.contains('@') { lid.push_str("@lid"); }
    if !pn.is_empty() && !pn.contains('@') { pn.push_str("@s.whatsapp.net"); }
    let tp = if !pn.is_empty() { Some(pn.as_str()) } else if idx_jid.contains("@s.whatsapp.net") { Some(idx_jid) } else { None };
    if !lid.is_empty() { if let Some(t) = tp { if let (Ok(cl), Ok(cp)) = (CString::new(lid.as_str()), CString::new(t)) { store_merge_jid(cl.as_ptr(), cp.as_ptr()); } } }
    let Ok(cn) = CString::new(name.as_str()) else { return; };
    for j in [idx_jid, lid.as_str(), pn.as_str()] { if !j.is_empty() { if let Ok(cj) = CString::new(j) { store_update_contact_name(cj.as_ptr(), cn.as_ptr()); } } }
}

unsafe fn process_syncd_record(buf: *const u8, len: usize) {
    let (mut vw, mut kw, mut blob, mut kid, mut idx, mut sval, mut ca) = (ptr::null(), ptr::null(), ptr::null(), ptr::null(), ptr::null(), ptr::null(), ptr::null());
    let (mut vwl, mut kwl, mut bl, mut kl, mut pt_len, mut il, mut sl, mut cl) = (0, 0, 0, 0, 0, 0, 0, 0);
    if as_read_inner(buf, len, 2, &mut vw, &mut vwl) != 0 || as_read_inner(buf, len, 3, &mut kw, &mut kwl) != 0
        || as_read_inner(vw, vwl, 1, &mut blob, &mut bl) != 0 || bl <= 48 || as_read_inner(kw, kwl, 1, &mut kid, &mut kl) != 0 { return; }
    let (kdata, mut okm, mut pt) = (as_find_key(kid, kl), [0u8; 96], ptr::null_mut());
    if kdata.is_null() || signal_hkdf_info(ptr::null(), 0, kdata, 32, c"WhatsApp Mutation Keys".as_ptr(), okm.as_mut_ptr(), 96) != 0
        || signal_aes_cbc_decrypt(okm.as_ptr().add(32), blob, blob.add(16), bl - 48, &mut pt, &mut pt_len) != 0 { return; }
    if as_read_inner(pt, pt_len, 1, &mut idx, &mut il) == 0 && as_read_inner(pt, pt_len, 2, &mut sval, &mut sl) == 0
        && as_read_inner(sval, sl, 3, &mut ca, &mut cl) == 0 && il >= 14 {
        if let Some(rest) = core::str::from_utf8(core::slice::from_raw_parts(idx, il)).unwrap_or("").strip_prefix("[\"contact\",\"") {
            let raw = rest.split('"').next().unwrap_or("");
            if !raw.is_empty() { parse_contact_action(ca, cl, &if raw.contains('@') { raw.to_string() } else { format!("{raw}@s.whatsapp.net") }); }
        }
    }
    free(pt as *mut c_void);
}

unsafe fn process_blob(buf: *const u8, len: usize, is_patch: bool) {
    let (mut mkey, mut dpath, mut snap, mut snap_len) = (ptr::null(), ptr::null(), buf, len);
    let (mut mkl, mut dpl, mut dl, mut dl_len, mut dec, mut dec_len) = (0, 0, ptr::null_mut(), 0, ptr::null_mut(), 0);
    if !is_patch && as_read_inner(buf, len, 1, &mut mkey, &mut mkl) == 0 && mkl == 32
        && as_read_inner(buf, len, 2, &mut dpath, &mut dpl) == 0 && dpl > 0 && dpl < 255
    {
        let Ok(cp) = CString::new(core::slice::from_raw_parts(dpath, dpl)) else { return; };
        if tls_http_get(c"mmg.whatsapp.net".as_ptr(), 443, cp.as_ptr(), &mut dl, &mut dl_len) != 0 { return; }
        let ok = signal_decrypt_media(dl, dl_len, mkey, c"WhatsApp App State Keys".as_ptr(), &mut dec, &mut dec_len) == 0;
        free(dl as *mut c_void); if !ok { return; }
        snap = dec; snap_len = dec_len;
    }
    let mut pos = 0usize;
    while pos < snap_len {
        let (mut tag, mut blen) = (0u64, 0u64);
        if pb_read_varint(snap, snap_len, &mut pos, &mut tag) != 0 { break; }
        if (tag & 7) == 2 && (tag >> 3) == 2 {
            if pb_read_varint(snap, snap_len, &mut pos, &mut blen) != 0 || pos + blen as usize > snap_len { break; }
            if is_patch { let (mut rec, mut rl) = (ptr::null(), 0usize); if as_read_inner(snap.add(pos), blen as usize, 2, &mut rec, &mut rl) == 0 { process_syncd_record(rec, rl); } }
            else { process_syncd_record(snap.add(pos), blen as usize); }
            pos += blen as usize;
        } else if pb_skip_field(snap, snap_len, &mut pos, (tag & 7) as u8) != 0 { break; }
    }
    free(dec as *mut c_void);
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_appstate_iq(node: *const WaNode) {
    let col = wa_node_find_child(wa_node_find_child(node, c"sync".as_ptr()), c"collection".as_ptr());
    if col.is_null() { return; }
    store_begin_batch();
    let snap = wa_node_find_child(col, c"snapshot".as_ptr());
    if !snap.is_null() && !(*snap).content.is_null() && (*snap).content_len > 0 { process_blob((*snap).content, (*snap).content_len, false); }
    let patches = wa_node_find_child(col, c"patches".as_ptr());
    if !patches.is_null() {
        for i in 0..(*patches).child_count {
            let c = *(*patches).children.add(i);
            if !c.is_null() && !(*c).content.is_null() && (*c).content_len > 0 { process_blob((*c).content, (*c).content_len, true); }
        }
    }
    store_end_batch(); wa_emit_refresh();
}
