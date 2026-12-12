//! Players' stories for the scripts (7h6, decided 2026-12-08: Lua reads the story, never changes
//! it): the server lends its copies for each call (`Host::with_stories`); one primitive answers.
use crate::ffi::*;
use crate::{inner, set_fn};
use std::os::raw::c_int;

/// story(peer, what, a, b): 1 volume, 2 clears, 3 event a complete, 4 event a's bit b, 5 event
/// status a, 6 keyword a known, 7 key item a's count, 8 how many events complete, 9 the a-th of
/// them; nil when the server has no story of theirs (or outside a lent call).
unsafe fn p_story(l: *mut lua_State) -> c_int {
    let s = inner(l);
    let peer = lua_tointegerx(l, 1, std::ptr::null_mut()) as crate::Peer;
    let Some(&(_, st)) = s.stories.iter().find(|(p, _)| *p == peer) else { return 0 };
    let st = &*st;
    let what = lua_tointegerx(l, 2, std::ptr::null_mut());
    let a = lua_tointegerx(l, 3, std::ptr::null_mut()).clamp(-1, i32::MAX as i64) as i32;
    let b = lua_tointegerx(l, 4, std::ptr::null_mut());
    let v: i64 = match what {
        1 => st.volume() as i64,
        2 => st.clears() as i64,
        3 => (st.event_word(a) >> 62 & 1) as i64,
        4 => ((0..4096).contains(&b) && st.event_bit(a, b as usize)) as i64,
        5 => st.event_status(a) as i64,
        6 => st.keyword_known(a) as i64,
        7 => st.key_item(a) as i64,
        8 => st.completed().len() as i64,
        9 => match st.completed().get((a - 1).max(0) as usize) {
            Some(&g) => g as i64,
            None => return 0,
        },
        _ => return 0,
    };
    lua_pushinteger(l, v);
    1
}

pub unsafe fn open(l: *mut lua_State) {
    set_fn(l, c"story", p_story);
}
