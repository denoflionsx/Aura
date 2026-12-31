//! Roles on accounts (docs/mmo-admins.md, "Staff"): moderators, game masters and admins type server
//! commands in the game's chat (`/kick Elk`), each role its own and those of the roles below it.
//! The server alone decides: it looks the account's role up at every command, nothing a game says
//! counts. Nobody acts on an account of their own rank or above; the console is above all.
//!
//! Also what the roles are for: mutes and bans, which are the account's (all its characters and
//! devices) and last until a time or until lifted, and a record of what staff did.

use super::accounts::{short, split_key, SLOTS};
use super::admin::{chat_text, utc_stamp};
use super::store::{err, now, Store};
use super::*;
use rusqlite::{params, OptionalExtension};
use std::cell::RefCell;
use std::net::IpAddr;
use std::rc::Rc;

pub const SCHEMA: &str = "
    CREATE TABLE IF NOT EXISTS roles (account TEXT PRIMARY KEY, role TEXT NOT NULL, name TEXT NOT NULL, since INTEGER NOT NULL, by TEXT NOT NULL) WITHOUT ROWID;
    CREATE TABLE IF NOT EXISTS bans (account TEXT PRIMARY KEY, name TEXT NOT NULL, until INTEGER NOT NULL, why TEXT NOT NULL, by TEXT NOT NULL, at INTEGER NOT NULL, addr TEXT NOT NULL) WITHOUT ROWID;
    CREATE TABLE IF NOT EXISTS mutes (account TEXT PRIMARY KEY, name TEXT NOT NULL, until INTEGER NOT NULL, why TEXT NOT NULL, by TEXT NOT NULL, at INTEGER NOT NULL) WITHOUT ROWID;
    CREATE TABLE IF NOT EXISTS staff_log (seq INTEGER PRIMARY KEY AUTOINCREMENT, at INTEGER NOT NULL, account TEXT NOT NULL, name TEXT NOT NULL, role TEXT NOT NULL, line TEXT NOT NULL);
";
/// Lines of the staff's record kept.
const RECORD_KEEP: i64 = 20_000;
/// Lines of an answer shown in a chat.
const ANSWER_LINES: usize = 16;
const MUTE_MINUTES: i64 = 30;
/// `until` of what lasts until it's lifted.
const FOREVER: i64 = i64::MAX;

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Debug, Default)]
pub enum Role {
    #[default]
    Player,
    Moderator,
    GameMaster,
    Admin,
    /// The server's own console: no account has it.
    Console,
}

impl Role {
    /// As the database and the commands name it.
    pub fn id(self) -> &'static str {
        match self {
            Role::Player => "player",
            Role::Moderator => "moderator",
            Role::GameMaster => "gm",
            Role::Admin => "admin",
            Role::Console => "console",
        }
    }
    pub fn title(self) -> &'static str {
        match self {
            Role::GameMaster => "game master",
            r => r.id(),
        }
    }
    /// As the games are told it (kStaff).
    pub fn wire(self) -> u8 {
        match self {
            Role::Player | Role::Console => 0,
            Role::Moderator => 1,
            Role::GameMaster => 2,
            Role::Admin => 3,
        }
    }
    pub fn parse(s: &str) -> Option<Role> {
        match s.to_ascii_lowercase().as_str() {
            "player" | "none" => Some(Role::Player),
            "moderator" | "mod" => Some(Role::Moderator),
            "gm" | "gamemaster" => Some(Role::GameMaster),
            "admin" => Some(Role::Admin),
            _ => None,
        }
    }
}

/// What staff may be given: the command, the lowest role that has it unless the options say
/// otherwise, and its use. What opens accounts, loses characters or runs code (code, forget, delete,
/// rollback, lua ...) is the console's alone, whatever the options say. (`update` only ever installs
/// the release at the address the server's owner set.)
const COMMANDS: [(&str, Role, &str); 29] = [
    ("players", Role::Moderator, "who is on, and where"),
    ("warn", Role::Moderator, "WHO TEXT"),
    ("kick", Role::Moderator, "WHO [WHY]"),
    ("mute", Role::Moderator, "WHO [30m|2h|7d|forever] [WHY]"),
    ("unmute", Role::Moderator, "WHO"),
    ("mutes", Role::Moderator, "who is muted"),
    ("reports", Role::Moderator, "[NUMBER [done]] (what players reported)"),
    ("unlink", Role::Moderator, "WHO (from their Discord account)"),
    ("say", Role::GameMaster, "TEXT (to everyone, from the server)"),
    ("ban", Role::GameMaster, "WHO [2h|7d|forever] [WHY]"),
    ("unban", Role::GameMaster, "WHO"),
    ("bans", Role::GameMaster, "who is banned"),
    ("item", Role::GameMaster, "TEXT (finds items)"),
    ("give", Role::GameMaster, "WHO ITEM [COUNT] (kept for them if they aren't on)"),
    ("gifts", Role::GameMaster, "[NUMBER cancel] (gifts waiting for players who weren't on)"),
    ("chest", Role::GameMaster, "WHO [explosion|1|2|any|treasure] (a Risky Treasure with that trap in front of them; treasure: a plain one)"),
    ("teleport", Role::GameMaster, "WHO (you go to them)"),
    ("summon", Role::GameMaster, "WHO (they come to you)"),
    ("role", Role::Admin, "WHO player|moderator|gm|admin"),
    ("staff", Role::Admin, "who has a role"),
    ("stafflog", Role::Admin, "[COUNT] (what staff did)"),
    ("characters", Role::Admin, "[NAME]"),
    ("status", Role::Admin, "the server's state"),
    ("save", Role::Admin, "writes everything now"),
    ("backup", Role::Admin, "backs the data up now"),
    ("stop", Role::Admin, "[SECONDS]"),
    ("restart", Role::Admin, "[SECONDS] (stops and starts again; a minute's warning unless you say)"),
    ("update", Role::Admin, "check (looks for a newer version), [SECONDS] (installs it and restarts), or auto [SECONDS|off] (new versions go in by themselves)"),
    ("cancel", Role::Admin, "takes a stop, restart or update back"),
];

/// Which role each command needs: COMMANDS', with the options' lists in place of a role's own.
#[derive(Clone)]
pub struct Permits(BTreeMap<&'static str, Role>);

impl Default for Permits {
    fn default() -> Permits {
        Permits(COMMANDS.iter().map(|&(c, r, _)| (c, r)).collect())
    }
}

impl Permits {
    /// The options' `moderator-commands`, `gm-commands` and `admin-commands`: a list takes the place
    /// of that role's own commands (a role always has the lower ones' too; one left out of every
    /// list is the console's).
    pub fn with(lists: &[(Role, String)]) -> Result<Permits, String> {
        let mut p = Permits::default();
        for (role, _) in lists {
            p.0.retain(|_, r| r != role);
        }
        for (role, list) in lists {
            for word in list.split([',', ' ']).filter(|w| !w.is_empty()) {
                let word = word.trim_start_matches('/');
                let Some(&(cmd, ..)) = COMMANDS.iter().find(|c| c.0.eq_ignore_ascii_case(word)) else {
                    let all: Vec<&str> = COMMANDS.iter().map(|c| c.0).collect();
                    return Err(format!("{}-commands: no command {word} for staff ({})", role.id(), all.join(", ")));
                };
                let r = p.0.entry(cmd).or_insert(*role);
                *r = (*r).min(*role); // (in two lists: the lower role's, which the higher has too)
            }
        }
        Ok(p)
    }

    pub(super) fn needs(&self, cmd: &str) -> Role {
        self.0.get(cmd).copied().unwrap_or(Role::Console)
    }
}

/// Who gives a command.
#[derive(Clone)]
pub struct By {
    pub name: String,
    account: Option<String>,
    pub role: Role,
}

impl By {
    pub fn console() -> By {
        By { name: "the console".into(), account: None, role: Role::Console }
    }
    /// The web panel (panel.rs): an admin by their login there, or the server's owner by its key.
    pub fn panel(who: Option<&str>) -> By {
        By { name: who.map_or("the panel".into(), |w| format!("{w} on the panel")), account: None, role: Role::Console }
    }
}

/// Whom a command is about: someone on, an account kept here, or both.
pub(super) struct Target {
    pub name: String,
    pub peer: Option<Peer>,
    pub account: Option<String>,
    /// The character named, if one was.
    pub key: Option<String>,
}

/// A mute or a ban.
pub struct Penalty {
    pub account: String,
    pub name: String,
    pub until: i64,
    pub why: String,
    pub by: String,
}

impl Penalty {
    pub fn lasts(&self) -> String {
        if self.until == FOREVER { "until it's lifted".into() } else { format!("for {}", span(self.until - now())) }
    }
    fn because(&self) -> String {
        if self.why.is_empty() { String::new() } else { format!(": {}", self.why) }
    }
}

fn span(secs: i64) -> String {
    let m = (secs.max(0) + 59) / 60;
    match m {
        m if m >= 2 * 1440 => format!("{} days", (m + 720) / 1440),
        m if m >= 120 => format!("{} hours", (m + 30) / 60),
        1 => "1 minute".into(),
        m => format!("{m} minutes"),
    }
}

/// `30`, `30m`, `2h`, `7d`, `forever`: the seconds.
pub(super) fn parse_span(s: &str) -> Option<i64> {
    let s = s.to_ascii_lowercase();
    if s == "forever" {
        return Some(FOREVER);
    }
    let (n, unit) = match s.char_indices().last()? {
        (i, 'm') => (&s[..i], 60),
        (i, 'h') => (&s[..i], 3600),
        (i, 'd') => (&s[..i], 86400),
        _ => (&s[..], 60),
    };
    n.parse::<u32>().ok().filter(|&n| n > 0).map(|n| n as i64 * unit)
}

/// `[TIME] [WHY]` after a name: until when, and why.
fn time_and_why(rest: &str, default: i64) -> (i64, String) {
    let (first, more) = rest.split_once(' ').unwrap_or((rest, ""));
    let (secs, why) = match parse_span(first) {
        Some(s) => (s, more.trim()),
        None => (default, rest),
    };
    (if secs == FOREVER { FOREVER } else { now() + secs }, why.to_string())
}

/// An address that says where a player is from: not one every player behind the server's own
/// router or proxy could share.
fn tells_apart(a: &IpAddr) -> bool {
    match a {
        IpAddr::V4(a) => !(a.is_loopback() || a.is_private() || a.is_link_local() || a.is_unspecified()),
        IpAddr::V6(a) => !(a.is_loopback() || a.is_unspecified()),
    }
}

/// Who may not speak, for the relay's filter too: each muted player's `until`, and those who tried
/// to since the last frame (they're told).
#[derive(Clone, Default)]
pub struct Muted(Rc<RefCell<(BTreeMap<Peer, i64>, std::collections::BTreeSet<Peer>)>>);

impl Muted {
    fn until(&self, peer: Peer) -> Option<i64> {
        self.0.borrow().0.get(&peer).copied().filter(|&t| t > now())
    }
    fn set(&self, peer: Peer, until: Option<i64>) {
        let mut m = self.0.borrow_mut();
        match until {
            Some(t) => m.0.insert(peer, t),
            None => m.0.remove(&peer),
        };
    }
    pub fn forget(&self, peer: Peer) {
        self.set(peer, None);
    }
    /// Whether the player is muted, and so what they're sending goes nowhere.
    pub fn stops(&self, peer: Peer, say_so: bool) -> bool {
        let muted = self.until(peer).is_some();
        if muted && say_so {
            self.0.borrow_mut().1.insert(peer);
        }
        muted
    }
    fn tried(&self) -> Vec<Peer> {
        std::mem::take(&mut self.0.borrow_mut().1).into_iter().collect()
    }
    /// Whether a message between players goes on: not a muted player's words, nor a command (only
    /// the server's to read, whatever the game sent it to).
    pub fn lets_through(&self, from: Peer, d: &[u8]) -> bool {
        match d.first() {
            Some(&proto::K_CHAT) if d.get(1) == Some(&b'/') => false,
            Some(&(proto::K_CHAT | proto::K_TELL | proto::K_PARTY_CHAT | proto::K_MAIL)) => !self.stops(from, true),
            Some(&proto::K_BBS) => !self.stops(from, false),
            _ => true,
        }
    }
}

impl Store {
    pub fn role(&self, account: &str) -> Role {
        let r: Option<String> = self.db.query_row("SELECT role FROM roles WHERE account = ?1", [account], |r| r.get(0)).optional().unwrap_or(None);
        r.and_then(|r| Role::parse(&r)).unwrap_or_default()
    }

    fn set_role(&self, account: &str, name: &str, role: Role, by: &str) -> std::io::Result<()> {
        if role == Role::Player {
            self.db.execute("DELETE FROM roles WHERE account = ?1", [account])
        } else {
            self.db.execute("INSERT OR REPLACE INTO roles VALUES (?1, ?2, ?3, ?4, ?5)", params![account, role.id(), name, now(), by])
        }
        .map(|_| ())
        .map_err(err)
    }

    /// Those with a role: account, role, the name they were given it by, since when and by whom.
    pub(super) fn staff(&self) -> Vec<(String, Role, String, i64, String)> {
        let Ok(mut st) = self.db.prepare("SELECT account, role, name, since, by FROM roles ORDER BY since") else { return Vec::new() };
        let mut all: Vec<_> = st
            .query_map([], |r| Ok((r.get(0)?, Role::parse(&r.get::<_, String>(1)?).unwrap_or_default(), r.get(2)?, r.get(3)?, r.get(4)?)))
            .map(|r| r.flatten().collect())
            .unwrap_or_default();
        all.sort_by_key(|s: &(String, Role, String, i64, String)| std::cmp::Reverse(s.1));
        all
    }

    /// `table`: "bans" or "mutes".
    pub(super) fn penalties(&self, table: &str, account: Option<&str>) -> Vec<Penalty> {
        let sql = format!("SELECT account, name, until, why, by FROM {table} WHERE until > ?1 AND (?2 IS NULL OR account = ?2) ORDER BY at DESC LIMIT 200");
        let Ok(mut st) = self.db.prepare(&sql) else { return Vec::new() };
        st.query_map(params![now(), account], |r| Ok(Penalty { account: r.get(0)?, name: r.get(1)?, until: r.get(2)?, why: r.get(3)?, by: r.get(4)? }))
            .map(|r| r.flatten().collect())
            .unwrap_or_default()
    }

    pub fn ban(&self, account: &str) -> Option<Penalty> {
        self.penalties("bans", Some(account)).pop()
    }

    pub fn mute(&self, account: &str) -> Option<Penalty> {
        self.penalties("mutes", Some(account)).pop()
    }

    fn add_ban(&self, p: &Penalty, addr: &str) -> std::io::Result<()> {
        self.db.execute("INSERT OR REPLACE INTO bans VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)", params![p.account, p.name, p.until, p.why, p.by, now(), addr]).map(|_| ()).map_err(err)
    }

    fn add_mute(&self, p: &Penalty) -> std::io::Result<()> {
        self.db.execute("INSERT OR REPLACE INTO mutes VALUES (?1, ?2, ?3, ?4, ?5, ?6)", params![p.account, p.name, p.until, p.why, p.by, now()]).map(|_| ()).map_err(err)
    }

    fn lift(&self, table: &str, account: &str) -> std::io::Result<bool> {
        self.db.execute(&format!("DELETE FROM {table} WHERE account = ?1 AND until > ?2"), params![account, now()]).map(|n| n > 0).map_err(err)
    }

    /// Whether a device new here comes from a banned account's address: deleting the key file
    /// isn't a way back in. (Accounts known here aren't asked.)
    pub fn new_from_banned(&self, device: &str, addr: &str) -> bool {
        self.db
            .query_row(
                "SELECT NOT EXISTS (SELECT 1 FROM devices WHERE key = ?1) AND EXISTS (SELECT 1 FROM bans WHERE addr = ?2 AND addr != '' AND until > ?3)",
                params![device, addr, now()],
                |r| r.get(0),
            )
            .unwrap_or(false)
    }

    /// The account a character's name is of, and the name as it's written.
    fn account_named(&self, name: &str) -> Option<(String, String)> {
        let (key, name): (String, String) = self.db.query_row("SELECT key, name FROM names WHERE lower = ?1", [name.to_lowercase()], |r| Ok((r.get(0)?, r.get(1)?))).ok()?;
        (!key.starts_with("trash-")).then_some((key, name))
    }

    /// Whether a character kept here, or deleted lately, has the name.
    pub(super) fn name_taken(&self, name: &str) -> bool {
        self.db.query_row("SELECT 1 FROM names WHERE lower = ?1", [name.to_lowercase()], |_| Ok(())).is_ok()
    }

    /// An account joined another (a device linked): its mute and its Discord link come along, its role doesn't (a role is
    /// given by name, never carried by a code). The role it had.
    pub fn joined(&self, old: &str, to: &str) -> Role {
        let role = self.role(old);
        let links = ["UPDATE OR IGNORE discord_links SET account = ?2, key = ?2 || substr(key, length(?1) + 1) WHERE account = ?1", "DELETE FROM discord_links WHERE account = ?1 AND ?1 != ?2"];
        for sql in links.into_iter().chain(["UPDATE OR IGNORE mutes SET account = ?2 WHERE account = ?1", "DELETE FROM mutes WHERE account = ?1 AND ?1 != ?2", "DELETE FROM roles WHERE account = ?1 AND ?1 != ?2"]) {
            if self.db.execute(sql, [old, to]).is_err() {
                log("staff: an account's role or mute couldn't be moved");
            }
        }
        role
    }

    pub(super) fn record(&self, by: &By, line: &str) {
        let done = self
            .db
            .execute("INSERT INTO staff_log (at, account, name, role, line) VALUES (?1, ?2, ?3, ?4, ?5)", params![now(), by.account.as_deref().unwrap_or(""), by.name, by.role.id(), line])
            .and_then(|_| self.db.execute("DELETE FROM staff_log WHERE seq <= (SELECT MAX(seq) FROM staff_log) - ?1", [RECORD_KEEP]));
        if let Err(e) = done {
            log(&format!("staff: the record couldn't be written: {e}"));
        }
    }

    pub(super) fn recorded(&self, most: i64) -> Vec<String> {
        let Ok(mut st) = self.db.prepare("SELECT at, name, role, line FROM staff_log ORDER BY seq DESC LIMIT ?1") else { return Vec::new() };
        let mut l: Vec<String> = st
            .query_map([most], |r| Ok(format!("{} {} ({}): {}", utc_stamp(r.get::<_, i64>(0)?.max(0) as u64), r.get::<_, String>(1)?, r.get::<_, String>(2)?, r.get::<_, String>(3)?)))
            .map(|r| r.flatten().collect())
            .unwrap_or_default();
        l.reverse();
        l
    }
}

impl Server {
    pub(super) fn shown(c: &Conn) -> &str {
        c.info.as_ref().map(|i| &i.name).or(c.named.as_ref()).unwrap_or(&c.name)
    }

    /// A line only this player sees.
    pub(super) fn tell(&mut self, peer: Peer, text: &str) {
        // (the game shows 70 characters a line: more goes on the next)
        let mut line = String::new();
        let mut lines = Vec::new();
        for w in text.split(' ') {
            if !line.is_empty() && line.len() + 1 + w.len() > 70 {
                lines.push(std::mem::take(&mut line));
            }
            if !line.is_empty() {
                line.push(' ');
            }
            line += w;
        }
        lines.push(line);
        for l in lines {
            let mut m = vec![proto::K_TELL];
            m.extend_from_slice(chat_text(&l).as_bytes());
            self.send(peer, &m, true);
        }
    }

    /// Their account is known: a ban keeps them out (true), a mute holds.
    pub(super) fn kept_out(&mut self, peer: Peer, device: &str) -> bool {
        let addr = self.host.address(peer).filter(tells_apart).map(|a| a.to_string()).unwrap_or_default();
        if self.store.new_from_banned(device, &addr) {
            log(&format!("staff: player {peer} turned away: new here, from a banned player's address"));
            self.kick_peer(peer, "new players aren't let in from here now");
            return true;
        }
        false
    }

    pub(super) fn banned(&mut self, peer: Peer, account: &str) -> bool {
        let Some(b) = self.store.ban(account) else { return false };
        log(&format!("staff: {} (account {}) is banned {}: turned away", b.name, short(account), b.lasts()));
        self.hooks.notice(&format!("{}, banned {}, was turned away", webhook::plain(&b.name), b.lasts()));
        self.kick_peer(peer, &format!("banned {}{}", b.lasts(), b.because()));
        true
    }

    /// The player's mute as their account has it now.
    pub(super) fn refresh_mute(&mut self, peer: Peer) {
        let m = self.conns.get(&peer).and_then(|c| c.account.as_deref()).and_then(|a| self.store.mute(a));
        self.muted.set(peer, m.map(|m| m.until));
    }

    /// The player's role as their account has it now, told to the games that show it (theirs too).
    pub(super) fn refresh_role(&mut self, peer: Peer) {
        let Some(c) = self.conns.get(&peer) else { return };
        // (only who chose a character: none is shown before)
        let role = c.account.as_deref().filter(|_| c.key.is_some()).map_or(Role::Player, |a| self.store.role(a));
        if c.role == role {
            return;
        }
        self.conns.get_mut(&peer).unwrap().role = role;
        self.set_intro(peer);
        let m = [proto::K_STAFF, role.wire()];
        self.host.send_from(peer, BROADCAST, APP_CHANNEL, &m, true);
        self.send(peer, &m, true);
    }

    /// They're in: staff are told what they are here.
    pub(super) fn greet_staff(&mut self, peer: Peer) {
        self.refresh_role(peer);
        let Some(a) = self.conns.get(&peer).and_then(|c| c.account.clone()) else { return };
        let role = self.store.role(&a);
        if role > Role::Player {
            self.tell(peer, &format!("You are {} {} here. /help lists your commands.", article(role), role.title()));
        }
    }

    /// Those muted who tried to speak are told, once a frame at most.
    pub(super) fn staff_frame(&mut self) {
        for p in self.muted.tried() {
            let m = self.conns.get(&p).and_then(|c| c.account.as_deref()).and_then(|a| self.store.mute(a));
            if let Some(m) = m {
                self.tell(p, &format!("You are muted {}{}. Nobody got that.", m.lasts(), m.because()));
            }
        }
    }

    /// Who gives a command from the game: only who chose a character has a role (a name of theirs is
    /// in the record).
    pub(super) fn staff_by(&self, peer: Peer) -> Option<By> {
        let c = self.conns.get(&peer)?;
        let account = c.account.clone().filter(|_| c.key.is_some());
        let role = account.as_deref().map_or(Role::Player, |a| self.store.role(a));
        Some(By { name: Self::shown(c).to_string(), account, role })
    }

    /// A chat line starting with `/`: a command, if they may give it. The answer is theirs alone.
    pub(super) fn chat_command(&mut self, peer: Peer, text: &str) {
        let line = text.trim_start_matches('/').trim().to_string();
        let (cmd, rest) = line.split_once(' ').map_or((line.as_str(), ""), |(c, r)| (c, r.trim()));
        let cmd = cmd.to_ascii_lowercase();
        // (everyone has this one where a Discord channel is joined, and those of safety.rs)
        if cmd == "discord" && self.bridge.listens() {
            return self.discord_command(peer, rest);
        }
        if self.own_command(peer, &cmd, rest) {
            return;
        }
        let Some(by) = self.staff_by(peer) else { return };
        let role = by.role;
        let known = COMMANDS.iter().any(|c| c.0 == cmd);
        if role == Role::Player && cmd != "help" || !known && cmd != "help" {
            return self.tell(peer, &format!("There's no command /{}.", chat_text(&cmd)));
        }
        if cmd == "help" {
            let mine: Vec<&(&str, Role, &str)> = COMMANDS.iter().filter(|c| self.permits.needs(c.0) <= role).collect();
            let asked = rest.trim_start_matches('/').to_ascii_lowercase();
            let discord = self.bridge.listens().then_some(("discord", "(links your Discord account)"));
            let all: Vec<(&str, &str)> = mine.iter().map(|c| (c.0, c.2)).chain(super::safety::OWN).chain(discord).collect();
            let text = match all.iter().find(|c| c.0 == asked) {
                Some(c) => format!("/{}: {}", c.0, c.1),
                None => format!("Yours: {}. /help COMMAND says how.", all.iter().map(|c| format!("/{}", c.0)).collect::<Vec<_>>().join(" ")),
            };
            self.tell(peer, &text);
            return;
        }
        if self.permits.needs(&cmd) > role {
            log(&format!("staff: {} ({}) may not: /{line}", by.name, role.id()));
            return self.tell(peer, &format!("/{cmd} isn't for {} {}.", article(role), role.title()));
        }
        log(&format!("staff: {} ({}, account {}): /{line}", by.name, role.id(), short(by.account.as_deref().unwrap_or(""))));
        self.store.record(&by, &format!("/{line}"));
        if cmd == "reports" { // (told, not logged: the log may be public)
            for l in self.reports_command(rest, &by) {
                self.tell(peer, &l);
            }
            return;
        }
        copy_log(true);
        if !self.staff_command(&cmd, rest, &by) {
            self.console_line(format!("{cmd} {rest}").trim());
        }
        if matches!(cmd.as_str(), "update" | "restart") {
            self.updates.answer(by.account.clone()); // (the rest of it comes later)
        }
        let answer = copy_log(false);
        self.staff_did(&by, &format!("/{line}"), answer.first());
        let more = answer.len().saturating_sub(ANSWER_LINES);
        for l in answer.into_iter().take(ANSWER_LINES) {
            self.tell(peer, l.strip_prefix("console: ").unwrap_or(&l));
        }
        if more > 0 {
            self.tell(peer, &format!("... and {more} more (the server's log has them)"));
        }
    }

    /// Whom `rest` starts with, and what follows: a character's name (which may have spaces: the
    /// longest that is one), on or not; a player's number; `ACCOUNT/SLOT`; someone on who hasn't
    /// chosen a character. Never a part of a name.
    pub(super) fn whom(&self, rest: &str) -> Result<(Target, String), String> {
        let rest = rest.trim();
        let quoted = rest.strip_prefix('"').and_then(|r| r.split_once('"'));
        let splits: Vec<(&str, &str)> = match quoted {
            Some((n, more)) => vec![(n, more.trim())],
            None => {
                let mut v: Vec<(&str, &str)> = rest.match_indices(' ').map(|(i, _)| (rest[..i].trim(), rest[i..].trim())).collect();
                v.push((rest, ""));
                v.reverse();
                v
            }
        };
        let on = |p: Peer, c: &Conn| Target { name: Self::shown(c).to_string(), peer: Some(p), account: c.account.clone(), key: c.key.clone() };
        for &(n, more) in &splits {
            if let Some((&p, c)) = self.conns.iter().find(|(_, c)| c.key.is_some() && Self::shown(c).eq_ignore_ascii_case(n)) {
                return Ok((on(p, c), more.into()));
            }
            if let Some((key, name)) = self.store.account_named(n) {
                let account = split_key(&key).0.to_string();
                let peer = self.conns.iter().find(|(_, c)| c.account.as_ref() == Some(&account)).map(|(&p, _)| p);
                return Ok((Target { name, peer, account: Some(account), key: Some(key) }, more.into()));
            }
        }
        let &(first, more) = splits.last().unwrap();
        if let Some((p, c)) = first.parse::<Peer>().ok().and_then(|p| Some((p, self.conns.get(&p)?))) {
            return Ok((on(p, c), more.into()));
        }
        if let Some((a, _)) = first.split_once('/').filter(|(a, _)| a.len() >= 6) {
            let found = self.store.find_characters(first, 2 * SLOTS as usize);
            if let ([s], false) = (&found[..], a.is_empty()) {
                let account = split_key(&s.key).0.to_string();
                let peer = self.conns.iter().find(|(_, c)| c.account.as_ref() == Some(&account)).map(|(&p, _)| p);
                return Ok((Target { name: s.name.clone(), peer, account: Some(account), key: Some(s.key.clone()) }, more.into()));
            }
        }
        for &(n, more) in &splits {
            if let Some((&p, c)) = self.conns.iter().find(|(_, c)| c.key.is_none() && Self::shown(c).eq_ignore_ascii_case(n)) {
                return Ok((on(p, c), more.into()));
            }
        }
        Err(if rest.is_empty() { "who? (a character's name, or a number from players)".into() } else { format!("no player {first} (the whole name, or a number from players)") })
    }

    /// Why `by` may not act on them; None if they may.
    pub(super) fn shielded(&self, t: &Target, by: &By) -> Option<String> {
        let role = t.account.as_deref().map_or(Role::Player, |a| self.store.role(a));
        if t.account.is_some() && t.account == by.account {
            return Some("that's you".into());
        }
        (role >= by.role).then(|| format!("{} is {} {}: you can't", t.name, article(role), role.title()))
    }

    pub(super) fn peers_of(&self, account: &str) -> Vec<Peer> {
        self.conns.iter().filter(|(_, c)| c.account.as_deref() == Some(account)).map(|(&p, _)| p).collect()
    }

    /// The staff's own commands, from the console or a chat; false when `cmd` isn't one.
    pub(super) fn staff_command(&mut self, cmd: &str, rest: &str, by: &By) -> bool {
        let done = match cmd {
            "kick" => self.do_kick(rest, by),
            "warn" => self.do_warn(rest, by),
            "mute" => self.do_penalty(rest, by, false),
            "ban" => self.do_penalty(rest, by, true),
            "unmute" => self.do_lift(rest, by, "mutes"),
            "unban" => self.do_lift(rest, by, "bans"),
            "mutes" | "bans" => {
                let l = self.store.penalties(cmd, None);
                for p in &l {
                    log(&format!("{} ({}) {}, by {}{}", p.name, short(&p.account), p.lasts(), p.by, p.because()));
                }
                log(&format!("{cmd}: {}", l.len()));
                Ok(())
            }
            "role" => self.do_role(rest, by),
            "unlink" => self.whom(rest).and_then(|(t, _)| self.unlink_target(&t, by)),
            "staff" => {
                let l = self.store.staff();
                for (account, role, name, since, by) in &l {
                    let on = if self.peers_of(account).is_empty() { "" } else { ", on now" };
                    log(&format!("{name} ({}/1): {}, since {} by {by}{on}", short(account), role.title(), utc_stamp((*since).max(0) as u64)));
                }
                log(&format!("staff: {}{}", l.len(), if self.args.keep { "" } else { " (no-keep: players have no accounts here, so no roles)" }));
                Ok(())
            }
            "reports" => { // (the console's words are the log's: no names or lines here)
                log(&format!("reports: {} waiting (read them with /reports in the game, or on the panel)", self.store.reports(false).len()));
                Ok(())
            }
            "stafflog" => {
                let l = self.store.recorded(rest.parse().unwrap_or(20).clamp(1, 1000));
                for s in &l {
                    log(s);
                }
                log(&format!("stafflog: {}", l.len()));
                Ok(())
            }
            "item" => {
                let found = self.items_named(rest);
                for (c, i, code, name) in found.iter().take(12) {
                    log(&format!("{code} {name} ({c}, {i})"));
                }
                log(&format!("item: {}{}", found.len(), if found.len() > 12 { " (the first 12; more of its name finds fewer)" } else { "" }));
                Ok(())
            }
            "give" => self.do_give(rest, by),
            "gifts" => self.do_gifts(rest),
            "chest" => self.do_chest(rest),
            "teleport" | "summon" => self.do_move(cmd == "summon", rest, by),
            _ => return false,
        };
        if let Err(why) = done {
            log(&format!("console: {cmd}: {why}"));
        }
        true
    }

    fn do_kick(&mut self, rest: &str, by: &By) -> Result<(), String> {
        let (t, why) = self.whom(rest)?;
        self.kick(&t, why, by)
    }

    pub(super) fn kick(&mut self, t: &Target, why: String, by: &By) -> Result<(), String> {
        let peer = t.peer.ok_or(format!("{} isn't on", t.name))?;
        if let Some(no) = self.shielded(t, by) {
            return Err(no);
        }
        let why = if why.is_empty() { "removed by the server".to_string() } else { why };
        log(&format!("kicking {} (player {peer}): {why}", t.name));
        self.kick_peer(peer, &why);
        Ok(())
    }

    fn do_move(&mut self, summon: bool, rest: &str, by: &By) -> Result<(), String> {
        let me = by.account.as_deref().and_then(|a| self.peers_of(a).first().copied()).ok_or("only from the game: it's about where you are")?;
        let (t, _) = self.whom(rest)?;
        let peer = t.peer.ok_or(format!("{} isn't on", t.name))?;
        if peer == me {
            return Err("that's you".into());
        }
        if summon {
            if let Some(no) = self.shielded(&t, by) {
                return Err(no);
            }
            self.move_to(peer, me, Some(&by.name), by.account.clone())?;
            log(&format!("summoning {}", t.name));
        } else {
            self.move_to(me, peer, None, by.account.clone())?;
            log(&format!("going to {}", t.name));
        }
        Ok(())
    }

    fn do_chest(&mut self, rest: &str) -> Result<(), String> {
        let (t, more) = self.whom(rest)?;
        let peer = t.peer.ok_or(format!("{} isn't on", t.name))?;
        let (risky, trap) = match more.trim().to_ascii_lowercase().as_str() {
            "" | "explosion" | "0" => (true, Some(0)),
            "1" => (true, Some(1)),
            "2" => (true, Some(2)),
            "any" => (true, None),
            "treasure" => (false, None),
            other => return Err(format!("{other}: explosion, 1, 2, any or treasure")),
        };
        let key = self.conns.get(&peer).and_then(|c| c.field).ok_or(format!("{} isn't in a field the server runs", t.name))?;
        let f = self.fields.get_mut(&key).ok_or(format!("{} isn't in a field the server runs", t.name))?;
        let outs = f.staff_box(peer, risky, trap)?;
        self.deliver(outs);
        log(&format!("a box for {}", t.name));
        Ok(())
    }

    fn do_warn(&mut self, rest: &str, _: &By) -> Result<(), String> {
        let (t, text) = self.whom(rest)?;
        self.warn(&t, &text)
    }

    pub(super) fn warn(&mut self, t: &Target, text: &str) -> Result<(), String> {
        let peer = t.peer.ok_or(format!("{} isn't on", t.name))?;
        if text.is_empty() {
            return Err("WHO TEXT".into());
        }
        self.tell(peer, &format!("Warning from the staff: {text}"));
        log(&format!("{} is warned: {text}", t.name));
        Ok(())
    }

    fn do_penalty(&mut self, rest: &str, by: &By, ban: bool) -> Result<(), String> {
        let (t, more) = self.whom(rest)?;
        self.penalize(&t, &more, by, ban)
    }

    /// A ban or a mute; `more`: `[TIME] [WHY]`.
    pub(super) fn penalize(&mut self, t: &Target, more: &str, by: &By, ban: bool) -> Result<(), String> {
        if let Some(no) = self.shielded(t, by) {
            return Err(no);
        }
        let account = t.account.clone().ok_or(if self.args.keep { "their account isn't known yet (kick works)" } else { "no-keep: players have no accounts here (kick works)" })?;
        let (until, why) = time_and_why(more, if ban { FOREVER } else { MUTE_MINUTES * 60 });
        let p = Penalty { account: account.clone(), name: t.name.clone(), until, why, by: by.name.clone() };
        if ban {
            let addr = t.peer.and_then(|p| self.host.address(p)).filter(tells_apart).map(|a| a.to_string()).unwrap_or_default();
            self.store.add_ban(&p, &addr).map_err(|e| e.to_string())?;
            for q in self.peers_of(&account) {
                self.kick_peer(q, &format!("banned {}{}", p.lasts(), p.because()));
            }
        } else {
            self.store.add_mute(&p).map_err(|e| e.to_string())?;
            for q in self.peers_of(&account) {
                self.refresh_mute(q);
                self.tell(q, &format!("You are muted {}{}", p.lasts(), p.because()));
            }
        }
        log(&format!("{} is {} {}{}", p.name, if ban { "banned" } else { "muted" }, p.lasts(), p.because()));
        Ok(())
    }

    fn do_lift(&mut self, rest: &str, by: &By, table: &str) -> Result<(), String> {
        // (by the name it was given for, or the account bans and mutes show, first: the character may
        // be gone)
        let kept = self.store.penalties(table, None).into_iter().find(|p| p.name.eq_ignore_ascii_case(rest) || short(&p.account).eq_ignore_ascii_case(rest));
        let t = match kept {
            Some(p) => Target { name: p.name, peer: None, account: Some(p.account), key: None },
            None => self.whom(rest)?.0,
        };
        self.lift_from(&t, by, table)
    }

    pub(super) fn lift_from(&mut self, t: &Target, by: &By, table: &str) -> Result<(), String> {
        if let Some(no) = self.shielded(t, by) {
            return Err(no);
        }
        let what = if table == "bans" { "banned" } else { "muted" };
        let account = t.account.clone().ok_or(format!("{} isn't {what}", t.name))?;
        if !self.store.lift(table, &account).map_err(|e| e.to_string())? {
            return Err(format!("{} isn't {what}", t.name));
        }
        if table == "mutes" {
            for q in self.peers_of(&account) {
                self.refresh_mute(q);
                self.tell(q, "You are no longer muted.");
            }
        }
        log(&format!("{} is no longer {what}", t.name));
        Ok(())
    }

    fn do_role(&mut self, rest: &str, by: &By) -> Result<(), String> {
        let usage = || "WHO player|moderator|gm|admin".to_string();
        let (who, word) = rest.rsplit_once(' ').ok_or_else(usage)?;
        let role = Role::parse(word).ok_or_else(usage)?;
        let (t, left) = self.whom(who)?;
        if !left.is_empty() {
            return Err(usage());
        }
        self.make_role(&t, role, by)
    }

    pub(super) fn make_role(&mut self, t: &Target, role: Role, by: &By) -> Result<(), String> {
        if let Some(no) = self.shielded(t, by) {
            return Err(no);
        }
        if role >= by.role {
            return Err(format!("only someone above {} {} can make one", article(role), role.title()));
        }
        let account = t.account.clone().ok_or(if self.args.keep { "their account isn't known yet" } else { "no-keep: players have no accounts here, so no roles" })?;
        self.store.set_role(&account, &t.name, role, &by.name).map_err(|e| e.to_string())?;
        log(&format!("{} (account {}) is now {} {}", t.name, short(&account), article(role), role.title()));
        for p in self.peers_of(&account) {
            self.refresh_role(p);
            let more = if role > Role::Player { ". /help lists your commands." } else { " here." };
            self.tell(p, &format!("You are now {} {}{more}", article(role), role.title()));
        }
        Ok(())
    }

    /// Items whose name holds `text`, or whose edit code it is: category, id, code, name.
    fn items_named(&self, text: &str) -> Vec<(u8, u16, String, String)> {
        let t = &self.tables;
        let e = &t.equipment;
        let gear = e.weapons.iter().chain([&e.head, &e.body, &e.arm, &e.leg]).map(|l| l.iter().map(|x| (&x.name, &x.code)).collect::<Vec<_>>());
        let items = t.items.iter().map(|l| l.iter().map(|x| (&x.name, &x.code)).collect::<Vec<_>>());
        let text = text.trim().to_lowercase();
        let mut out = Vec::new();
        for (c, list) in gear.chain(items).enumerate() {
            for (i, (name, code)) in list.into_iter().enumerate() {
                let (name, code) = (name.clone().unwrap_or_default(), code.clone().unwrap_or_default());
                if !name.is_empty() && !text.is_empty() && (name.to_lowercase().contains(&text) || code.eq_ignore_ascii_case(&text)) && item_in_tables(t, c as u8, i as u16) {
                    out.push((c as u8, i as u16, code, name));
                }
            }
        }
        for (&(c, i), w) in &e.added.weapons {
            let name = w.name.clone().unwrap_or_default();
            if !text.is_empty() && name.to_lowercase().contains(&text) {
                out.push((c as u8, i as u16, String::new(), name));
            }
        }
        // (the whole name, or the code, is that one)
        if let Some(k) = out.iter().position(|x| x.2.eq_ignore_ascii_case(&text) || x.3.eq_ignore_ascii_case(&text)) {
            out.swap(0, k);
        }
        out
    }

    fn do_give(&mut self, rest: &str, by: &By) -> Result<(), String> {
        let (t, more) = self.whom(rest)?;
        // (the character named: another of the account's may be the one being played)
        let peer = t.key.as_deref().map_or(t.peer, |k| self.playing(k));
        if more.is_empty() {
            return Err("WHO ITEM [COUNT] (item TEXT finds them)".into());
        }
        let one = |s: &str| {
            let f = self.items_named(s);
            let whole = f.first().is_some_and(|x| x.2.eq_ignore_ascii_case(s) || x.3.eq_ignore_ascii_case(s));
            if whole || f.len() == 1 { Ok(f[0].clone()) } else { Err(f.len()) }
        };
        let counted = more.rsplit_once(' ').and_then(|(i, n)| Some((i.trim(), n.parse::<u8>().ok().filter(|n| (1..=99).contains(n))?)));
        let (item, n) = match (one(&more), counted) {
            (Ok(i), _) => (i, 1),
            (Err(_), Some((i, n))) => (one(i).map_err(|k| (k, i.to_string())).map_err(|(k, i)| no_item(k, &i))?, n),
            (Err(k), None) => return Err(no_item(k, &more)),
        };
        match (peer, t.key) {
            (Some(p), _) => self.give(p, &t.name, item, n, by),
            (None, Some(key)) => log(&self.hold_gift(&key, &t.name, (item.0, item.1), &item.3, n, by)?),
            (None, None) => return Err(format!("{} isn't on", t.name)),
        }
        Ok(())
    }

    /// `n` of an item (category, id, code, name) into a player's bag.
    pub(super) fn give(&mut self, peer: Peer, to: &str, (c, id, code, name): (u8, u16, String, String), n: u8, by: &By) {
        let b = id.to_le_bytes();
        self.send(peer, &[proto::K_GIVE_ITEM, c, b[0], b[1], n], true);
        self.credit_gift(peer, (c, id), n, "a gift from the staff");
        let code = if code.is_empty() { code } else { format!(" ({code})") }; // (a mod's weapon has none)
        log(&format!("{to} gets {name} x{n}{code} from {}", by.name));
    }
}

fn no_item(found: usize, text: &str) -> String {
    if found == 0 { format!("no item {text}") } else { format!("{text} is in {found} items' names (item {text})") }
}

fn article(r: Role) -> &'static str {
    if r == Role::Admin { "an" } else { "a" }
}

thread_local! {
    /// While a command from a chat runs: the log's lines, its answer.
    static COPY: RefCell<Option<Vec<String>>> = const { RefCell::new(None) };
}

/// Starts (true) or ends keeping a copy of what's logged: the copy so far.
pub(super) fn copy_log(on: bool) -> Vec<String> {
    COPY.with(|c| c.replace(on.then(Vec::new))).unwrap_or_default()
}

/// (`log`: a line of it.)
pub fn log_copy(text: &str) {
    COPY.with(|c| {
        if let Some(l) = c.borrow_mut().as_mut() {
            l.push(text.to_string());
        }
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn times_read() {
        assert_eq!(parse_span("30"), Some(1800));
        assert_eq!(parse_span("2h"), Some(7200));
        assert_eq!(parse_span("7d"), Some(604800));
        assert_eq!(parse_span("forever"), Some(FOREVER));
        for s in ["", "0", "h", "rude", "-5", "é"] {
            assert_eq!(parse_span(s), None, "{s}");
        }
        let (t, why) = time_and_why("rude words", 60);
        assert!((t - now() - 60).abs() <= 1 && why == "rude words");
        assert_eq!(time_and_why("forever", 60), (FOREVER, String::new()));
        assert_eq!((span(59), span(1800), span(7200), span(7 * 86400)), ("1 minute".into(), "30 minutes".into(), "2 hours".into(), "7 days".into()));
    }

    #[test]
    fn the_options_move_commands_between_roles() {
        let p = Permits::default();
        assert!(p.needs("kick") == Role::Moderator && p.needs("ban") == Role::GameMaster && p.needs("stop") == Role::Admin);
        assert!(["lua", "code", "forget", "delete", "delete-account", "rename", "panel-invite", "rollback", "restore", "nonsense"].iter().all(|c| p.needs(c) == Role::Console));
        let p = Permits::with(&[(Role::Moderator, "kick, /ban mute".into()), (Role::GameMaster, "give ban".into())]).unwrap();
        assert!(p.needs("ban") == Role::Moderator && p.needs("give") == Role::GameMaster && p.needs("stop") == Role::Admin);
        assert_eq!(p.needs("say"), Role::Console, "left out of its role's list");
        assert!(Permits::with(&[(Role::Admin, "lua".into())]).is_err());
    }

    #[test]
    fn only_telling_addresses_count() {
        for (a, yes) in [("8.8.8.8", true), ("127.0.0.1", false), ("192.168.1.5", false), ("172.17.0.1", false), ("10.0.0.3", false)] {
            assert_eq!(tells_apart(&a.parse().unwrap()), yes, "{a}");
        }
    }

    #[test]
    fn a_new_device_from_a_banned_address_stays_out() {
        let dir = std::env::temp_dir().join(format!("imoq_mmo_roles_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let s = Store::open(&dir).unwrap();
        let (bad, friend, new) = (hex(&[1; 16]), hex(&[2; 16]), hex(&[3; 16]));
        s.device_account(&bad).unwrap();
        s.device_account(&friend).unwrap();
        let ban = |until| Penalty { account: bad.clone(), name: "Elk".into(), until, why: String::new(), by: "x".into() };
        s.add_ban(&ban(FOREVER), "8.8.8.8").unwrap();
        assert!(s.new_from_banned(&new, "8.8.8.8") && !s.new_from_banned(&friend, "8.8.8.8") && !s.new_from_banned(&new, "8.8.4.4") && !s.new_from_banned(&new, ""));
        s.add_ban(&ban(now() - 1), "8.8.8.8").unwrap();
        assert!(s.ban(&bad).is_none() && !s.new_from_banned(&new, "8.8.8.8"), "over");
        // linking: a mute goes along, a role doesn't
        s.add_mute(&ban(FOREVER)).unwrap();
        s.set_role(&bad, "Elk", Role::GameMaster, "x").unwrap();
        assert_eq!(s.joined(&bad, &friend), Role::GameMaster);
        assert!(s.mute(&friend).is_some() && s.mute(&bad).is_none() && s.role(&friend) == Role::Player && s.role(&bad) == Role::Player);
        drop(s);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn slot_keys_are_one_account() {
        assert_eq!(split_key(&super::super::accounts::slot_key("abc", 3)).0, "abc");
    }
}
