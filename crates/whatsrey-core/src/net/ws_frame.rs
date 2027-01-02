use core::ffi::{c_int, c_void};
use core::ptr;
use crate::noise::{free, realloc};
use super::tls::net_ssl_read_exact;
use super::ws_client::ws_tls_send_frame;
use super::{WsTls, WS_OP_CLOSE, WS_OP_CONT, WS_OP_PING, WS_OP_PONG};

#[no_mangle]
pub unsafe extern "C" fn ws_tls_recv_frame(ws: *mut WsTls, opcode_out: *mut u8, data_out: *mut *mut u8, len_out: *mut usize) -> c_int {
    let (mut acc, mut acc_len, mut first_op) = (ptr::null_mut::<u8>(), 0usize, 0u8);
    loop {
        let mut hdr = [0u8; 2];
        if net_ssl_read_exact(ws, hdr.as_mut_ptr(), 2) != 0 { free(acc as *mut c_void); return -1; }
        let (fin, op, masked) = ((hdr[0] & 0x80) != 0, hdr[0] & 0x0F, (hdr[1] & 0x80) != 0);
        let mut plen = (hdr[1] & 0x7F) as u64;
        if plen == 126 {
            let mut ext = [0u8; 2];
            if net_ssl_read_exact(ws, ext.as_mut_ptr(), 2) != 0 { free(acc as *mut c_void); return -1; }
            plen = u16::from_be_bytes(ext) as u64;
        } else if plen == 127 {
            let mut ext = [0u8; 8];
            if net_ssl_read_exact(ws, ext.as_mut_ptr(), 8) != 0 { free(acc as *mut c_void); return -1; }
            plen = u64::from_be_bytes(ext);
        }
        if plen > 16 * 1024 * 1024 { free(acc as *mut c_void); return -1; }
        let mut mask = [0u8; 4];
        if masked && net_ssl_read_exact(ws, mask.as_mut_ptr(), 4) != 0 { free(acc as *mut c_void); return -1; }

        let mut payload = vec![0u8; plen as usize];
        if plen > 0 && net_ssl_read_exact(ws, payload.as_mut_ptr(), plen as usize) != 0 { free(acc as *mut c_void); return -1; }
        if masked { for (i, b) in payload.iter_mut().enumerate() { *b ^= mask[i & 3]; } }

        if op == WS_OP_PING { ws_tls_send_frame(ws, WS_OP_PONG, payload.as_ptr(), payload.len()); continue; }
        if op == WS_OP_PONG { continue; }
        if op == WS_OP_CLOSE { free(acc as *mut c_void); return -1; }

        if op != WS_OP_CONT { first_op = op; }
        if !payload.is_empty() {
            if acc_len + payload.len() > 32 * 1024 * 1024 { free(acc as *mut c_void); return -1; }
            let tmp = realloc(acc as *mut c_void, acc_len + payload.len()) as *mut u8;
            if tmp.is_null() { free(acc as *mut c_void); return -1; }
            acc = tmp;
            ptr::copy_nonoverlapping(payload.as_ptr(), acc.add(acc_len), payload.len());
            acc_len += payload.len();
        }
        if fin { *opcode_out = first_op; *data_out = acc; *len_out = acc_len; return 0; }
    }
}
