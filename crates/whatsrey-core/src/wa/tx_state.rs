use core::ffi::{c_char, c_int, c_void, CStr};
use std::ffi::CString;
use crate::noise::NoiseCtx;
use crate::store::chat_actions::{store_get_unread_ids, store_update_msg_status};
use crate::store::chat_state::WA_STATUS_READ;
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use super::events::wa_send_node;

#[no_mangle]
pub unsafe extern "C" fn wa_send_read_receipts(noise: *mut NoiseCtx, ws: *mut c_void, jid: *const c_char) {
    if jid.is_null() || *jid == 0 { return; }
    let mut ids = [[0 as c_char; 64]; 8];
    let n = store_get_unread_ids(jid, ids.as_mut_ptr(), 8);
    for i in 0..n {
        let rcpt = wa_node_new(c"receipt".as_ptr());
        wa_node_set_attr(rcpt, c"to".as_ptr(), jid);
        wa_node_set_attr(rcpt, c"id".as_ptr(), ids[i].as_ptr());
        wa_node_set_attr(rcpt, c"type".as_ptr(), c"read".as_ptr());
        wa_send_node(noise, ws, rcpt); wa_node_free(rcpt);
        store_update_msg_status(ids[i].as_ptr(), WA_STATUS_READ);
    }
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_chatstate(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession, jid: *const c_char, composing: c_int) {
    if jid.is_null() || *jid == 0 || sess.is_null() || (*sess).username == 0 { return; }
    let me = CString::new(format!("{}:{}@s.whatsapp.net", (*sess).username, (*sess).device)).unwrap_or_default();
    let cs = wa_node_new(c"chatstate".as_ptr());
    wa_node_set_attr(cs, c"from".as_ptr(), me.as_ptr()); wa_node_set_attr(cs, c"to".as_ptr(), jid);
    wa_node_add_child(cs, wa_node_new(if composing != 0 { c"composing".as_ptr() } else { c"paused".as_ptr() }));
    wa_send_node(noise, ws, cs); wa_node_free(cs);
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_usync(noise: *mut NoiseCtx, ws: *mut c_void, jid: *const c_char) {
    let (iq, us, q) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"usync".as_ptr()), wa_node_new(c"query".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"usync".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"usync_1".as_ptr());
    wa_node_set_attr(us, c"sid".as_ptr(), c"1".as_ptr()); wa_node_set_attr(us, c"mode".as_ptr(), c"query".as_ptr());
    wa_node_set_attr(us, c"last".as_ptr(), c"true".as_ptr()); wa_node_set_attr(us, c"index".as_ptr(), c"0".as_ptr());
    wa_node_set_attr(us, c"context".as_ptr(), c"interactive".as_ptr());
    for t in [c"contact", c"status", c"business", c"lid"] { wa_node_add_child(q, wa_node_new(t.as_ptr())); }
    let dv = wa_node_new(c"devices".as_ptr()); wa_node_set_attr(dv, c"version".as_ptr(), c"2".as_ptr());
    wa_node_add_child(q, dv); wa_node_add_child(us, q);
    let (lst, u, ct) = (wa_node_new(c"list".as_ptr()), wa_node_new(c"user".as_ptr()), wa_node_new(c"contact".as_ptr()));
    wa_node_set_attr(u, c"jid".as_ptr(), jid); wa_node_set_attr(ct, c"type".as_ptr(), c"in".as_ptr());
    wa_node_add_child(u, ct); wa_node_add_child(lst, u); wa_node_add_child(us, lst); wa_node_add_child(iq, us);
    wa_send_node(noise, ws, iq); wa_node_free(iq);
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_pp_req(noise: *mut NoiseCtx, ws: *mut c_void, jid: *const c_char) {
    let j = if jid.is_null() { "" } else { CStr::from_ptr(jid).to_str().unwrap_or("") };
    let id = CString::new(format!("pp_{j}")).unwrap_or_default();
    let (iq, pic) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"picture".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"w:profile:picture".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), id.as_ptr());
    wa_node_set_attr(iq, c"target".as_ptr(), jid); wa_node_set_attr(pic, c"type".as_ptr(), c"preview".as_ptr());
    wa_node_set_attr(pic, c"query".as_ptr(), c"url".as_ptr());
    wa_node_add_child(iq, pic); wa_send_node(noise, ws, iq); wa_node_free(iq);
}
