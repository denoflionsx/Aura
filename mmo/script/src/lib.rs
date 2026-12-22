//! The mmo server's Lua scripting (docs/mmo-server.md 7h; the API is docs/server-scripting.md's,
//! as the engine server's port/net/scripts.cpp has it). 7h1, the host: Lua 5.5 built in, one
//! sandboxed state loading a content directory's `*.lua` in name order, each call within an
//! instruction budget and the state within a memory cap, errors logged and never more.
//!
//! The sandbox: Lua's base (less `dofile`, `loadfile`, `collectgarbage`, `require`; `load` text
//! only, from a string), string (less `dump`), table, math, utf8, coroutine. Functions so far:
//! `log`/`print`, `on(event, fn)` ("load"), `every(seconds, fn)`, `cancel(id)`, `server.role()`,
//! `server.time()`.
//!
//! Errors inside a callback longjmp through it (Lua is built as C): callbacks work out what they
//! need first and raise only from a frame holding nothing to drop (`raise`).

/// A player: the server\'s connection id for them (imoq_net::Peer).
pub type Peer = u16;

mod ffi;
mod npc;
mod talk;
mod places;
mod story;

pub use places::PlaceView;
pub use talk::{DataStore, Files};

pub use npc::{Npc, NPC_MSG_LEN};

use ffi::*;
use std::ffi::CString;
use std::os::raw::{c_char, c_int, c_void};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

/// Instructions one call may take (`IMOQ_SCRIPT_BUDGET`, as the engine's).
pub fn budget_setting() -> i64 {
    std::env::var("IMOQ_SCRIPT_BUDGET").ok().and_then(|v| v.parse().ok()).filter(|&v: &i64| v > 0).unwrap_or(20_000_000)
}

/// Bytes the state may hold (`IMOQ_SCRIPT_MEMORY`, in MB).
pub fn memory_setting() -> usize {
    std::env::var("IMOQ_SCRIPT_MEMORY").ok().and_then(|v| v.parse().ok()).filter(|&v: &usize| v > 0).unwrap_or(64) << 20
}

const MAX_HANDLERS: usize = 4096;
const MAX_TIMERS: usize = 1024;

struct Timer {
    id: i64,
    every: Duration,
    due: Instant,
    func: c_int,
    /// Calls in a row that ran out of budget (two: cancelled)
    over: u8,
}

struct Inner {
    l: *mut lua_State,
    cap: usize,
    bytes: usize,
    budget: i64,
    left: i64,
    over: bool,
    handlers: Vec<(String, c_int)>,
    timers: Vec<Timer>,
    next_timer: i64,
    role: String,
    dir: PathBuf,
    started: Instant,
    log: Vec<String>,
    /// A callback's error, raised by `guarded` once the callback has returned (`raise`)
    pending: Option<String>,
    /// The prelude's table of what the host calls (its registry ref)
    api: c_int,
    npcs: std::collections::BTreeMap<u16, Npc>,
    /// The NPC looks offered (gap 7), by number; whether they changed since the server last asked
    looks: Vec<npc::Look>,
    looks_changed: bool,
    next_npc: u16,
    out: Vec<Out>,
    players: std::collections::BTreeMap<Peer, Player>,
    /// Players who left, until their leave event has run (their data's file id)
    leaving: std::collections::BTreeMap<Peer, Player>,
    /// Joins, leaves and arrivals for the next frame's handlers
    events: Vec<PlayerEvent>,
    /// Talks to NPCs (peer, NPC) and answers (peer, ask, choice) for the next frame
    talks: Vec<(Peer, u16)>,
    answers: Vec<(Peer, u16, u8)>,
    /// Class changes answered (peer, ticket, result, bag slots short)
    class_answers: Vec<(Peer, u16, u8, u8)>,
    /// What the players' games were asked to take and give, all or nothing, until they answer: by
    /// player, message (kClass, kExchange) and ticket
    orders: std::collections::BTreeMap<(Peer, u8, u16), Vec<Change>>,
    next_ticket: u16,
    /// Exchanges answered (peer, ticket, result, bag slots short)
    exchange_answers: Vec<(Peer, u16, u8, u8)>,
    /// Whether an item (category, id) is in the game's tables
    item_ok: Box<dyn Fn(u8, u16) -> bool>,
    /// The items of a name (any case), and an item's name
    item_find: Box<dyn Fn(&str) -> Vec<(u8, u16)>>,
    item_name: Box<dyn Fn(u8, u16) -> Option<String>>,
    /// Where players' data is kept (files in `<data>/players/`, or the server's database); None:
    /// in memory only
    data: Option<Box<dyn DataStore>>,
    saved: Instant,
    /// The places this server runs, as last synced (7h5), by id
    places: std::collections::BTreeMap<u32, PlaceView>,
    /// Places the scripts were told of (on("place"))
    told: std::collections::BTreeSet<u32>,
    /// Each place's enemies the scripts made
    spawned: std::collections::BTreeMap<u32, usize>,
    /// Enemies that died: place, kind, who last hit it, where
    kills: Vec<(u32, i32, Option<Peer>, [f32; 3])>,
    /// Players' stories as the server keeps them, lent for one call (`with_stories`): 7h6
    stories: Vec<(Peer, *const imoq_data::story::Story)>,
}

/// A player as the server last heard of them.
#[derive(Debug, Clone, PartialEq, Default)]
pub struct Player {
    /// Their character's name, as the others see it; empty until it's known (`player_named`)
    pub name: String,
    /// The name they came on with: their data's, when the server keeps no characters
    pub first_name: String,
    /// area (0 town, 1 field, 2 dungeon), town, zone, floor, block; None before their game says
    pub place: Option<[i32; 5]>,
    pub server: i32,
    pub pos: Option<[f32; 3]>,
    /// Their account (the server keeps characters): their data's file, else their name's
    pub account: Option<String>,
    /// The place this server runs that they're in (7h5), if any
    pub field: Option<u32>,
    /// What they carry as their game last said (kInventory), and the scripts' changes since
    pub items: Option<std::collections::BTreeMap<(u8, u16), u8>>,
    /// Their class (0-5) and level, as their game says (kInfo)
    pub class_level: Option<(u8, u8)>,
}

#[derive(Debug, Clone)]
enum PlayerEvent {
    Join(Peer, String),
    Leave(Peer, String),
    Enter(Peer, String, [i32; 5], i32),
}

/// An item (category, id) and how many more of it a player has (fewer: below 0).
pub type Change = ((u8, u16), i16);

/// A message for players' games.
#[derive(Debug, Clone, PartialEq)]
pub enum Out {
    /// To every player
    All(Vec<u8>),
    /// To one
    To(Peer, Vec<u8>),
    /// A script's enemy: the server makes it in that place (its kind checked loaded there)
    Spawn { place: u32, kind: i32, pos: [f32; 3] },
    /// A script gave them this (sent as a `To` just before): a source for the server's bag check
    Gift { peer: Peer, item: (u8, u16), n: u8 },
}

/// The scripts' state. Dropping it closes the state.
pub struct Host {
    inner: Box<Inner>,
}

const ALIGN: usize = 16;

unsafe extern "C" fn alloc(ud: *mut c_void, ptr: *mut c_void, osize: usize, nsize: usize) -> *mut c_void {
    let s = &mut *(ud as *mut Inner);
    let old = if ptr.is_null() { 0 } else { osize };
    if nsize == 0 {
        if !ptr.is_null() {
            std::alloc::dealloc(ptr as *mut u8, std::alloc::Layout::from_size_align_unchecked(old.max(1), ALIGN));
            s.bytes -= old;
        }
        return std::ptr::null_mut();
    }
    if nsize > old && s.bytes - old + nsize > s.cap {
        return std::ptr::null_mut(); // (Lua raises "not enough memory" in the call that asked)
    }
    let p = if ptr.is_null() {
        std::alloc::alloc(std::alloc::Layout::from_size_align_unchecked(nsize, ALIGN))
    } else {
        std::alloc::realloc(ptr as *mut u8, std::alloc::Layout::from_size_align_unchecked(old.max(1), ALIGN), nsize)
    };
    if !p.is_null() {
        s.bytes = s.bytes - old + nsize;
    }
    p as *mut c_void
}

unsafe fn inner<'a>(l: *mut lua_State) -> &'a mut Inner {
    let mut ud = std::ptr::null_mut();
    lua_getallocf(l, &mut ud);
    &mut *(ud as *mut Inner)
}

unsafe extern "C" fn hook(l: *mut lua_State, _: *mut lua_Debug) {
    let s = inner(l);
    s.left -= 1000;
    if s.left <= 0 {
        s.over = true;
        let m = format!("took too long (over {} instructions in one call)", s.budget);
        lua_pushlstring(l, m.as_ptr() as *const c_char, m.len());
        drop(m);
        lua_error(l);
    }
}

/// A callback's Lua error: `return raise(l, msg)`. It's raised by `guarded` after the callback
/// has returned, so the longjmp never crosses Rust frames (nor the panic catch).
unsafe fn raise(l: *mut lua_State, msg: String) -> c_int {
    inner(l).pending = Some(msg);
    0
}

/// What the scripts call: Rust functions, each pushed as a closure over `guarded`.
pub(crate) type Prim = unsafe fn(*mut lua_State) -> c_int;

/// Every callback's entry (gap 5): runs the `Prim` in its upvalue, catching a panic (a server bug)
/// so it ends only the script's call, as an error, instead of the server (a panic can't unwind
/// into Lua's C, so it would abort).
unsafe extern "C" fn guarded(l: *mut lua_State) -> c_int {
    let f: Prim = std::mem::transmute::<*mut c_void, Prim>(lua_touserdata(l, lua_upvalueindex(1)));
    let got = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| f(l)));
    let s = inner(l);
    let msg = match got {
        Ok(n) => match s.pending.take() {
            None => return n,
            Some(m) => m,
        },
        Err(p) => {
            s.pending = None;
            let why = p.downcast_ref::<&str>().map(|m| m.to_string()).or_else(|| p.downcast_ref::<String>().cloned()).unwrap_or_default();
            s.say(format!("a call into the server failed (a server bug): {why}"));
            "the server failed in this call (logged)".to_string()
        }
    };
    lua_pushlstring(l, msg.as_ptr() as *const c_char, msg.len());
    drop(msg);
    lua_error(l)
}

unsafe fn push_prim(l: *mut lua_State, f: Prim) {
    lua_pushlightuserdata(l, f as *mut c_void);
    lua_pushcclosure(l, guarded, 1);
}

unsafe fn push_str(l: *mut lua_State, s: &str) {
    lua_pushlstring(l, s.as_ptr() as *const c_char, s.len());
}

unsafe fn to_string(l: *mut lua_State, idx: c_int) -> Option<String> {
    let mut len = 0;
    let p = lua_tolstring(l, idx, &mut len);
    (!p.is_null()).then(|| String::from_utf8_lossy(std::slice::from_raw_parts(p as *const u8, len)).into_owned())
}

/// `luaL_tolstring` of each value from `from`, tab-separated (popping what it pushes).
unsafe fn values_text(l: *mut lua_State, from: c_int) -> String {
    let mut out = String::new();
    for i in from..=lua_gettop(l) {
        let mut len = 0;
        let p = luaL_tolstring(l, i, &mut len);
        if i > from {
            out.push('\t');
        }
        out.push_str(&String::from_utf8_lossy(std::slice::from_raw_parts(p as *const u8, len)));
        lua_settop(l, -2);
    }
    out
}

fn c(s: &str) -> CString {
    CString::new(s).unwrap()
}

impl Inner {
    fn say(&mut self, line: String) {
        self.log.push(line);
    }

    /// A protected call with the budget: `nargs` above the function on the stack, `nresults`
    /// kept on success; on an error its message is logged with `what` and false returned.
    unsafe fn call(&mut self, nargs: c_int, nresults: c_int, what: &str) -> bool {
        self.left = self.budget;
        self.over = false;
        lua_sethook(self.l, Some(hook), LUA_MASKCOUNT, 1000);
        let r = lua_pcallk(self.l, nargs, nresults, 0, 0, None);
        lua_sethook(self.l, None, 0, 0);
        if r != LUA_OK {
            let m = to_string(self.l, -1).unwrap_or_else(|| "an error".into());
            lua_settop(self.l, -2);
            self.say(format!("{what}: {m}"));
            return false;
        }
        true
    }

    /// The API's Lua side (lua/prelude.lua), given the primitives; its returned table kept.
    unsafe fn prelude(&mut self) -> bool {
        const TEXT: &str = include_str!("lua/prelude.lua");
        if luaL_loadbufferx(self.l, TEXT.as_ptr() as *const c_char, TEXT.len(), c"=prelude".as_ptr(), c"t".as_ptr()) != LUA_OK {
            let m = to_string(self.l, -1).unwrap_or_default();
            lua_settop(self.l, -2);
            self.say(format!("the prelude doesn't load: {m}"));
            return false;
        }
        lua_createtable(self.l, 0, 8);
        npc::open(self.l);
        talk::open(self.l);
        story::open(self.l);
        places::open(self.l);
        if !self.call(1, 1, "the prelude") {
            return false;
        }
        self.api = luaL_ref(self.l, LUA_REGISTRYINDEX);
        true
    }

    /// Every handler of a player event, each called through the prelude's player_event.
    unsafe fn emit_player(&mut self, ev: &PlayerEvent) {
        let (event, peer, name, left, place) = match ev {
            PlayerEvent::Join(p, n) => ("join", *p, n, false, None),
            PlayerEvent::Leave(p, n) => ("leave", *p, n, true, None),
            PlayerEvent::Enter(p, n, pl, sv) => ("enter", *p, n, false, Some((*pl, *sv))),
        };
        let field = self.players.get(&peer).and_then(|p| p.field);
        let refs: Vec<c_int> = self.handlers.iter().filter(|(e, _)| e == event).map(|&(_, r)| r).collect();
        let mut runs = refs.len();
        if runs == 0 && left {
            runs = 1; // (the prelude still lets go of their handle)
        }
        for i in 0..runs {
            lua_rawgeti(self.l, LUA_REGISTRYINDEX, self.api as i64);
            lua_getfield(self.l, -1, c"player_event".as_ptr());
            lua_rotate(self.l, -2, -1);
            lua_settop(self.l, -2);
            match refs.get(i) {
                Some(&r) => {
                    lua_rawgeti(self.l, LUA_REGISTRYINDEX, r as i64);
                }
                None => {
                    lua_getglobal(self.l, c"type".as_ptr()); // (a harmless function)
                }
            }
            lua_pushinteger(self.l, peer as i64);
            push_str(self.l, name);
            lua_pushboolean(self.l, (left && i + 1 == runs) as c_int);
            let mut n = 4;
            if let Some((pl, sv)) = place {
                for v in pl {
                    lua_pushinteger(self.l, v as i64);
                }
                lua_pushinteger(self.l, sv as i64);
                match field {
                    Some(id) => lua_pushinteger(self.l, id as i64),
                    None => lua_pushnil(self.l),
                }
                n += 7;
            }
            self.call(n, 0, &format!("on(\"{event}\")"));
        }
    }

    unsafe fn emit(&mut self, event: &str) {
        let refs: Vec<c_int> = self.handlers.iter().filter(|(e, _)| e == event).map(|&(_, r)| r).collect();
        for r in refs {
            lua_rawgeti(self.l, LUA_REGISTRYINDEX, r as i64);
            self.call(0, 0, &format!("on(\"{event}\")"));
        }
    }

    /// A chunk of text, run (its errors logged).
    unsafe fn run_text(&mut self, text: &str, name: &str) -> bool {
        let chunk = c(&format!("@{name}"));
        if luaL_loadbufferx(self.l, text.as_ptr() as *const c_char, text.len(), chunk.as_ptr(), c"t".as_ptr()) != LUA_OK {
            let m = to_string(self.l, -1).unwrap_or_default();
            lua_settop(self.l, -2);
            self.say(format!("{name} doesn't load: {m}"));
            return false;
        }
        self.call(0, 0, name)
    }
}

unsafe fn l_log(l: *mut lua_State) -> c_int {
    luaL_where(l, 1);
    let where_ = to_string(l, -1).unwrap_or_default();
    lua_settop(l, -2);
    let mut text = values_text(l, 1);
    if text.len() > 2000 {
        let mut cut = 2000;
        while !text.is_char_boundary(cut) {
            cut -= 1;
        }
        text.truncate(cut);
        text.push_str(" ...");
    }
    inner(l).say(format!("{where_}{text}")); // (luaL_where's "file:line: ", or nothing)
    0
}

unsafe fn l_on(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let Some(ev) = (lua_type(l, 1) == LUA_TSTRING).then(|| to_string(l, 1)).flatten() else {
        return raise(l, "on(event, fn): the event is a string".into());
    };
    if lua_type(l, 2) != LUA_TFUNCTION {
        drop(ev);
        return raise(l, "on(event, fn): fn is a function".into());
    }
    if s.handlers.len() >= MAX_HANDLERS {
        drop(ev);
        return raise(l, "too many handlers".into());
    }
    lua_pushvalue(l, 2);
    let r = luaL_ref(l, LUA_REGISTRYINDEX);
    s.handlers.push((ev, r));
    0
}

unsafe fn l_every(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let mut ok = 0;
    let secs = lua_tonumberx(l, 1, &mut ok);
    if ok == 0 || lua_type(l, 2) != LUA_TFUNCTION {
        return raise(l, "every(seconds, fn)".into());
    }
    if s.timers.len() >= MAX_TIMERS {
        return raise(l, "too many timers".into());
    }
    let every = Duration::from_secs_f64(if secs.is_finite() { secs.clamp(0.05, 1e9) } else { 0.05 });
    lua_pushvalue(l, 2);
    let func = luaL_ref(l, LUA_REGISTRYINDEX);
    let id = s.next_timer;
    s.next_timer += 1;
    s.timers.push(Timer { id, every, due: Instant::now() + every, func, over: 0 });
    lua_pushinteger(l, id);
    1
}

unsafe fn l_cancel(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let mut ok = 0;
    let id = lua_tointegerx(l, 1, &mut ok);
    if ok == 0 {
        return raise(l, "cancel(id)".into());
    }
    let found = match s.timers.iter().position(|t| t.id == id) {
        Some(i) => {
            let t = s.timers.remove(i);
            luaL_unref(l, LUA_REGISTRYINDEX, t.func);
            true
        }
        None => false,
    };
    lua_pushboolean(l, found as c_int);
    1
}

unsafe fn l_role(l: *mut lua_State) -> c_int {
    let s = inner(l);
    push_str(l, &s.role.clone());
    1
}

unsafe fn l_time(l: *mut lua_State) -> c_int {
    lua_pushnumber(l, inner(l).started.elapsed().as_secs_f64());
    1
}

/// load(text [, name [, mode [, env]]]): Lua's, text only (bytecode isn't checked by Lua: it
/// could do anything to the state), from a string only.
unsafe fn l_load(l: *mut lua_State) -> c_int {
    if lua_type(l, 1) != LUA_TSTRING {
        return raise(l, "load: text only (a string)".into());
    }
    let mut len = 0;
    let text = lua_tolstring(l, 1, &mut len);
    let name = if lua_type(l, 2) == LUA_TSTRING { lua_tolstring(l, 2, std::ptr::null_mut()) } else { c"=(load)".as_ptr() };
    let env = lua_type(l, 4) != LUA_TNONE;
    if luaL_loadbufferx(l, text, len, name, c"t".as_ptr()) != LUA_OK {
        lua_pushnil(l);
        lua_rotate(l, -2, 1);
        return 2;
    }
    if env {
        lua_pushvalue(l, 4);
        if lua_setupvalue(l, -2, 1).is_null() {
            lua_settop(l, -2);
        }
    }
    1
}

unsafe fn set_fn(l: *mut lua_State, name: &std::ffi::CStr, f: Prim) {
    push_prim(l, f);
    lua_setfield(l, -2, name.as_ptr());
}

unsafe fn register(l: *mut lua_State, name: &str, f: Prim) {
    push_prim(l, f);
    lua_setglobal(l, c(name).as_ptr());
}

unsafe fn open_sandbox(l: *mut lua_State) {
    let libs: [(&std::ffi::CStr, lua_CFunction); 6] =
        [(c"_G", luaopen_base), (c"table", luaopen_table), (c"string", luaopen_string), (c"math", luaopen_math), (c"utf8", luaopen_utf8), (c"coroutine", luaopen_coroutine)];
    for (name, f) in libs {
        luaL_requiref(l, name.as_ptr(), f, 1);
        lua_settop(l, -2);
    }
    for name in ["dofile", "loadfile", "collectgarbage", "require"] {
        lua_pushnil(l);
        lua_setglobal(l, c(name).as_ptr());
    }
    lua_getglobal(l, c"string".as_ptr());
    lua_pushnil(l);
    lua_setfield(l, -2, c"dump".as_ptr());
    lua_settop(l, -2);
    register(l, "load", l_load);
    register(l, "print", l_log);
    register(l, "log", l_log);
    register(l, "on", l_on);
    register(l, "every", l_every);
    register(l, "cancel", l_cancel);
    lua_createtable(l, 0, 2);
    push_prim(l, l_role);
    lua_setfield(l, -2, c"role".as_ptr());
    push_prim(l, l_time);
    lua_setfield(l, -2, c"time".as_ptr());
    lua_setglobal(l, c"server".as_ptr());
}

impl Host {
    /// A new state for `role` ("own": the mmo server runs every place itself), nothing loaded.
    pub fn new(dir: &Path, role: &str) -> Option<Host> {
        let mut inner = Box::new(Inner {
            l: std::ptr::null_mut(),
            cap: memory_setting(),
            bytes: 0,
            budget: budget_setting(),
            left: 0,
            over: false,
            handlers: Vec::new(),
            timers: Vec::new(),
            next_timer: 1,
            role: role.into(),
            dir: dir.into(),
            started: Instant::now(),
            log: Vec::new(),
            pending: None,
            api: LUA_NOREF,
            npcs: Default::default(),
            looks: Vec::new(),
            looks_changed: false,
            next_npc: 1,
            out: Vec::new(),
            players: Default::default(),
            leaving: Default::default(),
            events: Vec::new(),
            talks: Vec::new(),
            answers: Vec::new(),
            class_answers: Vec::new(),
            orders: Default::default(),
            next_ticket: 1,
            exchange_answers: Vec::new(),
            item_ok: Box::new(|c, _| c < 16),
            item_find: Box::new(|_| Vec::new()),
            item_name: Box::new(|_, _| None),
            data: None,
            saved: Instant::now(),
            places: Default::default(),
            stories: Vec::new(),
            told: Default::default(),
            spawned: Default::default(),
            kills: Vec::new(),
        });
        unsafe {
            let ud = &mut *inner as *mut Inner as *mut c_void;
            let seed = (Instant::now().elapsed().as_nanos() as u32) ^ (std::process::id().rotate_left(16)) ^ (ud as usize as u32);
            inner.l = lua_newstate(alloc, ud, seed);
            if inner.l.is_null() {
                return None;
            }
            open_sandbox(inner.l);
            if !inner.prelude() {
                let log = std::mem::take(&mut inner.log);
                lua_close(inner.l);
                for l in log {
                    eprintln!("imoq_script: {l}");
                }
                return None;
            }
        }
        Some(Host { inner })
    }

    /// A new state with the directory's `*.lua` loaded in name order, then on("load").
    pub fn start(dir: &Path, role: &str) -> Option<Host> {
        let mut h = Host::new(dir, role)?;
        h.load_all();
        Some(h)
    }

    /// The content folder's scripts, into a state made with `new` (after its settings).
    pub fn load(&mut self) {
        self.load_all();
    }

    fn load_all(&mut self) {
        let s = &mut *self.inner;
        let mut files: Vec<PathBuf> =
            std::fs::read_dir(&s.dir).map(|d| d.filter_map(|e| e.ok()).map(|e| e.path()).filter(|p| p.is_file() && p.extension().is_some_and(|x| x == "lua")).collect()).unwrap_or_default();
        files.sort();
        let mut ok = 0;
        for f in &files {
            let name = f.file_name().unwrap().to_string_lossy().to_string();
            match std::fs::read(f) {
                Ok(b) => ok += unsafe { s.run_text(&String::from_utf8_lossy(&b), &name) } as usize,
                Err(e) => s.say(format!("{name} doesn't read: {e}")),
            }
        }
        if files.is_empty() {
            s.say(format!("no scripts in {}", s.dir.display()));
        } else {
            s.say(format!("{ok} of {} scripts loaded from {} ({})", files.len(), s.dir.display(), s.role));
        }
        unsafe { s.emit("load") };
    }

    /// The scripts loaded again into a new state (`reload`).
    pub fn reload(&mut self) {
        self.save_data();
        let (dir, role) = (self.inner.dir.clone(), self.inner.role.clone());
        let mut log = std::mem::take(&mut self.inner.log);
        let mut out = std::mem::take(&mut self.inner.out);
        if !self.inner.npcs.is_empty() {
            out.push(Out::All(npc::clear_msg())); // (its NPCs go with it: a reload makes its own)
        }
        log.push("reloading the scripts".into());
        if let Some(mut h) = Host::new(&dir, &role) {
            h.inner.log = log;
            h.inner.out = out;
            h.inner.looks_changed = !self.inner.looks.is_empty(); // (the looks go with the NPCs)
            h.inner.players = std::mem::take(&mut self.inner.players); // (still on: no join again)
            h.inner.item_ok = std::mem::replace(&mut self.inner.item_ok, Box::new(|_, _| false));
            h.inner.item_find = std::mem::replace(&mut self.inner.item_find, Box::new(|_| Vec::new()));
            h.inner.item_name = std::mem::replace(&mut self.inner.item_name, Box::new(|_, _| None));
            h.inner.orders = std::mem::take(&mut self.inner.orders); // (their games still answer these)
            h.inner.next_ticket = self.inner.next_ticket;
            h.inner.data = self.inner.data.take();
            h.inner.places = std::mem::take(&mut self.inner.places); // (on("place") again for the new scripts)
            h.inner.stories = std::mem::take(&mut self.inner.stories); // (a reload inside with_stories)
            h.load_all();
            *self = h;
        } else {
            self.inner.log = log;
            self.inner.say("the scripts' state couldn't be made".into());
        }
    }

    /// Text run as the console's `lua CODE`: as an expression first (its values logged), else as
    /// statements.
    pub fn eval(&mut self, code: &str) {
        let s = &mut *self.inner;
        unsafe {
            let top = lua_gettop(s.l);
            let expr = format!("return {code}");
            if luaL_loadbufferx(s.l, expr.as_ptr() as *const c_char, expr.len(), c"=console".as_ptr(), c"t".as_ptr()) != LUA_OK {
                lua_settop(s.l, top);
                if luaL_loadbufferx(s.l, code.as_ptr() as *const c_char, code.len(), c"=console".as_ptr(), c"t".as_ptr()) != LUA_OK {
                    let m = to_string(s.l, -1).unwrap_or_default();
                    lua_settop(s.l, top);
                    s.say(format!("console: {m}"));
                    return;
                }
            }
            if s.call(0, LUA_MULTRET, "console") && lua_gettop(s.l) > top {
                let out = values_text(s.l, top + 1);
                lua_settop(s.l, top);
                s.say(format!("= {out}"));
            }
        }
    }

    /// The timers that are due at `now`, each its own call; one that runs out of budget twice in
    /// a row is cancelled.
    pub fn frame(&mut self, now: Instant) {
        let s = &mut *self.inner;
        for ev in std::mem::take(&mut s.events) {
            unsafe { s.emit_player(&ev) };
            if let PlayerEvent::Leave(peer, _) = ev {
                s.leaving.remove(&peer);
            }
        }
        unsafe { s.places_frame() };
        for (peer, npc) in std::mem::take(&mut s.talks) {
            unsafe { s.talk(peer, npc, now) };
        }
        for (peer, ask, choice) in std::mem::take(&mut s.answers) {
            unsafe { s.answer(peer, ask, choice) };
        }
        for (peer, ticket, result, need) in std::mem::take(&mut s.class_answers) {
            unsafe { s.order_answer(c"class_answer", "set_class's answer", peer, ticket, result, need) };
        }
        for (peer, ticket, result, need) in std::mem::take(&mut s.exchange_answers) {
            unsafe { s.order_answer(c"exchange_answer", "exchange's answer", peer, ticket, result, need) };
        }
        if now.saturating_duration_since(s.saved) >= Duration::from_secs(30) {
            s.saved = now;
            unsafe { s.save(None) };
        }
        let due: Vec<i64> = s.timers.iter().filter(|t| t.due <= now).map(|t| t.id).collect();
        for id in due {
            let Some(t) = s.timers.iter_mut().find(|t| t.id == id) else { continue }; // (a timer may cancel another)
            t.due = (t.due + t.every).max(now);
            let func = t.func;
            unsafe {
                lua_rawgeti(s.l, LUA_REGISTRYINDEX, func as i64);
                s.call(0, 0, &format!("every (timer {id})"));
            }
            let over = s.over;
            if let Some(i) = s.timers.iter().position(|t| t.id == id) {
                let t = &mut s.timers[i];
                t.over = if over { t.over + 1 } else { 0 };
                if t.over >= 2 {
                    let t = s.timers.remove(i);
                    unsafe { luaL_unref(s.l, LUA_REGISTRYINDEX, t.func) };
                    s.say(format!("timer {id} cancelled: it ran out of its budget twice in a row"));
                }
            }
        }
    }

    /// A player is coming on: the scripts hear of them once their character's name is known.
    pub fn player_coming(&mut self, peer: Peer) {
        self.inner.players.insert(peer, Player::default());
    }

    /// Their character's name: at first `on("join")` (at the next frame), later their new name.
    pub fn player_named(&mut self, peer: Peer, name: &str) {
        let s = &mut *self.inner;
        let Some(p) = s.players.get_mut(&peer) else { return };
        if name.is_empty() || p.name == name {
            return;
        }
        let first = p.name.is_empty();
        p.name = name.into();
        if first {
            p.first_name = name.into();
            s.events.push(PlayerEvent::Join(peer, name.into()));
        }
    }

    /// A player whose name is known came on.
    #[cfg(test)]
    pub fn player_joined(&mut self, peer: Peer, name: &str) {
        self.player_coming(peer);
        self.player_named(peer, name);
    }

    /// Where a player's game says they are; a new place is `on("enter")` at the next frame.
    pub fn player_at(&mut self, peer: Peer, place: [i32; 5], server: i32, pos: [f32; 3]) {
        let s = &mut *self.inner;
        let Some(p) = s.players.get_mut(&peer).filter(|p| !p.name.is_empty()) else { return }; // (join first)
        p.pos = Some(pos);
        p.server = server;
        if p.place != Some(place) {
            p.place = Some(place);
            s.events.push(PlayerEvent::Enter(peer, p.name.clone(), place, server));
        }
    }

    /// A player went (`on("leave")` at the next frame).
    pub fn player_left(&mut self, peer: Peer) {
        let s = &mut *self.inner;
        if let Some(p) = s.players.remove(&peer).filter(|p| !p.name.is_empty()) {
            s.orders.retain(|k, _| k.0 != peer);
            s.events.push(PlayerEvent::Leave(peer, p.name.clone()));
            s.leaving.insert(peer, p);
        }
    }

    /// Their account, once the server knows it (their data's file).
    pub fn player_account(&mut self, peer: Peer, key: &str) {
        if let Some(p) = self.inner.players.get_mut(&peer) {
            p.account = Some(key.into());
        }
    }

    /// kTalk: a player used the action button on an NPC (heard at the next frame, if they're by it).
    pub fn talk(&mut self, peer: Peer, npc: u16) {
        if self.inner.talks.len() < 64 {
            self.inner.talks.push((peer, npc));
        }
    }

    /// kDialogAnswer: a player's answer to a question (choice from 1, 0 backed out).
    pub fn answer(&mut self, peer: Peer, ask: u16, choice: u8) {
        if self.inner.answers.len() < 64 {
            self.inner.answers.push((peer, ask, choice));
        }
    }

    /// kClass: a class change made or refused, as their game says; what it cost, when made.
    pub fn class_answer(&mut self, peer: Peer, ticket: u16, result: u8, need: u8) -> Vec<Change> {
        if self.inner.class_answers.len() >= 64 {
            return Vec::new();
        }
        self.inner.class_answers.push((peer, ticket, result, need));
        self.settle(peer, talk::K_CLASS, ticket, result == 0)
    }

    /// kExchange: an exchange made or refused, as their game says; what changed hands, when made.
    pub fn exchange_answer(&mut self, peer: Peer, ticket: u16, result: u8, need: u8) -> Vec<Change> {
        if self.inner.exchange_answers.len() >= 64 {
            return Vec::new();
        }
        self.inner.exchange_answers.push((peer, ticket, result, need));
        self.settle(peer, talk::K_EXCHANGE, ticket, result == 0)
    }

    /// An order answered (once): what the player carries kept as it is now, and what changed.
    fn settle(&mut self, peer: Peer, kind: u8, ticket: u16, made: bool) -> Vec<Change> {
        let Some(changes) = self.inner.orders.remove(&(peer, kind, ticket)).filter(|_| made) else { return Vec::new() };
        if let Some(items) = self.inner.players.get_mut(&peer).and_then(|p| p.items.as_mut()) {
            for &(item, n) in &changes {
                let have = (items.get(&item).copied().unwrap_or(0) as i16 + n).clamp(0, 99) as u8;
                if have == 0 {
                    items.remove(&item);
                } else {
                    items.insert(item, have);
                }
            }
        }
        changes
    }

    /// Their class and level, as their game says (kInfo).
    pub fn player_class(&mut self, peer: Peer, class: i32, level: i32) {
        if let (Some(p), 0..=5, 1..=255) = (self.inner.players.get_mut(&peer), class, level) {
            p.class_level = Some((class as u8, level as u8));
        }
    }

    /// kInventory: what a player carries, as their game says.
    pub fn inventory(&mut self, peer: Peer, items: &[((u8, u16), u8)]) {
        if let Some(p) = self.inner.players.get_mut(&peer) {
            p.items = Some(items.iter().copied().filter(|&(_, n)| n > 0).collect());
        }
    }

    /// What `give_item` and its kin accept (the game's tables).
    pub fn set_item_check(&mut self, f: impl Fn(u8, u16) -> bool + 'static) {
        self.inner.item_ok = Box::new(f);
    }

    /// The game's item names: the items of a name (any case), and an item's name.
    pub fn set_item_names(&mut self, find: impl Fn(&str) -> Vec<(u8, u16)> + 'static, name: impl Fn(u8, u16) -> Option<String> + 'static) {
        self.inner.item_find = Box::new(find);
        self.inner.item_name = Box::new(name);
    }

    /// Where players' data is kept (`<dir>/players/<account or name>.json`).
    pub fn set_data_dir(&mut self, dir: &Path) {
        self.inner.data = Some(Box::new(Files(dir.join("players"))));
    }

    /// Players' data kept elsewhere: the server's database (milestone 9).
    pub fn set_data_store(&mut self, store: Box<dyn DataStore>) {
        self.inner.data = Some(store);
    }

    /// Every player's data to their files now (as when the scripts stop).
    pub fn save_data(&mut self) {
        unsafe { self.inner.save(None) };
    }

    /// The places this server runs now (7h5): a new one with kinds known is on("place").
    pub fn sync_places(&mut self, places: Vec<PlaceView>) {
        let s = &mut *self.inner;
        s.places = places.into_iter().map(|p| (p.id, p)).collect();
        s.told.retain(|id| s.places.contains_key(id));
        s.spawned.retain(|id, _| s.places.contains_key(id));
    }

    /// Which place this server runs a player is in.
    pub fn player_field(&mut self, peer: Peer, id: Option<u32>) {
        if let Some(p) = self.inner.players.get_mut(&peer) {
            p.field = id;
        }
    }

    /// An enemy died in a place (on("kill") at the next frame).
    pub fn kill(&mut self, place: u32, kind: i32, by: Option<Peer>, pos: [f32; 3]) {
        if self.inner.kills.len() < 256 {
            self.inner.kills.push((place, kind, by, pos));
        }
    }

    /// `f` with players' stories readable by the scripts (`player:story()` and kin, 7h6): the
    /// server's own copies, lent only for the call (the scripts read them, never change them).
    pub fn with_stories<R>(&mut self, stories: &[(Peer, &imoq_data::story::Story)], f: impl FnOnce(&mut Host) -> R) -> R {
        self.inner.stories = stories.iter().map(|&(p, s)| (p, s as *const _)).collect();
        let r = f(self);
        self.inner.stories.clear();
        r
    }

    /// Messages for players' games since the last take.
    pub fn take_out(&mut self) -> Vec<Out> {
        std::mem::take(&mut self.inner.out)
    }

    /// The NPC looks to offer (number, the blob), when they changed since the last call (gap 7).
    pub fn take_looks(&mut self) -> Option<Vec<(u8, Vec<u8>)>> {
        std::mem::take(&mut self.inner.looks_changed).then(|| self.looks())
    }

    /// The NPC looks offered now (number, the blob).
    pub fn looks(&self) -> Vec<(u8, Vec<u8>)> {
        self.inner.looks.iter().enumerate().map(|(i, k)| (i as u8, k.blob.clone())).collect()
    }

    /// What a player who just joined is sent: every NPC as it is now.
    pub fn greeting(&self) -> Vec<Vec<u8>> {
        let now = Instant::now();
        self.inner.npcs.values().map(|n| n.msg(now)).collect()
    }

    /// The scripts' NPCs.
    pub fn npcs(&self) -> impl Iterator<Item = &Npc> {
        self.inner.npcs.values()
    }

    /// The log lines since the last take.
    pub fn take_log(&mut self) -> Vec<String> {
        std::mem::take(&mut self.inner.log)
    }

    /// Bytes the state holds.
    pub fn memory(&self) -> usize {
        self.inner.bytes
    }

    /// Timers set.
    pub fn timers(&self) -> usize {
        self.inner.timers.len()
    }
}

impl Drop for Host {
    fn drop(&mut self) {
        unsafe {
            self.inner.save(None);
            lua_close(self.inner.l);
        }
    }
}

#[cfg(test)]
mod tests;
