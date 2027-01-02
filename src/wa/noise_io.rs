use crate::crypto::noise::{aes_gcm_decrypt, aes_gcm_encrypt, x25519_dh, Keypair, NoiseCtx, WA_MAGIC};
use crate::net::ws::{WsClient, OP_BINARY};
use crate::proto;

pub struct NoiseTransport {
    pub ws: WsClient,
    pub ctx: NoiseCtx,
}

impl NoiseTransport {
    fn send_wa_frame(ws: &mut WsClient, intro: bool, data: &[u8]) -> Option<()> {
        let mut buf = Vec::with_capacity((if intro { 7 } else { 3 }) + data.len());
        if intro { buf.extend_from_slice(&WA_MAGIC); }
        let n = data.len();
        buf.push(((n >> 16) & 0xFF) as u8);
        buf.push(((n >> 8) & 0xFF) as u8);
        buf.push((n & 0xFF) as u8);
        buf.extend_from_slice(data);
        ws.send_frame(OP_BINARY, &buf)
    }

    fn recv_wa_frame(ctx: &mut NoiseCtx, ws: &mut WsClient) -> Result<Option<Vec<u8>>, ()> {
        loop {
            if ctx.in_buf.len() >= 3 {
                let flen = ((ctx.in_buf[0] as usize) << 16) | ((ctx.in_buf[1] as usize) << 8) | ctx.in_buf[2] as usize;
                if ctx.in_buf.len() >= 3 + flen {
                    let out = ctx.in_buf[3..3 + flen].to_vec();
                    ctx.in_buf.drain(..3 + flen);
                    return Ok(Some(out));
                }
            }
            let Some((_, raw)) = ws.recv_frame()? else { return Ok(None); };
            ctx.in_buf.extend_from_slice(&raw);
        }
    }

    pub fn handshake(mut ws: WsClient, static_kp: &Keypair, payload: &[u8]) -> Option<Self> {
        let mut ctx = NoiseCtx::new();
        let eph = Keypair::generate();
        ctx.authenticate(&eph.pub_k);
        Self::send_wa_frame(&mut ws, true, &proto::encode_client_hello(&eph.pub_k))?;
        let srv_raw = Self::recv_wa_frame(&mut ctx, &mut ws).ok()??;
        let sh = proto::decode_server_hello(&srv_raw)?;
        ctx.authenticate(&sh.ephemeral);
        ctx.mix_key(&x25519_dh(&eph.priv_k, &sh.ephemeral));
        let srv_stat = ctx.decrypt_and_hash(&sh.static_enc)?;
        if srv_stat.len() < 32 { return None; }
        ctx.mix_key(&x25519_dh(&eph.priv_k, srv_stat[..32].try_into().ok()?));
        let _ = ctx.decrypt_and_hash(&sh.payload_enc)?;
        let stat_enc = ctx.encrypt_and_hash(&static_kp.pub_k)?;
        ctx.mix_key(&x25519_dh(&static_kp.priv_k, &sh.ephemeral));
        let pay_enc = ctx.encrypt_and_hash(payload)?;
        Self::send_wa_frame(&mut ws, false, &proto::encode_client_finish(&stat_enc, &pay_enc))?;
        ctx.finish_init();
        ws.set_read_timeout_ms(250);
        Some(Self { ws, ctx })
    }

    pub fn send(&mut self, pt: &[u8]) -> Option<()> {
        crate::log_dev!("noise", "tx {}B {}", pt.len(), pt.iter().take(96).map(|b| format!("{b:02x}")).collect::<String>());
        let ctr = self.ctx.write_ctr; self.ctx.write_ctr += 1;
        let ct = aes_gcm_encrypt(&self.ctx.enc_key, ctr, &[], pt)?;
        Self::send_wa_frame(&mut self.ws, false, &ct)
    }

    pub fn recv(&mut self) -> Result<Option<Vec<u8>>, ()> {
        let Some(ct) = Self::recv_wa_frame(&mut self.ctx, &mut self.ws)? else { return Ok(None); };
        let ctr = self.ctx.read_ctr; self.ctx.read_ctr += 1;
        match aes_gcm_decrypt(&self.ctx.dec_key, ctr, &[], &ct) {
            Some(pt) => Ok(Some(pt)),
            None => { crate::log_dev!("noise", "decrypt fail len={} ctr={ctr}", ct.len()); Err(()) }
        }
    }
}
