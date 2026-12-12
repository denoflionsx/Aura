//! The lobby server (lobby protocol 3; docs/wire-protocol.md 1.8):
//!
//!   imoq_mmo_lobby [--port N] [--ws-port N] [--no-websocket]
//!
//! Lists the sessions game hosts and mmo servers register (UDP, 47268 by default) and introduces
//! joining players to them. Browsers list over a WebSocket on the same port number (TCP),
//! `GET /lobby` (put it behind a TLS proxy as wss://SITE/lobby). Game traffic never passes
//! through it. Stops when its process is ended.
use imoq_net::lobby::LobbyServer;
use imoq_net::LOBBY_PORT;

fn usage() -> ! {
    eprintln!("usage: imoq_mmo_lobby [--port N] [--ws-port N] [--no-websocket]");
    std::process::exit(2)
}

fn stamp() -> String {
    let s = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    format!("[{s}]")
}

fn main() {
    let (mut port, mut ws_port, mut websocket) = (LOBBY_PORT, None, true);
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        let mut v = || args.next().unwrap_or_else(|| usage());
        match a.as_str() {
            "--port" => port = v().parse().unwrap_or_else(|_| usage()),
            "--ws-port" => ws_port = Some(v().parse::<u16>().unwrap_or_else(|_| usage())),
            "--no-websocket" => websocket = false,
            _ => usage(),
        }
    }
    let mut lobby = match LobbyServer::bind(&format!("0.0.0.0:{port}")) {
        Ok(l) => l,
        Err(e) => {
            eprintln!("{} could not use UDP port {port} (in use?): {e}", stamp());
            std::process::exit(1)
        }
    };
    lobby.log = Box::new(|line| println!("{} {line}", stamp()));
    println!("{} lobby listening on UDP port {port} (lobby protocol 3)", stamp());
    if websocket {
        let wp = ws_port.unwrap_or(port);
        match lobby.listen_websocket(&format!("0.0.0.0:{wp}")) {
            Ok(_) => println!("{} browsers: ws://<this host>:{wp}/lobby", stamp()),
            Err(e) => println!("{} no WebSocket for browsers: TCP port {wp}: {e}", stamp()),
        }
    }
    loop {
        lobby.poll();
        std::thread::sleep(std::time::Duration::from_millis(10));
    }
}
