use crate::store::{db::{kv_get, kv_put}, signal as sig_store};
use crate::wabinary::{encode::encode, Node};
use super::{lid, noise_io::NoiseTransport};

fn key(jid: &str) -> String { format!("md:{}", lid::strip_dev(jid)) }

pub fn get_devices(jid: &str) -> Vec<String> {
    let Some(v) = kv_get(&key(jid)) else { return Vec::new(); };
    String::from_utf8_lossy(&v).split('\x1F').filter(|s| !s.is_empty()).map(String::from).collect()
}

pub fn set_devices(jid: &str, devs: &[String]) {
    let joined = devs.join("\x1F");
    kv_put(&key(jid), joined.as_bytes());
}

pub fn add_device(jid: &str, dev: &str) {
    if jid.is_empty() || dev.is_empty() || !dev.contains(':') { return; }
    let base = lid::strip_dev(jid);
    let mut devs = get_devices(&base);
    if !devs.iter().any(|d| d == dev) {
        devs.push(dev.to_string());
        set_devices(&base, &devs);
    }
}

pub fn fetch_missing(tr: &mut NoiseTransport, jid: &str) {
    let devs = get_devices(jid);
    let mut ky = Node::new("key");
    let mut miss = 0;
    for d in devs {
        if sig_store::load_session(&d).is_none() {
            ky.add_child(Node::new("user").with_attr("jid", &d));
            miss += 1;
        }
    }
    if miss > 0 {
        let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "get").with_attr("xmlns", "encrypt").with_attr("id", "getkey_md");
        iq.add_child(ky);
        let _ = tr.send(&encode(&iq));
    }
}
