pub mod adv;

use std::sync::atomic::{AtomicU32, Ordering};
use md5::{Digest, Md5};
use crate::config::{WA_VER_PRIMARY, WA_VER_SECONDARY, WA_VER_TERTIARY_DEFAULT};
use crate::wire::{read_sub, read_tag, skip_field, PbBuf};

pub static WA_VER_TERTIARY: AtomicU32 = AtomicU32::new(WA_VER_TERTIARY_DEFAULT);

pub struct ServerHello { pub ephemeral: [u8; 32], pub static_enc: Vec<u8>, pub payload_enc: Vec<u8> }
pub struct RegData { pub reg_id: u32, pub skey_id: u32, pub identity_pub: [u8; 32], pub skey_pub: [u8; 32], pub skey_sig: [u8; 64] }

pub fn encode_client_hello(ephemeral_pub: &[u8; 32]) -> Vec<u8> {
    let (mut ch, mut hm) = (PbBuf::new(), PbBuf::new());
    ch.write_bytes(1, ephemeral_pub);
    hm.write_bytes(2, &ch.0);
    hm.0
}

pub fn decode_server_hello(buf: &[u8]) -> Option<ServerHello> {
    let mut pos = 0;
    let mut sh_slice = None;
    while pos < buf.len() {
        let (f, w) = read_tag(buf, &mut pos)?;
        if f == 3 && w == 2 { sh_slice = Some(read_sub(buf, &mut pos)?); break; }
        if !skip_field(buf, &mut pos, w) { return None; }
    }
    let sh = sh_slice?;
    let (mut p, mut eph, mut stat, mut pay, mut got_eph) = (0, [0u8; 32], Vec::new(), Vec::new(), false);
    while p < sh.len() {
        let (f, w) = read_tag(sh, &mut p)?;
        if w == 2 {
            let s = read_sub(sh, &mut p)?;
            match f {
                1 if s.len() == 32 => { eph.copy_from_slice(s); got_eph = true; }
                2 => stat = s.to_vec(),
                3 => pay = s.to_vec(),
                _ => {}
            }
        } else if !skip_field(sh, &mut p, w) { return None; }
    }
    if got_eph && !stat.is_empty() && !pay.is_empty() {
        Some(ServerHello { ephemeral: eph, static_enc: stat, payload_enc: pay })
    } else { None }
}

pub fn encode_client_finish(stat_enc: &[u8], payload_enc: &[u8]) -> Vec<u8> {
    let (mut cf, mut hm) = (PbBuf::new(), PbBuf::new());
    cf.write_bytes(1, stat_enc);
    cf.write_bytes(2, payload_enc);
    hm.write_bytes(4, &cf.0);
    hm.0
}

fn encode_base_payload(out: &mut PbBuf, passive: bool) {
    let (mut ver, mut ua, mut web) = (PbBuf::new(), PbBuf::new(), PbBuf::new());
    ver.write_u32(1, WA_VER_PRIMARY); ver.write_u32(2, WA_VER_SECONDARY); ver.write_u32(3, WA_VER_TERTIARY.load(Ordering::Relaxed));
    ua.write_u32(1, 14); ua.write_bytes(2, &ver.0); ua.write_str(3, "000"); ua.write_str(4, "000"); ua.write_str(5, "0.1");
    ua.write_str(7, "Desktop"); ua.write_str(8, "0.1"); ua.write_u32(10, 0); ua.write_str(11, "en"); ua.write_str(12, "US");
    web.write_u32(4, 0);
    out.write_bool(3, passive); out.write_bytes(5, &ua.0); out.write_bytes(6, &web.0); out.write_u32(12, 1); out.write_u32(13, 1);
}

pub fn encode_login(username: u64, device: u32) -> Vec<u8> {
    let mut out = PbBuf::new();
    encode_base_payload(&mut out, true);
    out.write_u64(1, username);
    out.write_u32(18, device);
    out.write_bool(33, true);
    out.write_bool(41, false);
    out.0
}

pub fn encode_reg(reg: &RegData) -> Vec<u8> {
    let (mut out, mut drd, mut dv, mut dp, mut hsc) = (PbBuf::new(), PbBuf::new(), PbBuf::new(), PbBuf::new(), PbBuf::new());
    encode_base_payload(&mut out, false);
    dv.write_u32(1, 10); dv.write_u32(2, 15); dv.write_u32(3, 7);
    hsc.write_u32(3, 10240); hsc.write_bool(4, true); hsc.write_bool(6, false);
    for f in [7, 8, 9, 10, 11, 12, 14] { hsc.write_bool(f, true); }
    hsc.write_bool(15, false);
    dp.write_str(1, "Ubuntu"); dp.write_bytes(2, &dv.0); dp.write_u32(3, 1); dp.write_bool(4, true); dp.write_bytes(5, &hsc.0);
    let ver = format!("{WA_VER_PRIMARY}.{WA_VER_SECONDARY}.{}", WA_VER_TERTIARY.load(Ordering::Relaxed));
    let build_hash = Md5::digest(ver.as_bytes());
    drd.write_bytes(1, &reg.reg_id.to_be_bytes());
    drd.write_bytes(2, &[0x05]);
    drd.write_bytes(3, &reg.identity_pub);
    drd.write_bytes(4, &reg.skey_id.to_be_bytes()[1..4]);
    drd.write_bytes(5, &reg.skey_pub);
    drd.write_bytes(6, &reg.skey_sig);
    drd.write_bytes(7, &build_hash);
    drd.write_bytes(8, &dp.0);
    out.write_bytes(19, &drd.0);
    out.write_bool(33, false);
    out.0
}
