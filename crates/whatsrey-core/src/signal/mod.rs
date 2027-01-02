pub mod kdf;
pub mod cbc;
pub mod outbound;
pub mod encrypt;
pub mod decrypt;
pub mod pkmsg;
pub mod sender_key;
pub mod media_enc;
pub mod media_dec;
pub mod text;
pub mod actions;
pub mod history;
pub mod media_pb;

use core::ffi::{c_char, c_int, c_uint, c_void};
use crate::noise::NoiseKeypair;

pub const EVP_PKEY_HMAC: c_int = 855;

#[repr(C)]
pub struct WaPrekey { pub id: u32, pub kp: NoiseKeypair }

#[repr(C)]
pub struct WaSignalSession {
    pub root_key: [u8; 32],
    pub send_chain: [u8; 32],
    pub recv_chain: [u8; 32],
    pub send_ratchet: NoiseKeypair,
    pub recv_ratchet_pub: [u8; 32],
    pub has_recv_ratchet: c_int,
    pub remote_ident: [u8; 32],
    pub send_n: u32,
    pub recv_n: u32,
    pub prev_n: u32,
    pub pending_pkmsg: c_int,
    pub remote_reg_id: u32,
    pub remote_skey_id: u32,
    pub remote_prekey_id: u32,
    pub has_remote_prekey: c_int,
    pub base_pub: [u8; 32],
}

#[repr(C)]
pub struct WaMediaEnc {
    pub media_key: [u8; 32],
    pub file_sha256: [u8; 32],
    pub file_enc_sha256: [u8; 32],
    pub enc_data: *mut u8,
    pub enc_len: usize,
    pub plain_len: usize,
    pub width: u32,
    pub height: u32,
}

#[repr(C)]
pub struct WaMediaDesc {
    pub mtype: c_int,
    pub direct_path: [c_char; 512],
    pub caption: [c_char; 256],
    pub filename: [c_char; 128],
    pub media_key: [u8; 32],
    pub has_key: c_int,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct WaSenderKey {
    pub key_id: u32,
    pub iteration: u32,
    pub chain_key: [u8; 32],
    pub sig_pub: [u8; 32],
    pub sig_priv: [u8; 32],
    pub has_priv: c_int,
}

#[link(name = "crypto")]
extern "C" {
    pub fn EVP_aes_256_cbc() -> *const c_void;
    pub fn EVP_Digest(data: *const c_void, count: usize, md: *mut u8, size: *mut c_uint, t: *const c_void, imp: *const c_void) -> c_int;
    pub fn EVP_DigestSignInit(ctx: *mut c_void, pctx: *mut *mut c_void, t: *const c_void, e: *mut c_void, pkey: *mut c_void) -> c_int;
    pub fn EVP_DigestSignFinal(ctx: *mut c_void, sigret: *mut u8, siglen: *mut usize) -> c_int;
    pub fn CRYPTO_memcmp(a: *const c_void, b: *const c_void, len: usize) -> c_int;
}
