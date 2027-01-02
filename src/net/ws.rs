use std::io::{ErrorKind, Read, Write};
use std::time::{Duration, Instant};
use base64::{engine::general_purpose::STANDARD, Engine};
use rand::RngCore;
use crate::config::WA_ORIGIN;
use super::{connect_tls, has_crlf, TlsStream};

pub const OP_CONT: u8 = 0x0;
pub const OP_TEXT: u8 = 0x1;
pub const OP_BINARY: u8 = 0x2;
pub const OP_CLOSE: u8 = 0x8;
pub const OP_PING: u8 = 0x9;
pub const OP_PONG: u8 = 0xA;
pub struct WsClient { pub tls: TlsStream, rx_buf: Vec<u8>, rx_pos: usize }
impl WsClient {
    pub fn connect(host: &str, port: u16, path: &str) -> Option<Self> {
        if has_crlf(host) || has_crlf(path) { return None; }
        let mut tls = connect_tls(host, port)?;
        let mut nonce = [0u8; 16]; rand::thread_rng().fill_bytes(&mut nonce);
        let key = STANDARD.encode(nonce);
        let req = format!(
            "GET {path} HTTP/1.1\r\nHost: {host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\
             Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\nOrigin: {WA_ORIGIN}\r\n\
             User-Agent: Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36\r\n\r\n"
        );
        tls.write_all(req.as_bytes()).ok()?;
        let (mut rx, mut tmp) = (Vec::new(), [0u8; 1024]);
        let end = loop {
            let n = tls.read(&mut tmp).ok()?;
            if n == 0 { return None; }
            rx.extend_from_slice(&tmp[..n]);
            if let Some(p) = rx.windows(4).position(|w| w == b"\r\n\r\n") { break p; }
            if rx.len() > 8192 { return None; }
        };
        if !rx.starts_with(b"HTTP/1.1 101") { return None; }
        let _ = tls.sock.set_read_timeout(None);
        Some(Self { tls, rx_buf: rx, rx_pos: end + 4 })
    }
    pub fn set_read_timeout_ms(&mut self, ms: u64) { let _ = self.tls.sock.set_read_timeout(Some(Duration::from_millis(ms))); }
    fn read_exact(&mut self, dst: &mut [u8], idle_ok: bool) -> Result<(), bool> {
        let mut got = 0;
        if self.rx_pos < self.rx_buf.len() {
            let take = (self.rx_buf.len() - self.rx_pos).min(dst.len());
            dst[..take].copy_from_slice(&self.rx_buf[self.rx_pos..self.rx_pos + take]);
            self.rx_pos += take; got += take;
            if self.rx_pos == self.rx_buf.len() { self.rx_buf.clear(); self.rx_pos = 0; }
        }
        let deadline = Instant::now() + Duration::from_secs(15);
        while got < dst.len() {
            match self.tls.read(&mut dst[got..]) {
                Ok(0) => { crate::log_dev!("ws", "EOF"); return Err(false); }
                Ok(n) => got += n,
                Err(e) if e.kind() == ErrorKind::Interrupted => continue,
                Err(e) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) => {
                    if idle_ok && got == 0 { return Err(true); }
                    if Instant::now() >= deadline { crate::log_dev!("ws", "mid-frame timeout"); return Err(false); }
                }
                Err(e) => { crate::log_dev!("ws", "read err: {e}"); return Err(false); }
            }
        }
        Ok(())
    }
    pub fn send_frame(&mut self, opcode: u8, data: &[u8]) -> Option<()> {
        let mut f = Vec::with_capacity(14 + data.len());
        f.push(0x80 | (opcode & 0x0F));
        if data.len() <= 125 { f.push(0x80 | data.len() as u8); }
        else if data.len() <= 65535 { f.push(0x80 | 126); f.extend_from_slice(&(data.len() as u16).to_be_bytes()); }
        else { f.push(0x80 | 127); f.extend_from_slice(&(data.len() as u64).to_be_bytes()); }
        let mut mask = [0u8; 4]; rand::thread_rng().fill_bytes(&mut mask);
        f.extend_from_slice(&mask);
        for (i, &b) in data.iter().enumerate() { f.push(b ^ mask[i & 3]); }
        self.tls.write_all(&f).ok()
    }
    pub fn recv_frame(&mut self) -> Result<Option<(u8, Vec<u8>)>, ()> {
        let (mut acc, mut first_op) = (Vec::new(), 0u8);
        loop {
            let mut hdr = [0u8; 2];
            match self.read_exact(&mut hdr, acc.is_empty()) {
                Ok(()) => {}
                Err(true) if acc.is_empty() => return Ok(None),
                Err(_) => return Err(()),
            }
            let (fin, op, masked) = ((hdr[0] & 0x80) != 0, hdr[0] & 0x0F, (hdr[1] & 0x80) != 0);
            let mut plen = (hdr[1] & 0x7F) as u64;
            if plen == 126 { let mut b = [0u8; 2]; self.read_exact(&mut b, false).map_err(|_| ())?; plen = u16::from_be_bytes(b) as u64; }
            else if plen == 127 { let mut b = [0u8; 8]; self.read_exact(&mut b, false).map_err(|_| ())?; plen = u64::from_be_bytes(b); }
            if plen > 16 * 1024 * 1024 || acc.len().saturating_add(plen as usize) > 32 * 1024 * 1024 { return Err(()); }
            let mut mask = [0u8; 4]; if masked { self.read_exact(&mut mask, false).map_err(|_| ())?; }
            let mut pay = vec![0u8; plen as usize]; if plen > 0 { self.read_exact(&mut pay, false).map_err(|_| ())?; }
            if masked { for (i, b) in pay.iter_mut().enumerate() { *b ^= mask[i & 3]; } }
            if op == OP_PING { let _ = self.send_frame(OP_PONG, &pay); continue; }
            if op == OP_PONG { continue; }
            if op == OP_CLOSE { crate::log_dev!("ws", "OP_CLOSE ({:?})", &pay); return Err(()); }
            if op != OP_CONT { first_op = op; }
            acc.extend_from_slice(&pay);
            if fin { return Ok(Some((first_op, acc))); }
        }
    }
}
