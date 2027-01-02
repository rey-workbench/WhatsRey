pub mod dh;
pub mod gcm;
pub mod state;
pub mod frame;
pub mod handshake;
pub mod ed_math;
pub mod xeddsa;

use core::ffi::{c_char, c_int, c_uint, c_ulong, c_void};

pub const NOISE_WA_MAGIC: [u8; 4] = [b'W', b'A', 6, 3];
pub const EVP_PKEY_X25519: c_int = 1034;
pub const EVP_CTRL_GCM_SET_IVLEN: c_int = 0x9;
pub const EVP_CTRL_GCM_GET_TAG: c_int = 0x10;
pub const EVP_CTRL_GCM_SET_TAG: c_int = 0x11;

#[repr(C)]
pub struct NoiseKeypair { pub priv_key: [u8; 32], pub pub_key: [u8; 32] }

#[repr(C)]
pub struct NoiseCtx {
    pub hash: [u8; 32],
    pub salt: [u8; 32],
    pub enc_key: [u8; 32],
    pub dec_key: [u8; 32],
    pub write_counter: u64,
    pub read_counter: u64,
    pub split: c_int,
    pub in_buf: *mut u8,
    pub in_len: usize,
    pub in_pos: usize,
}

#[link(name = "crypto")]
extern "C" {
    pub fn EVP_sha256() -> *const c_void;
    pub fn EVP_sha512() -> *const c_void;
    pub fn EVP_aes_256_gcm() -> *const c_void;
    pub fn EVP_MD_CTX_new() -> *mut c_void;
    pub fn EVP_MD_CTX_free(ctx: *mut c_void);
    pub fn EVP_DigestInit_ex(ctx: *mut c_void, md: *const c_void, eng: *mut c_void) -> c_int;
    pub fn EVP_DigestUpdate(ctx: *mut c_void, d: *const c_void, cnt: usize) -> c_int;
    pub fn EVP_DigestFinal_ex(ctx: *mut c_void, md: *mut u8, s: *mut c_uint) -> c_int;
    pub fn EVP_PKEY_CTX_new_id(id: c_int, e: *mut c_void) -> *mut c_void;
    pub fn EVP_PKEY_CTX_new(pkey: *mut c_void, e: *mut c_void) -> *mut c_void;
    pub fn EVP_PKEY_CTX_free(ctx: *mut c_void);
    pub fn EVP_PKEY_keygen_init(ctx: *mut c_void) -> c_int;
    pub fn EVP_PKEY_keygen(ctx: *mut c_void, ppkey: *mut *mut c_void) -> c_int;
    pub fn EVP_PKEY_get_raw_public_key(pkey: *const c_void, pub_out: *mut u8, len: *mut usize) -> c_int;
    pub fn EVP_PKEY_get_raw_private_key(pkey: *const c_void, priv_out: *mut u8, len: *mut usize) -> c_int;
    pub fn EVP_PKEY_new_raw_private_key(t: c_int, e: *mut c_void, k: *const u8, len: usize) -> *mut c_void;
    pub fn EVP_PKEY_new_raw_public_key(t: c_int, e: *mut c_void, k: *const u8, len: usize) -> *mut c_void;
    pub fn EVP_PKEY_free(pkey: *mut c_void);
    pub fn EVP_PKEY_derive_init(ctx: *mut c_void) -> c_int;
    pub fn EVP_PKEY_derive_set_peer(ctx: *mut c_void, peer: *mut c_void) -> c_int;
    pub fn EVP_PKEY_derive(ctx: *mut c_void, key: *mut u8, keylen: *mut usize) -> c_int;
    pub fn HMAC(evp_md: *const c_void, key: *const c_void, klen: c_int, d: *const u8, n: usize, md: *mut u8, md_len: *mut c_uint) -> *mut u8;
    pub fn EVP_CIPHER_CTX_new() -> *mut c_void;
    pub fn EVP_CIPHER_CTX_free(ctx: *mut c_void);
    pub fn EVP_EncryptInit_ex(ctx: *mut c_void, t: *const c_void, e: *mut c_void, k: *const u8, iv: *const u8) -> c_int;
    pub fn EVP_EncryptUpdate(ctx: *mut c_void, out: *mut u8, outl: *mut c_int, inp: *const u8, inl: c_int) -> c_int;
    pub fn EVP_EncryptFinal_ex(ctx: *mut c_void, out: *mut u8, outl: *mut c_int) -> c_int;
    pub fn EVP_DecryptInit_ex(ctx: *mut c_void, t: *const c_void, e: *mut c_void, k: *const u8, iv: *const u8) -> c_int;
    pub fn EVP_DecryptUpdate(ctx: *mut c_void, out: *mut u8, outl: *mut c_int, inp: *const u8, inl: c_int) -> c_int;
    pub fn EVP_DecryptFinal_ex(ctx: *mut c_void, out: *mut u8, outl: *mut c_int) -> c_int;
    pub fn EVP_CIPHER_CTX_ctrl(ctx: *mut c_void, t: c_int, arg: c_int, ptr: *mut c_void) -> c_int;
    pub fn OPENSSL_cleanse(ptr: *mut c_void, len: usize);
    pub fn RAND_bytes(buf: *mut u8, num: c_int) -> c_int;
    pub fn BN_CTX_new() -> *mut c_void;
    pub fn BN_CTX_free(c: *mut c_void);
    pub fn BN_new() -> *mut c_void;
    pub fn BN_free(a: *mut c_void);
    pub fn BN_bin2bn(s: *const u8, len: c_int, ret: *mut c_void) -> *mut c_void;
    pub fn BN_num_bits(a: *const c_void) -> c_int;
    pub fn BN_bn2bin(a: *const c_void, to: *mut u8) -> c_int;
    pub fn BN_hex2bn(a: *mut *mut c_void, s: *const c_char) -> c_int;
    pub fn BN_set_word(a: *mut c_void, w: c_ulong) -> c_int;
    pub fn BN_copy(a: *mut c_void, b: *const c_void) -> *mut c_void;
    pub fn BN_is_bit_set(a: *const c_void, n: c_int) -> c_int;
    pub fn BN_is_odd(a: *const c_void) -> c_int;
    pub fn BN_mod_add(r: *mut c_void, a: *const c_void, b: *const c_void, m: *const c_void, ctx: *mut c_void) -> c_int;
    pub fn BN_mod_sub(r: *mut c_void, a: *const c_void, b: *const c_void, m: *const c_void, ctx: *mut c_void) -> c_int;
    pub fn BN_mod_mul(r: *mut c_void, a: *const c_void, b: *const c_void, m: *const c_void, ctx: *mut c_void) -> c_int;
    pub fn BN_mod_inverse(r: *mut c_void, a: *const c_void, n: *const c_void, ctx: *mut c_void) -> *mut c_void;
    pub fn BN_div(dv: *mut c_void, rem: *mut c_void, a: *const c_void, d: *const c_void, ctx: *mut c_void) -> c_int;
}

extern "C" {
    pub fn malloc(size: usize) -> *mut c_void;
    pub fn realloc(ptr: *mut c_void, size: usize) -> *mut c_void;
    pub fn free(ptr: *mut c_void);
    pub fn ws_tls_send_frame(ws: *mut c_void, op: u8, data: *const u8, len: usize) -> c_int;
    pub fn ws_tls_recv_frame(ws: *mut c_void, op: *mut u8, out: *mut *mut u8, len: *mut usize) -> c_int;
}
