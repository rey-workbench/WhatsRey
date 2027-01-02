use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::signal::{WaSenderKey, WaSignalSession};
use super::lmdb::{kv_del, kv_get, kv_put};
use super::{WaSession, WA_SESSION_MAGIC};

fn norm_sig_jid(jid: &str) -> String {
    jid.replacen(":0@", "@", 1)
}

#[no_mangle]
pub unsafe extern "C" fn session_load(s: *mut WaSession) -> c_int {
    if kv_get(c"session".as_ptr(), s as *mut c_void, core::mem::size_of::<WaSession>(), ptr::null_mut()) != 0 { return -1; }
    if (*s).magic == WA_SESSION_MAGIC && (*s).version == 1 { 0 } else { -1 }
}

#[no_mangle]
pub unsafe extern "C" fn session_save(s: *const WaSession) -> c_int {
    kv_put(c"session".as_ptr(), s as *const c_void, core::mem::size_of::<WaSession>())
}

#[no_mangle]
pub unsafe extern "C" fn session_load_sig(jid: *const c_char, s: *mut WaSignalSession) -> c_int {
    let raw = if jid.is_null() { "" } else { CStr::from_ptr(jid).to_str().unwrap_or("") };
    let norm = norm_sig_jid(raw);
    let k = CString::new(format!("sig_{norm}")).unwrap_or_default();
    if kv_get(k.as_ptr(), s as *mut c_void, core::mem::size_of::<WaSignalSession>(), ptr::null_mut()) == 0 { return 0; }
    if norm != raw {
        let k2 = CString::new(format!("sig_{raw}")).unwrap_or_default();
        return kv_get(k2.as_ptr(), s as *mut c_void, core::mem::size_of::<WaSignalSession>(), ptr::null_mut());
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn session_save_sig(jid: *const c_char, s: *const WaSignalSession) {
    let raw = if jid.is_null() { "" } else { CStr::from_ptr(jid).to_str().unwrap_or("") };
    let k = CString::new(format!("sig_{}", norm_sig_jid(raw))).unwrap_or_default();
    kv_put(k.as_ptr(), s as *const c_void, core::mem::size_of::<WaSignalSession>());
}

#[no_mangle]
pub unsafe extern "C" fn session_del_sig(jid: *const c_char) {
    if jid.is_null() || *jid == 0 { return; }
    let raw = CStr::from_ptr(jid).to_str().unwrap_or("");
    let norm = norm_sig_jid(raw);
    if let Ok(k) = CString::new(format!("sig_{norm}")) { kv_del(k.as_ptr()); }
    if norm != raw { if let Ok(k2) = CString::new(format!("sig_{raw}")) { kv_del(k2.as_ptr()); } }
}

#[no_mangle]
pub unsafe extern "C" fn session_load_adv_acc(buf: *mut u8, cap: usize) -> usize {
    let mut n = 0usize;
    if kv_get(c"adv_acc".as_ptr(), buf as *mut c_void, cap, &mut n) == 0 { n } else { 0 }
}

#[no_mangle]
pub unsafe extern "C" fn session_save_adv_acc(buf: *const u8, len: usize) {
    kv_put(c"adv_acc".as_ptr(), buf as *const c_void, len);
}

#[no_mangle]
pub unsafe extern "C" fn session_load_sk(group_id: *const c_char, sender_jid: *const c_char, sk: *mut WaSenderKey) -> c_int {
    let g = if group_id.is_null() { "" } else { CStr::from_ptr(group_id).to_str().unwrap_or("") };
    let s = if sender_jid.is_null() { "" } else { CStr::from_ptr(sender_jid).to_str().unwrap_or("") };
    let k = CString::new(format!("sk_{g}_{s}")).unwrap_or_default();
    kv_get(k.as_ptr(), sk as *mut c_void, core::mem::size_of::<WaSenderKey>(), ptr::null_mut())
}

#[no_mangle]
pub unsafe extern "C" fn session_save_sk(group_id: *const c_char, sender_jid: *const c_char, sk: *const WaSenderKey) {
    let g = if group_id.is_null() { "" } else { CStr::from_ptr(group_id).to_str().unwrap_or("") };
    let s = if sender_jid.is_null() { "" } else { CStr::from_ptr(sender_jid).to_str().unwrap_or("") };
    let k = CString::new(format!("sk_{g}_{s}")).unwrap_or_default();
    kv_put(k.as_ptr(), sk as *const c_void, core::mem::size_of::<WaSenderKey>());
}
