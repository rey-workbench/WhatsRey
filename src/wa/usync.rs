use crate::wabinary::{encode::encode, Node};
use super::{lid, noise_io::NoiseTransport, pending};

pub fn send_usync(tr: &mut NoiseTransport, jid: &str) {
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "get").with_attr("xmlns", "usync").with_attr("id", "usync_1");
    let mut us = Node::new("usync").with_attr("context", "message").with_attr("mode", "query").with_attr("sid", &format!("wr{:x}", std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_millis()).unwrap_or(0))).with_attr("last", "true").with_attr("index", "0");
    let mut q = Node::new("query");
    q.add_child(Node::new("devices").with_attr("version", "2"));
    q.add_child(Node::new("lid"));
    us.add_child(q);
    let mut list = Node::new("list"); list.add_child(Node::new("user").with_attr("jid", jid));
    us.add_child(list); iq.add_child(us);
    let _ = tr.send(&encode(&iq));
    crate::log_dev!("usync", "query {jid}");
}

pub fn handle_usync_result(tr: &mut NoiseTransport, node: &Node) {
    let Some(list) = node.child("usync").and_then(|u| u.child("list")) else { return; };
    for u in list.children.iter().filter(|c| c.tag == "user") {
        let Some(jid) = u.attr("jid") else { continue; };
        let lid_val = u.child("lid").and_then(|l| l.attr("val")).filter(|v| !v.is_empty());
        if let (Some(l), true) = (lid_val, jid.ends_with("@s.whatsapp.net")) {
            lid::save_mapping(jid, l);
            pending::retarget(jid, l);
            crate::log_dev!("usync", "{jid} -> {l}");
            pending::request_key(tr, l);
        } else {
            pending::request_key(tr, jid);
        }
    }
}
