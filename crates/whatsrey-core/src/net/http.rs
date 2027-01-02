use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::noise::malloc;
use super::tls::{net_has_crlf, net_ssl_write_exact, net_tcp_tls_connect, ws_tls_close};
use super::{WsTls, SSL_read};

const WA_ORIGIN: &str = "https://web.whatsapp.com";

unsafe fn http_do(
    method: &str, host: *const c_char, port: u16, path: *const c_char,
    req_body: *const u8, req_len: usize, body_out: *mut *mut u8, len_out: *mut usize, hops: i32,
) -> c_int {
    if net_has_crlf(host) || net_has_crlf(path) { return -1; }
    let (Ok(h), Ok(p)) = (CStr::from_ptr(host).to_str(), CStr::from_ptr(path).to_str()) else { return -1; };
    let mut ws = core::mem::zeroed::<WsTls>();
    if net_tcp_tls_connect(&mut ws, host, port) != 0 { return -1; }
    let req = if !req_body.is_null() {
        format!("{method} {p} HTTP/1.0\r\nHost: {h}\r\nOrigin: {WA_ORIGIN}\r\nContent-Type: application/octet-stream\r\nContent-Length: {req_len}\r\n\r\n")
    } else {
        format!("{method} {p} HTTP/1.0\r\nHost: {h}\r\nUser-Agent: WhatsRey\r\n\r\n")
    };
    if net_ssl_write_exact(ws.ssl, req.as_ptr(), req.len()) != 0
        || (!req_body.is_null() && req_len > 0 && net_ssl_write_exact(ws.ssl, req_body, req_len) != 0)
    {
        ws_tls_close(&mut ws); return -1;
    }
    let mut buf = Vec::with_capacity(16384);
    let mut tmp = [0u8; 4096];
    loop {
        if buf.len() + 4096 > 64 * 1024 * 1024 { ws_tls_close(&mut ws); return -1; }
        let n = SSL_read(ws.ssl, tmp.as_mut_ptr() as *mut c_void, 4096);
        if n <= 0 { break; }
        buf.extend_from_slice(&tmp[..n as usize]);
    }
    ws_tls_close(&mut ws);
    let Some(hdr_end) = buf.windows(4).position(|w| w == b"\r\n\r\n") else { return -1; };
    let hdr = String::from_utf8_lossy(&buf[..hdr_end]);
    let Some(status) = hdr.lines().next() else { return -1; };
    if !status.starts_with("HTTP/1.") { return -1; }
    let is_redir = req_body.is_null() && hops > 0
        && (status.contains(" 302 ") || status.contains(" 301 ") || status.contains(" 307 ") || status.contains(" 308 "));
    if is_redir {
        for line in hdr.lines().skip(1) {
            if let Some(loc) = line.strip_prefix("Location: ").or_else(|| line.strip_prefix("location: ")) {
                if let Some(rest) = loc.trim().strip_prefix("https://") {
                    let (nh, np) = rest.split_once('/').map_or((rest, "/"), |(a, b)| (a, b));
                    let np_s = if np.starts_with('/') { np.to_string() } else { format!("/{np}") };
                    if let (Ok(ch), Ok(cp)) = (CString::new(nh), CString::new(np_s)) {
                        return http_do("GET", ch.as_ptr(), 443, cp.as_ptr(), ptr::null(), 0, body_out, len_out, hops - 1);
                    }
                }
            }
        }
        return -1;
    }
    if !status.contains(" 200 ") { return -1; }
    let body = &buf[hdr_end + 4..];
    let out = malloc(body.len() + 1) as *mut u8;
    if out.is_null() { return -1; }
    if !body.is_empty() { ptr::copy_nonoverlapping(body.as_ptr(), out, body.len()); }
    *out.add(body.len()) = 0;
    *body_out = out; *len_out = body.len();
    0
}

#[no_mangle]
pub unsafe extern "C" fn tls_http_get(host: *const c_char, port: u16, path: *const c_char, body_out: *mut *mut u8, len_out: *mut usize) -> c_int {
    http_do("GET", host, port, path, ptr::null(), 0, body_out, len_out, 4)
}

#[no_mangle]
pub unsafe extern "C" fn tls_http_post(host: *const c_char, port: u16, path: *const c_char, req_body: *const u8, req_len: usize, resp_out: *mut *mut u8, resp_len: *mut usize) -> c_int {
    http_do("POST", host, port, path, req_body, req_len, resp_out, resp_len, 0)
}

#[no_mangle]
pub unsafe extern "C" fn tls_http_fetch_wa_ver(host: *const c_char, port: u16) -> u32 {
    if net_has_crlf(host) { return 0; }
    let Ok(h) = CStr::from_ptr(host).to_str() else { return 0; };
    let mut ws = core::mem::zeroed::<WsTls>();
    if net_tcp_tls_connect(&mut ws, host, port) != 0 { return 0; }
    let req = format!("HEAD / HTTP/1.0\r\nHost: {h}\r\n\r\n");
    let mut buf = Vec::with_capacity(4096);
    if net_ssl_write_exact(ws.ssl, req.as_ptr(), req.len()) == 0 {
        let mut tmp = [0u8; 1024];
        while buf.len() < 8192 {
            let n = SSL_read(ws.ssl, tmp.as_mut_ptr() as *mut c_void, 1024);
            if n <= 0 { break; }
            buf.extend_from_slice(&tmp[..n as usize]);
        }
    }
    ws_tls_close(&mut ws);
    let s = String::from_utf8_lossy(&buf);
    let Some(i) = s.find("cv=") else { return 0; };
    let digits: String = s[i + 3..].chars().take_while(|c| c.is_ascii_digit()).collect();
    digits.parse::<u32>().ok().filter(|&v| v > 1_000_000_000).unwrap_or(0)
}
