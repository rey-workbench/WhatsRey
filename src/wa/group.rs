use crate::crypto::sender_key::SenderKey;
use crate::store::{chat, db::{kv_get, kv_put}, signal as sig_store};
use crate::wabinary::{encode::encode, Node};
use super::{lid, noise_io::NoiseTransport, session::WaSession, tx};

pub fn send_group_meta(tr: &mut NoiseTransport, gid: &str) {
    let mut iq = Node::new("iq").with_attr("to", gid).with_attr("type", "get").with_attr("xmlns", "w:g2").with_attr("id", "gmeta_1");
    iq.add_child(Node::new("query").with_attr("request", "interactive"));
    let _ = tr.send(&encode(&iq));
}

pub fn handle_group_meta(node: &Node) {
    let Some(g) = node.child("group") else { return; };
    let gid = node.attr("from").or_else(|| g.attr("id")).unwrap_or("");
    if gid.is_empty() { return; }
    let full_gid = if gid.ends_with("@g.us") { gid.to_string() } else { format!("{gid}@g.us") };
    if let Some(subj) = g.attr("subject") { if !subj.is_empty() { chat::upsert_contact(&full_gid, Some(subj)); } }
    let mut members = Vec::new();
    for p in g.children.iter().filter(|c| c.tag == "participant") {
        if let Some(j) = p.attr("jid") { members.push(lid::strip_dev(j)); }
    }
    if !members.is_empty() { kv_put(&format!("grp:{full_gid}"), members.join("\x1F").as_bytes()); }
}

pub fn get_members(gid: &str) -> Vec<String> {
    let Some(v) = kv_get(&format!("grp:{gid}")) else { return Vec::new(); };
    String::from_utf8_lossy(&v).split('\x1F').filter(|s| !s.is_empty()).map(String::from).collect()
}

pub fn send_group_msg(tr: &mut NoiseTransport, sess: &WaSession, gid: &str, msg_id: &str, pt: &[u8], edit: Option<&str>) {
    let me = format!("{}@s.whatsapp.net", sess.username);
    let members = get_members(gid);
    if members.is_empty() { send_group_meta(tr, gid); }
    let is_new = sig_store::load_sender_key(gid, &me).is_none();
    let mut sk = sig_store::load_sender_key(gid, &me).unwrap_or_else(SenderKey::generate);
    let dist = if is_new { Some(sk.encode_dist(gid)) } else { None };
    let Some(ct) = sk.encrypt(pt) else { return; };
    sig_store::save_sender_key(gid, &me, &sk);

    let mut msg = Node::new("message").with_attr("to", gid).with_attr("id", msg_id).with_attr("type", "text");
    if let Some(e) = edit { msg = msg.with_attr("edit", e); }
    if let Some(dp) = dist {
        let mut parts = Node::new("participants");
        let mut any_pk = false;
        for m in &members {
            let wire = lid::pn_to_lid(m).unwrap_or_else(|| m.clone());
            if let Some((to_n, pk)) = tx::enc_to(sess, &wire, &dp) { parts.add_child(to_n); any_pk |= pk; }
        }
        if !parts.children.is_empty() {
            msg.add_child(parts);
            if any_pk { if let Some(acc) = kv_get("adv_acc") { msg.add_child(Node::bin("device-identity", acc)); } }
        }
    }
    let mut enc = Node::new("enc").with_attr("v", "2").with_attr("type", "skmsg");
    enc.content = ct;
    msg.add_child(enc);
    let _ = tr.send(&encode(&msg));
}
