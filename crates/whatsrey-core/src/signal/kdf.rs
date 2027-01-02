use core::ffi::{c_char, c_int, c_uint, c_void, CStr};
use core::ptr;
use crate::noise::{EVP_DigestUpdate, EVP_MD_CTX_free, EVP_MD_CTX_new, EVP_PKEY_free, EVP_PKEY_new_raw_private_key, EVP_sha256, HMAC};
use super::{EVP_DigestSignFinal, EVP_DigestSignInit, EVP_PKEY_HMAC};

pub unsafe fn sig_strip_05(inp: *const u8, len: usize, out: *mut u8) {
    if len == 33 && *inp == 0x05 { ptr::copy_nonoverlapping(inp.add(1), out, 32); }
    else if len >= 32 { ptr::copy_nonoverlapping(inp, out, 32); }
    else { ptr::write_bytes(out, 0, 32); }
}

pub unsafe fn sig_hmac_sha256_v(key: *const u8, klen: usize, parts: &[*const u8], lens: &[usize], out: *mut u8) -> c_int {
    let pk = EVP_PKEY_new_raw_private_key(EVP_PKEY_HMAC, ptr::null_mut(), key, klen);
    let md = EVP_MD_CTX_new();
    let mut olen = 32usize;
    let mut ok = !pk.is_null() && !md.is_null()
        && EVP_DigestSignInit(md, ptr::null_mut(), EVP_sha256(), ptr::null_mut(), pk) == 1;
    for i in 0..parts.len() {
        if ok && lens[i] > 0 { ok = EVP_DigestUpdate(md, parts[i] as *const c_void, lens[i]) == 1; }
    }
    if ok { ok = EVP_DigestSignFinal(md, out, &mut olen) == 1; }
    EVP_MD_CTX_free(md);
    EVP_PKEY_free(pk);
    if ok { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn signal_hkdf_info(
    salt: *const u8, salt_len: usize, ikm: *const u8, ikm_len: usize,
    info: *const c_char, okm: *mut u8, okm_len: usize,
) -> c_int {
    let zero_salt = [0u8; 32];
    let (s_ptr, s_len) = if salt.is_null() || salt_len == 0 { (zero_salt.as_ptr(), 32) } else { (salt, salt_len) };
    let (mut prk, mut t, mut prk_len) = ([0u8; 32], [0u8; 32], 0u32);
    if HMAC(EVP_sha256(), s_ptr as *const c_void, s_len as c_int, ikm, ikm_len, prk.as_mut_ptr(), &mut prk_len).is_null() {
        return -1;
    }
    let info_len = if info.is_null() { 0 } else { CStr::from_ptr(info).to_bytes().len() };
    let (mut t_len, mut pos, mut ctr) = (0usize, 0usize, 1u8);
    while pos < okm_len {
        let c = ctr; ctr = ctr.wrapping_add(1);
        let pts = [t.as_ptr(), info as *const u8, &c as *const u8];
        let lns = [t_len, info_len, 1];
        if sig_hmac_sha256_v(prk.as_ptr(), prk_len as usize, &pts, &lns, t.as_mut_ptr()) != 0 { return -1; }
        t_len = 32;
        let take = (okm_len - pos).min(32);
        ptr::copy_nonoverlapping(t.as_ptr(), okm.add(pos), take);
        pos += take;
    }
    0
}

pub unsafe fn sig_chain_step(chain_key: *mut u8, cipher_key: *mut u8, mac_key: *mut u8, iv: *mut u8) -> c_int {
    let (mut msg_seed, mut next_ck, mut okm) = ([0u8; 32], [0u8; 32], [0u8; 80]);
    let (c1, c2, mut olen) = (0x01u8, 0x02u8, 0 as c_uint);
    if HMAC(EVP_sha256(), chain_key as *const c_void, 32, &c1, 1, msg_seed.as_mut_ptr(), &mut olen).is_null() { return -1; }
    if HMAC(EVP_sha256(), chain_key as *const c_void, 32, &c2, 1, next_ck.as_mut_ptr(), &mut olen).is_null() { return -1; }
    ptr::copy_nonoverlapping(next_ck.as_ptr(), chain_key, 32);
    if signal_hkdf_info(ptr::null(), 0, msg_seed.as_ptr(), 32, c"WhisperMessageKeys".as_ptr(), okm.as_mut_ptr(), 80) != 0 {
        return -1;
    }
    ptr::copy_nonoverlapping(okm.as_ptr(), cipher_key, 32);
    ptr::copy_nonoverlapping(okm.as_ptr().add(32), mac_key, 32);
    ptr::copy_nonoverlapping(okm.as_ptr().add(64), iv, 16);
    0
}

pub unsafe fn sig_compute_mac(mac_key: *const u8, sender_id: *const u8, recv_id: *const u8, ver_and_proto: *const u8, len: usize, mac8: *mut u8) {
    let (mut pfx, mut full) = ([0u8; 66], [0u8; 32]);
    pfx[0] = 0x05; ptr::copy_nonoverlapping(sender_id, pfx.as_mut_ptr().add(1), 32);
    pfx[33] = 0x05; ptr::copy_nonoverlapping(recv_id, pfx.as_mut_ptr().add(34), 32);
    let pts = [pfx.as_ptr(), ver_and_proto];
    let lns = [66, len];
    if sig_hmac_sha256_v(mac_key, 32, &pts, &lns, full.as_mut_ptr()) == 0 { ptr::copy_nonoverlapping(full.as_ptr(), mac8, 8); }
    else { ptr::write_bytes(mac8, 0, 8); }
}
