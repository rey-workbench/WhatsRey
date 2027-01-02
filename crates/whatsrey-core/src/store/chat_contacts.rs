use core::ffi::{c_char, c_int, CStr};
use super::chat_book::{book_flush, book_get, book_put};
use super::chat_pack::put_contact_kv;
use super::chat_state::{buf_str, set_buf, ChatStore, WaContact, STORE_MAX_CONTACTS, STORE_MU};

#[no_mangle]
pub extern "C" fn store_begin_batch() { STORE_MU.lock().unwrap().batch_depth += 1; }

#[no_mangle]
pub unsafe extern "C" fn store_end_batch() {
    let mut st = STORE_MU.lock().unwrap();
    if st.batch_depth > 0 { st.batch_depth -= 1; }
    if st.batch_depth == 0 { book_flush(); }
}

pub unsafe fn find_or_add<'a>(st: &'a mut ChatStore, jid: &str) -> Option<&'a mut WaContact> {
    if let Some(i) = st.contacts.iter().position(|c| buf_str(&c.jid) == jid) { return Some(&mut st.contacts[i]); }
    if st.contacts.len() >= STORE_MAX_CONTACTS { return None; }
    let mut c: WaContact = core::mem::zeroed();
    set_buf(&mut c.jid, jid);
    if let Some(bn) = book_get(jid) { set_buf(&mut c.name, &bn); }
    st.contacts.push(c);
    st.contacts.last_mut()
}

#[no_mangle]
pub unsafe extern "C" fn store_upsert_contact(jid: *const c_char, name: *const c_char) {
    if jid.is_null() || *jid == 0 { return; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let n = if name.is_null() { "" } else { CStr::from_ptr(name).to_str().unwrap_or("") };
    let mut st = STORE_MU.lock().unwrap();
    let prev = st.contacts.len();
    let idx = if let Some(c) = find_or_add(&mut st, j) {
        let mut chg = false;
        if !n.is_empty() && n != "~" && buf_str(&c.name).is_empty() { set_buf(&mut c.name, n); chg = true; }
        Some((chg, *c))
    } else { None };
    if let Some((chg, c)) = idx { if chg || st.contacts.len() != prev { put_contact_kv(&c); } }
}

#[no_mangle]
pub unsafe extern "C" fn store_update_contact_name(jid: *const c_char, name: *const c_char) {
    if jid.is_null() || *jid == 0 || name.is_null() || *name == 0 { return; }
    let (j, n) = (CStr::from_ptr(jid).to_str().unwrap_or(""), CStr::from_ptr(name).to_str().unwrap_or(""));
    let mut st = STORE_MU.lock().unwrap();
    book_put(j, n, st.batch_depth == 0);
    if let Some(c) = st.contacts.iter_mut().find(|c| buf_str(&c.jid) == j) {
        if buf_str(&c.name) != n { set_buf(&mut c.name, n); put_contact_kv(c); }
    }
}

#[no_mangle]
pub unsafe extern "C" fn store_get_contact_name(jid: *const c_char, out: *mut c_char, cap: usize) -> c_int {
    if jid.is_null() || out.is_null() || cap == 0 { return -1; }
    *out = 0;
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let st = STORE_MU.lock().unwrap();
    if let Some(c) = st.contacts.iter().find(|c| buf_str(&c.jid) == j && !buf_str(&c.name).is_empty()) {
        set_buf(core::slice::from_raw_parts_mut(out, cap), buf_str(&c.name));
        return 0;
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn store_mark_read(jid: *const c_char) {
    if jid.is_null() || *jid == 0 { return; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let mut st = STORE_MU.lock().unwrap();
    if let Some(c) = st.contacts.iter_mut().find(|c| buf_str(&c.jid) == j && c.unread > 0) {
        c.unread = 0; put_contact_kv(c);
    }
}

#[no_mangle]
pub unsafe extern "C" fn store_inc_unread(jid: *const c_char, delta: c_int) {
    if jid.is_null() || *jid == 0 || delta <= 0 { return; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let mut st = STORE_MU.lock().unwrap();
    if let Some(c) = find_or_add(&mut st, j) { c.unread += delta; put_contact_kv(c); }
}

#[no_mangle]
pub unsafe extern "C" fn store_get_contacts(out: *mut WaContact, max_out: usize) -> usize {
    let st = STORE_MU.lock().unwrap();
    let mut v: Vec<WaContact> = st.contacts.clone();
    drop(st);
    v.sort_by(|a, b| b.last_ts.cmp(&a.last_ts));
    let n = v.len().min(max_out);
    if n > 0 { core::ptr::copy_nonoverlapping(v.as_ptr(), out, n); }
    n
}
