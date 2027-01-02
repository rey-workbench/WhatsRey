use core::ffi::{c_int, c_void};
use core::ptr;
use super::*;

pub struct EdPt { pub x: *mut c_void, pub y: *mut c_void, pub z: *mut c_void, pub t: *mut c_void }

pub unsafe fn ed_pt_init() -> EdPt { EdPt { x: BN_new(), y: BN_new(), z: BN_new(), t: BN_new() } }
pub unsafe fn ed_pt_free(p: &EdPt) { BN_free(p.x); BN_free(p.y); BN_free(p.z); BN_free(p.t); }

pub unsafe fn ed_bn_from_le(out: *mut c_void, le: *const u8, len: usize) {
    let mut be = [0u8; 64];
    for i in 0..len { be[i] = *le.add(len - 1 - i); }
    BN_bin2bn(be.as_ptr(), len as c_int, out);
}

pub unsafe fn ed_bn_to_le(inp: *const c_void, le: *mut u8, len: usize) {
    let mut be = [0u8; 64];
    let n = ((BN_num_bits(inp) + 7) / 8) as usize;
    if n > 0 && n <= len { BN_bn2bin(inp, be.as_mut_ptr().add(len - n)); }
    for i in 0..len { *le.add(i) = be[len - 1 - i]; }
}

unsafe fn ed_add(r: &EdPt, a: &EdPt, b: &EdPt, p: *const c_void, d2: *const c_void, ctx: *mut c_void) {
    let (va, vb, vc, vd) = (BN_new(), BN_new(), BN_new(), BN_new());
    let (ve, vf, vg, vh, tmp) = (BN_new(), BN_new(), BN_new(), BN_new(), BN_new());
    BN_mod_sub(va, a.y, a.x, p, ctx); BN_mod_sub(tmp, b.y, b.x, p, ctx); BN_mod_mul(va, va, tmp, p, ctx);
    BN_mod_add(vb, a.y, a.x, p, ctx); BN_mod_add(tmp, b.y, b.x, p, ctx); BN_mod_mul(vb, vb, tmp, p, ctx);
    BN_mod_mul(vc, a.t, b.t, p, ctx); BN_mod_mul(vc, vc, d2, p, ctx);
    BN_mod_mul(vd, a.z, b.z, p, ctx); BN_mod_add(vd, vd, vd, p, ctx);
    BN_mod_sub(ve, vb, va, p, ctx); BN_mod_sub(vf, vd, vc, p, ctx);
    BN_mod_add(vg, vd, vc, p, ctx); BN_mod_add(vh, vb, va, p, ctx);
    BN_mod_mul(r.x, ve, vf, p, ctx); BN_mod_mul(r.y, vg, vh, p, ctx);
    BN_mod_mul(r.t, ve, vh, p, ctx); BN_mod_mul(r.z, vf, vg, p, ctx);
    for x in [va, vb, vc, vd, ve, vf, vg, vh, tmp] { BN_free(x); }
}

pub unsafe fn ed_scalarmult(out: &EdPt, s: *const c_void, p: *const c_void, d2: *const c_void, ctx: *mut c_void) {
    let (mut base, acc, tmp) = (ed_pt_init(), ed_pt_init(), ed_pt_init());
    BN_hex2bn(&mut base.x, c"216936D3CD6E53FEC0A4E231FDD6DC5C692CC7609525A7B2C9562D608F25D51A".as_ptr());
    BN_hex2bn(&mut base.y, c"6666666666666666666666666666666666666666666666666666666666666658".as_ptr());
    BN_set_word(base.z, 1); BN_mod_mul(base.t, base.x, base.y, p, ctx);
    BN_set_word(acc.x, 0); BN_set_word(acc.y, 1); BN_set_word(acc.z, 1); BN_set_word(acc.t, 0);
    for i in (0..BN_num_bits(s)).rev() {
        ed_add(&tmp, &acc, &acc, p, d2, ctx);
        BN_copy(acc.x, tmp.x); BN_copy(acc.y, tmp.y); BN_copy(acc.z, tmp.z); BN_copy(acc.t, tmp.t);
        if BN_is_bit_set(s, i) != 0 {
            ed_add(&tmp, &acc, &base, p, d2, ctx);
            BN_copy(acc.x, tmp.x); BN_copy(acc.y, tmp.y); BN_copy(acc.z, tmp.z); BN_copy(acc.t, tmp.t);
        }
    }
    BN_copy(out.x, acc.x); BN_copy(out.y, acc.y); BN_copy(out.z, acc.z); BN_copy(out.t, acc.t);
    ed_pt_free(&base); ed_pt_free(&acc); ed_pt_free(&tmp);
}

pub unsafe fn ed_encode_point(pt: &EdPt, p: *const c_void, ctx: *mut c_void, out: *mut u8) {
    let (zinv, x, y) = (BN_new(), BN_new(), BN_new());
    BN_mod_inverse(zinv, pt.z, p, ctx);
    BN_mod_mul(x, pt.x, zinv, p, ctx);
    BN_mod_mul(y, pt.y, zinv, p, ctx);
    ed_bn_to_le(y, out, 32);
    if BN_is_odd(x) != 0 { *out.add(31) |= 0x80; }
    BN_free(zinv); BN_free(x); BN_free(y);
}

pub unsafe fn ed_init_params(ctx: *mut c_void) -> (*mut c_void, *mut c_void, *mut c_void) {
    let (mut p, mut q) = (ptr::null_mut(), ptr::null_mut());
    BN_hex2bn(&mut p, c"7FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFED".as_ptr());
    BN_hex2bn(&mut q, c"1000000000000000000000000000000014DEF9DEA2F79CD65812631A5CF5D3ED".as_ptr());
    let (n1, n2, inv, d, d2) = (BN_new(), BN_new(), BN_new(), BN_new(), BN_new());
    BN_set_word(n1, 121665); BN_set_word(n2, 121666);
    BN_mod_inverse(inv, n2, p, ctx);
    BN_mod_mul(d, n1, inv, p, ctx);
    BN_mod_sub(d, p, d, p, ctx);
    BN_mod_add(d2, d, d, p, ctx);
    for x in [n1, n2, inv, d] { BN_free(x); }
    (p, q, d2)
}
