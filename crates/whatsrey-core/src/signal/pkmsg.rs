use core::ffi::c_int;
use core::ptr;
use crate::noise::dh::noise_x25519_dh;
use crate::noise::NoiseKeypair;
use crate::wire::read::pb_read_varint;
use super::decrypt::signal_decrypt_msg;
use super::kdf::{sig_strip_05, signal_hkdf_info};
use super::{WaPrekey, WaSignalSession};

#[no_mangle]
pub unsafe extern "C" fn signal_decrypt_pkmsg(
    sess: *mut WaSignalSession, our_ident: *const NoiseKeypair, our_skey: *const NoiseKeypair,
    prekeys: *const WaPrekey, prekey_count: usize,
    pkt: *const u8, pkt_len: usize, pt_out: *mut *mut u8, pt_len: *mut usize,
) -> c_int {
    if pkt_len < 2 || (*pkt & 0x0F) != 3 { return -1; }
    let (buf, len) = (pkt.add(1), pkt_len - 1);
    let (mut pos, mut inner, mut inner_len) = (0usize, ptr::null(), 0usize);
    let (mut has_pk, mut pk_id) = (false, 0u32);
    let (mut base_pub, mut ident_pub) = ([0u8; 32], [0u8; 32]);

    while pos < len {
        let mut tag = 0u64;
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { return -1; }
        let (field, wire) = ((tag >> 3) as u32, (tag & 7) as u8);
        if wire == 0 {
            let mut v = 0u64;
            if pb_read_varint(buf, len, &mut pos, &mut v) != 0 { return -1; }
            if field == 1 { pk_id = v as u32; has_pk = true; }
        } else if wire == 2 {
            let mut blen = 0u64;
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { return -1; }
            if field == 2 { sig_strip_05(buf.add(pos), blen as usize, base_pub.as_mut_ptr()); }
            else if field == 3 { sig_strip_05(buf.add(pos), blen as usize, ident_pub.as_mut_ptr()); }
            else if field == 4 { inner = buf.add(pos); inner_len = blen as usize; }
            pos += blen as usize;
        } else { return -1; }
    }
    if inner.is_null() { return -1; }

    let mut found_pk: *const WaPrekey = ptr::null();
    if has_pk {
        for i in 0..prekey_count {
            if (*prekeys.add(i)).id == pk_id { found_pk = prekeys.add(i); break; }
        }
        if found_pk.is_null() { return -1; }
    }

    let (mut master, mut okm, mut mlen) = ([0xFFu8; 160], [0u8; 64], 32usize);
    if noise_x25519_dh((*our_skey).priv_key.as_ptr(), ident_pub.as_ptr(), master.as_mut_ptr().add(mlen)) != 0 { return -1; }
    mlen += 32;
    if noise_x25519_dh((*our_ident).priv_key.as_ptr(), base_pub.as_ptr(), master.as_mut_ptr().add(mlen)) != 0 { return -1; }
    mlen += 32;
    if noise_x25519_dh((*our_skey).priv_key.as_ptr(), base_pub.as_ptr(), master.as_mut_ptr().add(mlen)) != 0 { return -1; }
    mlen += 32;
    if !found_pk.is_null() {
        if noise_x25519_dh((*found_pk).kp.priv_key.as_ptr(), base_pub.as_ptr(), master.as_mut_ptr().add(mlen)) != 0 { return -1; }
        mlen += 32;
    }
    if signal_hkdf_info(ptr::null(), 0, master.as_ptr(), mlen, c"WhisperText".as_ptr(), okm.as_mut_ptr(), 64) != 0 { return -1; }

    ptr::write_bytes(sess, 0, 1);
    let s = &mut *sess;
    s.root_key.copy_from_slice(&okm[..32]);
    s.send_ratchet.priv_key = (*our_skey).priv_key;
    s.send_ratchet.pub_key = (*our_skey).pub_key;
    s.remote_ident = ident_pub;
    signal_decrypt_msg(sess, our_ident, inner, inner_len, pt_out, pt_len)
}
