use crate::crypto::{signal::{strip_05, SignalSession}, xeddsa};
use crate::store::signal as sig_store;
use crate::wabinary::{encode::encode, Node};
use super::{noise_io::NoiseTransport, pending, session::WaSession};

pub fn upload_prekeys(tr: &mut NoiseTransport, sess: &WaSession) {
    let pks = sig_store::ensure_prekeys(30);
    let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "set").with_attr("xmlns", "encrypt").with_attr("id", "pk_up_1");
    iq.add_child(Node::bin("registration", sess.reg_id.to_be_bytes().to_vec()));
    iq.add_child(Node::bin("type", vec![0x05]));
    iq.add_child(Node::bin("identity", sess.ident_kp.pub_k.to_vec()));
    let mut list = Node::new("list");
    for p in pks.iter().take(30) {
        let mut k = Node::new("key");
        k.add_child(Node::bin("id", p.id.to_be_bytes()[1..4].to_vec()));
        k.add_child(Node::bin("value", p.kp.pub_k.to_vec()));
        list.add_child(k);
    }
    iq.add_child(list);
    let mut sk = Node::new("skey");
    sk.add_child(Node::bin("id", sess.skey_id.to_be_bytes()[1..4].to_vec()));
    sk.add_child(Node::bin("value", sess.skey_kp.pub_k.to_vec()));
    let mut msg = [0x05u8; 33]; msg[1..].copy_from_slice(&sess.skey_kp.pub_k);
    sk.add_child(Node::bin("signature", xeddsa::sign(&sess.ident_kp.priv_k, &msg).to_vec()));
    iq.add_child(sk);
    let _ = tr.send(&encode(&iq));
    crate::log_dev!("tx", "uploaded {} prekeys", pks.len().min(30));
}

fn be_u32(b: &[u8]) -> u32 {
    let mut v = 0u32;
    for &x in b.iter().take(4) { v = (v << 8) | x as u32; }
    v
}

pub fn handle_iq_result(tr: &mut NoiseTransport, node: &Node, sess: &WaSession) {
    let Some(list) = node.child("list") else { return; };
    for user in list.children.iter().filter(|c| c.tag == "user") {
        let Some(jid) = user.attr("jid") else { continue; };
        let (Some(reg), Some(idn), Some(skey)) = (user.child("registration"), user.child("identity"), user.child("skey")) else { continue; };
        let (Some(sid), Some(sval)) = (skey.child("id"), skey.child("value")) else { continue; };
        let r_pk = user.child("key").and_then(|k| Some((be_u32(&k.child("id")?.content), strip_05(&k.child("value")?.content))));
        let r_id = strip_05(&idn.content);
        let r_sk = strip_05(&sval.content);
        let s = SignalSession::init_outbound(
            &sess.ident_kp, be_u32(&reg.content), &r_id, be_u32(&sid.content), &r_sk,
            r_pk.as_ref().map(|(id, k)| (*id, k)),
        );
        sig_store::save_session(jid, &s);
        crate::log_dev!("iq", "initialized outbound signal session for {jid}");
        pending::flush(tr, sess, jid);
    }
}
