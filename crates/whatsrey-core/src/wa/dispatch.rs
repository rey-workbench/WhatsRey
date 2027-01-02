use core::ffi::{c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::noise::NoiseCtx;
use crate::store::prekeys::{g_prekeys, session_clear, session_load_or_init_prekeys};
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_dump, wa_node_find_child, wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr};
use crate::wabinary::WaNode;
use super::{
    as_keys::wa_request_appstate_sync, as_sync::wa_handle_appstate_iq, devices::wa_md_ensure_self,
    events::{g_wa_pending, wa_emit_state, wa_send_node}, group::wa_group_flush_pending, group_meta::wa_handle_group_meta_iq,
    media_conn::{wa_handle_media_conn_iq, wa_request_media_conn}, pair::{wa_handle_pair_device, wa_handle_pair_success},
    pair_code::wa_handle_link_code_notif, prefetch::wa_prefetch_start, rx_call::wa_handle_call_node,
    rx_iq::{wa_handle_getkey_result, wa_handle_usync_result}, rx_msg::wa_handle_incoming_message,
    rx_pp::wa_handle_pp_result, rx_presence::wa_handle_presence_node, rx_receipt::wa_handle_receipt_node, tx_msg::wa_upload_prekeys,
};

unsafe fn handle_success(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode, sess: *const WaSession) {
    let jid = CString::new(format!("{}:{}@s.whatsapp.net", (*sess).username, (*sess).device)).unwrap_or_default();
    wa_emit_state(c"CONNECTED".as_ptr(), jid.as_ptr());
    session_load_or_init_prekeys();
    if (*ptr::addr_of!(g_prekeys)).uploaded == 0 { wa_upload_prekeys(noise, ws, sess); }
    let iq = wa_node_new(c"iq".as_ptr());
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"passive".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"active_1".as_ptr());
    wa_node_add_child(iq, wa_node_new(c"active".as_ptr())); wa_send_node(noise, ws, iq); wa_node_free(iq);
    let pr = wa_node_new(c"presence".as_ptr());
    wa_node_set_attr(pr, c"type".as_ptr(), c"available".as_ptr()); wa_node_set_attr(pr, c"name".as_ptr(), c"WhatsRey".as_ptr());
    wa_send_node(noise, ws, pr); wa_node_free(pr);
    wa_request_appstate_sync(noise, ws); wa_request_media_conn(noise, ws);
    wa_md_ensure_self(noise, ws, sess, wa_node_get_attr(node, c"lid".as_ptr())); wa_prefetch_start();
}

unsafe fn handle_stanza_ack(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode, sess: *const WaSession) {
    let (id, from, stype, part) = (wa_node_get_attr(node, c"id".as_ptr()), wa_node_get_attr(node, c"from".as_ptr()), wa_node_get_attr(node, c"type".as_ptr()), wa_node_get_attr(node, c"participant".as_ptr()));
    if !id.is_null() && !from.is_null() {
        let ack = wa_node_new(c"ack".as_ptr());
        wa_node_set_attr(ack, c"id".as_ptr(), id); wa_node_set_attr(ack, c"to".as_ptr(), from); wa_node_set_attr(ack, c"class".as_ptr(), (*node).tag);
        if !stype.is_null() { wa_node_set_attr(ack, c"type".as_ptr(), stype); }
        if !part.is_null() { wa_node_set_attr(ack, c"participant".as_ptr(), part); }
        wa_send_node(noise, ws, ack); wa_node_free(ack);
    }
    if CStr::from_ptr((*node).tag) == c"notification" && !stype.is_null() {
        let st = CStr::from_ptr(stype).to_str().unwrap_or("");
        if st == "encrypt" { wa_upload_prekeys(noise, ws, sess); }
        else if st == "server_sync" {
            for i in 0..(*node).child_count {
                let cn = wa_node_get_attr(*(*node).children.add(i), c"name".as_ptr());
                if !cn.is_null() && CStr::from_ptr(cn) == c"critical_unblock_low" { wa_request_appstate_sync(noise, ws); break; }
            }
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_node(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode, sess: *mut WaSession) -> c_int {
    wa_node_dump(node, 0);
    let tag = CStr::from_ptr((*node).tag).to_str().unwrap_or("");
    if tag == "failure" {
        let r = wa_node_get_attr(node, c"reason".as_ptr());
        let rs = if r.is_null() { "" } else { CStr::from_ptr(r).to_str().unwrap_or("") };
        if rs == "401" || rs == "403" { let had = (*sess).username != 0; session_clear(); wa_emit_state(if had { c"RESET".as_ptr() } else { c"DISCONNECTED".as_ptr() }, if had { c"logged out, re-pairing".as_ptr() } else { c"rejected during pairing".as_ptr() }); return if had { 1 } else { 2 }; }
        wa_emit_state(c"DISCONNECTED".as_ptr(), if rs == "405" { c"client outdated (405)".as_ptr() } else { c"login failed".as_ptr() }); return 2;
    }
    if tag == "stream:error" {
        let (code, ctype) = (wa_node_get_attr(node, c"code".as_ptr()), wa_node_get_attr(wa_node_find_child(node, c"conflict".as_ptr()), c"type".as_ptr()));
        if (!code.is_null() && CStr::from_ptr(code) == c"401") || (!ctype.is_null() && CStr::from_ptr(ctype) == c"device_removed") {
            let had = (*sess).username != 0; session_clear(); wa_emit_state(if had { c"RESET".as_ptr() } else { c"DISCONNECTED".as_ptr() }, if had { c"device removed, re-pairing".as_ptr() } else { c"rejected during pairing".as_ptr() }); return if had { 1 } else { 2 };
        }
        return 1;
    }
    if tag == "success" { handle_success(noise, ws, node, sess); return 0; }
    let pd = wa_node_find_child(node, c"pair-device".as_ptr()); if !pd.is_null() { wa_handle_pair_device(noise, ws, node, pd, sess); return 0; }
    if !wa_node_find_child(node, c"pair-success".as_ptr()).is_null() { wa_handle_pair_success(noise, ws, node, sess); return 0; }
    if tag == "message" { wa_handle_incoming_message(noise, ws, node, sess); return 0; }
    if tag == "presence" || tag == "chatstate" { wa_handle_presence_node(node); return 0; }
    if tag == "ack" { wa_handle_receipt_node(node); return 0; }
    if tag == "call" { wa_handle_call_node(noise, ws, node); return 0; }
    if tag == "notification" || tag == "receipt" {
        if tag == "receipt" { wa_handle_receipt_node(node); }
        if !wa_node_find_child(node, c"link_code_companion_reg".as_ptr()).is_null() { wa_handle_link_code_notif(noise, ws, node, sess); }
        handle_stanza_ack(noise, ws, node, sess); return 0;
    }
    if tag == "iq" {
        let (xmlns, ty, iq_id) = (wa_node_get_attr(node, c"xmlns".as_ptr()), wa_node_get_attr(node, c"type".as_ptr()), wa_node_get_attr(node, c"id".as_ptr()));
        let (ts, id_s) = (if ty.is_null() { "" } else { CStr::from_ptr(ty).to_str().unwrap_or("") }, if iq_id.is_null() { "" } else { CStr::from_ptr(iq_id).to_str().unwrap_or("") });
        if ts == "error" {
            if id_s == "getkey_1" { (*ptr::addr_of_mut!(g_wa_pending)).active = 0; }
            else if id_s == "getkey_grp" { wa_group_flush_pending(noise, ws, sess, 0); }
            else if id_s.starts_with("gmeta_") { wa_handle_group_meta_iq(node); wa_group_flush_pending(noise, ws, sess, 0); }
        } else if ts == "result" {
            if id_s.starts_with("getkey_") { wa_handle_getkey_result(noise, ws, node, sess); } else if id_s == "usync_1" { wa_handle_usync_result(node); }
            else if id_s.starts_with("pp_") { wa_handle_pp_result(node, iq_id.add(3)); } else if id_s.starts_with("gmeta_") { wa_handle_group_meta_iq(node); wa_group_flush_pending(noise, ws, sess, 1); }
            else if id_s == "appstate_1" { wa_handle_appstate_iq(node); } else if id_s == "mconn_1" { wa_handle_media_conn_iq(node); }
        } else if ts == "get" && !xmlns.is_null() && CStr::from_ptr(xmlns) == c"urn:xmpp:ping" && !iq_id.is_null() {
            let pong = wa_node_new(c"iq".as_ptr()); wa_node_set_attr(pong, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(pong, c"type".as_ptr(), c"result".as_ptr()); wa_node_set_attr(pong, c"id".as_ptr(), iq_id); wa_send_node(noise, ws, pong); wa_node_free(pong);
        }
    }
    0
}
