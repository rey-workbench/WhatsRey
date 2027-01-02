use core::ffi::{c_char, CStr};
use core::ptr;
use whatsrey_core::signal::actions::*;
use whatsrey_core::signal::text::*;

extern "C" {
    fn free(ptr: *mut core::ffi::c_void);
}

#[test]
fn text_msg_roundtrip() {
    unsafe {
        let (mut pt, mut len) = (ptr::null_mut(), 0usize);
        assert_eq!(signal_encode_text_msg(b"halo dunia\0".as_ptr().cast(), &mut pt, &mut len), 0);
        let mut out = [0 as c_char; 64];
        assert_eq!(signal_decode_text_msg(pt, len, out.as_mut_ptr(), out.len()), 0);
        assert_eq!(CStr::from_ptr(out.as_ptr()).to_str().unwrap(), "halo dunia");
        free(pt.cast());
    }
}

#[test]
fn reply_and_reaction_roundtrip() {
    unsafe {
        let (mut buf, mut len) = ([0u8; 512], 0usize);
        assert_eq!(
            signal_encode_reply_msg(
                b"6281@s.whatsapp.net\0".as_ptr().cast(), 1, b"MSG1\0".as_ptr().cast(),
                b"balas\0".as_ptr().cast(), b"pesan asli\0".as_ptr().cast(),
                buf.as_mut_ptr(), buf.len(), &mut len
            ),
            0
        );
        let (mut act, mut tid, mut arg) = (0, [0 as c_char; 64], [0 as c_char; 64]);
        assert_eq!(signal_extract_msg_action(buf.as_ptr(), len, &mut act, tid.as_mut_ptr(), 64, arg.as_mut_ptr(), 64), 0);
        assert_eq!(act, 1);
        assert_eq!(CStr::from_ptr(tid.as_ptr()).to_str().unwrap(), "MSG1");
        assert_eq!(CStr::from_ptr(arg.as_ptr()).to_str().unwrap(), "pesan asli");
    }
}
