use core::ffi::{c_void, CStr};
use core::ptr;
use whatsrey_core::wabinary::decode::wa_node_decode;
use whatsrey_core::wabinary::encode::wa_node_encode;
use whatsrey_core::wabinary::node::{wa_node_add_child, wa_node_find_child, wa_node_free, wa_node_get_attr, wa_node_new, wa_node_set_attr};
use whatsrey_core::wabinary::tokens::{wab_find_single_token, wab_get_single_token};

extern "C" { fn free(ptr: *mut c_void); }

#[test]
fn node_roundtrip_and_tokens() {
    unsafe {
        let idx = wab_find_single_token(c"iq".as_ptr());
        assert!(idx > 0);
        assert_eq!(CStr::from_ptr(wab_get_single_token(idx as u8)), c"iq");

        let root = wa_node_new(c"iq".as_ptr());
        assert_eq!(wa_node_set_attr(root, c"id".as_ptr(), c"ping_1".as_ptr()), 0);
        let child = wa_node_new(c"ping".as_ptr());
        assert_eq!(wa_node_add_child(root, child), 0);

        let mut out: *mut u8 = ptr::null_mut();
        let mut len: usize = 0;
        assert_eq!(wa_node_encode(root, &mut out, &mut len), 0);
        assert!(len > 0);

        let mut dec = ptr::null_mut();
        assert_eq!(wa_node_decode(out, len, &mut dec), 0);
        assert_eq!(CStr::from_ptr(wa_node_get_attr(dec, c"id".as_ptr())), c"ping_1");
        assert!(!wa_node_find_child(dec, c"ping".as_ptr()).is_null());

        free(out as *mut c_void);
        wa_node_free(dec);
        wa_node_free(root);
    }
}
