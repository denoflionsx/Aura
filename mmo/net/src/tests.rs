// Host and guests over loopback.
use super::*;
use std::time::Duration;

fn host(build: u32) -> Host {
    Host::bind("127.0.0.1:0", HostConfig { name: "Server".into(), build, ..Default::default() }).unwrap()
}

/// Polls everyone until `done` holds (or two seconds pass), collecting each side's events.
fn pump(h: &mut Host, gs: &mut [&mut Guest], hev: &mut Vec<Event>, gev: &mut [Vec<Event>], done: impl Fn(&[Event], &[Vec<Event>]) -> bool) -> bool {
    for _ in 0..400 {
        hev.extend(h.poll());
        for (g, e) in gs.iter_mut().zip(gev.iter_mut()) {
            e.extend(g.poll());
        }
        if done(hev, gev) {
            return true;
        }
        std::thread::sleep(Duration::from_millis(5));
    }
    false
}

#[test]
fn guests_join_hear_each_other_and_the_host() {
    let mut h = host(6);
    let addr = h.local_addr().unwrap();
    let mut a = Guest::connect(addr, "Alice", 6, "c").unwrap();
    let mut b = Guest::connect(addr, "Bob", 6, "c").unwrap();
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new(), Vec::new()]);
    assert!(pump(&mut h, &mut [&mut a, &mut b], &mut hev, &mut gev, |h, g| {
        h.iter().filter(|e| matches!(e, Event::Joined { .. })).count() == 2 && g.iter().all(|e| e.iter().filter(|x| matches!(x, Event::Joined { .. })).count() >= 2)
    }));
    // each guest heard of the host ("Server") and the other guest
    assert!(gev[0].iter().any(|e| matches!(e, Event::Joined { peer: 0, name, .. } if name == "Server")));
    assert!(gev[0].iter().any(|e| matches!(e, Event::Joined { name, .. } if name == "Bob")) || gev[1].iter().any(|e| matches!(e, Event::Joined { name, .. } if name == "Alice")));

    // a reliable broadcast from Alice reaches the host and Bob, once, in order
    for i in 0..50u8 {
        assert!(a.send(BROADCAST, 3, &[i], true));
    }
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new(), Vec::new()]);
    let msgs = |e: &[Event]| e.iter().filter_map(|x| if let Event::Message { channel: 3, data, .. } = x { Some(data[0]) } else { None }).collect::<Vec<u8>>();
    assert!(pump(&mut h, &mut [&mut a, &mut b], &mut hev, &mut gev, |h, g| msgs(h).len() == 50 && msgs(&g[1]).len() == 50));
    assert_eq!(msgs(&hev), (0..50).collect::<Vec<u8>>());
    assert_eq!(msgs(&gev[1]), (0..50).collect::<Vec<u8>>());
    assert!(msgs(&gev[0]).is_empty(), "not echoed to the sender");

    // the host's own message to one guest
    let bob = conn(&h, "Bob");
    h.send(bob, 9, b"hello", true);
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new(), Vec::new()]);
    assert!(pump(&mut h, &mut [&mut a, &mut b], &mut hev, &mut gev, |_, g| g[1].iter().any(|e| matches!(e, Event::Message { peer: 0, channel: 9, data, .. } if data == b"hello"))));
}

#[test]
fn a_different_build_is_refused() {
    let mut h = host(6);
    let mut g = Guest::connect(h.local_addr().unwrap(), "Old", 5, "c").unwrap();
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new()]);
    assert!(pump(&mut h, &mut [&mut g], &mut hev, &mut gev, |_, g| g[0].iter().any(|e| matches!(e, Event::Failed { why } if why.contains("different game version")))));
    assert!(h.peers().is_empty());
}

#[test]
fn another_commit_is_refused_with_both_named() {
    assert!(!VERSION.is_empty(), "built without git: no version to check");
    let other = "0123456789abcdef0123456789abcdef01234567";
    let mut h = Host::bind("127.0.0.1:0", HostConfig { name: "Server".into(), build: 6, version: other.into(), ..Default::default() }).unwrap();
    let mut g = Guest::connect(h.local_addr().unwrap(), "Newer", 6, "c").unwrap();
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new()]);
    let mine = &VERSION[..7];
    assert!(pump(&mut h, &mut [&mut g], &mut hev, &mut gev, |_, g| g[0].iter().any(
        |e| matches!(e, Event::Failed { why } if why.contains("the server runs 0123456") && why.contains(&format!("yours is {mine}")) && why.contains("Update the game"))
    )));
    assert!(h.peers().is_empty());

    // the same commit joins; a host that names none takes any
    for version in [VERSION, ""] {
        let mut h = Host::bind("127.0.0.1:0", HostConfig { name: "Server".into(), build: 6, version: version.into(), ..Default::default() }).unwrap();
        let mut g = Guest::connect(h.local_addr().unwrap(), "Same", 6, "c").unwrap();
        let (mut hev, mut gev) = (Vec::new(), vec![Vec::new()]);
        assert!(pump(&mut h, &mut [&mut g], &mut hev, &mut gev, |h, _| h.iter().any(|e| matches!(e, Event::Joined { .. }))));
    }
    assert!(version_meets("abc", "") && version_meets("", "abc") && !version_meets("abc", "abd"));
}

#[test]
fn a_leaving_guest_is_announced() {
    let mut h = host(1);
    let addr = h.local_addr().unwrap();
    let mut a = Guest::connect(addr, "A", 1, "").unwrap();
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new()]);
    assert!(pump(&mut h, &mut [&mut a], &mut hev, &mut gev, |_, g| g[0].iter().any(|e| matches!(e, Event::Joined { peer: 0, .. }))));
    drop(a); // (no DISCONNECT: the host times it out)
    let mut h2 = h;
    h2.cfg.timeout_ms = 200;
    let mut left = false;
    for _ in 0..200 {
        left |= h2.poll().iter().any(|e| matches!(e, Event::Left { why, .. } if why == "timed out"));
        if left {
            break;
        }
        std::thread::sleep(Duration::from_millis(5));
    }
    assert!(left);
}

#[test]
fn a_server_runs_many_places_and_a_game_sees_only_its_own() {
    // 16 places were the most: past them no field or floor opened. Now VIRTUAL_COUNT, and a game
    // whose view the server picks sees only the place it's given, not all of them.
    let mut h = host(6);
    h.views_set_only = true;
    let addr = h.local_addr().unwrap();
    for i in 0..VIRTUAL_COUNT {
        assert!(h.add_virtual(VIRTUAL_FIRST + i, &format!("Field {i}")));
    }
    assert!(VIRTUAL_COUNT > 16 && h.free_virtual().is_none());
    assert!(!h.add_virtual(VIRTUAL_FIRST + VIRTUAL_COUNT, "one too many"));
    let mut a = Guest::connect(addr, "Alice", 6, "c").unwrap();
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new()]);
    assert!(pump(&mut h, &mut [&mut a], &mut hev, &mut gev, |h, _| h.iter().any(|e| matches!(e, Event::Joined { .. }))));
    let alice = conn(&h, "Alice");
    let last = VIRTUAL_FIRST + VIRTUAL_COUNT - 1;
    h.set_view(alice, vec![last]);
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new()]);
    assert!(pump(&mut h, &mut [&mut a], &mut hev, &mut gev, |_, g| g[0].iter().any(|e| matches!(e, Event::Joined { name, .. } if *name == format!("Field {}", VIRTUAL_COUNT - 1)))));
    let fields = gev[0].iter().filter(|e| matches!(e, Event::Joined { name, .. } if name.starts_with("Field "))).count();
    assert_eq!(fields, 1, "only its own place");
    h.remove_virtual(VIRTUAL_FIRST + 3);
    assert_eq!(h.free_virtual(), Some(VIRTUAL_FIRST + 3));
}

#[test]
fn a_virtual_peer_joins_speaks_and_is_spoken_to() {
    let mut h = host(6);
    let addr = h.local_addr().unwrap();
    assert!(h.add_virtual(VIRTUAL_FIRST, "Field 1"));
    assert!(!h.add_virtual(3, "a guest's id"));
    let mut a = Guest::connect(addr, "Alice", 6, "c").unwrap();
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new()]);
    // a newcomer hears of the virtual peer
    assert!(pump(&mut h, &mut [&mut a], &mut hev, &mut gev, |_, g| g[0].iter().any(|e| matches!(e, Event::Joined { name, .. } if name == "Field 1"))));
    let alice = conn(&h, "Alice");
    let v = h.local_id(alice, VIRTUAL_FIRST).unwrap() as Peer; // (Alice's own number for it)
    // it speaks as itself
    assert!(h.send_from(VIRTUAL_FIRST, alice, 1, b"owner", true));
    assert!(!h.send_from(VIRTUAL_FIRST + 1, alice, 1, b"nobody", true));
    // and what is sent to it comes to the host, marked
    a.send(v, 1, b"hit", true);
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new()]);
    assert!(pump(&mut h, &mut [&mut a], &mut hev, &mut gev, |h, g| {
        g[0].iter().any(|e| matches!(e, Event::Message { peer, data, .. } if *peer == v && data == b"owner")) && h.iter().any(|e| matches!(e, Event::Message { to: VIRTUAL_FIRST, data, .. } if data == b"hit"))
    }));
    h.remove_virtual(VIRTUAL_FIRST);
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new()]);
    assert!(pump(&mut h, &mut [&mut a], &mut hev, &mut gev, |_, g| g[0].iter().any(|e| matches!(e, Event::Left { peer, .. } if *peer == v))));
}

/// A guest over a WebSocket: a test `Guest` speaks UDP to a local relay, which carries each
/// datagram as one masked binary message over a real WebSocket to the host (as the browser build
/// would), and the host's messages back.
struct Bridge {
    udp: UdpSocket,
    guest: Option<SocketAddr>,
    ws: std::net::TcpStream,
    inbuf: Vec<u8>,
}

impl Bridge {
    fn open(h: &mut Host, host_ws: SocketAddr, extra_headers: &str) -> (Bridge, String) {
        use std::io::{Read, Write};
        let mut ws = std::net::TcpStream::connect(host_ws).unwrap();
        write!(ws, "GET /imoq?v=1 HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Protocol: chat, imoq\r\n{extra_headers}\r\n").unwrap();
        ws.set_read_timeout(Some(Duration::from_millis(20))).unwrap();
        let mut head = Vec::new();
        let mut buf = [0u8; 1024];
        let mut inbuf = Vec::new();
        for _ in 0..200 {
            h.poll(); // (the host's handshake runs in its poll)
            if let Ok(n) = ws.read(&mut buf) {
                head.extend_from_slice(&buf[..n]);
            }
            if let Some(end) = head.windows(4).position(|w| w == b"\r\n\r\n") {
                inbuf = head.split_off(end + 4);
                break;
            }
        }
        let udp = UdpSocket::bind("127.0.0.1:0").unwrap();
        udp.set_nonblocking(true).unwrap();
        ws.set_nonblocking(true).unwrap();
        (Bridge { udp, guest: None, ws, inbuf }, String::from_utf8_lossy(&head).to_string())
    }

    fn step(&mut self) {
        use std::io::{Read, Write};
        let mut buf = [0u8; 4096];
        while let Ok((n, from)) = self.udp.recv_from(&mut buf) {
            self.guest = Some(from);
            let mask = [0x37u8, 0xfa, 0x21, 0x3d];
            let mut f = vec![0x82u8];
            if n < 126 {
                f.push(0x80 | n as u8);
            } else {
                f.push(0x80 | 126);
                f.extend_from_slice(&(n as u16).to_be_bytes());
            }
            f.extend_from_slice(&mask);
            f.extend(buf[..n].iter().enumerate().map(|(i, x)| x ^ mask[i % 4]));
            self.ws.write_all(&f).unwrap();
        }
        while let Ok(n) = self.ws.read(&mut buf) {
            if n == 0 {
                break;
            }
            self.inbuf.extend_from_slice(&buf[..n]);
        }
        // the host's frames: unmasked binary
        loop {
            let b = &self.inbuf;
            if b.len() < 2 {
                break;
            }
            let (len, at) = match b[1] & 0x7F {
                126 if b.len() >= 4 => (u16::from_be_bytes([b[2], b[3]]) as usize, 4),
                126 => break,
                n => (n as usize, 2),
            };
            if b.len() < at + len {
                break;
            }
            let payload = b[at..at + len].to_vec();
            let op = b[0] & 0x0F;
            self.inbuf.drain(..at + len);
            if let (2, Some(g)) = (op, self.guest) {
                let _ = self.udp.send_to(&payload, g);
            }
        }
    }
}

#[test]
fn a_guest_over_a_websocket_plays_as_one_over_udp() {
    let mut h = host(6);
    let ws_at = h.listen_websocket("127.0.0.1:0").unwrap();
    let (mut br, head) = Bridge::open(&mut h, ws_at, "X-Forwarded-For: 203.0.113.9, 10.0.0.1\r\n");
    assert!(head.starts_with("HTTP/1.1 101"), "{head}");
    assert!(head.contains("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n"), "{head}");
    assert!(head.contains("Sec-WebSocket-Protocol: imoq\r\n"), "{head}");
    let mut g = Guest::connect(br.udp.local_addr().unwrap(), "Web", 6, "c").unwrap();
    let udp_guest = Guest::connect(h.local_addr().unwrap(), "Udp", 6, "c").unwrap();
    let mut u = udp_guest;
    let (mut hev, mut gev) = (Vec::new(), vec![Vec::new(), Vec::new()]);
    let mut ok = false;
    for _ in 0..400 {
        br.step();
        hev.extend(h.poll());
        gev[0].extend(g.poll());
        gev[1].extend(u.poll());
        br.step();
        if hev.iter().filter(|e| matches!(e, Event::Joined { .. })).count() == 2 && g.connected() {
            ok = true;
            break;
        }
        std::thread::sleep(Duration::from_millis(5));
    }
    assert!(ok, "joined over the WebSocket: {hev:?}");
    let web = conn(&h, "Web");
    let uname = h.peers().into_iter().find(|(p, _)| *p != web).unwrap();
    let web_at_u = h.local_id(uname.0, web).unwrap() as Peer;
    let origin = h.websocket_origin(web).unwrap();
    assert!(origin.starts_with("203.0.113.9 (via 127.0.0.1:"), "{origin}");
    assert_eq!(h.websocket_origin(uname.0), None, "a UDP guest isn't one");

    // reliable messages both ways, and from the UDP guest to the web one (relayed)
    for i in 0..40u8 {
        assert!(g.send(HOST, 3, &[i], true));
        h.send(web, 3, &[i], true);
        assert!(u.send(web_at_u, 4, &[i], true));
    }
    let msgs = |e: &[Event], ch: u8| e.iter().filter_map(|x| if let Event::Message { channel, data, .. } = x { (*channel == ch).then(|| data[0]) } else { None }).collect::<Vec<u8>>();
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    for _ in 0..400 {
        br.step();
        hev.extend(h.poll());
        gev.extend(g.poll());
        u.poll();
        br.step();
        if msgs(&hev, 3).len() == 40 && msgs(&gev, 3).len() == 40 && msgs(&gev, 4).len() == 40 {
            break;
        }
        std::thread::sleep(Duration::from_millis(5));
    }
    assert_eq!(msgs(&hev, 3), (0..40).collect::<Vec<u8>>());
    assert_eq!(msgs(&gev, 3), (0..40).collect::<Vec<u8>>());
    assert_eq!(msgs(&gev, 4), (0..40).collect::<Vec<u8>>());

    // the socket closing ends the guest at once ("left", not a timeout)
    drop(br);
    let mut hev = Vec::new();
    for _ in 0..200 {
        hev.extend(h.poll());
        if hev.iter().any(|e| matches!(e, Event::Left { .. })) {
            break;
        }
        std::thread::sleep(Duration::from_millis(5));
    }
    assert!(hev.iter().any(|e| matches!(e, Event::Left { peer, why } if *peer == web && why.starts_with("left"))), "{hev:?}");
}

#[test]
fn other_requests_on_the_websocket_port_are_turned_away() {
    use std::io::{Read, Write};
    let mut h = host(6);
    let ws_at = h.listen_websocket("127.0.0.1:0").unwrap();
    for (req, want) in [("GET / HTTP/1.1\r\nHost: x\r\n\r\n", "404"), ("GET /imoq HTTP/1.1\r\nHost: x\r\n\r\n", "426")] {
        let mut s = std::net::TcpStream::connect(ws_at).unwrap();
        s.write_all(req.as_bytes()).unwrap();
        s.set_read_timeout(Some(Duration::from_millis(20))).unwrap();
        let mut got = Vec::new();
        let mut buf = [0u8; 512];
        for _ in 0..100 {
            h.poll();
            match s.read(&mut buf) {
                Ok(0) => break,
                Ok(n) => got.extend_from_slice(&buf[..n]),
                Err(_) => {}
            }
        }
        let text = String::from_utf8_lossy(&got);
        assert!(text.starts_with(&format!("HTTP/1.1 {want}")), "{req}: {text}");
    }
}

#[test]
fn the_host_registers_on_a_lobby_punches_and_unregisters() {
    let lobby = UdpSocket::bind("127.0.0.1:0").unwrap();
    lobby.set_read_timeout(Some(Duration::from_millis(20))).unwrap();
    let mut h = host(6);
    let port = h.local_addr().unwrap().port();
    h.set_lobby(&lobby.local_addr().unwrap().to_string(), Listing { name: "My Server".into(), content: 0x5a915210, mods: "none".into(), ws: "wss://example.org/imoq".into(), hosted: false }).unwrap();
    let mut g = Guest::connect(h.local_addr().unwrap(), "Alice", 6, "c").unwrap();
    let mut buf = [0u8; 512];
    // a REGISTER (the guest counted once it's in)
    let mut reg = None;
    for _ in 0..300 {
        h.poll();
        g.poll();
        if let Ok((n, from)) = lobby.recv_from(&mut buf) {
            let mut r = Reader::new(&buf[..n]);
            if r.u32() == LOBBY_MAGIC && r.u8() == LOBBY_REGISTER {
                let (proto, build, name) = (r.u16(), r.u32(), r.str());
                let (players, max) = if proto >= 3 { (r.u16() as u8, r.u16() as u8) } else { (r.u8(), r.u8()) };
                let (_lan, lport, content, mods) = (r.u32(), r.u16(), r.u32(), r.str());
                let ws = if proto >= 3 { r.str() } else { String::new() };
                let flags = if proto >= 4 { r.u8() } else { 0 };
                assert!(r.ok);
                assert_eq!(ws, "wss://example.org/imoq");
                assert_eq!(flags, LOBBY_FLAG_SERVER, "imoq_mmo registers as a server");
                if players == 1 {
                    reg = Some((proto, build, name, max, lport, content, mods, from));
                    break;
                }
            }
        }
    }
    let (proto, build, name, max, lport, content, mods, from) = reg.expect("registered with its guest counted");
    assert_eq!((proto, build, name.as_str(), max, lport, content, mods.as_str()), (LOBBY_PROTOCOL, 6, "My Server", 15, port, 0x5a915210, "none"));
    assert_eq!(from.port(), port, "from the session's own socket");

    // REGISTERED: the listing's id
    let mut w = Writer(Vec::new());
    w.u32(LOBBY_MAGIC);
    w.u8(LOBBY_REGISTERED);
    w.u32(77);
    lobby.send_to(&w.0, from).unwrap();
    // PUNCH toward a guest it introduces
    let guest = UdpSocket::bind("127.0.0.1:0").unwrap();
    guest.set_read_timeout(Some(Duration::from_millis(20))).unwrap();
    let mut w = Writer(Vec::new());
    w.u32(LOBBY_MAGIC);
    w.u8(LOBBY_PUNCH);
    w.u32(u32::from(std::net::Ipv4Addr::LOCALHOST));
    w.u16(guest.local_addr().unwrap().port());
    lobby.send_to(&w.0, from).unwrap();
    let mut punched = false;
    for _ in 0..100 {
        h.poll();
        if let Ok((n, _)) = guest.recv_from(&mut buf) {
            let mut r = Reader::new(&buf[..n]);
            punched = r.u32() == MAGIC && r.u8() == PUNCH;
            break;
        }
    }
    assert!(punched, "punched toward the guest");
    assert_eq!(h.lobby_id(), Some(77));

    // close: UNREGISTER
    h.close();
    let mut unregistered = false;
    for _ in 0..50 {
        if let Ok((n, _)) = lobby.recv_from(&mut buf) {
            let mut r = Reader::new(&buf[..n]);
            if r.u32() == LOBBY_MAGIC && r.u8() == LOBBY_UNREGISTER {
                unregistered = true;
                break;
            }
        }
    }
    assert!(unregistered);
}

fn pump_all(h: &mut Host, gs: &mut [Guest], hev: &mut Vec<Event>, gev: &mut Vec<Vec<Event>>, done: impl Fn(&[Event], &[Vec<Event>]) -> bool) -> bool {
    gev.resize(gs.len(), Vec::new());
    for _ in 0..600 {
        hev.extend(h.poll());
        for (g, e) in gs.iter_mut().zip(gev.iter_mut()) {
            e.extend(g.poll());
        }
        if done(hev, gev) {
            return true;
        }
        std::thread::sleep(Duration::from_millis(5));
    }
    false
}

/// Who a guest sees now, by its local ids (Joined minus Left, in order).
fn seen(ev: &[Event]) -> BTreeMap<Peer, String> {
    let mut m = BTreeMap::new();
    for e in ev {
        match e {
            Event::Joined { peer, name, .. } => {
                m.insert(*peer, name.clone());
            }
            Event::Left { peer, .. } => {
                m.remove(peer);
            }
            _ => {}
        }
    }
    m
}

#[test]
fn protocol4_guests_beyond_15_each_see_as_many_as_their_ids_hold() {
    let mut h = Host::bind("127.0.0.1:0", HostConfig { build: 6, max_guests: 40, ..Default::default() }).unwrap();
    let addr = h.local_addr().unwrap();
    let mut gs: Vec<Guest> = (0..40).map(|i| Guest::connect_offering(addr, &format!("P{i}"), 6, "c", 8).unwrap()).collect();
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |h, g| h.iter().filter(|e| matches!(e, Event::Joined { .. })).count() == 40
        && g.iter().all(|e| seen(e).len() == 7)));
    for (g, e) in gs.iter().zip(&gev) {
        assert_eq!((g.id, g.protocol), (1, PROTOCOL));
        let s = seen(e);
        assert_eq!(s.get(&0).map(String::as_str), Some("Server"));
        assert!(s.keys().all(|&k| k < 8 && k != 1), "{s:?}");
    }
    // every connection id is distinct and some are past 15
    let ids: BTreeSet<Peer> = h.peers().iter().map(|p| p.0).collect();
    assert_eq!(ids.len(), 40);
    assert!(ids.iter().any(|&i| i > 15));

    // a broadcast reaches only those who see the sender, from the sender's id there
    assert!(gs[39].send(BROADCAST, 3, b"hi", true));
    let (mut hev, mut gev2) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev2, |h, _| h.iter().any(|e| matches!(e, Event::Message { channel: 3, .. }))));
    for _ in 0..40 {
        for (g, e) in gs.iter_mut().zip(gev2.iter_mut()) {
            e.extend(g.poll());
        }
        h.poll();
        std::thread::sleep(Duration::from_millis(5));
    }
    let p39 = h.peers().iter().find(|p| p.1 == "P39").unwrap().0;
    for (i, e) in gev2.iter().enumerate() {
        let heard: Vec<Peer> = e.iter().filter_map(|x| if let Event::Message { peer, channel: 3, .. } = x { Some(*peer) } else { None }).collect();
        let conn = h.peers().iter().find(|p| p.1 == format!("P{i}")).unwrap().0;
        match h.local_id(conn, p39) {
            Some(l) if i != 39 => assert_eq!(heard, vec![l as Peer], "P{i}"),
            _ => assert!(heard.is_empty(), "P{i} doesn't see P39: {heard:?}"),
        }
    }
}

#[test]
fn a_view_change_is_a_leave_and_a_join_with_the_intro() {
    let mut h = Host::bind("127.0.0.1:0", HostConfig { build: 6, ..Default::default() }).unwrap();
    let addr = h.local_addr().unwrap();
    let mut gs: Vec<Guest> = ["A", "B", "C"].iter().map(|n| Guest::connect_offering(addr, n, 6, "c", 8).unwrap()).collect();
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g.iter().all(|e| seen(e).len() == 3)));
    // arrivals are announced as arrivals (not "came into view")... except those already there
    assert!(gev[2].iter().all(|e| !matches!(e, Event::Joined { in_view: true, .. })));
    let conn = |h: &Host, n: &str| h.peers().iter().find(|p| p.1 == n).unwrap().0;
    let (a, b, c) = (conn(&h, "A"), conn(&h, "B"), conn(&h, "C"));
    h.set_player(c, 777);
    h.set_intro(c, vec![Intro { channel: 1, data: b"info C".to_vec(), ids: Vec::new() }]);
    // A sees only B, then only C
    h.set_view(a, vec![b]);
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g[0].iter().any(|e| matches!(e, Event::Left { why, .. } if why == "view"))));
    h.set_view(a, vec![c]);
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g[0].iter().any(|e| matches!(e, Event::Message { data, .. } if data == b"info C"))));
    let joined = gev[0].iter().find_map(|e| if let Event::Joined { peer, name, player, in_view } = e { Some((*peer, name.clone(), *player, *in_view)) } else { None }).unwrap();
    assert_eq!((joined.1.as_str(), joined.2, joined.3), ("C", 777, true));
    let intro_from = gev[0].iter().find_map(|e| if let Event::Message { peer, data, .. } = e { (data == b"info C").then_some(*peer) } else { None });
    assert_eq!(intro_from, Some(joined.0), "the intro comes from C's new id, after its join");
    assert!(gev[0].iter().any(|e| matches!(e, Event::Left { why, .. } if why == "view")), "B left A's view");
    // a message to someone out of view is dropped; one to someone in view arrives
    assert!(!h.local_id(a, b).is_some());
    gs[0].send(joined.0, 7, b"to C", true);
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g[2].iter().any(|e| matches!(e, Event::Message { channel: 7, .. }))));
}

#[test]
fn payload_peer_ids_are_rewritten_per_receiver() {
    let mut h = Host::bind("127.0.0.1:0", HostConfig { build: 6, ..Default::default() }).unwrap();
    h.id_fields = Box::new(|ch, d| if ch == 1 && d.first() == Some(&6) { (1..d.len()).collect() } else { Vec::new() });
    let addr = h.local_addr().unwrap();
    let mut gs: Vec<Guest> = ["A", "B", "C"].iter().map(|n| Guest::connect_offering(addr, n, 6, "c", 8).unwrap()).collect();
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g.iter().all(|e| seen(e).len() == 3)));
    let conn = |h: &Host, n: &str| h.peers().iter().find(|p| p.1 == n).unwrap().0;
    let (a, b, c) = (conn(&h, "A"), conn(&h, "B"), conn(&h, "C"));
    // A names itself, B, C and "shared" (0xFF): each receiver reads its own ids
    let msg = [6, h.local_id(a, a).unwrap(), h.local_id(a, b).unwrap(), h.local_id(a, c).unwrap(), 0xFF];
    gs[0].send(BROADCAST, 1, &msg, true);
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g[1].iter().chain(&g[2]).filter(|e| matches!(e, Event::Message { channel: 1, .. })).count() == 2));
    for (i, me) in [(1usize, b), (2, c)] {
        let d = gev[i].iter().find_map(|e| if let Event::Message { channel: 1, data, .. } = e { Some(data.clone()) } else { None }).unwrap();
        assert_eq!(d, vec![6, h.local_id(me, a).unwrap(), h.local_id(me, b).unwrap(), h.local_id(me, c).unwrap(), 0xFF], "receiver {i}");
    }
    // the host gets the sender's own numbering, and can read it
    let d = hev.iter().find_map(|e| if let Event::Message { channel: 1, data, .. } = e { Some(data.clone()) } else { None }).unwrap();
    assert_eq!(d[1..4].iter().map(|&l| h.conn_id(a, l)).collect::<Vec<_>>(), vec![Some(a), Some(b), Some(c)]);
    // someone the receiver doesn't see is 0xFE
    h.set_view(b, vec![]);
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g[1].iter().filter(|e| matches!(e, Event::Left { .. })).count() == 2));
    gs[2].send(BROADCAST, 1, &[6, 1, h.local_id(c, a).unwrap()], true);
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g[0].iter().any(|e| matches!(e, Event::Message { channel: 1, .. }))));
    let d = gev[0].iter().find_map(|e| if let Event::Message { channel: 1, data, .. } = e { Some(data.clone()) } else { None }).unwrap();
    assert_eq!(d, vec![6, h.local_id(a, c).unwrap(), 1]);
    assert!(gev[1].iter().all(|e| !matches!(e, Event::Message { channel: 1, .. })), "B sees nobody");
}

#[test]
fn a_guest_holding_too_few_ids_is_refused() {
    let mut h = Host::bind("127.0.0.1:0", HostConfig { build: 6, ..Default::default() }).unwrap();
    let addr = h.local_addr().unwrap();
    let mut gs = vec![Guest::connect_offering(addr, "Tiny", 6, "c", 2).unwrap()];
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g[0].iter().any(|e| matches!(e, Event::Failed { why } if why.contains("too few")))));
    assert!(h.peers().is_empty());
}

#[test]
fn a_far_peers_presence_is_thinned() {
    let mut h = Host::bind("127.0.0.1:0", HostConfig { build: 6, ..Default::default() }).unwrap();
    h.thinnable = Box::new(|ch, d| ch == 1 && d.first() == Some(&2));
    let addr = h.local_addr().unwrap();
    let mut gs: Vec<Guest> = ["A", "B"].iter().map(|n| Guest::connect_offering(addr, n, 6, "c", 8).unwrap()).collect();
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g.iter().all(|e| seen(e).len() == 2)));
    let conn = |h: &Host, n: &str| h.peers().iter().find(|p| p.1 == n).unwrap().0;
    let (a, b) = (conn(&h, "A"), conn(&h, "B"));
    h.set_pace(b, a, 4);
    for i in 0..40u8 {
        gs[0].send(BROADCAST, 1, &[2, i], false);
        gs[0].send(BROADCAST, 1, &[9, i], false);
        let (mut hev, mut gev) = (Vec::new(), Vec::new());
        pump_all(&mut h, &mut gs, &mut hev, &mut gev, |h, _| h.iter().filter(|e| matches!(e, Event::Message { .. })).count() == 2);
        for e in &gev[1] {
            if let Event::Message { data, .. } = e {
                if data[0] == 2 { assert_eq!(data[1] % 4, 3, "one in four of the thinned kind"); }
            }
        }
    }
}

/// A guest's id on the host (its connection id), by name.
fn conn(h: &Host, name: &str) -> Peer {
    h.peers().into_iter().find(|(_, n)| n == name).map(|(p, _)| p).unwrap()
}

fn lobby_packet(t: u8, f: impl FnOnce(&mut Writer)) -> Vec<u8> {
    let mut w = Writer(Vec::new());
    w.u32(LOBBY_MAGIC);
    w.u8(t);
    f(&mut w);
    w.0
}

fn ask(l: &mut lobby::LobbyServer, sock: &UdpSocket, p: &[u8]) -> Option<Vec<u8>> {
    sock.send_to(p, l.local_addr().unwrap()).unwrap();
    let mut buf = [0u8; 2048];
    for _ in 0..200 {
        l.poll();
        if let Ok((n, _)) = sock.recv_from(&mut buf) {
            return Some(buf[..n].to_vec());
        }
    }
    None
}

#[test]
fn the_lobby_lists_pages_and_joins() {
    let mut l = lobby::LobbyServer::bind("127.0.0.1:0").unwrap();
    // 30 hosts, one with a browser address
    let hosts: Vec<UdpSocket> = (0..30).map(|_| UdpSocket::bind("127.0.0.1:0").unwrap()).collect();
    for h in &hosts {
        h.set_read_timeout(Some(Duration::from_millis(5))).unwrap();
    }
    for (i, h) in hosts.iter().enumerate() {
        let reg = lobby_packet(1, |w| {
            w.u16(3);
            w.u32(6);
            w.str(&format!("Session {i:02} with a fairly long name"));
            w.u16(200 + i as u16);
            w.u16(500);
            w.u32(0x7F000001);
            w.u16(4000 + i as u16);
            w.u32(0xABCD);
            w.str("none");
            w.str(if i == 0 { "wss://example.org/imoq" } else { "" });
        });
        let r = ask(&mut l, h, &reg).expect("REGISTERED");
        assert_eq!(r[4], 2);
    }
    assert_eq!(l.sessions(), 30);
    let me = UdpSocket::bind("127.0.0.1:0").unwrap();
    me.set_read_timeout(Some(Duration::from_millis(5))).unwrap();
    // another lobby protocol: ignored
    me.send_to(&lobby_packet(4, |w| {
        w.u16(2);
        w.u32(6);
    }), l.local_addr().unwrap()).unwrap();
    let mut buf = [0u8; 2048];
    for _ in 0..20 {
        l.poll();
        assert!(me.recv_from(&mut buf).is_err(), "no answer to protocol 2");
    }
    // pages until the total, u16 counts, the browser address
    let (mut got, mut from) = (Vec::new(), 0u16);
    loop {
        let r = ask(&mut l, &me, &lobby_packet(4, |w| {
            w.u16(3);
            w.u32(6);
            w.u16(from);
        }))
        .unwrap();
        assert!(r.len() <= 1200, "fits a datagram: {}", r.len());
        let mut rd = Reader::new(&r);
        let (_, _, total, at, count) = (rd.u32(), rd.u8(), rd.u16(), rd.u16(), rd.u8());
        assert_eq!((total, at), (30, from));
        for _ in 0..count {
            let (id, name, players, max, _c, _m, ws) = (rd.u32(), rd.str(), rd.u16(), rd.u16(), rd.u32(), rd.str(), rd.str());
            got.push((id, name, players, max, ws));
        }
        assert!(rd.ok && count > 0);
        from += count as u16;
        if from >= total {
            break;
        }
    }
    assert_eq!(got.len(), 30);
    assert!(got.iter().any(|g| g.1.starts_with("Session 00") && g.2 == 200 && g.3 == 500 && g.4 == "wss://example.org/imoq"));
    assert!(got.iter().any(|g| g.1.starts_with("Session 01") && g.2 == 201 && g.4.is_empty()));
    // another build sees none
    let r = ask(&mut l, &me, &lobby_packet(4, |w| {
        w.u16(3);
        w.u32(7);
        w.u16(0);
    }))
    .unwrap();
    assert_eq!(&r[5..10], &[0, 0, 0, 0, 0]);
    // JOIN: where the host is (its LAN address: same machine), and a PUNCH to the host
    let id = got.iter().find(|g| g.1.starts_with("Session 05")).unwrap().0;
    let r = ask(&mut l, &me, &lobby_packet(6, |w| {
        w.u16(3);
        w.u32(id);
    }))
    .unwrap();
    let mut rd = Reader::new(&r);
    assert_eq!((rd.u32(), rd.u8(), rd.u32(), rd.u32(), rd.u16()), (LOBBY_MAGIC, 7, id, 0x7F000001, 4005));
    let mut buf = [0u8; 64];
    let mut punched = false;
    for _ in 0..50 {
        l.poll();
        if let Ok((n, _)) = hosts[5].recv_from(&mut buf) {
            punched = n >= 5 && buf[4] == 9;
            break;
        }
    }
    assert!(punched);
    let r = ask(&mut l, &me, &lobby_packet(6, |w| {
        w.u16(3);
        w.u32(12345);
    }))
    .unwrap();
    assert_eq!(r[4], 8, "NOSESSION");
}

#[test]
fn the_lobby_lists_the_official_server_first_and_still_answers_protocol_3() {
    let mut l = lobby::LobbyServer::bind("127.0.0.1:0").unwrap();
    l.set_official(vec!["127.0.0.1".parse().unwrap()]);
    let reg = |proto: u16, name: &str, flags: u8| {
        lobby_packet(1, |w| {
            w.u16(proto);
            w.u32(6);
            w.str(name);
            w.u16(1);
            w.u16(8);
            w.u32(0x7F000001);
            w.u16(4000);
            w.u32(0xABCD);
            w.str("");
            w.str("");
            if proto >= 4 {
                w.u8(flags);
            }
        })
    };
    // a player's game (protocol 3), another (4: no flags), a server: all from the official
    // address, but only a server can be the official one
    let mut hosts = Vec::new(); // (kept: the lobby keys a listing by its address, and a port again would be the same one)
    for (proto, name, flags) in [(3, "A game", 0), (4, "B game", 0), (4, "Z server", LOBBY_FLAG_SERVER)] {
        let h = UdpSocket::bind("127.0.0.1:0").unwrap();
        h.set_read_timeout(Some(Duration::from_millis(5))).unwrap();
        assert_eq!(ask(&mut l, &h, &reg(proto, name, flags)).expect("REGISTERED")[4], 2);
        hosts.push(h);
    }
    let me = UdpSocket::bind("127.0.0.1:0").unwrap();
    me.set_read_timeout(Some(Duration::from_millis(5))).unwrap();
    let list = |l: &mut lobby::LobbyServer, proto: u16| {
        let r = ask(l, &me, &lobby_packet(4, |w| {
            w.u16(proto);
            w.u32(6);
            w.u16(0);
        }))
        .unwrap();
        let mut rd = Reader::new(&r);
        let (_, _, total, _, count) = (rd.u32(), rd.u8(), rd.u16(), rd.u16(), rd.u8());
        assert_eq!((total, count), (3, 3));
        let mut got = Vec::new();
        for _ in 0..count {
            let (_id, name, _p, _m, _c, _mods, _ws) = (rd.u32(), rd.str(), rd.u16(), rd.u16(), rd.u32(), rd.str(), rd.str());
            let flags = if proto >= 4 { rd.u8() } else { 0 };
            got.push((name, flags));
        }
        assert!(rd.ok && rd.p.is_empty(), "nothing left over");
        got
    };
    assert_eq!(
        list(&mut l, 4),
        vec![("Z server".to_string(), LOBBY_FLAG_SERVER | LOBBY_FLAG_OFFICIAL), ("A game".to_string(), 0), ("B game".to_string(), 0)]
    );
    // a protocol 3 game sees the same order, without flags
    assert_eq!(list(&mut l, 3), vec![("Z server".to_string(), 0), ("A game".to_string(), 0), ("B game".to_string(), 0)]);
    // without --official, a server is only a server
    let mut plain = lobby::LobbyServer::bind("127.0.0.1:0").unwrap();
    let h = UdpSocket::bind("127.0.0.1:0").unwrap();
    h.set_read_timeout(Some(Duration::from_millis(5))).unwrap();
    ask(&mut plain, &h, &reg(4, "Z server", LOBBY_FLAG_SERVER)).unwrap();
    assert_eq!(list_one(&mut plain, &me), LOBBY_FLAG_SERVER);
}

fn list_one(l: &mut lobby::LobbyServer, me: &UdpSocket) -> u8 {
    let r = ask(l, me, &lobby_packet(4, |w| {
        w.u16(4);
        w.u32(6);
        w.u16(0);
    }))
    .unwrap();
    let mut rd = Reader::new(&r);
    let (_, _, _, _, count) = (rd.u32(), rd.u8(), rd.u16(), rd.u16(), rd.u8());
    assert_eq!(count, 1);
    let (_id, _name, _p, _m, _c, _mods, _ws) = (rd.u32(), rd.str(), rd.u16(), rd.u16(), rd.u32(), rd.str(), rd.str());
    rd.u8()
}

#[test]
fn the_lobby_tells_each_guest_an_address_it_can_reach() {
    let ip = |a: [u8; 4]| u32::from_be_bytes(a);
    let (here, lan_a, lan_b) = (ip([127, 0, 0, 1]), ip([192, 168, 1, 10]), ip([192, 168, 1, 20]));
    let (home, away) = (ip([203, 0, 113, 5]), ip([198, 51, 100, 7]));
    let at = |host: u32, lan: u32, guest: u32| lobby::host_address((host, 1000), (lan, 2000), guest);
    // the server beside the lobby (--lobby 127.0.0.1): another machine, on the LAN or not, is told
    // where it reached the lobby, never 127.0.0.1 (which would be itself)
    assert_eq!(at(here, here, lan_b), (0, 1000));
    assert_eq!(at(here, here, away), (0, 1000));
    assert_eq!(at(here, here, here), (here, 2000));
    // the lobby elsewhere on the LAN
    assert_eq!(at(lan_a, lan_a, lan_b), (lan_a, 1000));
    assert_eq!(at(lan_a, lan_a, away), (0, 1000));
    // a lobby on the internet: behind the host's router, its LAN address; else its public one
    assert_eq!(at(home, lan_a, home), (lan_a, 2000));
    assert_eq!(at(home, lan_a, away), (home, 1000));
}

#[test]
fn a_host_registers_in_protocol_3_and_a_browser_lists_it() {
    use std::io::{Read, Write};
    let mut l = lobby::LobbyServer::bind("127.0.0.1:0").unwrap();
    let ws_at = l.listen_websocket("127.0.0.1:0").unwrap();
    let mut h = Host::bind("127.0.0.1:0", HostConfig { build: 6, max_guests: 500, ..Default::default() }).unwrap();
    h.set_lobby(&l.local_addr().unwrap().to_string(), Listing { name: "Big".into(), content: 1, mods: String::new(), ws: "wss://example.org/imoq".into(), hosted: false }).unwrap();
    for _ in 0..200 {
        h.poll();
        l.poll();
        if h.lobby_id().is_some() {
            break;
        }
        std::thread::sleep(Duration::from_millis(5));
    }
    assert!(h.lobby_id().is_some(), "listed");
    // a browser: GET /lobby, then LIST as one masked binary message
    let mut t = std::net::TcpStream::connect(ws_at).unwrap();
    t.set_read_timeout(Some(Duration::from_millis(10))).unwrap();
    write!(t, "GET /lobby HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n").unwrap();
    let mut got = Vec::new();
    let mut buf = [0u8; 4096];
    for _ in 0..200 {
        l.poll();
        if let Ok(n) = t.read(&mut buf) {
            got.extend_from_slice(&buf[..n]);
        }
        if got.windows(4).any(|w| w == b"\r\n\r\n") {
            break;
        }
    }
    assert!(String::from_utf8_lossy(&got).starts_with("HTTP/1.1 101"), "{}", String::from_utf8_lossy(&got));
    let list = lobby_packet(4, |w| {
        w.u16(3);
        w.u32(6);
        w.u16(0);
    });
    let mask = [1u8, 2, 3, 4];
    let mut f = vec![0x82, 0x80 | list.len() as u8];
    f.extend_from_slice(&mask);
    f.extend(list.iter().enumerate().map(|(i, b)| b ^ mask[i % 4]));
    t.write_all(&f).unwrap();
    let mut reply = Vec::new();
    for _ in 0..200 {
        l.poll();
        if let Ok(n) = t.read(&mut buf) {
            reply.extend_from_slice(&buf[..n]);
        }
        if reply.len() >= 2 && reply.len() >= 2 + (reply[1] & 0x7F) as usize {
            break;
        }
    }
    assert_eq!(reply[0], 0x82);
    let n = (reply[1] & 0x7F) as usize;
    let mut rd = Reader::new(&reply[2..2 + n]);
    let (_, ty, total, _, count) = (rd.u32(), rd.u8(), rd.u16(), rd.u16(), rd.u8());
    let (_, name, players, max, _, _, ws) = (rd.u32(), rd.str(), rd.u16(), rd.u16(), rd.u32(), rd.str(), rd.str());
    assert_eq!((ty, total, count, name.as_str(), players, max, ws.as_str()), (5, 1, 1, "Big", 0, 500, "wss://example.org/imoq"));
}

#[test]
fn with_views_set_only_a_newcomer_sees_nobody_until_given_a_view() {
    let mut h = Host::bind("127.0.0.1:0", HostConfig { build: 6, ..Default::default() }).unwrap();
    h.views_set_only = true;
    let addr = h.local_addr().unwrap();
    let mut gs: Vec<Guest> = ["A", "B"].iter().map(|n| Guest::connect(addr, n, 6, "c").unwrap()).collect();
    let (mut hev, mut gev) = (Vec::new(), Vec::new());
    // both in, each hearing only of the host
    assert!(!pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| g.iter().any(|e| seen(e).len() > 1)));
    assert_eq!(h.peers().len(), 2);
    assert!(gev.iter().all(|e| seen(e).len() == 1), "only the host");
    let (a, b) = (conn(&h, "A"), conn(&h, "B"));
    h.set_view(a, vec![b]);
    assert!(pump_all(&mut h, &mut gs, &mut hev, &mut gev, |_, g| seen(&g[0]).values().any(|n| n == "B")));
    assert!(!seen(&gev[1]).values().any(|n| n == "A"), "views aren't symmetric");
}

/// A player asks a host for its mods (share.rs): what's there, then each block, over losses.
#[test]
fn a_hosts_mods_are_sent_to_whoever_asks_from_where_they_hear() {
    use crate::share::{Share, ASK, ASK_BYTES, BLOCK, INFO, PART};
    let archive: Vec<u8> = (0..300_000u32).map(|i| (i * 7 >> 3) as u8).collect();
    let mut host = Host::bind("127.0.0.1:0", HostConfig::default()).unwrap();
    let at = host.local_addr().unwrap();
    let me = UdpSocket::bind("127.0.0.1:0").unwrap();
    me.set_nonblocking(true).unwrap();
    let ask = |cookie: &[u8], blocks: &[u32], pad: usize| {
        let mut w = Writer::packet(ASK);
        w.0.extend_from_slice(cookie);
        w.u8(blocks.len() as u8);
        blocks.iter().for_each(|&b| w.u32(b));
        w.0.resize(w.0.len().max(pad), 0);
        me.send_to(&w.0, at).unwrap();
    };
    let mut answers = |host: &mut Host| {
        let mut out = Vec::new();
        for _ in 0..5 {
            host.poll();
            std::thread::sleep(std::time::Duration::from_millis(1));
            let mut b = [0u8; 2048];
            while let Ok((n, _)) = me.recv_from(&mut b) {
                out.push(b[..n].to_vec());
            }
        }
        out
    };
    // none to send: it says so
    ask(&[0; 8], &[], ASK_BYTES);
    let a = answers(&mut host);
    assert!(a.len() == 1 && a[0][4] == INFO && a[0][13..17] == [0; 4]);
    host.set_share(Some(Share { archive: archive.clone(), sha256: [9; 32], fingerprint: "f".repeat(40), mods: "m".repeat(400), speed: 2_000_000 }), [3; 16]);
    // a short question gets nothing, a made-up cookie no blocks: a false address can't be flooded
    ask(&[0; 8], &[], 0);
    ask(&[5; 8], &[0, 1, 2], 0);
    assert!(answers(&mut host).is_empty());
    ask(&[5; 8], &[0, 1, 2], ASK_BYTES);
    let a = answers(&mut host);
    assert!(a.len() == 1 && a[0][4] == INFO && a[0].len() <= ASK_BYTES);
    let cookie = a[0][5..13].to_vec();
    assert_eq!(u32::from_le_bytes(a[0][13..17].try_into().unwrap()) as usize, archive.len());
    // the blocks, one in five lost, and one past the end
    let n = archive.len().div_ceil(BLOCK);
    let mut got: Vec<Option<Vec<u8>>> = vec![None; n];
    let (start, mut k) = (Instant::now(), 0);
    while got.iter().any(Option::is_none) {
        assert!(start.elapsed().as_secs() < 20);
        let want: Vec<u32> = got.iter().enumerate().filter(|(_, g)| g.is_none()).map(|(i, _)| i as u32).take(40).chain([n as u32 + 5]).collect();
        ask(&cookie, &want, 0);
        for p in answers(&mut host) {
            k += 1;
            if k % 5 != 0 && p[4] == PART {
                got[u32::from_le_bytes(p[5..9].try_into().unwrap()) as usize] = Some(p[9..].to_vec());
            }
        }
    }
    assert!(got.into_iter().flatten().flatten().eq(archive.iter().copied()));
    assert!(host.take_shared().0 >= archive.len() as u64);
    assert_eq!(host.peers().len(), 0, "no player's place taken");
}

/// The speed is kept to, for everyone together.
#[test]
fn mods_are_sent_no_faster_than_set() {
    use crate::share::{Share, Sharing, ASK_BYTES};
    let mut s = Sharing::new(Some(Share { archive: vec![1; 4_000_000], sha256: [0; 32], fingerprint: String::new(), mods: String::new(), speed: 200_000 }), [1; 16]);
    let from: Vec<std::net::SocketAddr> = (0..2).map(|i| format!("127.0.0.{}:9", i + 1).parse().unwrap()).collect();
    let cookies: Vec<Vec<u8>> = from.iter().map(|&a| s.on_ask(a, &mut Reader::new(&[0; 9]), ASK_BYTES, 0)[0][5..13].to_vec()).collect();
    for t in 0..400i64 {
        for (a, c) in from.iter().zip(&cookies) {
            let mut w = Writer(c.clone());
            w.u8(60);
            (0..60).for_each(|b| w.u32(b));
            s.on_ask(*a, &mut Reader::new(&w.0), 0, t * 10);
        }
    }
    let sent = s.take().0;
    assert!((700_000..900_000).contains(&sent), "{sent} bytes in 4 s at 200 KB a second");
}
