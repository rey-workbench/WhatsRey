use core::ffi::{c_char, c_int, c_void, CStr};
use std::fs::{self, OpenOptions};
use std::io::Write;
use std::os::unix::fs::OpenOptionsExt;
use std::sync::Mutex;
use super::path::store_path;

pub const STORE_MAX_CONTACTS: usize = 1024;
pub const STORE_MAX_MSGS: usize = 16384;
pub const WA_STATUS_SERVER_ACK: c_int = 2;
pub const WA_STATUS_READ: c_int = 4;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct WaContact {
    pub jid: [c_char; 128],
    pub name: [c_char; 128],
    pub last_msg: [c_char; 256],
    pub last_ts: i64,
    pub unread: c_int,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct WaChatMsg {
    pub jid: [c_char; 128],
    pub id: [c_char; 64],
    pub from_me: c_int,
    pub status: c_int,
    pub ts: i64,
    pub text: [c_char; 2048],
    pub media_path: [c_char; 192],
    pub reaction: [c_char; 16],
    pub quoted: [c_char; 128],
    pub sender: [c_char; 64],
}

pub struct ChatStore {
    pub contacts: Vec<WaContact>,
    pub msgs: Vec<WaChatMsg>,
    pub batch_depth: i32,
}

pub static STORE_MU: Mutex<ChatStore> = Mutex::new(ChatStore { contacts: Vec::new(), msgs: Vec::new(), batch_depth: 0 });

pub fn buf_str(b: &[c_char]) -> &str {
    let bytes = unsafe { core::slice::from_raw_parts(b.as_ptr() as *const u8, b.len()) };
    let n = bytes.iter().position(|&c| c == 0).unwrap_or(bytes.len());
    core::str::from_utf8(&bytes[..n]).unwrap_or("")
}

pub fn set_buf(dst: &mut [c_char], s: &str) {
    let b = s.as_bytes();
    let n = b.len().min(dst.len() - 1);
    unsafe { core::ptr::copy_nonoverlapping(b.as_ptr(), dst.as_mut_ptr() as *mut u8, n); }
    dst[n] = 0;
}

pub fn flatten_preview(s: &str, dst: &mut [c_char]) {
    let mut i = 0;
    for &b in s.as_bytes() {
        if i + 1 >= dst.len() { break; }
        dst[i] = if matches!(b, b'\n' | b'\r' | b'\t') { b' ' as c_char } else { b as c_char };
        i += 1;
    }
    dst[i] = 0;
}

#[no_mangle]
pub unsafe extern "C" fn store_jid_path(prefix: *const c_char, jid: *const c_char, ext: *const c_char, out: *mut c_char, cap: usize) {
    let p = if prefix.is_null() { "" } else { CStr::from_ptr(prefix).to_str().unwrap_or("") };
    let j = if jid.is_null() { "" } else { CStr::from_ptr(jid).to_str().unwrap_or("") };
    let e = if ext.is_null() { "" } else { CStr::from_ptr(ext).to_str().unwrap_or("") };
    let clean: String = j.chars().map(|c| if matches!(c, '@' | ':' | '/' | '\\') { '_' } else { c }).collect();
    if let Ok(cf) = std::ffi::CString::new(format!("{p}{clean}{e}")) { store_path(cf.as_ptr(), out, cap); }
}

#[no_mangle]
pub unsafe extern "C" fn store_write_atomic(path: *const c_char, buf: *const c_void, len: usize) -> c_int {
    if path.is_null() { return -1; }
    let Ok(p) = CStr::from_ptr(path).to_str() else { return -1; };
    let tmp = format!("{p}.tmp");
    let ok = OpenOptions::new().write(true).create(true).truncate(true).mode(0o600).open(&tmp)
        .and_then(|mut f| if len > 0 { f.write_all(core::slice::from_raw_parts(buf as *const u8, len)) } else { Ok(()) })
        .and_then(|_| fs::rename(&tmp, p)).is_ok();
    if !ok { let _ = fs::remove_file(&tmp); -1 } else { 0 }
}
