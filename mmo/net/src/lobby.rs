//! The lobby server (docs/wire-protocol.md 1.8): lists the sessions hosts register and
//! introduces joining players to their hosts (UDP hole punching), as the retired C++ `imoq_lobby`
//! (port/net/net.cpp `run_lobby`) does, in lobby protocol 4: u16 player counts, a session's
//! WebSocket address for browsers, a paged LISTING, and flags (a dedicated server; an official
//! one, registered from an address `set_official` names). Protocol 3 (the same without flags) is
//! still taken and answered in its own form. Browsers list over a WebSocket (`/lobby`, one binary
//! message per datagram); they never register or join. Packets of another protocol are ignored.
use crate::{ws, Reader, Writer, LOBBY_FLAG_OFFICIAL, LOBBY_FLAG_SERVER, LOBBY_MAGIC};
use std::collections::{BTreeMap, HashMap};
use std::io;
use std::net::{SocketAddr, UdpSocket};
use std::time::Instant;

const REGISTER: u8 = 1;
const REGISTERED: u8 = 2;
const UNREGISTER: u8 = 3;
const LIST: u8 = 4;
const LISTING: u8 = 5;
const JOIN: u8 = 6;
const JOININFO: u8 = 7;
const NOSESSION: u8 = 8;
const PUNCH: u8 = 9;

use crate::LOBBY_PROTOCOL;
/// The oldest lobby protocol still taken (3: no flags).
const OLDEST_PROTOCOL: u16 = 3;
fn known(proto: u16) -> bool {
    (OLDEST_PROTOCOL..=LOBBY_PROTOCOL).contains(&proto)
}
const EXPIRE_MS: i64 = 8000;
const MAX_LISTINGS: usize = 4096;
const PACKETS_PER_SECOND: u32 = 40;
/// A LISTING's entries fill at most this many bytes.
const LIST3_BYTES: usize = 1100;
const NAME_MAX: usize = 31;
const MODS_MAX: usize = 32;
const WS_MAX: usize = 120;
/// The path browsers open the lobby's WebSocket at.
pub const LOBBY_PATH: &str = "/lobby";

#[derive(Clone, Debug)]
struct Listing {
    addr: SocketAddr,
    lan_ip: u32,
    lan_port: u16,
    build: u32,
    name: String,
    players: u16,
    max: u16,
    content: u32,
    mods: String,
    /// Where browsers join it (empty: they can't).
    ws: String,
    /// A dedicated server (it said so: protocol 4), and one the lobby vouches for.
    server: bool,
    official: bool,
    seen_ms: i64,
}

/// Whether an IPv4 address (host order) is loopback, private or link-local.
pub fn is_local_ip(ip: u32) -> bool {
    let (a, b) = (ip >> 24, (ip >> 16) & 0xff);
    a == 127 || a == 10 || (a == 172 && (16..32).contains(&b)) || (a == 192 && b == 168) || (a == 169 && b == 254)
}

/// Where a guest finds a host (as the C++ lobby did): `host` is where it registered from, `lan` its own
/// LAN address as it told us. 0 is "where you reached me", the lobby's address as the guest knows it.
/// A host on loopback is on the lobby's machine, so that's right for every guest from elsewhere, on
/// the LAN too (its `lan` is 127.0.0.1 then, the way to the lobby: no use to another machine).
/// Behind the same router as the host, its LAN address. A host on a private address shares the
/// lobby's network, and the lobby can't know its public address: a guest elsewhere is told 0.
pub fn host_address(host: (u32, u16), lan: (u32, u16), guest_ip: u32) -> (u32, u16) {
    let loopback = |ip: u32| ip >> 24 == 127;
    if loopback(host.0) && !loopback(guest_ip) {
        (0, host.1)
    } else if guest_ip == host.0 && lan.0 != 0 {
        lan
    } else if is_local_ip(host.0) && !is_local_ip(guest_ip) {
        (0, host.1)
    } else {
        host
    }
}

fn v4(a: &SocketAddr) -> Option<(u32, u16)> {
    match a {
        SocketAddr::V4(v) => Some((u32::from(*v.ip()), v.port())),
        SocketAddr::V6(_) => None,
    }
}

pub struct LobbyServer {
    wire: ws::Wire,
    listings: BTreeMap<u32, Listing>,
    rate: HashMap<SocketAddr, (i64, u32)>,
    clock: Instant,
    seed: u64,
    last_sweep: i64,
    /// The addresses official servers register from (`set_official`).
    official: Vec<std::net::IpAddr>,
    /// Where it says what happens (a host listed, unlisted, expired).
    pub log: Box<dyn FnMut(&str)>,
}

impl LobbyServer {
    pub fn bind(addr: &str) -> io::Result<LobbyServer> {
        let udp = UdpSocket::bind(addr)?;
        udp.set_nonblocking(true)?;
        let wire = ws::Wire::new(udp);
        wire.set_path(LOBBY_PATH);
        let seed = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(1, |d| d.as_nanos() as u64) | 1;
        Ok(LobbyServer { wire, listings: BTreeMap::new(), rate: HashMap::new(), clock: Instant::now(), seed, last_sweep: 0, official: Vec::new(), log: Box::new(|_| {}) })
    }

    pub fn local_addr(&self) -> io::Result<SocketAddr> {
        self.wire.udp.local_addr()
    }

    /// Takes browsers' WebSocket clients on `addr` (TCP; `GET /lobby`).
    pub fn listen_websocket(&mut self, addr: &str) -> io::Result<SocketAddr> {
        self.wire.listen(addr)
    }

    /// A dedicated server registering from one of these addresses is listed as official (first,
    /// marked): the operator's own (imoq_mmo_lobby --official). A player's game never is.
    pub fn set_official(&mut self, ips: Vec<std::net::IpAddr>) {
        self.official = ips;
    }

    /// How many sessions are listed.
    pub fn sessions(&self) -> usize {
        self.listings.len()
    }

    fn next_id(&mut self) -> u32 {
        loop {
            self.seed ^= self.seed << 13;
            self.seed ^= self.seed >> 7;
            self.seed ^= self.seed << 17;
            let id = (self.seed >> 16) as u32;
            if id != 0 && !self.listings.contains_key(&id) {
                return id;
            }
        }
    }

    fn header(t: u8) -> Writer {
        let mut w = Writer(Vec::with_capacity(64));
        w.u32(LOBBY_MAGIC);
        w.u8(t);
        w
    }

    fn send(&self, to: SocketAddr, w: &Writer) {
        let _ = self.wire.send_to(&w.0, to);
    }

    /// Handles everything waiting and drops listings gone quiet. Call often (every 10-100 ms).
    pub fn poll(&mut self) {
        let t = self.clock.elapsed().as_millis() as i64;
        let mut buf = [0u8; 2048];
        loop {
            match self.wire.recv_from(&mut buf) {
                Ok((n, from)) => {
                    let p = buf[..n].to_vec();
                    self.on_packet(from, &p, t);
                }
                Err(e) if e.kind() == io::ErrorKind::WouldBlock => break,
                Err(e) if e.kind() == io::ErrorKind::ConnectionReset => continue,
                Err(_) => break,
            }
        }
        let _ = self.wire.take_closed();
        if t - self.last_sweep >= 1000 {
            self.last_sweep = t;
            let gone: Vec<u32> = self.listings.iter().filter(|(_, l)| t - l.seen_ms > EXPIRE_MS).map(|(&id, _)| id).collect();
            for id in gone {
                let l = self.listings.remove(&id).unwrap();
                (self.log)(&format!("expired {}", l.name));
            }
            let second = t / 1000;
            self.rate.retain(|_, r| r.0 >= second - 1);
        }
    }

    fn on_packet(&mut self, from: SocketAddr, p: &[u8], t: i64) {
        let r = self.rate.entry(from).or_insert((t / 1000, 0));
        if r.0 != t / 1000 {
            *r = (t / 1000, 0);
        }
        r.1 += 1;
        if r.1 > PACKETS_PER_SECOND {
            return;
        }
        let mut r = Reader::new(p);
        if r.u32() != LOBBY_MAGIC {
            return;
        }
        let browser = ws::is_websocket(&from);
        match r.u8() {
            REGISTER if !browser => self.register(from, &mut r, t),
            UNREGISTER if !browser => {
                if let Some(id) = self.listings.iter().find(|(_, l)| l.addr == from).map(|(&id, _)| id) {
                    let l = self.listings.remove(&id).unwrap();
                    (self.log)(&format!("unlisted {}", l.name));
                }
            }
            LIST => self.list(from, &mut r),
            JOIN if !browser => self.join(from, &mut r),
            _ => {}
        }
    }

    fn register(&mut self, from: SocketAddr, r: &mut Reader, t: i64) {
        let proto = r.u16();
        let build = r.u32();
        let name = r.str();
        let (players, max) = (r.u16(), r.u16());
        let lan_ip = r.u32();
        let lan_port = r.u16();
        let content = r.u32();
        let mods = r.str();
        let ws = r.str();
        let flags = if proto >= 4 { r.u8() } else { 0 };
        if !known(proto) || !r.ok || v4(&from).is_none() {
            return;
        }
        let server = flags & LOBBY_FLAG_SERVER != 0;
        let official = server && self.official.contains(&from.ip());
        let id = match self.listings.iter().find(|(_, l)| l.addr == from).map(|(&id, _)| id) {
            Some(id) => id,
            None => {
                if self.listings.len() >= MAX_LISTINGS {
                    return;
                }
                let id = self.next_id();
                let what = if official { ", the official server" } else if server { ", a server" } else { "" };
                (self.log)(&format!("listed {name} at {from} (session {id}{what})"));
                id
            }
        };
        let cut = |s: &str, n: usize| s.chars().take(n).collect::<String>();
        // (only a browser address worth showing: wss:// or ws://)
        let ws = if ws.starts_with("wss://") || ws.starts_with("ws://") { cut(&ws, WS_MAX) } else { String::new() };
        self.listings.insert(id, Listing { addr: from, lan_ip, lan_port, build, name: cut(&name, NAME_MAX), players, max, content, mods: cut(&mods, MODS_MAX), ws, server, official, seen_ms: t });
        let mut w = Self::header(REGISTERED);
        w.u32(id);
        self.send(from, &w);
    }

    fn list(&mut self, from: SocketAddr, r: &mut Reader) {
        let proto = r.u16();
        let build = r.u32();
        let start = r.u16() as usize;
        if !r.ok || !known(proto) {
            return;
        }
        let mut v: Vec<(&u32, &Listing)> = self.listings.iter().filter(|(_, l)| l.build == build).collect();
        // the official servers first, then other servers, then players' games; those with room
        // first, then by name
        v.sort_by(|a, b| {
            (!a.1.official, !a.1.server, a.1.players >= a.1.max, &a.1.name).cmp(&(!b.1.official, !b.1.server, b.1.players >= b.1.max, &b.1.name))
        });
        let mut w = Self::header(LISTING);
        {
            let total = v.len().min(u16::MAX as usize);
            let mut body = Writer::default();
            let mut count = 0u8;
            for (id, l) in v.iter().skip(start) {
                let mut e = Writer::default();
                e.u32(**id);
                e.str(&l.name);
                e.u16(l.players);
                e.u16(l.max);
                e.u32(l.content);
                e.str(&l.mods);
                e.str(&l.ws);
                if proto >= 4 {
                    e.u8(if l.server { LOBBY_FLAG_SERVER } else { 0 } | if l.official { LOBBY_FLAG_OFFICIAL } else { 0 });
                }
                if body.0.len() + e.0.len() > LIST3_BYTES || count == 255 {
                    break;
                }
                body.0.extend_from_slice(&e.0);
                count += 1;
            }
            w.u16(total as u16);
            w.u16(start.min(u16::MAX as usize) as u16);
            w.u8(count);
            w.0.extend_from_slice(&body.0);
        }
        self.send(from, &w);
    }

    fn join(&mut self, from: SocketAddr, r: &mut Reader) {
        let proto = r.u16();
        let id = r.u32();
        if !r.ok || !known(proto) {
            return;
        }
        let Some(l) = self.listings.get(&id) else {
            let mut w = Self::header(NOSESSION);
            w.u32(id);
            return self.send(from, &w);
        };
        let (Some((host_ip, host_port)), Some((guest_ip, guest_port))) = (v4(&l.addr), v4(&from)) else { return };
        let (ip, port) = host_address((host_ip, host_port), (l.lan_ip, l.lan_port), guest_ip);
        let mut w = Self::header(JOININFO);
        w.u32(id);
        w.u32(ip);
        w.u16(port);
        self.send(from, &w);
        let mut p = Self::header(PUNCH);
        p.u32(guest_ip);
        p.u16(guest_port);
        let to = l.addr;
        self.send(to, &p);
    }
}
