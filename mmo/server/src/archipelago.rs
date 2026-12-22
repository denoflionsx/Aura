//! The owner's Archipelago room (`archipelago`, `archipelago-password`; archipelago/DEVELOPERS.md):
//! one room for the whole server, and a connection to it for each player's slot.
//!
//! Each connection is a thread of its own: looking the room up, connecting and waiting for it never
//! hold the server's step. Finds and the goal are kept there and sent again on every connection, so
//! none is lost while the room is away. The room's password is never logged.
//!
//! `wss://` is TLS only (archipelago.gg's rooms), `ws://` plain only; without either TLS is tried
//! first, then plain, as Archipelago's own client does, but never past a certificate that's wrong.

use std::collections::{BTreeMap, BTreeSet};
use std::net::{TcpStream, ToSocketAddrs};
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{Receiver, Sender, TryRecvError};
use std::sync::{Arc, Mutex, OnceLock};
use std::time::{Duration, Instant};

use serde_json::{json, Value};

mod tls;
use tls::Wire;

const GAME: &str = "Aura";
const DEFAULT_PORT: u16 = 38281;
/// A message at most (the item names of every game in a big room are some megabytes).
const MOST: usize = 64 << 20;
/// How long a read waits: what the thread was asked meanwhile goes out after it.
const POLL: Duration = Duration::from_millis(50);
const CONNECT: Duration = Duration::from_secs(10);
/// A room says something (a ping at least, every 20 seconds) more often than this, or it's gone.
const SILENCE: Duration = Duration::from_secs(90);

/// Where the room is.
#[derive(Clone, Debug, PartialEq)]
pub struct Address {
    host: String,
    port: u16,
    /// `wss://` (Some(true)), `ws://` (Some(false)) or not said.
    secure: Option<bool>,
}

impl Address {
    /// `[ws://|wss://]host[:port]`.
    pub fn parse(s: &str) -> Option<Address> {
        let s = s.trim();
        let (secure, rest) = match (s.strip_prefix("wss://"), s.strip_prefix("ws://")) {
            (Some(r), _) => (Some(true), r),
            (_, Some(r)) => (Some(false), r),
            _ => (None, s),
        };
        let rest = rest.trim_end_matches('/');
        let (host, port) = if let Some(r) = rest.strip_prefix('[') {
            let (h, after) = r.split_once(']')?;
            (h, if after.is_empty() { None } else { Some(after.strip_prefix(':')?) })
        } else {
            match rest.split_once(':') {
                Some((h, p)) => (h, Some(p)),
                None => (rest, None),
            }
        };
        let port = port.map_or(Some(DEFAULT_PORT), |p| p.parse().ok().filter(|&p| p != 0))?;
        let fine = |c: char| c.is_ascii_alphanumeric() || matches!(c, '.' | '-' | '_') || (rest.starts_with('[') && c == ':');
        (!host.is_empty() && host.chars().all(fine)).then(|| Address { host: host.into(), port, secure })
    }

    fn authority(&self) -> String {
        if self.host.contains(':') { format!("[{}]:{}", self.host, self.port) } else { format!("{}:{}", self.host, self.port) }
    }
}

impl std::fmt::Display for Address {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        f.write_str(&self.authority())
    }
}

/// The room's password: never shown.
#[derive(Clone, Default)]
pub struct Password(pub String);

impl std::fmt::Debug for Password {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        f.write_str(if self.0.is_empty() { "none" } else { "(set)" })
    }
}

/// A game's names, by id, and the checksum of the data they came from.
#[derive(Default)]
struct Names {
    checksum: String,
    items: BTreeMap<i64, String>,
    locations: BTreeMap<i64, String>,
}

type AllNames = Arc<Mutex<BTreeMap<String, Names>>>;

/// The owner's room: what every slot's connection needs, and the names they share.
#[derive(Clone)]
pub struct Room {
    pub address: Address,
    password: Password,
    names: AllNames,
    /// A file of certificates to trust besides the computer's; what TLS goes by, once needed.
    ca: Option<PathBuf>,
    tls: Arc<OnceLock<Result<Arc<rustls::ClientConfig>, String>>>,
}

/// An item the room sent a slot.
#[derive(Clone, Debug, PartialEq)]
pub struct Item {
    pub id: i64,
    /// Whose world it was found in, by their name there, and its own name.
    pub from: String,
    pub name: String,
}

/// Why a room turned a slot away.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Refusal {
    Slot,
    Password,
    Game,
    Version,
    Other,
}

/// What a connection has to tell the server.
#[derive(Clone, Debug, PartialEq)]
pub enum News {
    /// The room answered (all a `probe` hears).
    Room { seed: String, password: bool, aura: bool },
    /// The slot is in: its locations, those found before, and its slot data's numbers.
    Connected { seed: String, slot: i64, locations: BTreeSet<i64>, found: BTreeSet<i64>, data: BTreeMap<String, i64> },
    /// The slot was turned away: the connection has ended for good.
    Refused(Refusal, String),
    /// The room can't be reached or went away (said once until it's back): it's tried again.
    Lost(String),
    /// Items from number `index` on, in the room's order; at 0 the whole list again.
    Items { index: usize, items: Vec<Item> },
    /// What's at the slot's locations: the item's name, and whose it is (None: the slot's own).
    Placed(BTreeMap<i64, (String, Option<String>)>),
    /// A line the room says to everyone.
    Said(String),
}

enum Ask {
    Found(i64),
    Goal,
}

/// A slot's connection. Dropping it ends it.
pub struct Link {
    ask: Sender<Ask>,
    news: Receiver<News>,
    stop: Arc<AtomicBool>,
}

impl Drop for Link {
    fn drop(&mut self) {
        self.stop.store(true, Ordering::Relaxed);
    }
}

// (the slots' connections are the players', stage 2 of the plan; the tests use them already)
#[cfg_attr(not(test), allow(dead_code))]
impl Link {
    /// The next thing it has to tell, without waiting.
    pub fn next(&self) -> Option<News> {
        self.news.try_recv().ok()
    }

    /// A location was found: told to the room now, or once it's back.
    pub fn found(&self, location: i64) {
        let _ = self.ask.send(Ask::Found(location));
    }

    /// The slot reached its goal.
    pub fn goal(&self) {
        let _ = self.ask.send(Ask::Goal);
    }
}

impl Room {
    pub fn new(address: Address, password: Password, ca: Option<PathBuf>) -> Room {
        Room { address, password, names: Default::default(), ca, tls: Default::default() }
    }

    fn tls(&self) -> Result<Arc<rustls::ClientConfig>, String> {
        self.tls.get_or_init(|| tls::config(self.ca.as_deref())).clone()
    }

    /// A slot's connection, kept up until it's dropped or refused.
    #[cfg_attr(not(test), allow(dead_code))]
    pub fn open(&self, slot: &str) -> Link {
        self.start(Some(slot.to_string()))
    }

    /// Asks the room who it is, until it answers once.
    pub fn probe(&self) -> Link {
        self.start(None)
    }

    fn start(&self, slot: Option<String>) -> Link {
        let (ask, asked) = std::sync::mpsc::channel();
        let (tell, news) = std::sync::mpsc::channel();
        let stop = Arc::new(AtomicBool::new(false));
        let worker = Worker { room: self.clone(), slot, tell, asked, stop: stop.clone(), found: BTreeSet::new(), goal: false, players: BTreeMap::new(), games: BTreeMap::new(), me: 0, seed: String::new(), received: 0, up: false, ended: false };
        std::thread::spawn(move || worker.run());
        Link { ask, news, stop }
    }
}

struct Worker {
    room: Room,
    slot: Option<String>,
    tell: Sender<News>,
    asked: Receiver<Ask>,
    stop: Arc<AtomicBool>,
    /// Everything found this run, sent again each time the room is back.
    found: BTreeSet<i64>,
    goal: bool,
    players: BTreeMap<i64, String>,
    games: BTreeMap<i64, String>,
    me: i64,
    seed: String,
    received: usize,
    /// The slot is accepted on this connection.
    up: bool,
    /// Refused, answered (a probe), or the server let go of it.
    ended: bool,
}

impl Worker {
    fn tell(&mut self, n: News) {
        if self.tell.send(n).is_err() {
            self.ended = true;
        }
    }

    fn over(&self) -> bool {
        self.ended || self.stop.load(Ordering::Relaxed)
    }

    fn run(mut self) {
        let mut said_lost = false;
        while !self.over() {
            self.up = false;
            let mut was_up = false;
            let why = match Socket::open(&self.room, &self.stop) {
                Ok(mut s) => self.talk(&mut s, &mut was_up).err().unwrap_or_default(),
                Err(e) => e,
            };
            if self.over() {
                return;
            }
            if was_up || !said_lost {
                said_lost = true;
                self.tell(News::Lost(why));
            }
            let until = Instant::now() + Duration::from_secs(if was_up { 3 } else { 10 });
            while Instant::now() < until && !self.over() {
                std::thread::sleep(POLL);
            }
        }
    }

    /// One connection, to its end.
    fn talk(&mut self, s: &mut Socket, was_up: &mut bool) -> Result<(), String> {
        let mut heard = Instant::now();
        while !self.over() {
            for text in s.poll(&mut heard)? {
                let v: Value = serde_json::from_str(&text).map_err(|_| "the room sent something that isn't JSON".to_string())?;
                for m in v.as_array().map_or(&[][..], |a| a) {
                    self.hear(s, m)?;
                    if self.over() {
                        return Ok(());
                    }
                }
            }
            *was_up |= self.up;
            if heard.elapsed() > SILENCE {
                return Err("the room went silent".into());
            }
            let (mut found, mut goal) = (Vec::new(), false);
            loop {
                match self.asked.try_recv() {
                    Ok(Ask::Found(l)) => {
                        if self.found.insert(l) {
                            found.push(l);
                        }
                    }
                    Ok(Ask::Goal) => {
                        goal |= !self.goal;
                        self.goal = true;
                    }
                    Err(TryRecvError::Empty) => break,
                    Err(TryRecvError::Disconnected) => return Ok(()),
                }
            }
            if self.up {
                if !found.is_empty() {
                    s.say(json!({"cmd": "LocationChecks", "locations": found}))?;
                }
                if goal {
                    s.say(json!({"cmd": "StatusUpdate", "status": 30}))?;
                }
            }
        }
        Ok(())
    }

    fn hear(&mut self, s: &mut Socket, m: &Value) -> Result<(), String> {
        match m["cmd"].as_str().unwrap_or("") {
            "RoomInfo" => {
                self.seed = m["seed_name"].as_str().unwrap_or("").to_string();
                let games: Vec<String> = m["games"].as_array().into_iter().flatten().filter_map(|g| g.as_str().map(str::to_string)).collect();
                if self.slot.is_none() {
                    let n = News::Room { seed: self.seed.clone(), password: m["password"].as_bool().unwrap_or(false), aura: games.iter().any(|g| g == GAME) };
                    self.tell(n);
                    self.ended = true;
                    return Ok(());
                }
                // the names no other slot's connection has brought yet
                let sums = &m["datapackage_checksums"];
                let ask: Vec<&String> = {
                    let names = self.room.names.lock().unwrap_or_else(|e| e.into_inner());
                    games.iter().filter(|g| names.get(*g).is_none_or(|n| n.checksum != sums[g.as_str()].as_str().unwrap_or(""))).collect()
                };
                if ask.is_empty() {
                    self.join(s)
                } else {
                    s.say(json!({"cmd": "GetDataPackage", "games": ask}))
                }
            }
            "DataPackage" => {
                {
                    let mut names = self.room.names.lock().unwrap_or_else(|e| e.into_inner());
                    for (game, data) in m["data"]["games"].as_object().into_iter().flatten() {
                        let by_id = |key: &str| data[key].as_object().into_iter().flatten().filter_map(|(n, id)| Some((id.as_i64()?, n.clone()))).collect();
                        names.insert(game.clone(), Names { checksum: data["checksum"].as_str().unwrap_or("").into(), items: by_id("item_name_to_id"), locations: by_id("location_name_to_id") });
                    }
                }
                self.join(s)
            }
            "ConnectionRefused" => {
                let why: Vec<&str> = m["errors"].as_array().into_iter().flatten().filter_map(Value::as_str).collect();
                let is = |e| why.contains(&e);
                let r = if is("InvalidSlot") {
                    Refusal::Slot
                } else if is("InvalidPassword") {
                    Refusal::Password
                } else if is("InvalidGame") {
                    Refusal::Game
                } else if is("IncompatibleVersion") {
                    Refusal::Version
                } else {
                    Refusal::Other
                };
                let why = why.join(", ");
                self.tell(News::Refused(r, why));
                self.ended = true;
                Ok(())
            }
            "Connected" => {
                let ids = |key: &str| m[key].as_array().into_iter().flatten().filter_map(Value::as_i64).collect::<BTreeSet<i64>>();
                self.me = m["slot"].as_i64().unwrap_or(0);
                for p in m["players"].as_array().into_iter().flatten() {
                    if let (Some(slot), Some(name)) = (p["slot"].as_i64(), p["alias"].as_str()) {
                        self.players.insert(slot, name.to_string());
                    }
                }
                for (slot, info) in m["slot_info"].as_object().into_iter().flatten() {
                    if let (Ok(slot), Some(game)) = (slot.parse(), info["game"].as_str()) {
                        self.games.insert(slot, game.to_string());
                    }
                }
                let found = ids("checked_locations");
                let locations: BTreeSet<i64> = ids("missing_locations").union(&found).copied().collect();
                let data = m["slot_data"].as_object().into_iter().flatten().filter_map(|(k, v)| Some((k.clone(), v.as_i64()?))).collect();
                s.say(json!({"cmd": "LocationScouts", "locations": locations, "create_as_hint": 0}))?;
                // what was found while the room was away, or as the last connection ended
                let again: Vec<i64> = self.found.difference(&found).copied().collect();
                if !again.is_empty() {
                    s.say(json!({"cmd": "LocationChecks", "locations": again}))?;
                }
                if self.goal {
                    s.say(json!({"cmd": "StatusUpdate", "status": 30}))?;
                }
                self.up = true;
                let n = News::Connected { seed: self.seed.clone(), slot: self.me, locations, found, data };
                self.tell(n);
                Ok(())
            }
            "ReceivedItems" => {
                let index = m["index"].as_u64().unwrap_or(0) as usize;
                if index != 0 && index != self.received {
                    return s.say(json!({"cmd": "Sync"})); // (a gap: the whole list again)
                }
                let items: Vec<Item> = m["items"].as_array().into_iter().flatten().map(|it| {
                    let id = it["item"].as_i64().unwrap_or(0);
                    Item { id, from: self.player(it["player"].as_i64().unwrap_or(0)), name: self.item_name(self.me, id) }
                }).collect();
                self.received = index + items.len();
                self.tell(News::Items { index, items });
                Ok(())
            }
            "LocationInfo" => {
                let placed = m["locations"].as_array().into_iter().flatten().filter_map(|it| {
                    let owner = it["player"].as_i64()?;
                    Some((it["location"].as_i64()?, (self.item_name(owner, it["item"].as_i64()?), (owner != self.me).then(|| self.player(owner)))))
                }).collect();
                self.tell(News::Placed(placed));
                Ok(())
            }
            "PrintJSON" => {
                let text = self.line(&m["data"]);
                self.tell(News::Said(text));
                Ok(())
            }
            _ => Ok(()),
        }
    }

    fn join(&mut self, s: &mut Socket) -> Result<(), String> {
        let mut id = [0u8; 16];
        getrandom::fill(&mut id).map_err(|_| "no random numbers".to_string())?;
        s.say(json!({
            "cmd": "Connect", "game": GAME, "name": self.slot, "password": self.room.password.0, "uuid": super::hex(&id),
            "version": {"major": 0, "minor": 6, "build": 0, "class": "Version"},
            "items_handling": 0b111, "tags": [], "slot_data": true,
        }))
    }

    /// (slot 0 is the room itself: a starting inventory, an item it gives by hand)
    fn player(&self, slot: i64) -> String {
        self.players.get(&slot).cloned().unwrap_or_else(|| if slot == 0 { "Archipelago".into() } else { format!("Player {slot}") })
    }

    fn named(&self, owner: i64, id: i64, of: fn(&Names) -> &BTreeMap<i64, String>) -> String {
        let names = self.room.names.lock().unwrap_or_else(|e| e.into_inner());
        self.games.get(&owner).and_then(|g| names.get(g)).and_then(|n| of(n).get(&id)).cloned().unwrap_or_else(|| format!("#{id}"))
    }

    fn item_name(&self, owner: i64, id: i64) -> String {
        self.named(owner, id, |n| &n.items)
    }

    fn line(&self, data: &Value) -> String {
        data.as_array().into_iter().flatten().map(|p| {
            let text = p["text"].as_str().unwrap_or("");
            let owner = p["player"].as_i64().unwrap_or(self.me);
            match (p["type"].as_str().unwrap_or(""), text.parse()) {
                ("player_id", Ok(n)) => self.player(n),
                ("item_id", Ok(n)) => self.item_name(owner, n),
                ("location_id", Ok(n)) => self.named(owner, n, |n| &n.locations),
                _ => text.to_string(),
            }
        }).collect()
    }
}

/// A WebSocket to the room, the client's side.
struct Socket {
    wire: Wire,
    /// Read and not taken yet; the message whose frames are coming.
    got: Vec<u8>,
    message: Vec<u8>,
}

impl Socket {
    fn open(room: &Room, stop: &AtomicBool) -> Result<Socket, String> {
        let a = &room.address;
        if a.secure != Some(false) {
            let tcp = Socket::reach(a, stop)?;
            let stopped = || stop.load(Ordering::Relaxed);
            let why = match Wire::secure(tcp, &a.host, room.tls()?, Instant::now() + CONNECT, stopped) {
                // (what answers in TLS is spoken to in TLS, whatever it says then)
                Ok(wire) => return Socket::greet(wire, a),
                Err(tls::Failed::Distrusted(why)) => return Err(format!("{a}: {why}")),
                Err(tls::Failed::Other(why)) => why,
            };
            if a.secure == Some(true) {
                return Err(format!("{a} has no secure connection ({why})"));
            }
        }
        Socket::greet(Wire::Plain(Socket::reach(a, stop)?), a)
    }

    /// The room's computer, on the first of its addresses that answers.
    fn reach(a: &Address, stop: &AtomicBool) -> Result<TcpStream, String> {
        let mut why = format!("no computer is called {}", a.host);
        let places = (a.host.as_str(), a.port).to_socket_addrs().map_err(|_| why.clone())?;
        for at in places {
            if stop.load(Ordering::Relaxed) {
                return Err(String::new());
            }
            let tcp = TcpStream::connect_timeout(&at, CONNECT).and_then(|tcp| {
                tcp.set_nodelay(true)?;
                tcp.set_write_timeout(Some(CONNECT))?;
                tcp.set_read_timeout(Some(POLL))?;
                Ok(tcp)
            });
            match tcp {
                Ok(tcp) => return Ok(tcp),
                Err(e) => why = format!("{a} doesn't answer ({e})"),
            }
        }
        Err(why)
    }

    fn greet(wire: Wire, a: &Address) -> Result<Socket, String> {
        let mut key = [0u8; 16];
        getrandom::fill(&mut key).map_err(|_| "no random numbers".to_string())?;
        let key = imoq_net::base64(&key);
        let mut s = Socket { wire, got: Vec::new(), message: Vec::new() };
        s.wire.write_all(format!("GET / HTTP/1.1\r\nHost: {}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n", a.authority()).as_bytes()).map_err(|e| format!("{a}: {e}"))?;
        let until = Instant::now() + CONNECT;
        let end = loop {
            if let Some(i) = s.got.windows(4).position(|w| w == b"\r\n\r\n") {
                break i;
            }
            if s.got.len() > 16 << 10 || Instant::now() > until {
                return Err(format!("{a} isn't an Archipelago room"));
            }
            s.read().map_err(|_| match a.secure {
                Some(false) => format!("{a} isn't an Archipelago room on a plain connection (try wss:// for a secure one)"),
                _ => format!("{a} isn't an Archipelago room"),
            })?;
        };
        let head = String::from_utf8_lossy(&s.got[..end]).into_owned();
        s.got.drain(..end + 4);
        let accept = imoq_net::base64(&imoq_net::sha1(format!("{key}258EAFA5-E914-47DA-95CA-C5AB0DC85B11").as_bytes()));
        let mut lines = head.split("\r\n");
        let upgraded = lines.next().is_some_and(|l| l.split(' ').nth(1) == Some("101"));
        let answered = lines.filter_map(|l| l.split_once(':')).any(|(k, v)| k.eq_ignore_ascii_case("sec-websocket-accept") && v.trim() == accept);
        if upgraded && answered { Ok(s) } else { Err(format!("{a} isn't an Archipelago room")) }
    }

    /// Reads what has come, waiting `POLL` at most. Whether anything did.
    fn read(&mut self) -> Result<bool, String> {
        let mut b = [0u8; 16 << 10];
        match self.wire.read(&mut b) {
            Ok(0) => Err("the room closed the connection".into()),
            Ok(n) => {
                self.got.extend_from_slice(&b[..n]);
                Ok(true)
            }
            Err(e) if tls::waiting(&e) => Ok(false),
            Err(e) => Err(format!("the connection to the room broke ({e})")),
        }
    }

    /// The whole messages that have come; pings are answered.
    fn poll(&mut self, heard: &mut Instant) -> Result<Vec<String>, String> {
        if self.read()? {
            *heard = Instant::now();
        }
        let mut out = Vec::new();
        let mut at = 0;
        while let Some((fin, op, from, to)) = frame(&self.got[at..])? {
            let payload = &self.got[at + from..at + to];
            match op {
                0..=2 => {
                    if self.message.len() + payload.len() > MOST {
                        return Err("the room sent a message too long".into());
                    }
                    self.message.extend_from_slice(payload);
                    if fin {
                        out.push(String::from_utf8(std::mem::take(&mut self.message)).map_err(|_| "the room sent something that isn't text".to_string())?);
                    }
                }
                8 => return Err("the room closed the connection".into()),
                9 => {
                    let pong = payload.to_vec();
                    self.send(10, &pong)?;
                }
                _ => {}
            }
            at += to;
        }
        self.got.drain(..at);
        Ok(out)
    }

    fn say(&mut self, command: Value) -> Result<(), String> {
        self.send(1, Value::Array(vec![command]).to_string().as_bytes())
    }

    /// A client's frame: masked, as it must be.
    fn send(&mut self, op: u8, payload: &[u8]) -> Result<(), String> {
        let mut mask = [0u8; 4];
        getrandom::fill(&mut mask).map_err(|_| "no random numbers".to_string())?;
        let mut b = vec![0x80 | op];
        match payload.len() {
            n if n < 126 => b.push(0x80 | n as u8),
            n if n < 65536 => {
                b.push(0x80 | 126);
                b.extend_from_slice(&(n as u16).to_be_bytes());
            }
            n => {
                b.push(0x80 | 127);
                b.extend_from_slice(&(n as u64).to_be_bytes());
            }
        }
        b.extend_from_slice(&mask);
        b.extend(payload.iter().enumerate().map(|(i, x)| x ^ mask[i % 4]));
        self.wire.write_all(&b).map_err(|e| format!("the connection to the room broke ({e})"))
    }
}

/// The frame `b` starts with, once all of it is there: the last of its message, its kind, and where
/// its payload is.
fn frame(b: &[u8]) -> Result<Option<(bool, u8, usize, usize)>, String> {
    if b.len() < 2 {
        return Ok(None);
    }
    if b[0] & 0x70 != 0 || b[1] & 0x80 != 0 {
        return Err("the room sent a frame that can't be read".into());
    }
    let (len, from) = match b[1] {
        126 if b.len() >= 4 => (u16::from_be_bytes([b[2], b[3]]) as u64, 4),
        127 if b.len() >= 10 => (u64::from_be_bytes(b[2..10].try_into().unwrap()), 10),
        126 | 127 => return Ok(None),
        n => (n as u64, 2),
    };
    if len > MOST as u64 {
        return Err("the room sent a message too long".into());
    }
    let to = from + len as usize;
    Ok((b.len() >= to).then_some((b[0] & 0x80 != 0, b[0] & 0x0F, from, to)))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::{Read, Write};
    use std::net::TcpListener;

    fn wait<T>(link: &Link, mut want: impl FnMut(News) -> Option<T>) -> T {
        let until = Instant::now() + Duration::from_secs(20);
        while Instant::now() < until {
            match link.next() {
                Some(n) => {
                    if let Some(t) = want(n) {
                        return t;
                    }
                }
                None => std::thread::sleep(Duration::from_millis(5)),
            }
        }
        panic!("the room's connection said nothing of it")
    }

    /// A stand-in room's side of a connection.
    struct End {
        tcp: TcpStream,
        got: Vec<u8>,
    }

    impl End {
        fn take(l: &TcpListener) -> End {
            let (mut tcp, _) = l.accept().unwrap();
            tcp.set_read_timeout(Some(Duration::from_secs(20))).unwrap();
            let (mut head, mut b) = (Vec::new(), [0u8; 1]);
            while !head.ends_with(b"\r\n\r\n") {
                tcp.read_exact(&mut b).unwrap();
                head.push(b[0]);
            }
            let head = String::from_utf8(head).unwrap();
            let key = head.lines().find_map(|l| l.strip_prefix("Sec-WebSocket-Key: ")).unwrap();
            let accept = imoq_net::base64(&imoq_net::sha1(format!("{key}258EAFA5-E914-47DA-95CA-C5AB0DC85B11").as_bytes()));
            write!(tcp, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nsec-websocket-accept: {accept}\r\n\r\n").unwrap();
            End { tcp, got: Vec::new() }
        }

        fn frame(&mut self, first: u8, payload: &[u8]) {
            let mut b = vec![first, 127];
            b.extend_from_slice(&(payload.len() as u64).to_be_bytes());
            b.extend_from_slice(payload);
            self.tcp.write_all(&b).unwrap();
        }

        fn say(&mut self, v: Value) {
            self.frame(0x81, v.to_string().as_bytes());
        }

        /// The next frame: its kind and payload.
        fn next(&mut self) -> (u8, Vec<u8>) {
            let mut h = [0u8; 2];
            self.tcp.read_exact(&mut h).unwrap();
            assert!(h[1] & 0x80 != 0, "a client masks");
            let n = match h[1] & 0x7F {
                126 => {
                    let mut l = [0u8; 2];
                    self.tcp.read_exact(&mut l).unwrap();
                    u16::from_be_bytes(l) as usize
                }
                n => n as usize,
            };
            let mut mask = [0u8; 4];
            self.tcp.read_exact(&mut mask).unwrap();
            self.got.resize(n, 0);
            self.tcp.read_exact(&mut self.got).unwrap();
            (h[0] & 0x0F, self.got.iter().enumerate().map(|(i, x)| x ^ mask[i % 4]).collect())
        }

        fn hear(&mut self, cmd: &str) -> Value {
            loop {
                let (op, b) = self.next();
                if op != 1 {
                    continue;
                }
                let v: Value = serde_json::from_slice(&b).unwrap();
                if v[0]["cmd"] == cmd {
                    return v[0].clone();
                }
            }
        }

        fn welcome(&mut self, names_known: bool) {
            self.say(json!([{"cmd": "RoomInfo", "seed_name": "S1", "games": ["Aura"], "password": true, "datapackage_checksums": {"Aura": "x"}}]));
            if !names_known {
                self.hear("GetDataPackage");
                self.say(json!([{"cmd": "DataPackage", "data": {"games": {"Aura": {"checksum": "x", "item_name_to_id": {"Virus Core P": 15016}, "location_name_to_id": {"A gift": 103015016}}}}}]));
            }
            let c = self.hear("Connect");
            assert_eq!((c["name"].as_str(), c["password"].as_str()), (Some("Kite"), Some("secret")));
            self.say(json!([{"cmd": "Connected", "slot": 1, "missing_locations": [103015016, 5], "checked_locations": [6], "players": [{"slot": 1, "alias": "Kite"}, {"slot": 2, "alias": "Mia"}],
                "slot_info": {"1": {"game": "Aura"}, "2": {"game": "Other"}}, "slot_data": {"ending_group": 116, "words": "x"}}]));
        }
    }

    fn room(l: &TcpListener) -> Room {
        Room::new(Address::parse(&format!("ws://127.0.0.1:{}", l.local_addr().unwrap().port())).unwrap(), Password("secret".into()), None)
    }

    #[test]
    fn addresses() {
        let a = |s| Address::parse(s).map(|a| (a.to_string(), a.secure));
        assert_eq!(a("archipelago.gg:38281"), Some(("archipelago.gg:38281".into(), None)));
        assert_eq!(a(" wss://archipelago.gg:50000/ "), Some(("archipelago.gg:50000".into(), Some(true))));
        assert_eq!(a("ws://localhost"), Some(("localhost:38281".into(), Some(false))));
        assert_eq!(a("[::1]:5"), Some(("[::1]:5".into(), None)));
        for bad in ["", "ws://", ":5", "a:b", "a:0", "a:99999", "a b", "a/b", "a\r\nX: y", "::1", "http://a"] {
            assert_eq!(a(bad), None, "{bad:?}");
        }
        assert_eq!(format!("{:?}", Password("secret".into())), "(set)");
    }

    #[test]
    fn a_slot_joins_hears_its_items_and_tells_its_finds() {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let link = room(&l).open("Kite");
        let mut e = End::take(&l);
        e.welcome(false);
        let (locations, found, data) = wait(&link, |n| if let News::Connected { locations, found, data, .. } = n { Some((locations, found, data)) } else { None });
        assert_eq!((locations.len(), found, data), (3, [6].into(), [("ending_group".to_string(), 116)].into()));
        // in two frames, a ping between them
        let text = json!([{"cmd": "ReceivedItems", "index": 0, "items": [{"item": 15016, "location": 9, "player": 2, "flags": 1}]}]).to_string();
        e.frame(0x01, &text.as_bytes()[..20]);
        e.frame(0x89, b"hi");
        e.frame(0x80, &text.as_bytes()[20..]);
        let items = wait(&link, |n| if let News::Items { index: 0, items } = n { Some(items) } else { None });
        assert_eq!(items, [Item { id: 15016, from: "Mia".into(), name: "Virus Core P".into() }]);
        loop {
            if let (10, b) = e.next() {
                assert_eq!(b, b"hi");
                break;
            }
        }
        // a gap: the whole list is asked for
        e.say(json!([{"cmd": "ReceivedItems", "index": 7, "items": []}]));
        e.hear("Sync");
        e.say(json!([{"cmd": "LocationInfo", "locations": [{"item": 15016, "location": 5, "player": 1}, {"item": 3, "location": 6, "player": 2}]}]));
        let placed = wait(&link, |n| if let News::Placed(p) = n { Some(p) } else { None });
        assert_eq!(placed[&5], ("Virus Core P".to_string(), None));
        assert_eq!(placed[&6], ("#3".to_string(), Some("Mia".to_string())));
        link.found(5);
        link.found(5);
        assert_eq!(e.hear("LocationChecks")["locations"], json!([5]));
        link.goal();
        assert_eq!(e.hear("StatusUpdate")["status"], 30);
    }

    #[test]
    fn what_was_found_while_the_room_was_away_is_told_when_its_back() {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let link = room(&l).open("Kite");
        let mut e = End::take(&l);
        e.welcome(false);
        wait(&link, |n| matches!(n, News::Connected { .. }).then_some(()));
        drop(e);
        wait(&link, |n| matches!(n, News::Lost(_)).then_some(()));
        link.found(103015016);
        link.goal();
        let mut e = End::take(&l);
        e.welcome(true); // (the names are known: not asked for again)
        assert_eq!(e.hear("LocationChecks")["locations"], json!([103015016]));
        e.hear("StatusUpdate");
    }

    #[test]
    fn a_refused_slot_ends_and_a_dead_room_is_said_once() {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let link = room(&l).open("Nobody");
        let mut e = End::take(&l);
        e.say(json!([{"cmd": "RoomInfo", "seed_name": "S1", "games": []}]));
        e.hear("Connect");
        e.say(json!([{"cmd": "ConnectionRefused", "errors": ["InvalidSlot"]}]));
        assert_eq!(wait(&link, |n| if let News::Refused(r, _) = n { Some(r) } else { None }), Refusal::Slot);
        drop(l);
        let dead = Room::new(Address::parse("ws://127.0.0.1:1").unwrap(), Password::default(), None).open("Kite");
        let began = Instant::now();
        dead.found(1);
        assert!(began.elapsed() < Duration::from_millis(100));
        wait(&dead, |n| matches!(n, News::Lost(_)).then_some(()));
    }

    #[test]
    fn a_secure_room_is_never_spoken_to_plainly() {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let link = Room::new(Address::parse(&format!("wss://{}", l.local_addr().unwrap())).unwrap(), Password("secret".into()), None).open("Kite");
        let (mut tcp, _) = l.accept().unwrap();
        let mut b = [0u8; 1024];
        let n = tcp.read(&mut b).unwrap();
        assert_eq!((b[0], b[1]), (0x16, 3), "a TLS handshake");
        assert!(!b[..n].windows(3).any(|w| w == b"GET"));
        tcp.write_all(b"HTTP/1.1 400 Bad Request\r\n\r\n").unwrap();
        assert!(wait(&link, |n| if let News::Lost(w) = n { Some(w) } else { None }).contains("no secure connection"));
        assert!(tls::config(Some(std::path::Path::new("/no/such/file.pem"))).unwrap_err().starts_with("archipelago-ca"));
    }

    /// Against a real room: IMOQ_AP_ROOM=ws://127.0.0.1:PORT, IMOQ_AP_SLOT=name (a fresh room each run),
    /// IMOQ_AP_CA=its certificate, IMOQ_AP_PASSWORD.
    #[test]
    fn a_real_room() {
        let (Ok(at), Ok(slot)) = (std::env::var("IMOQ_AP_ROOM"), std::env::var("IMOQ_AP_SLOT")) else { return };
        let room = Room::new(Address::parse(&at).unwrap(), Password(std::env::var("IMOQ_AP_PASSWORD").unwrap_or_default()), std::env::var_os("IMOQ_AP_CA").map(Into::into));
        let (seed, aura) = wait(&room.probe(), |n| if let News::Room { seed, aura, .. } = n { Some((seed, aura)) } else { None });
        assert!(aura);
        let link = room.open(&slot);
        let (seed2, locations, before, data) = wait(&link, |n| if let News::Connected { seed, locations, found, data, .. } = n { Some((seed, locations, found, data)) } else { None });
        assert_eq!(seed, seed2);
        let mut placed = wait(&link, |n| if let News::Placed(p) = n { Some(p) } else { None });
        assert_eq!(placed.len(), locations.len());
        assert!(placed.values().all(|(n, _)| !n.starts_with('#')), "every item has its name");
        println!("seed {seed}, {} locations, {} found before, slot data {data:?}", locations.len(), before.len());
        placed.retain(|l, (_, owner)| owner.is_none() && !before.contains(l));
        let (&at, (name, _)) = placed.iter().next().expect("an own item");
        link.found(at);
        wait(&link, |n| matches!(&n, News::Items { items, .. } if items.iter().any(|i| i.name == *name)).then_some(()));
        println!("found {at}: {name} came back");
        // another connection of the slot sees the find, and refusals say why
        let again = wait(&room.open(&slot), |n| if let News::Connected { found, .. } = n { Some(found) } else { None });
        assert!(again.contains(&at));
        assert_eq!(wait(&room.open("NoSuchSlot"), |n| if let News::Refused(r, _) = n { Some(r) } else { None }), Refusal::Slot);
    }
}
