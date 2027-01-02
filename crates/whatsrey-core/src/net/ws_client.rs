use core::ffi::{c_char, c_int, c_void, CStr};
use crate::noise::RAND_bytes;
use super::socket::net_socket_clear_recv_timeout;
use super::tls::{net_has_crlf, net_ssl_write_exact, net_tcp_tls_connect, ws_tls_close};
use super::{EVP_EncodeBlock, WsTls, SSL_read};

const WA_ORIGIN: &str = "https://web.whatsapp.com";

#[no_mangle]
pub unsafe extern "C" fn ws_tls_connect(ws: *mut WsTls, host: *const c_char, port: u16, path: *const c_char) -> c_int {
    if net_has_crlf(host) || net_has_crlf(path) { return -1; }
    if net_tcp_tls_connect(ws, host, port) != 0 { return -1; }
    let (mut nonce, mut key_b64) = ([0u8; 16], [0u8; 32]);
    if RAND_bytes(nonce.as_mut_ptr(), 16) != 1 { ws_tls_close(ws); return -1; }
    let n = EVP_EncodeBlock(key_b64.as_mut_ptr(), nonce.as_ptr(), 16) as usize;
    let key = core::str::from_utf8(&key_b64[..n]).unwrap_or("");
    let (Ok(h), Ok(p)) = (CStr::from_ptr(host).to_str(), CStr::from_ptr(path).to_str()) else { ws_tls_close(ws); return -1; };
    let req = format!(
        "GET {p} HTTP/1.1\r\nHost: {h}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\
         Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\nOrigin: {WA_ORIGIN}\r\n\
         User-Agent: Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36\r\n\r\n"
    );
    let w = &mut *ws;
    if net_ssl_write_exact(w.ssl, req.as_ptr(), req.len()) != 0 { ws_tls_close(ws); return -1; }
    let mut total = 0usize;
    let mut hdr_end = None;
    while total < w.rx_buf.len() - 1 {
        let r = SSL_read(w.ssl, w.rx_buf.as_mut_ptr().add(total) as *mut c_void, (w.rx_buf.len() - 1 - total) as c_int);
        if r <= 0 { ws_tls_close(ws); return -1; }
        total += r as usize;
        if let Some(pos) = w.rx_buf[..total].windows(4).position(|win| win == b"\r\n\r\n") { hdr_end = Some(pos); break; }
    }
    let Some(end) = hdr_end else { ws_tls_close(ws); return -1; };
    if !w.rx_buf[..total].starts_with(b"HTTP/1.1 101") { ws_tls_close(ws); return -1; }
    w.rx_pos = end + 4;
    w.rx_len = total;
    net_socket_clear_recv_timeout(w.sock);
    0
}

#[no_mangle]
pub unsafe extern "C" fn ws_tls_send_frame(ws: *mut WsTls, opcode: u8, data: *const u8, len: usize) -> c_int {
    let mut frame = Vec::with_capacity(14 + len);
    frame.push(0x80 | (opcode & 0x0F));
    if len <= 125 {
        frame.push(0x80 | len as u8);
    } else if len <= 65535 {
        frame.push(0x80 | 126);
        frame.extend_from_slice(&(len as u16).to_be_bytes());
    } else {
        frame.push(0x80 | 127);
        frame.extend_from_slice(&(len as u64).to_be_bytes());
    }
    let mut mask = [0u8; 4];
    if RAND_bytes(mask.as_mut_ptr(), 4) != 1 { return -1; }
    frame.extend_from_slice(&mask);
    if len > 0 {
        let src = core::slice::from_raw_parts(data, len);
        for (i, &b) in src.iter().enumerate() { frame.push(b ^ mask[i & 3]); }
    }
    net_ssl_write_exact((*ws).ssl, frame.as_ptr(), frame.len())
}
