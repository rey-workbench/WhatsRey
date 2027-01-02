use core::ffi::{c_uint, c_void, CStr};
use std::ffi::CString;
use crate::net::EVP_EncodeBlock;
use crate::noise::xeddsa::noise_xeddsa_sign;
use crate::noise::{EVP_sha256, HMAC, NoiseCtx};
use crate::proto::adv::{pb_decode_adv_hmac, pb_decode_adv_key_index, pb_decode_adv_signed, pb_encode_adv_signed_reply, WaAdvHmac, WaAdvSigned};
use crate::store::session_io::{session_save, session_save_adv_acc};
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_find_child, wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr};
use crate::wabinary::WaNode;
use crate::wire::buf::{pb_buf_free, pb_write_bytes, PbBuf};
use super::events::{wa_emit_qr, wa_emit_state, wa_send_node};

unsafe fn b64_32(src: &[u8; 32]) -> String {
    let mut out = [0u8; 64];
    let n = EVP_EncodeBlock(out.as_mut_ptr(), src.as_ptr(), 32) as usize;
    core::str::from_utf8(&out[..n]).unwrap_or("").to_string()
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_pair_device(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode, pd: *const WaNode, sess: *const WaSession) {
    let r = wa_node_find_child(pd, c"ref".as_ptr());
    if !r.is_null() && !(*r).content.is_null() && (*r).content_len > 0 {
        let rs = core::str::from_utf8(core::slice::from_raw_parts((*r).content, (*r).content_len.min(255))).unwrap_or("");
        let qr = format!("{rs},{},{},{}", b64_32(&(*sess).noise_kp.pub_key), b64_32(&(*sess).ident_kp.pub_key), b64_32(&(*sess).adv_secret));
        if let Ok(cqr) = CString::new(qr) { wa_emit_state(c"PAIRING".as_ptr(), core::ptr::null()); wa_emit_qr(cqr.as_ptr()); }
    }
    let iq_id = wa_node_get_attr(node, c"id".as_ptr());
    if !iq_id.is_null() {
        let ack = wa_node_new(c"iq".as_ptr());
        wa_node_set_attr(ack, c"to".as_ptr(), c"s.whatsapp.net".as_ptr());
        wa_node_set_attr(ack, c"type".as_ptr(), c"result".as_ptr()); wa_node_set_attr(ack, c"id".as_ptr(), iq_id);
        wa_send_node(noise, ws, ack); wa_node_free(ack);
    }
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_pair_success(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode, sess: *mut WaSession) {
    let ps = wa_node_find_child(node, c"pair-success".as_ptr());
    let (di, dev) = (wa_node_find_child(ps, c"device-identity".as_ptr()), wa_node_find_child(ps, c"device".as_ptr()));
    let (iq_id, jid) = (wa_node_get_attr(node, c"id".as_ptr()), wa_node_get_attr(dev, c"jid".as_ptr()));
    if di.is_null() || (*di).content.is_null() || dev.is_null() || iq_id.is_null() || jid.is_null() { return; }
    let mut adv_hmac = core::mem::zeroed::<WaAdvHmac>();
    if pb_decode_adv_hmac((*di).content, (*di).content_len, &mut adv_hmac) != 0 { return; }

    let mut hmsg = Vec::with_capacity(adv_hmac.details_len + 2);
    if adv_hmac.account_type == 1 { hmsg.extend_from_slice(&[6, 5]); }
    hmsg.extend_from_slice(core::slice::from_raw_parts(adv_hmac.details, adv_hmac.details_len));
    let (mut calc, mut hlen) = ([0u8; 32], 0 as c_uint);
    HMAC(EVP_sha256(), (*sess).adv_secret.as_ptr() as *const c_void, 32, hmsg.as_ptr(), hmsg.len(), calc.as_mut_ptr(), &mut hlen);
    if adv_hmac.hmac_len != 32 || core::slice::from_raw_parts(adv_hmac.hmac, 32) != calc { return; }

    let mut adv_s = core::mem::zeroed::<WaAdvSigned>();
    if pb_decode_adv_signed(adv_hmac.details, adv_hmac.details_len, &mut adv_s) != 0 { return; }
    let mut key_idx = 0u32;
    pb_decode_adv_key_index(adv_s.details, adv_s.details_len, &mut key_idx);

    let mut dmsg = Vec::with_capacity(2 + adv_s.details_len + 32 + adv_s.account_sig_key_len);
    dmsg.extend_from_slice(&[6, 1]);
    dmsg.extend_from_slice(core::slice::from_raw_parts(adv_s.details, adv_s.details_len));
    dmsg.extend_from_slice(&(*sess).ident_kp.pub_key);
    dmsg.extend_from_slice(core::slice::from_raw_parts(adv_s.account_sig_key, adv_s.account_sig_key_len));
    let mut dev_sig = [0u8; 64];
    if noise_xeddsa_sign((*sess).ident_kp.priv_key.as_ptr(), dmsg.as_ptr(), dmsg.len(), dev_sig.as_mut_ptr()) != 0 { return; }

    let (mut enc_acc, mut full_acc) = (PbBuf::new(), PbBuf::new());
    if pb_encode_adv_signed_reply(&adv_s, dev_sig.as_ptr(), &mut enc_acc) != 0 { pb_buf_free(&mut enc_acc); return; }
    pb_write_bytes(&mut full_acc, 1, adv_s.details, adv_s.details_len);
    pb_write_bytes(&mut full_acc, 2, adv_s.account_sig_key, adv_s.account_sig_key_len);
    pb_write_bytes(&mut full_acc, 3, adv_s.account_sig, adv_s.account_sig_len);
    pb_write_bytes(&mut full_acc, 4, dev_sig.as_ptr(), 64);
    session_save_adv_acc(full_acc.data, full_acc.len); pb_buf_free(&mut full_acc);

    let (iq, pds, di_out) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"pair-device-sign".as_ptr()), wa_node_new(c"device-identity".as_ptr()));
    let idx_s = CString::new(key_idx.to_string()).unwrap_or_default();
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"result".as_ptr());
    wa_node_set_attr(iq, c"id".as_ptr(), iq_id); wa_node_set_attr(di_out, c"key-index".as_ptr(), idx_s.as_ptr());
    (*di_out).content = enc_acc.data; (*di_out).content_len = enc_acc.len;
    wa_node_add_child(pds, di_out); wa_node_add_child(iq, pds); wa_send_node(noise, ws, iq); wa_node_free(iq);

    let js = CStr::from_ptr(jid).to_str().unwrap_or("");
    (*sess).username = js.split([':', '@']).next().unwrap_or("").parse().unwrap_or(0);
    (*sess).device = js.split(':').nth(1).and_then(|s| s.split('@').next()).and_then(|s| s.parse().ok()).unwrap_or(0);
    if session_save(sess) == 0 { wa_emit_state(c"CONNECTED".as_ptr(), jid); wa_emit_qr(c"".as_ptr()); }
}
