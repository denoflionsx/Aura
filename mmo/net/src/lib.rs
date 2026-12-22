//! The game's session transport (port/net/net.cpp), for the from-scratch server: the same packets,
//! so the game's own network code talks to it unchanged.
//!
//! Packets (little-endian), each starting with the magic and a type byte:
//!   CONNECT    protocol u16, build u32, name, content, content mods, version (the commit; once the
//!              retired C++ server's instance key) (u8-length strings), ids u8
//!   ACCEPT     your id u8
//!   REJECT     reason
//!   DATA       seq u16, ack u16, ack bits u32, then messages to the end of the packet
//!   DISCONNECT
//! A message: flags u8 (bit 0 reliable), from u8, to u8, channel u8, [reliable id u16], length u16,
//! payload. Each link numbers its packets; every packet acknowledges the newest packet seen from the
//! other side and the 32 before it. A reliable message is resent until a packet carrying it is
//! acknowledged, and delivered in id order. Channel 0xFF is the host's: SYS_JOIN / SYS_LEAVE (id
//! u8, name) tell guests who is in the session.
//!
//! Unlike net.cpp this runs on the caller's thread: `poll` reads what has arrived, `flush` sends
//! what is due, both non-blocking. No lobby here (milestone 8). WebSocket clients (the browser
//! build) carry the same datagrams, one per binary message (`ws`, `Host::listen_websocket`).

mod ws;
pub use ws::{Heard, Programs};
pub mod lobby;
pub mod share;
pub use ws::{base64, is_websocket};

use std::collections::{BTreeMap, BTreeSet, VecDeque};
use std::io;
use std::net::{SocketAddr, ToSocketAddrs, UdpSocket};
use std::time::Instant;

/// Where a link's packets go: a UDP socket, or the host's wire (UDP and WebSocket clients).
trait Out {
    fn send_to(&self, buf: &[u8], to: SocketAddr) -> io::Result<usize>;
}

impl Out for UdpSocket {
    fn send_to(&self, buf: &[u8], to: SocketAddr) -> io::Result<usize> {
        UdpSocket::send_to(self, buf, to)
    }
}

impl Out for ws::Wire {
    fn send_to(&self, buf: &[u8], to: SocketAddr) -> io::Result<usize> {
        ws::Wire::send_to(self, buf, to)
    }
}

/// SHA-1 (the WebSocket handshake's; the server's content fingerprint).
pub fn sha1(data: &[u8]) -> [u8; 20] {
    let mut h: [u32; 5] = [0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0];
    let mut msg = data.to_vec();
    let bits = (data.len() as u64).wrapping_mul(8);
    msg.push(0x80);
    while msg.len() % 64 != 56 {
        msg.push(0);
    }
    msg.extend_from_slice(&bits.to_be_bytes());
    for chunk in msg.chunks(64) {
        let mut w = [0u32; 80];
        for i in 0..16 {
            w[i] = u32::from_be_bytes(chunk[4 * i..4 * i + 4].try_into().unwrap());
        }
        for i in 16..80 {
            w[i] = (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]).rotate_left(1);
        }
        let [mut a, mut b, mut c, mut d, mut e] = h;
        for (i, &wi) in w.iter().enumerate() {
            let (f, k) = match i {
                0..=19 => ((b & c) | (!b & d), 0x5A827999),
                20..=39 => (b ^ c ^ d, 0x6ED9EBA1),
                40..=59 => ((b & c) | (b & d) | (c & d), 0x8F1BBCDC),
                _ => (b ^ c ^ d, 0xCA62C1D6),
            };
            let t = a.rotate_left(5).wrapping_add(f).wrapping_add(e).wrapping_add(k).wrapping_add(wi);
            e = d;
            d = c;
            c = b.rotate_left(30);
            b = a;
            a = t;
        }
        for (x, y) in h.iter_mut().zip([a, b, c, d, e]) {
            *x = x.wrapping_add(y);
        }
    }
    let mut out = [0u8; 20];
    for (i, x) in h.iter().enumerate() {
        out[4 * i..4 * i + 4].copy_from_slice(&x.to_be_bytes());
    }
    out
}

pub const MAGIC: u32 = 0x4E51_4D49; // "IMQN"
pub const PROTOCOL: u16 = 4;
pub const MAX_PEERS: usize = 32;
/// A peer: on a host, a connection id (any number of guests) or a virtual peer; on a
/// guest, the host's local id for someone (fits a byte).
pub type Peer = u16;
pub const HOST: Peer = 0;
pub const BROADCAST: Peer = 0xFFFF;
/// On the wire: everyone (a message's ).
const WIRE_ALL: u8 = 0xFF;
/// In a payload's peer field: someone the receiver doesn't see.
pub const OUT_OF_VIEW: u8 = 0xFE;
pub const MAX_MESSAGE: usize = 1024;
pub const SYSTEM_CHANNEL: u8 = 0xFF;
/// Peer ids from here up are the host's own virtual peers (`Host::add_virtual`: an mmo server's
/// places, each field or dungeon floor it runs); guests' are below. Each guest numbers them
/// itself, and sees only those its view holds (its own place), so their count doesn't take from
/// the game's 31 peers. (16 was the most places at once: past them no field or floor opened.)
pub const VIRTUAL_FIRST: Peer = 0xF000;
pub const VIRTUAL_COUNT: Peer = 256;
const MAX_PACKET: usize = 1200;
const KEEPALIVE_MS: i64 = 100;
const CONNECT_RETRY_MS: i64 = 250;
const WINDOW: u16 = 256;

const CONNECT: u8 = 1;
const ACCEPT: u8 = 2;
const REJECT: u8 = 3;
const DATA: u8 = 4;
const DISCONNECT: u8 = 5;
// 7-9: the host's mods (share.rs)
const PUNCH: u8 = 6; // (to a guest the lobby introduced: opens the host's router to it; ignored there)

/// Lobby protocol magic. See docs/wire-protocol.md.
pub const LOBBY_MAGIC: u32 = 0x4C51_4D49; // "IMQL"
/// Lobby protocol 4 adds a flags byte to REGISTER and to each LISTING entry (LOBBY_FLAG_*); the
/// lobby still takes protocol 3 (no flags) from older games.
pub const LOBBY_PROTOCOL: u16 = 4;
/// REGISTER and LISTING: a dedicated server (imoq_mmo), not a player's game.
pub const LOBBY_FLAG_SERVER: u8 = 1;
/// LISTING: a server the lobby vouches for (imoq_mmo_lobby --official: registered from its address).
pub const LOBBY_FLAG_OFFICIAL: u8 = 2;
pub const LOBBY_PORT: u16 = 47268;
const LOBBY_REGISTER_MS: i64 = 2000;
const LOBBY_MODS_MAX: usize = 32;
const LOBBY_REGISTER: u8 = 1;
const LOBBY_REGISTERED: u8 = 2;
const LOBBY_UNREGISTER: u8 = 3;
const LOBBY_PUNCH: u8 = 9;

/// What a host's lobby listing says.
#[derive(Clone, Debug, Default)]
pub struct Listing {
    pub name: String,
    /// The content fingerprint's first 32 bits (its first 8 hex digits), 0 none.
    pub content: u32,
    /// The mods players must have, as the game names them (shortened to 32 characters).
    pub mods: String,
    /// Where browsers join it (`wss://...`; lobby protocol 3), empty: they can't.
    pub ws: String,
    /// A player's game's own server: listed as a player's game, not a dedicated server.
    pub hosted: bool,
}

struct Lobby {
    addr: SocketAddr,
    listing: Listing,
    lan_ip: u32,
    last_ms: i64,
    /// The listing's id, once the lobby has answered.
    id: Option<u32>,
}
const SYS_JOIN: u8 = 1;
const SYS_LEAVE: u8 = 2;

fn seq_newer(a: u16, b: u16) -> bool {
    a != b && a.wrapping_sub(b) < 0x8000
}

#[derive(Default)]
struct Writer(Vec<u8>);

impl Writer {
    fn packet(t: u8) -> Writer {
        let mut w = Writer(Vec::with_capacity(64));
        w.u32(MAGIC);
        w.u8(t);
        w
    }
    fn u8(&mut self, v: u8) {
        self.0.push(v);
    }
    fn u16(&mut self, v: u16) {
        self.0.extend_from_slice(&v.to_le_bytes());
    }
    fn u32(&mut self, v: u32) {
        self.0.extend_from_slice(&v.to_le_bytes());
    }
    fn str(&mut self, s: &str) {
        let b = &s.as_bytes()[..s.len().min(255)];
        self.u8(b.len() as u8);
        self.0.extend_from_slice(b);
    }
}

struct Reader<'a> {
    p: &'a [u8],
    ok: bool,
}

impl<'a> Reader<'a> {
    fn new(p: &'a [u8]) -> Self {
        Reader { p, ok: true }
    }
    fn take(&mut self, n: usize) -> &'a [u8] {
        if !self.ok || self.p.len() < n {
            self.ok = false;
            return &[];
        }
        let (a, b) = self.p.split_at(n);
        self.p = b;
        a
    }
    fn u8(&mut self) -> u8 {
        self.take(1).first().copied().unwrap_or(0)
    }
    fn u16(&mut self) -> u16 {
        let b = self.take(2);
        if b.len() == 2 {
            u16::from_le_bytes([b[0], b[1]])
        } else {
            0
        }
    }
    fn u32(&mut self) -> u32 {
        let b = self.take(4);
        if b.len() == 4 {
            u32::from_le_bytes([b[0], b[1], b[2], b[3]])
        } else {
            0
        }
    }
    fn str(&mut self) -> String {
        let n = self.u8() as usize;
        String::from_utf8_lossy(self.take(n)).into_owned()
    }
}

#[derive(Clone, Debug)]
struct Msg {
    reliable: bool,
    from: u8,
    to: u8,
    channel: u8,
    id: u16,
    data: Vec<u8>,
    sent_ms: i64,
    first_ms: i64,
}

impl Msg {
    fn wire_size(&self) -> usize {
        6 + if self.reliable { 2 } else { 0 } + self.data.len()
    }
}

#[derive(Clone, Default)]
struct Sent {
    seq: u16,
    used: bool,
    acked: bool,
    ms: i64,
    reliable: Vec<u16>,
}

struct Link {
    addr: SocketAddr,
    /// The connection id (a guest's own link: the host's, 0).
    id: Peer,
    name: String,
    /// Peers are numbered per link (`local`, `by_local`), `ids` of them at most.
    ids: u8,
    local: BTreeMap<Peer, u8>,
    by_local: BTreeMap<u8, Peer>,
    last_recv_ms: i64,
    last_send_ms: i64,
    next_seq: u16,
    remote_seq: u16,
    recv_bits: u32,
    received_any: bool,
    sent: Vec<Sent>,
    rtt_ms: i32,
    next_reliable: u16,
    reliable_out: VecDeque<Msg>,
    unreliable_out: Vec<Msg>,
    next_expected: u16,
    reliable_in: BTreeMap<u16, Msg>,
    /// Bytes sent on this link (its packets' sizes).
    bytes_out: u64,
}

impl Link {
    fn new(addr: SocketAddr, id: Peer, name: String, t: i64) -> Link {
        Link {
            addr,
            id,
            name,
            ids: MAX_PEERS as u8,
            local: BTreeMap::new(),
            by_local: BTreeMap::new(),
            last_recv_ms: t,
            last_send_ms: 0,
            next_seq: 1, // (from 1: see the ack below)
            remote_seq: 0,
            recv_bits: 0,
            received_any: false,
            sent: vec![Sent::default(); 256],
            rtt_ms: -1,
            next_reliable: 0,
            reliable_out: VecDeque::new(),
            unreliable_out: Vec::new(),
            next_expected: 0,
            reliable_in: BTreeMap::new(),
            bytes_out: 0,
        }
    }

    fn queue(&mut self, mut m: Msg) {
        if m.reliable {
            m.id = self.next_reliable;
            self.next_reliable = self.next_reliable.wrapping_add(1);
            self.reliable_out.push_back(m);
        } else {
            self.unreliable_out.push(m);
        }
    }

    fn on_ack(&mut self, seq: u16, t: i64) {
        let s = &mut self.sent[seq as usize % 256];
        if !s.used || s.seq != seq || s.acked {
            return;
        }
        s.acked = true;
        let sample = (t - s.ms) as i32;
        self.rtt_ms = if self.rtt_ms < 0 { sample } else { (self.rtt_ms * 7 + sample) / 8 };
        let ids = std::mem::take(&mut s.reliable);
        self.reliable_out.retain(|m| !ids.contains(&m.id));
    }

    /// A DATA packet's body: acks, then the messages in delivery order.
    fn on_data(&mut self, r: &mut Reader, t: i64) -> Vec<Msg> {
        let seq = r.u16();
        let ack = r.u16();
        let bits = r.u32();
        if !r.ok {
            return Vec::new();
        }
        self.last_recv_ms = t;
        self.on_ack(ack, t);
        for i in 0..32u16 {
            if bits & (1 << i) != 0 {
                self.on_ack(ack.wrapping_sub(1 + i), t);
            }
        }
        if !self.received_any {
            self.received_any = true;
            self.remote_seq = seq;
            self.recv_bits = 0;
        } else if seq_newer(seq, self.remote_seq) {
            let d = seq.wrapping_sub(self.remote_seq) as u32;
            self.recv_bits = if d >= 33 {
                0
            } else if d == 32 {
                1 << 31
            } else {
                (self.recv_bits << d) | (1 << (d - 1))
            };
            self.remote_seq = seq;
        } else {
            let d = self.remote_seq.wrapping_sub(seq) as u32;
            if d == 0 || d > 32 || self.recv_bits & (1 << (d - 1)) != 0 {
                return Vec::new(); // a duplicate, or too old to tell
            }
            self.recv_bits |= 1 << (d - 1);
        }
        let mut out = Vec::new();
        while r.ok && !r.p.is_empty() {
            let flags = r.u8();
            let reliable = flags & 1 != 0;
            let from = r.u8();
            let to = r.u8();
            let channel = r.u8();
            let id = if reliable { r.u16() } else { 0 };
            let len = r.u16() as usize;
            let data = r.take(len).to_vec();
            if !r.ok {
                break;
            }
            let m = Msg { reliable, from, to, channel, id, data, sent_ms: -1, first_ms: -1 };
            if !reliable {
                out.push(m);
            } else if id == self.next_expected {
                self.next_expected = self.next_expected.wrapping_add(1);
                out.push(m);
                while let Some(next) = self.reliable_in.remove(&self.next_expected) {
                    self.next_expected = self.next_expected.wrapping_add(1);
                    out.push(next);
                }
            } else if seq_newer(id, self.next_expected) {
                self.reliable_in.insert(id, m);
            }
        }
        out
    }

    fn flush(&mut self, sock: &impl Out, t: i64, force: bool) {
        let resend_ms = if self.rtt_ms < 0 { 200 } else { (self.rtt_ms as i64) * 3 / 2 + 20 }.max(50);
        let front = self.reliable_out.front().map(|m| m.id);
        let in_window = |m: &Msg| front.map_or(true, |f| m.id.wrapping_sub(f) < WINDOW);
        let due = self.reliable_out.iter().take_while(|m| in_window(m)).any(|m| m.sent_ms < 0 || t - m.sent_ms >= resend_ms);
        if !force && !due && self.unreliable_out.is_empty() && t - self.last_send_ms < KEEPALIVE_MS {
            return;
        }
        let mut rel = 0usize;
        let mut unrel = 0usize;
        let mut first = true;
        while first || rel < self.reliable_out.len() || unrel < self.unreliable_out.len() {
            first = false;
            let mut w = Writer::packet(DATA);
            let seq = self.next_seq;
            self.next_seq = self.next_seq.wrapping_add(1);
            w.u16(seq);
            // Before anything has come, acknowledge a number the other side hasn't used yet rather
            // than 0, which would falsely acknowledge its first packet (docs/wire-protocol.md,
            // gotcha 2).
            w.u16(if self.received_any { self.remote_seq } else { 0xFFFF });
            w.u32(if self.received_any { self.recv_bits } else { 0 });
            let mut carried = Vec::new();
            let put = |w: &mut Writer, m: &Msg| {
                w.u8(m.reliable as u8);
                w.u8(m.from);
                w.u8(m.to);
                w.u8(m.channel);
                if m.reliable {
                    w.u16(m.id);
                }
                w.u16(m.data.len() as u16);
                w.0.extend_from_slice(&m.data);
            };
            while rel < self.reliable_out.len() {
                let m = &self.reliable_out[rel];
                if !in_window(m) {
                    rel = self.reliable_out.len();
                    break;
                }
                if m.sent_ms >= 0 && t - m.sent_ms < resend_ms {
                    rel += 1;
                    continue;
                }
                if w.0.len() + m.wire_size() > MAX_PACKET {
                    break;
                }
                put(&mut w, m);
                let m = &mut self.reliable_out[rel];
                m.sent_ms = t;
                if m.first_ms < 0 {
                    m.first_ms = t;
                }
                carried.push(m.id);
                rel += 1;
            }
            while unrel < self.unreliable_out.len() {
                let m = &self.unreliable_out[unrel];
                if w.0.len() + m.wire_size() > MAX_PACKET {
                    break;
                }
                put(&mut w, m);
                unrel += 1;
            }
            let empty = carried.is_empty() && w.0.len() <= 13;
            self.sent[seq as usize % 256] = Sent { seq, used: true, acked: false, ms: t, reliable: carried };
            let _ = sock.send_to(&w.0, self.addr);
            self.bytes_out += w.0.len() as u64;
            self.last_send_ms = t;
            if empty && (rel < self.reliable_out.len() || unrel < self.unreliable_out.len()) {
                break;
            }
        }
        self.unreliable_out.clear();
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Event {
    /// A peer is in the session (host: a guest connected; guest: someone already there or new, or
    /// someone coming into view: `in_view`). `player`: their lasting id (0 unknown or a server
    /// peer).
    Joined { peer: Peer, name: String, player: u32, in_view: bool },
    /// Gone (a guest: or out of view: `why` "view").
    Left { peer: Peer, why: String },
    /// A message for us (to us, to everyone, or, on a host, to one of its virtual peers: `to`).
    /// On a host, peer ids inside `data` are still the sender's local ids (`Host::conn_id`).
    Message { peer: Peer, to: Peer, channel: u8, data: Vec<u8> },
    /// Host: a guest's message to another guest, relayed (seen, not for us): a server learns
    /// parties from these. As `Message`, `data` has the sender's local ids.
    Relayed { peer: Peer, to: Peer, channel: u8, data: Vec<u8> },
    /// Host: a guest's reliable message to a guest who has left (or left its view) since: dropped.
    Undelivered { peer: Peer, channel: u8, data: Vec<u8> },
    /// Guest: the session ended.
    Failed { why: String },
}

/// Whether the host takes a guest's CONNECT: Ok, or the reason it refuses.
/// The commit this build is made from (build.rs); "" without git.
pub const VERSION: &str = env!("IMOQ_VERSION");
/// What a game of another online build or protocol is told.
pub const VERSION_REFUSED: &str = "different game version: update the game (in a browser, reload the page)";

/// Games meet only those built from the same commit; a build without one (no git) isn't checked
/// (the online build turns away games from before the commit was sent).
pub fn version_meets(ours: &str, theirs: &str) -> bool {
    ours.is_empty() || theirs.is_empty() || ours == theirs
}

pub fn version_refusal(ours: &str, theirs: &str) -> String {
    let short = |v: &str| v.chars().take(7).collect::<String>();
    format!("different game version: the server runs {}, yours is {}. Update the game (in a browser, reload the page)", short(ours), short(theirs))
}

pub struct Hello<'a> {
    pub protocol: u16,
    pub build: u32,
    pub name: &'a str,
    pub content: &'a str,
    pub content_mods: &'a str,
}

pub struct HostConfig {
    pub name: String,
    pub build: u32,
    /// The commit guests must have been built from ("": any; `VERSION` by default)
    pub version: String,
    pub max_guests: usize,
    pub timeout_ms: i64,
    /// Whether guests' broadcasts and messages to other guests are relayed, as net.cpp does. The
    /// host still sees them all.
    pub relay: bool,
    /// A server-run session (ACCEPT flags bit 0): the host numbers peers per guest, keeps the
    /// board, sends kSaid/kTellTo and takes kMailTo (the mmo server).
    pub server_run: bool,
}

impl Default for HostConfig {
    fn default() -> Self {
        HostConfig { name: "Server".into(), build: 0, version: VERSION.into(), max_guests: 15, timeout_ms: 10_000, relay: true, server_run: true }
    }
}

/// A message a peer says to each guest that comes to see it (`Host::set_intro`).
#[derive(Clone, Debug, Default)]
pub struct Intro {
    pub channel: u8,
    pub data: Vec<u8>,
    /// Bytes naming peers, written per receiver (as `Host::send_from_naming`).
    pub ids: Vec<(usize, Peer)>,
}

impl Link {
    /// `who`'s id on this link (as the guest numbers peers), if it has one.
    fn local_of(&self, who: Peer) -> Option<u8> {
        if who == HOST {
            Some(0)
        } else if who == self.id {
            Some(1)
        } else {
            self.local.get(&who).copied()
        }
    }

    /// The peer a local id names on this link (BROADCAST for 0xFF).
    fn conn_of(&self, local: u8) -> Option<Peer> {
        match local {
            0 => Some(HOST),
            WIRE_ALL => Some(BROADCAST),
            1 => Some(self.id),
            _ => self.by_local.get(&local).copied(),
        }
    }

    fn wire_to(&self, to: Peer) -> u8 {
        if to == BROADCAST {
            WIRE_ALL
        } else {
            self.local_of(to).unwrap_or(WIRE_ALL)
        }
    }
}

pub struct Host {
    sock: ws::Wire,
    cfg: HostConfig,
    links: BTreeMap<Peer, Link>,
    clock: Instant,
    events: VecDeque<Event>,
    /// The host's virtual peers: ids it speaks for as if they were guests (one per field it owns).
    virtuals: BTreeMap<Peer, String>,
    /// Decides whether a guest's message is relayed to other guests (from, to, channel, payload);
    /// the host itself still gets what is addressed to it. Relays everything by default.
    pub relay_filter: Box<dyn FnMut(Peer, Peer, u8, &[u8]) -> bool>,
    /// Decides whether one guest gets a relayed message (from, them, channel, payload), once
    /// `relay_filter` let it on. Everyone does by default.
    pub reaches: Box<dyn Fn(Peer, Peer, u8, &[u8]) -> bool>,
    /// Decides a CONNECT beyond the protocol (build, content).
    pub check: Box<dyn FnMut(&Hello) -> Result<(), String>>,
    /// Where a relayed message's payload names peers (channel, payload → byte offsets): each such
    /// byte is rewritten from the sender's local ids into each receiver's (0xFF and 0xFE kept, a
    /// peer the receiver doesn't see becomes 0xFE). None by default.
    pub id_fields: Box<dyn Fn(u8, &[u8]) -> Vec<usize>>,
    /// Each guest's view, as the host set it (in order of priority); a guest without
    /// one sees everyone (as many as its local ids hold).
    views: BTreeMap<Peer, Vec<Peer>>,
    /// Lasting player ids (SYS_JOIN): a stand-in (0x8000_0000 and up) from the
    /// moment a guest is let in, until `set_player`.
    players: BTreeMap<Peer, u32>,
    next_stand_in: u32,
    /// What a peer says to each guest it comes into view of, right after its SYS_JOIN
    /// (channel, payload, bytes naming peers as `send_from_naming`).
    intros: BTreeMap<Peer, Vec<Intro>>,
    /// Which unreliable messages may be thinned (channel, payload): a guest's presence.
    pub thinnable: Box<dyn Fn(u8, &[u8]) -> bool>,
    /// Guests see only who `set_view` gives them (none until then); otherwise a guest without a
    /// view sees everyone.
    pub views_set_only: bool,
    /// Pacing: (receiver, sender) → every how many thinnable messages one is passed on, and a
    /// count.
    pace: BTreeMap<(Peer, Peer), (u8, u8)>,
    /// Peers that joined the session since the views were last brought up to date (their
    /// SYS_JOINs are arrivals, not "came into view").
    fresh: BTreeSet<Peer>,
    views_dirty: bool,
    /// Bytes received, and sent on links since closed (`traffic`).
    bytes_in: u64,
    bytes_out_gone: u64,
    lobby: Option<Lobby>,
    sharing: share::Sharing,
}

impl Host {
    pub fn bind(addr: impl ToSocketAddrs, cfg: HostConfig) -> io::Result<Host> {
        let sock = UdpSocket::bind(addr)?;
        sock.set_nonblocking(true)?;
        let build = cfg.build;
        Ok(Host {
            sock: ws::Wire::new(sock),
            cfg,
            links: BTreeMap::new(),
            clock: Instant::now(),
            events: VecDeque::new(),
            virtuals: BTreeMap::new(),
            relay_filter: Box::new(|_, _, _, _| true),
            reaches: Box::new(|_, _, _, _| true),
            check: Box::new(move |h: &Hello| if h.build == build { Ok(()) } else { Err("different game version".into()) }),
            id_fields: Box::new(|_, _| Vec::new()),
            views: BTreeMap::new(),
            players: BTreeMap::new(),
            next_stand_in: 0,
            intros: BTreeMap::new(),
            thinnable: Box::new(|_, _| false),
            views_set_only: false,
            pace: BTreeMap::new(),
            fresh: BTreeSet::new(),
            views_dirty: false,
            bytes_in: 0,
            bytes_out_gone: 0,
            lobby: None,
            sharing: share::Sharing::new(None, [0; 16]),
        })
    }

    /// The mods players without them can ask for (None: a host with none to send says so);
    /// `secret`: random.
    pub fn set_share(&mut self, share: Option<share::Share>, secret: [u8; 16]) {
        self.sharing = share::Sharing::new(share, secret);
    }

    /// Bytes of mods sent, and players who came to the end, since last asked.
    pub fn take_shared(&mut self) -> (u64, u32) {
        self.sharing.take()
    }

    pub fn local_addr(&self) -> io::Result<SocketAddr> {
        self.sock.udp.local_addr()
    }

    /// Lists the session on a lobby server (`ADDR` or `ADDR:PORT`, UDP 47268 by default): it is
    /// registered every 2 s from the session's own socket, and unregistered on `close`.
    pub fn set_lobby(&mut self, lobby: &str, listing: Listing) -> io::Result<SocketAddr> {
        let with_port = if lobby.contains(':') { lobby.to_string() } else { format!("{lobby}:{LOBBY_PORT}") };
        let addr = with_port
            .to_socket_addrs()?
            .find(|a| a.is_ipv4())
            .ok_or_else(|| io::Error::new(io::ErrorKind::NotFound, format!("no IPv4 address for the lobby '{lobby}'")))?;
        // our LAN address, for players behind the same router (the lobby gives them it)
        let lan_ip = UdpSocket::bind("0.0.0.0:0")
            .and_then(|u| u.connect(addr).and_then(|_| u.local_addr()))
            .ok()
            .and_then(|a| if let SocketAddr::V4(v) = a { Some(u32::from(*v.ip())) } else { None })
            .unwrap_or(0);
        self.lobby = Some(Lobby { addr, listing, lan_ip, last_ms: i64::MIN / 2, id: None });
        Ok(addr)
    }

    /// The lobby listing's id, once the lobby has answered.
    pub fn lobby_id(&self) -> Option<u32> {
        self.lobby.as_ref().and_then(|l| l.id)
    }

    fn lobby_tick(&mut self, t: i64) {
        let players = self.links.len();
        let (max, port) = (self.cfg.max_guests, self.sock.udp.local_addr().map(|a| a.port()).unwrap_or(0));
        let Some(l) = self.lobby.as_mut() else { return };
        if t - l.last_ms < LOBBY_REGISTER_MS {
            return;
        }
        l.last_ms = t;
        let mut w = Writer(Vec::new());
        w.u32(LOBBY_MAGIC);
        w.u8(LOBBY_REGISTER);
        w.u16(LOBBY_PROTOCOL);
        w.u32(self.cfg.build);
        w.str(&l.listing.name);
        // (a dedicated server isn't a player)
        w.u16(players.min(u16::MAX as usize) as u16);
        w.u16(max.min(u16::MAX as usize) as u16);
        w.u32(l.lan_ip);
        w.u16(port);
        w.u32(l.listing.content);
        w.str(&l.listing.mods.chars().take(LOBBY_MODS_MAX).collect::<String>());
        w.str(&l.listing.ws);
        w.u8(if l.listing.hosted { 0 } else { LOBBY_FLAG_SERVER }); // (this Host is imoq_mmo's: a dedicated server)
        let _ = self.sock.udp.send_to(&w.0, l.addr);
    }

    fn on_lobby(&mut self, r: &mut Reader) {
        match r.u8() {
            LOBBY_REGISTERED => {
                let id = r.u32();
                if let (true, Some(l)) = (r.ok, self.lobby.as_mut()) {
                    l.id = Some(id);
                }
            }
            LOBBY_PUNCH => {
                let ip = r.u32();
                let port = r.u16();
                let to = SocketAddr::from((std::net::Ipv4Addr::from(ip), port));
                if r.ok && !self.links.values().any(|l| l.addr == to) {
                    let w = Writer::packet(PUNCH);
                    for _ in 0..2 {
                        let _ = self.sock.udp.send_to(&w.0, to);
                    }
                }
            }
            _ => {}
        }
    }

    /// Also takes WebSocket clients (the browser build) on `addr` (TCP; normally the same port
    /// number as the UDP one): `GET /imoq` upgrades, one datagram per binary message.
    pub fn listen_websocket(&mut self, addr: &str) -> io::Result<SocketAddr> {
        self.sock.listen(addr)
    }

    /// For a WebSocket guest, where it came from (its TCP peer, or a proxy's X-Forwarded-For):
    /// for logs; a guest is its connection, never its IP.
    pub fn websocket_origin(&self, peer: Peer) -> Option<String> {
        let l = self.links.get(&peer)?;
        if ws::is_websocket(&l.addr) {
            self.sock.origin(&l.addr)
        } else {
            None
        }
    }

    /// A UDP guest's address (None for a WebSocket guest: a proxy's, or what it claims).
    pub fn address(&self, peer: Peer) -> Option<std::net::IpAddr> {
        self.links.get(&peer).map(|l| l.addr).filter(|a| !ws::is_websocket(a)).map(|a| a.ip())
    }

    fn now(&self) -> i64 {
        self.clock.elapsed().as_millis() as i64
    }

    pub fn peers(&self) -> Vec<(Peer, String)> {
        self.links.values().map(|l| (l.id, l.name.clone())).collect()
    }

    pub fn rtt_ms(&self, peer: Peer) -> Option<i32> {
        self.links.get(&peer).map(|l| l.rtt_ms)
    }

    /// How many peers a guest can be given besides the host and itself (CONNECT's ids, less 2).
    pub fn slots(&self, peer: Peer) -> usize {
        self.links.get(&peer).map_or(0, |l| (l.ids as usize).saturating_sub(2).min(0xFE - 2))
    }

    /// The protocol a guest speaks (4: the one there is).
    pub fn protocol(&self, peer: Peer) -> Option<u16> {
        self.links.get(&peer).map(|_| PROTOCOL)
    }

    /// `who`'s id as `receiver` numbers peers, for writing a payload that names `who` (None: the
    /// receiver doesn't see them; write 0xFE).
    pub fn local_id(&self, receiver: Peer, who: Peer) -> Option<u8> {
        let l = self.links.get(&receiver)?;
        if who != HOST && !self.links.contains_key(&who) && !self.virtuals.contains_key(&who) {
            return None;
        }
        l.local_of(who)
    }

    /// The peer `sender` means by its local id `local` (in a payload it sent), if any.
    pub fn conn_id(&self, sender: Peer, local: u8) -> Option<Peer> {
        let c = self.links.get(&sender)?.conn_of(local)?;
        (c == HOST || c == BROADCAST || self.links.contains_key(&c) || self.virtuals.contains_key(&c)).then_some(c)
    }

    /// Sets who `peer` sees (the peers it is given local ids for, in order of priority; the host
    /// and its own id aren't listed).
    pub fn set_view(&mut self, peer: Peer, view: Vec<Peer>) {
        if self.views.get(&peer) != Some(&view) {
            self.views.insert(peer, view);
            self.views_dirty = true;
        }
    }

    /// A guest's lasting player id (its stand-in until `set_player`).
    pub fn player(&self, peer: Peer) -> u32 {
        self.players.get(&peer).copied().unwrap_or(0)
    }

    /// A guest's lasting player id, told to guests as they come to see them.
    pub fn set_player(&mut self, peer: Peer, player: u32) {
        self.players.insert(peer, player);
    }

    /// What `peer` says to each guest that comes to see it, right after its SYS_JOIN
    /// (e.g. its latest kInfo), in place of what was set before.
    pub fn set_intro(&mut self, peer: Peer, msgs: Vec<Intro>) {
        self.intros.insert(peer, msgs);
    }

    /// `receiver` gets one in `every` of `sender`'s thinnable messages (1: all of them).
    pub fn set_pace(&mut self, receiver: Peer, sender: Peer, every: u8) {
        if every <= 1 {
            self.pace.remove(&(receiver, sender));
        } else {
            self.pace.entry((receiver, sender)).or_insert((every, 0)).0 = every;
        }
    }

    fn system_to(l: &mut Link, what: u8, id: u8, name: &str, extra: Option<(u32, u8)>) {
        let mut w = Writer::default();
        w.u8(what);
        w.u8(id);
        w.str(name);
        if what == SYS_JOIN {
            let (player, flags) = extra.unwrap_or((0, 0));
            w.u32(player);
            w.u8(flags);
        }
        let to = l.local_of(l.id).unwrap_or(0);
        l.queue(Msg { reliable: true, from: 0, to, channel: SYSTEM_CHANNEL, id: 0, data: w.0, sent_ms: -1, first_ms: -1 });
    }

    /// Bytes received and sent since the host started (every packet, the protocol's own too).
    pub fn traffic(&self) -> (u64, u64) {
        (self.bytes_in, self.bytes_out_gone + self.links.values().map(|l| l.bytes_out).sum::<u64>())
    }

    /// Sends a guest away: it's told (DISCONNECT, a few times: UDP), and everyone sees it leave
    /// with `why` (an `Event::Left` too). False when there's no such guest.
    pub fn kick(&mut self, id: Peer, why: &str) -> bool {
        let Some(l) = self.links.get(&id) else { return false };
        let w = Writer::packet(DISCONNECT);
        for _ in 0..3 {
            let _ = self.sock.send_to(&w.0, l.addr);
        }
        self.drop_guest(id, why);
        true
    }

    /// Tells every guest that sees `id` that it's gone (and forgets it).
    fn forget(&mut self, id: Peer, why: &str) {
        for o in self.links.values_mut() {
            if let Some(local) = o.local.remove(&id) {
                o.by_local.remove(&local);
                Self::system_to(o, SYS_LEAVE, local, why, None);
            }
        }
        self.views_dirty = true;
    }

    fn drop_guest(&mut self, id: Peer, why: &str) {
        let Some(l) = self.links.remove(&id) else { return };
        self.bytes_out_gone += l.bytes_out;
        self.views.remove(&id);
        self.players.remove(&id);
        self.intros.remove(&id);
        self.fresh.remove(&id);
        self.pace.retain(|&(r, s), _| r != id && s != id);
        self.forget(id, why);
        self.events.push_back(Event::Left { peer: id, why: why.into() });
    }

    /// Brings guests' local ids up to date with their views: those leaving a view are
    /// told SYS_LEAVE "view", those coming into it SYS_JOIN (then their intro).
    fn refresh_views(&mut self) {
        if !self.views_dirty {
            return;
        }
        self.views_dirty = false;
        // (a guest whose view hasn't been set: everyone, unless the views are the server's to pick)
        let everyone: Vec<Peer> = if self.views_set_only { Vec::new() } else { self.links.keys().chain(self.virtuals.keys()).copied().collect() };
        let ids: Vec<Peer> = self.links.keys().copied().collect();
        for id in ids {
            let want: Vec<Peer> = self
                .views
                .get(&id)
                .unwrap_or(&everyone)
                .iter()
                .copied()
                .filter(|&p| p != id && p != HOST && (self.links.contains_key(&p) || self.virtuals.contains_key(&p)))
                .collect();
            let l = self.links.get_mut(&id).unwrap();
            let slots = (l.ids as usize).saturating_sub(2).min(0xFE - 2);
            let keep: BTreeSet<Peer> = want.iter().copied().take(slots).collect();
            let gone: Vec<(Peer, u8)> = l.local.iter().filter(|(p, _)| !keep.contains(p)).map(|(&p, &x)| (p, x)).collect();
            for (p, x) in gone {
                l.local.remove(&p);
                l.by_local.remove(&x);
                Self::system_to(l, SYS_LEAVE, x, "view", None);
            }
            for p in want.into_iter().take(slots) {
                let name = self.links_name(p);
                let l = self.links.get_mut(&id).unwrap();
                if l.local.contains_key(&p) {
                    continue;
                }
                let Some(x) = (2..l.ids.min(0xFE)).find(|x| !l.by_local.contains_key(x)) else { break };
                l.local.insert(p, x);
                l.by_local.insert(x, p);
                let player = self.players.get(&p).copied().unwrap_or(0);
                let flags = if self.fresh.contains(&p) { 0 } else { 1 };
                let l = self.links.get_mut(&id).unwrap();
                Self::system_to(l, SYS_JOIN, x, &name, Some((player, flags)));
                let intros = self.intros.get(&p).cloned().unwrap_or_default();
                for i in intros {
                    let mut d = i.data;
                    for (at, who) in i.ids {
                        let known = who == HOST || self.links.contains_key(&who) || self.virtuals.contains_key(&who);
                        if let Some(b) = d.get_mut(at) {
                            *b = if known { self.links[&id].local_of(who).unwrap_or(OUT_OF_VIEW) } else { OUT_OF_VIEW };
                        }
                    }
                    let l = self.links.get_mut(&id).unwrap();
                    l.queue(Msg { reliable: true, from: x, to: 1, channel: i.channel, id: 0, data: d, sent_ms: -1, first_ms: -1 });
                }
            }
        }
        self.fresh.clear();
    }

    fn links_name(&self, p: Peer) -> String {
        self.links.get(&p).map(|l| l.name.clone()).or_else(|| self.virtuals.get(&p).cloned()).unwrap_or_default()
    }

    /// Sends a message: to one guest or BROADCAST (every guest).
    pub fn send(&mut self, to: Peer, channel: u8, data: &[u8], reliable: bool) -> bool {
        self.send_from(HOST, to, channel, data, reliable)
    }

    /// Sends a message as `from`: the host or one of its virtual peers (only guests that see it
    /// get it).
    /// (`from` may be a guest: the server speaking for it, to those who see it.)
    pub fn send_from(&mut self, from: Peer, to: Peer, channel: u8, data: &[u8], reliable: bool) -> bool {
        self.send_from_naming(from, to, channel, data, reliable, &[])
    }

    /// As `send_from`, with the bytes at these offsets naming peers: each is written, per
    /// receiver, as that peer's id there (OUT_OF_VIEW when the receiver doesn't see them).
    pub fn send_from_naming(&mut self, from: Peer, to: Peer, channel: u8, data: &[u8], reliable: bool, ids: &[(usize, Peer)]) -> bool {
        if data.len() > MAX_MESSAGE || (from != HOST && !self.virtuals.contains_key(&from) && !self.links.contains_key(&from)) || ids.iter().any(|&(i, _)| i >= data.len()) {
            return false;
        }
        self.refresh_views();
        let known: Vec<bool> = ids.iter().map(|&(_, p)| p == HOST || self.links.contains_key(&p) || self.virtuals.contains_key(&p)).collect();
        for l in self.links.values_mut() {
            if (to == BROADCAST || l.id == to) && l.id != from {
                let Some(f) = l.local_of(from) else { continue };
                let wire_to = l.wire_to(to);
                let mut d = data.to_vec();
                for (&(i, p), &k) in ids.iter().zip(&known) {
                    d[i] = if k { l.local_of(p).unwrap_or(OUT_OF_VIEW) } else { OUT_OF_VIEW };
                }
                l.queue(Msg { reliable, from: f, to: wire_to, channel, id: 0, data: d, sent_ms: -1, first_ms: -1 });
            }
        }
        true
    }

    /// A virtual peer (id VIRTUAL_FIRST..+VIRTUAL_COUNT): guests, now and later, see it join (as
    /// their views allow); messages guests address to it come to the host as `Event::Message {
    /// to: id, .. }`.
    pub fn add_virtual(&mut self, id: Peer, name: &str) -> bool {
        if !(VIRTUAL_FIRST..VIRTUAL_FIRST + VIRTUAL_COUNT).contains(&id) || self.virtuals.contains_key(&id) {
            return false;
        }
        self.virtuals.insert(id, name.into());
        self.fresh.insert(id);
        self.views_dirty = true;
        self.refresh_views();
        true
    }

    pub fn remove_virtual(&mut self, id: Peer) {
        if self.virtuals.remove(&id).is_some() {
            self.intros.remove(&id);
            self.forget(id, "left");
        }
    }

    /// A free virtual peer id, if any.
    pub fn free_virtual(&self) -> Option<Peer> {
        (VIRTUAL_FIRST..VIRTUAL_FIRST + VIRTUAL_COUNT).find(|id| !self.virtuals.contains_key(id))
    }

    /// Reads every packet waiting, relays guests' messages, times out silent guests, and sends
    /// what is due. Call often (net.cpp ticks every 16 ms).
    pub fn poll(&mut self) -> Vec<Event> {
        let t = self.now();
        let mut buf = [0u8; 2048];
        loop {
            match self.sock.recv_from(&mut buf) {
                Ok((n, from)) => {
                    self.bytes_in += n as u64;
                    self.on_packet(from, &buf[..n].to_vec(), t)
                }
                Err(e) if e.kind() == io::ErrorKind::WouldBlock => break,
                Err(e) if e.kind() == io::ErrorKind::ConnectionReset => continue, // (Windows: an ICMP for an earlier send)
                Err(_) => break,
            }
        }
        for (a, why) in self.sock.take_closed() {
            if let Some(id) = self.links.values().find(|l| l.addr == a).map(|l| l.id) {
                self.drop_guest(id, "left"); // (its WebSocket closed)
                if let (Some(Event::Left { why: w, .. }), false) = (self.events.back_mut(), why.is_empty()) {
                    *w = format!("left: {why}"); // (the server's log: why the WebSocket closed; the others see "left")
                }
            }
        }
        self.lobby_tick(t);
        self.refresh_views();
        let timeout = self.cfg.timeout_ms;
        let mut dead = Vec::new();
        for l in self.links.values_mut() {
            if t - l.last_recv_ms > timeout {
                dead.push((l.id, "timed out"));
            } else if l.reliable_out.front().is_some_and(|m| m.first_ms >= 0 && t - m.first_ms > timeout) {
                dead.push((l.id, "stopped answering"));
            } else {
                l.flush(&self.sock, t, false);
            }
        }
        for (id, why) in dead {
            self.drop_guest(id, why);
        }
        self.events.drain(..).collect()
    }

    fn on_packet(&mut self, from: SocketAddr, p: &[u8], t: i64) {
        let mut r = Reader::new(p);
        let magic = r.u32();
        if magic == LOBBY_MAGIC && self.lobby.as_ref().is_some_and(|l| l.addr == from) {
            return self.on_lobby(&mut r);
        }
        if magic != MAGIC {
            return;
        }
        let ty = r.u8();
        let have = self.links.values().find(|l| l.addr == from).map(|l| l.id);
        match (ty, have) {
            (CONNECT, Some(id)) => {
                let w = self.accept(&self.links[&id]); // (our ACCEPT was lost)
                let _ = self.sock.send_to(&w.0, from);
            }
            (CONNECT, None) => {
                // protocol u16, build u32, name, content, mods, version, ids u8
                let protocol = r.u16();
                let build = r.u32();
                let name = r.str();
                let (content, mods, version, ids) = (r.str(), r.str(), r.str(), r.u8());
                if protocol == PROTOCOL && !r.ok {
                    return;
                }
                let hello = Hello { protocol, build, name: &name, content: &content, content_mods: &mods };
                let mut verdict = if protocol != PROTOCOL || !r.ok {
                    Err(VERSION_REFUSED.to_string())
                } else if !version_meets(&self.cfg.version, &version) {
                    Err(version_refusal(&self.cfg.version, &version))
                } else {
                    (self.check)(&hello)
                };
                if verdict.is_ok() && ids < 3 {
                    verdict = Err("the game holds too few players".into());
                }
                let free = (1..VIRTUAL_FIRST).find(|i| !self.links.contains_key(i));
                if verdict.is_ok() && (free.is_none() || self.links.len() >= self.cfg.max_guests) {
                    verdict = Err("the session is full".into());
                }
                let id = match (verdict, free) {
                    (Ok(()), Some(id)) => id,
                    (Err(why), _) => return self.reject(from, &why),
                    (Ok(()), None) => return self.reject(from, "the session is full"),
                };
                let mut nl = Link::new(from, id, name.clone(), t);
                nl.ids = ids;
                let w = self.accept(&nl);
                let _ = self.sock.send_to(&w.0, from);
                Self::system_to(&mut nl, SYS_JOIN, 0, &self.cfg.name, Some((0, 0)));
                self.links.insert(id, nl);
                self.players.insert(id, 0x8000_0000 | (self.next_stand_in & 0x7FFF_FFFF));
                self.next_stand_in = self.next_stand_in.wrapping_add(1);
                self.fresh.insert(id);
                self.views_dirty = true;
                self.events.push_back(Event::Joined { peer: id, name, player: 0, in_view: false });
            }
            (DATA, Some(id)) => {
                let msgs = self.links.get_mut(&id).unwrap().on_data(&mut r, t);
                self.refresh_views();
                for m in msgs {
                    self.route(id, m);
                }
            }
            (DISCONNECT, Some(id)) => self.drop_guest(id, "left"),
            (share::ASK, _) => {
                for w in self.sharing.on_ask(from, &mut r, p.len(), t) {
                    let _ = self.sock.send_to(&w, from);
                }
            }
            _ => {}
        }
    }

    /// ACCEPT: id u8 (1: it numbers its peers itself), protocol u16, flags u8 (bit 0 a
    /// server-run session).
    fn accept(&self, _l: &Link) -> Writer {
        let mut w = Writer::packet(ACCEPT);
        w.u8(1);
        w.u16(PROTOCOL);
        w.u8(self.cfg.server_run as u8);
        w
    }

    fn reject(&mut self, to: SocketAddr, why: &str) {
        let mut w = Writer::packet(REJECT);
        w.str(why);
        let _ = self.sock.send_to(&w.0, to);
    }

    /// A payload as `rl` numbers peers (from `sl`'s numbering), at `fields`.
    fn rewrite(data: &[u8], fields: &[usize], sl: &Link, rl: &Link, exists: impl Fn(Peer) -> bool) -> Vec<u8> {
        let mut d = data.to_vec();
        for &i in fields {
            let Some(v) = d.get(i).copied() else { continue };
            if v == WIRE_ALL || v == OUT_OF_VIEW {
                continue;
            }
            d[i] = sl.conn_of(v).filter(|&c| exists(c)).and_then(|c| rl.local_of(c)).unwrap_or(OUT_OF_VIEW);
        }
        d
    }

    fn route(&mut self, from: Peer, m: Msg) {
        if m.channel == SYSTEM_CHANNEL {
            return;
        }
        let Some(sl) = self.links.get(&from) else { return };
        let exists = |c: Peer| c == HOST || self.links.contains_key(&c) || self.virtuals.contains_key(&c);
        let Some(to) = sl.conn_of(m.to).filter(|&c| c == BROADCAST || exists(c)) else {
            if m.reliable {
                self.events.push_back(Event::Undelivered { peer: from, channel: m.channel, data: m.data });
            }
            return; // (someone gone)
        };
        if self.virtuals.contains_key(&to) {
            self.events.push_back(Event::Message { peer: from, to, channel: m.channel, data: m.data });
            return;
        }
        if self.cfg.relay && to != HOST && (self.relay_filter)(from, to, m.channel, &m.data) {
            let fields = (self.id_fields)(m.channel, &m.data);
            let thin = !m.reliable && !self.pace.is_empty() && (self.thinnable)(m.channel, &m.data);
            let mut out = Vec::new();
            for o in self.links.values() {
                if o.id == from || !(to == BROADCAST || o.id == to) {
                    continue;
                }
                let Some(f) = o.local_of(from) else { continue }; // (they don't see the sender)
                if !(self.reaches)(from, o.id, m.channel, &m.data) {
                    continue;
                }
                if thin {
                    if let Some((every, n)) = self.pace.get_mut(&(o.id, from)) {
                        *n = n.wrapping_add(1);
                        if *n % *every != 0 {
                            continue;
                        }
                    }
                }
                let data = if fields.is_empty() { m.data.clone() } else { Self::rewrite(&m.data, &fields, sl, o, exists) };
                out.push((o.id, Msg { reliable: m.reliable, from: f, to: o.wire_to(to), channel: m.channel, id: 0, data, sent_ms: -1, first_ms: -1 }));
            }
            for (id, msg) in out {
                self.links.get_mut(&id).unwrap().queue(msg);
            }
            if to != BROADCAST && (self.reaches)(from, to, m.channel, &m.data) {
                self.events.push_back(Event::Relayed { peer: from, to, channel: m.channel, data: m.data.clone() });
            }
        }
        if to == HOST || to == BROADCAST {
            self.events.push_back(Event::Message { peer: from, to, channel: m.channel, data: m.data });
        }
    }

    /// Says goodbye to everyone (a few times: UDP).
    pub fn close(&mut self) {
        let w = Writer::packet(DISCONNECT);
        for _ in 0..3 {
            for l in self.links.values() {
                let _ = self.sock.send_to(&w.0, l.addr);
            }
        }
        self.sock.close_all();
        if let Some(l) = self.lobby.take() {
            let mut w = Writer(Vec::new());
            w.u32(LOBBY_MAGIC);
            w.u8(LOBBY_UNREGISTER);
            let _ = self.sock.udp.send_to(&w.0, l.addr);
        }
        self.links.clear();
    }
}

/// The guest side, for tests and bots: connects to a host and exchanges messages.
pub struct Guest {
    sock: UdpSocket,
    link: Link,
    connected: bool,
    failed: bool,
    /// Our own id (as the host numbers peers for us: 1 from the mmo server).
    pub id: Peer,
    /// The protocol the host answered with, once connected.
    pub protocol: u16,
    /// ACCEPT's flags bit 0: a server-run session.
    pub server_run: bool,
    name: String,
    build: u32,
    content: String,
    /// How many peers we can number (CONNECT's `ids`).
    offer_ids: u8,
    clock: Instant,
    last_connect_ms: i64,
    events: VecDeque<Event>,
}

impl Guest {
    pub fn connect(host: SocketAddr, name: &str, build: u32, content: &str) -> io::Result<Guest> {
        Self::connect_offering(host, name, build, content, MAX_PEERS as u8)
    }

    /// As `connect`, holding `ids` peers' ids.
    pub fn connect_offering(host: SocketAddr, name: &str, build: u32, content: &str, ids: u8) -> io::Result<Guest> {
        let sock = UdpSocket::bind(if host.is_ipv4() { "0.0.0.0:0" } else { "[::]:0" })?;
        sock.set_nonblocking(true)?;
        Ok(Guest {
            sock,
            link: Link::new(host, HOST, String::new(), 0),
            connected: false,
            failed: false,
            id: 0,
            protocol: 0,
            server_run: false,
            name: name.into(),
            build,
            content: content.into(),
            offer_ids: ids,
            clock: Instant::now(),
            last_connect_ms: -CONNECT_RETRY_MS,
            events: VecDeque::new(),
        })
    }

    pub fn connected(&self) -> bool {
        self.connected
    }

    /// Sends to a peer by its id here (or BROADCAST).
    pub fn send(&mut self, to: Peer, channel: u8, data: &[u8], reliable: bool) -> bool {
        if data.len() > MAX_MESSAGE || !self.connected {
            return false;
        }
        let id = self.id as u8;
        let to = if to == BROADCAST { WIRE_ALL } else { to as u8 };
        self.link.queue(Msg { reliable, from: id, to, channel, id: 0, data: data.to_vec(), sent_ms: -1, first_ms: -1 });
        true
    }

    pub fn poll(&mut self) -> Vec<Event> {
        let t = self.clock.elapsed().as_millis() as i64;
        if self.failed {
            return self.events.drain(..).collect();
        }
        if !self.connected && t - self.last_connect_ms >= CONNECT_RETRY_MS {
            self.last_connect_ms = t;
            let mut w = Writer::packet(CONNECT);
            w.u16(PROTOCOL);
            w.u32(self.build);
            w.str(&self.name);
            w.str(&self.content);
            w.str("");
            w.str(VERSION);
            w.u8(self.offer_ids);
            let _ = self.sock.send_to(&w.0, self.link.addr);
        }
        let mut buf = [0u8; 2048];
        loop {
            match self.sock.recv_from(&mut buf) {
                Ok((n, from)) if from == self.link.addr => {
                    let mut r = Reader::new(&buf[..n]);
                    if r.u32() != MAGIC {
                        continue;
                    }
                    match r.u8() {
                        ACCEPT if !self.connected => {
                            self.id = r.u8() as Peer;
                            self.protocol = r.u16();
                            self.server_run = r.u8() & 1 != 0;
                            self.connected = true;
                            self.link.last_recv_ms = t;
                        }
                        REJECT => {
                            self.failed = true;
                            self.events.push_back(Event::Failed { why: format!("the host refused: {}", r.str()) });
                        }
                        DATA if self.connected => {
                            for m in self.link.on_data(&mut r, t) {
                                if m.channel == SYSTEM_CHANNEL {
                                    let mut s = Reader::new(&m.data);
                                    let what = s.u8();
                                    let peer = s.u8();
                                    let text = s.str();
                                    let peer = peer as Peer;
                                    if s.ok && peer != self.id {
                                        self.events.push_back(if what == SYS_JOIN {
                                            let player = s.u32();
                                            let flags = s.u8();
                                            let (player, in_view) = if s.ok { (player, flags & 1 != 0) } else { (0, false) };
                                            Event::Joined { peer, name: text, player, in_view }
                                        } else {
                                            Event::Left { peer, why: text }
                                        });
                                    }
                                } else {
                                    let to = if m.to == WIRE_ALL { BROADCAST } else { m.to as Peer };
                                    self.events.push_back(Event::Message { peer: m.from as Peer, to, channel: m.channel, data: m.data });
                                }
                            }
                        }
                        DISCONNECT if self.connected => {
                            self.failed = true;
                            self.events.push_back(Event::Failed { why: "the host left".into() });
                        }
                        _ => {}
                    }
                }
                Ok(_) => {}
                Err(e) if e.kind() == io::ErrorKind::WouldBlock => break,
                Err(e) if e.kind() == io::ErrorKind::ConnectionReset => continue,
                Err(_) => break,
            }
        }
        if self.connected {
            self.link.flush(&self.sock, t, false);
        }
        self.events.drain(..).collect()
    }
}


#[cfg(test)]
mod tests;
