use std::sync::Mutex;
use crate::wabinary::{encode::encode, Node};
use super::{lid, noise_io::NoiseTransport, session::WaSession, tx, usync};

struct Msg { jid: String, msg_id: String, pt: Vec<u8>, edit: Option<String> }
static QUEUE: Mutex<Vec<Msg>> = Mutex::new(Vec::new());

pub fn enqueue(tr: &mut NoiseTransport, jid: &str, msg_id: &str, pt: &[u8], edit: Option<&str>) {
    QUEUE.lock().unwrap().push(Msg { jid: jid.into(), msg_id: msg_id.into(), pt: pt.to_vec(), edit: edit.map(String::from) });
    if jid.ends_with("@s.whatsapp.net") && lid::pn_to_lid(jid).is_none() { usync::send_usync(tr, jid); }
    else { request_key(tr, jid); }
    crate::log_dev!("tx", "queued msg {msg_id} for {jid}");
}

pub fn request_key(tr: &mut NoiseTransport, jid: &str) {
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "get").with_attr("xmlns", "encrypt").with_attr("id", "getkey_1");
    let mut key = Node::new("key");
    key.add_child(Node::new("user").with_attr("jid", jid));
    iq.add_child(key);
    let _ = tr.send(&encode(&iq));
}

pub fn retarget(pn: &str, lid_jid: &str) {
    for m in QUEUE.lock().unwrap().iter_mut().filter(|m| m.jid == pn) { m.jid = lid_jid.into(); }
}

pub fn flush(tr: &mut NoiseTransport, sess: &WaSession, jid: &str) {
    let items: Vec<Msg> = {
        let mut q = QUEUE.lock().unwrap();
        let (hit, rest): (Vec<Msg>, Vec<Msg>) = q.drain(..).partition(|m| m.jid == jid);
        *q = rest;
        hit
    };
    for m in items {
        crate::log_dev!("tx", "flushing queued msg {} to {}", m.msg_id, m.jid);
        tx::send_encrypted(tr, sess, &m.jid, &m.msg_id, &m.pt, m.edit.as_deref());
    }
}
