use whatsrey_core::net::tls::net_has_crlf;

#[test]
fn crlf_guard_rejects_injection() {
    unsafe {
        assert!(!net_has_crlf(c"web.whatsapp.com".as_ptr()));
        assert!(net_has_crlf(c"evil\r\nX-Inject: 1".as_ptr()));
        assert!(net_has_crlf(core::ptr::null()));
    }
}
