use core::ffi::{c_int, c_void};
use core::ptr;
use crate::noise::NoiseCtx;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use crate::wire::read::{pb_read_varint, pb_skip_field};
use super::as_store::{as_key_count, as_put_key, as_save_keys};
use super::events::wa_send_node;

#[no_mangle]
pub unsafe extern "C" fn as_read_inner(buf: *const u8, len: usize, target_field: u32, out: *mut *const u8, out_len: *mut usize) -> c_int {
    let mut pos = 0usize;
    while pos < len {
        let mut tag = 0u64;
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { return -1; }
        let (field, wire) = ((tag >> 3) as u32, (tag & 7) as u8);
        if wire == 2 {
            let mut blen = 0u64;
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { return -1; }
            if field == target_field { *out = buf.add(pos); *out_len = blen as usize; return 0; }
            pos += blen as usize;
        } else if pb_skip_field(buf, len, &mut pos, wire) != 0 { return -1; }
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_appstate_msg(buf: *const u8, len: usize) -> c_int {
    if buf.is_null() || len == 0 { return -1; }
    let pad = *buf.add(len - 1) as usize;
    let unpadded = if (1..=16).contains(&pad) && pad <= len { len - pad } else { len };
    let (mut pmsg, mut ks, mut pmsg_len, mut ks_len, mut pos) = (ptr::null(), ptr::null(), 0usize, 0usize, 0usize);
    if as_read_inner(buf, unpadded, 12, &mut pmsg, &mut pmsg_len) != 0
        || as_read_inner(pmsg, pmsg_len, 7, &mut ks, &mut ks_len) != 0
    { return -1; }
    let mut added = 0;
    while pos < ks_len {
        let mut tag = 0u64;
        if pb_read_varint(ks, ks_len, &mut pos, &mut tag) != 0 { break; }
        if (tag & 7) == 2 && (tag >> 3) == 1 {
            let mut blen = 0u64;
            if pb_read_varint(ks, ks_len, &mut pos, &mut blen) != 0 || pos + blen as usize > ks_len { break; }
            let (mut kw, mut dw, mut id, mut data) = (ptr::null(), ptr::null(), ptr::null(), ptr::null());
            let (mut kwl, mut dwl, mut idl, mut dl) = (0usize, 0usize, 0usize, 0usize);
            if as_read_inner(ks.add(pos), blen as usize, 1, &mut kw, &mut kwl) == 0
                && as_read_inner(ks.add(pos), blen as usize, 2, &mut dw, &mut dwl) == 0
                && as_read_inner(kw, kwl, 1, &mut id, &mut idl) == 0 && idl > 0 && idl <= 16
                && as_read_inner(dw, dwl, 1, &mut data, &mut dl) == 0 && dl == 32
            { added += as_put_key(id, idl, data); }
            pos += blen as usize;
        } else if pb_skip_field(ks, ks_len, &mut pos, (tag & 7) as u8) != 0 { break; }
    }
    if added > 0 { as_save_keys(); 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn wa_request_appstate_sync(noise: *mut NoiseCtx, ws: *mut c_void) {
    if as_key_count() == 0 { return; }
    let (iq, sync, col) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"sync".as_ptr()), wa_node_new(c"collection".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr());
    wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"w:sync:app:state".as_ptr());
    wa_node_set_attr(iq, c"id".as_ptr(), c"appstate_1".as_ptr());
    wa_node_set_attr(col, c"name".as_ptr(), c"critical_unblock_low".as_ptr());
    wa_node_set_attr(col, c"version".as_ptr(), c"0".as_ptr());
    wa_node_set_attr(col, c"return_snapshot".as_ptr(), c"true".as_ptr());
    wa_node_add_child(sync, col); wa_node_add_child(iq, sync);
    wa_send_node(noise, ws, iq); wa_node_free(iq);
}
