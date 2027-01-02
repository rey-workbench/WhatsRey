use core::ptr;
use whatsrey_core::wire::*;

#[test]
fn varint_roundtrip() {
    unsafe {
        let mut b = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
        assert_eq!(pb_write_u64(&mut b, 4, 1798911484000), 0);
        let (mut pos, mut f, mut w, mut v) = (0usize, 0u32, 0u8, 0u64);
        assert_eq!(pb_read_tag(b.data, b.len, &mut pos, &mut f, &mut w), 0);
        assert_eq!((f, w), (4, 0));
        assert_eq!(pb_read_varint(b.data, b.len, &mut pos, &mut v), 0);
        assert_eq!(v, 1798911484000);
        pb_buf_free(&mut b);
    }
}
