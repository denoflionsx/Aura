//! The other side of tools/net_test (the game's network code against the servers'): a host that
//! relays its guests' messages and sends back those addressed to it, behind a relay that loses
//! packets both ways. Ends, saying goodbye, when stdin closes.
//!
//!   test_host PORT LOSS_PERCENT BUILD CONTENT [LOBBY]
use imoq_net::{Event, Host, HostConfig, Listing};
use std::collections::HashMap;
use std::io::Read;
use std::net::{SocketAddr, UdpSocket};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;
use std::time::Duration;

/// Whether the next packet is lost (a small generator: the same losses every run).
fn lost(seed: &mut u64, percent: u64) -> bool {
    *seed ^= *seed << 13;
    *seed ^= *seed >> 7;
    *seed ^= *seed << 17;
    *seed % 100 < percent
}

/// Passes packets between the guests at `port` and the host, losing some: each guest has a socket
/// of its own toward the host, so the host tells them apart.
fn relay(port: u16, host: SocketAddr, percent: u64) -> std::io::Result<()> {
    let front = UdpSocket::bind(("127.0.0.1", port))?;
    front.set_nonblocking(true)?;
    std::thread::spawn(move || {
        let mut guests: HashMap<SocketAddr, UdpSocket> = HashMap::new();
        let mut seed = 0x9E37_79B9_7F4A_7C15u64;
        let mut buf = [0u8; 2048];
        loop {
            while let Ok((n, from)) = front.recv_from(&mut buf) {
                let s = guests.entry(from).or_insert_with(|| {
                    let s = UdpSocket::bind("127.0.0.1:0").expect("a socket");
                    s.set_nonblocking(true).expect("nonblocking");
                    s
                });
                if !lost(&mut seed, percent) {
                    let _ = s.send_to(&buf[..n], host);
                }
            }
            for (guest, s) in &guests {
                while let Ok((n, _)) = s.recv_from(&mut buf) {
                    if !lost(&mut seed, percent) {
                        let _ = front.send_to(&buf[..n], guest);
                    }
                }
            }
            std::thread::sleep(Duration::from_millis(1));
        }
    });
    Ok(())
}

fn main() {
    let a: Vec<String> = std::env::args().skip(1).collect();
    let port: u16 = a[0].parse().expect("a port");
    let percent: u64 = a[1].parse().expect("a percentage");
    let build: u32 = a[2].parse().expect("a build");
    let cfg = HostConfig { name: "host".into(), build, timeout_ms: 1500, ..Default::default() };
    // (with a lobby its guests come straight to it, at the port listed)
    let lobby = a.get(4);
    let at = if lobby.is_some() { port } else { 0 };
    let mut host = Host::bind(("127.0.0.1", at), cfg).expect("the host's port");
    let content = a[3].clone();
    if let Some(l) = lobby {
        let short = u32::from_str_radix(&content[..8], 16).expect("a fingerprint");
        host.set_lobby(l, Listing { name: "host".into(), content: short, mods: "a mod".into(), ws: String::new(), hosted: true }).expect("the lobby");
    } else {
        relay(port, host.local_addr().expect("an address"), percent).expect("the relay's port");
    }
    let content_id = content.clone();
    host.check = Box::new(move |h| {
        if h.build != build {
            Err(imoq_net::VERSION_REFUSED.into())
        } else if h.content != content {
            Err(format!("different game data: yours: {}", h.content_mods))
        } else {
            Ok(())
        }
    });
    // (its mods, for the guest refused for having others)
    let archive: Vec<u8> = (0..1_500_000u32).map(|i| (i * 7 >> 3) as u8).collect();
    let mut sha256 = [0; 32];
    sha256[0] = 0xAB;
    host.set_share(Some(imoq_net::share::Share { archive, sha256, fingerprint: content_id, mods: "harder enemies".into(), speed: 5_000_000 }), [7; 16]);
    let over = Arc::new(AtomicBool::new(false));
    let o = over.clone();
    std::thread::spawn(move || {
        let _ = std::io::stdin().read(&mut [0u8; 1]);
        o.store(true, Ordering::Relaxed);
    });
    println!("ready");
    while !over.load(Ordering::Relaxed) {
        for e in host.poll() {
            if let Event::Message { peer, to: imoq_net::HOST, channel, data } = e {
                host.send(peer, channel, &data, false);
            }
        }
        std::thread::sleep(Duration::from_millis(2));
    }
    host.close();
}
