use core::ffi::{c_char, c_int, c_void};
use core::ptr;
use crate::noise::frame::noise_send;
use crate::noise::{free, malloc, NoiseCtx, RAND_bytes};
use crate::wabinary::encode::wa_node_encode;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use crate::wabinary::WaNode;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct WaEvents {
    pub on_state: Option<unsafe extern "C" fn(*const c_char, *const c_char)>,
    pub on_qr: Option<unsafe extern "C" fn(*const c_char)>,
    pub on_log: Option<unsafe extern "C" fn(*const c_char)>,
    pub on_refresh: Option<unsafe extern "C" fn()>,
    pub on_notify: Option<unsafe extern "C" fn(*const c_char, *const c_char)>,
}

#[repr(C)]
pub struct WaPending {
    pub active: c_int, pub is_media: c_int, pub is_ptt: c_int,
    pub jid: [c_char; 160], pub text: [c_char; 1024], pub filepath: [c_char; 512], pub resend_id: [c_char; 64],
}

extern "C" { fn wa_log_set_sink(sink: Option<unsafe extern "C" fn(*const c_char)>); }

static mut G_EVENTS: WaEvents = WaEvents { on_state: None, on_qr: None, on_log: None, on_refresh: None, on_notify: None };
#[no_mangle]
pub static mut g_wa_pending: WaPending = WaPending { active: 0, is_media: 0, is_ptt: 0, jid: [0; 160], text: [0; 1024], filepath: [0; 512], resend_id: [0; 64] };

#[no_mangle]
pub unsafe extern "C" fn wa_set_events(ev: *const WaEvents) {
    if !ev.is_null() { G_EVENTS = *ev; wa_log_set_sink((*ev).on_log); }
}

#[no_mangle] pub unsafe extern "C" fn wa_emit_state(s: *const c_char, d: *const c_char) { if let Some(f) = G_EVENTS.on_state { f(s, d); } }
#[no_mangle] pub unsafe extern "C" fn wa_emit_qr(q: *const c_char) { if let Some(f) = G_EVENTS.on_qr { f(q); } }
#[no_mangle] pub unsafe extern "C" fn wa_emit_refresh() { if let Some(f) = G_EVENTS.on_refresh { f(); } }
#[no_mangle] pub unsafe extern "C" fn wa_emit_notify(t: *const c_char, b: *const c_char) { if let Some(f) = G_EVENTS.on_notify { f(t, b); } }

#[no_mangle]
pub unsafe extern "C" fn wa_rand_u32() -> u32 {
    let mut v = 0u32;
    RAND_bytes(&mut v as *mut u32 as *mut u8, 4);
    v
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_node(noise: *mut NoiseCtx, ws: *mut c_void, node: *const WaNode) {
    let (mut enc, mut elen) = (ptr::null_mut(), 0usize);
    if wa_node_encode(node, &mut enc, &mut elen) == 0 {
        noise_send(noise, ws, enc, elen);
        free(enc as *mut c_void);
    }
}

#[no_mangle]
pub unsafe extern "C" fn wa_make_bin_node(tag: *const c_char, data: *const u8, len: usize) -> *mut WaNode {
    let n = wa_node_new(tag);
    if n.is_null() { return ptr::null_mut(); }
    (*n).content = malloc(len.max(1)) as *mut u8;
    if (*n).content.is_null() { wa_node_free(n); return ptr::null_mut(); }
    if len > 0 { ptr::copy_nonoverlapping(data, (*n).content, len); }
    (*n).content_len = len;
    n
}

#[no_mangle]
pub unsafe extern "C" fn wa_make_enc_to_node(jid: *const c_char, ct: *const u8, len: usize, is_pkmsg: c_int) -> *mut WaNode {
    let (to_n, enc) = (wa_node_new(c"to".as_ptr()), wa_make_bin_node(c"enc".as_ptr(), ct, len));
    wa_node_set_attr(to_n, c"jid".as_ptr(), jid);
    wa_node_set_attr(enc, c"v".as_ptr(), c"2".as_ptr());
    wa_node_set_attr(enc, c"type".as_ptr(), if is_pkmsg != 0 { c"pkmsg".as_ptr() } else { c"msg".as_ptr() });
    wa_node_add_child(to_n, enc);
    to_n
}

#[no_mangle]
pub unsafe extern "C" fn wa_send_ping(noise: *mut NoiseCtx, ws: *mut c_void) {
    let iq = wa_node_new(c"iq".as_ptr());
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr());
    wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"w:p".as_ptr());
    wa_node_set_attr(iq, c"id".as_ptr(), c"ping_1".as_ptr());
    wa_node_add_child(iq, wa_node_new(c"ping".as_ptr()));
    wa_send_node(noise, ws, iq);
    wa_node_free(iq);
}
