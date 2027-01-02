use core::ffi::{c_char, c_int, c_void};
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Mutex;
use crate::noise::NoiseCtx;
use crate::store::chat_contacts::{store_get_contact_name, store_get_contacts};
use crate::store::chat_state::{buf_str, store_jid_path, WaContact, STORE_MAX_CONTACTS};
use super::group_meta::wa_send_group_meta;
use super::loop_ev::wa_wake_loop;
use super::tx_state::wa_send_pp_req;

static PF_PENDING: AtomicBool = AtomicBool::new(false);
static PF_STATE: Mutex<(Vec<String>, usize)> = Mutex::new((Vec::new(), 0));

#[no_mangle]
pub extern "C" fn wa_prefetch_pending() -> c_int {
    if PF_PENDING.load(Ordering::Relaxed) { return 1; }
    let g = PF_STATE.lock().unwrap();
    if g.1 < g.0.len() { 1 } else { 0 }
}

#[no_mangle]
pub extern "C" fn wa_prefetch_start() {
    PF_PENDING.store(true, Ordering::Relaxed);
    wa_wake_loop();
}

#[no_mangle]
pub unsafe extern "C" fn wa_prefetch_tick(noise: *mut NoiseCtx, ws: *mut c_void) -> c_int {
    if PF_PENDING.swap(false, Ordering::Relaxed) {
        let mut cs = vec![core::mem::zeroed::<WaContact>(); STORE_MAX_CONTACTS];
        let n = store_get_contacts(cs.as_mut_ptr(), STORE_MAX_CONTACTS);
        let mut list = Vec::with_capacity(100);
        for c in &cs[..n] {
            if list.len() >= 100 { break; }
            let j = buf_str(&c.jid);
            if j.contains("@g.us") && c.name[0] == 0 { list.push(j.to_string()); }
        }
        for c in &cs[..n] {
            if list.len() >= 100 { break; }
            let j = buf_str(&c.jid);
            if !j.contains("@g.us") || c.name[0] != 0 { list.push(j.to_string()); }
        }
        let mut g = PF_STATE.lock().unwrap();
        *g = (list, 0);
    }
    let (jid, more) = {
        let mut g = PF_STATE.lock().unwrap();
        if g.1 >= g.0.len() { return 0; }
        let j = g.0[g.1].clone();
        g.1 += 1;
        (j, g.1 < g.0.len())
    };
    if let Ok(cj) = std::ffi::CString::new(jid.as_str()) {
        let mut disp = [0 as c_char; 128];
        if jid.contains("@g.us") && store_get_contact_name(cj.as_ptr(), disp.as_mut_ptr(), 128) != 0 {
            wa_send_group_meta(noise, ws, cj.as_ptr());
        }
        let mut pp = [0 as c_char; 576];
        store_jid_path(c"pp_".as_ptr(), cj.as_ptr(), c".jpg".as_ptr(), pp.as_mut_ptr(), 576);
        if !Path::new(buf_str(&pp)).exists() { wa_send_pp_req(noise, ws, cj.as_ptr()); }
    }
    more as c_int
}
