use core::ffi::{c_int, c_void};
use core::ptr;
use crate::noise::dh::{noise_x25519_dh, noise_x25519_keygen};
use crate::noise::NoiseKeypair;
use crate::wire::read::pb_read_varint;
use super::cbc::signal_aes_cbc_decrypt;
use super::kdf::{sig_chain_step, sig_compute_mac, sig_strip_05, signal_hkdf_info};
use super::{CRYPTO_memcmp, WaSignalSession};

unsafe fn parse_signal_msg_pb(
    buf: *const u8, len: usize, rat_pub: *mut u8, ctr_out: *mut u32,
    ct_out: *mut *const u8, ct_len_out: *mut usize,
) -> c_int {
    let (mut pos, mut got_rat, mut got_ct) = (0usize, false, false);
    *ctr_out = 0;
    while pos < len {
        let mut tag = 0u64;
        if pb_read_varint(buf, len, &mut pos, &mut tag) != 0 { return -1; }
        let (field, wire) = ((tag >> 3) as u32, (tag & 7) as u8);
        if wire == 0 {
            let mut v = 0u64;
            if pb_read_varint(buf, len, &mut pos, &mut v) != 0 { return -1; }
            if field == 2 { *ctr_out = v as u32; }
        } else if wire == 2 {
            let mut blen = 0u64;
            if pb_read_varint(buf, len, &mut pos, &mut blen) != 0 || pos + blen as usize > len { return -1; }
            if field == 1 { sig_strip_05(buf.add(pos), blen as usize, rat_pub); got_rat = true; }
            else if field == 4 { *ct_out = buf.add(pos); *ct_len_out = blen as usize; got_ct = true; }
            pos += blen as usize;
        } else { return -1; }
    }
    if got_rat && got_ct { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn signal_decrypt_msg(
    sess: *mut WaSignalSession, our_ident: *const NoiseKeypair,
    pkt: *const u8, pkt_len: usize, pt_out: *mut *mut u8, pt_len: *mut usize,
) -> c_int {
    if pkt_len < 10 || (*pkt & 0x0F) != 3 { return -1; }
    let s = &mut *sess;
    let (body_len, mut ct_len) = (pkt_len - 8, 0usize);
    let (mac, mut ct) = (pkt.add(body_len), ptr::null());
    let (mut rat_pub, mut ctr) = ([0u8; 32], 0u32);
    if parse_signal_msg_pb(pkt.add(1), body_len - 1, rat_pub.as_mut_ptr(), &mut ctr, &mut ct, &mut ct_len) != 0 {
        return -1;
    }

    if s.has_recv_ratchet == 0 || s.recv_ratchet_pub != rat_pub {
        let (mut dh, mut okm) = ([0u8; 32], [0u8; 64]);
        if noise_x25519_dh(s.send_ratchet.priv_key.as_ptr(), rat_pub.as_ptr(), dh.as_mut_ptr()) != 0 { return -1; }
        if signal_hkdf_info(s.root_key.as_ptr(), 32, dh.as_ptr(), 32, c"WhisperRatchet".as_ptr(), okm.as_mut_ptr(), 64) != 0 { return -1; }
        s.root_key.copy_from_slice(&okm[..32]);
        s.recv_chain.copy_from_slice(&okm[32..64]);
        s.recv_ratchet_pub = rat_pub;
        s.has_recv_ratchet = 1;
        s.recv_n = 0;

        s.prev_n = s.send_n; s.send_n = 0;
        if noise_x25519_keygen(&mut s.send_ratchet) != 0 { return -1; }
        if noise_x25519_dh(s.send_ratchet.priv_key.as_ptr(), rat_pub.as_ptr(), dh.as_mut_ptr()) != 0 { return -1; }
        if signal_hkdf_info(s.root_key.as_ptr(), 32, dh.as_ptr(), 32, c"WhisperRatchet".as_ptr(), okm.as_mut_ptr(), 64) != 0 { return -1; }
        s.root_key.copy_from_slice(&okm[..32]);
        s.send_chain.copy_from_slice(&okm[32..64]);
    }

    let (mut ck, mut mk, mut iv, mut exp_mac) = ([0u8; 32], [0u8; 32], [0u8; 16], [0u8; 8]);
    while s.recv_n <= ctr {
        if sig_chain_step(s.recv_chain.as_mut_ptr(), ck.as_mut_ptr(), mk.as_mut_ptr(), iv.as_mut_ptr()) != 0 { return -1; }
        s.recv_n += 1;
    }
    sig_compute_mac(mk.as_ptr(), s.remote_ident.as_ptr(), (*our_ident).pub_key.as_ptr(), pkt, body_len, exp_mac.as_mut_ptr());
    if CRYPTO_memcmp(mac as *const c_void, exp_mac.as_ptr() as *const c_void, 8) != 0 { return -1; }
    s.pending_pkmsg = 0;
    signal_aes_cbc_decrypt(ck.as_ptr(), iv.as_ptr(), ct, ct_len, pt_out, pt_len)
}
