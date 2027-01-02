use core::ffi::{c_char, CStr};
use std::ffi::CString;
use std::sync::Mutex;
use crate::store::chat_actions::store_update_msg_status;
use crate::store::chat_contacts::{store_begin_batch, store_end_batch};
use crate::store::session_io::session_del_sig;
use crate::wabinary::node::{wa_node_find_child, wa_node_get_attr};
use crate::wabinary::WaNode;
use super::devices::wa_md_add_device;
use super::events::wa_emit_refresh;
use super::lid::hist_resolve_jid;
use super::outbox::wa_on_ui_action;

static LAST_TX: Mutex<(String, String, String)> = Mutex::new((String::new(), String::new(), String::new()));

#[no_mangle]
pub unsafe extern "C" fn wa_note_tx(id: *const c_char, jid: *const c_char, text: *const c_char) {
    let mut g = LAST_TX.lock().unwrap();
    g.0 = if id.is_null() { String::new() } else { CStr::from_ptr(id).to_string_lossy().into_owned() };
    g.1 = if jid.is_null() { String::new() } else { CStr::from_ptr(jid).to_string_lossy().into_owned() };
    g.2 = if text.is_null() { String::new() } else { CStr::from_ptr(text).to_string_lossy().into_owned() };
}

unsafe fn handle_retry_receipt(node: *const WaNode) {
    let (from, part, id) = (wa_node_get_attr(node, c"from".as_ptr()), wa_node_get_attr(node, c"participant".as_ptr()), wa_node_get_attr(node, c"id".as_ptr()));
    if from.is_null() { return; }
    let tgt = if !part.is_null() && *part != 0 { part } else { from };
    session_del_sig(tgt);
    let rj = hist_resolve_jid(tgt);
    if !rj.is_null() && CStr::from_ptr(rj) != CStr::from_ptr(tgt) { session_del_sig(rj); }
    let rt = wa_node_find_child(node, c"retry".as_ptr());
    let cnt: i32 = if !rt.is_null() {
        let cs = wa_node_get_attr(rt, c"count".as_ptr());
        if !cs.is_null() { CStr::from_ptr(cs).to_str().unwrap_or("1").parse().unwrap_or(1) } else { 1 }
    } else { 1 };
    if !id.is_null() && cnt <= 2 {
        let ids = CStr::from_ptr(id).to_str().unwrap_or("");
        let resend = {
            let mut g = LAST_TX.lock().unwrap();
            if !g.0.is_empty() && g.0 == ids { let r = (g.1.clone(), g.0.clone(), g.2.clone()); g.0.clear(); Some(r) } else { None }
        };
        if let Some((j, i, t)) = resend {
            if let (Ok(cj), Ok(ci), Ok(ct)) = (CString::new(j), CString::new(i), CString::new(t)) {
                session_del_sig(cj.as_ptr());
                wa_on_ui_action(cj.as_ptr(), -1, ci.as_ptr(), 0, ct.as_ptr());
            }
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_receipt_node(node: *const WaNode) {
    if node.is_null() { return; }
    let tag = CStr::from_ptr((*node).tag).to_str().unwrap_or("");
    let status = if tag == "ack" {
        let cls = wa_node_get_attr(node, c"class".as_ptr());
        if cls.is_null() || CStr::from_ptr(cls) != c"message" { return; }
        2
    } else if tag == "receipt" {
        let from = wa_node_get_attr(node, c"from".as_ptr());
        if !from.is_null() {
            let fs = CStr::from_ptr(from).to_str().unwrap_or("");
            if let (Some(c), Some(a)) = (fs.find(':'), fs.find('@')) {
                if c < a { if let Ok(cb) = CString::new(format!("{}{}", &fs[..c], &fs[a..])) { wa_md_add_device(hist_resolve_jid(cb.as_ptr()), from); } }
            }
        }
        let rt = wa_node_get_attr(node, c"type".as_ptr());
        let rts = if rt.is_null() { "" } else { CStr::from_ptr(rt).to_str().unwrap_or("") };
        if rts == "retry" { handle_retry_receipt(node); }
        match rts { "" | "delivery" => 3, "read" | "read-self" => 4, "played" => 5, "sender" | "retry" => 2, _ => 0 }
    } else { 0 };
    if status <= 0 { return; }
    let mut changed = 0;
    let id = wa_node_get_attr(node, c"id".as_ptr());
    if !id.is_null() && *id != 0 { changed |= store_update_msg_status(id, status); }
    let lst = wa_node_find_child(node, c"list".as_ptr());
    if !lst.is_null() {
        store_begin_batch();
        for i in 0..(*lst).child_count {
            let iid = wa_node_get_attr(*(*lst).children.add(i), c"id".as_ptr());
            if !iid.is_null() && *iid != 0 { changed |= store_update_msg_status(iid, status); }
        }
        store_end_batch();
    }
    if changed != 0 { wa_emit_refresh(); }
}
