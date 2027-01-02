pub mod noise_io;
pub mod pair;
pub mod session;

use std::sync::mpsc::{self, Receiver, Sender};
use std::time::{Duration, Instant};
use base64::{engine::general_purpose::STANDARD, Engine};
use crate::config::{WA_HOST, WA_PATH, WA_PORT};
use crate::net::{http, ws::WsClient};
use crate::proto::WA_VER_TERTIARY;
use crate::wabinary::{decode::decode, encode::encode, Node};
use noise_io::NoiseTransport;
use session::WaSession;

#[derive(Debug, Clone)]
pub enum WaEvent { State(String, String), Qr(String), Refresh }

#[derive(Debug, Clone)]
pub enum UiCmd { SendText { jid: String, text: String }, Reset }

pub fn spawn_worker(ev_tx: Sender<WaEvent>) -> Sender<UiCmd> {
    let (cmd_tx, cmd_rx) = mpsc::channel();
    std::thread::spawn(move || worker_loop(ev_tx, cmd_rx));
    cmd_tx
}

fn worker_loop(ev_tx: Sender<WaEvent>, cmd_rx: Receiver<UiCmd>) {
    if let Some(v) = http::fetch_wa_ver(WA_HOST, WA_PORT) {
        crate::log_dev!("wa", "ver={v}");
        WA_VER_TERTIARY.store(v, std::sync::atomic::Ordering::Relaxed);
    }
    let mut backoff = 1u64;
    loop {
        let _ = ev_tx.send(WaEvent::State("CONNECTING".into(), String::new()));
        let mut sess = WaSession::load_or_new();
        let payload = sess.handshake_payload();
        let Some(ws) = WsClient::connect(WA_HOST, WA_PORT, WA_PATH) else {
            crate::log_dev!("wa", "ws connect failed");
            let _ = ev_tx.send(WaEvent::State("DISCONNECTED".into(), "connect failed".into()));
            std::thread::sleep(Duration::from_secs(backoff));
            backoff = (backoff * 2).min(32);
            continue;
        };
        crate::log_dev!("wa", "ws ok, starting noise handshake (payload={}B)", payload.len());
        let Some(mut tr) = NoiseTransport::handshake(ws, &sess.noise_kp, &payload) else {
            crate::log_dev!("wa", "noise handshake failed");
            let _ = ev_tx.send(WaEvent::State("DISCONNECTED".into(), "handshake failed".into()));
            std::thread::sleep(Duration::from_secs(backoff));
            backoff = (backoff * 2).min(32);
            continue;
        };
        crate::log_dev!("wa", "noise handshake ok");
        backoff = 1;
        let mut last_ping = Instant::now();
        loop {
            while let Ok(cmd) = cmd_rx.try_recv() {
                if let UiCmd::Reset = cmd { WaSession::clear(); break; }
            }
            if last_ping.elapsed() >= Duration::from_secs(20) {
                let mut iq = Node::new("iq").with_attr("to", "s.whatsapp.net").with_attr("type", "get").with_attr("xmlns", "w:p").with_attr("id", "ping_1");
                iq.add_child(Node::new("ping"));
                let _ = tr.send(&encode(&iq));
                last_ping = Instant::now();
            }
            let pt = match tr.recv() {
                Ok(Some(p)) => p,
                Ok(None) => continue,
                Err(()) => { crate::log_dev!("wa", "recv closed/err"); break; }
            };
            match decode(&pt) {
                None => crate::log_dev!("wa", "decode failed ({}B, f0={:#04x})", pt.len(), pt.first().copied().unwrap_or(0)),
                Some(node) => {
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
                        pair::handle_pair_success(&mut tr, &node, &mut sess, &ev_tx);
                    } else if node.tag == "success" {
                        let _ = ev_tx.send(WaEvent::State("CONNECTED".into(), format!("{}@s.whatsapp.net", sess.username)));
                        let _ = ev_tx.send(WaEvent::Refresh);
                    }
                }
            }
        }
    }
}
