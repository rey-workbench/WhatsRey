use core::ffi::{c_char, c_int, c_uint, c_void};
use core::ptr;
use crate::noise::dh::noise_x25519_keygen;
use crate::noise::xeddsa::noise_xeddsa_sign;
use crate::noise::{free, EVP_sha256, HMAC, NoiseKeypair, RAND_bytes};
use crate::wire::buf::{pb_buf_append, pb_buf_free, pb_write_bytes, pb_write_string, pb_write_u32, PbBuf};
use crate::wire::read::{pb_read_str, pb_read_sub, pb_read_tag, pb_read_varint, pb_skip_field};
use super::cbc::{sig_aes_cbc_encrypt, signal_aes_cbc_decrypt};
use super::kdf::{sig_strip_05, signal_hkdf_info};
use super::WaSenderKey;

unsafe fn sk_step(ck: *mut u8, iv: *mut u8, key: *mut u8) {
    let (b1, b2, mut seed, mut okm, mut sl) = (1u8, 2u8, [0u8; 32], [0u8; 48], 32 as c_uint);
    HMAC(EVP_sha256(), ck as *const c_void, 32, &b1, 1, seed.as_mut_ptr(), &mut sl);
    HMAC(EVP_sha256(), ck as *const c_void, 32, &b2, 1, ck, &mut sl);
    if signal_hkdf_info(ptr::null(), 0, seed.as_ptr(), 32, c"WhisperGroup".as_ptr(), okm.as_mut_ptr(), 48) == 0 {
        ptr::copy_nonoverlapping(okm.as_ptr(), iv, 16);
        ptr::copy_nonoverlapping(okm.as_ptr().add(16), key, 32);
    }
}

#[no_mangle]
pub unsafe extern "C" fn signal_sk_keygen(sk: *mut WaSenderKey) -> c_int {
    ptr::write_bytes(sk, 0, 1); let mut kp = NoiseKeypair { priv_key: [0; 32], pub_key: [0; 32] }; let s = &mut *sk;
    if RAND_bytes(&mut s.key_id as *mut u32 as *mut u8, 4) != 1 || RAND_bytes(s.chain_key.as_mut_ptr(), 32) != 1 || noise_x25519_keygen(&mut kp) != 0 { return -1; }
    s.key_id &= 0x7FFF_FFFF; s.sig_pub = kp.pub_key; s.sig_priv = kp.priv_key; s.has_priv = 1; 0
}

#[no_mangle]
pub unsafe extern "C" fn signal_sk_encode_dist(sk: *const WaSenderKey, group_id: *const c_char, out: *mut *mut u8, out_len: *mut usize) -> c_int {
    let (mut ax, mut wr, mut msg) = (PbBuf::new(), PbBuf::new(), PbBuf::new());
    let (v, pad, mut pub33) = (0x33u8, 0x01u8, [0x05u8; 33]);
    pub33[1..33].copy_from_slice(&(*sk).sig_pub);
    pb_buf_append(&mut ax, &v, 1); pb_write_u32(&mut ax, 1, (*sk).key_id); pb_write_u32(&mut ax, 2, (*sk).iteration);
    pb_write_bytes(&mut ax, 3, (*sk).chain_key.as_ptr(), 32); pb_write_bytes(&mut ax, 4, pub33.as_ptr(), 33);
    pb_write_string(&mut wr, 1, group_id); pb_write_bytes(&mut wr, 2, ax.data, ax.len);
    pb_write_bytes(&mut msg, 2, wr.data, wr.len); pb_buf_append(&mut msg, &pad, 1);
    pb_buf_free(&mut ax); pb_buf_free(&mut wr); *out = msg.data; *out_len = msg.len;
    0
}

unsafe fn parse_sk_fields(p: *const u8, n: usize, sk: *mut WaSenderKey, ct: *mut *const u8, cl: *mut usize) -> c_int {
    if n < 2 || *p != 0x33 { return -1; }
    let (mut pos, mut sl, mut fn_n, mut wt, mut v, mut sub) = (1usize, 0usize, 0u32, 0u8, 0u64, ptr::null());
    while pos < n && pb_read_tag(p, n, &mut pos, &mut fn_n, &mut wt) == 0 {
        if wt == 0 && (fn_n == 1 || fn_n == 2) && pb_read_varint(p, n, &mut pos, &mut v) == 0 {
            if fn_n == 1 { (*sk).key_id = v as u32; } else { (*sk).iteration = v as u32; }
        } else if wt == 2 && pb_read_sub(p, n, &mut pos, &mut sub, &mut sl) == 0 {
            if fn_n == 3 && ct.is_null() && sl == 32 { ptr::copy_nonoverlapping(sub, (*sk).chain_key.as_mut_ptr(), 32); }
            else if fn_n == 4 && ct.is_null() { sig_strip_05(sub, sl, (*sk).sig_pub.as_mut_ptr()); }
            else if fn_n == 3 && !ct.is_null() { *ct = sub; *cl = sl; }
        } else if pb_skip_field(p, n, &mut pos, wt) != 0 { return -1; }
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn signal_sk_parse_dist(pb: *const u8, len: usize, group_id: *mut c_char, gcap: usize, sk: *mut WaSenderKey) -> c_int {
    let (mut pos, mut sn, mut an, mut fn_n, mut wt) = (0usize, 0usize, 0usize, 0u32, 0u8);
    let (mut s, mut ax) = (ptr::null(), ptr::null());
    while pos < len && pb_read_tag(pb, len, &mut pos, &mut fn_n, &mut wt) == 0 {
        if fn_n == 2 && wt == 2 && pb_read_sub(pb, len, &mut pos, &mut s, &mut sn) == 0 {
            let (mut sp, mut got) = (0usize, false); ptr::write_bytes(sk, 0, 1);
            while sp < sn && pb_read_tag(s, sn, &mut sp, &mut fn_n, &mut wt) == 0 {
                if fn_n == 1 && wt == 2 { pb_read_str(s, sn, &mut sp, group_id, gcap); }
                else if fn_n == 2 && wt == 2 && pb_read_sub(s, sn, &mut sp, &mut ax, &mut an) == 0 {
                    if parse_sk_fields(ax, an, sk, ptr::null_mut(), ptr::null_mut()) == 0 { got = true; }
                } else if pb_skip_field(s, sn, &mut sp, wt) != 0 { break; }
            }
            return if got { 0 } else { -1 };
        } else if pb_skip_field(pb, len, &mut pos, wt) != 0 { break; }
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn signal_sk_encrypt(sk: *mut WaSenderKey, pt: *const u8, pt_len: usize, ct_out: *mut *mut u8, ct_len: *mut usize) -> c_int {
    let s = &mut *sk;
    if s.has_priv == 0 { return -1; }
    let (mut iv, mut key, mut aes, mut alen, v, mut sig) = ([0u8; 16], [0u8; 32], ptr::null_mut(), 0usize, 0x33u8, [0u8; 64]);
    sk_step(s.chain_key.as_mut_ptr(), iv.as_mut_ptr(), key.as_mut_ptr());
    if sig_aes_cbc_encrypt(key.as_ptr(), iv.as_ptr(), pt, pt_len, &mut aes, &mut alen) != 0 { return -1; }
    let mut b = PbBuf::new(); pb_buf_append(&mut b, &v, 1);
    pb_write_u32(&mut b, 1, s.key_id); pb_write_u32(&mut b, 2, s.iteration); s.iteration += 1;
    pb_write_bytes(&mut b, 3, aes, alen); free(aes as *mut c_void);
    if noise_xeddsa_sign(s.sig_priv.as_ptr(), b.data, b.len, sig.as_mut_ptr()) != 0 { pb_buf_free(&mut b); return -1; }
    pb_buf_append(&mut b, sig.as_ptr(), 64); *ct_out = b.data; *ct_len = b.len; 0
}

#[no_mangle]
pub unsafe extern "C" fn signal_sk_decrypt(sk: *mut WaSenderKey, ct: *const u8, ct_len: usize, pt_out: *mut *mut u8, pt_len: *mut usize) -> c_int {
    if ct_len < 66 { return -1; }
    let (mut msg_sk, mut enc, mut elen) = (*sk, ptr::null(), 0usize);
    if parse_sk_fields(ct, ct_len - 64, &mut msg_sk, &mut enc, &mut elen) != 0 || enc.is_null() { return -1; }
    let s = &mut *sk;
    if msg_sk.iteration < s.iteration || msg_sk.iteration - s.iteration > 2000 { return -1; }
    let (mut iv, mut key) = ([0u8; 16], [0u8; 32]);
    while s.iteration <= msg_sk.iteration { sk_step(s.chain_key.as_mut_ptr(), iv.as_mut_ptr(), key.as_mut_ptr()); s.iteration += 1; }
    signal_aes_cbc_decrypt(key.as_ptr(), iv.as_ptr(), enc, elen, pt_out, pt_len)
}
