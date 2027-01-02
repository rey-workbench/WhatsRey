use core::ffi::{c_char, CStr};
use std::ffi::CString;
use super::chat_pack::{put_contact_kv, put_msg_kv};
use super::chat_state::{buf_str, set_buf, STORE_MU};
use super::lmdb::kv_del;
use super::lmdb_scan::kv_del_prefix;

#[no_mangle]
pub unsafe extern "C" fn store_merge_jid(old_jid: *const c_char, new_jid: *const c_char) {
    if old_jid.is_null() || new_jid.is_null() || *old_jid == 0 || *new_jid == 0 { return; }
    let (old, new) = (CStr::from_ptr(old_jid).to_str().unwrap_or(""), CStr::from_ptr(new_jid).to_str().unwrap_or(""));
    if old == new { return; }
    let mut st = STORE_MU.lock().unwrap();
    let mut changed = false;
    let mut dedup = Vec::with_capacity(st.msgs.len());
    for mut m in st.msgs.drain(..) {
        if buf_str(&m.jid) == old { set_buf(&mut m.jid, new); changed = true; }
        let dup = dedup.iter().any(|x: &super::chat_state::WaChatMsg| {
            x.ts == m.ts && x.from_me == m.from_me && buf_str(&x.jid) == buf_str(&m.jid) && buf_str(&x.text) == buf_str(&m.text)
        });
        if !dup { dedup.push(m); } else { changed = true; }
    }
    st.msgs = dedup;

    let old_idx = st.contacts.iter().position(|c| buf_str(&c.jid) == old);
    let new_idx = st.contacts.iter().position(|c| buf_str(&c.jid) == new);
    if let Some(oi) = old_idx {
        if let Some(ni) = new_idx {
            let oc = st.contacts[oi];
            if buf_str(&st.contacts[ni].name).is_empty() && !buf_str(&oc.name).is_empty() { st.contacts[ni].name = oc.name; }
            if oc.last_ts > st.contacts[ni].last_ts { st.contacts[ni].last_msg = oc.last_msg; st.contacts[ni].last_ts = oc.last_ts; }
            st.contacts.remove(oi);
        } else {
            set_buf(&mut st.contacts[oi].jid, new);
        }
        changed = true;
    }
    if changed {
        if let Ok(k) = CString::new(format!("c:{old}")) { kv_del(k.as_ptr()); }
        if let Ok(k) = CString::new(format!("m:{old}\x1F")) { kv_del_prefix(k.as_ptr()); }
        if let Some(c) = st.contacts.iter().find(|c| buf_str(&c.jid) == new) { put_contact_kv(c); }
        for m in &st.msgs { if buf_str(&m.jid) == new { put_msg_kv(m); } }
    }
}
