//! The players' slots in the owner's Archipelago room (archipelago.rs): who plays which, what the
//! room holds back of their stories, and their finds. The game shows it all and gives the items
//! (port/net/archipelago.cpp).
//!
//! kRoom messages, little-endian; a text is a length byte and that many bytes. A long list comes in
//! parts, the first of them (`first` 1, or index 0) starting it anew.
//!   To a player   [62, 0, state, reason, text]: 0 there's a room here (who are you?), 1 it can't be
//!                   reached (text), 2 the slot is in, 3 it was refused (reason, text)
//!                 [62, 1, seed text, n, n of (key text, value i32)]: the room, the slot's numbers
//!                 [62, 2, first, ids u32...]: the slot's locations
//!                 [62, 3, index u16, (id u32, name, from)...]: its items ("" from: its own, or the room's)
//!                 [62, 4, (location u32, name, whose)...]: what its locations hold ("" its own)
//!   From a player [62, 0, slot text]: their slot's name ("": none)
//!                 [62, 1, first, last, drain, ending u16, ids u32...]: what their save plays with
//!                   (nothing: it's no room's): held back in their story here too
//!                 [62, 2, ids u32...]: locations found
//!                 [62, 3]: the goal
//!                 [62, 4, n u16]: their save has the first n of its items. The game puts an item in
//!                   and says so at once, before what they carry next: its source here, once each

use std::collections::{BTreeMap, BTreeSet};
use std::sync::Arc;

use imoq_net::Peer;
use imoq_world::story::Held;

use super::archipelago::{Link, News, Refusal};
use super::{log, proto, Server, FRAMES_PER_SECOND};

const K: u8 = proto::K_ROOM;
/// A message's bytes at most (net's is 1024), a slot name's, and a slot's locations'.
const PART: usize = 900;
const NAME: usize = 64;
const LOCATIONS: usize = 4096;
/// The items' categories past the bag's and the key items.
const KEYWORDS: u32 = 16;
const MEMBERS: u32 = 17;
/// A player's connections to the room are at least this far apart.
const BETWEEN: u64 = 3 * FRAMES_PER_SECOND as u64;

#[derive(Default)]
pub struct Slot {
    name: String,
    link: Option<Link>,
    /// The frame it may be opened (again), while it waits for that.
    due: Option<u64>,
    opened: Option<u64>,
    /// The slot's locations, once the room told them.
    locations: BTreeSet<u32>,
    /// What the player's save plays with, and the parts of it so far.
    pub held: Arc<Held>,
    coming: Vec<u32>,
    /// The slot's items (ids), how many of them count as given, and how many their save says it has:
    /// fewer once they load an older save, whose later items come again.
    items: Vec<u32>,
    given: Option<usize>,
    says: usize,
}

/// The items of a slot that `n` in their save makes new, and `given` from now on. Fewer than
/// before counts only out of the fields run here: a save is never loaded in one.
fn newly(given: Option<usize>, n: usize, in_field: bool, items: usize) -> (std::ops::Range<usize>, usize) {
    match given {
        None => (0..0, n),
        Some(g) if n < g => (0..0, if in_field { g } else { n }),
        Some(g) => (g.min(items)..n.min(items), n),
    }
}

fn text(out: &mut Vec<u8>, s: &str) {
    let mut n = s.len().min(120);
    while !s.is_char_boundary(n) {
        n -= 1;
    }
    out.push(n as u8);
    out.extend_from_slice(&s.as_bytes()[..n]);
}

fn state(state: u8, reason: u8, why: &str) -> Vec<u8> {
    let mut m = vec![K, 0, state, reason];
    text(&mut m, why);
    m
}

/// `each` in messages of `PART` bytes at most, `head(n)` before those from the nth on. One at least.
fn parts(head: impl Fn(usize) -> Vec<u8>, each: impl Iterator<Item = Vec<u8>>) -> Vec<Vec<u8>> {
    let mut out = vec![head(0)];
    for (n, e) in each.enumerate() {
        if out.last().unwrap().len() + e.len() > PART {
            out.push(head(n));
        }
        out.last_mut().unwrap().extend(e);
    }
    out
}

fn ids(b: &[u8]) -> Option<Vec<u32>> {
    (b.len() % 4 == 0).then(|| b.chunks(4).map(|c| u32::from_le_bytes(c.try_into().unwrap())).collect())
}

/// What a piece of news is to the player, in messages.
fn messages(n: &News) -> Vec<Vec<u8>> {
    match n {
        News::Connected { seed, locations, data, .. } => {
            let mut room = vec![K, 1];
            text(&mut room, seed);
            let at = room.len();
            room.push(0);
            for (k, v) in data {
                if room.len() + k.len() + 5 <= PART && room[at] < 255 {
                    text(&mut room, k);
                    room.extend_from_slice(&(*v as i32).to_le_bytes());
                    room[at] += 1;
                }
            }
            let mut out = vec![room];
            out.extend(parts(|n| vec![K, 2, (n == 0) as u8], locations.iter().map(|&l| (l as u32).to_le_bytes().to_vec())));
            out.push(state(2, 0, ""));
            out
        }
        News::Refused(why, text) => {
            let reason = match why {
                Refusal::Slot => 1,
                Refusal::Password => 2,
                Refusal::Game => 3,
                Refusal::Version => 4,
                Refusal::Other => 5,
            };
            vec![state(3, reason, text)]
        }
        News::Lost(why) => vec![state(1, 0, why)],
        News::Items { index, items } => parts(
            |n| [&[K, 3][..], &((index + n) as u16).to_le_bytes()].concat(),
            items.iter().map(|i| {
                let mut b = (i.id as u32).to_le_bytes().to_vec();
                text(&mut b, &i.name);
                text(&mut b, &i.from);
                b
            }),
        ),
        News::Placed(all) => parts(
            |_| vec![K, 4],
            all.iter().map(|(l, (name, whose))| {
                let mut b = (*l as u32).to_le_bytes().to_vec();
                text(&mut b, name);
                text(&mut b, whose.as_deref().unwrap_or(""));
                b
            }),
        ),
        News::Room { .. } | News::Said(_) => Vec::new(),
    }
}

impl Server {
    /// A player is here: told there's a room, if there is one.
    pub fn slot_joined(&mut self, peer: Peer) {
        if self.room.is_some() {
            self.send(peer, &state(0, 0, ""), true);
        }
    }

    pub fn slot_left(&mut self, peer: Peer) {
        self.slots.remove(&peer);
    }

    /// kRoom from a player.
    pub fn slot_message(&mut self, peer: Peer, data: &[u8]) {
        if self.room.is_none() || data.len() < 2 {
            return;
        }
        let frame = self.frame as u64;
        let s = self.slots.entry(peer).or_default();
        match (data[1], &data[2..]) {
            (0, [n, name @ ..]) if name.len() == *n as usize && name.len() <= NAME => {
                let Ok(name) = std::str::from_utf8(name) else { return };
                let name: String = name.trim().chars().filter(|c| !c.is_control()).collect();
                if name.is_empty() {
                    s.link = None;
                    s.due = None;
                } else {
                    s.due = Some(s.opened.map_or(frame, |f| f + BETWEEN));
                }
                s.locations.clear();
                s.items.clear();
                s.given = None;
                s.name = name;
            }
            (1, [first, last, drain, e0, e1, rest @ ..]) => {
                let Some(more) = ids(rest) else { return };
                if *first != 0 {
                    s.coming.clear();
                }
                if s.coming.len() + more.len() > LOCATIONS {
                    return;
                }
                s.coming.extend(more);
                if *last != 0 {
                    let held = Held::new(std::mem::take(&mut s.coming), *drain != 0, u16::from_le_bytes([*e0, *e1]) as i32);
                    if held != *s.held {
                        log(&format!("archipelago: player {peer}'s save plays with {} event locations{}, goal ending {}", held.len(), if held.drain { " and the Data Drain" } else { "" }, held.ending));
                        s.held = Arc::new(held);
                    }
                }
            }
            (2, rest) => {
                let Some(found) = ids(rest) else { return };
                for l in found {
                    self.slot_found(peer, l, "their game");
                }
            }
            (3, []) => self.slot_goal(peer),
            (4, [a, b]) => self.slot_took(peer, u16::from_le_bytes([*a, *b]) as usize),
            _ => {}
        }
    }

    /// Whether a location is one of their slot's.
    pub fn slot_has(&self, peer: Peer, location: Option<u32>) -> bool {
        location.is_some_and(|l| self.slots.get(&peer).is_some_and(|s| s.locations.contains(&l)))
    }

    /// A player's find, to the room (when it's a location of their slot's, once that's known).
    pub fn slot_found(&mut self, peer: Peer, location: u32, how: &str) {
        let Some(s) = self.slots.get(&peer) else { return };
        let Some(link) = &s.link else { return };
        if s.locations.is_empty() || s.locations.contains(&location) {
            link.found(location as i64);
            log(&format!("archipelago: player {peer} ({}) found {location} ({how})", s.name));
        }
    }

    /// Their save has the first `n` of the slot's items: the new ones came from the room, to their
    /// bag's check and to their story.
    fn slot_took(&mut self, peer: Peer, n: usize) {
        let in_field = self.conns.get(&peer).is_some_and(|c| c.field.is_some());
        let Some(s) = self.slots.get_mut(&peer) else { return };
        let (new, given) = newly(s.given, n, in_field, s.items.len());
        if s.given.is_none_or(|g| given < g) {
            log(&format!("archipelago: player {peer} ({})'s save has {n} of its items", s.name));
        }
        s.given = Some(given);
        s.says = n;
        for id in s.items[new.clone()].to_vec() {
            self.room_item(peer, id);
        }
        if !new.is_empty() {
            let name = &self.slots[&peer].name;
            log(&format!("archipelago: player {peer} ({name}) took items {} to {}", new.start, new.end - 1));
        }
    }

    /// An item is category * 1000 + id + 1 (archipelago/export_world.py).
    fn room_item(&mut self, peer: Peer, item: u32) {
        let Some(item) = item.checked_sub(1) else { return };
        let (category, id) = (item / 1000, item % 1000);
        let tag = match category {
            0..=15 => return self.credit_gift(peer, (category as u8, id as u16), 1, "the Archipelago room"),
            KEYWORDS => 0x59,
            MEMBERS if (1..21).contains(&id) => 0x50,
            _ => return, // (the Data Drain, sprint and traps are the game's own)
        };
        if let Some(o) = self.stories.get_mut(&peer) {
            o.runner.room_gives(&imoq_world::story::Ctx { world: &self.tables.world, parody: o.facts.parody }, tag, id as i16);
            self.keep_story(peer);
        }
    }

    pub fn slot_goal(&mut self, peer: Peer) {
        let Some(s) = self.slots.get(&peer) else { return };
        if let Some(link) = &s.link {
            link.goal();
            log(&format!("archipelago: player {peer} ({}) reached the goal", s.name));
        }
    }

    /// Each frame: the slots' connections opened when due, their news told, and what each save
    /// plays with in its owner's story.
    pub fn slots_step(&mut self) {
        let Some(room) = self.room.clone() else { return };
        let frame = self.frame as u64;
        let mut out: Vec<(Peer, Vec<Vec<u8>>)> = Vec::new();
        for (&peer, s) in self.slots.iter_mut() {
            if s.due.is_some_and(|d| frame >= d) {
                s.due = None;
                s.opened = Some(frame);
                s.link = Some(room.open(&s.name));
            }
            while let Some(n) = s.link.as_ref().and_then(|l| l.next()) {
                match &n {
                    News::Connected { slot, locations, found, .. } => {
                        log(&format!("archipelago: player {peer} is {} (slot {slot}): {} of {} locations found", s.name, found.len(), locations.len()));
                        s.locations = locations.iter().map(|&l| l as u32).collect();
                    }
                    News::Refused(_, why) => log(&format!("archipelago: the room refused player {peer}'s slot {}: {why}", s.name)),
                    News::Lost(why) => log(&format!("archipelago: player {peer} ({}): {why}", s.name)),
                    News::Items { index, items } => {
                        s.items.truncate(*index);
                        s.items.extend(items.iter().map(|i| i.id as u32));
                        for (i, it) in items.iter().enumerate() {
                            let from = if it.from.is_empty() { String::new() } else { format!(" from {}", it.from) };
                            log(&format!("archipelago: {}'s item {}: {}{from}", s.name, index + i, it.name));
                        }
                    }
                    _ => {}
                }
                let refused = matches!(n, News::Refused(..));
                out.push((peer, messages(&n)));
                if refused {
                    s.link = None;
                }
            }
        }
        for (peer, s) in self.slots.iter_mut() {
            if s.given.is_some_and(|g| s.says < g) && self.conns.get(peer).is_some_and(|c| c.field.is_none()) {
                s.given = Some(s.says); // (an older save, loaded as they left a field)
            }
        }
        for (peer, all) in out {
            for m in all {
                self.send(peer, &m, true);
            }
        }
        for (p, o) in self.stories.iter_mut() {
            if let Some(s) = self.slots.get(p) {
                if !Arc::ptr_eq(&o.runner.held, &s.held) {
                    o.runner.held = s.held.clone();
                }
            }
        }
    }
}

pub type Slots = BTreeMap<Peer, Slot>;

#[cfg(test)]
mod tests {
    use super::*;
    use crate::archipelago::Item;

    #[test]
    fn each_item_counts_once() {
        assert_eq!(newly(None, 5, true, 9), (0..0, 5), "what the save came with");
        assert_eq!(newly(Some(5), 7, true, 9), (5..7, 7));
        assert_eq!(newly(Some(7), 7, true, 9), (7..7, 7));
        assert_eq!(newly(Some(7), 2, true, 9), (0..0, 7), "not again in a field");
        assert_eq!(newly(Some(7), 2, false, 9), (0..0, 2), "an older save's come again");
        assert_eq!(newly(Some(7), 60000, true, 9).0, 7..9, "no more than the room sent");
        assert!(newly(Some(60000), 60000, true, 9).0.is_empty());
    }

    #[test]
    fn long_lists_go_in_parts_that_fit() {
        let c = News::Connected { seed: "S".into(), slot: 1, locations: (1..=500).collect(), found: BTreeSet::new(), data: [("ending_group".to_string(), 116)].into() };
        let m = messages(&c);
        assert_eq!(m[0], [&[K, 1, 1, b'S', 1, 12][..], b"ending_group", &116i32.to_le_bytes()].concat());
        assert_eq!(m.last().unwrap(), &vec![K, 0, 2, 0, 0]);
        let lists = &m[1..m.len() - 1];
        assert!(lists.len() == 3 && lists.iter().all(|p| p.len() <= PART) && lists.iter().map(|p| p[2]).eq([1, 0, 0]));
        assert_eq!(lists.iter().flat_map(|p| ids(&p[3..]).unwrap()).collect::<Vec<_>>(), (1..=500).collect::<Vec<u32>>());
        let items: Vec<Item> = (0..60).map(|i| Item { id: i, from: "Mia".into(), name: "é".repeat(100) }).collect();
        let m = messages(&News::Items { index: 5, items });
        let mut at = 5;
        for p in &m {
            assert!(p.len() <= PART);
            assert_eq!(u16::from_le_bytes([p[2], p[3]]), at);
            let mut b = &p[4..];
            while !b.is_empty() {
                let n = b[4] as usize;
                assert!(n == 120 && std::str::from_utf8(&b[5..5 + n]).is_ok());
                b = &b[5 + n + 4..];
                at += 1;
            }
        }
        assert_eq!(at, 65);
        assert_eq!(messages(&News::Items { index: 0, items: Vec::new() }), [vec![K, 3, 0, 0]], "an empty list is told too");
    }
}
