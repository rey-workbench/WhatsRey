use core::ffi::{c_char, c_int, c_void, CStr};
use std::ffi::CString;
use std::sync::atomic::{AtomicU32, Ordering};
use crate::noise::NoiseCtx;
use crate::store::chat_presence::store_set_presence;
use crate::wabinary::node::{wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr};
use crate::wabinary::WaNode;
use super::events::{wa_emit_refresh, wa_send_node};
use super::lid::hist_resolve_jid;

static PRES_SEQ: AtomicU32 = AtomicU32::new(1);

#[no_mangle]
pub unsafe extern "C" fn wa_send_presence_subscribe(noise: *mut NoiseCtx, ws: *mut c_void, jid: *const c_char) {
    if jid.is_null() || *jid == 0 { return; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    if j.contains("@g.us") { return; }
    let n = wa_node_new(c"presence".as_ptr());
    if j == "available" || j == "unavailable" {
        wa_node_set_attr(n, c"type".as_ptr(), jid);
        if j.starts_with('a') { wa_node_set_attr(n, c"name".as_ptr(), c"WhatsRey".as_ptr()); }
    } else {
        let id = CString::new(format!("pres_{}", PRES_SEQ.fetch_add(1, Ordering::Relaxed))).unwrap_or_default();
        wa_node_set_attr(n, c"to".as_ptr(), jid);
        wa_node_set_attr(n, c"type".as_ptr(), c"subscribe".as_ptr());
        wa_node_set_attr(n, c"id".as_ptr(), id.as_ptr());
    }
    wa_send_node(noise, ws, n);
    wa_node_free(n);
}

unsafe fn save_pres_both(from: *const c_char, state: c_int, last_seen: i64) {
    store_set_presence(from, state, last_seen);
    let res = hist_resolve_jid(from);
    if !res.is_null() && CStr::from_ptr(res) != CStr::from_ptr(from) { store_set_presence(res, state, last_seen); }
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_presence_node(node: *const WaNode) {
    let from = wa_node_get_attr(node, c"from".as_ptr());
    if from.is_null() || *from == 0 { return; }
    let tag = CStr::from_ptr((*node).tag).to_str().unwrap_or("");
    if tag == "presence" {
        let ty = wa_node_get_attr(node, c"type".as_ptr());
        let last = wa_node_get_attr(node, c"last".as_ptr());
        let state = if !ty.is_null() && CStr::from_ptr(ty) == c"unavailable" { 2 } else { 1 };
        let last_seen = if !last.is_null() {
            let ls = CStr::from_ptr(last).to_str().unwrap_or("");
            if ls == "deny" { -1 } else { ls.parse::<i64>().unwrap_or(0) }
        } else { 0 };
        save_pres_both(from, state, last_seen);
        wa_emit_refresh();
    } else if tag == "chatstate" && (*node).child_count > 0 && !(*(*node).children).is_null() {
        let ch = *(*node).children;
        let ctag = CStr::from_ptr((*ch).tag).to_str().unwrap_or("");
        if ctag == "composing" {
            let media = wa_node_get_attr(ch, c"media".as_ptr());
            let st = if !media.is_null() && CStr::from_ptr(media) == c"audio" { 4 } else { 3 };
            save_pres_both(from, st, 0);
        } else if ctag == "paused" {
            save_pres_both(from, 1, 0);
        }
        wa_emit_refresh();
    }
}
