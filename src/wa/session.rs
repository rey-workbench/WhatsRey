use rand::RngCore;
use crate::crypto::{noise::Keypair, xeddsa};
use crate::proto::{self, RegData};
use crate::store::db::kv_del;

#[derive(Clone)]
pub struct WaSession {
    pub noise_kp: Keypair,
    pub ident_kp: Keypair,
    pub skey_kp: Keypair,
    pub adv_secret: [u8; 32],
    pub reg_id: u32,
    pub skey_id: u32,
    pub username: u64,
    pub device: u32,
}

impl WaSession {
    pub fn load_or_new() -> Self {
        let mut rng = rand::thread_rng();
        let mut adv_secret = [0u8; 32];
        rng.fill_bytes(&mut adv_secret);
        Self {
            noise_kp: Keypair::generate(),
            ident_kp: Keypair::generate(),
            skey_kp: Keypair::generate(),
            adv_secret,
            reg_id: (rng.next_u32() % 16380) + 1,
            skey_id: (rng.next_u32() & 0xFF_FFFF) | 1,
            username: 0,
            device: 0,
        }
    }

    pub fn handshake_payload(&self) -> Vec<u8> {
        if self.username != 0 { return proto::encode_login(self.username, self.device); }
        let mut msg = [0x05u8; 33];
        msg[1..].copy_from_slice(&self.skey_kp.pub_k);
        let reg = RegData {
            reg_id: self.reg_id, skey_id: self.skey_id,
            identity_pub: self.ident_kp.pub_k, skey_pub: self.skey_kp.pub_k,
            skey_sig: xeddsa::sign(&self.ident_kp.priv_k, &msg),
        };
        proto::encode_reg(&reg)
    }

    pub fn clear() { kv_del("session"); }
}
