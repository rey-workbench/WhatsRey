use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use std::sync::Mutex;
use crate::store::chat_contacts::store_upsert_contact;
use crate::store::chat_merge::store_merge_jid;
use crate::store::chat_presence::{store_get_presence, store_set_presence};
use crate::store::chat_state::{buf_str, set_buf};
use crate::store::lmdb::{kv_get, kv_put};

const LID_MAP_MAX: usize = 512;

#[repr(C)]
#[derive(Clone, Copy)]
struct LidEnt { lid: [c_char; 64], pn: [c_char; 64] }
#[repr(C)]
struct LidData { cnt: usize, map: [LidEnt; LID_MAP_MAX] }
struct LidState { loaded: bool, data: LidData }
static LID_MU: Mutex<LidState> = Mutex::new(LidState {
    loaded: false, data: LidData { cnt: 0, map: [LidEnt { lid: [0; 64], pn: [0; 64] }; LID_MAP_MAX] },
});

unsafe fn ensure_loaded(st: &mut LidState) {
    if st.loaded { return; }
    st.loaded = true;
    let sz = core::mem::size_of::<LidData>();
    if kv_get(c"lid_map".as_ptr(), &mut st.data as *mut LidData as *mut c_void, sz, ptr::null_mut()) != 0 || st.data.cnt > LID_MAP_MAX {
        st.data.cnt = 0;
    }
}

fn strip_dev(s: &str) -> String {
    if let (Some(c), Some(a)) = (s.find(':'), s.find('@')) { if c < a { return format!("{}{}", &s[..c], &s[a..]); } }
    s.to_string()
}

#[no_mangle]
pub unsafe extern "C" fn hist_lid_add(lid: *const c_char, pn: *const c_char) {
    if lid.is_null() || *lid == 0 || pn.is_null() || *pn == 0 { return; }
    let (nl, np) = (strip_dev(CStr::from_ptr(lid).to_str().unwrap_or("")), strip_dev(CStr::from_ptr(pn).to_str().unwrap_or("")));
    if let (Ok(cl), Ok(cp)) = (CString::new(nl.as_str()), CString::new(np.as_str())) {
        store_merge_jid(cl.as_ptr(), cp.as_ptr());
        let (mut st, mut ls) = (0, 0i64);
        if store_get_presence(cl.as_ptr(), &mut st, &mut ls) == 0 { store_set_presence(cp.as_ptr(), st, ls); }
    }
    let mut g = LID_MU.lock().unwrap();
    ensure_loaded(&mut g);
    let n = g.data.cnt;
    if n >= LID_MAP_MAX || g.data.map[..n].iter().any(|e| buf_str(&e.lid) == nl) { return; }
    set_buf(&mut g.data.map[n].lid, &nl);
    set_buf(&mut g.data.map[n].pn, &np);
    g.data.cnt += 1;
    kv_put(c"lid_map".as_ptr(), &g.data as *const LidData as *const c_void, core::mem::size_of::<LidData>());
}

#[no_mangle]
pub unsafe extern "C" fn hist_resolve_jid(jid: *const c_char) -> *const c_char {
    if jid.is_null() { return jid; }
    let s = CStr::from_ptr(jid).to_str().unwrap_or("");
    if !s.contains("@lid") { return jid; }
    let nl = strip_dev(s);
    let mut g = LID_MU.lock().unwrap();
    ensure_loaded(&mut g);
    for i in 0..g.data.cnt { if buf_str(&g.data.map[i].lid) == nl { return g.data.map[i].pn.as_ptr(); } }
    jid
}

#[no_mangle]
pub unsafe extern "C" fn hist_pn_to_lid(pn: *const c_char) -> *const c_char {
    if pn.is_null() { return ptr::null(); }
    let s = CStr::from_ptr(pn).to_str().unwrap_or("");
    if !s.contains("@s.whatsapp.net") { return ptr::null(); }
    let np = strip_dev(s);
    let mut g = LID_MU.lock().unwrap();
    ensure_loaded(&mut g);
    for i in 0..g.data.cnt { if buf_str(&g.data.map[i].pn) == np { return g.data.map[i].lid.as_ptr(); } }
    ptr::null()
}

#[no_mangle]
pub unsafe extern "C" fn hist_is_ignored(jid: *const c_char) -> c_int {
    if jid.is_null() || *jid == 0 || CStr::from_ptr(jid) == c"0@s.whatsapp.net" { 1 } else { 0 }
}

#[no_mangle]
pub unsafe extern "C" fn wa_upsert_pushname(jid: *const c_char, name: *const c_char) {
    if jid.is_null() || name.is_null() || *name == 0 { return; }
    let (j, n) = (CStr::from_ptr(jid).to_str().unwrap_or(""), CStr::from_ptr(name).to_str().unwrap_or(""));
    if j.contains("@g.us") { return; }
    let pn = if n.starts_with('~') { n.to_string() } else { format!("~{n}") };
    if let Ok(cp) = CString::new(pn) { store_upsert_contact(jid, cp.as_ptr()); }
}
