//! Items staff give a character who isn't being played: held here, and handed over the next time
//! they're in The World. Each goes as an exchange that takes nothing (kExchange, ticket 0: the
//! scripts' start at 1), so their game puts all of it in the bag or none, and says which. It's no
//! longer held once a save that has it is kept: until then a lost connection only means it's sent
//! again.

use super::roles::By;
use super::store::{err, now};
use super::*;

pub(super) const SCHEMA: &str = "
    CREATE TABLE IF NOT EXISTS gifts (
        id INTEGER PRIMARY KEY AUTOINCREMENT, key TEXT NOT NULL, category INTEGER NOT NULL, item INTEGER NOT NULL,
        count INTEGER NOT NULL, by TEXT NOT NULL, at INTEGER NOT NULL
    );
";
/// Gifts one character may have waiting.
const MOST_HELD: usize = 40;
/// From their first state in The World to the first gift, and between tries when it didn't fit.
const FIRST_FRAMES: u64 = 5 * FRAMES_PER_SECOND as u64;
const AGAIN_FRAMES: u64 = 30 * FRAMES_PER_SECOND as u64;
const TICKET: u16 = 0;

pub struct Held {
    pub id: i64,
    pub key: String,
    pub item: (u8, u16),
    pub count: u8,
    pub by: String,
}

/// A connection's gifts on their way.
#[derive(Default)]
pub struct Giving {
    /// The frame the next is due (0: not yet in The World).
    due: u64,
    /// The one their game hasn't answered yet: never sent twice, however long that takes.
    sent: Option<i64>,
    /// In their bag, not yet in a save kept here.
    taken: Vec<i64>,
    /// Without room for them, so the ones behind go first; all tried again half a minute later.
    full: Vec<i64>,
    /// Those they were told wait for room.
    told: Vec<i64>,
}

impl Store {
    pub fn hold_gift(&self, key: &str, item: (u8, u16), count: u8, by: &str) -> std::io::Result<()> {
        self.db
            .execute("INSERT INTO gifts (key, category, item, count, by, at) VALUES (?1, ?2, ?3, ?4, ?5, ?6)", rusqlite::params![key, item.0, item.1, count, by, now()])
            .map(|_| ())
            .map_err(err)
    }

    /// A character's held gifts, or everyone's, oldest first (a deleted character's aren't among them).
    pub fn held_gifts(&self, key: Option<&str>) -> Vec<Held> {
        let Ok(mut st) = self.db.prepare_cached("SELECT id, key, category, item, count, by FROM gifts WHERE key NOT LIKE 'trash-%' AND (?1 IS NULL OR key = ?1) ORDER BY id") else { return Vec::new() };
        st.query_map([key], |r| Ok(Held { id: r.get(0)?, key: r.get(1)?, item: (r.get(2)?, r.get(3)?), count: r.get(4)?, by: r.get(5)? })).map(|r| r.flatten().collect()).unwrap_or_default()
    }

    pub fn drop_gift(&self, id: i64) -> std::io::Result<()> {
        self.db.execute("DELETE FROM gifts WHERE id = ?1", [id]).map(|_| ()).map_err(err)
    }
}

impl Server {
    /// The one playing the character, if anyone is.
    pub(super) fn playing(&self, key: &str) -> Option<Peer> {
        self.conns.iter().find(|(_, c)| c.key.as_deref() == Some(key)).map(|(&p, _)| p)
    }

    /// An item kept for a character nobody is playing. What was done.
    pub(super) fn hold_gift(&mut self, key: &str, to: &str, item: (u8, u16), name: &str, n: u8, by: &By) -> Result<String, String> {
        if !self.args.keep || self.store.summary(key).is_none() {
            return Err(format!("{to} isn't on, and this server keeps no character of theirs"));
        }
        if self.store.held_gifts(Some(key)).len() >= MOST_HELD {
            return Err(format!("{to} has {MOST_HELD} gifts waiting already"));
        }
        self.store.hold_gift(key, item, n, &by.name).map_err(|e| format!("it couldn't be kept: {e}"))?;
        Ok(format!("{to} isn't on: {name} x{n} waits for them, from {}", by.name))
    }

    fn gift_name(&self, item: (u8, u16)) -> String {
        item_name(&self.tables, item.0, item.1).map_or_else(|| format!("item {}:{}", item.0, item.1), str::to_string)
    }

    /// Held gifts sent, one at a time, to those in The World.
    pub(super) fn gifts_frame(&mut self) {
        let frame = self.frame;
        let mut look = Vec::new();
        for (&p, c) in &mut self.conns {
            let Some(key) = c.key.clone().filter(|_| c.state.is_some()) else { continue };
            if c.giving.due == 0 {
                c.giving.due = frame + FIRST_FRAMES;
            } else if frame >= c.giving.due && c.giving.sent.is_none() {
                look.push((p, key)); // (one at a time: the next once this one's answered)
            }
        }
        for (peer, key) in look {
            let held = self.store.held_gifts(Some(&key));
            let Some(c) = self.conns.get_mut(&peer) else { continue };
            let Some(g) = held.into_iter().find(|g| !c.giving.taken.contains(&g.id) && !c.giving.full.contains(&g.id)) else {
                c.giving.full.clear();
                c.giving.due = frame + AGAIN_FRAMES;
                continue;
            };
            c.giving.sent = Some(g.id);
            let (t, i) = (TICKET.to_le_bytes(), g.item.1.to_le_bytes());
            self.send(peer, &[proto::K_EXCHANGE, t[0], t[1], 0, 1, g.item.0, i[0], i[1], g.count], true);
        }
    }

    /// Their game's answer to an exchange: whether it was a held gift's.
    pub(super) fn gift_answered(&mut self, peer: Peer, ticket: u16, result: u8) -> bool {
        if ticket != TICKET {
            return false;
        }
        let Some((id, key)) = self.conns.get_mut(&peer).and_then(|c| Some((c.giving.sent.take()?, c.key.clone()?))) else { return true };
        // (taken back by staff meanwhile: it's in their bag all the same)
        let Some(g) = self.store.held_gifts(Some(&key)).into_iter().find(|g| g.id == id) else { return true };
        let (name, to) = (self.gift_name(g.item), self.conns.get(&peer).map(|c| Self::shown(c).to_string()).unwrap_or_default());
        if result != 0 {
            let c = self.conns.get_mut(&peer).unwrap();
            c.giving.full.push(id);
            if !c.giving.told.contains(&id) {
                c.giving.told.push(id);
                let first = c.giving.told.len() == 1;
                log(&format!("{to} has no room for {name} x{} from {}: it waits", g.count, g.by));
                if first {
                    self.tell(peer, &format!("The staff have {name} x{} for you. You get it once your bag has room.", g.count));
                }
            }
            return true;
        }
        self.credit_gift(peer, g.item, g.count, "a gift from the staff");
        log(&format!("{to} gets {name} x{} from {} (held for them)", g.count, g.by));
        self.tell(peer, &format!("The staff gave you {name} x{}.", g.count));
        let c = self.conns.get_mut(&peer).unwrap();
        c.giving.taken.push(id);
        // (a key item is in the story the server keeps from now on, whether or not they save)
        if g.item.0 == 15 && self.stories.contains_key(&peer) {
            self.keep_story(peer);
            self.gifts_kept(peer);
        }
        true
    }

    /// A save of theirs was kept: it has what they took before it.
    pub(super) fn gifts_kept(&mut self, peer: Peer) {
        let Some(c) = self.conns.get_mut(&peer) else { return };
        for id in std::mem::take(&mut c.giving.taken) {
            if let Err(e) = self.store.drop_gift(id) {
                log(&format!("gifts: gift {id} couldn't be taken off the list: {e}"));
                self.conns.get_mut(&peer).unwrap().giving.taken.push(id);
            }
        }
    }

    /// `gifts`: those held; `gifts NUMBER cancel` takes one back.
    pub(super) fn do_gifts(&mut self, rest: &str) -> Result<(), String> {
        let all = self.store.held_gifts(None);
        let line = |s: &Server, g: &Held| format!("{}: {} x{} for {}, from {}", g.id, s.gift_name(g.item), g.count, s.store.name_of(&g.key).unwrap_or_else(|| "?".into()), g.by);
        if rest.is_empty() {
            for g in all.iter().take(20) {
                log(&line(self, g));
            }
            log(&format!("gifts: {} waiting{}", all.len(), if all.len() > 20 { " (the 20 oldest)" } else { "" }));
            return Ok(());
        }
        let Some(id) = rest.strip_suffix(" cancel").and_then(|n| n.trim().parse::<i64>().ok()) else { return Err("[NUMBER cancel]".into()) };
        let g = all.iter().find(|g| g.id == id).ok_or(format!("no gift {id} is waiting"))?;
        if self.conns.values().any(|c| c.giving.sent == Some(id) || c.giving.taken.contains(&id)) {
            return Err(format!("gift {id} is being handed over"));
        }
        self.store.drop_gift(id).map_err(|e| e.to_string())?;
        log(&format!("gift taken back: {}", line(self, g)));
        Ok(())
    }
}
