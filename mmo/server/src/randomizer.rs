//! The randomizer API (docs/randomizer-api.md): an outside program, such as an Archipelago client,
//! follows one player's progress over a WebSocket of its own, in JSON. Phase 1: the connection,
//! the binding of a save to a seed, and the save's state with its changes.
//!
//! What the server's story knows (events, Word Lists, key items, the volume) comes from there; the
//! rest (counters, kills, Kite) the player's game reports (kRandomizer), and only while a program
//! is connected. The binding is kept in the player's save, so their game keeps it, and asks them.
//!
//! Only on the player's own server so far (`--hosted`), whose first player from this machine is
//! the one a program works with. A server for others needs a token each, which isn't made yet.
use super::*;
use imoq_data::story::field as at;
use imoq_net::{Heard, Programs};
use serde_json::{json, Map, Value};
use std::net::SocketAddr;

const API: i64 = 1;
const PATH: &str = "/randomizer";
/// Connections at once: one is in use, the others on their way in or out.
const MOST: usize = 8;
/// How often what changed is looked for.
const LOOK_FRAMES: u64 = FRAMES_PER_SECOND as u64 / 4;
/// How long a hello waits for the player's game to say what save is in play.
const REPORT_FRAMES: u64 = 2 * FRAMES_PER_SECOND as u64;
/// Bytes in a world's, seed's or slot's name (the save keeps them), and the program's own.
pub const NAME_MOST: usize = 64;

const REPLACED: u16 = 4001;
const REFUSED: u16 = 1008;

/// What its game last reported of a player's save (`proto::parse_randomizer_report`).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Report {
    /// Which save shown to the server this is of; 0: none in play.
    pub save: u32,
    pub place: u8,
    pub server: i8,
    pub level: i16,
    pub class: u8,
    pub gp: i32,
    /// -1: the party's leader's story is in the game, their Infection with it.
    pub infection: i16,
    /// Since the binding.
    pub counters: [i32; 9],
    pub applied: u32,
    /// (as their game sends it)
    pub name: String,
    /// World, seed and slot; empty: bound to none.
    pub bound: [String; 3],
}

/// One player's side.
#[derive(Default)]
pub struct Player {
    report: Report,
    /// It has reported since it was told to.
    heard: bool,
    kills: Vec<u8>,
}

struct Client {
    id: SocketAddr,
    /// The frame it said hello, and that message's number, until it's answered.
    hello: Option<(u64, Value)>,
    name: String,
    /// World, seed, slot.
    seed: [String; 3],
    /// The save it was last told of, and that save's number.
    save: Option<(Value, u32)>,
    /// What it was last told of the state.
    state: Option<Value>,
}

/// A question put to the player: its number, whose, and the message that asked for it.
struct Asked {
    number: u16,
    client: SocketAddr,
    re: Value,
}

pub struct Api {
    ws: Programs,
    clients: Vec<Client>,
    /// The player programs work with, and whether their game was told to report.
    player: Option<Peer>,
    reporting: bool,
    asked: Option<Asked>,
    next: u16,
    aura: String,
}

impl Api {
    #[cfg(test)]
    pub fn at(&self) -> SocketAddr {
        self.ws.local_addr().unwrap()
    }

    fn error(&mut self, to: SocketAddr, re: &Value, code: &str, message: &str) {
        self.say(to, re, json!({ "type": "error", "code": code, "message": message }));
    }

    /// A message, with the number of the one it answers.
    fn say(&mut self, to: SocketAddr, re: &Value, mut m: Value) {
        if !re.is_null() {
            m["re"] = re.clone();
        }
        self.ws.send(to, &m.to_string());
    }

    fn client(&mut self, id: SocketAddr) -> Option<&mut Client> {
        self.clients.iter_mut().find(|c| c.id == id)
    }
}

/// A name a message gives, of a length the save can keep.
fn name(m: &Value, key: &str) -> Result<String, String> {
    match m[key].as_str() {
        Some(s) if !s.is_empty() && s.len() <= NAME_MOST => Ok(s.to_string()),
        Some(_) => Err(format!("{key} must be 1 to {NAME_MOST} bytes")),
        None => Err(format!("{key} must be text")),
    }
}

fn server_name(n: usize) -> Option<&'static str> {
    ["delta", "theta", "lambda", "sigma", "omega"].get(n).copied()
}

/// What of `new` differs from `old`, as `changed` has it: an object's entries on their own (null for
/// one that's gone), anything else whole.
fn changes(old: &Value, new: &Value) -> Map<String, Value> {
    let mut out = Map::new();
    let empty = Map::new();
    let (old, new) = (old.as_object().unwrap_or(&empty), new.as_object().unwrap_or(&empty));
    for (k, v) in new.iter().filter(|(k, v)| old.get(*k) != Some(*v)) {
        let entries = |v: &Value| v.as_object().cloned();
        match (old.get(k).and_then(entries), entries(v)) {
            (Some(a), Some(b)) => {
                let mut part: Map<String, Value> = b.iter().filter(|(e, x)| a.get(*e) != Some(*x)).map(|(e, x)| (e.clone(), x.clone())).collect();
                part.extend(a.keys().filter(|e| !b.contains_key(*e)).map(|e| (e.clone(), Value::Null)));
                out.insert(k.clone(), part.into());
            }
            _ => {
                out.insert(k.clone(), v.clone());
            }
        }
    }
    out
}

/// The whole state of a save.
fn state(p: &Player, story: &Story) -> Value {
    let r = &p.report;
    let entries = |list: Vec<(i32, Value)>| Value::Object(list.into_iter().map(|(k, v)| (k.to_string(), v)).collect());
    let area = ["none", "desktop", "town", "field", "dungeon"].get(r.place as usize).unwrap_or(&"none");
    let mut place = json!({ "area": area });
    if let (2..=4, Some(s)) = (r.place, usize::try_from(r.server).ok().and_then(server_name)) {
        place["server"] = s.into();
    }
    let class = ["Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster"].get(r.class as usize);
    let infection = if r.infection < 0 { story.i16_at(at::EROSION) } else { r.infection };
    let names = ["areas", "portals", "fields_cleared", "dungeons_cleared", "chests", "breakables", "symbols", "statues", "data_drains"];
    let counters: Map<String, Value> = names.iter().zip(r.counters).map(|(n, c)| (n.to_string(), c.into())).collect();
    let kills = p.kills.iter().enumerate().filter(|(_, &n)| n > 0).map(|(i, &n)| (i as i32, n.into())).collect();
    let keys = (0..story.key_item_count() as i32).map(|i| (i, story.key_item(i))).filter(|k| k.1 > 0).map(|(i, n)| (i, n.into())).collect();
    let events = story.event_groups().into_iter().map(|g| (g, story.event_bits(g).into())).collect();
    let areas: Map<String, Value> = (0..5).map(|s| (server_name(s).unwrap_or_default().to_string(), story.gate_areas(s).into())).collect();
    json!({
        "applied": r.applied,
        "place": place,
        "kite": { "level": r.level, "class": class, "gp": r.gp, "infection": infection },
        "counters": counters,
        "events": entries(events),
        "kills": entries(kills),
        "areas_received": areas,
        "key_items": entries(keys),
        "bought": [],
        "traded": [],
    })
}

impl Server {
    pub(super) fn start_randomizer(&mut self) {
        let Some(port) = self.args.randomizer_api else { return };
        if !self.args.hosted {
            return log("randomizer: not on: only a player's own server has it so far (the game starts it when hosting)");
        }
        let at = SocketAddr::from((self.args.randomizer_bind, port));
        match Programs::listen(at, PATH, MOST).and_then(|ws| Ok((ws.local_addr()?, ws))) {
            Ok((at, ws)) => {
                log(&format!("randomizer: programs connect to ws://{at}{PATH}"));
                if !at.ip().is_loopback() {
                    log("randomizer: other machines can reach it, and whoever does can read the player's progress");
                }
                let aura = update::installed_version(&self.updates.dir).map_or("unpackaged".into(), |v| update::short(&v).to_string());
                self.randomizer = Some(Api { ws, clients: Vec::new(), player: None, reporting: false, asked: None, next: 0, aura });
            }
            Err(e) => log(&format!("randomizer: not on: can't listen on {at}: {e}")),
        }
    }

    /// Someone joined: the first from this machine is the player whose server this is.
    pub(super) fn randomizer_joined(&mut self, peer: Peer) {
        let here = self.host.address(peer).is_some_and(|a| a.to_canonical().is_loopback());
        if let Some(r) = self.randomizer.as_mut().filter(|r| here && r.player.is_none()) {
            r.player = Some(peer);
            r.reporting = false;
        }
    }

    pub(super) fn randomizer_left(&mut self, peer: Peer) {
        if let Some(r) = self.randomizer.as_mut().filter(|r| r.player == Some(peer)) {
            r.player = None;
            r.reporting = false;
        }
    }

    /// kRandomizer from a player's game.
    pub(super) fn randomizer_told(&mut self, peer: Peer, d: &[u8]) {
        if self.randomizer.as_ref().is_none_or(|r| r.player != Some(peer)) {
            return;
        }
        let Some(c) = self.conns.get_mut(&peer) else { return };
        match d.get(1) {
            Some(&proto::RANDOMIZER_REPORT) => {
                if let Some(r) = proto::parse_randomizer_report(d) {
                    c.randomizer.report = r;
                    c.randomizer.heard = true;
                }
            }
            Some(&proto::RANDOMIZER_KILLS) => {
                if let Some((first, total, part)) = proto::parse_randomizer_kills(d) {
                    let kills = &mut c.randomizer.kills;
                    kills.resize(total, 0);
                    kills[first..first + part.len()].copy_from_slice(part);
                }
            }
            Some(&proto::RANDOMIZER_ANSWER) if d.len() == 5 => self.randomizer_answered(u16::from_le_bytes([d[2], d[3]]), d[4]),
            _ => {}
        }
    }

    /// The save programs work with now, and how it stands to `seed`; the number of that save (0 none).
    fn randomizer_save(&self, seed: &[String; 3]) -> (Value, u32) {
        let peer = self.randomizer.as_ref().and_then(|r| r.player);
        let found = peer.and_then(|p| Some((&self.conns.get(&p)?.randomizer.report, &self.stories.get(&p)?.runner.story)));
        let Some((r, story)) = found.filter(|(r, _)| r.save != 0) else { return (json!({ "status": "none" }), 0) };
        let status = match &r.bound {
            b if b == seed => "bound",
            b if b.iter().all(|s| s.is_empty()) => "unbound",
            _ => "other",
        };
        (json!({ "status": status, "character": r.name, "volume": story.volume() }), r.save)
    }

    /// The player answered whether a save is bound (2: their game was asking them already).
    fn randomizer_answered(&mut self, number: u16, answer: u8) {
        let Some(r) = &mut self.randomizer else { return };
        let Some(a) = r.asked.take_if(|a| a.number == number) else { return };
        let Some(seed) = r.client(a.client).map(|c| c.seed.clone()) else { return };
        // (their game reports the binding before it answers)
        let save = self.randomizer_save(&seed);
        let Some(r) = &mut self.randomizer else { return };
        if answer == 1 && save.0["status"] == "bound" {
            log(&format!("randomizer: the player's save is bound: {} seed {}, slot {}", seed[0], seed[1], seed[2]));
            r.say(a.client, &a.re, json!({ "type": "bound" }));
            if let Some(c) = r.client(a.client) {
                (c.save, c.state) = (Some(save), None); // (the state follows)
            }
        } else if answer == 2 {
            r.error(a.client, &a.re, "busy", "the player is being asked already");
        } else {
            r.error(a.client, &a.re, "declined", "the player said no");
        }
    }

    pub(super) fn randomizer_frame(&mut self) {
        let Some(r) = &mut self.randomizer else { return };
        for h in r.ws.poll() {
            match h {
                Heard::Text(from, text) => self.randomizer_heard(from, &text),
                Heard::Closed(who, why) => {
                    let Some(r) = &mut self.randomizer else { return };
                    if let Some(i) = r.clients.iter().position(|c| c.id == who) {
                        let c = r.clients.remove(i);
                        log(&format!("randomizer: {} gone ({why})", c.name));
                    }
                }
            }
        }
        let now = self.frame;
        let Some(r) = &mut self.randomizer else { return };
        let on = !r.clients.is_empty();
        if let Some(p) = r.player.filter(|_| r.reporting != on) {
            r.reporting = on;
            if !on {
                r.asked = None;
            }
            if let Some(c) = self.conns.get_mut(&p) {
                c.randomizer = Player::default(); // (their game sends all of it afresh)
            }
            self.send(p, &[proto::K_RANDOMIZER, proto::RANDOMIZER_ON, on as u8], true);
        }
        self.randomizer_welcome();
        if on && now % LOOK_FRAMES == 0 {
            self.randomizer_look();
        }
    }

    /// Tells the program what changed.
    fn randomizer_look(&mut self) {
        let Some((id, seed)) = self.randomizer.as_ref().and_then(|r| r.clients.iter().find(|c| c.hello.is_none()).map(|c| (c.id, c.seed.clone()))) else { return };
        let save = self.randomizer_save(&seed);
        let whole = (save.0["status"] == "bound").then(|| {
            let peer = self.randomizer.as_ref()?.player?;
            Some(state(&self.conns.get(&peer)?.randomizer, &self.stories.get(&peer)?.runner.story))
        });
        let Some(r) = &mut self.randomizer else { return };
        // (asked of a save that's no longer the one in play)
        let (none, null) = (save.1 == 0, Value::Null);
        if let Some(a) = r.asked.take_if(|_| none) {
            r.error(a.client, &a.re, "no_save", "the save was put away before the player answered");
        }
        let Some(c) = r.client(id) else { return };
        let was = c.save.replace(save.clone());
        if was.as_ref().is_none_or(|w| w.1 != save.1) {
            c.state = None;
        }
        let whole = whole.flatten();
        let before = std::mem::replace(&mut c.state, whole.clone());
        if was.as_ref() != Some(&save) {
            r.say(id, &null, json!({ "type": "save", "save": save.0 }));
        }
        let Some(mut m) = whole else { return };
        match before {
            None => m["type"] = "state".into(),
            Some(b) => {
                let c = changes(&b, &m);
                if c.is_empty() {
                    return;
                }
                m = c.into();
                m["type"] = "changed".into();
            }
        }
        r.say(id, &null, m);
    }

    fn randomizer_heard(&mut self, from: SocketAddr, text: &str) {
        let Some(r) = &mut self.randomizer else { return };
        let m: Value = match serde_json::from_str(text) {
            Ok(m @ Value::Object(_)) => m,
            _ => return r.error(from, &Value::Null, "bad_message", "not a JSON object"),
        };
        let re = if m["id"].is_i64() || m["id"].is_u64() { m["id"].clone() } else { Value::Null };
        let hello = r.client(from).map(|c| c.seed.clone());
        match (m["type"].as_str(), hello) {
            (None, _) => r.error(from, &re, "bad_message", "type must be text"),
            (Some("hello"), None) => self.randomizer_hello(from, &re, &m),
            (Some("hello"), Some(_)) => r.error(from, &re, "bad_message", "type: hello was said already"),
            (Some(_), None) => r.error(from, &re, "bad_message", "type: hello comes first"),
            (Some("bind"), Some(seed)) => self.randomizer_bind(from, &re, &m, &seed),
            (Some(t @ ("rules" | "give" | "message" | "stock")), Some(_)) => r.error(from, &re, "unsupported", &format!("{t} isn't in this build's features")),
            _ => {} // (a later API's)
        }
    }

    fn randomizer_hello(&mut self, from: SocketAddr, re: &Value, m: &Value) {
        let frame = self.frame;
        let Some(r) = &mut self.randomizer else { return };
        if m["api"].as_i64() != Some(API) {
            r.error(from, re, "api", &format!("this server speaks API {API}"));
            return r.ws.close(from, REFUSED);
        }
        let names = || Ok::<_, String>((name(m, "client")?, [name(m, "world")?, name(m, "seed")?, name(m, "slot")?]));
        let (client, seed) = match names() {
            Ok(n) => n,
            Err(why) => {
                r.error(from, re, "bad_message", &why);
                return r.ws.close(from, REFUSED);
            }
        };
        for c in std::mem::take(&mut r.clients) {
            r.ws.close(c.id, REPLACED); // (one for a player: the newest)
        }
        // (what a program says isn't ours: no line of its own in the log)
        let client: String = client.chars().map(|c| if c.is_control() { '?' } else { c }).collect();
        log(&format!("randomizer: {client} connected"));
        r.clients.push(Client { id: from, hello: Some((frame, re.clone())), name: client, seed, save: None, state: None });
    }

    /// Answers a hello, once the player's game has said what save is in play.
    fn randomizer_welcome(&mut self) {
        let Some((r, c)) = self.randomizer.as_ref().and_then(|r| Some((r, r.clients.iter().find(|c| c.hello.is_some())?))) else { return };
        let since = c.hello.as_ref().map_or(0, |h| h.0);
        let heard = r.player.and_then(|p| self.conns.get(&p)).is_none_or(|c| c.randomizer.heard);
        if !heard && self.frame < since + REPORT_FRAMES {
            return;
        }
        let (id, seed) = (c.id, c.seed.clone());
        let save = self.randomizer_save(&seed);
        let Some(r) = &mut self.randomizer else { return };
        let aura = r.aura.clone();
        let Some(c) = r.client(id) else { return };
        let re = c.hello.take().map_or(Value::Null, |h| h.1);
        c.save = Some(save.clone());
        r.say(id, &re, json!({ "type": "welcome", "api": API, "aura": aura, "save": save.0, "features": ["state"] }));
    }

    fn randomizer_bind(&mut self, from: SocketAddr, re: &Value, m: &Value, seed: &[String; 3]) {
        let save = self.randomizer_save(seed);
        let Some(r) = &mut self.randomizer else { return };
        // A binding is for good, and so is a start left out of it: nothing it asks for is skipped.
        let start = match &m["start"] {
            Value::Null => None,
            Value::Object(o) => o.iter().find(|(_, v)| !(v.is_null() || v.as_array().is_some_and(|a| a.is_empty()))).map(|(k, _)| k.clone()),
            _ => return r.error(from, re, "bad_message", "start must be an object"),
        };
        if let Some(k) = start {
            return r.error(from, re, "unsupported", &format!("start.{k} isn't in this build's features"));
        }
        match save.0["status"].as_str() {
            Some("bound") => return r.say(from, re, json!({ "type": "bound" })), // (its answer was lost, say)
            Some("unbound") => {}
            Some("other") => return r.error(from, re, "other_save", "this save is bound to another seed"),
            _ => return r.error(from, re, "no_save", "no save is in play"),
        }
        let Some(peer) = r.player else { return };
        if r.asked.is_some() {
            return r.error(from, re, "busy", "the player is being asked already");
        }
        let client = r.client(from).map(|c| c.name.clone()).unwrap_or_default();
        r.next = r.next.wrapping_add(1);
        r.asked = Some(Asked { number: r.next, client: from, re: re.clone() });
        let ask = proto::randomizer_ask(r.next, &[&client, &seed[0], &seed[1], &seed[2]]);
        self.send(peer, &ask, true);
    }
}
