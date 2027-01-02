use std::sync::mpsc::Sender;
use base64::{engine::general_purpose::STANDARD, Engine};
use crate::wabinary::{encode::encode, Node};
use super::{iq, noise_io::NoiseTransport, pair, rx, session::WaSession, tx, WaEvent};

pub fn dispatch_node(tr: &mut NoiseTransport, node: &Node, sess: &mut WaSession, ev_tx: &Sender<WaEvent>) {
    crate::log_dev!("wa", "rx <{}> children={}", node.tag, node.children.len());
    if let Some(pd) = node.child("pair-device") {
        if let Some(r) = pd.child("ref") {
            let rs = String::from_utf8_lossy(&r.content);
            let qr = format!("{rs},{},{},{}", STANDARD.encode(sess.noise_kp.pub_k), STANDARD.encode(sess.ident_kp.pub_k), STANDARD.encode(sess.adv_secret));
            crate::log_dev!("wa", "qr ready ({}B)", qr.len());
            let _ = ev_tx.send(WaEvent::State("PAIRING".into(), String::new()));
            let _ = ev_tx.send(WaEvent::Qr(qr));
        }
        if let Some(id) = node.attr("id") {
            let ack = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "result").with_attr("id", id);
            let _ = tr.send(&encode(&ack));
        }
    } else if node.child("pair-success").is_some() {
        pair::handle_pair_success(tr, node, sess, ev_tx);
    } else if node.tag == "success" {
        tx::upload_prekeys(tr, sess);
        let _ = ev_tx.send(WaEvent::State("CONNECTED".into(), format!("{}@s.whatsapp.net", sess.username)));
        let _ = ev_tx.send(WaEvent::Refresh);
    } else if node.tag == "iq" && node.attr("type") == Some("result") {
        iq::handle_iq_result(node, sess);
    } else if node.tag == "message" {
        rx::handle_message(tr, node, sess, ev_tx);
    } else if node.tag == "receipt" {
        rx::handle_receipt(node, ev_tx);
    } else if node.tag == "presence" || node.tag == "chatstate" {
        rx::handle_presence(node, ev_tx);
    }
}
