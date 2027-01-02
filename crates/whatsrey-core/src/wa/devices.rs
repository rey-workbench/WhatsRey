use core::ffi::{c_char, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use std::sync::Mutex;
use crate::noise::NoiseCtx;
use crate::signal::WaSignalSession;
use crate::store::chat_state::{buf_str, set_buf};
use crate::store::lmdb::{kv_get, kv_put};
use crate::store::session_io::session_load_sig;
use crate::store::WaSession;
use crate::wabinary::node::{wa_node_add_child, wa_node_free, wa_node_new, wa_node_set_attr};
use super::events::wa_send_node;
use super::lid::hist_lid_add;

#[repr(C)] #[derive(Clone, Copy)]
struct MdEntry { jid: [c_char; 128], devs: [[c_char; 96]; 8], count: usize }
struct MdState { loaded: bool, ents: [MdEntry; 32] }
static MD_MU: Mutex<MdState> = Mutex::new(MdState {
    loaded: false, ents: [MdEntry { jid: [0; 128], devs: [[0; 96]; 8], count: 0 }; 32],
});

unsafe fn ensure_loaded(st: &mut MdState) {
    if st.loaded { return; }
    st.loaded = true;
    kv_get(c"md_devs".as_ptr(), st.ents.as_mut_ptr() as *mut c_void, core::mem::size_of_val(&st.ents), ptr::null_mut());
}

#[no_mangle]
pub unsafe extern "C" fn wa_md_set_devices(jid: *const c_char, devs: *const [c_char; 96], n: usize) {
    if jid.is_null() || *jid == 0 { return; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let mut st = MD_MU.lock().unwrap(); ensure_loaded(&mut st);
    let idx = st.ents.iter().position(|e| buf_str(&e.jid) == j)
        .or_else(|| st.ents.iter().position(|e| e.jid[0] == 0)).unwrap_or(0);
    set_buf(&mut st.ents[idx].jid, j);
    st.ents[idx].count = n.min(8);
    for i in 0..st.ents[idx].count { st.ents[idx].devs[i] = *devs.add(i); }
    kv_put(c"md_devs".as_ptr(), st.ents.as_ptr() as *const c_void, core::mem::size_of_val(&st.ents));
}

#[no_mangle]
pub unsafe extern "C" fn wa_md_get_devices(jid: *const c_char, out: *mut [c_char; 96], max_n: usize) -> usize {
    if jid.is_null() || *jid == 0 { return 0; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let mut st = MD_MU.lock().unwrap(); ensure_loaded(&mut st);
    if let Some(e) = st.ents.iter().find(|e| buf_str(&e.jid) == j) {
        let n = e.count.min(max_n);
        for i in 0..n { *out.add(i) = e.devs[i]; }
        return n;
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn wa_md_add_device(jid: *const c_char, dev: *const c_char) {
    if jid.is_null() || *jid == 0 || dev.is_null() || *dev == 0 { return; }
    let (d, mut devs) = (CStr::from_ptr(dev).to_str().unwrap_or(""), [[0 as c_char; 96]; 8]);
    let n = wa_md_get_devices(jid, devs.as_mut_ptr(), 8);
    if (0..n).any(|i| buf_str(&devs[i]) == d) || n >= 8 { return; }
    set_buf(&mut devs[n], d); wa_md_set_devices(jid, devs.as_ptr(), n + 1);
}

#[no_mangle]
pub unsafe extern "C" fn wa_md_ensure_self(noise: *mut NoiseCtx, ws: *mut c_void, sess: *const WaSession, lid_attr: *const c_char) {
    if (*sess).username == 0 { return; }
    let me = CString::new(format!("{}@s.whatsapp.net", (*sess).username)).unwrap_or_default();
    let olid = if !lid_attr.is_null() && *lid_attr != 0 {
        let s = CStr::from_ptr(lid_attr).to_str().unwrap_or("");
        let clean = if let (Some(c), Some(a)) = (s.find(':'), s.find('@')) { if c < a { format!("{}{}", &s[..c], &s[a..]) } else { s.into() } } else { s.into() };
        let cl = CString::new(clean).unwrap_or_default();
        hist_lid_add(cl.as_ptr(), me.as_ptr()); Some(cl)
    } else { None };
    let mut msig = core::mem::zeroed::<WaSignalSession>();
    if session_load_sig(me.as_ptr(), &mut msig) == 0 { return; }
    let (iq, ky, us) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"key".as_ptr()), wa_node_new(c"user".as_ptr()));
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"encrypt".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"getkey_self".as_ptr());
    wa_node_set_attr(us, c"jid".as_ptr(), olid.as_ref().map_or(me.as_ptr(), |c| c.as_ptr()));
    wa_node_add_child(ky, us); wa_node_add_child(iq, ky); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

#[no_mangle]
pub unsafe extern "C" fn wa_md_fetch_devs(noise: *mut NoiseCtx, ws: *mut c_void, to_jid: *const c_char) {
    let mut devs = [[0 as c_char; 96]; 8];
    let dn = wa_md_get_devices(to_jid, devs.as_mut_ptr(), 8);
    if dn == 0 { return; }
    let (iq, ky, mut miss) = (wa_node_new(c"iq".as_ptr()), wa_node_new(c"key".as_ptr()), 0);
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"get".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"encrypt".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"getkey_self".as_ptr());
    for i in 0..dn {
        let mut dsig = core::mem::zeroed::<WaSignalSession>();
        if session_load_sig(devs[i].as_ptr(), &mut dsig) != 0 {
            let u = wa_node_new(c"user".as_ptr()); wa_node_set_attr(u, c"jid".as_ptr(), devs[i].as_ptr());
            wa_node_add_child(ky, u); miss += 1;
        }
    }
    if miss > 0 { wa_node_add_child(iq, ky); wa_send_node(noise, ws, iq); } else { wa_node_free(ky); }
    wa_node_free(iq);
}
