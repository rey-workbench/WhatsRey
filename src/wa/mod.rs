pub mod appstate; pub mod devices; pub mod dispatch; pub mod group;
pub mod history;
pub mod iq;
pub mod lid;
pub mod media;
pub mod msg_pb;
pub mod noise_io;
pub mod pair;
pub mod pending;
pub mod rx;
pub mod session;
pub mod state;
pub mod tx;
pub mod usync;

use std::sync::mpsc::{self, Receiver, Sender};
use std::time::{Duration, Instant};
use crate::config::{WA_HOST, WA_PATH, WA_PORT};
use crate::net::{http, ws::WsClient};
use crate::proto::WA_VER_TERTIARY;
use crate::wabinary::{decode::decode, encode::encode, Node};
use noise_io::NoiseTransport;
use session::WaSession;

#[derive(Debug, Clone)]
pub enum WaEvent { State(String, String), Qr(String), Refresh }
#[derive(Debug, Clone)]
pub enum UiCmd {
    SendText { jid: String, id: String, text: String, quoted: Option<String> },
    SendMedia { jid: String, id: String, path: String, caption: String },
    React { jid: String, target_id: String, from_me: bool, emoji: String },
    Revoke { jid: String, target_id: String, from_me: bool },
    Block { jid: String, block: bool },
    ChatState { jid: String, composing: bool },
    ReadReceipt { jid: String, ids: Vec<String> },
    Reset,
}

pub fn spawn_worker(ev_tx: Sender<WaEvent>) -> Sender<UiCmd> {
    let (cmd_tx, cmd_rx) = mpsc::channel();
    std::thread::spawn(move || worker_loop(ev_tx, cmd_rx));
    cmd_tx
}
fn worker_loop(ev_tx: Sender<WaEvent>, cmd_rx: Receiver<UiCmd>) {
    if let Some(v) = (0..3).find_map(|_| http::fetch_wa_ver(WA_HOST, WA_PORT)) {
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
            std::thread::sleep(Duration::from_secs(backoff)); backoff = (backoff * 2).min(32); continue;
        };
        crate::log_dev!("wa", "ws ok, starting noise handshake (payload={}B)", payload.len());
        let Some(mut tr) = NoiseTransport::handshake(ws, &sess.noise_kp, &payload) else {
            crate::log_dev!("wa", "noise handshake failed");
            let _ = ev_tx.send(WaEvent::State("DISCONNECTED".into(), "handshake failed".into()));
            std::thread::sleep(Duration::from_secs(backoff)); backoff = (backoff * 2).min(32); continue;
        };
        crate::log_dev!("wa", "noise handshake ok");
        backoff = 1;
        let mut last_ping = Instant::now();
        'conn: loop {
            while let Ok(cmd) = cmd_rx.try_recv() {
                match cmd {
                    UiCmd::SendText { jid, id, text, quoted } => tx::send_text(&mut tr, &sess, &jid, &id, &text, quoted.as_deref()),
                    UiCmd::SendMedia { jid, id, path, caption } => media::send_media_file(&mut tr, &sess, &jid, &id, &path, &caption),
                    UiCmd::React { jid, target_id, from_me, emoji } => tx::send_reaction(&mut tr, &sess, &jid, &format!("R{target_id}"), &target_id, from_me, &emoji),
                    UiCmd::Revoke { jid, target_id, from_me } => tx::send_revoke(&mut tr, &sess, &jid, &format!("D{target_id}"), &target_id, from_me),
                    UiCmd::Block { jid, block } => tx::send_block(&mut tr, &jid, block),
                    UiCmd::ChatState { jid, composing } => state::send_chatstate(&mut tr, &jid, composing),
                    UiCmd::ReadReceipt { jid, ids } => state::send_read_receipt(&mut tr, &jid, &ids),
                    UiCmd::Reset => { WaSession::clear(); let _ = ev_tx.send(WaEvent::State("AUTH".into(), String::new())); break 'conn; }
                }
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
                Some(node) => if !dispatch::dispatch_node(&mut tr, &node, &mut sess, &ev_tx) { break; },
            }
        }
    }
}
