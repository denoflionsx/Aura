//! Blocking and reporting (docs/mmo-admins.md, "Blocked players and reports"). `/block NAME` keeps
//! another player's words from someone: chat, private and party lines, mail, board posts and party
//! invitations. It's the account's, for all of its characters and devices, and the other isn't told.
//! `/report NAME WHY` tells the staff, with what the player wrote that the one reporting could read:
//! the server's own copy, kept in memory for an hour, never what a game says was written.
//!
//! What a report says goes to the staff's games and the panel alone: the log may be public, and the
//! staff's Discord channel gets the names and the report's number.

use super::accounts::{short, split_key};
use super::roles::{By, Role, Target};
use super::store::{err, now, Store};
use super::webhook::bold;
use super::*;
use rusqlite::{params, OptionalExtension};
use std::cell::RefCell;
use std::collections::{HashMap, VecDeque};
use std::rc::Rc;

pub(super) const SCHEMA: &str = "
    CREATE TABLE IF NOT EXISTS blocks (account TEXT NOT NULL, blocked TEXT NOT NULL, name TEXT NOT NULL, at INTEGER NOT NULL, PRIMARY KEY (account, blocked)) WITHOUT ROWID;
    CREATE TABLE IF NOT EXISTS reports (
        id INTEGER PRIMARY KEY AUTOINCREMENT, at INTEGER NOT NULL, by TEXT NOT NULL, by_name TEXT NOT NULL,
        account TEXT NOT NULL, name TEXT NOT NULL, why TEXT NOT NULL, lines TEXT NOT NULL, done INTEGER NOT NULL DEFAULT 0, done_by TEXT NOT NULL DEFAULT ''
    );
";
/// Players one account may block.
const MOST_BLOCKS: usize = 500;
/// Reports one player may make in REPORT_SPAN seconds.
const MOST_REPORTS: i64 = 5;
const REPORT_SPAN: i64 = 600;
/// A closed report is kept this many days.
const DONE_DAYS: i64 = 90;
/// What's said is kept this long (seconds), and this many of it at most.
const HEARD_SPAN: i64 = 3600;
const HEARD_MOST: usize = 5000;
/// Lines in a report, and of those how many a game's chat shows.
const REPORT_LINES: usize = 30;
const CHAT_LINES: usize = 10;

/// Every player's own commands.
pub(super) const OWN: [(&str, &str); 4] = [
    ("block", "NAME (you get no more chat, mail, posts or invitations from them)"),
    ("unblock", "NAME"),
    ("blocks", "whom you blocked"),
    ("report", "NAME WHY (the staff see it, with what they wrote lately)"),
];

/// Who a player is to the lists: their account, or on a server that keeps none, their connection.
fn guest(peer: Peer) -> String {
    format!("peer-{peer}")
}

type List = BTreeMap<String, String>; // (whom: the name they were blocked by)

/// Whom each player on blocked, for the relay's filter too.
#[derive(Clone, Default)]
pub struct Blocks(Rc<RefCell<(BTreeMap<Peer, String>, HashMap<String, List>)>>);

impl Blocks {
    fn id(&self, peer: Peer) -> String {
        self.0.borrow().0.get(&peer).cloned().unwrap_or_else(|| guest(peer))
    }
    /// Whether `to` blocked whoever `id` is.
    pub fn hides(&self, to: Peer, id: &str) -> bool {
        let b = self.0.borrow();
        if b.1.is_empty() {
            return false;
        }
        let list = match b.0.get(&to) {
            Some(a) => b.1.get(a),
            None => b.1.get(&guest(to)),
        };
        list.is_some_and(|l| l.contains_key(id))
    }
    pub fn stops(&self, from: Peer, to: Peer) -> bool {
        !self.0.borrow().1.is_empty() && self.hides(to, &self.id(from))
    }
    /// Whether `to` gets a message of `from`'s: not a blocked player's words or invitations. What
    /// the game itself needs of everyone in a place goes on.
    pub fn lets_through(&self, from: Peer, to: Peer, d: &[u8]) -> bool {
        !matches!(d.first(), Some(&(proto::K_CHAT | proto::K_TELL | proto::K_PARTY_CHAT | proto::K_MAIL | proto::K_BBS | proto::K_INVITE))) || !self.stops(from, to)
    }
    fn list(&self, id: &str) -> List {
        self.0.borrow().1.get(id).cloned().unwrap_or_default()
    }
    fn put(&self, id: &str, list: List) {
        let mut b = self.0.borrow_mut();
        if list.is_empty() {
            b.1.remove(id);
        } else {
            b.1.insert(id.to_string(), list);
        }
    }
    /// They left: their list is read again next time, and nobody after them has their number's.
    fn forget(&self, peer: Peer) {
        let mut b = self.0.borrow_mut();
        let (id, g) = (b.0.remove(&peer), guest(peer));
        if let Some(a) = id.filter(|a| !b.0.values().any(|o| o == a)) {
            b.1.remove(&a);
        }
        b.1.remove(&g);
        for l in b.1.values_mut() {
            l.remove(&g);
        }
        b.1.retain(|_, l| !l.is_empty());
    }
}

/// Something a player wrote.
struct Heard {
    at: i64,
    from: String,
    name: String,
    kind: &'static str,
    /// Whom it was to; None everyone.
    to: Option<String>,
    text: String,
}

#[derive(Default)]
pub struct Lately(VecDeque<Heard>);

impl Lately {
    fn add(&mut self, h: Heard) {
        while self.0.len() >= HEARD_MOST || self.0.front().is_some_and(|f| f.at < now() - HEARD_SPAN) {
            self.0.pop_front();
        }
        self.0.push_back(h);
    }
    /// What `from` wrote that `reader` could read, oldest first.
    fn of(&self, from: &str, reader: &str) -> Vec<&Heard> {
        let mut l: Vec<&Heard> = self.0.iter().rev().filter(|h| h.from == from && h.at >= now() - HEARD_SPAN && h.to.as_deref().is_none_or(|t| t == reader)).take(REPORT_LINES).collect();
        l.reverse();
        l
    }
}

pub(super) struct Report {
    pub id: i64,
    pub at: i64,
    pub by: String,
    pub by_name: String,
    pub account: String,
    pub name: String,
    pub why: String,
    pub lines: Vec<String>,
    pub done: i64,
    pub done_by: String,
}

const REPORT: &str = "SELECT id, at, by, by_name, account, name, why, lines, done, done_by FROM reports";

fn report_row(r: &rusqlite::Row) -> rusqlite::Result<Report> {
    let lines: String = r.get(7)?;
    Ok(Report {
        id: r.get(0)?, at: r.get(1)?, by: r.get(2)?, by_name: r.get(3)?, account: r.get(4)?, name: r.get(5)?, why: r.get(6)?,
        lines: lines.lines().map(str::to_string).collect(), done: r.get(8)?, done_by: r.get(9)?,
    })
}

impl Store {
    fn blocks(&self, account: &str) -> List {
        let Ok(mut st) = self.db.prepare("SELECT blocked, name FROM blocks WHERE account = ?1") else { return List::new() };
        st.query_map([account], |r| Ok((r.get(0)?, r.get(1)?))).map(|r| r.flatten().collect()).unwrap_or_default()
    }

    /// Whether the account blocked whoever `id` is (someone who may be off).
    pub fn blocked(&self, account: &str, id: &str) -> bool {
        self.db.query_row("SELECT 1 FROM blocks WHERE account = ?1 AND blocked = ?2", [account, id], |_| Ok(())).is_ok()
    }

    fn set_block(&self, account: &str, id: &str, name: Option<&str>) -> std::io::Result<()> {
        match name {
            Some(n) => self.db.execute("INSERT OR REPLACE INTO blocks VALUES (?1, ?2, ?3, ?4)", params![account, id, n, now()]),
            None => self.db.execute("DELETE FROM blocks WHERE account = ?1 AND blocked = ?2", [account, id]),
        }
        .map(|_| ())
        .map_err(err)
    }

    /// The names of an account's characters.
    fn names_on(&self, account: &str) -> Vec<String> {
        (1..=super::accounts::SLOTS).filter_map(|n| self.name_of(&super::accounts::slot_key(account, n))).collect()
    }

    /// An account joined another: whom it blocked, who blocked it and its reports come along.
    pub fn blocks_joined(&self, old: &str, to: &str) {
        if old == to {
            return;
        }
        for sql in [
            "UPDATE OR IGNORE blocks SET account = ?2 WHERE account = ?1",
            "UPDATE OR IGNORE blocks SET blocked = ?2 WHERE blocked = ?1",
            "DELETE FROM blocks WHERE account = ?1 OR blocked = ?1 OR (account = ?2 AND blocked = ?2)",
            "UPDATE reports SET by = ?2 WHERE by = ?1",
            "UPDATE reports SET account = ?2 WHERE account = ?1",
        ] {
            if self.db.execute(sql, [old, to]).is_err() {
                log("safety: an account's blocks or reports couldn't be moved");
            }
        }
    }

    fn reports_lately(&self, by: &str) -> i64 {
        self.db.query_row("SELECT COUNT(*) FROM reports WHERE by = ?1 AND at > ?2", params![by, now() - REPORT_SPAN], |r| r.get(0)).unwrap_or(0)
    }

    fn add_report(&self, r: &Report) -> std::io::Result<i64> {
        self.db.execute("DELETE FROM reports WHERE done > 0 AND done < ?1", [now() - DONE_DAYS * 86400]).map_err(err)?;
        self.db
            .execute("INSERT INTO reports (at, by, by_name, account, name, why, lines) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)", params![r.at, r.by, r.by_name, r.account, r.name, r.why, r.lines.join("\n")])
            .map_err(err)?;
        Ok(self.db.last_insert_rowid())
    }

    /// Those waiting, oldest first; `done`: those closed, the latest first.
    pub(super) fn reports(&self, done: bool) -> Vec<Report> {
        let sql = format!("{REPORT} WHERE {} LIMIT 300", if done { "done > 0 ORDER BY done DESC" } else { "done = 0 ORDER BY id" });
        let Ok(mut st) = self.db.prepare(&sql) else { return Vec::new() };
        st.query_map([], report_row).map(|r| r.flatten().collect()).unwrap_or_default()
    }

    fn report(&self, id: i64) -> Option<Report> {
        self.db.query_row(&format!("{REPORT} WHERE id = ?1"), [id], report_row).optional().unwrap_or(None)
    }

    fn close_report(&self, id: i64, by: &str) -> std::io::Result<bool> {
        self.db.execute("UPDATE reports SET done = ?2, done_by = ?3 WHERE id = ?1 AND done = 0", params![id, now(), by]).map(|n| n > 0).map_err(err)
    }
}

/// Printable, on one line, for a report's lines.
fn flat(s: &str) -> String {
    s.chars().map(|c| if c.is_control() { ' ' } else { c }).collect::<String>().trim().to_string()
}

fn str8(d: &[u8], at: &mut usize) -> Option<String> {
    let n = *d.get(*at)? as usize;
    let s = d.get(*at + 1..*at + 1 + n)?;
    *at += 1 + n;
    Some(String::from_utf8_lossy(s).into_owned())
}

/// A kMail's subject and text, or a kBbs post's.
fn written(d: &[u8]) -> Option<String> {
    let mail = d[0] == proto::K_MAIL;
    let mut at = if mail { 2 } else { 1 };
    let s: Vec<String> = (0..if mail { 2 } else { 4 }).map_while(|_| str8(d, &mut at)).collect();
    let n = u16::from_le_bytes([*d.get(at)?, *d.get(at + 1)?]) as usize;
    let body = String::from_utf8_lossy(d.get(at + 2..at + 2 + n)?).into_owned();
    Some(match (&s[..], mail) {
        ([title, _], true) => format!("{title}: {body}"),
        ([_, thread, title, _], false) => format!("[{thread}] {title}: {body}"),
        _ => return None,
    })
}

impl Server {
    /// Their account is known (or another now): whom it blocked.
    pub(super) fn refresh_blocks(&mut self, peer: Peer) {
        let Some(a) = self.conns.get(&peer).and_then(|c| c.account.clone()) else { return };
        self.blocks.put(&a, self.store.blocks(&a));
        self.blocks.0.borrow_mut().0.insert(peer, a);
        self.send_blocks(peer);
    }

    pub(super) fn safety_left(&mut self, peer: Peer) {
        self.blocks.forget(peer);
    }

    /// kBlocked: [65, n u8, n of (name str8, k u8, k of (their characters' names) str8)].
    fn send_blocks(&mut self, peer: Peer) {
        let list = self.blocks.list(&self.blocks.id(peer));
        // (as many as the byte counts, the latest by name: the rest are blocked all the same)
        let mut m = vec![proto::K_BLOCKED, list.len().min(255) as u8];
        let put = |m: &mut Vec<u8>, s: &str| {
            let s = &s.as_bytes()[..s.len().min(60)];
            m.push(s.len() as u8);
            m.extend_from_slice(s);
        };
        for (id, name) in list.iter().take(255) {
            put(&mut m, name);
            let names = self.store.names_on(id);
            m.push(names.len() as u8);
            names.iter().for_each(|n| put(&mut m, n));
        }
        self.send(peer, &m, true);
    }

    /// Something a player wrote, for a report: to everyone, or to one player.
    pub(super) fn heard_from(&mut self, peer: Peer, kind: &'static str, to: Option<String>, text: &str) {
        let Some(name) = self.conns.get(&peer).map(|c| Self::shown(c).to_string()) else { return };
        self.lately.add(Heard { at: now(), from: self.blocks.id(peer), name, kind, to, text: flat(text) });
    }

    /// The same on Discord, by an account's id or a Discord user's.
    pub(super) fn heard_on_discord(&mut self, id: &str, name: &str, text: &str) {
        self.lately.add(Heard { at: now(), from: id.to_string(), name: name.to_string(), kind: "Discord", to: None, text: flat(text) });
    }

    /// A message between two players, as it went.
    pub(super) fn heard_between(&mut self, peer: Peer, to: Peer, d: &[u8]) {
        let kind = match d[0] {
            proto::K_TELL => "private",
            proto::K_PARTY_CHAT => "party",
            proto::K_MAIL => "mail",
            _ => return,
        };
        let text = if d[0] == proto::K_MAIL { written(d) } else { Some(String::from_utf8_lossy(&d[1..d.len().min(256)]).into_owned()) };
        if let Some(t) = text {
            let to = self.blocks.id(to);
            self.heard_from(peer, kind, Some(to), &t);
        }
    }

    pub(super) fn heard_mail(&mut self, peer: Peer, to: String, m: &[u8]) {
        if let Some(t) = written(m) {
            self.heard_from(peer, "mail", Some(to), &t);
        }
    }

    pub(super) fn heard_post(&mut self, peer: Peer, m: &[u8]) {
        if let Some(t) = written(m) {
            self.heard_from(peer, "board", None, &t);
        }
    }

    /// The account a mail kept for later is to: whether it blocked the one writing.
    pub(super) fn blocked_off(&self, key: &str, from: Peer) -> bool {
        self.store.blocked(split_key(key).0, &self.blocks.id(from))
    }

    /// Whom a player means, by name: their id, their name, and what follows it.
    fn meant(&self, rest: &str) -> Result<(String, String, String), String> {
        let bare = rest.trim().trim_start_matches('"');
        if bare.to_ascii_lowercase().starts_with(&super::bridge::TAG.trim_end().to_ascii_lowercase()) {
            // (someone on Discord: by the name their lines had here)
            let low = bare.to_ascii_lowercase();
            let of = self.lately.0.iter().rev().filter(|h| h.kind == "Discord" && low.starts_with(&h.name.to_ascii_lowercase())).max_by_key(|h| h.name.len());
            let h = of.ok_or("nobody of that name wrote from Discord lately")?;
            return Ok((h.from.clone(), h.name.clone(), bare[h.name.len()..].trim_start_matches('"').trim().to_string()));
        }
        // (by name alone: numbers and accounts are the staff's)
        let (t, more) = self.whom(rest).ok().filter(|(t, _)| bare.get(..t.name.len()).is_some_and(|b| b.eq_ignore_ascii_case(&t.name))).ok_or("no player of that name (write the whole name)")?;
        let id = t.account.or(t.peer.map(guest)).ok_or("they aren't here any more")?;
        Ok((id, t.name, more))
    }

    /// One of OWN; false when `cmd` isn't. The log doesn't have what's typed here.
    pub(super) fn own_command(&mut self, peer: Peer, cmd: &str, rest: &str) -> bool {
        let done = match cmd {
            "block" => self.block(peer, rest),
            "unblock" => self.unblock(peer, rest),
            "blocks" => {
                let l = self.blocks.list(&self.blocks.id(peer));
                Ok(if l.is_empty() { "You haven't blocked anyone.".into() } else { format!("Blocked: {}.", l.values().cloned().collect::<Vec<_>>().join(", ")) })
            }
            "report" => self.report(peer, rest),
            _ => return false,
        };
        let text = done.unwrap_or_else(|why| format!("/{cmd}: {why}"));
        self.tell(peer, &text);
        true
    }

    fn block(&mut self, peer: Peer, rest: &str) -> Result<String, String> {
        if rest.is_empty() {
            return Err("whom? /block NAME".into());
        }
        let (id, name, more) = self.meant(rest)?;
        if !more.is_empty() {
            return Err("no player of that name (write the whole name)".into()); // ("Elk Two" isn't Elk)
        }
        let me = self.blocks.id(peer);
        if id == me {
            return Err("that's you".into());
        }
        let mut l = self.blocks.list(&me);
        if l.len() >= MOST_BLOCKS && !l.contains_key(&id) {
            return Err(format!("you blocked {MOST_BLOCKS} players already"));
        }
        // (kept with the account, when both last)
        if self.conns.get(&peer).is_some_and(|c| c.account.is_some()) && !id.starts_with("peer-") {
            self.store.set_block(&me, &id, Some(&name)).map_err(|_| "it couldn't be kept".to_string())?;
        }
        l.insert(id, name.clone());
        self.changed_blocks(peer, &me, l);
        Ok(format!("{name} is blocked: no more chat, mail, posts or invitations from them. /unblock {name} takes it back."))
    }

    fn unblock(&mut self, peer: Peer, rest: &str) -> Result<String, String> {
        let me = self.blocks.id(peer);
        let mut l = self.blocks.list(&me);
        let asked = rest.trim().trim_matches('"');
        // (by the name in the list, or one they have now)
        let id = l.iter().find(|(_, n)| n.eq_ignore_ascii_case(asked)).map(|(i, _)| i.clone()).or_else(|| self.meant(rest).ok().map(|m| m.0).filter(|i| l.contains_key(i))).ok_or("you haven't blocked anyone of that name")?;
        self.store.set_block(&me, &id, None).map_err(|_| "it couldn't be kept".to_string())?;
        let name = l.remove(&id).unwrap_or_default();
        self.changed_blocks(peer, &me, l);
        Ok(format!("{name} isn't blocked any more."))
    }

    fn changed_blocks(&mut self, peer: Peer, me: &str, l: List) {
        self.blocks.put(me, l);
        let mine: Vec<Peer> = if me.starts_with("peer-") { vec![peer] } else { self.peers_of(me) };
        for p in mine {
            self.send_blocks(p);
        }
    }

    fn report(&mut self, peer: Peer, rest: &str) -> Result<String, String> {
        if rest.is_empty() {
            return Err("whom, and why? /report NAME WHY".into());
        }
        let (id, name, why) = self.meant(rest)?;
        let me = self.blocks.id(peer);
        if id == me {
            return Err("that's you".into());
        }
        if why.is_empty() {
            return Err(format!("say why: /report {name} WHY"));
        }
        if self.store.reports_lately(&me) >= MOST_REPORTS {
            return Err("you made several just now: wait a few minutes".into());
        }
        let lines = self.lately.of(&id, &me).iter().map(|h| format!("{} {} ({}): {}", super::admin::utc_stamp(h.at.max(0) as u64), h.name, h.kind, h.text)).collect();
        let by_name = self.conns.get(&peer).map(|c| Self::shown(c).to_string()).unwrap_or_default();
        let r = Report { id: 0, at: now(), by: me, by_name, account: id, name, why: flat(&why), lines, done: 0, done_by: String::new() };
        let n = self.store.add_report(&r).map_err(|_| "it couldn't be kept".to_string())?;
        log(&format!("safety: report {n} came in (/reports in the game, or the panel)"));
        self.hooks.staff(&format!("Report {n}: {} reported {}. /reports {n} in the game shows it, and so does the panel.", bold(&r.by_name), bold(&r.name)));
        let staff: Vec<Peer> = self.conns.iter().filter(|(_, c)| c.role > Role::Player && self.permits.needs("reports") <= c.role).map(|(&p, _)| p).collect();
        for p in staff {
            let Some(by) = self.staff_by(p) else { continue };
            if self.may_read(&r, &by) {
                self.tell(p, &format!("Report {n}: {} reported {}. /reports {n} shows it.", r.by_name, r.name));
            }
        }
        Ok(format!("Your report about {} went to the staff. /block {} keeps their words from you.", r.name, r.name))
    }

    /// Whether a report is theirs to read: not one about themselves, their rank or above.
    fn may_read(&self, r: &Report, by: &By) -> bool {
        self.shielded(&Target { name: r.name.clone(), peer: None, account: Some(r.account.clone()), key: None }, by).is_none()
    }

    /// `/reports`, `/reports 12`, `/reports 12 done`, from the game. Its answer is told, never logged.
    pub(super) fn reports_command(&mut self, rest: &str, by: &By) -> Vec<String> {
        let mut words = rest.split_whitespace();
        let Some(first) = words.next() else {
            let l: Vec<Report> = self.store.reports(false).into_iter().filter(|r| self.may_read(r, by)).collect();
            let mut out: Vec<String> = l.iter().take(CHAT_LINES).map(|r| format!("{}: {} by {}: {}", r.id, r.name, r.by_name, r.why)).collect();
            out.push(if l.is_empty() { "No reports are waiting.".into() } else { format!("{} waiting. /reports NUMBER shows one.", l.len()) });
            return out;
        };
        let Some(r) = first.trim_start_matches('#').parse().ok().and_then(|n| self.store.report(n)).filter(|r| self.may_read(r, by)) else { return vec![format!("There's no report {first}.")] };
        match words.next() {
            Some("done") => vec![self.finish_report(r.id, &by.name).unwrap_or_else(|e| e)],
            Some(_) => vec!["/reports NUMBER done closes one.".into()],
            None => {
                let mut out = vec![format!("Report {}, {} UTC: {} reported {}: {}", r.id, super::admin::utc_stamp(r.at.max(0) as u64), r.by_name, r.name, r.why)];
                let skip = r.lines.len().saturating_sub(CHAT_LINES);
                out.extend(r.lines[skip..].iter().cloned());
                if r.lines.is_empty() {
                    out.push("They wrote nothing the player could read in the hour before.".into());
                }
                if skip > 0 {
                    out.push(format!("({skip} earlier lines: on the panel)"));
                }
                out.push(if r.done > 0 { format!("Closed by {}.", r.done_by) } else { format!("/reports {} done closes it.", r.id) });
                out
            }
        }
    }

    pub(super) fn finish_report(&mut self, id: i64, by: &str) -> Result<String, String> {
        match self.store.close_report(id, by) {
            Ok(true) => {
                log(&format!("safety: report {id} is closed"));
                Ok(format!("Report {id} is closed."))
            }
            Ok(false) => Err(format!("report {id} was closed already")),
            Err(_) => Err("it couldn't be kept".into()),
        }
    }
}

/// How a report's account shows on the panel: whether it's one of this server's.
pub(super) fn known(id: &str) -> Option<&str> {
    (!id.starts_with("peer-") && !id.starts_with("discord-")).then(|| short(id))
}
