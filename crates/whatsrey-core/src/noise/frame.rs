use core::ffi::{c_int, c_void};
use core::ptr;
use super::gcm::{noise_aes_gcm_decrypt, noise_aes_gcm_encrypt};
use super::*;

pub unsafe fn noise_send_wa_frame(ws: *mut c_void, with_intro: c_int, data: *const u8, len: usize) -> c_int {
    let prefix = if with_intro != 0 { 7 } else { 3 };
    let buf = malloc(prefix + len) as *mut u8;
    if buf.is_null() { return -1; }
    let mut pos = 0;
    if with_intro != 0 { ptr::copy_nonoverlapping(NOISE_WA_MAGIC.as_ptr(), buf, 4); pos = 4; }
    *buf.add(pos) = ((len >> 16) & 0xFF) as u8;
    *buf.add(pos + 1) = ((len >> 8) & 0xFF) as u8;
    *buf.add(pos + 2) = (len & 0xFF) as u8;
    if len > 0 { ptr::copy_nonoverlapping(data, buf.add(pos + 3), len); }
    let rc = ws_tls_send_frame(ws, 0x02, buf, prefix + len);
    free(buf as *mut c_void);
    rc
}

pub unsafe fn noise_recv_wa_frame(ctx: *mut NoiseCtx, ws: *mut c_void, data_out: *mut *mut u8, len_out: *mut usize) -> c_int {
    loop {
        let avail = (*ctx).in_len - (*ctx).in_pos;
        if avail >= 3 {
            let p = (*ctx).in_buf.add((*ctx).in_pos);
            let flen = ((*p as usize) << 16) | ((*p.add(1) as usize) << 8) | (*p.add(2) as usize);
            if avail >= 3 + flen {
                let out = malloc(if flen > 0 { flen } else { 1 }) as *mut u8;
                if out.is_null() { return -1; }
                if flen > 0 { ptr::copy_nonoverlapping(p.add(3), out, flen); }
                (*ctx).in_pos += 3 + flen;
                if (*ctx).in_pos == (*ctx).in_len {
                    if (*ctx).in_len > 8192 { free((*ctx).in_buf as *mut c_void); (*ctx).in_buf = ptr::null_mut(); }
                    (*ctx).in_pos = 0; (*ctx).in_len = 0;
                }
                *data_out = out; *len_out = flen;
                return 0;
            }
        }
        let (mut op, mut raw, mut raw_len) = (0u8, ptr::null_mut(), 0usize);
        if ws_tls_recv_frame(ws, &mut op, &mut raw, &mut raw_len) != 0 { return -1; }
        if (*ctx).in_pos > 0 {
            if avail > 0 { ptr::copy((*ctx).in_buf.add((*ctx).in_pos), (*ctx).in_buf, avail); }
            (*ctx).in_len = avail; (*ctx).in_pos = 0;
        }
        let nb = realloc((*ctx).in_buf as *mut c_void, (*ctx).in_len + raw_len) as *mut u8;
        if nb.is_null() { free(raw as *mut c_void); return -1; }
        (*ctx).in_buf = nb;
        if raw_len > 0 { ptr::copy_nonoverlapping(raw, (*ctx).in_buf.add((*ctx).in_len), raw_len); }
        (*ctx).in_len += raw_len;
        free(raw as *mut c_void);
    }
}

#[no_mangle]
pub unsafe extern "C" fn noise_send(ctx: *mut NoiseCtx, ws: *mut c_void, pt: *const u8, pt_len: usize) -> c_int {
    let ct = malloc(pt_len + 16) as *mut u8;
    if ct.is_null() { return -1; }
    let ctr = (*ctx).write_counter; (*ctx).write_counter += 1;
    let rc = if noise_aes_gcm_encrypt((*ctx).enc_key.as_ptr(), ctr, ptr::null(), 0, pt, pt_len, ct) != 0 { -1 }
    else { noise_send_wa_frame(ws, 0, ct, pt_len + 16) };
    free(ct as *mut c_void);
    rc
}

#[no_mangle]
pub unsafe extern "C" fn noise_recv(ctx: *mut NoiseCtx, ws: *mut c_void, pt_out: *mut *mut u8, pt_len: *mut usize) -> c_int {
    let (mut ct, mut ct_len) = (ptr::null_mut(), 0usize);
    if noise_recv_wa_frame(ctx, ws, &mut ct, &mut ct_len) != 0 { return -1; }
    if ct_len < 16 { free(ct as *mut c_void); return -1; }
    let plen = ct_len - 16;
    let pt = malloc(if plen > 0 { plen } else { 1 }) as *mut u8;
    if pt.is_null() { free(ct as *mut c_void); return -1; }
    let ctr = (*ctx).read_counter; (*ctx).read_counter += 1;
    if noise_aes_gcm_decrypt((*ctx).dec_key.as_ptr(), ctr, ptr::null(), 0, ct, ct_len, pt) != 0 {
        free(ct as *mut c_void); free(pt as *mut c_void);
        return -1;
    }
    free(ct as *mut c_void);
    *pt_out = pt; *pt_len = plen;
    0
}
