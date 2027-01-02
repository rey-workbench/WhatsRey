use crate::store::db::{kv_del, kv_get, kv_put};

pub fn draft_save(jid: &str, text: &str) {
    let k = format!("draft:{jid}");
    if text.is_empty() { kv_del(&k); } else { kv_put(&k, text.as_bytes()); }
}

pub fn draft_load(jid: &str) -> String {
    kv_get(&format!("draft:{jid}")).map(|v| String::from_utf8_lossy(&v).into_owned()).unwrap_or_default()
}

pub fn pin_is(jid: &str) -> bool { kv_get(&format!("pin:{jid}")).is_some() }

pub fn pin_toggle(jid: &str) -> bool {
    let k = format!("pin:{jid}");
    if kv_get(&k).is_some() { kv_del(&k); false } else { kv_put(&k, b"1"); true }
}

pub fn star_is(id: &str) -> bool { kv_get(&format!("star:{id}")).is_some() }

pub fn star_toggle(id: &str) -> bool {
    let k = format!("star:{id}");
    if kv_get(&k).is_some() { kv_del(&k); false } else { kv_put(&k, b"1"); true }
}
