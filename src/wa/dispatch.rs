use std::sync::mpsc::Sender;
use base64::{engine::general_purpose::STANDARD, Engine};
use crate::config::APP_NAME;
use crate::wabinary::{encode::encode, Node};
use super::{appstate, group, iq, media, noise_io::NoiseTransport, pair, rx, session::WaSession, state, usync, WaEvent};

fn send_ack(tr: &mut NoiseTransport, node: &Node) {
    let (Some(id), Some(from)) = (node.attr("id"), node.attr("from")) else { return; };
    let mut ack = Node::new("ack").with_attr("id", id).with_attr("to", from).with_attr("class", &node.tag);
    if let Some(t) = node.attr("type") { ack = ack.with_attr("type", t); }
    if let Some(p) = node.attr("participant") { ack = ack.with_attr("participant", p); }
    let _ = tr.send(&encode(&ack));
}

fn on_success(tr: &mut NoiseTransport, node: &Node, sess: &WaSession, ev_tx: &Sender<WaEvent>) {
    if let Some(l) = node.attr("lid") { super::lid::save_mapping(&format!("{}@s.whatsapp.net", sess.username), l); }
    iq::upload_prekeys(tr, sess);
    let mut act = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "set").with_attr("xmlns", "passive").with_attr("id", "active_1");
    act.add_child(Node::new("active"));
    let _ = tr.send(&encode(&act));
    let pr = Node::new("presence").with_attr("type", "available").with_attr("name", APP_NAME);
    let _ = tr.send(&encode(&pr));
    media::request_media_conn(tr);
    appstate::request_sync(tr);
    let _ = ev_tx.send(WaEvent::State("CONNECTED".into(), format!("{}@s.whatsapp.net", sess.username)));
    let _ = ev_tx.send(WaEvent::Refresh);
}

pub fn dispatch_node(tr: &mut NoiseTransport, node: &Node, sess: &mut WaSession, ev_tx: &Sender<WaEvent>) -> bool {
    crate::log_dev!("wa", "rx <{}> attrs={:?}", node.tag, node.attrs);
    if node.tag == "stream:error" { return false; }
    if node.tag == "failure" {
        if matches!(node.attr("reason"), Some("401" | "403")) { WaSession::clear(); }
        return false;
    }
    if let Some(pd) = node.child("pair-device") {
        if let Some(r) = pd.child("ref") {
            let rs = String::from_utf8_lossy(&r.content);
            let qr = format!("{rs},{},{},{}", STANDARD.encode(sess.noise_kp.pub_k), STANDARD.encode(sess.ident_kp.pub_k), STANDARD.encode(sess.adv_secret));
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
        on_success(tr, node, sess, ev_tx);
    } else if node.tag == "iq" && node.attr("type") == Some("result") {
        match node.attr("id").unwrap_or("") {
            "usync_1" => usync::handle_usync_result(tr, node),
            "gmeta_1" => group::handle_group_meta(node),
            "pp_1" => state::handle_pp_result(node),
            "appstate_1" => appstate::handle_iq(node),
            "mconn_1" => media::handle_media_conn_iq(node),
            _ => iq::handle_iq_result(tr, node, sess),
        }
    } else if node.tag == "iq" && node.attr("type") == Some("error") {
        if let Some(err) = node.child("error") { crate::log_dev!("iq", "error id={:?} attrs={:?}", node.attr("id"), err.attrs); }
    } else if node.tag == "iq" && node.attr("xmlns") == Some("urn:xmpp:ping") && node.attr("type") == Some("get") {
        if let Some(id) = node.attr("id") {
            let pong = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "result").with_attr("id", id);
            let _ = tr.send(&encode(&pong));
        }
    } else if node.tag == "message" {
        rx::handle_message(tr, node, sess, ev_tx);
    } else if node.tag == "notification" || node.tag == "receipt" {
        if node.tag == "receipt" { rx::handle_receipt(tr, node, sess, ev_tx); }
        if node.tag == "notification" && node.attr("type") == Some("encrypt") { iq::upload_prekeys(tr, sess); }
        send_ack(tr, node);
    } else if node.tag == "presence" || node.tag == "chatstate" {
        rx::handle_presence(node, ev_tx);
    }
    true
}
