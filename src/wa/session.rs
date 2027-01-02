use rand::RngCore;
use crate::crypto::{noise::Keypair, xeddsa};
use crate::proto::{self, RegData};
use crate::store::db::{kv_del, kv_del_prefix, kv_get, kv_put};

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
        if let Some(b) = kv_get("session") {
            if b.len() == 244 {
                let mut s = Self {
                    noise_kp: Keypair { priv_k: b[0..32].try_into().unwrap(), pub_k: b[32..64].try_into().unwrap() },
                    ident_kp: Keypair { priv_k: b[64..96].try_into().unwrap(), pub_k: b[96..128].try_into().unwrap() },
                    skey_kp: Keypair { priv_k: b[128..160].try_into().unwrap(), pub_k: b[160..192].try_into().unwrap() },
                    adv_secret: b[192..224].try_into().unwrap(),
                    reg_id: u32::from_be_bytes(b[224..228].try_into().unwrap()),
                    skey_id: u32::from_be_bytes(b[228..232].try_into().unwrap()),
                    username: u64::from_be_bytes(b[232..240].try_into().unwrap()),
                    device: u32::from_be_bytes(b[240..244].try_into().unwrap()),
                };
                if s.reg_id != 0 { return s; }
                s.reg_id = 1;
            }
        }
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

    pub fn save(&self) {
        let mut b = Vec::with_capacity(244);
        b.extend_from_slice(&self.noise_kp.priv_k); b.extend_from_slice(&self.noise_kp.pub_k);
        b.extend_from_slice(&self.ident_kp.priv_k); b.extend_from_slice(&self.ident_kp.pub_k);
        b.extend_from_slice(&self.skey_kp.priv_k); b.extend_from_slice(&self.skey_kp.pub_k);
        b.extend_from_slice(&self.adv_secret);
        b.extend_from_slice(&self.reg_id.to_be_bytes());
        b.extend_from_slice(&self.skey_id.to_be_bytes());
        b.extend_from_slice(&self.username.to_be_bytes());
        b.extend_from_slice(&self.device.to_be_bytes());
        kv_put("session", &b);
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

    pub fn clear() {
        kv_del("session"); kv_del("adv_acc");
        for p in ["sig:", "pk:", "sk:", "md:"] { kv_del_prefix(p); }
    }
}
