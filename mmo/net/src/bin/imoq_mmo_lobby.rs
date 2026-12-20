//! The lobby server (lobby protocol 4, 3 still taken; docs/wire-protocol.md 1.8):
//!
//!   imoq_mmo_lobby [--bind IPv4] [--port N] [--ws-port N] [--no-websocket] [--official IP ...]
//!
//! Lists the sessions game hosts and mmo servers register (UDP, 47268 by default) and introduces
//! joining players to them. A server registering from an address --official names (again for
//! more) is listed first as the official one: 127.0.0.1 when it runs on the lobby's machine and is
//! started with lobby = 127.0.0.1. Browsers list over a WebSocket on the same port number (TCP),
//! `GET /lobby` (put it behind a TLS proxy as wss://SITE/lobby). Game traffic never passes
//! through it. --bind 127.0.0.1 is for this machine only (tests). Stops when its process is ended.
use imoq_net::lobby::LobbyServer;
use imoq_net::LOBBY_PORT;

fn usage() -> ! {
    eprintln!("usage: imoq_mmo_lobby [--bind IPv4] [--port N] [--ws-port N] [--no-websocket] [--official IP ...]");
    std::process::exit(2)
}

fn stamp() -> String {
    let s = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    format!("[{s}]")
}

fn main() {
    let (mut port, mut ws_port, mut websocket) = (LOBBY_PORT, None, true);
    let mut official: Vec<std::net::IpAddr> = Vec::new();
    let mut bind = std::net::Ipv4Addr::UNSPECIFIED;
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        let mut v = || args.next().unwrap_or_else(|| usage());
        match a.as_str() {
            "--bind" => bind = v().parse().unwrap_or_else(|_| usage()),
            "--port" => port = v().parse().unwrap_or_else(|_| usage()),
            "--ws-port" => ws_port = Some(v().parse::<u16>().unwrap_or_else(|_| usage())),
            "--no-websocket" => websocket = false,
            "--official" => official.push(v().parse().unwrap_or_else(|_| usage())),
            _ => usage(),
        }
    }
    let mut lobby = match LobbyServer::bind(&format!("{bind}:{port}")) {
        Ok(l) => l,
        Err(e) => {
            eprintln!("{} could not use UDP port {port} of {bind} (in use?): {e}", stamp());
            std::process::exit(1)
        }
    };
    lobby.log = Box::new(|line| println!("{} {line}", stamp()));
    println!("{} lobby listening on UDP port {port} (lobby protocol 4, and 3)", stamp());
    if !official.is_empty() {
        let list: Vec<String> = official.iter().map(|ip| ip.to_string()).collect();
        println!("{} official servers: those registering from {}", stamp(), list.join(", "));
    }
    lobby.set_official(official);
    if websocket {
        let wp = ws_port.unwrap_or(port);
        match lobby.listen_websocket(&format!("{bind}:{wp}")) {
            Ok(_) => println!("{} browsers: ws://<this host>:{wp}/lobby", stamp()),
            Err(e) => println!("{} no WebSocket for browsers: TCP port {wp}: {e}", stamp()),
        }
    }
    loop {
        lobby.poll();
        std::thread::sleep(std::time::Duration::from_millis(10));
    }
}
