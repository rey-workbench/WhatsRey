use core::ffi::{c_char, c_void};
use core::ptr;
use std::time::{Duration, SystemTime, UNIX_EPOCH};
use crate::net::http::tls_http_fetch_wa_ver;
use crate::net::tls::ws_tls_close;
use crate::net::ws_client::ws_tls_connect;
use crate::net::WsTls;
use crate::noise::dh::noise_x25519_keygen;
use crate::noise::handshake::noise_handshake;
use crate::noise::state::noise_free;
use crate::noise::xeddsa::noise_xeddsa_sign;
use crate::noise::{NoiseCtx, OPENSSL_cleanse, RAND_bytes};
use crate::proto::payload::{g_wa_ver_tertiary, pb_encode_client_payload_login, pb_encode_client_payload_reg, WaRegData};
use crate::store::chat_pack::store_clear;
use crate::store::session_io::session_load;
use crate::store::{WaSession, WA_SESSION_MAGIC};
use crate::wire::buf::{pb_buf_free, PbBuf};
use super::events::{wa_emit_refresh, wa_emit_state, wa_rand_u32};
use super::loop_ev::wa_run_event_loop;

#[repr(C)]
pub struct WaArgs { pub host: *const c_char, pub port: u16, pub path: *const c_char }

unsafe fn build_payload(sess: &WaSession, has_sess: bool, payload: &mut PbBuf) -> bool {
    if has_sess { return pb_encode_client_payload_login(sess.username, sess.device, payload) == 0; }
    let mut reg = WaRegData { reg_id: sess.reg_id, skey_id: sess.skey_id, identity_pub: sess.ident_kp.pub_key, skey_pub: sess.skey_kp.pub_key, skey_sig: [0; 64] };
    let mut skey_msg = [0x05u8; 33];
    skey_msg[1..33].copy_from_slice(&sess.skey_kp.pub_key);
    if noise_xeddsa_sign(sess.ident_kp.priv_key.as_ptr(), skey_msg.as_ptr(), 33, reg.skey_sig.as_mut_ptr()) != 0 { return false; }
    pb_encode_client_payload_reg(&reg, payload) == 0
}

unsafe fn init_new_session(sess: &mut WaSession) -> bool {
    store_clear(); wa_emit_refresh();
    sess.magic = WA_SESSION_MAGIC; sess.version = 1;
    if noise_x25519_keygen(&mut sess.noise_kp) != 0 || noise_x25519_keygen(&mut sess.ident_kp) != 0
        || noise_x25519_keygen(&mut sess.skey_kp) != 0 || RAND_bytes(sess.adv_secret.as_mut_ptr(), 32) != 1
    { wa_emit_state(c"ERROR".as_ptr(), c"keygen failed".as_ptr()); return false; }
    sess.reg_id = (wa_rand_u32() % 16380) + 1;
    sess.skey_id = (wa_rand_u32() & 0xFF_FFFF) | 1;
    true
}

#[no_mangle]
pub unsafe extern "C" fn wa_worker(arg: *mut c_void) -> *mut c_void {
    let wa = &*(arg as *const WaArgs);
    let (mut backoff, mut fail_streak) = (1u64, 0u32);
    let v = tls_http_fetch_wa_ver(wa.host, wa.port);
    if v != 0 { g_wa_ver_tertiary = v; }
    loop {
        wa_emit_state(c"CONNECTING".as_ptr(), c"".as_ptr());
        let mut sess = core::mem::zeroed::<WaSession>();
        let has_sess = session_load(&mut sess) == 0 && sess.username != 0;
        if !has_sess && !init_new_session(&mut sess) { return ptr::null_mut(); }

        let mut payload = PbBuf::new();
        if !build_payload(&sess, has_sess, &mut payload) {
            pb_buf_free(&mut payload); OPENSSL_cleanse(&mut sess as *mut _ as *mut c_void, core::mem::size_of::<WaSession>());
            return ptr::null_mut();
        }
        let mut ws = core::mem::zeroed::<WsTls>();
        if ws_tls_connect(&mut ws, wa.host, wa.port, wa.path) != 0 {
            pb_buf_free(&mut payload); OPENSSL_cleanse(&mut sess as *mut _ as *mut c_void, core::mem::size_of::<WaSession>());
            wa_emit_state(c"DISCONNECTED".as_ptr(), c"ws_tls_connect failed, retrying".as_ptr());
            std::thread::sleep(Duration::from_secs(backoff)); backoff = (backoff * 2).min(32); continue;
        }
        let mut noise = core::mem::zeroed::<NoiseCtx>();
        if noise_handshake(&mut noise, &mut ws as *mut _ as *mut c_void, &sess.noise_kp, payload.data, payload.len) != 0 {
            pb_buf_free(&mut payload); noise_free(&mut noise); ws_tls_close(&mut ws);
            OPENSSL_cleanse(&mut sess as *mut _ as *mut c_void, core::mem::size_of::<WaSession>());
            wa_emit_state(c"DISCONNECTED".as_ptr(), c"noise_handshake failed, retrying".as_ptr());
            std::thread::sleep(Duration::from_secs(backoff)); backoff = (backoff * 2).min(32); continue;
        }
        pb_buf_free(&mut payload);
        if has_sess { wa_emit_state(c"AUTHENTICATING".as_ptr(), c"".as_ptr()); }
        let conn_t = SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs());
        let act = wa_run_event_loop(&mut noise, &mut ws, &mut sess);
        noise_free(&mut noise); ws_tls_close(&mut ws); OPENSSL_cleanse(&mut sess as *mut _ as *mut c_void, core::mem::size_of::<WaSession>());
        if act == 1 { fail_streak = 0; backoff = 1; std::thread::sleep(Duration::from_secs(1)); continue; }
        if act == 2 {
            fail_streak += 1;
            if fail_streak >= 5 { wa_emit_state(c"ERROR".as_ptr(), c"connection rejected".as_ptr()); return ptr::null_mut(); }
            let nv = tls_http_fetch_wa_ver(wa.host, wa.port); if nv != 0 { g_wa_ver_tertiary = nv; }
        } else {
            fail_streak = 0;
            if SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs()).saturating_sub(conn_t) >= 30 { backoff = 1; }
        }
        std::thread::sleep(Duration::from_secs(backoff)); backoff = (backoff * 2).min(32);
    }
}
