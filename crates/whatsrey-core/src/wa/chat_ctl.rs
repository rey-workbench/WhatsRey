use core::ffi::{c_char, c_int, c_void, CStr};
use std::ffi::CString;
use std::time::{SystemTime, UNIX_EPOCH};
use crate::noise::NoiseCtx;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use crate::wire::buf::{pb_buf_free, pb_write_bytes, pb_write_string, pb_write_u64, PbBuf};
use super::as_store::as_encrypt_rec;
use super::events::{wa_make_bin_node, wa_rand_u32, wa_send_node};

#[no_mangle]
pub unsafe extern "C" fn wa_send_block(noise: *mut NoiseCtx, ws: *mut c_void, jid: *const c_char, block: c_int) {
    if jid.is_null() || *jid == 0 { return; }
    let id = CString::new(format!("blk_{:08X}", wa_rand_u32())).unwrap_or_default();
    let (iq, it) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"item".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"blocklist".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), id.as_ptr());
    wa_node_set_attr(it, c"action".as_ptr(), if block != 0 { c"block".as_ptr() } else { c"unblock".as_ptr() });
    wa_node_set_attr(it, c"jid".as_ptr(), jid);
    wa_node_add_child(iq, it); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_ephemeral(noise: *mut NoiseCtx, ws: *mut c_void, jid: *const c_char, expiration: u32) {
    if jid.is_null() || *jid == 0 { return; }
    let (id, exp_s) = (CString::new(format!("eph_{:08X}", wa_rand_u32())).unwrap_or_default(), CString::new(expiration.to_string()).unwrap_or_default());
    let is_grp = CStr::from_ptr(jid).to_str().unwrap_or("").contains("@g.us");
    let (iq, ep) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"ephemeral".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), jid); wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), if is_grp { c"w:g2".as_ptr() } else { c"ephemeral".as_ptr() });
    wa_node_set_attr(iq, c"id".as_ptr(), id.as_ptr()); wa_node_set_attr(ep, c"expiration".as_ptr(), exp_s.as_ptr());
    wa_node_add_child(iq, ep); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_appstate_patch(noise: *mut NoiseCtx, ws: *mut c_void, kind: c_int, jid: *const c_char, msg_id: *const c_char, from_me: c_int, on: c_int) {
    if jid.is_null() || *jid == 0 { return; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let mid = if msg_id.is_null() { "" } else { CStr::from_ptr(msg_id).to_str().unwrap_or("") };
    let (mut act, mut val, mut idx_b, mut rec, mut mut_b, mut patch) = (PbBuf::new(), PbBuf::new(), PbBuf::new(), PbBuf::new(), PbBuf::new(), PbBuf::new());
    let col = if kind == 1 || kind == 3 { c"regular_high" } else { c"regular_low" };
    let ts = SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs()) * 1000;
    let idx = match kind {
        1 => { pb_write_u64(&mut act, 1, (on != 0) as u64); if on != 0 { pb_write_u64(&mut act, 2, ts + 8 * 3600 * 1000); } pb_write_bytes(&mut val, 4, act.data, act.len); format!("[\"mute\",\"{j}\"]") }
        2 => { pb_write_u64(&mut act, 1, (on != 0) as u64); pb_write_bytes(&mut val, 5, act.data, act.len); format!("[\"pin_v1\",\"{j}\"]") }
        3 if !mid.is_empty() => { pb_write_u64(&mut act, 1, (on != 0) as u64); pb_write_bytes(&mut val, 2, act.data, act.len); format!("[\"star\",\"{j}\",\"{mid}\",\"{}\",\"0\"]", (from_me != 0) as u8) }
        4 => { pb_write_u64(&mut act, 1, (on != 0) as u64); pb_write_bytes(&mut val, 17, act.data, act.len); format!("[\"archive\",\"{j}\"]") }
        _ => return,
    };
    let cidx = CString::new(idx).unwrap_or_default();
    pb_write_u64(&mut val, 1, ts); pb_write_string(&mut idx_b, 1, cidx.as_ptr()); pb_write_bytes(&mut idx_b, 2, val.data, val.len);
    pb_write_u64(&mut mut_b, 1, 0);
    if as_encrypt_rec(cidx.as_ptr(), idx_b.data, idx_b.len, &mut rec) == 0 { pb_write_bytes(&mut mut_b, 2, rec.data, rec.len); }
    else { pb_write_bytes(&mut mut_b, 2, idx_b.data, idx_b.len); }
    pb_write_bytes(&mut patch, 2, mut_b.data, mut_b.len);
    let id = CString::new(format!("asp_{:08X}", wa_rand_u32())).unwrap_or_default();
    let (iq, sy, cn) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"sync".as_ptr()), wa_node_new(c"collection".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"w:sync:app:state".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), id.as_ptr());
    wa_node_set_attr(cn, c"name".as_ptr(), col.as_ptr()); wa_node_set_attr(cn, c"return_snapshot".as_ptr(), c"false".as_ptr());
    wa_node_add_child(cn, wa_make_bin_node(c"patch".as_ptr(), patch.data, patch.len));
    wa_node_add_child(sy, cn); wa_node_add_child(iq, sy); wa_send_node(noise, ws, iq); wa_node_free(iq);
    for b in [&mut act, &mut val, &mut idx_b, &mut rec, &mut mut_b, &mut patch] { pb_buf_free(b); }
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_chat_ctl(n: *mut NoiseCtx, w: *mut c_void, jid: *const c_char, act: c_int, tid: *const c_char, fme: c_int, arg: *const c_char) {
    match act {
        6 => wa_send_appstate_patch(n, w, 1, jid, core::ptr::null(), 0, fme),
        7 => wa_send_ephemeral(n, w, jid, if arg.is_null() { 0 } else { CStr::from_ptr(arg).to_str().unwrap_or("0").parse().unwrap_or(0) }),
        8 => wa_send_block(n, w, jid, fme),
        9 => wa_send_appstate_patch(n, w, 4, jid, tid, fme, 1),
        10 if !jid.is_null() && !arg.is_null() && *arg != 0 && CStr::from_ptr(jid).to_str().unwrap_or("").contains("@g.us") => {
            let iq = wa_node_new(c"iq".as_ptr());
            let b = CStr::from_ptr(arg).to_bytes();
            wa_node_set_attr(iq, c"to".as_ptr(), jid); wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
            wa_node_set_attr(iq, c"xmlns".as_ptr(), c"w:g2".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"g2_sub".as_ptr());
            wa_node_add_child(iq, wa_make_bin_node(c"subject".as_ptr(), b.as_ptr(), b.len()));
            wa_send_node(n, w, iq); wa_node_free(iq);
        }
        _ => {}
    }
}
