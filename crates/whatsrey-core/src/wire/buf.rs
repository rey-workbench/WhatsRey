use core::ffi::{c_char, c_int, c_void};
use core::ptr;

extern "C" {
    fn realloc(ptr: *mut c_void, size: usize) -> *mut c_void;
    fn free(ptr: *mut c_void);
}

#[repr(C)]
pub struct PbBuf {
    pub data: *mut u8,
    pub len: usize,
    pub cap: usize,
}
impl PbBuf { pub const fn new() -> Self { Self { data: ptr::null_mut(), len: 0, cap: 0 } } }

#[no_mangle]
pub unsafe extern "C" fn pb_buf_init(b: *mut PbBuf) {
    if !b.is_null() { (*b).data = ptr::null_mut(); (*b).len = 0; (*b).cap = 0; }
}

#[no_mangle]
pub unsafe extern "C" fn pb_buf_free(b: *mut PbBuf) {
    if !b.is_null() { free((*b).data.cast()); (*b).data = ptr::null_mut(); (*b).len = 0; (*b).cap = 0; }
}

#[no_mangle]
pub unsafe extern "C" fn pb_buf_append(b: *mut PbBuf, src: *const u8, len: usize) -> c_int {
    if b.is_null() { return -1; }
    if len == 0 { return 0; }
    if src.is_null() { return -1; }
    let Some(need) = (*b).len.checked_add(len) else { return -1 };
    if need > (*b).cap {
        let mut ncap = if (*b).cap > 0 { (*b).cap } else { 128 };
        while ncap < need {
            let Some(next) = ncap.checked_mul(2) else { return -1 };
            ncap = next;
        }
        let tmp = realloc((*b).data.cast(), ncap).cast::<u8>();
        if tmp.is_null() { return -1; }
        (*b).data = tmp;
        (*b).cap = ncap;
    }
    ptr::copy_nonoverlapping(src, (*b).data.add((*b).len), len);
    (*b).len = need;
    0
}

#[no_mangle]
pub unsafe extern "C" fn pb_write_varint(b: *mut PbBuf, mut v: u64) -> c_int {
    let mut tmp = [0u8; 10];
    let mut n = 0usize;
    loop {
        let mut byte = (v & 0x7F) as u8;
        v >>= 7;
        if v != 0 { byte |= 0x80; }
        tmp[n] = byte;
        n += 1;
        if v == 0 { break; }
    }
    pb_buf_append(b, tmp.as_ptr(), n)
}

#[no_mangle]
pub unsafe extern "C" fn pb_write_tag(b: *mut PbBuf, field: u32, wire_type: u8) -> c_int {
    pb_write_varint(b, ((field as u64) << 3) | ((wire_type & 7) as u64))
}

#[no_mangle]
pub unsafe extern "C" fn pb_write_u32(b: *mut PbBuf, field: u32, v: u32) -> c_int {
    if pb_write_tag(b, field, 0) != 0 { return -1; }
    pb_write_varint(b, v as u64)
}

#[no_mangle]
pub unsafe extern "C" fn pb_write_u64(b: *mut PbBuf, field: u32, v: u64) -> c_int {
    if pb_write_tag(b, field, 0) != 0 { return -1; }
    pb_write_varint(b, v)
}

#[no_mangle]
pub unsafe extern "C" fn pb_write_bool(b: *mut PbBuf, field: u32, v: c_int) -> c_int {
    pb_write_u32(b, field, if v != 0 { 1 } else { 0 })
}

#[no_mangle]
pub unsafe extern "C" fn pb_write_bytes(b: *mut PbBuf, field: u32, data: *const u8, len: usize) -> c_int {
    if pb_write_tag(b, field, 2) != 0 || pb_write_varint(b, len as u64) != 0 { return -1; }
    pb_buf_append(b, data, len)
}

#[no_mangle]
pub unsafe extern "C" fn pb_write_string(b: *mut PbBuf, field: u32, s: *const c_char) -> c_int {
    if s.is_null() { return -1; }
    let mut len = 0usize;
    while *s.add(len) != 0 { len += 1; }
    pb_write_bytes(b, field, s.cast(), len)
}
