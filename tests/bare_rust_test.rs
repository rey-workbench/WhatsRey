use whatsrey::crypto::{media, noise, pkmsg, sender_key, signal, xeddsa};
use whatsrey::net::has_crlf;
use whatsrey::proto;
use whatsrey::store::chat;
use whatsrey::wabinary::{decode::decode, encode::encode, Node};
use whatsrey::wire::{read_varint, PbBuf};

#[test]
fn pure_rust_end_to_end_core() {
    let mut b = PbBuf::new();
    b.write_varint(300);
    let mut pos = 0;
    assert_eq!(read_varint(&b.0, &mut pos), Some(300));

    let mut root = Node::new("iq").with_attr("id", "ping_1");
    root.add_child(Node::new("ping"));
    let dec = decode(&encode(&root)).unwrap();
    assert_eq!(dec.attr("id"), Some("ping_1"));
    assert!(dec.child("ping").is_some());

    let (a, b_kp, b_skey, b_pk) = (noise::Keypair::generate(), noise::Keypair::generate(), noise::Keypair::generate(), noise::Keypair::generate());
    assert_eq!(noise::x25519_dh(&a.priv_k, &b_kp.pub_k), noise::x25519_dh(&b_kp.priv_k, &a.pub_k));
    let _sig = xeddsa::sign(&a.priv_k, b"hello");

    let mut a_s = signal::SignalSession::init_outbound(&a, 2, &b_kp.pub_k, 1, &b_skey.pub_k, Some((7, &b_pk.pub_k)));
    let (ct, is_pk) = a_s.encrypt(&a, 1, b"secret");
    assert!(is_pk);
    let (_, pt) = pkmsg::decrypt_pkmsg(&b_kp, &b_skey, &[signal::Prekey { id: 7, kp: b_pk }], &ct).unwrap();
    assert_eq!(pt, b"secret");

    let mut sk = sender_key::SenderKey::generate();
    let dist = sk.encode_dist("123@g.us");
    let (gid, mut sk2) = sender_key::parse_dist(&dist).unwrap();
    assert_eq!(gid, "123@g.us");
    let gct = sk.encrypt(b"group").unwrap();
    assert_eq!(sk2.decrypt(&gct).unwrap(), b"group");

    let enc = media::encrypt_media(b"imgdata", b"WhatsApp Image Keys");
    assert_eq!(media::decrypt_media(&enc.enc_data, &enc.media_key, b"WhatsApp Image Keys").unwrap(), b"imgdata");
    assert!(has_crlf("bad\r\n"));
    assert!(!proto::encode_login(12345, 1).is_empty());

    let tmp = std::env::temp_dir().join(format!("whatsrey_bare_{}", std::process::id()));
    std::env::set_var("XDG_DATA_HOME", &tmp);
    chat::init();
    chat::upsert_contact("6281@s.whatsapp.net", Some("Rey"));
    chat::add_message("6281@s.whatsapp.net", "M1", true, 100, 2, "hi");
    assert_eq!(chat::get_messages("6281@s.whatsapp.net").len(), 1);
    chat::delete_message("M1");
    assert_eq!(chat::get_messages("6281@s.whatsapp.net").len(), 0);
    let _ = std::fs::remove_dir_all(&tmp);
}
