use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use std::sync::Mutex;
use crate::net::http::tls_http_post;
use crate::net::EVP_EncodeBlock;
use crate::noise::{free, NoiseCtx};
use crate::signal::WaMediaEnc;
use crate::store::chat_state::set_buf;
use crate::wabinary::node::{wa_node_add_child, wa_node_find_child, wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr};
use crate::wabinary::WaNode;
use super::events::wa_send_node;

struct MediaConn { host: String, auth: String }
static MC_MU: Mutex<Option<MediaConn>> = Mutex::new(None);

#[no_mangle]
pub unsafe extern "C" fn wa_request_media_conn(noise: *mut NoiseCtx, ws: *mut c_void) {
    let iq = wa_node_new(c"iq".as_ptr());
    wa_node_set_attr(iq, c"to".as_ptr(), c"s.whatsapp.net".as_ptr()); wa_node_set_attr(iq, c"type".as_ptr(), c"set".as_ptr());
    wa_node_set_attr(iq, c"xmlns".as_ptr(), c"w:m".as_ptr()); wa_node_set_attr(iq, c"id".as_ptr(), c"mconn_1".as_ptr());
    wa_node_add_child(iq, wa_node_new(c"media_conn".as_ptr()));
    wa_send_node(noise, ws, iq); wa_node_free(iq);
}

#[no_mangle]
pub unsafe extern "C" fn wa_handle_media_conn_iq(node: *const WaNode) {
    let mc = wa_node_find_child(node, c"media_conn".as_ptr());
    if mc.is_null() { return; }
    let mut g = MC_MU.lock().unwrap();
    let st = g.get_or_insert_with(|| MediaConn { host: "mmg.whatsapp.net".into(), auth: String::new() });
    let auth = wa_node_get_attr(mc, c"auth".as_ptr());
    if !auth.is_null() && *auth != 0 { st.auth = CStr::from_ptr(auth).to_string_lossy().into_owned(); }
    let fb = wa_node_find_child(mc, c"host".as_ptr());
    let mut pick = ptr::null();
    for i in 0..(*mc).child_count {
        let c = *(*mc).children.add(i);
        if !c.is_null() && CStr::from_ptr((*c).tag) == c"host" && !wa_node_find_child(c, c"upload".as_ptr()).is_null() { pick = c; break; }
    }
    let hn = wa_node_get_attr(if !pick.is_null() { pick } else { fb }, c"hostname".as_ptr());
    if !hn.is_null() && *hn != 0 { st.host = CStr::from_ptr(hn).to_string_lossy().into_owned(); }
}

fn json_get_str(json: &str, key: &str) -> Option<String> {
    let pat = format!("\"{key}\":\"");
    let start = json.find(&pat)? + pat.len();
    let bytes = json.as_bytes();
    let (mut i, mut out) = (start, String::new());
    while i < bytes.len() && bytes[i] != b'"' {
        if bytes[i] == b'\\' && i + 5 < bytes.len() && &bytes[i + 1..i + 4] == b"u00" {
            if let Ok(v) = u8::from_str_radix(core::str::from_utf8(&bytes[i + 4..i + 6]).unwrap_or(""), 16) { out.push(v as char); }
            i += 6;
        } else if bytes[i] == b'\\' && i + 1 < bytes.len() { out.push(bytes[i + 1] as char); i += 2; }
        else { out.push(bytes[i] as char); i += 1; }
    }
    if out.is_empty() { None } else { Some(out) }
}

#[no_mangle]
pub unsafe extern "C" fn wa_media_upload(mtype: c_int, enc: *const WaMediaEnc, url_out: *mut c_char, ucap: usize, dp_out: *mut c_char, dcap: usize) -> c_int {
    let (host, auth) = {
        let g = MC_MU.lock().unwrap();
        let Some(st) = g.as_ref() else { return -1; };
        if st.auth.is_empty() { return -1; }
        (st.host.clone(), st.auth.clone())
    };
    const PATHS: [&str; 5] = ["/mms/image", "/mms/document", "/mms/audio", "/mms/ptt", "/mms/video"];
    let mpath = PATHS[if (0..=4).contains(&mtype) { mtype as usize } else { 1 }];
    let mut tok_b = [0u8; 64];
    let n = EVP_EncodeBlock(tok_b.as_mut_ptr(), (*enc).file_enc_sha256.as_ptr(), 32) as usize;
    let tok: String = core::str::from_utf8(&tok_b[..n]).unwrap_or("").trim_end_matches('=').replace('+', "-").replace('/', "_");
    let auth_enc: String = auth.bytes().map(|c| if c.is_ascii_alphanumeric() || matches!(c, b'-' | b'_' | b'.' | b'~') { (c as char).to_string() } else { format!("%{c:02X}") }).collect();
    let (Ok(ch), Ok(cp)) = (CString::new(host), CString::new(format!("{mpath}/{tok}?auth={auth_enc}&token={tok}"))) else { return -1; };
    let (mut resp, mut rlen) = (ptr::null_mut(), 0usize);
    if tls_http_post(ch.as_ptr(), 443, cp.as_ptr(), (*enc).enc_data, (*enc).enc_len, &mut resp, &mut rlen) != 0 { return -1; }
    let s = core::str::from_utf8(core::slice::from_raw_parts(resp, rlen)).unwrap_or("");
    let ok = if let (Some(u), Some(dp)) = (json_get_str(s, "url"), json_get_str(s, "direct_path")) {
        set_buf(core::slice::from_raw_parts_mut(url_out, ucap), &u);
        set_buf(core::slice::from_raw_parts_mut(dp_out, dcap), &dp);
        true
    } else { false };
    free(resp as *mut c_void);
    if ok { 0 } else { -1 }
}
