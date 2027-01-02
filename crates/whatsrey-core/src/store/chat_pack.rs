use core::ffi::{c_char, c_void, CStr};
use std::ffi::CString;
use super::chat_state::{buf_str, set_buf, ChatStore, WaChatMsg, WaContact, STORE_MAX_CONTACTS, STORE_MAX_MSGS, STORE_MU};
use super::lmdb::{kv_del, kv_put};
use super::lmdb_scan::{kv_del_prefix, kv_scan_prefix};

fn fnv32(s: &str) -> u32 {
    s.bytes().fold(2166136261u32, |h, b| (h ^ b as u32).wrapping_mul(16777619))
}

fn msg_key(m: &WaChatMsg) -> CString {
    let (jid, id) = (buf_str(&m.jid), buf_str(&m.id));
    let s = if !id.is_empty() { format!("m:{jid}\x1F{:016x}:{id}", m.ts as u64) }
    else { format!("m:{jid}\x1F{:016x}:{:x}_{:08x}", m.ts as u64, m.from_me & 1, fnv32(buf_str(&m.text))) };
    CString::new(s).unwrap_or_default()
}

fn put_s(buf: &mut Vec<u8>, s: &str) {
    let b = s.as_bytes();
    buf.extend_from_slice(&(b.len() as u16).to_be_bytes());
    buf.extend_from_slice(b);
}

fn get_s(b: &[u8], pos: &mut usize, dst: &mut [c_char]) -> bool {
    if *pos + 2 > b.len() { return false; }
    let n = u16::from_be_bytes([b[*pos], b[*pos + 1]]) as usize;
    *pos += 2;
    if *pos + n > b.len() { return false; }
    let s = core::str::from_utf8(&b[*pos..*pos + n]).unwrap_or("");
    set_buf(dst, s);
    *pos += n;
    true
}

pub unsafe fn put_contact_kv(c: &WaContact) {
    let jid = buf_str(&c.jid);
    if jid.is_empty() { return; }
    if let Ok(k) = CString::new(format!("c:{jid}")) {
        kv_put(k.as_ptr(), c as *const WaContact as *const c_void, core::mem::size_of::<WaContact>());
    }
}

pub unsafe fn put_msg_kv(m: &WaChatMsg) {
    if buf_str(&m.jid).is_empty() { return; }
    let mut buf = Vec::with_capacity(256);
    buf.push((m.from_me & 1) as u8);
    buf.push((m.status & 0xFF) as u8);
    buf.extend_from_slice(&(m.ts as u64).to_be_bytes());
    for s in [buf_str(&m.id), buf_str(&m.text), buf_str(&m.media_path), buf_str(&m.reaction), buf_str(&m.quoted), buf_str(&m.sender)] {
        put_s(&mut buf, s);
    }
    let k = msg_key(m);
    kv_put(k.as_ptr(), buf.as_ptr() as *const c_void, buf.len());
}

pub unsafe fn del_msg_kv(m: &WaChatMsg) {
    if !buf_str(&m.jid).is_empty() { kv_del(msg_key(m).as_ptr()); }
}

unsafe extern "C" fn load_c_cb(_k: *const c_char, _kl: usize, v: *const c_void, vl: usize, ctx: *mut c_void) {
    let st = &mut *(ctx as *mut ChatStore);
    if vl == core::mem::size_of::<WaContact>() && st.contacts.len() < STORE_MAX_CONTACTS { st.contacts.push(*(v as *const WaContact)); }
}

unsafe extern "C" fn load_m_cb(k: *const c_char, kl: usize, v: *const c_void, vl: usize, ctx: *mut c_void) {
    let st = &mut *(ctx as *mut ChatStore);
    if kl <= 2 || st.msgs.len() >= STORE_MAX_MSGS || vl < 10 { return; }
    let kb = core::slice::from_raw_parts(k as *const u8, kl);
    let Some(sep) = kb[2..].iter().position(|&b| b == 0x1F).filter(|&s| s > 0) else { return; };
    let vb = core::slice::from_raw_parts(v as *const u8, vl);
    let mut m: WaChatMsg = core::mem::zeroed();
    set_buf(&mut m.jid, core::str::from_utf8(&kb[2..2 + sep]).unwrap_or(""));
    m.from_me = vb[0] as i32; m.status = vb[1] as i32;
    m.ts = u64::from_be_bytes(vb[2..10].try_into().unwrap()) as i64;
    let mut pos = 10;
    if get_s(vb, &mut pos, &mut m.id) && get_s(vb, &mut pos, &mut m.text) && get_s(vb, &mut pos, &mut m.media_path)
        && get_s(vb, &mut pos, &mut m.reaction) && get_s(vb, &mut pos, &mut m.quoted) && get_s(vb, &mut pos, &mut m.sender)
    { st.msgs.push(m); }
}

#[no_mangle] pub extern "C" fn store_flush() {}
#[no_mangle]
pub unsafe extern "C" fn store_init() {
    let mut st = STORE_MU.lock().unwrap(); st.contacts.clear(); st.msgs.clear();
    let ptr = &mut *st as *mut ChatStore as *mut c_void;
    kv_scan_prefix(c"c:".as_ptr(), Some(load_c_cb), ptr);
    kv_scan_prefix(c"m:".as_ptr(), Some(load_m_cb), ptr);
}
#[no_mangle]
pub unsafe extern "C" fn store_clear() {
    let mut st = STORE_MU.lock().unwrap(); st.contacts.clear(); st.msgs.clear();
    kv_del(c"store".as_ptr()); kv_del_prefix(c"c:".as_ptr()); kv_del_prefix(c"m:".as_ptr());
}
#[no_mangle]
pub unsafe extern "C" fn store_delete_msg(msg_id: *const c_char) {
    if msg_id.is_null() || *msg_id == 0 { return; }
    let target = CStr::from_ptr(msg_id).to_str().unwrap_or("");
    let mut st = STORE_MU.lock().unwrap();
    if let Some(i) = st.msgs.iter().rposition(|m| buf_str(&m.id) == target) { del_msg_kv(&st.msgs[i]); st.msgs.remove(i); }
}
