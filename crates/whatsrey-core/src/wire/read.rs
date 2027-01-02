use core::ffi::{c_char, c_int};
use core::ptr;
use core::slice;

#[no_mangle]
pub unsafe extern "C" fn pb_read_varint(buf: *const u8, len: usize, pos: *mut usize, out: *mut u64) -> c_int {
    if buf.is_null() || pos.is_null() || out.is_null() { return -1; }
    let data = slice::from_raw_parts(buf, len);
    let (mut res, mut shift) = (0u64, 0u32);
    while *pos < data.len() && shift <= 63 {
        let byte = data[*pos];
        *pos += 1;
        res |= ((byte & 0x7F) as u64) << shift;
        if (byte & 0x80) == 0 { *out = res; return 0; }
        shift += 7;
    }
    -1
}

#[no_mangle]
pub unsafe extern "C" fn pb_read_tag(buf: *const u8, len: usize, pos: *mut usize, f_out: *mut u32, w_out: *mut u8) -> c_int {
    let mut t = 0u64;
    if pb_read_varint(buf, len, pos, &mut t) != 0 { return -1; }
    *f_out = (t >> 3) as u32;
    *w_out = (t & 7) as u8;
    0
}

#[no_mangle]
pub unsafe extern "C" fn pb_read_sub(buf: *const u8, len: usize, pos: *mut usize, sub: *mut *const u8, slen: *mut usize) -> c_int {
    let mut l = 0u64;
    if pb_read_varint(buf, len, pos, &mut l) != 0 { return -1; }
    let l = l as usize;
    let Some(end) = (*pos).checked_add(l) else { return -1 };
    if end > len { return -1; }
    *sub = buf.add(*pos);
    *slen = l;
    *pos = end;
    0
}

#[no_mangle]
pub unsafe extern "C" fn pb_read_str(buf: *const u8, len: usize, pos: *mut usize, out: *mut c_char, cap: usize) -> c_int {
    let (mut sub, mut slen) = (ptr::null(), 0usize);
    if pb_read_sub(buf, len, pos, &mut sub, &mut slen) != 0 { return -1; }
    if cap > 0 && !out.is_null() {
        let c = slen.min(cap - 1);
        ptr::copy_nonoverlapping(sub, out.cast::<u8>(), c);
        *out.add(c) = 0;
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn pb_skip_field(buf: *const u8, len: usize, pos: *mut usize, wire: u8) -> c_int {
    let mut v = 0u64;
    match wire {
        0 => pb_read_varint(buf, len, pos, &mut v),
        1 => match (*pos).checked_add(8) { Some(e) if e <= len => { *pos = e; 0 } _ => -1 },
        2 => {
            if pb_read_varint(buf, len, pos, &mut v) != 0 { return -1; }
            match (*pos).checked_add(v as usize) { Some(e) if e <= len => { *pos = e; 0 } _ => -1 }
        }
        5 => match (*pos).checked_add(4) { Some(e) if e <= len => { *pos = e; 0 } _ => -1 },
        _ => -1,
    }
}

#[no_mangle]
pub unsafe extern "C" fn pb_write_be32(out: *mut u8, v: u32) {
    if !out.is_null() { ptr::copy_nonoverlapping(v.to_be_bytes().as_ptr(), out, 4); }
}

#[no_mangle]
pub unsafe extern "C" fn pb_write_be24(out: *mut u8, v: u32) {
    if !out.is_null() { ptr::copy_nonoverlapping(v.to_be_bytes()[1..].as_ptr(), out, 3); }
}
