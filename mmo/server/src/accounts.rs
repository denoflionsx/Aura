//! Accounts, their devices and their character slots (docs/mmo-server.md, "Accounts").
//!
//! A device (a game's folder, a browser) has a key of its own for this server (`server-keys.txt`);
//! the server says which account it opens (`devices`). An account's id is its first device's key.
//! It has SLOTS characters, completely separate: each has a key of its own that everything kept of
//! it hangs off (its save, story, name, mail, held gifts, lasting player id, the scripts' data): slot 1's is
//! the account's id (an account from before slots is its slot 1), slot N's `<account>-N`.
//!
//! A second device joins an account with a one-time code shown by the first. A deleted character's
//! rows move to a key no account reaches (`trash-N`) and stay TRASH_DAYS for the console's restore.

use super::store::{err, now, valid_key, Account, Store};
use super::*;
use rusqlite::{params, OptionalExtension};

/// Characters an account may have.
pub const SLOTS: u8 = 8;
/// Days a deleted character can still be put back.
pub const TRASH_DAYS: i64 = 30;
/// How long a code a player asked for opens their account, and one from the console.
const CODE_MINUTES: u64 = 10;
const ADMIN_CODE_MINUTES: u64 = 24 * 60;
/// The console's link codes go here, not into its log.
pub const CODE_FILE: &str = "link-code.txt";
/// Wrong codes a connection may try.
const CODE_TRIES: u8 = 5;

const CLASSES: [&str; 6] = ["Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster"];

pub const SCHEMA: &str = "
    CREATE TABLE IF NOT EXISTS devices (key TEXT PRIMARY KEY, account TEXT NOT NULL, added INTEGER NOT NULL, seen INTEGER NOT NULL) WITHOUT ROWID;
    CREATE INDEX IF NOT EXISTS devices_account ON devices (account);
    CREATE TABLE IF NOT EXISTS trash (id INTEGER PRIMARY KEY AUTOINCREMENT, account TEXT NOT NULL, slot INTEGER NOT NULL, name TEXT NOT NULL, deleted INTEGER NOT NULL);
";

/// The key everything of an account's character in `slot` (1 to SLOTS) is kept under.
pub fn slot_key(account: &str, slot: u8) -> String {
    if slot <= 1 { account.to_string() } else { format!("{account}-{slot}") }
}

/// A character key's account and slot.
pub fn split_key(key: &str) -> (&str, u8) {
    match key.rsplit_once('-') {
        Some((a, n)) if n.len() == 1 => match n.parse::<u8>() {
            Ok(n) if (2..=SLOTS).contains(&n) => (a, n),
            _ => (key, 1),
        },
        _ => (key, 1),
    }
}

/// A name a player can type in the game's menus (ASCII, without the percent sign).
pub fn typable(name: &str) -> bool {
    !name.is_empty() && name.chars().all(|c| (' '..='~').contains(&c) && c != '%')
}

/// Whether `typed` is what deleting a character named `name` asks for.
pub fn confirms(name: &str, typed: &str) -> bool {
    typed.trim().eq_ignore_ascii_case(if typable(name) { name.trim() } else { "DELETE" })
}

/// A character as the select screen and the console show it.
#[derive(Clone, Debug, PartialEq)]
pub struct Summary {
    pub key: String,
    pub slot: u8,
    /// Its own name, from its save.
    pub name: String,
    pub level: i32,
    pub job: i32,
    pub volume: i32,
    /// When it was last saved or played (seconds, UTC).
    pub updated: i64,
}

impl Summary {
    pub fn class(&self) -> &'static str {
        CLASSES.get(self.job as usize).copied().unwrap_or("?")
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct Deleted {
    pub id: i64,
    pub account: String,
    pub slot: u8,
    pub name: String,
    pub deleted: i64,
}

/// Moves all that's kept under one character key to another (what that one held goes first).
fn move_key(tx: &rusqlite::Connection, from: &str, to: &str) -> rusqlite::Result<()> {
    drop_key(tx, to)?;
    for t in ["parts", "players", "mail", "gifts", "names"] {
        tx.execute(&format!("UPDATE {t} SET key = ?2 WHERE key = ?1"), [from, to])?;
    }
    tx.execute("UPDATE script_data SET id = 'account_' || ?2 WHERE id = 'account_' || ?1", [from, to])?;
    Ok(())
}

fn drop_key(tx: &rusqlite::Connection, key: &str) -> rusqlite::Result<()> {
    for t in ["parts", "players", "mail", "gifts", "names"] {
        tx.execute(&format!("DELETE FROM {t} WHERE key = ?1"), [key])?;
    }
    tx.execute("DELETE FROM script_data WHERE id = 'account_' || ?1", [key])?;
    Ok(())
}

/// A character's rows to a key no account reaches, its name free: its number among the deleted.
fn trash_key(tx: &rusqlite::Connection, key: &str, name: &str) -> rusqlite::Result<i64> {
    let (account, slot) = split_key(key);
    tx.execute("INSERT INTO trash (account, slot, name, deleted) VALUES (?1, ?2, ?3, ?4)", params![account, slot, name, now()])?;
    let id = tx.last_insert_rowid();
    let to = format!("trash-{id}");
    move_key(tx, key, &to)?;
    tx.execute("DELETE FROM names WHERE key = ?1", [&to])?;
    Ok(id)
}

impl Store {
    /// Accounts from before devices: each key its own account's device (once).
    pub(super) fn take_in_devices(&self) -> std::io::Result<()> {
        if self.db.execute("INSERT OR IGNORE INTO meta VALUES ('took_in_devices', '1')", []).map_err(err)? == 1 {
            let t = now();
            self.db
                .execute("INSERT OR IGNORE INTO devices SELECT key, key, ?1, ?1 FROM (SELECT DISTINCT key FROM parts UNION SELECT key FROM players)", [t])
                .map_err(err)?;
        }
        Ok(())
    }

    /// The account a device's key opens; a new device's is a new one.
    pub fn device_account(&self, device: &str) -> std::io::Result<String> {
        if !valid_key(device) {
            return Err(std::io::Error::other("bad device key"));
        }
        let t = now();
        let known: Option<String> = self.db.query_row("SELECT account FROM devices WHERE key = ?1", [device], |r| r.get(0)).optional().map_err(err)?;
        if let Some(a) = known {
            self.db.execute("UPDATE devices SET seen = ?2 WHERE key = ?1", params![device, t]).map_err(err)?;
            return Ok(a);
        }
        // its own key names the account, unless one goes by it already (the device was forgotten,
        // or moved to another account: its key doesn't open the old one again)
        let used: bool = self
            .db
            .query_row(
                "SELECT EXISTS (SELECT 1 FROM devices WHERE account = ?1) OR EXISTS (SELECT 1 FROM trash WHERE account = ?1)
                    OR EXISTS (SELECT 1 FROM parts WHERE key = ?1 OR key GLOB ?1 || '-[2-9]')",
                [device],
                |r| r.get(0),
            )
            .map_err(err)?;
        let account = if used { hex(&random_id()) } else { device.to_string() };
        self.db.execute("INSERT INTO devices VALUES (?1, ?2, ?3, ?3)", params![device, account, t]).map_err(err)?;
        Ok(account)
    }

    pub fn devices(&self, account: &str) -> usize {
        self.db.query_row("SELECT COUNT(*) FROM devices WHERE account = ?1", [account], |r| r.get::<_, i64>(0)).unwrap_or(0) as usize
    }

    /// No device opens the account any more (a code from the console does again).
    pub fn forget_devices(&self, account: &str) -> std::io::Result<usize> {
        self.db.execute("DELETE FROM devices WHERE account = ?1", [account]).map_err(err)
    }

    /// The character kept under a key.
    pub fn summary(&self, key: &str) -> Option<Summary> {
        let a = self.load(key).filter(|a| !a.save.is_empty())?;
        let file = unhex(&a.save)?;
        let (name, level, job) = saves::who(&file)?;
        let story = unhex(&a.story).and_then(|b| Story::from_capture(&b).ok()).or_else(|| Story::from_file(&file).ok());
        let updated = self.db.query_row("SELECT MAX(updated) FROM parts WHERE key = ?1", [key], |r| r.get(0)).unwrap_or(0);
        Some(Summary { key: key.to_string(), slot: split_key(key).1, name, level, job, volume: story.map_or(1, |s| s.game_volume()), updated })
    }

    /// An account's slots, 1 first.
    pub fn slots(&self, account: &str) -> Vec<Option<Summary>> {
        (1..=SLOTS).map(|n| self.summary(&slot_key(account, n))).collect()
    }

    /// The name in a character's save claimed for it (tagged when another has it).
    pub fn claim_own_name(&self, key: &str) {
        if let Some(s) = self.summary(key).filter(|s| typable(&s.name)) {
            self.claim_name(key, &s.name);
        }
    }

    fn kept(&self, key: &str) -> bool {
        self.db.query_row("SELECT EXISTS (SELECT 1 FROM parts WHERE key = ?1 AND part = 'save' AND value != '')", [key], |r| r.get(0)).unwrap_or(false)
    }

    /// An account's free slots, those someone is starting a character in (`busy`) left out.
    fn free_slots(&self, account: &str, busy: &[String]) -> Vec<u8> {
        (1..=SLOTS).filter(|&n| { let k = slot_key(account, n); !self.kept(&k) && !busy.contains(&k) }).collect()
    }

    /// A character deleted: out of its slot, its name free, kept TRASH_DAYS.
    pub fn trash(&self, key: &str, name: &str) -> std::io::Result<i64> {
        let tx = self.db.unchecked_transaction().map_err(err)?;
        let id = trash_key(&tx, key, name).map_err(err)?;
        tx.commit().map_err(err)?;
        Ok(id)
    }

    /// A character by another name, which nobody else here may have.
    pub fn rename(&self, key: &str, to: &str) -> Result<(), String> {
        saves::name_allowed(to)?;
        let holder: Option<String> = self.db.query_row("SELECT key FROM names WHERE lower = ?1", [to.to_lowercase()], |r| r.get(0)).optional().map_err(|e| e.to_string())?;
        if holder.is_some_and(|k| k != key) {
            return Err(format!("another character is called {to}"));
        }
        let mut a = self.load(key).ok_or("no such character")?;
        let file = unhex(&a.save).filter(|f| saves::who(f).is_some()).ok_or("its save doesn't read")?;
        a.save = hex(&saves::renamed(&file, to));
        self.save(&a).map_err(|e| e.to_string())?;
        self.db.execute("DELETE FROM names WHERE key = ?1", [key]).map_err(|e| e.to_string())?;
        self.claim_own_name(key);
        Ok(())
    }

    /// An account deleted for good, all of it or nothing: its characters, those deleted before too,
    /// its devices, role and mute. A banned one keeps its ban, and its devices and Discord link with it: forgotten,
    /// they'd open a new account the ban isn't on. How many characters it had.
    pub fn delete_account(&self, account: &str) -> std::io::Result<usize> {
        let had = self.slots(account).into_iter().flatten().count();
        let trashed: Vec<i64> = self.deleted().into_iter().filter(|d| d.account == account).map(|d| d.id).collect();
        let banned = self.ban(account).is_some();
        let done = || -> rusqlite::Result<()> {
            let tx = self.db.unchecked_transaction()?;
            for key in (1..=SLOTS).map(|n| slot_key(account, n)).chain(trashed.iter().map(|id| format!("trash-{id}"))) {
                drop_key(&tx, &key)?;
            }
            tx.execute("DELETE FROM trash WHERE account = ?1", [account])?;
            for t in ["roles", "mutes"].into_iter().chain(["devices", "discord_links"].into_iter().filter(|_| !banned)) {
                tx.execute(&format!("DELETE FROM {t} WHERE account = ?1"), [account])?;
            }
            tx.execute("DELETE FROM blocks WHERE account = ?1 OR blocked = ?1", [account])?;
            tx.execute("DELETE FROM reports WHERE by = ?1 OR account = ?1", [account])?;
            tx.commit()
        };
        done().map_err(err)?;
        Ok(had)
    }

    /// The deleted characters still kept, the latest first.
    pub fn deleted(&self) -> Vec<Deleted> {
        let Ok(mut st) = self.db.prepare("SELECT id, account, slot, name, deleted FROM trash ORDER BY id DESC") else { return Vec::new() };
        st.query_map([], |r| Ok(Deleted { id: r.get(0)?, account: r.get(1)?, slot: r.get(2)?, name: r.get(3)?, deleted: r.get(4)? })).map(|r| r.flatten().collect()).unwrap_or_default()
    }

    /// A deleted character back in its slot, or another free one of its account's: which.
    pub fn restore(&self, id: i64, busy: &[String]) -> Result<(Deleted, u8), String> {
        let d = self.deleted().into_iter().find(|d| d.id == id).ok_or("no such deleted character (deleted)")?;
        let free = self.free_slots(&d.account, busy);
        let slot = free.iter().copied().find(|&n| n == d.slot).or(free.first().copied()).ok_or("its account has no free slot")?;
        let done = || -> rusqlite::Result<()> {
            let tx = self.db.unchecked_transaction()?;
            move_key(&tx, &format!("trash-{id}"), &slot_key(&d.account, slot))?;
            tx.execute("DELETE FROM trash WHERE id = ?1", [id])?;
            tx.commit()
        };
        done().map_err(|e| e.to_string())?;
        self.claim_own_name(&slot_key(&d.account, slot));
        Ok((d, slot))
    }

    /// Deleted characters past their days: gone. How many.
    pub fn purge_trash(&self, before: i64) -> usize {
        let old: Vec<Deleted> = self.deleted().into_iter().filter(|d| d.deleted < before).collect();
        let mut n = 0;
        for d in old {
            let done = || -> rusqlite::Result<()> {
                let tx = self.db.unchecked_transaction()?;
                drop_key(&tx, &format!("trash-{}", d.id))?;
                tx.execute("DELETE FROM trash WHERE id = ?1", [d.id])?;
                tx.commit()
            };
            n += done().is_ok() as usize;
        }
        n
    }

    /// A device joins `account`. The account it had comes with it: its characters take free slots
    /// and its other devices follow. How many characters moved; refused, changing nothing, if they
    /// don't all fit.
    pub fn link(&self, device: &str, account: &str, busy: &[String]) -> Result<usize, String> {
        let old = self.device_account(device).map_err(|e| e.to_string())?;
        if old == account {
            return Err("Already linked to that account".into());
        }
        let moving: Vec<String> = (1..=SLOTS).map(|n| slot_key(&old, n)).filter(|k| self.kept(k)).collect();
        let free = self.free_slots(account, busy);
        if moving.len() > free.len() {
            return Err("Not enough free slots there".into());
        }
        let done = || -> rusqlite::Result<()> {
            let tx = self.db.unchecked_transaction()?;
            for (from, &slot) in moving.iter().zip(&free) {
                move_key(&tx, from, &slot_key(account, slot))?;
            }
            tx.execute("UPDATE devices SET account = ?2 WHERE account = ?1", [old.as_str(), account])?;
            tx.execute("UPDATE trash SET account = ?2 WHERE account = ?1", [old.as_str(), account])?;
            tx.commit()
        };
        done().map_err(|e| e.to_string())?;
        Ok(moving.len())
    }

    /// Characters for the console: the latest saved, or those whose name or account starts so.
    pub fn find_characters(&self, text: &str, most: usize) -> Vec<Summary> {
        let like = |s: &str| format!("{}%", s.replace('\\', "\\\\").replace('%', "\\%").replace('_', "\\_"));
        let (id, slot) = match text.split_once('/') {
            Some((a, n)) => (a, n.parse::<u8>().ok()),
            None => (text, None),
        };
        let sql = "SELECT p.key FROM parts p LEFT JOIN names n ON n.key = p.key
                   WHERE p.part = 'save' AND p.value != '' AND p.key NOT LIKE 'trash-%'
                     AND (?1 = '%' OR n.lower LIKE ?1 ESCAPE '\\' OR p.key LIKE ?2 ESCAPE '\\')
                   ORDER BY (n.lower IS ?3) DESC, p.updated DESC LIMIT ?4";
        let Ok(mut st) = self.db.prepare(sql) else { return Vec::new() };
        let lower = text.to_lowercase();
        let keys: Vec<String> = st.query_map(params![like(&lower), like(&id.to_lowercase()), lower, most as i64], |r| r.get(0)).map(|r| r.flatten().collect()).unwrap_or_default();
        keys.iter().filter(|k| slot.is_none_or(|n| split_key(k).1 == n)).filter_map(|k| self.summary(k)).collect()
    }

    /// The name a character goes by here (`Kite#2`), once it has been online.
    pub fn name_of(&self, key: &str) -> Option<String> {
        self.db.query_row("SELECT name FROM names WHERE key = ?1", [key], |r| r.get(0)).ok()
    }

    /// A character as a backup's database has it.
    pub fn from_backup(db: &Path, key: &str) -> Option<Account> {
        let db = rusqlite::Connection::open_with_flags(db, rusqlite::OpenFlags::SQLITE_OPEN_READ_ONLY).ok()?;
        Store { db, path: PathBuf::new() }.load(key).filter(|a| !a.save.is_empty())
    }
}

/// The backups with a database in them, oldest first.
pub(super) fn backups(data: &Path) -> Vec<String> {
    let mut all: Vec<String> = std::fs::read_dir(data.join("backups"))
        .map(|d| d.flatten().filter(|e| e.path().join("mmo.db").is_file()).map(|e| e.file_name().to_string_lossy().into_owned()).collect())
        .unwrap_or_default();
    all.sort();
    all
}

/// A console command's end in the log.
fn logged(done: Result<String, String>) {
    match done {
        Ok(text) => log(&text),
        Err(why) => log(&format!("console: {why}")),
    }
}

/// A code's letters: none that read as another.
const CODE_LETTERS: &[u8; 31] = b"ABCDEFGHJKMNPQRSTUVWXYZ23456789";

/// Codes that open an account for one more device, once each.
#[derive(Default)]
pub struct Codes(std::collections::HashMap<String, (String, Instant)>);

impl Codes {
    /// A new code (the account's earlier one stops working), as `ABCD-EFGH`.
    pub fn make(&mut self, account: &str, minutes: u64) -> String {
        let until = Instant::now() + Duration::from_secs(minutes * 60);
        self.0.retain(|_, (a, t)| a != account && *t > Instant::now());
        let id = random_id();
        let code: String = id.chunks(2).map(|c| CODE_LETTERS[u16::from_le_bytes([c[0], c[1]]) as usize % CODE_LETTERS.len()] as char).collect();
        self.0.insert(code.clone(), (account.to_string(), until));
        format!("{}-{}", &code[..4], &code[4..])
    }

    fn clean(typed: &str) -> String {
        typed.chars().filter(|c| c.is_ascii_alphanumeric()).map(|c| c.to_ascii_uppercase()).collect()
    }

    /// The account a typed code opens, if it's good still.
    pub fn account(&self, typed: &str) -> Option<String> {
        self.0.get(&Self::clean(typed)).filter(|(_, t)| *t > Instant::now()).map(|(a, _)| a.clone())
    }

    pub fn forget(&mut self, account: &str) {
        self.0.retain(|_, (a, _)| a != account);
    }

    pub fn spend(&mut self, typed: &str) {
        self.0.remove(&Self::clean(typed));
    }
}

/// An account's id as the log and the console show it (not whole: a device's key may be the same).
pub fn short(account: &str) -> &str {
    &account[..8.min(account.len())]
}

impl Server {
    /// Characters being played, or started, now.
    pub(super) fn busy_keys(&self) -> Vec<String> {
        self.conns.values().filter_map(|c| c.key.clone()).collect()
    }

    /// kAccount: which account the player's device opens; their game shows its characters.
    pub(super) fn account(&mut self, peer: Peer, key: &[u8]) {
        let device = hex(key);
        let Some(c) = self.conns.get(&peer) else { return };
        if c.account.is_some() {
            return;
        }
        if self.kept_out(peer, &device) {
            return;
        }
        match self.store.device_account(&device) {
            Ok(a) => {
                if self.banned(peer, &a) {
                    return;
                }
                let c = self.conns.get_mut(&peer).unwrap();
                c.account = Some(a);
                c.device = device;
                self.refresh_mute(peer);
                self.refresh_blocks(peer);
                self.send_slots(peer, "");
            }
            Err(e) => {
                log(&format!("characters: player {peer}'s account couldn't be read: {e}"));
                self.send(peer, &proto::character_reply(proto::CHAR_REFUSED, "the server can't read your account"), true);
            }
        }
    }

    pub(super) fn send_slots(&mut self, peer: Peer, note: &str) {
        let Some(account) = self.conns.get(&peer).and_then(|c| c.account.clone()) else { return };
        let m = proto::slots(&self.store.slots(&account), note, super::store::now());
        self.send(peer, &m, true);
    }

    /// kSlotDo: a choice on the character screen. (Its notes: at most 31 characters, the menu's
    /// width.)
    pub(super) fn slot_do(&mut self, peer: Peer, op: u8, slot: u8, text: &str) {
        let Some(c) = self.conns.get(&peer) else { return };
        let Some(account) = c.account.clone() else { return };
        let (device, tries, who) = (c.device.clone(), c.code_tries, c.name.clone());
        if op == proto::SLOT_LIST {
            return self.send_slots(peer, "");
        }
        if c.key.is_some() {
            // (their game joins again to change character)
            return;
        }
        match op {
            proto::SLOT_PICK if (1..=SLOTS).contains(&slot) => {
                let key = slot_key(&account, slot);
                let there: Vec<Peer> = self.conns.iter().filter(|(&p, o)| p != peer && o.key.as_ref() == Some(&key)).map(|(&p, _)| p).collect();
                if there.is_empty() {
                    self.held_picks.retain(|h| h.1 != peer);
                    self.character(peer, &key);
                    return;
                }
                // the same character on another device (or a link that's dead but not timed out):
                // that one leaves, what it had is kept, and then this one gets it
                // (told why first: kick_peer ends it a second later)
                for p in there {
                    if !self.being_kicked(p) {
                        log(&format!("characters: {who} takes over the character player {p} plays"));
                        self.kick_peer(p, "this character logged in elsewhere");
                    }
                }
                if !self.held_picks.iter().any(|h| h.1 == peer) {
                    self.held_picks.push((self.frame as u64 + 10, peer, slot));
                }
            }
            proto::SLOT_DELETE if (1..=SLOTS).contains(&slot) => {
                let key = slot_key(&account, slot);
                let note = match self.store.summary(&key) {
                    None => "no character there".to_string(),
                    Some(s) if !confirms(&s.name, text) => "That isn't the character's name".into(),
                    Some(_) if self.busy_keys().contains(&key) => "It's being played elsewhere".into(),
                    Some(s) => match self.store.trash(&key, &s.name) {
                        Ok(id) => {
                            log(&format!("characters: {who} deleted {} (account {}, slot {slot}): restore {id} brings it back for {TRASH_DAYS} days", s.name, short(&account)));
                            format!("Deleted {}", s.name)
                        }
                        Err(e) => {
                            log(&format!("characters: couldn't delete: {e}"));
                            "The server couldn't delete it".into()
                        }
                    },
                };
                self.send_slots(peer, &note);
            }
            proto::SLOT_CODE => {
                let code = self.codes.make(&account, CODE_MINUTES);
                log(&format!("characters: {who} asked for a code to link a device to account {}", short(&account)));
                self.send(peer, &proto::link_code(CODE_MINUTES as u8, &code), true);
            }
            proto::SLOT_LINK => {
                let note = if tries >= CODE_TRIES {
                    "Too many tries: join again".to_string()
                } else {
                    match self.codes.account(text) {
                        None => {
                            self.conns.get_mut(&peer).unwrap().code_tries += 1;
                            "Wrong code, or it ran out".into()
                        }
                        Some(to) => self.link_device(peer, &device, &account, &to, text),
                    }
                };
                self.send_slots(peer, &note);
            }
            _ => {}
        }
    }

    fn link_device(&mut self, peer: Peer, device: &str, old: &str, to: &str, code: &str) -> String {
        let busy = self.busy_keys();
        if busy.iter().any(|k| split_key(k).0 == old) && old != to {
            return "One of yours is being played".into();
        }
        match self.store.link(device, to, &busy) {
            Err(why) => why,
            Ok(moved) => {
                self.codes.spend(code);
                self.codes.forget(old); // (that account is no more)
                self.discord_codes.forget(old);
                let link = self.store.discord_of(old);
                let role = self.store.joined(old, to);
                self.store.blocks_joined(old, to);
                self.discord_gone(link); // (that account had one already)
                if role > roles::Role::Player {
                    log(&format!("staff: account {} was {role:?}: that role ends with it", short(old)));
                }
                log(&format!("characters: player {peer}'s device joined account {} (from {}, {moved} characters with it)", short(to), short(old)));
                // others still choosing, on either account: their lists as they are now
                let others: Vec<Peer> = self.conns.iter().filter(|(&p, c)| p != peer && c.key.is_none() && c.account.as_deref().is_some_and(|a| a == old || a == to)).map(|(&p, _)| p).collect();
                for p in others.into_iter().chain([peer]) {
                    self.conns.get_mut(&p).unwrap().account = Some(to.to_string());
                    self.refresh_mute(p);
                    self.refresh_role(p);
                    if p != peer {
                        self.send_slots(p, "Another device was linked");
                    }
                }
                let all: Vec<Peer> = self.conns.keys().copied().collect(); // (whoever blocked the old one)
                for p in all {
                    self.refresh_blocks(p);
                }
                "Linked: your characters".into()
            }
        }
    }

    /// Choices waiting for the same character to leave another device.
    pub(super) fn held_picks_due(&mut self) {
        let now = self.frame as u64;
        let due: Vec<(u64, Peer, u8)> = self.held_picks.iter().filter(|h| h.0 <= now).copied().collect();
        self.held_picks.retain(|h| h.0 > now);
        for (_, p, slot) in due {
            self.slot_do(p, proto::SLOT_PICK, slot, "");
        }
    }

    // -- the console's --

    fn describe(&self, s: &Summary) -> String {
        let account = split_key(&s.key).0;
        let on = self.conns.values().any(|c| c.key.as_deref() == Some(&s.key));
        let name = self.store.name_of(&s.key).unwrap_or_else(|| s.name.clone());
        format!(
            "{}/{}: {name}, level {} {}, volume {}, last saved {}, {} device(s){}",
            short(account),
            s.slot,
            s.level,
            s.class(),
            s.volume,
            admin::utc_stamp(s.updated.max(0) as u64),
            self.store.devices(account),
            if on { ", playing now" } else { "" }
        )
    }

    /// The one character a name or ACCOUNT/SLOT means; else why not, logged.
    fn one_character(&self, text: &str) -> Option<Summary> {
        let found = self.store.find_characters(text, 20);
        let exact: Vec<&Summary> = found.iter().filter(|s| self.store.name_of(&s.key).is_some_and(|n| n.eq_ignore_ascii_case(text))).collect();
        if let [one] = exact[..] {
            return Some(one.clone());
        }
        match &found[..] {
            [one] => return Some(one.clone()),
            [] => log(&format!("console: no character {text} (characters)")),
            many => {
                log(&format!("console: {text} could be any of {}: use ACCOUNT/SLOT", many.len()));
                for s in many {
                    log(&self.describe(s));
                }
            }
        }
        None
    }

    /// Refuses a character someone is playing.
    fn idle(&self, s: &Summary) -> Result<(), String> {
        if self.busy_keys().contains(&s.key) { Err(format!("{} is being played: kick them first", s.name)) } else { Ok(()) }
    }

    pub(super) fn delete_character(&mut self, s: &Summary) -> Result<String, String> {
        self.idle(s)?;
        let id = self.store.trash(&s.key, &s.name).map_err(|e| format!("couldn't delete it: {e}"))?;
        Ok(format!("deleted {} ({}/{}): restore {id} brings it back for {TRASH_DAYS} days", s.name, short(split_key(&s.key).0), s.slot))
    }

    pub(super) fn restore_character(&mut self, id: i64) -> Result<String, String> {
        let (d, slot) = self.store.restore(id, &self.busy_keys())?;
        Ok(format!("restored {} to {}/{slot}", d.name, short(&d.account)))
    }

    /// No device opens the account any more, nor a code made before; those on it are sent away.
    pub(super) fn forget_account(&mut self, account: &str) -> Result<String, String> {
        let n = self.store.forget_devices(account).map_err(|e| e.to_string())?;
        self.codes.forget(account);
        for p in self.peers_of(account) {
            self.kick_peer(p, "this device no longer opens its account");
        }
        Ok(format!("account {}: {n} device(s) forgotten", short(account)))
    }

    pub(super) fn rename_character(&mut self, s: &Summary, to: &str) -> Result<String, String> {
        self.idle(s)?;
        self.store.rename(&s.key, to)?;
        Ok(format!("{} ({}/{}) is {to} now", s.name, short(split_key(&s.key).0), s.slot))
    }

    /// Deletes an account nobody is on from, for good.
    pub(super) fn delete_account(&mut self, account: &str) -> Result<String, String> {
        if !self.peers_of(account).is_empty() {
            return Err(format!("someone is on from account {}: kick them first", short(account)));
        }
        let banned = self.store.ban(account).is_some();
        let link = self.store.discord_of(account);
        let n = self.store.delete_account(account).map_err(|e| format!("couldn't delete it: {e}"))?;
        self.codes.forget(account);
        self.discord_codes.forget(account);
        self.discord_gone(link);
        let kept = if banned { "; its ban and devices stay, so its player can't come back as someone new" } else { "" };
        Ok(format!("account {} deleted for good, with {n} character(s){kept}", short(account)))
    }

    /// A code that opens the account on one more device, for a day.
    pub(super) fn admin_code(&mut self, account: &str) -> String {
        self.codes.make(account, ADMIN_CODE_MINUTES)
    }

    /// The console's character commands; false when `cmd` isn't one.
    pub(super) fn character_command(&mut self, cmd: &str, rest: &str) -> bool {
        match cmd {
            "characters" => {
                let list = self.store.find_characters(rest, 50);
                for s in &list {
                    log(&self.describe(s));
                }
                log(&format!("characters: {}{}", list.len(), if list.len() == 50 { " (the latest; characters NAME for others)" } else { "" }));
            }
            "deleted" => {
                let list = self.store.deleted();
                for d in &list {
                    log(&format!("restore {}: {}, from {}/{}, deleted {}", d.id, d.name, short(&d.account), d.slot, admin::utc_stamp(d.deleted.max(0) as u64)));
                }
                log(&format!("deleted: {} (each kept {TRASH_DAYS} days)", list.len()));
            }
            "delete" if !rest.is_empty() => {
                if let Some(s) = self.one_character(rest) {
                    logged(self.delete_character(&s));
                }
            }
            "restore" if !rest.is_empty() => logged(rest.parse::<i64>().map_err(|_| "restore NUMBER (deleted lists them)".to_string()).and_then(|id| self.restore_character(id))),
            "rollback" if !rest.is_empty() => self.roll_back(rest),
            "code" if !rest.is_empty() => {
                if let Some(s) = self.one_character(rest) {
                    let account = split_key(&s.key).0.to_string();
                    let code = self.admin_code(&account);
                    // (the log may be public: whoever reads the code there plays the account's characters)
                    let path = self.args.data.join(CODE_FILE);
                    logged(panel::write_secret(&path, &format!("{} ({}): {code}\n", s.name, short(&account))).map(|_| {
                        format!("a code that opens account {} ({}) on one more device, for a day or until the server stops, is in {}: give it only to its player", short(&account), s.name, path.display())
                    }));
                }
            }
            "forget" if !rest.is_empty() => {
                if let Some(s) = self.one_character(rest) {
                    let account = split_key(&s.key).0.to_string();
                    logged(self.forget_account(&account).map(|done| format!("{done}; code {}/{} lets its player back in", short(&account), s.slot)));
                }
            }
            "rename" if rest.contains(' ') => {
                let (who, to) = rest.split_once(' ').unwrap_or((rest, ""));
                if let Some(s) = self.one_character(who) {
                    logged(self.rename_character(&s, to.trim()));
                }
            }
            "delete-account" if !rest.is_empty() => {
                if let Some(s) = self.one_character(rest) {
                    logged(self.delete_account(split_key(&s.key).0));
                }
            }
            "delete" | "delete-account" | "rename" | "restore" | "rollback" | "code" | "forget" => log(&format!("console: {cmd} what? (help)")),
            _ => return false,
        }
        true
    }

    /// `rollback CHARACTER [BACKUP]`: the character as a backup has it (the newest without one);
    /// as it was now goes to the deleted ones.
    fn roll_back(&mut self, rest: &str) {
        let all = backups(&self.args.data);
        let (who, stamp) = match rest.rsplit_once(' ') {
            Some((w, s)) if all.iter().any(|b| b == s) => (w.trim(), Some(s.to_string())),
            _ => (rest, all.last().cloned()),
        };
        let Some(stamp) = stamp else { return log("console: no backups (backup)") };
        let Some(s) = self.one_character(who) else { return };
        logged(self.roll_back_to(&s, &stamp));
    }

    /// A character as the backup `stamp` has it.
    pub(super) fn roll_back_to(&mut self, s: &Summary, stamp: &str) -> Result<String, String> {
        self.idle(s)?;
        let all = backups(&self.args.data);
        let old = all.iter().any(|b| b == stamp).then(|| Store::from_backup(&self.args.data.join("backups").join(stamp).join("mmo.db"), &s.key)).flatten();
        let old = old.ok_or_else(|| format!("backup {stamp} doesn't have {} (backups: {})", s.name, all.join(", ")))?;
        let id = self.store.roll_back(s, &old).map_err(|e| format!("couldn't roll back: {e}"))?;
        Ok(format!("{} is as backup {stamp} has it; as it was before: deleted character {id}", s.name))
    }
}

impl Store {
    /// The character's parts replaced by `old`'s; a copy of what it was is put with the deleted.
    fn roll_back(&self, s: &Summary, old: &Account) -> std::io::Result<i64> {
        let (account, slot) = split_key(&s.key);
        let tx = self.db.unchecked_transaction().map_err(err)?;
        tx.execute("INSERT INTO trash (account, slot, name, deleted) VALUES (?1, ?2, ?3, ?4)", params![account, slot, s.name, now()]).map_err(err)?;
        let id = tx.last_insert_rowid();
        tx.execute("INSERT INTO parts SELECT 'trash-' || ?2, part, value, updated FROM parts WHERE key = ?1", params![s.key, id]).map_err(err)?;
        tx.execute("INSERT INTO script_data SELECT 'account_trash-' || ?2, value, updated FROM script_data WHERE id = 'account_' || ?1", params![s.key, id]).map_err(err)?;
        for (part, v) in Store::part_values(old)? {
            tx.execute("INSERT OR REPLACE INTO parts VALUES (?1, ?2, ?3, ?4)", params![s.key, part, v, now()]).map_err(err)?;
        }
        tx.commit().map_err(err)?;
        Ok(id)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn store(tag: &str) -> (PathBuf, Store) {
        let dir = std::env::temp_dir().join(format!("imoq_accounts_{tag}_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let s = Store::open(&dir).unwrap();
        (dir, s)
    }

    fn put(s: &Store, key: &str, name: &str) {
        s.save(&Account { key: key.into(), save: hex(&saves::valid_save(name)), ..Default::default() }).unwrap();
        s.player_id(key).unwrap();
        s.claim_name(key, name).unwrap();
    }

    #[test]
    fn slots_are_separate_and_the_first_is_the_account_of_before() {
        assert_eq!(slot_key("ab", 1), "ab");
        assert_eq!(slot_key("ab", 8), "ab-8");
        assert_eq!((split_key("ab"), split_key("ab-8"), split_key("ab-9"), split_key("ab-1")), (("ab", 1), ("ab", 8), ("ab-9", 1), ("ab-1", 1)));
        let (dir, s) = store("slots");
        let a = "0a".repeat(16);
        put(&s, &a, "Kite");
        put(&s, &slot_key(&a, 3), "Orca");
        let l = s.slots(&a);
        assert_eq!(l.len(), 8);
        assert_eq!(l.iter().map(|c| c.as_ref().map(|c| c.name.as_str())).collect::<Vec<_>>(), [Some("Kite"), None, Some("Orca"), None, None, None, None, None]);
        assert_ne!(s.player_id(&a), s.player_id(&slot_key(&a, 3)), "each its own player");
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn a_deleted_character_comes_back_whole() {
        let (dir, s) = store("trash");
        use imoq_script::DataStore;
        let mut sd = s.script_data().unwrap();
        let k = slot_key("acc", 2);
        put(&s, &k, "Kite");
        let was = s.load(&k).unwrap().save;
        let id = s.player_id(&k).unwrap();
        s.add_mail(&k, &[17, 1], 9).unwrap();
        sd.write(&format!("account_{k}"), b"{\"n\":1}").unwrap();
        let t = s.trash(&k, "Kite").unwrap();
        assert!(s.load(&k).is_none() && s.take_mail(&k).is_empty() && sd.read(&format!("account_{k}")).is_none());
        assert_eq!(s.accounts(), 0);
        // the name is free, and a new character there is someone else
        assert_eq!(s.claim_name("other", "Kite").as_deref(), Some("Kite"));
        put(&s, &k, "Elk");
        assert_ne!(s.player_id(&k), Some(id));
        // its slot is taken: the first free one
        assert_eq!(s.restore(t, &["acc".to_string()]).unwrap().1, 3, "(slot 1 is being started in)");
        let back = slot_key("acc", 3);
        assert_eq!(s.load(&back).unwrap().save, was);
        assert_eq!((s.player_id(&back), s.take_mail(&back)), (Some(id), vec![vec![17, 1]]));
        assert_eq!(sd.read(&format!("account_{back}")), Some(b"{\"n\":1}".to_vec()));
        assert!(s.restore(t, &[]).is_err(), "once");
        // past its days it's gone
        let t = s.trash(&back, "Kite").unwrap();
        assert_eq!(s.purge_trash(now() - 10), 0);
        assert_eq!(s.purge_trash(now() + 10), 1);
        assert!(s.restore(t, &[]).is_err() && s.load(&format!("trash-{t}")).is_none());
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn a_character_takes_another_name() {
        let (dir, s) = store("rename");
        put(&s, "a", "Kite");
        put(&s, "b", "Kite");
        assert_eq!(s.name_of("b").as_deref(), Some("Kite#2"));
        for bad in ["", "kite", " Mia", "Mia%", "Mi#a", "M\u{e9}a", "A name too long"] {
            assert!(s.rename("b", bad).is_err(), "{bad:?}");
        }
        s.rename("b", "Mia & Elk").unwrap();
        assert_eq!((s.summary("b").unwrap().name.as_str(), s.name_of("b").as_deref()), ("Mia & Elk", Some("Mia & Elk")));
        // nothing else in the save changed, and the kept one is who the next upload must be
        let (file, want) = (unhex(&s.load("b").unwrap().save).unwrap(), saves::valid_save("Mia & Elk"));
        assert!(file == want && saves::check(&Default::default(), &want, Some(&file)).is_ok() && saves::check(&Default::default(), &saves::valid_save("Kite"), Some(&file)).is_err());
        // its own name in other letters; a name left is free
        s.rename("b", "MIA & elk").unwrap();
        assert_eq!(s.name_of("b").as_deref(), Some("MIA & elk"));
        s.rename("a", "Mia").unwrap();
        s.rename("b", "Kite").unwrap();
        assert_eq!(s.name_of("b").as_deref(), Some("Kite"));
        // a numbered one by its own name, once the other is gone: the number goes, for good
        put(&s, "c", "Kite");
        assert!(s.name_of("c").as_deref() == Some("Kite#2") && s.rename("c", "Kite").is_err());
        s.trash("b", "Kite").unwrap();
        s.rename("c", "Kite").unwrap();
        s.claim_own_name("c");
        assert_eq!(s.name_of("c").as_deref(), Some("Kite"));
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn devices_share_an_account() {
        let (dir, s) = store("devices");
        let (pc, web) = ("a1".repeat(16), "b2".repeat(16));
        assert_eq!(s.device_account(&pc).unwrap(), pc);
        assert_eq!(s.device_account(&web).unwrap(), web);
        put(&s, &pc, "Kite");
        put(&s, &web, "Orca");
        assert!(s.link(&web, &web, &[]).is_err());
        assert_eq!(s.link(&web, &pc, &[]), Ok(1));
        assert_eq!(s.device_account(&web).unwrap(), pc);
        assert_eq!(s.slots(&pc).iter().flatten().map(|c| c.name.clone()).collect::<Vec<_>>(), ["Kite", "Orca"]);
        assert_eq!(s.devices(&pc), 2);
        // too many to fit: nothing changes
        for n in 3..=8 {
            put(&s, &slot_key(&pc, n), "X");
        }
        let third = "c3".repeat(16);
        s.device_account(&third).unwrap();
        put(&s, &third, "Elk");
        assert!(s.link(&third, &pc, &[]).is_err());
        assert_eq!(s.device_account(&third).unwrap(), third);
        assert!(s.load(&third).is_some());
        // forgotten: the first device's key, the account's own id, doesn't open it again
        assert_eq!(s.forget_devices(&pc).unwrap(), 2);
        let fresh = s.device_account(&pc).unwrap();
        assert_ne!(fresh, pc);
        assert!(s.slots(&fresh).iter().all(|c| c.is_none()));
        assert_eq!(s.link(&pc, &pc, &[]), Ok(0), "a code lets it back in");
        assert_eq!(s.device_account(&pc).unwrap(), pc);
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn codes_work_once_and_the_name_confirms() {
        let mut c = Codes::default();
        let old = c.make("acc", 10);
        let code = c.make("acc", 10);
        assert_eq!(code.len(), 9);
        assert_eq!(c.account(&old), None, "the newest only");
        assert_eq!(c.account(&code.to_lowercase().replace('-', " ")).as_deref(), Some("acc"));
        c.spend(&code);
        assert_eq!(c.account(&code), None);
        let late = c.make("acc", 0);
        assert_eq!(c.account(&late), None);
        assert!(confirms("Kite", " kite ") && !confirms("Kite", "Kit") && !confirms("Kite", "DELETE"));
        assert!(confirms("\u{30ab}", "delete") && !confirms("\u{30ab}", ""));
    }

    #[test]
    fn a_rollback_keeps_what_was() {
        let (dir, s) = store("rollback");
        put(&s, "acc", "Kite");
        let old = s.load("acc").unwrap();
        Store::copy_to(&dir.join("mmo.db"), &dir.join("b.db")).unwrap();
        let mut newer = old.clone();
        newer.story = "00".into();
        s.save(&newer).unwrap();
        let from = Store::from_backup(&dir.join("b.db"), "acc").unwrap();
        let id = s.roll_back(&s.summary("acc").unwrap(), &from).unwrap();
        assert_eq!(s.load("acc"), Some(old));
        let (_, slot) = s.restore(id, &[]).unwrap();
        assert_eq!((slot, s.load("acc-2").unwrap().story.as_str()), (2, "00"));
        assert!(Store::from_backup(&dir.join("b.db"), "nobody").is_none());
        let _ = std::fs::remove_dir_all(dir);
    }
}
