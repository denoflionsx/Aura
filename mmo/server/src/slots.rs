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
//!                 [62, 3, index u16, (id u32, name, from)...]: its items ("" from: its own)
//!                 [62, 4, (location u32, name, whose)...]: what its locations hold ("" its own)
//!   From a player [62, 0, slot text]: their slot's name ("": none)
//!                 [62, 1, first, last, drain, ending u16, ids u32...]: what their save plays with
//!                   (nothing: it's no room's): held back in their story here too
//!                 [62, 2, ids u32...]: locations found
//!                 [62, 3]: the goal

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
            _ => {}
        }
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
                        for (i, it) in items.iter().enumerate() {
                            log(&format!("archipelago: {}'s item {}: {} from {}", s.name, index + i, it.name, it.from));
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
