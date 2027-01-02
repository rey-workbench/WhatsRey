use crate::wire::*;
use core::ffi::{c_char, c_int, c_uint, c_void};
use core::ptr;

const WA_VER_PRIMARY: u32 = 2;
const WA_VER_SECONDARY: u32 = 3000;
const WA_VER_TERTIARY: u32 = 1056616254;

#[no_mangle]
pub static mut g_wa_ver_tertiary: u32 = WA_VER_TERTIARY;

extern "C" {
    fn EVP_md5() -> *const c_void;
    fn EVP_Digest(data: *const c_void, count: usize, md: *mut u8, size: *mut c_uint, ty: *const c_void, imp: *const c_void) -> c_int;
}

#[repr(C)]
pub struct WaRegData {
    pub reg_id: u32,
    pub identity_pub: [u8; 32],
    pub skey_id: u32,
    pub skey_pub: [u8; 32],
    pub skey_sig: [u8; 64],
}

#[no_mangle]
pub unsafe extern "C" fn pb_build_ua_webinfo(ua: *mut PbBuf, webinfo: *mut PbBuf) -> c_int {
    let mut av = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    let mut rc = pb_write_u32(&mut av, 1, WA_VER_PRIMARY) | pb_write_u32(&mut av, 2, WA_VER_SECONDARY) | pb_write_u32(&mut av, 3, ptr::addr_of!(g_wa_ver_tertiary).read());
    rc |= pb_write_u32(ua, 1, 14) | pb_write_bytes(ua, 2, av.data, av.len);
    for (f, s) in [(3, b"000\0".as_slice()), (4, b"000\0"), (5, b"0.1\0"), (7, b"Desktop\0"), (8, b"0.1\0"), (11, b"en\0"), (12, b"US\0")] {
        rc |= pb_write_string(ua, f, s.as_ptr().cast::<c_char>());
    }
    rc |= pb_write_u32(ua, 10, 0) | pb_write_u32(webinfo, 4, 0);
    pb_buf_free(&mut av); if rc != 0 { -1 } else { 0 }
}

#[no_mangle]
pub unsafe extern "C" fn pb_encode_client_payload_login(username: u64, device: u32, out: *mut PbBuf) -> c_int {
    let (mut ua, mut wi) = (PbBuf { data: ptr::null_mut(), len: 0, cap: 0 }, PbBuf { data: ptr::null_mut(), len: 0, cap: 0 });
    let mut rc = pb_build_ua_webinfo(&mut ua, &mut wi);
    rc |= pb_write_u64(out, 1, username) | pb_write_bool(out, 3, 1) | pb_write_bytes(out, 5, ua.data, ua.len)
        | pb_write_bytes(out, 6, wi.data, wi.len) | pb_write_u32(out, 12, 1) | pb_write_u32(out, 13, 1)
        | pb_write_u32(out, 18, device) | pb_write_bool(out, 33, 1) | pb_write_bool(out, 41, 0);
    pb_buf_free(&mut ua); pb_buf_free(&mut wi); if rc != 0 { -1 } else { 0 }
}

#[no_mangle]
pub unsafe extern "C" fn pb_encode_client_payload_reg(reg: *const WaRegData, out: *mut PbBuf) -> c_int {
    let mk = || PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    let (mut ua, mut wi, mut dp, mut dv, mut hsc, mut pair) = (mk(), mk(), mk(), mk(), mk(), mk());
    let mut rc = pb_build_ua_webinfo(&mut ua, &mut wi);
    rc |= pb_write_u32(&mut dv, 1, 10) | pb_write_u32(&mut dv, 2, 15) | pb_write_u32(&mut dv, 3, 7);
    rc |= pb_write_u32(&mut hsc, 3, 10240) | pb_write_bool(&mut hsc, 4, 1) | pb_write_bool(&mut hsc, 6, 0)
        | pb_write_bool(&mut hsc, 7, 1) | pb_write_bool(&mut hsc, 8, 1) | pb_write_bool(&mut hsc, 9, 1)
        | pb_write_bool(&mut hsc, 10, 1) | pb_write_bool(&mut hsc, 11, 1) | pb_write_bool(&mut hsc, 12, 1)
        | pb_write_bool(&mut hsc, 14, 1) | pb_write_bool(&mut hsc, 15, 0);
    rc |= pb_write_string(&mut dp, 1, b"Ubuntu\0".as_ptr().cast()) | pb_write_bytes(&mut dp, 2, dv.data, dv.len)
        | pb_write_u32(&mut dp, 3, 1) | pb_write_bool(&mut dp, 4, 1) | pb_write_bytes(&mut dp, 5, hsc.data, hsc.len);
    let (mut rbe, mut sbe, kt, mut bh) = ([0u8; 4], [0u8; 3], 0x05u8, [0u8; 16]);
    pb_write_be32(rbe.as_mut_ptr(), (*reg).reg_id); pb_write_be24(sbe.as_mut_ptr(), (*reg).skey_id);
    let vs = format!("{}.{}.{}", WA_VER_PRIMARY, WA_VER_SECONDARY, ptr::addr_of!(g_wa_ver_tertiary).read());
    let mut mdl = 0u32;
    EVP_Digest(vs.as_ptr().cast(), vs.len(), bh.as_mut_ptr(), &mut mdl, EVP_md5(), ptr::null());
    rc |= pb_write_bytes(&mut pair, 1, rbe.as_ptr(), 4) | pb_write_bytes(&mut pair, 2, &kt, 1)
        | pb_write_bytes(&mut pair, 3, (*reg).identity_pub.as_ptr(), 32) | pb_write_bytes(&mut pair, 4, sbe.as_ptr(), 3)
        | pb_write_bytes(&mut pair, 5, (*reg).skey_pub.as_ptr(), 32) | pb_write_bytes(&mut pair, 6, (*reg).skey_sig.as_ptr(), 64)
        | pb_write_bytes(&mut pair, 7, bh.as_ptr(), 16) | pb_write_bytes(&mut pair, 8, dp.data, dp.len);
    rc |= pb_write_bool(out, 3, 0) | pb_write_bytes(out, 5, ua.data, ua.len) | pb_write_bytes(out, 6, wi.data, wi.len)
        | pb_write_u32(out, 12, 1) | pb_write_u32(out, 13, 1) | pb_write_bytes(out, 19, pair.data, pair.len) | pb_write_bool(out, 33, 0);
    for b in [&mut ua, &mut wi, &mut dp, &mut dv, &mut hsc, &mut pair] { pb_buf_free(b); }
    if rc != 0 { -1 } else { 0 }
}
