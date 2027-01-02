use core::ffi::c_void;
use core::ptr;
use crate::noise::NoiseCtx;
use crate::store::chat_contacts::store_upsert_contact;
use crate::store::chat_messages::store_add_message_ex;
use crate::wabinary::node::{wa_node_add_child, wa_node_find_child, wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr};
use crate::wabinary::WaNode;
use super::events::{wa_emit_notify, wa_emit_refresh, wa_send_node};
use super::lid::hist_resolve_jid;

#[no_mangle]
pub unsafe extern "C" fn wa_handle_call_node(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode) {
    let (from, id) = (wa_node_get_attr(node, c"from".as_ptr()), wa_node_get_attr(node, c"id".as_ptr()));
    let offer = wa_node_find_child(node, c"offer".as_ptr());
    if !id.is_null() && !from.is_null() {
        let ack = wa_node_new(c"ack".as_ptr());
        wa_node_set_attr(ack, c"id".as_ptr(), id); wa_node_set_attr(ack, c"to".as_ptr(), from); wa_node_set_attr(ack, c"class".as_ptr(), c"call".as_ptr());
        wa_send_node(noise, ws, ack); wa_node_free(ack);
    }
    if offer.is_null() || from.is_null() { return; }
    let (cid, creator) = (wa_node_get_attr(offer, c"call-id".as_ptr()), wa_node_get_attr(offer, c"call-creator".as_ptr()));
    let rj = hist_resolve_jid(from);
    let is_vid = !wa_node_find_child(offer, c"video".as_ptr()).is_null();
    let txt = if is_vid { c"[Panggilan video tak terjawab]" } else { c"[Panggilan suara tak terjawab]" };
    store_upsert_contact(rj, ptr::null());
    store_add_message_ex(rj, if !cid.is_null() { cid } else if !id.is_null() { id } else { c"".as_ptr() }, 0, 0, 0, txt.as_ptr());
    let body = if is_vid { c"Panggilan video masuk (ditolak otomatis)" } else { c"Panggilan suara masuk (ditolak otomatis)" };
    wa_emit_notify(rj, body.as_ptr());
    wa_emit_refresh();
    if !cid.is_null() && !id.is_null() {
        let (call, rej) = (wa_node_new(c"call".as_ptr()), wa_node_new(c"reject".as_ptr()));
        wa_node_set_attr(call, c"to".as_ptr(), from); wa_node_set_attr(call, c"id".as_ptr(), id);
        wa_node_set_attr(rej, c"call-id".as_ptr(), cid);
        wa_node_set_attr(rej, c"call-creator".as_ptr(), if !creator.is_null() { creator } else { from });
        wa_node_set_attr(rej, c"count".as_ptr(), c"0".as_ptr());
        wa_node_add_child(call, rej); wa_send_node(noise, ws, call); wa_node_free(call);
    }
}
