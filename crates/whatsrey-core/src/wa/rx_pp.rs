use core::ffi::{c_char, c_void, CStr};
use core::ptr;
use std::ffi::CString;
use crate::net::http::tls_http_get;
use crate::noise::free;
use crate::store::chat_state::{store_jid_path, store_write_atomic};
use crate::wabinary::node::{wa_node_find_child, wa_node_get_attr};
use crate::wabinary::WaNode;
use super::events::wa_emit_refresh;

#[no_mangle]
pub unsafe extern "C" fn wa_handle_pp_result(node: *const WaNode, target_jid: *const c_char) {
    let url_p = wa_node_get_attr(wa_node_find_child(node, c"picture".as_ptr()), c"url".as_ptr());
    if url_p.is_null() || target_jid.is_null() || *target_jid == 0 { return; }
    let Ok(url) = CStr::from_ptr(url_p).to_str() else { return; };
    let Some(rest) = url.strip_prefix("https://") else { return; };
    let Some((host, path)) = rest.split_once('/') else { return; };
    let (h, p, j) = (host.to_string(), format!("/{path}"), CStr::from_ptr(target_jid).to_string_lossy().into_owned());
    std::thread::spawn(move || {
        let (Ok(ch), Ok(cp), Ok(cj)) = (CString::new(h), CString::new(p), CString::new(j)) else { return; };
        let (mut img, mut ilen) = (ptr::null_mut(), 0usize);
        if tls_http_get(ch.as_ptr(), 443, cp.as_ptr(), &mut img, &mut ilen) == 0 && ilen > 0 {
            let mut out = [0 as c_char; 576];
            store_jid_path(c"pp_".as_ptr(), cj.as_ptr(), c".jpg".as_ptr(), out.as_mut_ptr(), 576);
            if store_write_atomic(out.as_ptr(), img as *const c_void, ilen) == 0 { wa_emit_refresh(); }
        }
        free(img as *mut c_void);
    });
}
