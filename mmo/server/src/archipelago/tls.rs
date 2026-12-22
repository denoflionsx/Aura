//! TLS to the owner's Archipelago room (`wss://`): rustls, trusting the certificate authorities this
//! computer trusts, and the ones in `archipelago-ca`'s file (a room of one's own).

use std::io::{ErrorKind, Read, Write};
use std::net::TcpStream;
use std::path::Path;
use std::sync::Arc;
use std::time::Instant;

use rustls::pki_types::pem::PemObject;
use rustls::pki_types::{CertificateDer, ServerName};
use rustls::{ClientConfig, ClientConnection, RootCertStore, StreamOwned};

/// Where Linux systems keep the authorities they trust, all in one file.
#[cfg(not(windows))]
const BUNDLES: [&str; 4] = ["/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem"];

pub enum Failed {
    /// The room answered in TLS and can't be trusted: never tried again without it.
    Distrusted(String),
    Other(String),
}

pub fn config(ca: Option<&Path>) -> Result<Arc<ClientConfig>, String> {
    let mut roots = RootCertStore::empty();
    roots.add_parsable_certificates(system());
    if let Some(ca) = ca {
        let unread = |e: String| format!("archipelago-ca {}: {e}", ca.display());
        let own: Vec<_> = CertificateDer::pem_file_iter(ca).map_err(|e| unread(e.to_string()))?.collect::<Result<_, _>>().map_err(|e| unread(e.to_string()))?;
        if own.is_empty() {
            return Err(unread("no certificate in it".into()));
        }
        for c in own {
            roots.add(c).map_err(|e| unread(e.to_string()))?;
        }
    }
    if roots.is_empty() {
        return Err("this computer has no list of the certificate authorities it trusts (on Linux: the ca-certificates package)".into());
    }
    // (ring lacks the post-quantum key exchange, which is all the deprecation is about; the other
    // provider needs cmake and an assembler on every machine that builds the server)
    #[allow(deprecated)]
    let config = ClientConfig::builder_with_provider(Arc::new(rustls::crypto::ring::default_provider()))
        .with_safe_default_protocol_versions()
        .map_err(|e| e.to_string())?
        .with_root_certificates(roots)
        .with_no_client_auth();
    Ok(Arc::new(config))
}

#[cfg(not(windows))]
fn system() -> Vec<CertificateDer<'static>> {
    let named = std::env::var_os("SSL_CERT_FILE").map(std::path::PathBuf::from);
    named.into_iter().chain(BUNDLES.iter().map(Into::into)).find_map(|p| {
        let certs: Vec<_> = CertificateDer::pem_file_iter(p).ok()?.flatten().collect();
        (!certs.is_empty()).then_some(certs)
    }).unwrap_or_default()
}

/// The user's and the computer's trusted roots, less those Windows was told to distrust.
#[cfg(windows)]
fn system() -> Vec<CertificateDer<'static>> {
    let distrusted = store("Disallowed");
    store("ROOT").into_iter().filter(|c| !distrusted.contains(c)).collect()
}

#[cfg(windows)]
fn store(name: &str) -> Vec<CertificateDer<'static>> {
    use std::ffi::c_void;

    // (wincrypt.h's CERT_CONTEXT)
    #[repr(C)]
    struct Context {
        encoding: u32,
        encoded: *const u8,
        size: u32,
        info: *mut c_void,
        store: *mut c_void,
    }
    #[link(name = "crypt32")]
    extern "system" {
        fn CertOpenSystemStoreW(provider: usize, name: *const u16) -> *mut c_void;
        fn CertEnumCertificatesInStore(store: *mut c_void, last: *const Context) -> *const Context;
        fn CertCloseStore(store: *mut c_void, flags: u32) -> i32;
    }
    const X509: u32 = 1;
    let name: Vec<u16> = name.encode_utf16().chain([0]).collect();
    let mut out = Vec::new();
    // SAFETY: the name ends in 0; each context is the store's until the next call, which frees it,
    // and its bytes are copied before that; the walk goes to its end (null), so none is left over.
    unsafe {
        let store = CertOpenSystemStoreW(0, name.as_ptr());
        if store.is_null() {
            return out;
        }
        let mut at = CertEnumCertificatesInStore(store, std::ptr::null());
        while !at.is_null() {
            let c = &*at;
            if c.encoding & X509 != 0 && !c.encoded.is_null() {
                out.push(CertificateDer::from(std::slice::from_raw_parts(c.encoded, c.size as usize).to_vec()));
            }
            at = CertEnumCertificatesInStore(store, at);
        }
        CertCloseStore(store, 0);
    }
    out
}

/// A connection to the room, plain or TLS. Reads and writes keep the socket's time limits.
pub enum Wire {
    Plain(TcpStream),
    Secure(Box<StreamOwned<ClientConnection, TcpStream>>),
}

impl Wire {
    /// TLS over `tcp` (whose reads wait a moment only), its handshake done by `until`.
    pub fn secure(mut tcp: TcpStream, host: &str, config: Arc<ClientConfig>, until: Instant, stop: impl Fn() -> bool) -> Result<Wire, Failed> {
        let other = |e: String| Failed::Other(e);
        let name = ServerName::try_from(host.to_string()).map_err(|_| other(format!("{host} can't be a certificate's name")))?;
        let mut tls = ClientConnection::new(config, name).map_err(|e| other(e.to_string()))?;
        while tls.is_handshaking() {
            if stop() || Instant::now() > until {
                return Err(other("no answer in TLS".into()));
            }
            match tls.complete_io(&mut tcp) {
                Ok(_) => {}
                Err(e) if waiting(&e) => {}
                Err(e) => {
                    return Err(match e.get_ref().and_then(|i| i.downcast_ref::<rustls::Error>()) {
                        Some(rustls::Error::InvalidCertificate(why)) => Failed::Distrusted(format!("its certificate isn't trusted ({why:?})")),
                        _ => other(e.to_string()),
                    })
                }
            }
        }
        Ok(Wire::Secure(Box::new(StreamOwned::new(tls, tcp))))
    }

    pub fn write_all(&mut self, b: &[u8]) -> std::io::Result<()> {
        match self {
            Wire::Plain(s) => s.write_all(b),
            Wire::Secure(s) => {
                s.write_all(b)?;
                s.flush() // (the write itself keeps the socket's errors to itself)
            }
        }
    }

    pub fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> {
        match self {
            Wire::Plain(s) => s.read(b),
            Wire::Secure(s) => s.read(b),
        }
    }
}

/// Nothing came in the time a read waits.
pub fn waiting(e: &std::io::Error) -> bool {
    matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut | ErrorKind::Interrupted)
}
