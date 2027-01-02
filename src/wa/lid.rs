use crate::store::db::{kv_get, kv_put};

pub fn strip_dev(jid: &str) -> String {
    match jid.split_once('@') {
        Some((u, s)) => format!("{}@{s}", u.split(':').next().unwrap_or(u)),
        None => jid.split(':').next().unwrap_or(jid).to_string(),
    }
}

pub fn save_mapping(pn: &str, lid: &str) {
    if pn.is_empty() || lid.is_empty() { return; }
    let pn_full = strip_dev(&format!("{}@s.whatsapp.net", pn.split('@').next().unwrap_or(pn)));
    let lid_full = strip_dev(&format!("{}@lid", lid.split('@').next().unwrap_or(lid)));
    kv_put(&format!("lid:{pn_full}"), lid_full.as_bytes());
    kv_put(&format!("pn:{lid_full}"), pn_full.as_bytes());
}

pub fn pn_to_lid(jid: &str) -> Option<String> {
    if jid.ends_with("@lid") { return Some(strip_dev(jid)); }
    let base = strip_dev(jid);
    kv_get(&format!("lid:{base}")).and_then(|v| String::from_utf8(v).ok()).map(|s| strip_dev(&s))
}

pub fn lid_to_pn(jid: &str) -> Option<String> {
    if jid.ends_with("@s.whatsapp.net") { return Some(strip_dev(jid)); }
    let base = strip_dev(jid);
    kv_get(&format!("pn:{base}")).and_then(|v| String::from_utf8(v).ok()).map(|s| strip_dev(&s))
}
