use core::ffi::{c_int, c_void};
use core::ptr;
use crate::noise::{free, NoiseKeypair};
use crate::wire::buf::{pb_buf_append, pb_buf_free, pb_buf_init, pb_write_bytes, pb_write_u32, PbBuf};
use super::cbc::sig_aes_cbc_encrypt;
use super::kdf::{sig_chain_step, sig_compute_mac};
use super::WaSignalSession;

#[no_mangle]
pub unsafe extern "C" fn signal_encrypt(
    sess: *mut WaSignalSession, our_ident: *const NoiseKeypair, our_reg_id: u32,
    pt: *const u8, pt_len: usize, out: *mut *mut u8, out_len: *mut usize, is_pkmsg_out: *mut c_int,
) -> c_int {
    let s = &mut *sess;
    let (mut ck, mut mk, mut iv) = ([0u8; 32], [0u8; 32], [0u8; 16]);
    let (mut ct, mut ct_len) = (ptr::null_mut(), 0usize);
    if sig_chain_step(s.send_chain.as_mut_ptr(), ck.as_mut_ptr(), mk.as_mut_ptr(), iv.as_mut_ptr()) != 0 { return -1; }
    if sig_aes_cbc_encrypt(ck.as_ptr(), iv.as_ptr(), pt, pt_len, &mut ct, &mut ct_len) != 0 { return -1; }

    let (mut rat33, ver, mut mac8) = ([0x05u8; 33], 0x33u8, [0u8; 8]);
    rat33[1..33].copy_from_slice(&s.send_ratchet.pub_key);
    let mut msg_pb = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    let mut wire_msg = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    pb_buf_init(&mut msg_pb); pb_buf_init(&mut wire_msg);
    pb_write_bytes(&mut msg_pb, 1, rat33.as_ptr(), 33);
    pb_write_u32(&mut msg_pb, 2, s.send_n); s.send_n += 1;
    pb_write_u32(&mut msg_pb, 3, s.prev_n);
    pb_write_bytes(&mut msg_pb, 4, ct, ct_len);
    free(ct as *mut c_void);

    pb_buf_append(&mut wire_msg, &ver, 1);
    pb_buf_append(&mut wire_msg, msg_pb.data, msg_pb.len);
    pb_buf_free(&mut msg_pb);
    sig_compute_mac(mk.as_ptr(), (*our_ident).pub_key.as_ptr(), s.remote_ident.as_ptr(), wire_msg.data, wire_msg.len, mac8.as_mut_ptr());
    pb_buf_append(&mut wire_msg, mac8.as_ptr(), 8);

    if s.pending_pkmsg == 0 {
        *out = wire_msg.data; *out_len = wire_msg.len; *is_pkmsg_out = 0;
        return 0;
    }

    let (mut base33, mut id33) = ([0x05u8; 33], [0x05u8; 33]);
    base33[1..33].copy_from_slice(&s.base_pub);
    id33[1..33].copy_from_slice(&(*our_ident).pub_key);
    let mut pk_pb = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    let mut pk_wire = PbBuf { data: ptr::null_mut(), len: 0, cap: 0 };
    pb_buf_init(&mut pk_pb); pb_buf_init(&mut pk_wire);
    if s.has_remote_prekey != 0 { pb_write_u32(&mut pk_pb, 1, s.remote_prekey_id); }
    pb_write_bytes(&mut pk_pb, 2, base33.as_ptr(), 33);
    pb_write_bytes(&mut pk_pb, 3, id33.as_ptr(), 33);
    pb_write_bytes(&mut pk_pb, 4, wire_msg.data, wire_msg.len);
    pb_write_u32(&mut pk_pb, 5, our_reg_id);
    pb_write_u32(&mut pk_pb, 6, s.remote_skey_id);
    pb_buf_free(&mut wire_msg);

    pb_buf_append(&mut pk_wire, &ver, 1);
    pb_buf_append(&mut pk_wire, pk_pb.data, pk_pb.len);
    pb_buf_free(&mut pk_pb);
    *out = pk_wire.data; *out_len = pk_wire.len; *is_pkmsg_out = 1;
    0
}
