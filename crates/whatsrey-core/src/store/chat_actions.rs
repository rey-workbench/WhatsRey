use core::ffi::{c_char, c_int, CStr};
use super::chat_pack::{put_contact_kv, put_msg_kv};
use super::chat_state::{buf_str, flatten_preview, set_buf, STORE_MU, WA_STATUS_READ, WA_STATUS_SERVER_ACK};

#[no_mangle]
pub unsafe extern "C" fn store_set_msg_extra(msg_id: *const c_char, media_path: *const c_char, quoted: *const c_char) {
    if msg_id.is_null() || *msg_id == 0 { return; }
    let id = CStr::from_ptr(msg_id).to_str().unwrap_or("");
    let mut st = STORE_MU.lock().unwrap();
    if let Some(m) = st.msgs.iter_mut().rev().find(|m| buf_str(&m.id) == id) {
        if !media_path.is_null() && *media_path != 0 { set_buf(&mut m.media_path, CStr::from_ptr(media_path).to_str().unwrap_or("")); }
        if !quoted.is_null() && *quoted != 0 { set_buf(&mut m.quoted, CStr::from_ptr(quoted).to_str().unwrap_or("")); }
        put_msg_kv(m);
    }
}

#[no_mangle]
pub unsafe extern "C" fn store_set_msg_sender(msg_id: *const c_char, sender: *const c_char) {
    if msg_id.is_null() || *msg_id == 0 || sender.is_null() || *sender == 0 { return; }
    let (id, snd) = (CStr::from_ptr(msg_id).to_str().unwrap_or(""), CStr::from_ptr(sender).to_str().unwrap_or(""));
    let mut st = STORE_MU.lock().unwrap();
    let Some(i) = st.msgs.iter().rposition(|m| buf_str(&m.id) == id) else { return; };
    set_buf(&mut st.msgs[i].sender, snd);
    let (jid, ts, txt) = (buf_str(&st.msgs[i].jid).to_string(), st.msgs[i].ts, buf_str(&st.msgs[i].text).to_string());
    put_msg_kv(&st.msgs[i]);
    if let Some(c) = st.contacts.iter_mut().find(|c| buf_str(&c.jid) == jid && ts >= c.last_ts) {
        let short = snd.split("  +").next().unwrap_or(snd);
        let line = format!("{short}: {txt}");
        flatten_preview(&line, &mut c.last_msg);
        put_contact_kv(c);
    }
}

#[no_mangle]
pub unsafe extern "C" fn store_set_msg_reaction(msg_id: *const c_char, emoji: *const c_char) {
    if msg_id.is_null() || *msg_id == 0 { return; }
    let id = CStr::from_ptr(msg_id).to_str().unwrap_or("");
    let em = if emoji.is_null() { "" } else { CStr::from_ptr(emoji).to_str().unwrap_or("") };
    let mut st = STORE_MU.lock().unwrap();
    if let Some(m) = st.msgs.iter_mut().rev().find(|m| buf_str(&m.id) == id) { set_buf(&mut m.reaction, em); put_msg_kv(m); }
}

#[no_mangle]
pub unsafe extern "C" fn store_edit_msg(msg_id: *const c_char, new_text: *const c_char) {
    if msg_id.is_null() || *msg_id == 0 || new_text.is_null() { return; }
    let (id, txt) = (CStr::from_ptr(msg_id).to_str().unwrap_or(""), CStr::from_ptr(new_text).to_str().unwrap_or(""));
    let mut st = STORE_MU.lock().unwrap();
    if let Some(m) = st.msgs.iter_mut().rev().find(|m| buf_str(&m.id) == id) { set_buf(&mut m.text, txt); put_msg_kv(m); }
}

#[no_mangle]
pub unsafe extern "C" fn store_update_msg_status(msg_id: *const c_char, status: c_int) -> c_int {
    if msg_id.is_null() || *msg_id == 0 || status <= 0 { return 0; }
    let id = CStr::from_ptr(msg_id).to_str().unwrap_or("");
    let mut st = STORE_MU.lock().unwrap();
    if let Some(m) = st.msgs.iter_mut().rev().find(|m| buf_str(&m.id) == id) {
        if status > m.status { m.status = status; put_msg_kv(m); return 1; }
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn store_get_unread_ids(jid: *const c_char, out: *mut [c_char; 64], max_out: usize) -> usize {
    if jid.is_null() || *jid == 0 || max_out == 0 { return 0; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let st = STORE_MU.lock().unwrap();
    let mut cnt = 0;
    for m in st.msgs.iter().rev() {
        if cnt >= max_out { break; }
        if m.from_me == 0 && !buf_str(&m.id).is_empty() && m.status < WA_STATUS_READ && buf_str(&m.jid) == j {
            set_buf(&mut *out.add(cnt), buf_str(&m.id)); cnt += 1;
        }
    }
    cnt
}

#[no_mangle]
pub unsafe extern "C" fn store_get_last_msg_status(jid: *const c_char) -> c_int {
    if jid.is_null() || *jid == 0 { return 0; }
    let j = CStr::from_ptr(jid).to_str().unwrap_or("");
    let st = STORE_MU.lock().unwrap();
    let target_ts = st.contacts.iter().find(|c| buf_str(&c.jid) == j).map_or(0, |c| c.last_ts);
    let (mut best_st, mut best_ts) = (0, -1i64);
    for m in st.msgs.iter().rev() {
        if buf_str(&m.jid) != j { continue; }
        let s = if m.from_me != 0 { if m.status > 0 { m.status } else { WA_STATUS_SERVER_ACK } } else { 0 };
        if target_ts > 0 && m.ts == target_ts { return s; }
        if m.ts > best_ts { best_ts = m.ts; best_st = s; }
    }
    best_st
}
