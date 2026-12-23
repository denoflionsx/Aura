//! The randomizer API (docs/randomizer-api.md): an outside program, such as an Archipelago client,
//! follows one player's progress over a WebSocket of its own, in JSON, and gives them things. Built:
//! the connection, the binding of a save to a seed, the save's state with its changes (phase 1), and
//! gifts and lines to show (phase 2), rules: what the world locks (phase 3), and entries of its own
//! in the shops and trade lists (phase 4).
//! Rules and stock too are kept in the save, by their game, which holds to them with no program about.
//!
//! What the server's story knows (events, Word Lists, key items, the volume) comes from there; the
//! rest (counters, kills, Kite) the player's game reports (kRandomizer), and only while a program
//! is connected. The binding is kept in the player's save, so their game keeps it, and asks them.
//! So is how many of the seed's gifts the save has: their game takes each gift and counts it in one
//! go, and the count it reports is how the server knows what it took (their bag's and story's checks).
//!
//! Only on the player's own server so far (`--hosted`), whose first player from this machine is
//! the one a program works with. A server for others needs a token each, which isn't made yet.
use super::*;
use imoq_data::story::field as at;
use imoq_net::{Heard, Programs};
use serde_json::{json, Map, Value};
use std::collections::{BTreeMap, VecDeque};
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

/// Gifts a save doesn't have yet that are kept here, and how many of them their game has at a time.
const GIFTS_MOST: usize = 4096;
const GIFTS_AHEAD: u32 = 16;
/// Lines waiting to be shown, how often one is, and a line's letters.
const LINES_MOST: usize = 20;
const LINE_FRAMES: u64 = FRAMES_PER_SECOND as u64 / 2;
const LINE_LETTERS: usize = 200;
/// The rules' areas and kept key items, and the bytes of `start.skip`: a message to their game has room.
const AREAS_MOST: usize = 400;
const KEEP_MOST: usize = 32;
const SKIP_MOST: usize = 600;
/// The entries a stock has, those one shop and one trader can have, and an entry's texts in letters
/// (the menus' widths; `text` is three lines of 40). A trader's own offers leave 7 free at least.
const STOCK_MOST: usize = 256;
/// (the save's extension holds 32 KB, its other parts too)
const STOCK_BYTES: usize = 8000;
const SHOP_MOST: usize = 20;
const TRADER_MOST: usize = 6;
const ENTRY_ID: usize = 32;
const ENTRY_NAME: usize = 16;
const ENTRY_TEXT: usize = 120;
/// Event groups in the retail save (a script past them counts too).
const GROUPS: i32 = 512;

const SERVERS: [&str; 5] = ["delta", "theta", "lambda", "sigma", "omega"];
const CLASSES: [&str; 6] = ["Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster"];
const COUNTERS: [&str; 9] = ["areas", "portals", "fields_cleared", "dungeons_cleared", "chests", "breakables", "symbols", "statues", "data_drains"];
const SHOPS: [&str; 3] = ["weapon", "item", "magic"];
/// The cast, from id 1.
const MEMBERS: [&str; 17] = ["mia", "orca", "marlo", "sanjuro", "nuke_usagimaru", "balmung", "moonstone", "piros", "wiseman", "elk", "natsume", "rachel", "gardenia", "terajima_ryoko", "black_rose", "mistral", "helba"];
/// Their classes, which say what weapons their numbers are of (0 Twin Blade to 5 Wavemaster).
const JOBS: [u8; 17] = [1, 1, 1, 2, 4, 1, 0, 3, 5, 5, 0, 1, 4, 3, 2, 5, 5];
/// What a member wears, as `ccEquipment` has it: the name here, and the armour's category.
const GEAR: [(&str, Option<u8>); 5] = [("head", Some(6)), ("body", Some(7)), ("arms", Some(8)), ("legs", Some(9)), ("weapon", None)];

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
    /// The entries of its stock the save has taken: whether traded for, and the entry's id.
    taken: Vec<(bool, String)>,
}

/// A line of text for the player, and its colour (RGB).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Line {
    pub text: String,
    pub colour: Option<u32>,
}

#[derive(Clone, Debug, PartialEq)]
pub enum Gives {
    Nothing,
    Item { item: (u8, u16), count: u8, bag: bool },
    KeyItem { id: u16, count: u8 },
    Area(u16),
    Infection(i32),
    Gp(i32),
    DataDrain,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Gift {
    pub gives: Gives,
    pub line: Line,
}

/// What the world locks: None leaves that to the game. Sets are bits: a server's, a member's id, a
/// Ryu Book from I, a counter's place in `COUNTERS`.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Rules {
    pub servers: Option<u8>,
    pub members: Option<u32>,
    pub areas: Option<Vec<u16>>,
    pub books: Option<u8>,
    pub class: Option<u8>,
    pub read_mail: bool,
    pub paused: u16,
    pub keep: Vec<(u16, u8)>,
}

/// An entry a program puts in a shop or a trader's list, for GP or for what's worth that much.
#[derive(Clone, Debug, PartialEq)]
struct Entry {
    /// 0 a shop (its server x 3 + its kind), 1 a member (their id), 2 an NPC (their trade list's number).
    place: (u8, u8),
    id: String,
    name: String,
    text: String,
    worth: u32,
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
    /// The number after the last gift it gave, and after the last of them their game was sent.
    given: u32,
    sent: u32,
    /// How many gifts it was last told the save has.
    told: Option<u32>,
    /// Its last rules, and the save they were sent for (0 none): a save loaded since has older ones.
    rules: Option<Rules>,
    ruled: u32,
    /// Its last stock (`stock_bytes`), likewise.
    stock: Option<Vec<u8>>,
    stocked: u32,
}

/// `start.members`: what a member starts with. 0 and -1: as it is.
#[derive(Clone, Debug, PartialEq)]
pub struct Member {
    pub id: u8,
    pub level: u8,
    pub gear: [i16; 5],
}

/// A question put to the player: its number, whose, and the message that asked for it.
struct Asked {
    number: u16,
    client: SocketAddr,
    re: Value,
    /// The story steps the save starts past: a group and its bits.
    skip: Vec<(i32, Vec<u8>)>,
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
    /// The gifts the player's save doesn't have yet, by number, and which save that is
    /// (`Report::save`). Those their game was sent stay when the program goes: it may still take them.
    gifts: BTreeMap<u32, Gift>,
    gifts_of: u32,
    lines: VecDeque<Line>,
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

/// A gift's or a message's `text` and `color` (one that isn't #RRGGBB: none).
fn line(m: &Value) -> Line {
    let text = m["text"].as_str().unwrap_or_default().chars().map(|c| if c.is_control() { ' ' } else { c }).take(LINE_LETTERS).collect();
    let hex = m["color"].as_str().and_then(|c| c.strip_prefix('#')).filter(|c| c.len() == 6 && c.bytes().all(|b| b.is_ascii_hexdigit()));
    Line { text, colour: hex.and_then(|c| u32::from_str_radix(c, 16).ok()) }
}

/// What a gift gives; else the error's code and message.
fn gives(m: &Value, tables: &Tables, area: impl Fn(i32) -> bool) -> Result<Gives, (&'static str, String)> {
    let bad = |why: &str| ("bad_message", why.to_string());
    let kinds = ["item", "key_item", "area", "infection", "gp", "ability", "none"];
    let mut named = kinds.iter().filter(|k| !m[**k].is_null());
    let (Some(&kind), None) = (named.next(), named.next()) else { return Err(bad(&format!("a gift has one of: {}", kinds.join(", ")))) };
    let v = &m[kind];
    let count = match &m["count"] {
        Value::Null => 1,
        c => c.as_u64().filter(|c| (1..=99).contains(c)).ok_or_else(|| bad("count must be 1 to 99"))? as u8,
    };
    let number = |low: i64, high: i64| v.as_i64().filter(|n| (low..=high).contains(n)).ok_or_else(|| bad(&format!("{kind} must be a number from {low} to {high}")));
    let key = |id: u16| if item_in_tables(tables, 15, id) { Ok(Gives::KeyItem { id, count }) } else { Err(("unknown", format!("no key item {id}"))) };
    match kind {
        "item" => {
            let bag = match m["to"].as_str() {
                None if m["to"].is_null() => false,
                Some("storage") => false,
                Some("bag") => true,
                _ => return Err(bad("to must be storage or bag")),
            };
            let item = if let Some(name) = v["name"].as_str() {
                match items_called(tables, name)[..] {
                    [one] => one,
                    [] => return Err(("unknown", format!("no item is called {name:?}"))),
                    ref more => return Err(("unknown", format!("{} items are called {name:?}: give category and id", more.len()))),
                }
            } else {
                let (Some(c), Some(id)) = (v["category"].as_u64(), v["id"].as_u64()) else { return Err(bad("item must have category and id, or name")) };
                match (u8::try_from(c), u16::try_from(id)) {
                    (Ok(c), Ok(id)) if item_in_tables(tables, c, id) => (c, id),
                    _ => return Err(("unknown", format!("no item {c}:{id}"))),
                }
            };
            if item.0 == 15 {
                return key(item.1);
            }
            Ok(Gives::Item { item, count, bag })
        }
        "key_item" => key(number(0, u16::MAX as i64)? as u16),
        "area" => match number(0, i16::MAX as i64)? {
            code if area(code as i32) => Ok(Gives::Area(code as u16)),
            code => Err(("unknown", format!("no area {code}"))),
        },
        "infection" => Ok(Gives::Infection(number(-100, 100)? as i32)),
        "gp" => Ok(Gives::Gp(number(1, 9_999_999)? as i32)),
        "ability" => match v.as_str() {
            Some("data_drain") => Ok(Gives::DataDrain),
            _ => Err(("unknown", format!("no ability {v}"))),
        },
        _ => Ok(Gives::Nothing),
    }
}

fn server_name(n: usize) -> Option<&'static str> {
    SERVERS.get(n).copied()
}

/// A list of names as bits, each its place in `names`; None when it isn't there.
fn named(v: &Value, what: &str, names: &[&str]) -> Result<Option<u32>, (&'static str, String)> {
    let list = match v {
        Value::Null => return Ok(None),
        Value::Array(l) => l,
        _ => return Err(("bad_message", format!("{what} must be a list"))),
    };
    let mut bits = 0;
    for n in list {
        let at = n.as_str().and_then(|n| names.iter().position(|x| *x == n));
        bits |= 1 << at.ok_or_else(|| ("unknown", format!("{what}: no {n}")))?;
    }
    Ok(Some(bits))
}

/// A list of numbers, each of which `ok`.
fn numbers(v: &Value, what: &str, ok: impl Fn(u16) -> bool) -> Result<Option<Vec<u16>>, (&'static str, String)> {
    let list = match v {
        Value::Null => return Ok(None),
        Value::Array(l) => l,
        _ => return Err(("bad_message", format!("{what} must be a list"))),
    };
    let one = |n: &Value| n.as_u64().and_then(|n| u16::try_from(n).ok()).filter(|n| ok(*n)).ok_or_else(|| ("unknown", format!("{what}: no {n}")));
    let mut out = list.iter().map(one).collect::<Result<Vec<_>, _>>()?;
    out.sort_unstable();
    out.dedup();
    Ok(Some(out))
}

/// The rules a message sets; else the error's code and message: they're taken whole or not at all.
fn rules(m: &Value, tables: &Tables, area: impl Fn(i32) -> bool) -> Result<Rules, (&'static str, String)> {
    let bad = |why: &str| ("bad_message", why.to_string());
    if !matches!(m["open"], Value::Null | Value::Object(_)) {
        return Err(bad("open must be an object"));
    }
    let open = &m["open"];
    let areas = numbers(&open["areas"], "open.areas", |a| area(a as i32))?;
    if areas.as_ref().is_some_and(|a| a.len() > AREAS_MOST) {
        return Err(bad(&format!("open.areas has {AREAS_MOST} at most")));
    }
    let class = match &m["class"] {
        Value::Null => None,
        c => Some(c.as_str().and_then(|c| CLASSES.iter().position(|x| *x == c)).ok_or_else(|| ("unknown", format!("no class {c}")))? as u8),
    };
    let read_mail = match &m["read_mail"] {
        Value::Null => false,
        v => v.as_bool().ok_or_else(|| bad("read_mail must be true or false"))?,
    };
    let mut keep = Vec::new();
    for k in match &m["keep"] {
        Value::Null => &[][..],
        Value::Array(l) if l.len() <= KEEP_MOST => &l[..],
        _ => return Err(bad(&format!("keep must be a list, of {KEEP_MOST} at most"))),
    } {
        let id = k["key_item"].as_u64().and_then(|n| u16::try_from(n).ok()).filter(|id| item_in_tables(tables, 15, *id));
        let id = id.ok_or_else(|| ("unknown", format!("no key item {}", k["key_item"])))?;
        let count = match &k["count"] {
            Value::Null => 1,
            c => c.as_u64().filter(|c| (1..=99).contains(c)).ok_or_else(|| bad("count must be 1 to 99"))? as u8,
        };
        keep.push((id, count));
    }
    Ok(Rules {
        servers: named(&open["servers"], "open.servers", &SERVERS)?.map(|b| b as u8),
        members: named(&open["members"], "open.members", &MEMBERS)?.map(|b| b << 1),
        areas,
        books: numbers(&open["ryu_books"], "open.ryu_books", |b| (1..=8).contains(&b))?.map(|l| l.iter().map(|b| 1 << (b - 1)).sum()),
        class,
        read_mail,
        paused: named(&m["counters_paused"], "counters_paused", &COUNTERS)?.unwrap_or(0) as u16,
        keep,
    })
}

/// The stock a message sets; else the error's code and message: it's taken whole or not at all.
fn stock(m: &Value) -> Result<Vec<Entry>, (&'static str, String)> {
    let bad = |why: String| ("bad_message", why);
    let mut out: Vec<Entry> = Vec::new();
    for (key, worth) in [("shops", "price"), ("trades", "value")] {
        let list = match &m[key] {
            Value::Null => &[][..],
            Value::Array(l) => &l[..],
            _ => return Err(bad(format!("{key} must be a list"))),
        };
        let from = out.len();
        for e in list {
            let id = e["id"].as_str().filter(|i| (1..=ENTRY_ID).contains(&i.len())).ok_or_else(|| bad(format!("{key}: id must be text, 1 to {ENTRY_ID} bytes")))?;
            if out[from..].iter().any(|o| o.id == id) {
                return Err(bad(format!("{key}: two entries have the id {id:?}")));
            }
            let place = if key == "shops" {
                let named = e["shop"].as_str().and_then(|s| s.split_once('_'));
                let at = named.and_then(|(s, k)| Some(SERVERS.iter().position(|x| *x == s)? * SHOPS.len() + SHOPS.iter().position(|x| *x == k)?));
                (0, at.ok_or_else(|| ("unknown", format!("{key}: no shop {}", e["shop"])))? as u8)
            } else {
                let t = &e["trader"];
                let member = t["member"].as_str().and_then(|n| MEMBERS.iter().position(|x| *x == n)).map(|i| (1, i as u8 + 1));
                let npc = t["npc"].as_u64().filter(|n| matches!(n, 0..=44 | 48..=53)).map(|n| (2, n as u8));
                match (member, npc) {
                    (Some(p), None) | (None, Some(p)) => p,
                    _ => return Err(("unknown", format!("{key}: no trader {t}"))),
                }
            };
            let most = if key == "shops" { SHOP_MOST } else { TRADER_MOST };
            if out.iter().filter(|o| o.place == place).count() == most {
                return Err(bad(format!("{key}: {most} entries at most in one place")));
            }
            // (the menus' font has these letters, and # starts a colour there)
            let plain = |v: &Value, most: usize| -> String {
                v.as_str().unwrap_or_default().chars().map(|c| if c == '#' || c.is_control() { ' ' } else if c.is_ascii() { c } else { '?' }).take(most).collect()
            };
            let name = plain(&e["name"], ENTRY_NAME);
            if name.trim().is_empty() {
                return Err(bad(format!("{key}: name must be text")));
            }
            let worth = e[worth].as_u64().filter(|n| (1..=9_999_999).contains(n)).ok_or_else(|| bad(format!("{key}: {worth} must be a number from 1 to 9999999")))?;
            out.push(Entry { place, id: id.to_string(), name, text: plain(&e["text"], ENTRY_TEXT), worth: worth as u32 });
        }
    }
    if out.len() > STOCK_MOST {
        return Err(bad(format!("a stock has {STOCK_MOST} entries at most")));
    }
    Ok(out)
}

/// A stock as their game keeps it in the save (port/game/randomizer.cpp reads it): how many texts
/// u16, each str8; then each entry: its place u8 u8, its id's, name's and text's number u16 each, its
/// worth u32.
fn stock_bytes(stock: &[Entry]) -> Vec<u8> {
    let mut texts: Vec<&str> = Vec::new();
    let mut entries = Vec::new();
    for e in stock {
        entries.extend([e.place.0, e.place.1]);
        for t in [&e.id, &e.name, &e.text] {
            let at = texts.iter().position(|x| x == t).unwrap_or_else(|| {
                texts.push(t);
                texts.len() - 1
            });
            entries.extend((at as u16).to_le_bytes());
        }
        entries.extend(e.worth.to_le_bytes());
    }
    let mut out = (texts.len() as u16).to_le_bytes().to_vec();
    for t in texts {
        out.push(t.len() as u8);
        out.extend(t.as_bytes());
    }
    out.extend(entries);
    out
}

/// `start.skip`: groups, each with the numbers `events` has for its steps.
fn skips(v: &Value, group: impl Fn(i32) -> bool) -> Result<Vec<(i32, Vec<u8>)>, (&'static str, String)> {
    let bad = || ("bad_message", "start.skip must be a list of [group, [steps]]".to_string());
    let mut out: BTreeMap<i32, Vec<u8>> = BTreeMap::new();
    let list = match v {
        Value::Null => return Ok(Vec::new()),
        v => v.as_array().ok_or_else(bad)?,
    };
    for e in list {
        let (Some(g), Some(steps), None) = (e[0].as_i64(), e[1].as_array(), e.get(2)) else { return Err(bad()) };
        let g = i32::try_from(g).ok().filter(|g| group(*g)).ok_or_else(|| ("unknown", format!("no event group {g}")))?;
        for s in steps {
            let bit = s.as_u64().and_then(|s| u8::try_from(s).ok()).ok_or_else(|| ("unknown", format!("event group {g} has no step {s}")))?;
            out.entry(g).or_default().push(bit);
        }
    }
    for bits in out.values_mut() {
        bits.sort_unstable();
        bits.dedup();
    }
    if out.values().map(|b| b.len() + 3).sum::<usize>() > SKIP_MOST || out.values().any(|b| b.len() > 255) {
        return Err(("bad_message", "start.skip is too long".into()));
    }
    Ok(out.into_iter().collect())
}

/// `start.members`: each a member of the cast, a level, and gear by its number in the game's tables.
fn members(v: &Value, tables: &Tables) -> Result<Vec<Member>, (&'static str, String)> {
    let bad = |why: String| ("bad_message", why);
    let list = match v {
        Value::Null => return Ok(Vec::new()),
        v => v.as_array().ok_or_else(|| bad("start.members must be a list".into()))?,
    };
    let mut out: Vec<Member> = Vec::new();
    for e in list {
        let (name, at) = e["member"].as_str().and_then(|n| Some((n, MEMBERS.iter().position(|x| *x == n)?))).ok_or_else(|| ("unknown", format!("start.members: no member {}", e["member"])))?;
        let id = at as u8 + 1;
        if out.iter().any(|m| m.id == id) {
            return Err(bad(format!("start.members: {name} is in it twice")));
        }
        let level = match &e["level"] {
            Value::Null => 0,
            l => l.as_u64().filter(|l| (1..=99).contains(l)).ok_or_else(|| bad("start.members: level must be 1 to 99".into()))? as u8,
        };
        let mut gear = [-1; 5];
        match &e["gear"] {
            Value::Null => {}
            Value::Object(worn) => {
                for (part, v) in worn.iter().filter(|(_, v)| !v.is_null()) {
                    let k = GEAR.iter().position(|g| g.0 == part).ok_or_else(|| bad(format!("start.members: gear has no {part}")))?;
                    let category = GEAR[k].1.unwrap_or(JOBS[at]);
                    let n = v.as_u64().and_then(|n| u16::try_from(n).ok()).filter(|n| item_in_tables(tables, category, *n));
                    gear[k] = n.and_then(|n| i16::try_from(n).ok()).ok_or_else(|| ("unknown", format!("start.members: {name} has no {part} {v}")))?;
                }
            }
            _ => return Err(bad("start.members: gear must be an object".into())),
        }
        out.push(Member { id, level, gear });
    }
    Ok(out)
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
    let class = CLASSES.get(r.class as usize);
    let infection = if r.infection < 0 { story.i16_at(at::EROSION) } else { r.infection };
    let counters: Map<String, Value> = COUNTERS.iter().zip(r.counters).map(|(n, c)| (n.to_string(), c.into())).collect();
    let kills = p.kills.iter().enumerate().filter(|(_, &n)| n > 0).map(|(i, &n)| (i as i32, n.into())).collect();
    let keys = (0..story.key_item_count() as i32).map(|i| (i, story.key_item(i))).filter(|k| k.1 > 0).map(|(i, n)| (i, n.into())).collect();
    let events = story.event_groups().into_iter().map(|g| (g, story.event_bits(g).into())).collect();
    let areas: Map<String, Value> = (0..5).map(|s| (server_name(s).unwrap_or_default().to_string(), story.gate_areas(s).into())).collect();
    let taken = |traded: bool| p.taken.iter().filter(|t| t.0 == traded).map(|t| t.1.clone()).collect::<Vec<_>>();
    json!({
        "applied": r.applied,
        "place": place,
        "kite": { "level": r.level, "class": class, "gp": r.gp, "infection": infection },
        "counters": counters,
        "events": entries(events),
        "kills": entries(kills),
        "areas_received": areas,
        "key_items": entries(keys),
        "bought": taken(false),
        "traded": taken(true),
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
                self.randomizer = Some(Api { ws, clients: Vec::new(), player: None, reporting: false, asked: None, next: 0, aura, gifts: BTreeMap::new(), gifts_of: 0, lines: VecDeque::new() });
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
            r.gifts.clear();
            r.gifts_of = 0;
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
                    let (save, applied) = (r.save, r.applied);
                    c.randomizer.report = r;
                    c.randomizer.heard = true;
                    self.randomizer_took(peer, save, applied);
                }
            }
            Some(&proto::RANDOMIZER_KILLS) => {
                if let Some((first, total, part)) = proto::parse_randomizer_kills(d) {
                    let kills = &mut c.randomizer.kills;
                    kills.resize(total, 0);
                    kills[first..first + part.len()].copy_from_slice(part);
                }
            }
            Some(&proto::RANDOMIZER_TAKEN) => {
                if let Some((first, _, part)) = proto::parse_randomizer_taken(d) {
                    let taken = &mut c.randomizer.taken;
                    taken.truncate(first);
                    taken.extend(part);
                }
            }
            Some(&proto::RANDOMIZER_WAITING) if d.len() == 11 => {
                let (save, gift) = (u32::from_le_bytes([d[2], d[3], d[4], d[5]]), u32::from_le_bytes([d[6], d[7], d[8], d[9]]));
                let why = if d[10] == 2 { "bag_full" } else { "storage_full" };
                let Some(r) = self.randomizer.as_mut().filter(|r| r.gifts_of == save && r.gifts.contains_key(&gift)) else { return };
                if let Some(id) = r.clients.iter().find(|c| c.hello.is_none()).map(|c| c.id) {
                    r.say(id, &Value::Null, json!({ "type": "waiting", "gift": gift, "why": why }));
                }
            }
            Some(&proto::RANDOMIZER_KEPT) if d.len() == 9 => {
                let (save, id) = (u32::from_le_bytes([d[2], d[3], d[4], d[5]]), u16::from_le_bytes([d[6], d[7]]));
                // (rules hold without the program too, and then the save isn't reported: 0 here)
                if (c.randomizer.report.save == 0 || c.randomizer.report.save == save) && item_in_tables(&self.tables, 15, id) {
                    self.credit_gift(peer, (15, id), d[8].min(99), "the randomizer's rules");
                }
            }
            Some(&proto::RANDOMIZER_ANSWER) if d.len() == 5 => self.randomizer_answered(u16::from_le_bytes([d[2], d[3]]), d[4]),
            _ => {}
        }
    }

    /// Their save has the first `applied` of the seed's gifts: those it took since are from the
    /// program, for their bag's check (before their game next says what they carry) and their story.
    fn randomizer_took(&mut self, peer: Peer, save: u32, applied: u32) {
        let Some(r) = &mut self.randomizer else { return };
        if r.gifts_of != save { // (another save: the program gives again from what that one has)
            r.gifts_of = save;
            r.gifts.clear();
            for c in &mut r.clients {
                (c.given, c.sent, c.told) = (0, 0, None);
            }
        }
        let left = r.gifts.split_off(&applied);
        let took = std::mem::replace(&mut r.gifts, left);
        let (Some(first), Some(last)) = (took.keys().next().copied(), took.keys().last().copied()) else { return };
        log(&format!("randomizer: player {peer}'s save has gifts {first} to {last}"));
        for g in took.into_values() {
            match g.gives {
                Gives::Item { item, count, bag: true } => self.credit_gift(peer, item, count, "the randomizer"),
                Gives::KeyItem { id, count } => self.credit_gift(peer, (15, id), count, "the randomizer"),
                Gives::Area(code) => {
                    if let Some(o) = self.stories.get_mut(&peer) {
                        let ctx = imoq_world::story::Ctx { world: &self.tables.world, parody: o.facts.parody };
                        imoq_world::story::give_area(&mut o.runner.story, &ctx, code as i32);
                    }
                }
                Gives::Infection(by) => {
                    if let Some(o) = self.stories.get_mut(&peer) {
                        let n = o.runner.story.i16_at(at::EROSION) as i32 + by;
                        o.runner.story.set_i16(at::EROSION, n.clamp(0, 100) as i16);
                    }
                }
                _ => {} // (the storage, GP and skills are their game's to keep)
            }
        }
        self.keep_story(peer);
    }

    /// The gifts given, to their game, some ahead of the one it's at; and the next line to show.
    fn randomizer_send(&mut self) {
        let frame = self.frame;
        let Some(r) = &mut self.randomizer else { return };
        let Some(peer) = r.player else { return };
        let Some(applied) = self.conns.get(&peer).map(|c| &c.randomizer.report).filter(|p| p.save != 0 && p.save == r.gifts_of).map(|p| p.applied) else { return };
        let mut out = Vec::new();
        if let Some(c) = r.clients.iter_mut().find(|c| c.hello.is_none()) {
            let to = c.given.min(applied.saturating_add(GIFTS_AHEAD));
            for n in c.sent.max(applied)..to {
                out.extend(r.gifts.get(&n).map(|g| proto::randomizer_gift(r.gifts_of, n, g)));
                c.sent = n + 1;
            }
        }
        let seed = self.conns.get(&peer).map(|c| c.randomizer.report.bound.clone());
        if let Some(c) = r.clients.iter_mut().find(|c| c.hello.is_none() && c.ruled != r.gifts_of && Some(&c.seed) == seed.as_ref()) {
            if let Some(rules) = &c.rules {
                out.push(proto::randomizer_rules(r.gifts_of, rules));
                c.ruled = r.gifts_of;
            }
        }
        if let Some(c) = r.clients.iter_mut().find(|c| c.hello.is_none() && c.stocked != r.gifts_of && Some(&c.seed) == seed.as_ref()) {
            if let Some(stock) = &c.stock {
                out.extend(proto::randomizer_stock(r.gifts_of, stock));
                c.stocked = r.gifts_of;
            }
        }
        if frame % LINE_FRAMES == 0 {
            out.extend(r.lines.pop_front().map(|l| proto::randomizer_line(&l)));
        }
        for m in out {
            self.send(peer, &m, true);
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
            if let Some(peer) = r.player.filter(|_| !a.skip.is_empty()) {
                // (their game has marked them in the save)
                let shown = self.conns.get_mut(&peer).and_then(|c| c.story.as_mut());
                for story in self.stories.get_mut(&peer).map(|o| &mut o.runner.story).into_iter().chain(shown) {
                    for (group, bits) in &a.skip {
                        bits.iter().for_each(|&b| story.set_event_bit(*group, b as usize, true));
                    }
                }
                log(&format!("randomizer: player {peer}'s story starts past {} steps", a.skip.iter().map(|s| s.1.len()).sum::<usize>()));
                self.keep_story(peer);
            }
            let Some(r) = &mut self.randomizer else { return };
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
        self.randomizer_send();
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
        let applied = m["applied"].as_u64().unwrap_or(0) as u32;
        let told = r.client(id).and_then(|c| c.told.replace(applied));
        if before.is_some() && told.is_some_and(|t| applied > t) {
            r.say(id, &null, json!({ "type": "given", "applied": applied }));
        }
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
            (Some("give"), Some(seed)) => self.randomizer_give(from, &re, &m, &seed),
            (Some("message"), Some(seed)) => self.randomizer_line(from, &re, &m, &seed),
            (Some("rules"), Some(seed)) => self.randomizer_rules(from, &re, &m, &seed),
            (Some("stock"), Some(seed)) => self.randomizer_stock(from, &re, &m, &seed),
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
        r.clients.push(Client { id: from, hello: Some((frame, re.clone())), name: client, seed, save: None, state: None, given: 0, sent: 0, told: None, rules: None, ruled: 0, stock: None, stocked: 0 });
        r.lines.clear();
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
        r.say(id, &re, json!({ "type": "welcome", "api": API, "aura": aura, "save": save.0, "features": ["state", "give", "message", "rules", "shops", "trades", "members"] }));
    }

    fn randomizer_bind(&mut self, from: SocketAddr, re: &Value, m: &Value, seed: &[String; 3]) {
        let save = self.randomizer_save(seed);
        let events = self.events.clone();
        let skip = skips(&m["start"]["skip"], |g| (0..GROUPS).contains(&g) || events.as_ref().is_some_and(|e| usize::try_from(g).is_ok_and(|g| e.scripts.contains_key(&g))));
        let cast = members(&m["start"]["members"], &self.tables);
        let Some(r) = &mut self.randomizer else { return };
        // A binding is for good, and so is a start left out of it: nothing it asks for is skipped.
        let mut abilities = 0;
        let start = match &m["start"] {
            Value::Null => None,
            Value::Object(o) => o.iter().find(|(k, v)| !["abilities", "skip", "members"].contains(&k.as_str()) && !(v.is_null() || v.as_array().is_some_and(|a| a.is_empty()))).map(|(k, _)| k.clone()),
            _ => return r.error(from, re, "bad_message", "start must be an object"),
        };
        match &m["start"]["abilities"] {
            Value::Null => {}
            Value::Array(list) => {
                for a in list {
                    match a.as_str() {
                        Some("data_drain") => abilities |= 1,
                        _ => return r.error(from, re, "unknown", &format!("no ability {a}")),
                    }
                }
            }
            _ => return r.error(from, re, "bad_message", "start.abilities must be a list"),
        }
        if let Some(k) = start {
            return r.error(from, re, "unsupported", &format!("start.{k} isn't in this build's features"));
        }
        let skip = match skip {
            Ok(s) => s,
            Err((code, why)) => return r.error(from, re, code, &why),
        };
        let cast = match cast {
            Ok(c) => c,
            Err((code, why)) => return r.error(from, re, code, &why),
        };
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
        let ask = proto::randomizer_ask(r.next, &[&client, &seed[0], &seed[1], &seed[2]], abilities, &skip);
        let cast = (!cast.is_empty()).then(|| proto::randomizer_members(r.next, &cast));
        r.asked = Some(Asked { number: r.next, client: from, re: re.clone(), skip });
        if let Some(cast) = cast {
            self.send(peer, &cast, true);
        }
        self.send(peer, &ask, true);
    }

    /// How many gifts the player's save has, when it's bound to the program's seed; else it's told.
    fn randomizer_bound(&mut self, from: SocketAddr, re: &Value, seed: &[String; 3]) -> Option<u32> {
        let save = self.randomizer_save(seed);
        let r = self.randomizer.as_mut()?;
        let (code, why) = match save.0["status"].as_str() {
            Some("bound") if r.gifts_of == save.1 => {
                let peer = r.player?;
                return self.conns.get(&peer).map(|c| c.randomizer.report.applied);
            }
            Some("unbound") => ("not_bound", "this save isn't bound"),
            Some("other") => ("other_save", "this save is bound to another seed"),
            _ => ("no_save", "no save is in play"),
        };
        r.error(from, re, code, why);
        None
    }

    fn randomizer_give(&mut self, from: SocketAddr, re: &Value, m: &Value, seed: &[String; 3]) {
        let Some(applied) = self.randomizer_bound(from, re, seed) else { return };
        let tables = self.tables.clone();
        let story = self.randomizer.as_ref().and_then(|r| r.player).and_then(|p| self.stories.get(&p));
        let known = |code: i32| story.is_some_and(|o| imoq_world::story::area_exists(&o.runner.story, &imoq_world::story::Ctx { world: &tables.world, parody: o.facts.parody }, code));
        let list = m["gifts"].as_array().map(|l| l.iter().map(|g| (gives(g, &tables, known), line(g))).collect::<Vec<_>>());
        let Some(r) = &mut self.randomizer else { return };
        let first = m["first"].as_u64().and_then(|n| u32::try_from(n).ok());
        let (Some(first), Some(list)) = (first, list) else { return r.error(from, re, "bad_message", "first must be a number, gifts a list") };
        let Some(c) = r.clients.iter_mut().find(|c| c.id == from) else { return };
        let want = c.given.max(applied);
        if first > want {
            return r.say(from, re, json!({ "type": "error", "code": "gap", "want": want, "message": format!("gift {want} comes next") }));
        }
        let end = first as u64 + list.len() as u64;
        if end > applied as u64 + GIFTS_MOST as u64 {
            return r.error(from, re, "busy", &format!("{GIFTS_MOST} gifts can wait at most"));
        }
        c.given = want.max(end as u32);
        for (n, (gives, line)) in (first..).zip(list).filter(|(n, _)| *n >= want) {
            // (one that can't be given counts too, or a mistake in a world's data would end the seed)
            let gives = gives.unwrap_or_else(|(code, why)| {
                r.say(from, re, json!({ "type": "error", "code": code, "gift": n, "message": why }));
                Gives::Nothing
            });
            r.gifts.insert(n, Gift { gives, line });
        }
        if end <= applied as u64 {
            r.say(from, re, json!({ "type": "given", "applied": applied })); // (the save has them all)
        }
    }

    /// The whole of what's locked, in place of the last: to their game, for the save (`randomizer_send`).
    fn randomizer_rules(&mut self, from: SocketAddr, re: &Value, m: &Value, seed: &[String; 3]) {
        if self.randomizer_bound(from, re, seed).is_none() {
            return;
        }
        let tables = self.tables.clone();
        let story = self.randomizer.as_ref().and_then(|r| r.player).and_then(|p| self.stories.get(&p));
        let known = |code: i32| story.is_some_and(|o| imoq_world::story::area_exists(&o.runner.story, &imoq_world::story::Ctx { world: &tables.world, parody: o.facts.parody }, code));
        let rules = rules(m, &tables, known);
        let Some(r) = &mut self.randomizer else { return };
        match rules {
            Ok(rules) => {
                if let Some(c) = r.client(from) {
                    (c.rules, c.ruled) = (Some(rules), 0);
                }
            }
            Err((code, why)) => r.error(from, re, code, &why),
        }
    }

    /// The whole of what the program has in shops and trade lists, in place of the last, as the rules.
    fn randomizer_stock(&mut self, from: SocketAddr, re: &Value, m: &Value, seed: &[String; 3]) {
        if self.randomizer_bound(from, re, seed).is_none() {
            return;
        }
        let Some(r) = &mut self.randomizer else { return };
        match stock(m).map(|s| stock_bytes(&s)) {
            Ok(stock) if stock.len() > STOCK_BYTES => r.error(from, re, "bad_message", "the stock's texts are too long together"),
            Ok(stock) => {
                if let Some(c) = r.client(from) {
                    (c.stock, c.stocked) = (Some(stock), 0);
                }
            }
            Err((code, why)) => r.error(from, re, code, &why),
        }
    }

    fn randomizer_line(&mut self, from: SocketAddr, re: &Value, m: &Value, seed: &[String; 3]) {
        if self.randomizer_bound(from, re, seed).is_none() {
            return;
        }
        let Some(r) = &mut self.randomizer else { return };
        let line = line(m);
        if line.text.trim().is_empty() {
            return r.error(from, re, "bad_message", "text must be text");
        }
        if r.lines.len() >= LINES_MOST {
            return r.error(from, re, "busy", &format!("{LINES_MOST} messages wait already"));
        }
        r.lines.push_back(line);
    }
}
