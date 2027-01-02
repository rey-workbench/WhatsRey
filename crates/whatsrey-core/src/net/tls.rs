use core::ffi::{c_char, c_int, c_void, CStr};
use core::ptr;
use super::socket::{net_socket_close, net_socket_connect};
use super::*;

pub unsafe fn net_has_crlf(s: *const c_char) -> bool {
    if s.is_null() { return true; }
    CStr::from_ptr(s).to_bytes().iter().any(|&b| b == b'\r' || b == b'\n')
}

pub unsafe fn net_ssl_read_exact(ws: *mut WsTls, dst: *mut u8, len: usize) -> c_int {
    let w = &mut *ws;
    let mut got = 0usize;
    if w.rx_pos < w.rx_len {
        let take = (w.rx_len - w.rx_pos).min(len);
        ptr::copy_nonoverlapping(w.rx_buf.as_ptr().add(w.rx_pos), dst, take);
        w.rx_pos += take; got += take;
        if w.rx_pos == w.rx_len { w.rx_pos = 0; w.rx_len = 0; }
    }
    while got < len {
        let n = SSL_read(w.ssl, dst.add(got) as *mut c_void, (len - got) as c_int);
        if n <= 0 {
            let err = SSL_get_error(w.ssl, n);
            if err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE { continue; }
            return -1;
        }
        got += n as usize;
    }
    0
}

pub unsafe fn net_ssl_write_exact(ssl: *mut c_void, src: *const u8, len: usize) -> c_int {
    let mut sent = 0usize;
    while sent < len {
        let n = SSL_write(ssl, src.add(sent) as *const c_void, (len - sent) as c_int);
        if n <= 0 { return -1; }
        sent += n as usize;
    }
    0
}

pub unsafe fn net_tcp_tls_connect(ws: *mut WsTls, host: *const c_char, port: u16) -> c_int {
    ptr::write_bytes(ws, 0, 1);
    (*ws).sock = net_socket_connect(host, port);
    if (*ws).sock < 0 { return -1; }
    (*ws).ctx = SSL_CTX_new(TLS_client_method());
    if (*ws).ctx.is_null() { ws_tls_close(ws); return -1; }
    SSL_CTX_set_default_verify_paths((*ws).ctx);
    SSL_CTX_set_verify((*ws).ctx, SSL_VERIFY_PEER, ptr::null());
    (*ws).ssl = SSL_new((*ws).ctx);
    if (*ws).ssl.is_null() { ws_tls_close(ws); return -1; }
    SSL_ctrl((*ws).ssl, SSL_CTRL_SET_TLSEXT_HOSTNAME, TLSEXT_NAMETYPE_HOST_NAME, host as *mut c_void);
    if X509_VERIFY_PARAM_set1_host(SSL_get0_param((*ws).ssl), host, 0) != 1
        || SSL_set_fd((*ws).ssl, (*ws).sock) != 1
        || SSL_connect((*ws).ssl) != 1
    {
        ws_tls_close(ws); return -1;
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn ws_tls_close(ws: *mut WsTls) {
    let w = &mut *ws;
    if !w.ssl.is_null() { SSL_shutdown(w.ssl); SSL_free(w.ssl); w.ssl = ptr::null_mut(); }
    if !w.ctx.is_null() { SSL_CTX_free(w.ctx); w.ctx = ptr::null_mut(); }
    if w.sock >= 0 { net_socket_close(w.sock); w.sock = -1; }
}
