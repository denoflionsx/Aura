//! WebSocket clients (the browser build: browsers can't send UDP). A TCP listener, normally on the
//! game's port number, takes `GET /imoq` upgrades (RFC 6455). Each binary message carries exactly
//! one datagram's bytes, both ways, in the same packet format as UDP: the host's links, sequencing
//! and resends run unchanged over it (redundant on TCP, and harmless). Each connection stands in
//! for a UDP address: one from the discard prefix 100::/64 (RFC 6666), never a real one, so
//! nothing keys a player by IP (behind a proxy every browser shares the proxy's). No TLS here: a
//! page served over https opens only wss://, so a hosted server sits behind a reverse proxy that
//! does TLS (docs/mmo-server.md: WebSocket clients).

use std::cell::RefCell;
use std::collections::VecDeque;
use std::io::{self, Read, Write};
use std::net::{Ipv6Addr, SocketAddr, SocketAddrV6, TcpListener, TcpStream, UdpSocket};
use std::time::Instant;

/// The path the upgrade must ask for (a query string after it is allowed).
pub const PATH: &str = "/imoq";
/// Connections at once (handshaking or open).
const MAX_CONNS: usize = 64;
/// A handshake not done in this long is dropped.
const HANDSHAKE_MS: u128 = 10_000;
/// The largest message taken (a datagram is at most a couple of kilobytes).
const MAX_MESSAGE: usize = 64 * 1024;
/// Bytes queued to a connection that isn't reading before it is dropped.
const MAX_BACKLOG: usize = 1 << 20;
const GUID: &str = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

/// Whether an address is a WebSocket connection's stand-in.
pub fn is_websocket(a: &SocketAddr) -> bool {
    matches!(a, SocketAddr::V6(v) if v.ip().segments()[..4] == [0x100, 0, 0, 0])
}

struct Conn {
    stream: TcpStream,
    addr: SocketAddr,
    /// Where it came from: the TCP peer, or a proxy's X-Forwarded-For (for logs only).
    origin: String,
    open: bool,
    since: Instant,
    inbuf: Vec<u8>,
    out: Vec<u8>,
    /// A fragmented message so far (continuation frames).
    partial: Vec<u8>,
    dead: bool,
    /// Why it closed (for the log): the first reason found.
    why: String,
    /// The path its upgrade must ask for (the wire's).
    path: &'static str,
    /// A program's connection (`Programs`), not a player's.
    program: Option<Program>,
    /// Whether it has sent a message.
    spoke: bool,
}

/// What a program's connection must be.
#[derive(Clone, Copy)]
struct Program {
    /// It must ask for this machine by a name or address of its own.
    local: bool,
}

struct State {
    listener: Option<TcpListener>,
    path: &'static str,
    program: Option<Program>,
    most: usize,
    conns: Vec<Conn>,
    next: u64,
    inbox: VecDeque<(Vec<u8>, SocketAddr)>,
    closed: Vec<(SocketAddr, String)>,
}

/// The host's packets' way out and in: its UDP socket, and WebSocket clients once listening.
pub struct Wire {
    pub udp: UdpSocket,
    st: RefCell<State>,
}

impl Wire {
    pub fn new(udp: UdpSocket) -> Wire {
        Wire { udp, st: RefCell::new(State { listener: None, path: PATH, program: None, most: MAX_CONNS, conns: Vec::new(), next: 1, inbox: VecDeque::new(), closed: Vec::new() }) }
    }

    /// The path upgrades must ask for (`/imoq` unless set; the lobby's is `/lobby`).
    pub fn set_path(&self, path: &'static str) {
        self.st.borrow_mut().path = path;
    }

    /// Takes WebSocket clients on `addr` (TCP).
    pub fn listen(&self, addr: &str) -> io::Result<SocketAddr> {
        let l = TcpListener::bind(addr)?;
        l.set_nonblocking(true)?;
        let at = l.local_addr()?;
        self.st.borrow_mut().listener = Some(l);
        Ok(at)
    }

    pub fn send_to(&self, buf: &[u8], to: SocketAddr) -> io::Result<usize> {
        if !is_websocket(&to) {
            return self.udp.send_to(buf, to);
        }
        let mut st = self.st.borrow_mut();
        let Some(c) = st.conns.iter_mut().find(|c| c.addr == to && c.open && !c.dead) else { return Ok(buf.len()) };
        frame(&mut c.out, 0x2, buf);
        c.write_out();
        Ok(buf.len())
    }

    /// The next datagram from UDP or a WebSocket client (`WouldBlock` once none waits).
    pub fn recv_from(&self, buf: &mut [u8]) -> io::Result<(usize, SocketAddr)> {
        match self.udp.recv_from(buf) {
            Err(e) if e.kind() == io::ErrorKind::WouldBlock => {}
            r => return r,
        }
        let mut st = self.st.borrow_mut();
        if st.inbox.is_empty() {
            st.pump();
        }
        match st.inbox.pop_front() {
            Some((d, from)) => {
                let n = d.len().min(buf.len());
                buf[..n].copy_from_slice(&d[..n]);
                Ok((n, from))
            }
            None => Err(io::ErrorKind::WouldBlock.into()),
        }
    }

    /// WebSocket clients gone since last asked (their links end at once, as a DISCONNECT would).
    /// WebSocket connections closed since the last call, each with why (for the log).
    pub fn take_closed(&self) -> Vec<(SocketAddr, String)> {
        std::mem::take(&mut self.st.borrow_mut().closed)
    }

    /// Where a WebSocket client came from (its TCP peer, or a proxy's X-Forwarded-For).
    pub fn origin(&self, a: &SocketAddr) -> Option<String> {
        self.st.borrow().conns.iter().find(|c| c.addr == *a).map(|c| c.origin.clone())
    }

    /// Closes every WebSocket connection (the host stopping).
    pub fn close_all(&self) {
        let mut st = self.st.borrow_mut();
        for c in st.conns.iter_mut().filter(|c| c.open) {
            frame(&mut c.out, 0x8, &1001u16.to_be_bytes());
            c.write_out();
        }
        st.conns.clear();
    }
}

impl State {
    fn pump(&mut self) {
        while let Some(l) = &self.listener {
            match l.accept() {
                Ok((stream, peer)) => {
                    if self.conns.len() >= self.most || stream.set_nonblocking(true).is_err() {
                        continue; // (dropped: closes it)
                    }
                    let _ = stream.set_nodelay(true);
                    let n = self.next;
                    self.next += 1;
                    let addr = SocketAddr::V6(SocketAddrV6::new(Ipv6Addr::new(0x100, 0, 0, 0, (n >> 48) as u16, (n >> 32) as u16, (n >> 16) as u16, n as u16), 1, 0, 0));
                    self.conns.push(Conn { stream, addr, origin: peer.to_string(), open: false, since: Instant::now(), inbuf: Vec::new(), out: Vec::new(), partial: Vec::new(), dead: false, why: String::new(), path: self.path, program: self.program, spoke: false });
                }
                Err(_) => break,
            }
        }
        for c in self.conns.iter_mut() {
            c.read(&mut self.inbox);
            if !c.open && c.since.elapsed().as_millis() > HANDSHAKE_MS {
                c.die("no handshake in time".into());
            }
            if c.program.is_some() && c.open && !c.spoke && !c.dead && c.since.elapsed().as_millis() > 2 * HANDSHAKE_MS {
                c.fail(1008, "nothing said in time");
            }
            if !c.out.is_empty() {
                c.write_out();
            }
        }
        for c in self.conns.iter().filter(|c| c.dead && c.open) {
            self.closed.push((c.addr, c.why.clone()));
        }
        self.conns.retain(|c| !c.dead);
    }
}

impl Conn {
    fn read(&mut self, inbox: &mut VecDeque<(Vec<u8>, SocketAddr)>) {
        let mut buf = [0u8; 8192];
        loop {
            match self.stream.read(&mut buf) {
                Ok(0) => {
                    self.die("the client or its proxy closed the connection".into());
                    break;
                }
                Ok(n) => self.inbuf.extend_from_slice(&buf[..n]),
                Err(e) if e.kind() == io::ErrorKind::WouldBlock => break,
                Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
                Err(e) => {
                    self.die(format!("reading failed: {e}"));
                    break;
                }
            }
            if self.inbuf.len() > 2 * MAX_MESSAGE {
                break; // (the rest next poll, once this is parsed)
            }
        }
        if !self.open {
            self.handshake();
        }
        while self.open && !self.dead {
            match parse(&self.inbuf) {
                Parsed::More => break,
                Parsed::Bad => self.fail(1002, "a bad frame"),
                Parsed::Frame { fin, op, payload, used } => {
                    self.inbuf.drain(..used);
                    match op {
                        0x2 if self.program.is_some() => self.fail(1003, "a binary message"),
                        0x0 | 0x1 | 0x2 => {
                            if op != 0 && !self.partial.is_empty() {
                                self.fail(1002, "a new message inside a fragmented one");
                                break;
                            }
                            self.partial.extend_from_slice(&payload);
                            if self.partial.len() > MAX_MESSAGE {
                                self.fail(1009, "a message over 64 KB");
                                break;
                            }
                            if fin {
                                let m = std::mem::take(&mut self.partial);
                                self.spoke = true;
                                if op == 0x2 || self.program.is_some() || (op == 0 && !m.is_empty()) {
                                    inbox.push_back((m, self.addr)); // (text messages: ignored)
                                }
                            }
                        }
                        0x8 => {
                            let code = if payload.len() >= 2 { payload[..2].to_vec() } else { Vec::new() };
                            let n = if code.len() == 2 { u16::from_be_bytes([code[0], code[1]]) as i32 } else { -1 };
                            frame(&mut self.out, 0x8, &code);
                            self.write_out();
                            self.die(format!("the client closed it (code {n})"));
                        }
                        0x9 => {
                            frame(&mut self.out, 0xA, &payload);
                            self.write_out();
                        }
                        0xA => {}
                        _ => self.fail(1002, "an unknown opcode"),
                    }
                }
            }
        }
    }

    fn fail(&mut self, code: u16, why: &str) {
        frame(&mut self.out, 0x8, &code.to_be_bytes());
        self.write_out();
        self.die(format!("{why} (closed with {code})"));
    }

    fn die(&mut self, why: String) {
        if !self.dead {
            self.dead = true;
            self.why = why;
        }
    }

    fn handshake(&mut self) {
        let Some(end) = self.inbuf.windows(4).position(|w| w == b"\r\n\r\n") else {
            if self.inbuf.len() > 8192 {
                self.die("a handshake over 8 KB".into());
            }
            return;
        };
        let head = String::from_utf8_lossy(&self.inbuf[..end]).to_string();
        self.inbuf.drain(..end + 4);
        let mut lines = head.split("\r\n");
        let request = lines.next().unwrap_or("");
        let mut parts = request.split(' ');
        let (method, target) = (parts.next().unwrap_or(""), parts.next().unwrap_or(""));
        let path = target.split('?').next().unwrap_or("");
        let mut key = None;
        let mut upgrade = false;
        let (mut origin, mut hosts) = (false, Vec::new());
        let mut protocols = Vec::new();
        for l in lines {
            let Some((name, value)) = l.split_once(':') else { continue };
            let (name, value) = (name.trim().to_ascii_lowercase(), value.trim());
            match name.as_str() {
                "sec-websocket-key" => key = Some(value.to_string()),
                "upgrade" => upgrade = value.eq_ignore_ascii_case("websocket"),
                "origin" => origin = true,
                "host" => hosts.push(value.to_string()),
                "sec-websocket-protocol" => protocols = value.split(',').map(|p| p.trim().to_string()).collect(),
                "x-forwarded-for" => {
                    if let Some(first) = value.split(',').next() {
                        self.origin = format!("{} (via {})", first.trim(), self.origin);
                    }
                }
                _ => {}
            }
        }
        let reply = |status: &str, body: &str| format!("HTTP/1.1 {status}\r\nContent-Type: text/plain\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{body}", body.len());
        // Any web page can open a WebSocket to this machine, and browsers always say whose page asks: a
        // program's connection has no Origin. (Host: a name of someone's own that leads here isn't ours.)
        let refused = match self.program {
            Some(_) if origin => Some("Not for web pages.\n"),
            Some(p) if p.local && !(hosts.len() == 1 && loopback(&hosts[0])) => Some("Ask for this by localhost or 127.0.0.1.\n"),
            _ => None,
        };
        let response = match (method, path == self.path, upgrade, key) {
            _ if refused.is_some() => reply("403 Forbidden", refused.unwrap_or_default()),
            ("GET", true, true, Some(k)) => {
                let accept = base64(&crate::sha1(format!("{k}{GUID}").as_bytes()));
                // (a browser fails the connection if it offered subprotocols and none comes back)
                let proto = if protocols.iter().any(|p| p == "imoq") { Some("imoq") } else { protocols.first().map(|s| s.as_str()) };
                let proto = proto.map(|p| format!("Sec-WebSocket-Protocol: {p}\r\n")).unwrap_or_default();
                self.open = true;
                format!("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: {accept}\r\n{proto}\r\n")
            }
            ("GET", true, _, _) => reply("426 Upgrade Required", "This is the game's WebSocket: open it from the game.\n"),
            _ => reply("404 Not Found", &format!("Not here: the game's WebSocket is at {}.\n", self.path)),
        };
        self.out.extend_from_slice(response.as_bytes());
        self.write_out();
        if !self.open {
            self.dead = true;
        }
    }

    fn write_out(&mut self) {
        while !self.out.is_empty() {
            match self.stream.write(&self.out) {
                Ok(0) => {
                    self.die("writing failed: nothing written".into());
                    return;
                }
                Ok(n) => {
                    self.out.drain(..n);
                }
                Err(e) if e.kind() == io::ErrorKind::WouldBlock => break,
                Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
                Err(e) => {
                    self.die(format!("writing failed: {e}"));
                    return;
                }
            }
        }
        if self.out.len() > MAX_BACKLOG {
            self.die(format!("over 1 MB waiting to be sent ({} bytes): the client isn't reading", self.out.len()));
        }
    }
}

/// Whether a Host header (`127.0.0.1:47271`) names this machine itself.
fn loopback(host: &str) -> bool {
    let name = match host.strip_prefix('[') {
        Some(h) => h.split(']').next().unwrap_or(""),
        None => host.rsplit_once(':').map_or(host, |h| h.0),
    };
    name.eq_ignore_ascii_case("localhost") || name.parse::<std::net::IpAddr>().is_ok_and(|ip| ip.to_canonical().is_loopback())
}

/// Something from a program (`Programs::poll`), in order.
#[derive(Debug, PartialEq, Eq)]
pub enum Heard {
    Text(SocketAddr, String),
    Closed(SocketAddr, String),
}

/// Programs beside the game talking to the server in text messages, on a port of their own: the
/// same connections as the players', but never a web page's. Each has a stand-in address.
pub struct Programs {
    st: State,
}

impl Programs {
    /// Listens on `at`, for upgrades that ask for `path`; `most` connections at once.
    pub fn listen(at: SocketAddr, path: &'static str, most: usize) -> io::Result<Programs> {
        let l = TcpListener::bind(at)?;
        l.set_nonblocking(true)?;
        let program = Some(Program { local: at.ip().is_loopback() });
        Ok(Programs { st: State { listener: Some(l), path, program, most, conns: Vec::new(), next: 1, inbox: VecDeque::new(), closed: Vec::new() } })
    }

    pub fn local_addr(&self) -> io::Result<SocketAddr> {
        self.st.listener.as_ref().map_or(Err(io::ErrorKind::NotConnected.into()), |l| l.local_addr())
    }

    /// What came since the last call.
    pub fn poll(&mut self) -> Vec<Heard> {
        self.st.pump();
        let mut out = Vec::new();
        for (m, from) in std::mem::take(&mut self.st.inbox) {
            match String::from_utf8(m) {
                Ok(t) => out.push(Heard::Text(from, t)),
                Err(_) => self.close(from, 1007),
            }
        }
        out.extend(self.st.closed.drain(..).map(|(a, why)| Heard::Closed(a, why)));
        out
    }

    pub fn send(&mut self, to: SocketAddr, text: &str) {
        if let Some(c) = self.st.conns.iter_mut().find(|c| c.addr == to && c.open && !c.dead) {
            frame(&mut c.out, 0x1, text.as_bytes());
            c.write_out();
        }
    }

    /// Closes one, saying why by its code (`Heard::Closed` follows).
    pub fn close(&mut self, who: SocketAddr, code: u16) {
        if let Some(c) = self.st.conns.iter_mut().find(|c| c.addr == who && !c.dead) {
            c.fail(code, "closed here");
        }
    }
}

impl Drop for Programs {
    fn drop(&mut self) {
        for c in self.st.conns.iter_mut().filter(|c| c.open && !c.dead) {
            c.fail(1001, "the server stops");
        }
    }
}

enum Parsed {
    More,
    Bad,
    Frame { fin: bool, op: u8, payload: Vec<u8>, used: usize },
}

/// A client's frame (masked, as RFC 6455 requires of clients).
fn parse(b: &[u8]) -> Parsed {
    if b.len() < 2 {
        return Parsed::More;
    }
    let fin = b[0] & 0x80 != 0;
    let op = b[0] & 0x0F;
    if b[0] & 0x70 != 0 || b[1] & 0x80 == 0 {
        return Parsed::Bad; // (no extensions; unmasked)
    }
    let (len, mut at) = match b[1] & 0x7F {
        126 if b.len() >= 4 => (u16::from_be_bytes([b[2], b[3]]) as usize, 4),
        127 if b.len() >= 10 => (u64::from_be_bytes(b[2..10].try_into().unwrap()) as usize, 10),
        126 | 127 => return Parsed::More,
        n => (n as usize, 2),
    };
    if len > MAX_MESSAGE || (op >= 0x8 && (len > 125 || !fin)) {
        return Parsed::Bad;
    }
    if b.len() < at + 4 + len {
        return Parsed::More;
    }
    let mask = [b[at], b[at + 1], b[at + 2], b[at + 3]];
    at += 4;
    let payload = b[at..at + len].iter().enumerate().map(|(i, &x)| x ^ mask[i % 4]).collect();
    Parsed::Frame { fin, op, payload, used: at + len }
}

/// A server's frame (unmasked).
fn frame(out: &mut Vec<u8>, op: u8, payload: &[u8]) {
    out.push(0x80 | op);
    match payload.len() {
        n if n < 126 => out.push(n as u8),
        n if n < 65536 => {
            out.push(126);
            out.extend_from_slice(&(n as u16).to_be_bytes());
        }
        n => {
            out.push(127);
            out.extend_from_slice(&(n as u64).to_be_bytes());
        }
    }
    out.extend_from_slice(payload);
}

pub fn base64(data: &[u8]) -> String {
    const T: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut s = String::new();
    for c in data.chunks(3) {
        let n = (c[0] as u32) << 16 | (*c.get(1).unwrap_or(&0) as u32) << 8 | *c.get(2).unwrap_or(&0) as u32;
        for i in 0..4 {
            if i <= c.len() {
                s.push(T[(n >> (18 - 6 * i)) as usize & 63] as char);
            } else {
                s.push('=');
            }
        }
    }
    s
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_handshake_answer_is_rfc_6455s() {
        // RFC 6455 section 1.3's example
        assert_eq!(base64(&crate::sha1(format!("dGhlIHNhbXBsZSBub25jZQ=={GUID}").as_bytes())), "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
    }

    #[test]
    fn frames_round_trip() {
        let mut f = Vec::new();
        frame(&mut f, 0x2, &[1, 2, 3]);
        assert_eq!(f, [0x82, 3, 1, 2, 3]);
        // a client's masked frame
        let mask = [9u8, 8, 7, 6];
        let mut c = vec![0x82, 0x80 | 3];
        c.extend_from_slice(&mask);
        c.extend([1u8, 2, 3].iter().enumerate().map(|(i, x)| x ^ mask[i % 4]));
        match parse(&c) {
            Parsed::Frame { fin, op, payload, used } => assert!(fin && op == 2 && payload == [1, 2, 3] && used == c.len()),
            _ => panic!("not parsed"),
        }
        assert!(matches!(parse(&c[..5]), Parsed::More));
        assert!(matches!(parse(&[0x82, 3, 1, 2, 3]), Parsed::Bad)); // unmasked
    }

    #[test]
    fn only_this_machines_names_are_loopback() {
        for h in ["localhost", "LocalHost:47271", "127.0.0.1", "127.0.0.1:47271", "[::1]:47271", "[::1]"] {
            assert!(loopback(h), "{h}");
        }
        for h in ["", "example.com", "127.0.0.1.example.com:47271", "localhost.example.com", "192.168.1.5:47271", "[fe80::1]:47271", "0.0.0.0"] {
            assert!(!loopback(h), "{h}");
        }
    }

    #[test]
    fn stand_in_addresses_are_never_real() {
        assert!(is_websocket(&"[100::1]:1".parse().unwrap()));
        assert!(!is_websocket(&"127.0.0.1:47913".parse().unwrap()));
        assert!(!is_websocket(&"[::1]:47913".parse().unwrap()));
    }
}
