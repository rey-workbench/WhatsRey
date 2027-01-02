use std::io::{Read, Write};
use crate::config::WA_ORIGIN;
use super::{connect_tls, has_crlf};

fn http_do(method: &str, host: &str, port: u16, path: &str, body: Option<&[u8]>, hops: u8) -> Option<Vec<u8>> {
    if has_crlf(host) || has_crlf(path) { return None; }
    let mut tls = connect_tls(host, port)?;
    let req = if let Some(b) = body {
        format!("{method} {path} HTTP/1.0\r\nHost: {host}\r\nOrigin: {WA_ORIGIN}\r\nContent-Type: application/octet-stream\r\nContent-Length: {}\r\n\r\n", b.len())
    } else {
        format!("{method} {path} HTTP/1.0\r\nHost: {host}\r\nUser-Agent: WhatsRey\r\n\r\n")
    };
    tls.write_all(req.as_bytes()).ok()?;
    if let Some(b) = body { tls.write_all(b).ok()?; }
    let mut buf = Vec::new();
    let mut tmp = [0u8; 4096];
    while buf.len() < 64 * 1024 * 1024 {
        match tls.read(&mut tmp) { Ok(0) | Err(_) => break, Ok(n) => buf.extend_from_slice(&tmp[..n]) }
    }
    let end = buf.windows(4).position(|w| w == b"\r\n\r\n")?;
    let hdr = String::from_utf8_lossy(&buf[..end]);
    let status = hdr.lines().next()?;
    if !status.starts_with("HTTP/1.") { return None; }
    if body.is_none() && hops > 0 && (status.contains(" 301 ") || status.contains(" 302 ") || status.contains(" 307 ") || status.contains(" 308 ")) {
        for line in hdr.lines().skip(1) {
            if let Some(loc) = line.strip_prefix("Location: ").or_else(|| line.strip_prefix("location: ")) {
                if let Some(rest) = loc.trim().strip_prefix("https://") {
                    let (nh, np) = rest.split_once('/').map_or((rest, "/".to_string()), |(a, b)| (a, format!("/{b}")));
                    return http_do("GET", nh, 443, &np, None, hops - 1);
                }
            }
        }
        return None;
    }
    if !status.contains(" 200 ") { return None; }
    Some(buf[end + 4..].to_vec())
}

pub fn get(host: &str, port: u16, path: &str) -> Option<Vec<u8>> { http_do("GET", host, port, path, None, 4) }
pub fn post(host: &str, port: u16, path: &str, body: &[u8]) -> Option<Vec<u8>> { http_do("POST", host, port, path, Some(body), 0) }

pub fn fetch_wa_ver(host: &str, port: u16) -> Option<u32> {
    let mut tls = connect_tls(host, port)?;
    tls.write_all(format!("HEAD / HTTP/1.0\r\nHost: {host}\r\n\r\n").as_bytes()).ok()?;
    let mut buf = Vec::new();
    let mut tmp = [0u8; 2048];
    while buf.len() < 16384 {
        let n = tls.read(&mut tmp).ok()?;
        if n == 0 { break; }
        buf.extend_from_slice(&tmp[..n]);
        if String::from_utf8_lossy(&buf).contains("cv=") { break; }
    }
    let s = String::from_utf8_lossy(&buf);
    let i = s.find("cv=")?;
    let d: String = s[i + 3..].chars().take_while(|c| c.is_ascii_digit()).collect();
    d.parse::<u32>().ok().filter(|&v| v > 1_000_000_000)
}
