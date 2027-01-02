use core::ffi::{c_char, c_int, CStr};
use std::time::{SystemTime, UNIX_EPOCH};
use super::chat_contacts::find_or_add;
use super::chat_pack::{del_msg_kv, put_contact_kv, put_msg_kv};
use super::chat_state::{buf_str, flatten_preview, set_buf, WaChatMsg, STORE_MAX_MSGS, STORE_MU, WA_STATUS_SERVER_ACK};

#[no_mangle]
pub unsafe extern "C" fn store_add_message_ex(jid: *const c_char, id: *const c_char, from_me: c_int, mut ts: i64, status: c_int, text: *const c_char) {
    if jid.is_null() || *jid == 0 || text.is_null() { return; }
    if ts <= 0 { ts = SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs() as i64); }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let id_s = if id.is_null() { "" } else { CStr::from_ptr(id).to_str().unwrap_or("") };
    let txt = CStr::from_ptr(text).to_str().unwrap_or("");
    let mut st = STORE_MU.lock().unwrap();
    for cur in st.msgs.iter_mut().rev() {
        let id_match = !id_s.is_empty() && buf_str(&cur.id) == id_s;
        let dup = id_match || (cur.ts == ts && cur.from_me == from_me && buf_str(&cur.jid) == j && buf_str(&cur.text) == txt);
        if dup {
            if status > cur.status { cur.status = status; put_msg_kv(cur); }
            return;
        }
    }
    let mut m: WaChatMsg = core::mem::zeroed();
    set_buf(&mut m.jid, j);
    if !id_s.is_empty() { set_buf(&mut m.id, id_s); }
    m.from_me = from_me; m.status = status; m.ts = ts;
    set_buf(&mut m.text, txt);
    if st.msgs.len() >= STORE_MAX_MSGS {
        let old = st.msgs.iter().enumerate().min_by_key(|(_, x)| x.ts).map(|(i, _)| i).unwrap_or(0);
        if ts < st.msgs[old].ts { return; }
        del_msg_kv(&st.msgs[old]);
        st.msgs[old] = m;
    } else {
        st.msgs.push(m);
    }
    put_msg_kv(&m);
    if let Some(c) = find_or_add(&mut st, j) {
        if ts >= c.last_ts { flatten_preview(buf_str(&m.text), &mut c.last_msg); c.last_ts = ts; }
        put_contact_kv(c);
    }
}

#[no_mangle]
pub unsafe extern "C" fn store_add_message(jid: *const c_char, from_me: c_int, ts: i64, text: *const c_char) {
    store_add_message_ex(jid, core::ptr::null(), from_me, ts, if from_me != 0 { WA_STATUS_SERVER_ACK } else { 0 }, text);
}

#[no_mangle]
pub unsafe extern "C" fn store_get_messages(jid: *const c_char, out: *mut WaChatMsg, max_out: usize) -> usize {
    if jid.is_null() || max_out == 0 { return 0; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let st = STORE_MU.lock().unwrap();
    let mut v: Vec<WaChatMsg> = st.msgs.iter().filter(|m| buf_str(&m.jid) == j).copied().collect();
    drop(st);
    v.sort_by_key(|m| m.ts);
    let start = v.len().saturating_sub(max_out);
    let slice = &v[start..];
    if !slice.is_empty() { core::ptr::copy_nonoverlapping(slice.as_ptr(), out, slice.len()); }
    slice.len()
}

#[no_mangle]
pub unsafe extern "C" fn store_search_messages(query: *const c_char, out: *mut WaChatMsg, max_out: usize) -> usize {
    if query.is_null() || *query == 0 || max_out == 0 { return 0; }
    let q = CStr::from_ptr(query).to_str().unwrap_or("").to_ascii_lowercase();
    let st = STORE_MU.lock().unwrap();
    let mut cnt = 0;
    for m in st.msgs.iter().rev() {
        if cnt >= max_out { break; }
        if buf_str(&m.text).to_ascii_lowercase().contains(&q) { *out.add(cnt) = *m; cnt += 1; }
    }
    cnt
}
