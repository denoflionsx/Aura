//! Script NPCs in towns (7h2): what `spawn_npc` makes, sent to players' games as the engine
//! server's `kNpc` (online.cpp NpcMsg: their motion, not their position, so each game moves them).
use crate::ffi::*;
use crate::{inner, push_str, set_fn, to_string, Out};
use std::os::raw::c_int;
use std::time::Instant;

pub const K_NPC: u8 = 30;
pub const NPC_MSG_LEN: usize = 64;
const MAX_NPCS: usize = 64;

#[derive(Debug, Clone)]
pub struct Npc {
    pub id: u16,
    pub body: u8,
    pub name: String,
    pub town: i8,
    /// Standing: 0 idle, 1 walk, 2 run
    pub act: u8,
    /// Where it was when its motion was set
    pub pos: [f32; 3],
    /// Where it heads (pos: standing)
    pub target: [f32; 3],
    /// Units a second
    pub speed: f32,
    /// Facing while standing (radians, as ccChar::dirc[2])
    pub dir: f32,
    /// The server's NPC look it wears (number + 1), 0 its body's own
    pub look: u8,
    /// When its motion was set
    pub at: Instant,
}

impl Npc {
    /// Where it is at `now` along its motion (as players' games work it out).
    pub fn now(&self, now: Instant) -> [f32; 3] {
        let d = [self.target[0] - self.pos[0], self.target[1] - self.pos[1], self.target[2] - self.pos[2]];
        let len = (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]).sqrt();
        let go = self.speed * now.saturating_duration_since(self.at).as_secs_f32();
        let f = if len < 0.001 || self.speed <= 0.0 || go >= len { 1.0 } else { go / len };
        [self.pos[0] + d[0] * f, self.pos[1] + d[1] * f, self.pos[2] + d[2] * f]
    }

    /// Its kNpc as of `now` (its motion re-based there, so a newcomer's game moves it on from where it is).
    pub fn msg(&self, now: Instant) -> Vec<u8> {
        let mut n = self.clone();
        n.pos = self.now(now);
        n.at = now;
        n.encode(0)
    }

    fn encode(&self, flags: u8) -> Vec<u8> {
        let mut m = Vec::with_capacity(NPC_MSG_LEN);
        m.extend_from_slice(&[K_NPC, flags]);
        m.extend_from_slice(&self.id.to_le_bytes());
        m.extend_from_slice(&[self.body, self.town as u8, self.act, self.look]);
        let mut name = [0u8; 24];
        let b = self.name.as_bytes();
        name[..b.len().min(23)].copy_from_slice(&b[..b.len().min(23)]);
        m.extend_from_slice(&name);
        for v in self.pos.iter().chain(&self.target).chain(&[self.speed, self.dir]) {
            m.extend_from_slice(&v.to_le_bytes());
        }
        debug_assert_eq!(m.len(), NPC_MSG_LEN);
        m
    }
}

/// Every one of this server's NPCs gone (a reload).
pub fn clear_msg() -> Vec<u8> {
    let mut m = vec![0u8; NPC_MSG_LEN];
    m[0] = K_NPC;
    m[1] = 2;
    m
}

fn gone_msg(id: u16) -> Vec<u8> {
    let mut m = vec![0u8; NPC_MSG_LEN];
    m[0] = K_NPC;
    m[1] = 1;
    m[2..4].copy_from_slice(&id.to_le_bytes());
    m
}

unsafe fn num(l: *mut lua_State, i: c_int) -> f32 {
    lua_tonumberx(l, i, std::ptr::null_mut()) as f32
}

unsafe fn id_of(l: *mut lua_State) -> u16 {
    lua_tointegerx(l, 1, std::ptr::null_mut()) as u16
}

fn send(s: &mut crate::Inner, id: u16) {
    if let Some(n) = s.npcs.get_mut(&id) {
        n.at = Instant::now();
        s.out.push(Out::All(n.encode(0)));
    }
}

/// A server's NPC look (gap 7): the engine's (`imoq --npc-look FILE.ccs OUT`: the body,
/// then the body look's recipe), offered to players' games as the engine server offers its own.
pub struct Look {
    pub name: String,
    pub body: u8,
    pub blob: Vec<u8>,
}

/// At most, as the engine (net/looks.cpp kNpcLooks); a look's file at most (its kMaxLookFile).
pub const MAX_LOOKS: usize = 24;
const MAX_LOOK_FILE: u64 = 4 << 20;

/// look(name, body): the look's number + 1 for `npc_new`, or nil and why. `<content>/looks/NAME.look`,
/// made for that body; the same name again is the same look.
unsafe fn p_look(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let name = to_string(l, 1).unwrap_or_default();
    let body = lua_tointegerx(l, 2, std::ptr::null_mut()) as u8;
    let fail = |l: *mut lua_State, why: String| {
        lua_pushnil(l);
        push_str(l, &why);
        2
    };
    if name.is_empty() || name.len() > 40 || !name.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'_') {
        return fail(l, "a look's name is letters, digits, - and _ (looks/NAME.look)".into());
    }
    if let Some(i) = s.looks.iter().position(|k| k.name == name) {
        if s.looks[i].body != body {
            return fail(l, format!("the look {name} is for body {}, not {body}", s.looks[i].body));
        }
        lua_pushinteger(l, i as i64 + 1);
        return 1;
    }
    if s.looks.len() >= MAX_LOOKS {
        return fail(l, format!("at most {MAX_LOOKS} looks"));
    }
    let dir = s.dir.join("looks");
    let file = dir.join(format!("{name}.look"));
    let blob = match std::fs::metadata(&file) {
        Ok(m) if m.len() > MAX_LOOK_FILE + 1 => return fail(l, format!("the look {name} is over 4 MB")),
        Ok(_) => std::fs::read(&file).unwrap_or_default(),
        Err(_) if dir.join(format!("{name}.ccs")).is_file() => {
            return fail(l, format!("looks/{name}.ccs isn't made into a look yet: imoq --npc-look looks/{name}.ccs looks/{name}.look"))
        }
        Err(_) => return fail(l, format!("no look {name} (looks/{name}.look)")),
    };
    if blob.len() < 2 || blob[0] >= 18 {
        return fail(l, format!("looks/{name}.look isn't a look (imoq --npc-look makes them)"));
    }
    if blob[0] != body {
        return fail(l, format!("the look {name} is for body {}, not {body}", blob[0]));
    }
    s.say(format!("NPC look {name}: body {body} ({} KB)", blob.len().div_ceil(1024)));
    s.looks.push(Look { name, body, blob });
    s.looks_changed = true;
    lua_pushinteger(l, s.looks.len() as i64);
    1
}

/// npc_new(body, name, town, x, y, z, dir, act, look): its id, or nil and why.
unsafe fn p_new(l: *mut lua_State) -> c_int {
    let s = inner(l);
    if s.npcs.len() >= MAX_NPCS {
        lua_pushnil(l);
        push_str(l, &format!("at most {MAX_NPCS} NPCs"));
        return 2;
    }
    while s.next_npc == 0 || s.npcs.contains_key(&s.next_npc) {
        s.next_npc = s.next_npc.wrapping_add(1);
    }
    let id = s.next_npc;
    s.next_npc = s.next_npc.wrapping_add(1);
    let p = [num(l, 4), num(l, 5), num(l, 6)];
    let n = Npc {
        id,
        body: lua_tointegerx(l, 1, std::ptr::null_mut()) as u8,
        name: to_string(l, 2).unwrap_or_default(),
        town: lua_tointegerx(l, 3, std::ptr::null_mut()) as i8,
        act: lua_tointegerx(l, 8, std::ptr::null_mut()) as u8,
        pos: p,
        target: p,
        speed: 0.0,
        dir: num(l, 7),
        look: lua_tointegerx(l, 9, std::ptr::null_mut()) as u8,
        at: Instant::now(),
    };
    s.npcs.insert(id, n);
    send(s, id);
    lua_pushinteger(l, id as i64);
    1
}

/// npc_motion(id, x, y, z, speed): heads there from where it is now.
unsafe fn p_motion(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let id = id_of(l);
    let to = [num(l, 2), num(l, 3), num(l, 4)];
    let speed = num(l, 5);
    if let Some(n) = s.npcs.get_mut(&id) {
        let now = n.now(Instant::now());
        let (dx, dy) = (to[0] - now[0], to[1] - now[1]);
        if dx * dx + dy * dy > 0.0001 {
            n.dir = dx.atan2(-dy); // (fellow.cpp's facing; it keeps it when it arrives)
        }
        n.pos = now;
        n.target = to;
        n.speed = speed;
    }
    send(s, id);
    0
}

/// npc_face(id, radians): stops where it is, facing so.
unsafe fn p_face(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let id = id_of(l);
    let dir = num(l, 2);
    if let Some(n) = s.npcs.get_mut(&id) {
        let now = n.now(Instant::now());
        n.pos = now;
        n.target = now;
        n.dir = dir;
    }
    send(s, id);
    0
}

/// npc_act(id, act): its standing animation.
unsafe fn p_act(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let id = id_of(l);
    let act = lua_tointegerx(l, 2, std::ptr::null_mut()) as u8;
    if let Some(n) = s.npcs.get_mut(&id) {
        n.pos = n.now(Instant::now());
        n.act = act;
    }
    send(s, id);
    0
}

/// npc_where(id): x, y, z.
unsafe fn p_where(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let Some(p) = s.npcs.get(&id_of(l)).map(|n| n.now(Instant::now())) else { return 0 };
    for v in p {
        lua_pushnumber(l, v as f64);
    }
    3
}

/// npc_remove(id)
unsafe fn p_remove(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let id = id_of(l);
    if s.npcs.remove(&id).is_some() {
        s.out.push(Out::All(gone_msg(id)));
    }
    0
}

/// player_where(peer): x, y, z where their game last said they were.
unsafe fn p_player_where(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let peer = lua_tointegerx(l, 1, std::ptr::null_mut()) as crate::Peer;
    let Some(p) = s.players.get(&peer).and_then(|p| p.pos) else { return 0 };
    for v in p {
        lua_pushnumber(l, v as f64);
    }
    3
}

/// The NPC primitives, into the table on top of the stack.
pub unsafe fn open(l: *mut lua_State) {
    set_fn(l, c"npc_new", p_new);
    set_fn(l, c"look", p_look);
    set_fn(l, c"npc_motion", p_motion);
    set_fn(l, c"npc_face", p_face);
    set_fn(l, c"npc_act", p_act);
    set_fn(l, c"npc_where", p_where);
    set_fn(l, c"npc_remove", p_remove);
    set_fn(l, c"player_where", p_player_where);
}
