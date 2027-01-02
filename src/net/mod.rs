pub mod http;
pub mod ws;

use std::net::{TcpStream, ToSocketAddrs};
use std::sync::{Arc, OnceLock};
use std::time::Duration;
use rustls::pki_types::ServerName;
use rustls::{ClientConfig, ClientConnection, RootCertStore, StreamOwned};

pub type TlsStream = StreamOwned<ClientConnection, TcpStream>;

fn tls_config() -> Arc<ClientConfig> {
    static CFG: OnceLock<Arc<ClientConfig>> = OnceLock::new();
    CFG.get_or_init(|| {
        let mut roots = RootCertStore::empty();
        roots.extend(webpki_roots::TLS_SERVER_ROOTS.iter().cloned());
        Arc::new(ClientConfig::builder_with_provider(rustls::crypto::aws_lc_rs::default_provider().into()).with_safe_default_protocol_versions().unwrap().with_root_certificates(roots).with_no_client_auth())
    }).clone()
}

pub fn has_crlf(s: &str) -> bool { s.contains('\r') || s.contains('\n') }

pub fn connect_tls(host: &str, port: u16) -> Option<TlsStream> {
    if has_crlf(host) { return None; }
    let t = Duration::from_secs(15);
    let mut tcp = None;
    for addr in (host, port).to_socket_addrs().ok()? {
        if let Ok(s) = TcpStream::connect_timeout(&addr, t) {
            let _ = s.set_read_timeout(Some(t));
            let _ = s.set_write_timeout(Some(t));
            tcp = Some(s);
            break;
        }
    }
    let name = ServerName::try_from(host.to_string()).ok()?;
    let conn = ClientConnection::new(tls_config(), name).ok()?;
    Some(StreamOwned::new(conn, tcp?))
}
