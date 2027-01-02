use core::ffi::CStr;
use core::ptr;
use whatsrey_core::wa::as_store::{as_encrypt_rec, as_find_key, as_latest_key, as_put_key};
use whatsrey_core::wa::lid::{hist_is_ignored, hist_lid_add, hist_pn_to_lid, hist_resolve_jid};
use whatsrey_core::wire::buf::{pb_buf_free, PbBuf};

#[test]
fn lid_map_and_appstate_key_encrypt() {
    let tmp = std::env::temp_dir().join(format!("whatsrey_wa_test_{}", std::process::id()));
    std::env::set_var("XDG_DATA_HOME", &tmp);
    unsafe {
        hist_lid_add(c"999@lid".as_ptr(), c"62899@s.whatsapp.net".as_ptr());
        assert_eq!(CStr::from_ptr(hist_resolve_jid(c"999@lid".as_ptr())), c"62899@s.whatsapp.net");
        assert_eq!(CStr::from_ptr(hist_pn_to_lid(c"62899@s.whatsapp.net".as_ptr())), c"999@lid");
        assert_eq!(hist_is_ignored(c"0@s.whatsapp.net".as_ptr()), 1);

        let key = [0x42u8; 32];
        assert_eq!(as_put_key(b"kid1".as_ptr(), 4, key.as_ptr()), 1);
        assert!(!as_find_key(b"kid1".as_ptr(), 4).is_null());
        let (mut kid, mut kl) = (ptr::null(), 0usize);
        assert!(!as_latest_key(&mut kid, &mut kl).is_null());
        assert_eq!(kl, 4);

        let mut rec = PbBuf::new();
        assert_eq!(as_encrypt_rec(c"[\"mute\",\"62899@s.whatsapp.net\"]".as_ptr(), b"payload".as_ptr(), 7, &mut rec), 0);
        assert!(rec.len > 60);
        pb_buf_free(&mut rec);
    }
    let _ = std::fs::remove_dir_all(&tmp);
}
