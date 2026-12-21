//! The places this server runs, for the scripts (7h5): `on("place")`, `server.places()`,
//! `server.enemy_kinds(place)`, `spawn_enemy`, `on("kill")`. The engine server's instance ran
//! one place; the mmo server runs many, so each has an id the scripts pass back.
use crate::ffi::*;
use crate::{inner, push_str, set_fn, Inner, Out};
use std::os::raw::c_int;

/// A place as the server tells the scripts of it.
#[derive(Debug, Clone, PartialEq, Default)]
pub struct PlaceView {
    pub id: u32,
    /// area (1 field, 2 dungeon), town (-1), zone, floor, block
    pub place: [i32; 5],
    pub server: i32,
    /// The enemy kinds it has loaded (empty until the first player's game says)
    pub kinds: Vec<i32>,
}

const MAX_SPAWNED: usize = 64;

impl Inner {
    /// on("place") for places newly known with their kinds, then on("kill") for deaths.
    pub(crate) unsafe fn places_frame(&mut self) {
        let new: Vec<u32> = self.places.values().filter(|p| !p.kinds.is_empty() && !self.told.contains(&p.id)).map(|p| p.id).collect();
        for id in new {
            self.told.insert(id);
            let refs: Vec<c_int> = self.handlers.iter().filter(|(e, _)| e == "place").map(|&(_, r)| r).collect();
            for r in refs {
                self.push_api(c"place_event");
                lua_rawgeti(self.l, LUA_REGISTRYINDEX, r as i64);
                lua_pushinteger(self.l, id as i64);
                self.call(2, 0, "on(\"place\")");
            }
        }
        for (id, kind, by, pos) in std::mem::take(&mut self.kills) {
            let refs: Vec<c_int> = self.handlers.iter().filter(|(e, _)| e == "kill").map(|&(_, r)| r).collect();
            let name = by.and_then(|p| self.players.get(&p)).filter(|p| !p.name.is_empty()).map(|p| p.name.clone());
            for r in refs {
                self.push_api(c"kill_event");
                lua_rawgeti(self.l, LUA_REGISTRYINDEX, r as i64);
                lua_pushinteger(self.l, id as i64);
                lua_pushinteger(self.l, kind as i64);
                match (by, &name) {
                    (Some(p), Some(n)) => {
                        lua_pushinteger(self.l, p as i64);
                        push_str(self.l, n);
                    }
                    _ => {
                        lua_pushnil(self.l);
                        lua_pushnil(self.l);
                    }
                }
                for v in pos {
                    lua_pushnumber(self.l, v as f64);
                }
                self.call(8, 0, "on(\"kill\")");
            }
        }
    }
}

unsafe fn int(l: *mut lua_State, i: c_int) -> i64 {
    lua_tointegerx(l, i, std::ptr::null_mut())
}

unsafe fn p_place_count(l: *mut lua_State) -> c_int {
    lua_pushinteger(l, inner(l).places.len() as i64);
    1
}

/// place_at(i): the i-th place's id (from 1).
unsafe fn p_place_at(l: *mut lua_State) -> c_int {
    let s = inner(l);
    match s.places.keys().nth((int(l, 1) - 1).max(0) as usize) {
        Some(&id) => lua_pushinteger(l, id as i64),
        None => lua_pushnil(l),
    }
    1
}

/// place_info(id): area, town, zone, floor, block, server; nothing if it isn't run here.
unsafe fn p_place_info(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let Some(p) = s.places.get(&(int(l, 1) as u32)) else { return 0 };
    for v in p.place {
        lua_pushinteger(l, v as i64);
    }
    lua_pushinteger(l, p.server as i64);
    6
}

unsafe fn p_kind_count(l: *mut lua_State) -> c_int {
    let s = inner(l);
    lua_pushinteger(l, s.places.get(&(int(l, 1) as u32)).map_or(0, |p| p.kinds.len()) as i64);
    1
}

unsafe fn p_kind_at(l: *mut lua_State) -> c_int {
    let s = inner(l);
    match s.places.get(&(int(l, 1) as u32)).and_then(|p| p.kinds.get((int(l, 2) - 1).max(0) as usize)) {
        Some(&k) => lua_pushinteger(l, k as i64),
        None => lua_pushnil(l),
    }
    1
}

/// spawn(id, kind, x, y, z): true (queued for the server), false at the cap, or nil and why.
unsafe fn p_spawn(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let id = int(l, 1) as u32;
    let kind = int(l, 2) as i32;
    let pos = [lua_tonumberx(l, 3, std::ptr::null_mut()) as f32, lua_tonumberx(l, 4, std::ptr::null_mut()) as f32, lua_tonumberx(l, 5, std::ptr::null_mut()) as f32];
    let loaded = s.places.get(&id).map(|p| p.kinds.contains(&kind));
    match loaded {
        Some(true) => {}
        _ => {
            lua_pushnil(l);
            push_str(l, &format!("kind {kind} isn't loaded in that place (server.enemy_kinds(place))"));
            return 2;
        }
    }
    let made = s.spawned.entry(id).or_insert(0);
    if *made >= MAX_SPAWNED {
        lua_pushboolean(l, 0);
        return 1;
    }
    *made += 1;
    s.out.push(Out::Spawn { place: id, kind, pos });
    lua_pushboolean(l, 1);
    1
}

pub unsafe fn open(l: *mut lua_State) {
    set_fn(l, c"place_count", p_place_count);
    set_fn(l, c"place_at", p_place_at);
    set_fn(l, c"place_info", p_place_info);
    set_fn(l, c"kind_count", p_kind_count);
    set_fn(l, c"kind_at", p_kind_at);
    set_fn(l, c"spawn", p_spawn);
}
