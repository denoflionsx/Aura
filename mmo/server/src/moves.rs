//! Staff moving players: `teleport WHO` (the staff member goes to them) and `summon WHO` (they come).
//! The server says where (kMove); the player's game makes the trip with its own gate, doors and
//! stairs (port/game/net_move.cpp), and the states it sends then say whether it got there. A game
//! from before this knows no kMove and stays where it is: the staff member is told so.
//!
//! A dungeon floor is its party's own copy: whoever is moved into another party's dungeon is in
//! that party's copy while they stay in it (`visit`). An event area is a story's: nobody is sent in.

use super::*;

/// How long a game has to get there: it waits for a scene to end first, and may load a town, a
/// field, its dungeon and the floor on the way.
const MOVE_FRAMES: u64 = 100 * FRAMES_PER_SECOND as u64;

/// A player on their way.
pub struct Move {
    who: Peer,
    name: String,
    /// Where, and the town's channel (0 outside towns).
    to: State,
    channel: u8,
    /// The staff member's account (None: the console), told how it went, and what they're told.
    by: Option<String>,
    there: String,
    until: u64,
}

impl Server {
    /// `who` goes to where `host` is; `by` is the staff member's name, for `who` when it isn't their
    /// own doing.
    pub(super) fn move_to(&mut self, who: Peer, host: Peer, by: Option<&str>, account: Option<String>) -> Result<(), String> {
        let name = |s: &Server, p: Peer| s.conns.get(&p).map(|c| Self::shown(c).to_string()).unwrap_or_default();
        let (whos, hosts) = (name(self, who), name(self, host));
        let place = |p: Peer| self.conns.get(&p).and_then(|c| c.state).filter(|s| (0..=2).contains(&s.area));
        let to = place(host).ok_or(format!("{hosts} isn't in The World now"))?;
        place(who).ok_or(format!("{whos} isn't in The World now"))?;
        if to.area != 0 && to.zone < 0 {
            return Err(format!("{hosts} is in a story area: only their own party can be there{}", if by.is_none() { " (summon brings them out)" } else { "" }));
        }
        let together = self.leader_of(who) == self.leader_of(host);
        let (channel, dungeon, theirs) = {
            let h = &self.conns[&host];
            (h.channel, h.dungeon, h.visit)
        };
        // (someone visiting a party's dungeon themselves: the same copy)
        let copy = theirs.filter(|&(_, z)| z == to.zone).map_or(host, |(p, _)| p);
        let c = self.conns.get_mut(&who).unwrap();
        c.visit = (to.area == 2 && !together).then_some((copy, to.zone));
        self.moves.retain(|m| m.who != who);
        let there = if by.is_some() { format!("{whos} is here.") } else { format!("You are with {hosts}.") };
        self.moves.push(Move { who, name: whos, to, channel, by: account, there, until: self.frame + MOVE_FRAMES });
        // another channel of the town they're in: the server's to do, their game only walks over
        if let Some(town) = self.conns[&who].state.filter(|s| to.area == 0 && s.area == 0 && s.town == to.town && self.conns[&who].channel != channel).map(|s| s.town) {
            self.to_channel(town, &[who], channel);
        }
        if let Some(by) = by {
            self.tell(who, &format!("{by} summons you."));
        }
        self.send(who, &proto::moved(&to, dungeon, together), true);
        Ok(())
    }

    /// The channel of `town` a move takes a player to.
    pub(super) fn move_channel(&self, peer: Peer, town: i8) -> Option<u8> {
        self.moves.iter().find(|m| m.who == peer && m.to.area == 0 && m.to.town == town && m.channel > 0).map(|m| m.channel)
    }

    /// Whose copy of a dungeon a player is in: their party's, or the one they were moved to.
    pub(super) fn copy_of(&self, peer: Peer, zone: i32) -> Peer {
        let own = self.leader_of(peer);
        match self.conns.get(&peer).and_then(|c| c.visit) {
            Some((host, z)) if z == zone && own == peer && !self.parties.contains_key(&peer) && self.conns.contains_key(&host) => self.leader_of(host),
            _ => own,
        }
    }

    /// A player's game said where they are: whether a move of theirs is done.
    pub(super) fn check_move(&mut self, peer: Peer) {
        let Some(s) = self.conns.get(&peer).and_then(|c| c.state) else { return };
        let Some(i) = self.moves.iter().position(|m| m.who == peer) else {
            // (back in a town by themselves: the visit is over)
            if let Some(c) = self.conns.get_mut(&peer).filter(|_| s.area == 0) {
                c.visit = None;
            }
            return;
        };
        let to = &self.moves[i].to;
        if same_place(&s, to) && s.block == to.block {
            let m = self.moves.remove(i);
            self.move_over(&m, &m.there);
        }
    }

    fn move_over(&mut self, m: &Move, text: &str) {
        log(&format!("staff: {} {}", m.name, if text == m.there { "got there" } else { "didn't get there" }));
        for p in m.by.as_deref().map(|a| self.peers_of(a)).unwrap_or_default() {
            self.tell(p, text);
        }
    }

    /// Those whose time is up, or who left.
    pub(super) fn moves_frame(&mut self) {
        let (frame, conns) = (self.frame, &self.conns);
        let (over, on): (Vec<Move>, Vec<Move>) = std::mem::take(&mut self.moves).into_iter().partition(|m| m.until <= frame || !conns.contains_key(&m.who));
        self.moves = on;
        for m in over {
            let text = if self.conns.contains_key(&m.who) {
                if let Some(c) = self.conns.get_mut(&m.who) {
                    c.visit = None;
                }
                format!("{} didn't get there: in a scene or a menu, or their game is an older version.", m.name)
            } else {
                format!("{} left the server.", m.name)
            };
            self.move_over(&m, &text);
        }
    }
}
