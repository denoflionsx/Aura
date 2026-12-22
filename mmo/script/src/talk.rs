//! Dialogue (7h3), items, shops and players' data (7h4): the host's side. The prelude checks
//! the scripts' arguments; these encode the engine server's messages (online.cpp: kDialog, kShop,
//! kGiveItem, kTakeItem), keep what players carry, and read and write their data files.
use crate::ffi::*;
use crate::{inner, push_str, set_fn, to_string, Inner, Out};
use std::os::raw::c_int;
use std::time::Instant;

pub const K_DIALOG: u8 = 32;
pub const K_GIVE_ITEM: u8 = 35;
pub const K_TAKE_ITEM: u8 = 36;
pub const K_SHOP: u8 = 37;
pub const K_CLASS: u8 = 61;
pub const K_EXCHANGE: u8 = 63; // (62: the Archipelago branch's kRoom)
/// Most choices a question has (with the longest text they still fit one message)
const MAX_CHOICES: c_int = 24;
/// Units from an NPC a talk counts from (the engine's kTalkReach)
pub const TALK_REACH: f32 = 400.0;
const MAX_DATA_FILE: u64 = 256 * 1024;

/// Where players' data is kept: one text (JSON) per id (`data_id`: an account's, or a name's).
pub trait DataStore {
    /// Its text, None if there's none.
    fn read(&mut self, id: &str) -> Option<Vec<u8>>;
    fn write(&mut self, id: &str, text: &[u8]) -> Result<(), String>;
}

/// A file per id in a folder (`<id>.json`, written aside and moved over).
pub struct Files(pub std::path::PathBuf);

impl DataStore for Files {
    fn read(&mut self, id: &str) -> Option<Vec<u8>> {
        let f = self.0.join(format!("{id}.json"));
        if std::fs::metadata(&f).ok()?.len() > MAX_DATA_FILE {
            return None;
        }
        std::fs::read(f).ok()
    }

    fn write(&mut self, id: &str, text: &[u8]) -> Result<(), String> {
        let f = self.0.join(format!("{id}.json"));
        let tmp = self.0.join(format!("{id}.json.tmp"));
        std::fs::create_dir_all(&self.0).and_then(|_| std::fs::write(&tmp, text)).and_then(|_| std::fs::rename(&tmp, &f)).map_err(|e| e.to_string())
    }
}

impl Inner {
    /// Pushes the prelude's api.`name`.
    pub(crate) unsafe fn push_api(&mut self, name: &std::ffi::CStr) {
        lua_rawgeti(self.l, LUA_REGISTRYINDEX, self.api as i64);
        lua_getfield(self.l, -1, name.as_ptr());
        lua_rotate(self.l, -2, -1);
        lua_settop(self.l, -2);
    }

    /// A talk, if they're in the NPC's town within reach: its on_talk, then every on("talk").
    pub(crate) unsafe fn talk(&mut self, peer: crate::Peer, id: u16, now: Instant) {
        let (Some(p), Some(n)) = (self.players.get(&peer), self.npcs.get(&id)) else { return };
        let at = n.now(now);
        let by = match (p.place, p.pos) {
            (Some(pl), Some(pos)) => pl[0] == 0 && pl[1] == n.town as i32 && (pos[0] - at[0]).hypot(pos[1] - at[1]) <= TALK_REACH,
            _ => false,
        };
        if !by {
            return;
        }
        let name = p.name.clone();
        self.push_api(c"talk");
        lua_pushinteger(self.l, peer as i64);
        push_str(self.l, &name);
        lua_pushinteger(self.l, id as i64);
        self.call(3, 0, "on_talk");
        let refs: Vec<c_int> = self.handlers.iter().filter(|(e, _)| e == "talk").map(|&(_, r)| r).collect();
        for r in refs {
            self.push_api(c"player_npc_event");
            lua_rawgeti(self.l, LUA_REGISTRYINDEX, r as i64);
            lua_pushinteger(self.l, peer as i64);
            push_str(self.l, &name);
            lua_pushinteger(self.l, id as i64);
            self.call(4, 0, "on(\"talk\")");
        }
    }

    pub(crate) unsafe fn answer(&mut self, peer: crate::Peer, ask: u16, choice: u8) {
        if !self.players.contains_key(&peer) {
            return;
        }
        self.push_api(c"answer");
        lua_pushinteger(self.l, peer as i64);
        lua_pushinteger(self.l, ask as i64);
        lua_pushinteger(self.l, choice as i64);
        self.call(3, 0, "ask's answer");
    }

    /// A class change's or an exchange's answer, to the prelude's api.`name`.
    pub(crate) unsafe fn order_answer(&mut self, name: &std::ffi::CStr, what: &str, peer: crate::Peer, ticket: u16, result: u8, need: u8) {
        if !self.players.contains_key(&peer) {
            return;
        }
        self.push_api(name);
        lua_pushinteger(self.l, peer as i64);
        lua_pushinteger(self.l, ticket as i64);
        lua_pushinteger(self.l, result as i64);
        lua_pushinteger(self.l, need as i64);
        self.call(4, 0, what);
    }

    /// Players' data to their files (all, or one file id).
    pub(crate) unsafe fn save(&mut self, only: Option<&str>) {
        if self.data.is_none() || self.api == LUA_NOREF {
            return;
        }
        self.push_api(c"save");
        match only {
            Some(id) => push_str(self.l, id),
            None => lua_pushnil(self.l),
        }
        self.call(1, 0, "saving players' data");
    }

    /// A player's data file id: their account, else their name with its other characters escaped.
    fn data_id(&self, peer: crate::Peer) -> Option<String> {
        let p = self.players.get(&peer).or_else(|| self.leaving.get(&peer))?;
        if let Some(a) = &p.account {
            return Some(format!("account_{a}"));
        }
        let mut f = String::from("name_");
        for b in p.first_name.bytes() {
            if b.is_ascii_alphanumeric() || b == b'-' || b == b'_' {
                f.push(b as char);
            } else {
                f.push_str(&format!("%{b:02X}"));
            }
        }
        Some(f)
    }
}

fn valid_id(id: &str) -> bool {
    !id.is_empty() && id.len() <= 200 && id.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'_' || b == b'%')
}

unsafe fn int(l: *mut lua_State, i: c_int) -> i64 {
    lua_tointegerx(l, i, std::ptr::null_mut())
}

/// dialog(peer, ask, npc, name, text, greyed, choice...): kDialog (ask u16, npc u16, name 24, text
/// length u16, text, choice count u8, (length u8, text)..., with any greyed: their bits, u24).
unsafe fn p_dialog(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let peer = int(l, 1) as crate::Peer;
    let mut m = vec![K_DIALOG];
    m.extend_from_slice(&(int(l, 2) as u16).to_le_bytes());
    m.extend_from_slice(&(int(l, 3) as u16).to_le_bytes());
    let mut name = [0u8; 24];
    let nm = to_string(l, 4).unwrap_or_default();
    let b = nm.as_bytes();
    name[..b.len().min(23)].copy_from_slice(&b[..b.len().min(23)]);
    m.extend_from_slice(&name);
    let text = to_string(l, 5).unwrap_or_default();
    m.extend_from_slice(&(text.len() as u16).to_le_bytes());
    m.extend_from_slice(text.as_bytes());
    let greyed = int(l, 6) as u32;
    let choices: Vec<String> = (7..=lua_gettop(l).min(6 + MAX_CHOICES)).filter_map(|i| to_string(l, i)).collect();
    m.push(choices.len() as u8);
    for c in &choices {
        m.push(c.len() as u8);
        m.extend_from_slice(c.as_bytes());
    }
    if greyed != 0 {
        m.extend_from_slice(&greyed.to_le_bytes()[..3]);
    }
    s.out.push(Out::To(peer, m));
    0
}

/// item_find(name): how many items have it, then the first's category and id.
unsafe fn p_item_find(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let found = (s.item_find)(&to_string(l, 1).unwrap_or_default());
    lua_pushinteger(l, found.len() as i64);
    let Some(&(c, id)) = found.first() else { return 1 };
    lua_pushinteger(l, c as i64);
    lua_pushinteger(l, id as i64);
    3
}

/// item_name(category, id): nil if there's none.
unsafe fn p_item_name(l: *mut lua_State) -> c_int {
    let s = inner(l);
    match (s.item_name)(int(l, 1) as u8, int(l, 2) as u16) {
        Some(n) => push_str(l, &n),
        None => lua_pushnil(l),
    }
    1
}

unsafe fn p_item_ok(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let (c, id) = (int(l, 1), int(l, 2));
    let ok = (0..16).contains(&c) && (0..=0xFFFF).contains(&id) && (s.item_ok)(c as u8, id as u16);
    lua_pushboolean(l, ok as c_int);
    1
}

fn item_msg(kind: u8, c: u8, id: u16, n: u8) -> Vec<u8> {
    let i = id.to_le_bytes();
    vec![kind, c, i[0], i[1], n]
}

unsafe fn item_args(l: *mut lua_State) -> (crate::Peer, (u8, u16), u8) {
    (int(l, 1) as crate::Peer, (int(l, 2) as u8, int(l, 3) as u16), int(l, 4) as u8)
}

/// give(peer, category, id, n)
unsafe fn p_give(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let (peer, item, n) = item_args(l);
    if let Some(p) = s.players.get_mut(&peer) {
        if let Some(items) = &mut p.items {
            let have = items.entry(item).or_insert(0); // (kept as it will be: their game says so soon after)
            *have = (*have).saturating_add(n).min(99);
        }
        s.out.push(Out::To(peer, item_msg(K_GIVE_ITEM, item.0, item.1, n)));
        s.out.push(Out::Gift { peer, item, n });
    }
    0
}

/// take(peer, category, id, n): true and taken if they carry that many.
unsafe fn p_take(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let (peer, item, n) = item_args(l);
    let mut ok = false;
    if let Some(items) = s.players.get_mut(&peer).and_then(|p| p.items.as_mut()) {
        let have = items.get(&item).copied().unwrap_or(0);
        if have >= n {
            ok = true;
            if have == n {
                items.remove(&item);
            } else {
                items.insert(item, have - n);
            }
            s.out.push(Out::To(peer, item_msg(K_TAKE_ITEM, item.0, item.1, n)));
        }
    }
    lua_pushboolean(l, ok as c_int);
    1
}

/// count(peer, category, id): how many, nil before their game has said.
unsafe fn p_count(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let (peer, item) = (int(l, 1) as crate::Peer, (int(l, 2) as u8, int(l, 3) as u16));
    match s.players.get(&peer).and_then(|p| p.items.as_ref()) {
        Some(items) => lua_pushinteger(l, items.get(&item).copied().unwrap_or(0) as i64),
        None => lua_pushnil(l),
    }
    1
}

/// time(): seconds since 1970.
unsafe fn p_time(l: *mut lua_State) -> c_int {
    let t = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    lua_pushinteger(l, t as i64);
    1
}

/// class_level(peer): their class (0-5) and level, nil before their game has said.
unsafe fn p_class_level(l: *mut lua_State) -> c_int {
    let s = inner(l);
    match s.players.get(&(int(l, 1) as crate::Peer)).and_then(|p| p.class_level) {
        Some((class, level)) => {
            lua_pushinteger(l, class as i64);
            lua_pushinteger(l, level as i64);
            2
        }
        None => {
            lua_pushnil(l);
            1
        }
    }
}

/// The items from argument `at` on ((category, id, n)...), as a message has them and as changes
/// (the first `takes` taken, the rest given).
unsafe fn changes(l: *mut lua_State, at: c_int, takes: c_int) -> (Vec<u8>, Vec<crate::Change>) {
    let (mut m, mut list) = (Vec::new(), Vec::new());
    for i in 0..(lua_gettop(l) + 1 - at) / 3 {
        let (c, id, n) = (int(l, at + i * 3) as u8, int(l, at + 1 + i * 3) as u16, int(l, at + 2 + i * 3) as u8);
        m.push(c);
        m.extend_from_slice(&id.to_le_bytes());
        m.push(n);
        list.push(((c, id), if i < takes { -(n as i16) } else { n as i16 }));
    }
    (m, list)
}

/// A ticket for an order to that player's game, what it changes kept until the answer.
fn ticket(s: &mut Inner, peer: crate::Peer, kind: u8, list: Vec<crate::Change>) -> [u8; 2] {
    let t = s.next_ticket;
    s.next_ticket = t % 65535 + 1;
    if s.players.contains_key(&peer) {
        s.orders.insert((peer, kind, t), list);
    }
    t.to_le_bytes()
}

/// set_class(peer, class, (category, id, n)...): kClass (class u8, ticket u16, and with a cost: its
/// count u8, (category u8, id u16, n u8)...); its ticket.
unsafe fn p_set_class(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let peer = int(l, 1) as crate::Peer;
    let (cost, list) = changes(l, 3, c_int::MAX);
    let n = list.len() as u8;
    let t = ticket(s, peer, K_CLASS, list);
    let mut m = vec![K_CLASS, int(l, 2) as u8, t[0], t[1]];
    if n > 0 {
        m.push(n);
        m.extend(cost);
    }
    s.out.push(Out::To(peer, m));
    lua_pushinteger(l, u16::from_le_bytes(t) as i64);
    1
}

/// exchange(peer, takes, (category, id, n)...): kExchange (ticket u16, how many are taken u8, given
/// u8, (category u8, id u16, n u8)..., the taken first); its ticket.
unsafe fn p_exchange(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let peer = int(l, 1) as crate::Peer;
    let takes = int(l, 2) as c_int;
    let (items, list) = changes(l, 3, takes);
    let gives = list.len() as u8 - takes as u8;
    let t = ticket(s, peer, K_EXCHANGE, list);
    let mut m = vec![K_EXCHANGE, t[0], t[1], takes as u8, gives];
    m.extend(items);
    s.out.push(Out::To(peer, m));
    lua_pushinteger(l, u16::from_le_bytes(t) as i64);
    1
}

/// shop(peer, npc, kind, category, id, ...): kShop (npc u16, kind u8, count u8, (category u8, id u16)...).
unsafe fn p_shop(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let peer = int(l, 1) as crate::Peer;
    let mut m = vec![K_SHOP];
    m.extend_from_slice(&(int(l, 2) as u16).to_le_bytes());
    m.push(int(l, 3) as u8);
    let n = ((lua_gettop(l) - 3) / 2).min(24);
    m.push(n as u8);
    for i in 0..n {
        m.push(int(l, 4 + i * 2) as u8);
        m.extend_from_slice(&(int(l, 5 + i * 2) as u16).to_le_bytes());
    }
    s.out.push(Out::To(peer, m));
    0
}

/// data_id(peer): their data's file id (nil if they aren't on).
unsafe fn p_data_id(l: *mut lua_State) -> c_int {
    let s = inner(l);
    match s.data_id(int(l, 1) as crate::Peer) {
        Some(id) => push_str(l, &id),
        None => lua_pushnil(l),
    }
    1
}

/// data_read(id): the file's text, nil if there's none (or no data folder).
unsafe fn p_data_read(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let id = to_string(l, 1).unwrap_or_default();
    let text = match (&mut s.data, valid_id(&id)) {
        (Some(d), true) => d.read(&id).filter(|t| t.len() as u64 <= MAX_DATA_FILE),
        _ => None,
    };
    match text {
        Some(t) => {
            lua_pushlstring(l, t.as_ptr() as *const _, t.len());
        }
        None => lua_pushnil(l),
    }
    1
}

/// data_write(id, text): written aside, then moved over; true if it was.
unsafe fn p_data_write(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let id = to_string(l, 1).unwrap_or_default();
    let mut len = 0;
    let p = lua_tolstring(l, 2, &mut len);
    let r = match (&mut s.data, p.is_null(), valid_id(&id)) {
        (Some(d), false, true) => Some(d.write(&id, std::slice::from_raw_parts(p as *const u8, len))),
        _ => None,
    };
    if let Some(Err(e)) = &r {
        s.say(format!("the data of {id} couldn't be saved: {e}"));
    }
    let ok = matches!(r, Some(Ok(())));
    lua_pushboolean(l, ok as c_int);
    1
}

/// note(text): a line in the log, without a script's place.
unsafe fn p_note(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let t = to_string(l, 1).unwrap_or_default();
    s.say(t);
    0
}

pub unsafe fn open(l: *mut lua_State) {
    set_fn(l, c"dialog", p_dialog);
    set_fn(l, c"item_ok", p_item_ok);
    set_fn(l, c"give", p_give);
    set_fn(l, c"take", p_take);
    set_fn(l, c"count", p_count);
    set_fn(l, c"shop", p_shop);
    set_fn(l, c"time", p_time);
    set_fn(l, c"class_level", p_class_level);
    set_fn(l, c"set_class", p_set_class);
    set_fn(l, c"exchange", p_exchange);
    set_fn(l, c"item_find", p_item_find);
    set_fn(l, c"item_name", p_item_name);
    set_fn(l, c"data_id", p_data_id);
    set_fn(l, c"data_read", p_data_read);
    set_fn(l, c"data_write", p_data_write);
    set_fn(l, c"note", p_note);
}
