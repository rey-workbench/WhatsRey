use crate::wabinary::{encode::encode, Node};
use super::noise_io::NoiseTransport;

pub fn send_read_receipt(tr: &mut NoiseTransport, jid: &str, ids: &[String]) {
    let Some(first) = ids.first() else { return; };
    let mut r = Node::new("receipt").with_attr("to", jid).with_attr("type", "read").with_attr("id", first);
    if ids.len() > 1 {
        let mut list = Node::new("list");
        for id in &ids[1..] { list.add_child(Node::new("item").with_attr("id", id)); }
        r.add_child(list);
    }
    let _ = tr.send(&encode(&r));
}

pub fn send_chatstate(tr: &mut NoiseTransport, jid: &str, composing: bool) {
    let mut cs = Node::new("chatstate").with_attr("to", jid);
    cs.add_child(Node::new(if composing { "composing" } else { "paused" }));
    let _ = tr.send(&encode(&cs));
}

pub fn send_presence_sub(tr: &mut NoiseTransport, jid: &str) {
    let p = Node::new("presence").with_attr("type", "subscribe").with_attr("to", jid);
    let _ = tr.send(&encode(&p));
}

pub fn send_pp_req(tr: &mut NoiseTransport, jid: &str) {
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "get").with_attr("xmlns", "w:profile:picture").with_attr("id", "pp_1").with_attr("target", jid);
    iq.add_child(Node::new("picture").with_attr("type", "preview").with_attr("query", "url"));
    let _ = tr.send(&encode(&iq));
}

pub fn handle_pp_result(node: &Node) {
    if let Some(pic) = node.child("picture") {
        if let Some(url) = pic.attr("url") { crate::log_dev!("pp", "url={url}"); }
    }
}
