use core::ffi::{c_char, c_int, c_uint, c_ulong, c_void};
use core::ptr;
use std::ffi::CString;
use crate::net::http::tls_http_get;
use crate::noise::free;
use crate::signal::cbc::signal_decrypt_media;
use crate::signal::history::WaHistoryNotif;
use crate::store::chat_contacts::{store_begin_batch, store_end_batch};
use crate::wire::read::{pb_read_varint, pb_skip_field};
use super::conv::hist_parse_conversation;
use super::events::{wa_emit_refresh, wa_emit_state};
use super::lid_parse::{hist_parse_lid_mapping, hist_parse_pushname};
use super::prefetch::wa_prefetch_start;

#[repr(C)]
struct ZStream {
    next_in: *const u8, avail_in: c_uint, total_in: c_ulong,
    next_out: *mut u8, avail_out: c_uint, total_out: c_ulong,
    msg: *const c_char, state: *mut c_void, zalloc: *mut c_void, zfree: *mut c_void, opaque: *mut c_void,
    data_type: c_int, adler: c_ulong, reserved: c_ulong,
}

#[link(name = "z")]
extern "C" {
    fn inflateInit2_(strm: *mut ZStream, window_bits: c_int, version: *const c_char, stream_size: c_int) -> c_int;
    fn inflate(strm: *mut ZStream, flush: c_int) -> c_int;
    fn inflateEnd(strm: *mut ZStream) -> c_int;
}

unsafe fn inflate_zlib(inp: *const u8, in_len: usize) -> Option<Vec<u8>> {
    let mut zs: ZStream = core::mem::zeroed();
    zs.next_in = inp; zs.avail_in = in_len as c_uint;
    if inflateInit2_(&mut zs, 15 + 32, c"1.2.11".as_ptr(), core::mem::size_of::<ZStream>() as c_int) != 0 { return None; }
    let mut buf = vec![0u8; in_len * 4 + 4096];
    loop {
        if zs.total_out as usize >= buf.len() {
            if buf.len() > 128 * 1024 * 1024 { inflateEnd(&mut zs); return None; }
            buf.resize(buf.len() * 2, 0);
        }
        zs.next_out = buf.as_mut_ptr().add(zs.total_out as usize);
        zs.avail_out = (buf.len() - zs.total_out as usize) as c_uint;
        let rc = inflate(&mut zs, 0);
        if rc == 1 { break; }
        if rc != 0 { inflateEnd(&mut zs); return None; }
    }
    let out_len = zs.total_out as usize;
    inflateEnd(&mut zs);
    buf.truncate(out_len);
    Some(buf)
}

#[no_mangle]
pub unsafe extern "C" fn wa_process_history_sync(notif: *const WaHistoryNotif) {
    wa_emit_state(c"SYNCING".as_ptr(), c"Sinkronisasi riwayat & kontak...".as_ptr());
    let (mut enc, mut gz, mut enc_len, mut gz_len) = (ptr::null_mut(), ptr::null_mut(), 0usize, 0usize);
    let (z_in, z_len) = if !(*notif).inline_payload.is_null() && (*notif).inline_len > 0 {
        ((*notif).inline_payload as *const u8, (*notif).inline_len)
    } else {
        if tls_http_get(c"mmg.whatsapp.net".as_ptr(), 443, (*notif).direct_path.as_ptr(), &mut enc, &mut enc_len) != 0 { return; }
        let ok = signal_decrypt_media(enc, enc_len, (*notif).media_key.as_ptr(), c"WhatsApp History Keys".as_ptr(), &mut gz, &mut gz_len) == 0;
        free(enc as *mut c_void);
        if !ok { return; }
        (gz as *const u8, gz_len)
    };
    let raw = inflate_zlib(z_in, z_len);
    free(gz as *mut c_void); free((*notif).inline_payload as *mut c_void);
    let Some(raw) = raw else { return; };

    let (mut pos, mut convs) = (0usize, 0usize);
    store_begin_batch();
    while pos < raw.len() {
        let (mut tag, mut blen) = (0u64, 0u64);
        if pb_read_varint(raw.as_ptr(), raw.len(), &mut pos, &mut tag) != 0 { break; }
        if (tag & 7) == 2 && (tag >> 3) == 15 {
            if pb_read_varint(raw.as_ptr(), raw.len(), &mut pos, &mut blen) != 0 || pos + blen as usize > raw.len() { break; }
            hist_parse_lid_mapping(raw.as_ptr().add(pos), blen as usize); pos += blen as usize;
        } else if pb_skip_field(raw.as_ptr(), raw.len(), &mut pos, (tag & 7) as u8) != 0 { break; }
    }
    pos = 0;
    while pos < raw.len() {
        let (mut tag, mut blen) = (0u64, 0u64);
        if pb_read_varint(raw.as_ptr(), raw.len(), &mut pos, &mut tag) != 0 { break; }
        let (f, w) = ((tag >> 3) as u32, (tag & 7) as u8);
        if w == 2 && (f == 2 || f == 6) {
            if pb_read_varint(raw.as_ptr(), raw.len(), &mut pos, &mut blen) != 0 || pos + blen as usize > raw.len() { break; }
            if f == 2 { hist_parse_conversation(raw.as_ptr().add(pos), blen as usize); convs += 1; }
            else { hist_parse_pushname(raw.as_ptr().add(pos), blen as usize); }
            pos += blen as usize;
        } else if pb_skip_field(raw.as_ptr(), raw.len(), &mut pos, w) != 0 { break; }
    }
    store_end_batch();
    if let Ok(m) = CString::new(format!("history sync: imported {convs} chats")) { wa_emit_state(c"CONNECTED".as_ptr(), m.as_ptr()); }
    wa_emit_refresh(); wa_prefetch_start();
}
