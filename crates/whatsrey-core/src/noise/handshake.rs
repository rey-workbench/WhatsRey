use core::ffi::{c_int, c_void};
use core::ptr;
use crate::proto::handshake::{pb_decode_server_hello, pb_encode_client_finish, pb_encode_client_hello, wa_server_hello_free, WaServerHello};
use crate::wire::buf::{pb_buf_free, pb_buf_init, PbBuf};
use super::dh::{noise_x25519_dh, noise_x25519_keygen};
use super::frame::{noise_recv_wa_frame, noise_send_wa_frame};
use super::state::{noise_authenticate, noise_decrypt_and_hash, noise_encrypt_and_hash, noise_finish_init, noise_init, noise_mix_key};
use super::*;

#[no_mangle]
pub unsafe extern "C" fn noise_handshake(
    ctx: *mut NoiseCtx, ws: *mut c_void, static_kp: *const NoiseKeypair,
    client_payload: *const u8, payload_len: usize,
) -> c_int {
    noise_init(ctx);
    let mut eph = NoiseKeypair { priv_key: [0; 32], pub_key: [0; 32] };
    if noise_x25519_keygen(&mut eph) != 0 { return -1; }
    noise_authenticate(ctx, eph.pub_key.as_ptr(), 32);

    let mut hello = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    pb_buf_init(&mut hello);
    let rc = if pb_encode_client_hello(eph.pub_key.as_ptr(), &mut hello) != 0 { -1 }
    else { noise_send_wa_frame(ws, 1, hello.data, hello.len) };
    pb_buf_free(&mut hello);
    if rc != 0 { OPENSSL_cleanse(&mut eph as *mut _ as *mut c_void, 64); return -1; }

    let (mut srv_raw, mut srv_len) = (ptr::null_mut(), 0usize);
    if noise_recv_wa_frame(ctx, ws, &mut srv_raw, &mut srv_len) != 0 { OPENSSL_cleanse(&mut eph as *mut _ as *mut c_void, 64); return -1; }
    let mut sh = core::mem::zeroed::<WaServerHello>();
    let dec_rc = pb_decode_server_hello(srv_raw, srv_len, &mut sh);
    free(srv_raw as *mut c_void);
    if dec_rc != 0 { OPENSSL_cleanse(&mut eph as *mut _ as *mut c_void, 64); return -1; }

    noise_authenticate(ctx, sh.ephemeral.as_ptr(), 32);
    let mut shared = [0u8; 32];
    let mut ok = noise_x25519_dh(eph.priv_key.as_ptr(), sh.ephemeral.as_ptr(), shared.as_mut_ptr()) == 0
        && noise_mix_key(ctx, shared.as_ptr(), 32) == 0;
    let srv_stat = if ok && sh.static_len >= 16 { malloc(sh.static_len) as *mut u8 } else { ptr::null_mut() };
    let srv_cert = if ok && sh.payload_len >= 16 { malloc(sh.payload_len) as *mut u8 } else { ptr::null_mut() };
    ok = ok && !srv_stat.is_null() && !srv_cert.is_null()
        && noise_decrypt_and_hash(ctx, sh.static_enc, sh.static_len, srv_stat) == 0
        && noise_x25519_dh(eph.priv_key.as_ptr(), srv_stat, shared.as_mut_ptr()) == 0
        && noise_mix_key(ctx, shared.as_ptr(), 32) == 0
        && noise_decrypt_and_hash(ctx, sh.payload_enc, sh.payload_len, srv_cert) == 0;
    free(srv_stat as *mut c_void); free(srv_cert as *mut c_void);
    OPENSSL_cleanse(&mut eph as *mut _ as *mut c_void, 64);

    let mut stat_enc = [0u8; 48];
    ok = ok && noise_encrypt_and_hash(ctx, (*static_kp).pub_key.as_ptr(), 32, stat_enc.as_mut_ptr()) == 0
        && noise_x25519_dh((*static_kp).priv_key.as_ptr(), sh.ephemeral.as_ptr(), shared.as_mut_ptr()) == 0
        && noise_mix_key(ctx, shared.as_ptr(), 32) == 0;
    OPENSSL_cleanse(shared.as_mut_ptr() as *mut c_void, 32);
    wa_server_hello_free(&mut sh);
    if !ok { return -1; }

    let pay_enc = malloc(payload_len + 16) as *mut u8;
    if pay_enc.is_null() { return -1; }
    if noise_encrypt_and_hash(ctx, client_payload, payload_len, pay_enc) != 0 { free(pay_enc as *mut c_void); return -1; }
    let mut fin = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    pb_buf_init(&mut fin);
    let rc = pb_encode_client_finish(stat_enc.as_ptr(), 48, pay_enc, payload_len + 16, &mut fin);
    free(pay_enc as *mut c_void);
    let rc = if rc == 0 { noise_send_wa_frame(ws, 0, fin.data, fin.len) } else { -1 };
    pb_buf_free(&mut fin);
    if rc == 0 { noise_finish_init(ctx) } else { -1 }
}
