use core::ffi::{c_uint, c_void};
use core::ptr;
use std::ffi::CString;
use std::fs;
use std::process::Command;
use crate::net::http::tls_http_get;
use crate::noise::{free, EVP_sha256};
use crate::signal::{CRYPTO_memcmp, EVP_Digest};
use super::events::wa_emit_notify;

const APP_VERSION: &str = "1.0.0";
const APP_REPO: &str = "rey/linux-whatsapp";

fn parse_ver(s: &str) -> Option<(u32, u32, u32)> {
    let mut it = s.trim_start_matches(['v', 'V']).split('.');
    Some((it.next()?.parse().ok()?, it.next()?.parse().ok()?, it.next()?.parse().ok()?))
}

fn find_dl_url(json: &str, name: &str) -> Option<(String, String)> {
    let mut rest = json;
    while let Some(i) = rest.find("\"browser_download_url\"") {
        rest = &rest[i + 22..];
        let q1 = rest.find("https://")?;
        let q2 = rest[q1..].find('"')?;
        let url = &rest[q1 + 8..q1 + q2];
        if url.contains(name) {
            let (h, p) = url.split_once('/')?;
            return Some((h.to_string(), format!("/{p}")));
        }
        rest = &rest[q1 + q2 + 1..];
    }
    None
}

unsafe fn verify_sha(buf: &[u8], sums: &str, asset: &str) -> bool {
    let Some(line) = sums.lines().find(|l| l.contains(asset)) else { return false; };
    if line.len() < 64 { return false; }
    let (mut dig, mut dlen) = ([0u8; 32], 0 as c_uint);
    if EVP_Digest(buf.as_ptr() as *const c_void, buf.len(), dig.as_mut_ptr(), &mut dlen, EVP_sha256(), ptr::null()) != 1 || dlen != 32 { return false; }
    let hex: String = dig.iter().map(|b| format!("{b:02x}")).collect();
    CRYPTO_memcmp(hex.as_ptr() as *const c_void, line.as_ptr() as *const c_void, 64) == 0
}

unsafe fn updater_run() {
    let path = CString::new(format!("/repos/{APP_REPO}/releases/latest")).unwrap_or_default();
    let (mut js, mut jl) = (ptr::null_mut(), 0usize);
    if tls_http_get(c"api.github.com".as_ptr(), 443, path.as_ptr(), &mut js, &mut jl) != 0 { return; }
    let jstr = core::str::from_utf8(core::slice::from_raw_parts(js, jl)).unwrap_or("").to_string();
    free(js as *mut c_void);
    let Some(ti) = jstr.find("\"tag_name\"") else { return; };
    let rest = &jstr[ti + 10..];
    let Some(q1) = rest.find('"') else { return; };
    let Some(q2) = rest[q1 + 1..].find('"') else { return; };
    let tag = &rest[q1 + 1..q1 + 1 + q2];
    if parse_ver(tag) <= parse_ver(APP_VERSION) { return; }
    let asset = "whatsrey-linux-ubuntu-24.04-x86_64.tar.gz";
    let (Some((sh, sp)), Some((ph, pp))) = (find_dl_url(&jstr, "SHA256SUMS.txt"), find_dl_url(&jstr, asset)) else { return; };
    let (Ok(csh), Ok(csp), Ok(cph), Ok(cpp)) = (CString::new(sh), CString::new(sp), CString::new(ph), CString::new(pp)) else { return; };
    let (mut sums, mut sl, mut pkg, mut pl) = (ptr::null_mut(), 0usize, ptr::null_mut(), 0usize);
    if tls_http_get(csh.as_ptr(), 443, csp.as_ptr(), &mut sums, &mut sl) == 0
        && tls_http_get(cph.as_ptr(), 443, cpp.as_ptr(), &mut pkg, &mut pl) == 0
    {
        let sstr = core::str::from_utf8(core::slice::from_raw_parts(sums, sl)).unwrap_or("");
        let pslice = core::slice::from_raw_parts(pkg, pl);
        if verify_sha(pslice, sstr, asset) {
            let dir = std::env::temp_dir().join(format!("whatsrey-upd-{}", std::process::id()));
            let _ = fs::create_dir_all(&dir);
            let gz = dir.join("pkg.tar.gz");
            if fs::write(&gz, pslice).is_ok() {
                if let Ok(exe) = std::env::current_exe() {
                    if Command::new("tar").args(["-xzf", &gz.to_string_lossy(), "--strip-components=1", "-C", &dir.to_string_lossy()]).status().map_or(false, |s| s.success()) {
                        if fs::rename(dir.join("whatsrey"), exe).is_ok() {
                            wa_emit_notify(c"WhatsRey Update".as_ptr(), c"Updated - restart app".as_ptr());
                        }
                    }
                }
            }
            let _ = fs::remove_dir_all(&dir);
        }
    }
    free(sums as *mut c_void); free(pkg as *mut c_void);
}

#[no_mangle]
pub extern "C" fn wa_updater_start() { std::thread::spawn(|| unsafe { updater_run(); }); }
