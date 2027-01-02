use core::ffi::c_int;
use core::ptr;
use crate::noise::dh::{noise_x25519_dh, noise_x25519_keygen};
use crate::noise::NoiseKeypair;
use super::kdf::signal_hkdf_info;
use super::WaSignalSession;

#[no_mangle]
pub unsafe extern "C" fn signal_init_outbound(
    sess: *mut WaSignalSession, our_ident: *const NoiseKeypair, remote_reg_id: u32,
    remote_ident: *const u8, remote_skey_id: u32, remote_skey_pub: *const u8,
    has_prekey: c_int, remote_prekey_id: u32, remote_prekey_pub: *const u8,
) -> c_int {
    ptr::write_bytes(sess, 0, 1);
    let s = &mut *sess;
    let mut base_kp = NoiseKeypair { priv_key: [0; 32], pub_key: [0; 32] };
    if noise_x25519_keygen(&mut base_kp) != 0 || noise_x25519_keygen(&mut s.send_ratchet) != 0 { return -1; }

    let mut master = [0xFFu8; 160];
    let mut mlen = 32usize;
    if noise_x25519_dh((*our_ident).priv_key.as_ptr(), remote_skey_pub, master.as_mut_ptr().add(mlen)) != 0 { return -1; }
    mlen += 32;
    if noise_x25519_dh(base_kp.priv_key.as_ptr(), remote_ident, master.as_mut_ptr().add(mlen)) != 0 { return -1; }
    mlen += 32;
    if noise_x25519_dh(base_kp.priv_key.as_ptr(), remote_skey_pub, master.as_mut_ptr().add(mlen)) != 0 { return -1; }
    mlen += 32;
    if has_prekey != 0 {
        if noise_x25519_dh(base_kp.priv_key.as_ptr(), remote_prekey_pub, master.as_mut_ptr().add(mlen)) != 0 { return -1; }
        mlen += 32;
    }

    let (mut okm, mut dh_rat, mut rat_okm) = ([0u8; 64], [0u8; 32], [0u8; 64]);
    if signal_hkdf_info(ptr::null(), 0, master.as_ptr(), mlen, c"WhisperText".as_ptr(), okm.as_mut_ptr(), 64) != 0 { return -1; }
    if noise_x25519_dh(s.send_ratchet.priv_key.as_ptr(), remote_skey_pub, dh_rat.as_mut_ptr()) != 0 { return -1; }
    if signal_hkdf_info(okm.as_ptr(), 32, dh_rat.as_ptr(), 32, c"WhisperRatchet".as_ptr(), rat_okm.as_mut_ptr(), 64) != 0 { return -1; }

    s.root_key.copy_from_slice(&rat_okm[..32]);
    s.send_chain.copy_from_slice(&rat_okm[32..64]);
    ptr::copy_nonoverlapping(remote_skey_pub, s.recv_ratchet_pub.as_mut_ptr(), 32);
    s.has_recv_ratchet = 1;
    ptr::copy_nonoverlapping(remote_ident, s.remote_ident.as_mut_ptr(), 32);
    s.pending_pkmsg = 1;
    s.remote_reg_id = remote_reg_id;
    s.remote_skey_id = remote_skey_id;
    s.has_remote_prekey = has_prekey;
    s.remote_prekey_id = remote_prekey_id;
    s.base_pub = base_kp.pub_key;
    0
}
