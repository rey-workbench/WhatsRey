use std::sync::Mutex;
use super::db::{kv_del, kv_put, kv_scan_prefix};

#[derive(Clone, Default)]
pub struct Contact { pub jid: String, pub name: String, pub last_msg: String, pub last_ts: i64, pub unread: i32 }

#[derive(Clone, Default)]
pub struct ChatMsg {
    pub jid: String, pub id: String, pub from_me: bool, pub status: i32,
    pub ts: i64, pub text: String, pub reaction: String, pub quoted: String,
}

static STORE: Mutex<(Vec<Contact>, Vec<ChatMsg>)> = Mutex::new((Vec::new(), Vec::new()));

pub fn init() {
    let mut g = STORE.lock().unwrap();
    g.0.clear(); g.1.clear();
    for (k, v) in kv_scan_prefix("c:") {
        let s = String::from_utf8_lossy(&v);
        let mut p = s.splitn(4, '\x1F');
        g.0.push(Contact {
            jid: k[2..].into(), name: p.next().unwrap_or("").into(),
            last_msg: p.next().unwrap_or("").into(), last_ts: p.next().and_then(|x| x.parse().ok()).unwrap_or(0),
            unread: p.next().and_then(|x| x.parse().ok()).unwrap_or(0),
        });
    }
    for (k, v) in kv_scan_prefix("m:") {
        let s = String::from_utf8_lossy(&v);
        let mut p = s.splitn(7, '\x1F');
        if let Some((jid, _)) = k[2..].split_once('\x1F') {
            g.1.push(ChatMsg {
                jid: jid.into(), id: p.next().unwrap_or("").into(), from_me: p.next() == Some("1"),
                status: p.next().and_then(|x| x.parse().ok()).unwrap_or(0),
                ts: p.next().and_then(|x| x.parse().ok()).unwrap_or(0),
                text: p.next().unwrap_or("").into(), reaction: p.next().unwrap_or("").into(), quoted: p.next().unwrap_or("").into(),
            });
        }
    }
}

pub fn upsert_contact(jid: &str, name: Option<&str>) {
    let mut g = STORE.lock().unwrap();
    let c = if let Some(c) = g.0.iter_mut().find(|c| c.jid == jid) { c }
    else { g.0.push(Contact { jid: jid.into(), ..Default::default() }); g.0.last_mut().unwrap() };
    if let Some(n) = name { if !n.is_empty() && c.name.is_empty() { c.name = n.into(); } }
    let val = format!("{}\x1F{}\x1F{}\x1F{}", c.name, c.last_msg, c.last_ts, c.unread);
    kv_put(&format!("c:{jid}"), val.as_bytes());
}

pub fn add_message(jid: &str, id: &str, from_me: bool, ts: i64, status: i32, text: &str) {
    let mut g = STORE.lock().unwrap();
    if let Some(m) = g.1.iter_mut().rev().find(|m| !id.is_empty() && m.id == id) {
        if status > m.status { m.status = status; }
        return;
    }
    let m = ChatMsg { jid: jid.into(), id: id.into(), from_me, status, ts, text: text.into(), ..Default::default() };
    let val = format!("{}\x1F{}\x1F{}\x1F{}\x1F{}\x1F{}\x1F{}", m.id, from_me as u8, status, ts, text, m.reaction, m.quoted);
    kv_put(&format!("m:{jid}\x1F{:016x}:{id}", ts as u64), val.as_bytes());
    g.1.push(m);
    let c = if let Some(c) = g.0.iter_mut().find(|c| c.jid == jid) { c }
    else { g.0.push(Contact { jid: jid.into(), ..Default::default() }); g.0.last_mut().unwrap() };
    if ts >= c.last_ts { c.last_msg = text.replace('\n', " "); c.last_ts = ts; }
    let cv = format!("{}\x1F{}\x1F{}\x1F{}", c.name, c.last_msg, c.last_ts, c.unread);
    kv_put(&format!("c:{jid}"), cv.as_bytes());
}

pub fn delete_message(id: &str) {
    let mut g = STORE.lock().unwrap();
    if let Some(i) = g.1.iter().rposition(|m| m.id == id) {
        let m = g.1.remove(i);
        kv_del(&format!("m:{}\x1F{:016x}:{}", m.jid, m.ts as u64, m.id));
    }
}

pub fn update_status(id: &str, status: i32) {
    if let Some(m) = STORE.lock().unwrap().1.iter_mut().rev().find(|m| m.id == id) { if status > m.status { m.status = status; } }
}
pub fn set_reaction(id: &str, emoji: &str) {
    if let Some(m) = STORE.lock().unwrap().1.iter_mut().rev().find(|m| m.id == id) { m.reaction = emoji.into(); }
}
pub fn revoke_message(id: &str) {
    if let Some(m) = STORE.lock().unwrap().1.iter_mut().rev().find(|m| m.id == id) { m.text = "Pesan ini dihapus".into(); m.reaction.clear(); }
}

pub fn get_contacts() -> Vec<Contact> {
    let mut v = STORE.lock().unwrap().0.clone();
    v.sort_by(|a, b| b.last_ts.cmp(&a.last_ts));
    v
}

pub fn get_messages(jid: &str) -> Vec<ChatMsg> {
    let mut v: Vec<ChatMsg> = STORE.lock().unwrap().1.iter().filter(|m| m.jid == jid).cloned().collect();
    v.sort_by_key(|m| m.ts);
    v
}
