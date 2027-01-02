use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use std::sync::Mutex;
use crate::noise::dh::{noise_x25519_dh, noise_x25519_keygen};
use crate::noise::{EVP_CIPHER_CTX_ctrl, EVP_CIPHER_CTX_free, EVP_CIPHER_CTX_new, EVP_EncryptFinal_ex, EVP_EncryptInit_ex, EVP_EncryptUpdate, EVP_aes_256_gcm, EVP_sha256, NoiseCtx, NoiseKeypair, OPENSSL_cleanse, RAND_bytes, EVP_CTRL_GCM_GET_TAG};
use crate::signal::kdf::signal_hkdf_info;
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_find_child, wa_node_free, wa_node_new, wa_node_set_attr};
use crate::wabinary::WaNode;
use super::events::{wa_emit_state, wa_make_bin_node, wa_send_node};

#[link(name = "crypto")]
extern "C" {
    fn EVP_aes_256_ctr() -> *const c_void;
    fn PKCS5_PBKDF2_HMAC(pass: *const c_char, plen: c_int, salt: *const u8, slen: c_int, iter: c_int, md: *const c_void, klen: c_int, out: *mut u8) -> c_int;
}

struct PcState { active: bool, code: [u8; 8], jid: String, eph_kp: NoiseKeypair }
static PC_MU: Mutex<PcState> = Mutex::new(PcState { active: false, code: [0; 8], jid: String::new(), eph_kp: NoiseKeypair { priv_key: [0; 32], pub_key: [0; 32] } });

unsafe fn aes_ctr_32(code: &[u8; 8], salt: *const u8, iv: *const u8, inp: *const u8, out: *mut u8) {
    let mut key = [0u8; 32];
    PKCS5_PBKDF2_HMAC(code.as_ptr() as *const c_char, 8, salt, 32, 131072, EVP_sha256(), 32, key.as_mut_ptr());
    let (c, mut ol) = (EVP_CIPHER_CTX_new(), 0i32);
    if !c.is_null() && EVP_EncryptInit_ex(c, EVP_aes_256_ctr(), ptr::null_mut(), key.as_ptr(), iv) == 1 {
        EVP_EncryptUpdate(c, out, &mut ol, inp, 32);
    }
    EVP_CIPHER_CTX_free(c); OPENSSL_cleanse(key.as_mut_ptr() as *mut c_void, 32);
}

#[no_mangle]
pub unsafe extern "C" fn wa_request_pairing_code(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession, phone: *const c_char) {
    if phone.is_null() || *phone == 0 || sess.is_null() { return; }
    const B32: &[u8] = b"123456789ABCDEFGHJKLMNPQRSTVWXYZ";
    let (mut rnd, mut salt, mut iv, mut wrapped, mut code) = ([0u8; 8], [0u8; 32], [0u8; 16], [0u8; 80], [0u8; 8]);
    let mut eph = NoiseKeypair { priv_key: [0; 32], pub_key: [0; 32] };
    if noise_x25519_keygen(&mut eph) != 0 || RAND_bytes(rnd.as_mut_ptr(), 8) != 1 || RAND_bytes(salt.as_mut_ptr(), 32) != 1 || RAND_bytes(iv.as_mut_ptr(), 16) != 1 { return; }
    for i in 0..8 { code[i] = B32[(rnd[i] & 31) as usize]; }
    wrapped[..32].copy_from_slice(&salt); wrapped[32..48].copy_from_slice(&iv);
    aes_ctr_32(&code, salt.as_ptr(), iv.as_ptr(), eph.pub_key.as_ptr(), wrapped.as_mut_ptr().add(48));

    let ps = CStr::from_ptr(phone).to_str().unwrap_or("");
    let digits: String = ps.chars().filter(|c| c.is_ascii_digit()).collect();
    let jid = if ps.contains('@') { ps.to_string() } else if let Some(d) = digits.strip_prefix('0') { format!("62{d}@s.whatsapp.net") } else { format!("{digits}@s.whatsapp.net") };
    { let mut g = PC_MU.lock().unwrap(); g.active = true; g.code = code; g.jid = jid.clone(); g.eph_kp = eph; }

    let cjid = CString::new(jid).unwrap_or_default();
    let (iq, reg) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"link_code_companion_reg".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"md".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"link_code_1".as_ptr());
    wa_node_set_attr(reg, c"jid".as_ptr(), cjid.as_ptr()); wa_node_set_attr(reg, c"stage".as_ptr(), c"companion_hello".as_ptr());
    wa_node_set_attr(reg, c"should_show_push_notification".as_ptr(), c"true".as_ptr());
    wa_node_add_child(reg, wa_make_bin_node(c"link_code_pairing_wrapped_companion_ephemeral_pub".as_ptr(), wrapped.as_ptr(), 80));
    wa_node_add_child(reg, wa_make_bin_node(c"companion_server_auth_key_pub".as_ptr(), (*sess).noise_kp.pub_key.as_ptr(), 32));
    wa_node_add_child(reg, wa_make_bin_node(c"companion_platform_id".as_ptr(), b"1".as_ptr(), 1));
    wa_node_add_child(reg, wa_make_bin_node(c"companion_platform_display".as_ptr(), b"Chrome (Linux)".as_ptr(), 14));
    wa_node_add_child(reg, wa_make_bin_node(c"link_code_pairing_nonce".as_ptr(), b"0".as_ptr(), 1));
    wa_node_add_child(iq, reg); wa_send_node(noise, ws, iq); wa_node_free(iq);

    let cs = core::str::from_utf8(&code).unwrap_or("");
    if let Ok(fmt) = CString::new(format!("{}-{}", &cs[..4], &cs[4..])) { wa_emit_state(c"PAIR_CODE".as_ptr(), fmt.as_ptr()); }
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_link_code_notif(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode, sess: *mut WaSession) {
    let reg = wa_node_find_child(node, c"link_code_companion_reg".as_ptr());
    let (r, pid, peph) = (wa_node_find_child(reg, c"link_code_pairing_ref".as_ptr()), wa_node_find_child(reg, c"primary_identity_pub".as_ptr()), wa_node_find_child(reg, c"link_code_pairing_wrapped_primary_ephemeral_pub".as_ptr()));
    let (code, jid, eph_priv) = { let g = PC_MU.lock().unwrap(); if !g.active { return; } (g.code, g.jid.clone(), g.eph_kp.priv_key) };
    if r.is_null() || (*r).content.is_null() || pid.is_null() || (*pid).content_len != 32 || peph.is_null() || (*peph).content_len != 80 { return; }
    let (mut prim_pub, mut comp_sh, mut id_sh, mut rnd, mut salt, mut iv, mut exp_k) = ([0u8; 32], [0u8; 32], [0u8; 32], [0u8; 32], [0u8; 32], [0u8; 12], [0u8; 32]);
    let (mut pt, mut bundle, mut id_pay) = ([0u8; 96], [0u8; 156], [0u8; 96]);
    aes_ctr_32(&code, (*peph).content, (*peph).content.add(32), (*peph).content.add(48), prim_pub.as_mut_ptr());
    if noise_x25519_dh(eph_priv.as_ptr(), prim_pub.as_ptr(), comp_sh.as_mut_ptr()) != 0 || RAND_bytes(rnd.as_mut_ptr(), 32) != 1 || RAND_bytes(salt.as_mut_ptr(), 32) != 1 || RAND_bytes(iv.as_mut_ptr(), 12) != 1 { return; }
    signal_hkdf_info(salt.as_ptr(), 32, comp_sh.as_ptr(), 32, c"link_code_pairing_key_bundle_encryption_key".as_ptr(), exp_k.as_mut_ptr(), 32);
    pt[..32].copy_from_slice(&(*sess).ident_kp.pub_key); pt[32..64].copy_from_slice(core::slice::from_raw_parts((*pid).content, 32)); pt[64..96].copy_from_slice(&rnd);
    bundle[..32].copy_from_slice(&salt); bundle[32..44].copy_from_slice(&iv);
    let (c, mut ol, mut fl) = (EVP_CIPHER_CTX_new(), 0i32, 0i32);
    let ok = !c.is_null() && EVP_EncryptInit_ex(c, EVP_aes_256_gcm(), ptr::null_mut(), exp_k.as_ptr(), iv.as_ptr()) == 1
        && EVP_EncryptUpdate(c, bundle.as_mut_ptr().add(44), &mut ol, pt.as_ptr(), 96) == 1
        && EVP_EncryptFinal_ex(c, bundle.as_mut_ptr().add(44 + ol as usize), &mut fl) == 1
        && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, 16, bundle.as_mut_ptr().add(140) as *mut c_void) == 1;
    EVP_CIPHER_CTX_free(c);
    if !ok || noise_x25519_dh((*sess).ident_kp.priv_key.as_ptr(), (*pid).content, id_sh.as_mut_ptr()) != 0 { return; }
    id_pay[..32].copy_from_slice(&comp_sh); id_pay[32..64].copy_from_slice(&id_sh); id_pay[64..96].copy_from_slice(&rnd);
    signal_hkdf_info(ptr::null(), 0, id_pay.as_ptr(), 96, c"adv_secret".as_ptr(), (*sess).adv_secret.as_mut_ptr(), 32);
    let cjid = CString::new(jid).unwrap_or_default();
    let (iq, out_reg) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"link_code_companion_reg".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"md".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"link_code_2".as_ptr());
    wa_node_set_attr(out_reg, c"jid".as_ptr(), cjid.as_ptr()); wa_node_set_attr(out_reg, c"stage".as_ptr(), c"companion_finish".as_ptr());
    wa_node_add_child(out_reg, wa_make_bin_node(c"link_code_pairing_wrapped_key_bundle".as_ptr(), bundle.as_ptr(), 156));
    wa_node_add_child(out_reg, wa_make_bin_node(c"companion_identity_public".as_ptr(), (*sess).ident_kp.pub_key.as_ptr(), 32));
    wa_node_add_child(out_reg, wa_make_bin_node(c"link_code_pairing_ref".as_ptr(), (*r).content, (*r).content_len));
    wa_node_add_child(iq, out_reg); wa_send_node(noise, ws, iq); wa_node_free(iq);
    let mut g = PC_MU.lock().unwrap(); g.active = false; g.code = [0; 8]; g.eph_kp = NoiseKeypair { priv_key: [0; 32], pub_key: [0; 32] };
}
