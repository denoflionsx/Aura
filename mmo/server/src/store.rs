//! What the server keeps (docs/mmo-server.md): accounts and the board, in one SQLite database
//! (milestone 9: `<data>/mmo.db`, WAL). An account's parts (its characters, the save, the Zeit
//! Statue's times, the story) are their own rows, each written only when it changes; the board's
//! posts are rows too; and the scripts' player data (7h), a row per id. The JSON files of before
//! (`accounts/*.json`, `bbs.txt`, `players/*.json`) are taken in once and left where they were.

use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};

/// What the server keeps of a character between sessions.
#[derive(Clone, Debug, Default, Serialize, Deserialize, PartialEq)]
pub struct Character {
    pub name: String,
    pub level: i32,
    pub exp: i32,
    pub hp: i32,
    pub max_hp: i32,
    pub sp: i32,
    pub max_sp: i32,
    pub job: i32,
    /// The record's own stats, as the game's `elm` (8 battle abilities, 6 attributes, 2 tolerances).
    pub elm: Vec<i32>,
    /// head, body, arm, leg, weapon (table indices).
    pub gear: [i32; 5],
    pub gold: i32,
    /// Where it last was: the town (towns 0-4 are the game servers' Mac Anu, Dun Loamo...).
    pub town: i32,
}

#[derive(Clone, Debug, Default, Serialize, Deserialize, PartialEq)]
pub struct Account {
    pub key: String,
    #[serde(default)]
    pub characters: Vec<Character>,
    /// The character as the game's save file (kCharacterUp), hex: the server keeps it whole until
    /// milestone 4 moves the character's numbers into `characters`.
    #[serde(default)]
    pub save: String,
    /// The Zeit Statue's best times as this server keeps them for the account (milestone 6f),
    /// once it has used one here: the game's save keeps its own, which the server doesn't trust.
    #[serde(default)]
    pub time_ranks: Option<TimeRanks>,
    /// The character's story as this server keeps it (milestone 7b): the story of its first save
    /// here, as net_story.cpp's capture ("STB1"), hex. Later saves don't change it: from 7c the
    /// server runs the story itself, and from 7d writes it into the save it hands back.
    #[serde(default)]
    pub story: String,
    /// The Springs of Myst the character has used, as the server keeps them: `[zone, game server]`,
    /// the newest last, at most `SPRINGS_KEPT` (the game's `fountainRecord`, sdmng.cpp: the 101st
    /// takes the oldest's place, and that spring is back). The game's save keeps its own.
    #[serde(default)]
    pub springs: Vec<[i32; 2]>,
    /// The story holds what the player's own game changes in it (`Story::take_players`), from each
    /// save. Until 2026-12-20 the server left that out (cores and Ryu Books were lost at the next
    /// join): an account without this gets it once from the save it keeps.
    #[serde(default)]
    pub own_taken: bool,
}

/// How many used springs a character's record holds (`fountainRecord[100]`).
pub const SPRINGS_KEPT: usize = 100;

/// A used spring added to a character's record (`SetFountain`): kept once, the oldest dropped
/// past `SPRINGS_KEPT`. Whether it was new.
pub fn add_spring(springs: &mut Vec<[i32; 2]>, spring: [i32; 2]) -> bool {
    if springs.contains(&spring) {
        return false;
    }
    springs.push(spring);
    if springs.len() > SPRINGS_KEPT {
        springs.remove(0);
    }
    true
}

/// The Zeit Statue's five best times (`timeIdolRankStr`) and the player's own place in them
/// (`timeIdolRank`, -1 none), as the game's save keeps them (sdmng.cpp).
#[derive(Clone, Debug, Default, Serialize, Deserialize, PartialEq)]
pub struct TimeRanks {
    pub own: i32,
    /// Name and time in frames (whole seconds, as the save's "HH:MM:SS"), fastest first.
    pub entries: Vec<(String, u32)>,
}

/// `TimeIdolMenu`'s prizes, one per place gained (`timeIdolItem`, menu.cpp).
pub const TIME_PRIZES: [i32; 5] = [0x0000_0040, 0x0009_0042, 0x0008_0041, 0x0007_0042, 0x0006_0043];
/// Its prize for a time in the list but no better place (0xB0036), and for one off it (0xB0038).
pub const TIME_HELD: i32 = 0xB_0036;
pub const TIME_OFF: i32 = 0xB_0038;

impl TimeRanks {
    /// A new player's: the game's starting list.
    pub fn new(defaults: &[(String, u32)]) -> TimeRanks {
        TimeRanks { own: -1, entries: defaults.to_vec() }
    }

    /// `CheckTimeIdolRankIn`: the first place whose time is slower than `t`, or -1.
    pub fn rank_in(&self, t: u32) -> i32 {
        self.entries.iter().position(|e| e.1 > t).map_or(-1, |i| i as i32)
    }

    /// `SetTimeIdolRank`: the player takes place `r` with time `t`; the places between it and
    /// their old one move down.
    pub fn set(&mut self, r: i32, name: &str, t: u32) {
        let n = self.entries.len() as i32;
        if r < 0 || r > 4 || r >= n {
            return;
        }
        if r != self.own {
            let ro = if self.own < 0 { 4.min(n - 1) } else { self.own };
            self.own = r;
            for i in (r + 1..=ro).rev() {
                self.entries[i as usize] = self.entries[i as usize - 1].clone();
            }
        }
        self.entries[r as usize] = (name.to_string(), t / 60 * 60);
    }

    /// `TimeIdolMenu`: the prizes for a time of `t` frames, the list updated as the game does.
    pub fn judge(&mut self, name: &str, t: u32) -> Vec<i32> {
        let ro = if self.own < 0 { 5 } else { self.own };
        let r = self.rank_in(t);
        if r < 0 {
            return vec![TIME_OFF];
        }
        if r < ro {
            let prizes = (r..ro).filter_map(|i| TIME_PRIZES.get(i as usize).copied()).collect();
            self.set(r, name, t);
            return prizes;
        }
        if r == ro {
            self.set(r, name, t);
        }
        vec![TIME_HELD]
    }
}

pub struct Store {
    pub(super) db: rusqlite::Connection,
    pub(super) path: PathBuf,
}

/// The scripts' player data (`imoq_script::DataStore`): a row per id, written when it changes.
pub struct ScriptData {
    db: rusqlite::Connection,
}

impl imoq_script::DataStore for ScriptData {
    fn read(&mut self, id: &str) -> Option<Vec<u8>> {
        self.db.query_row("SELECT value FROM script_data WHERE id = ?1", [id], |r| r.get(0)).ok()
    }

    fn write(&mut self, id: &str, text: &[u8]) -> Result<(), String> {
        self.db
            .execute(
                "INSERT INTO script_data (id, value, updated) VALUES (?1, ?2, ?3)
                 ON CONFLICT (id) DO UPDATE SET value = excluded.value, updated = excluded.updated
                 WHERE script_data.value IS NOT excluded.value",
                rusqlite::params![id, text, now()],
            )
            .map(|_| ())
            .map_err(|e| e.to_string())
    }
}

/// An account key: letters, digits, '-' and '_' only, 1-64 of them (as when keys were file names).
pub(super) fn valid_key(key: &str) -> bool {
    !key.is_empty() && key.len() <= 64 && key.chars().all(|c| c.is_ascii_alphanumeric() || c == '-' || c == '_')
}

pub(super) fn err(e: rusqlite::Error) -> std::io::Error {
    std::io::Error::other(e.to_string())
}

const SCHEMA: &str = "
    CREATE TABLE IF NOT EXISTS parts (
        key TEXT NOT NULL,
        part TEXT NOT NULL,
        value TEXT NOT NULL,
        updated INTEGER NOT NULL,
        PRIMARY KEY (key, part)
    ) WITHOUT ROWID;
    CREATE TABLE IF NOT EXISTS bbs (seq INTEGER PRIMARY KEY AUTOINCREMENT, id TEXT NOT NULL UNIQUE, msg BLOB NOT NULL);
    CREATE TABLE IF NOT EXISTS meta (k TEXT PRIMARY KEY, v TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS script_data (id TEXT PRIMARY KEY, value BLOB NOT NULL, updated INTEGER NOT NULL) WITHOUT ROWID;
    CREATE TABLE IF NOT EXISTS players (id INTEGER PRIMARY KEY AUTOINCREMENT, key TEXT NOT NULL UNIQUE);
    CREATE TABLE IF NOT EXISTS mail (seq INTEGER PRIMARY KEY AUTOINCREMENT, key TEXT NOT NULL, msg BLOB NOT NULL);
    CREATE TABLE IF NOT EXISTS names (lower TEXT PRIMARY KEY, key TEXT NOT NULL UNIQUE, name TEXT NOT NULL) WITHOUT ROWID;
";

pub(super) fn now() -> i64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs() as i64)
}

impl Store {
    /// The data folder's database, made (and the JSON files of before taken in) when new.
    pub fn open(data: &Path) -> std::io::Result<Store> {
        std::fs::create_dir_all(data)?;
        let path = data.join("mmo.db");
        let fresh = !path.exists();
        let db = rusqlite::Connection::open(&path).map_err(err)?;
        db.busy_timeout(std::time::Duration::from_secs(5)).map_err(err)?;
        db.execute_batch("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;").map_err(err)?;
        db.execute_batch(SCHEMA).map_err(err)?;
        db.execute_batch(super::accounts::SCHEMA).map_err(err)?;
        db.execute_batch(super::roles::SCHEMA).map_err(err)?;
        db.execute_batch(super::logins::SCHEMA).map_err(err)?;
        db.execute_batch(super::links::SCHEMA).map_err(err)?;
        db.execute_batch(super::safety::SCHEMA).map_err(err)?;
        db.execute_batch(super::gifts::SCHEMA).map_err(err)?;
        db.execute("INSERT OR IGNORE INTO meta VALUES ('schema', '1')", []).map_err(err)?;
        let s = Store { db, path };
        if fresh {
            s.take_in(data)?;
        }
        // (the scripts' data came into the database later than the accounts: its own once)
        if s.db.execute("INSERT OR IGNORE INTO meta VALUES ('took_in_players', '1')", []).map_err(err)? == 1 {
            s.take_in_players(data)?;
        }
        s.take_in_devices()?;
        Ok(s)
    }

    /// The scripts' player data files of before (`players/<id>.json`).
    fn take_in_players(&self, data: &Path) -> std::io::Result<()> {
        let Ok(rd) = std::fs::read_dir(data.join("players")) else { return Ok(()) };
        let mut sd = self.script_data()?;
        let mut n = 0;
        for e in rd.flatten() {
            let p = e.path();
            let Some(id) = p.file_name().and_then(|f| f.to_str()).and_then(|f| f.strip_suffix(".json")) else { continue };
            if let Ok(text) = std::fs::read(&p) {
                if imoq_script::DataStore::write(&mut sd, id, &text).is_ok() {
                    n += 1;
                }
            }
        }
        if n > 0 {
            super::log(&format!("store: took in {n} players' script data from the files of before (left where they were)"));
        }
        Ok(())
    }

    /// The scripts' player data in the database: a connection of its own (the script host holds
    /// it).
    pub fn script_data(&self) -> std::io::Result<ScriptData> {
        let db = rusqlite::Connection::open(&self.path).map_err(err)?;
        db.busy_timeout(std::time::Duration::from_secs(5)).map_err(err)?;
        db.execute_batch("PRAGMA synchronous=NORMAL;").map_err(err)?;
        Ok(ScriptData { db })
    }

    /// The files of before: `accounts/*.json` and `bbs.txt` (its lines the posts, hex).
    fn take_in(&self, data: &Path) -> std::io::Result<()> {
        let mut accounts = 0;
        if let Ok(rd) = std::fs::read_dir(data.join("accounts")) {
            for e in rd.flatten() {
                let p = e.path();
                if p.extension().is_some_and(|x| x == "json") {
                    if let Some(a) = std::fs::read_to_string(&p).ok().and_then(|t| serde_json::from_str::<Account>(&t).ok()) {
                        if valid_key(&a.key) {
                            self.save(&a)?;
                            accounts += 1;
                        }
                    }
                }
            }
        }
        let mut posts = Vec::new();
        if let Ok(text) = std::fs::read_to_string(data.join("bbs.txt")) {
            for line in text.lines() {
                if let Some(m) = super::unhex(line) {
                    if let Some(id) = super::proto::bbs_id(&m) {
                        posts.push((id, m));
                    }
                }
            }
        }
        for (id, m) in &posts {
            self.add_post(id, m, usize::MAX)?;
        }
        if accounts > 0 || !posts.is_empty() {
            super::log(&format!("store: took in {accounts} accounts and {} posts from the files of before (left where they were)", posts.len()));
        }
        Ok(())
    }

    pub fn load(&self, key: &str) -> Option<Account> {
        if !valid_key(key) {
            return None;
        }
        let mut st = self.db.prepare_cached("SELECT part, value FROM parts WHERE key = ?1").ok()?;
        let rows: Vec<(String, String)> = st.query_map([key], |r| Ok((r.get(0)?, r.get(1)?))).ok()?.flatten().collect();
        if rows.is_empty() {
            return None;
        }
        let mut a = Account { key: key.to_string(), ..Default::default() };
        for (part, v) in rows {
            match part.as_str() {
                "characters" => a.characters = serde_json::from_str(&v).unwrap_or_default(),
                "save" => a.save = v,
                "time_ranks" => a.time_ranks = serde_json::from_str(&v).unwrap_or_default(),
                "story" => a.story = v,
                "springs" => a.springs = serde_json::from_str(&v).unwrap_or_default(),
                "own_taken" => a.own_taken = v == "true",
                _ => {}
            }
        }
        Some(a)
    }

    /// An account's parts as their rows' text.
    pub(super) fn part_values(account: &Account) -> std::io::Result<[(&'static str, String); 6]> {
        Ok([
            ("characters", serde_json::to_string(&account.characters)?),
            ("save", account.save.clone()),
            ("time_ranks", serde_json::to_string(&account.time_ranks)?),
            ("story", account.story.clone()),
            ("springs", serde_json::to_string(&account.springs)?),
            ("own_taken", account.own_taken.to_string()),
        ])
    }

    /// The account's parts, in one transaction: those unchanged aren't written.
    pub fn save(&self, account: &Account) -> std::io::Result<()> {
        if !valid_key(&account.key) {
            return Err(std::io::Error::new(std::io::ErrorKind::InvalidInput, "bad account key"));
        }
        let parts = Self::part_values(account)?;
        let t = now();
        let tx = self.db.unchecked_transaction().map_err(err)?;
        {
            let mut st = tx
                .prepare_cached(
                    "INSERT INTO parts (key, part, value, updated) VALUES (?1, ?2, ?3, ?4)
                     ON CONFLICT (key, part) DO UPDATE SET value = excluded.value, updated = excluded.updated
                     WHERE parts.value IS NOT excluded.value",
                )
                .map_err(err)?;
            for (part, v) in &parts {
                st.execute(rusqlite::params![account.key, part, v, t]).map_err(err)?;
            }
        }
        tx.commit().map_err(err)
    }

    /// The board's posts, oldest first.
    /// The account's lasting player id (SYS_JOIN, kTellTo, kMailTo), given the first
    /// time it's asked for; under 0x8000_0000 (a session's own stand-ins are above).
    pub fn player_id(&self, key: &str) -> Option<u32> {
        if !valid_key(key) {
            return None;
        }
        self.db.execute("INSERT OR IGNORE INTO players (key) VALUES (?1)", [key]).ok()?;
        let id: i64 = self.db.query_row("SELECT id FROM players WHERE key = ?1", [key], |r| r.get(0)).ok()?;
        u32::try_from(id).ok().filter(|&i| i < 0x8000_0000)
    }

    /// The name the account goes by here, for a character named `wanted`: the name itself if no
    /// other account has it, else `wanted#2`, `#3`, ... (the first free; cut to fit the game's 23
    /// characters). An account holds one name: claiming another frees its old one.
    pub fn claim_name(&self, key: &str, wanted: &str) -> Option<String> {
        if !valid_key(key) || wanted.is_empty() {
            return None;
        }
        for n in 1..10_000u32 {
            let name = crate::proto::tagged_name(wanted, n);
            let lower = name.to_lowercase();
            let owner: Option<String> = self.db.query_row("SELECT key FROM names WHERE lower = ?1", [&lower], |r| r.get(0)).ok();
            match owner {
                Some(k) if k == key => return Some(name),
                Some(_) => continue,
                None => {
                    self.db.execute("DELETE FROM names WHERE key = ?1", [key]).ok()?;
                    self.db.execute("INSERT INTO names (lower, key, name) VALUES (?1, ?2, ?3)", rusqlite::params![lower, key, name]).ok()?;
                    return Some(name);
                }
            }
        }
        None
    }

    /// The account a lasting player id is.
    pub fn player_key(&self, id: u32) -> Option<String> {
        self.db.query_row("SELECT key FROM players WHERE id = ?1", [id as i64], |r| r.get(0)).ok()
    }

    /// Mail kept for an account that wasn't here (at most `keep` each; the oldest go).
    pub fn add_mail(&self, key: &str, msg: &[u8], keep: usize) -> std::io::Result<()> {
        self.db.execute("INSERT INTO mail (key, msg) VALUES (?1, ?2)", rusqlite::params![key, msg]).map_err(err)?;
        self.db
            .execute(
                "DELETE FROM mail WHERE key = ?1 AND seq NOT IN (SELECT seq FROM mail WHERE key = ?1 ORDER BY seq DESC LIMIT ?2)",
                rusqlite::params![key, keep as i64],
            )
            .map_err(err)?;
        Ok(())
    }

    /// The account's kept mail, oldest first, and no longer kept.
    pub fn take_mail(&self, key: &str) -> Vec<Vec<u8>> {
        let Ok(mut st) = self.db.prepare_cached("SELECT msg FROM mail WHERE key = ?1 ORDER BY seq") else { return Vec::new() };
        let out: Vec<Vec<u8>> = st.query_map([key], |r| r.get(0)).map(|rows| rows.flatten().collect()).unwrap_or_default();
        let _ = self.db.execute("DELETE FROM mail WHERE key = ?1", [key]);
        out
    }

    pub fn posts(&self) -> Vec<(String, Vec<u8>)> {
        let Ok(mut st) = self.db.prepare("SELECT id, msg FROM bbs ORDER BY seq") else { return Vec::new() };
        st.query_map([], |r| Ok((r.get(0)?, r.get(1)?))).map(|rows| rows.flatten().collect()).unwrap_or_default()
    }

    /// A new post (one already kept is left), the oldest dropped past `keep`.
    pub fn add_post(&self, id: &str, msg: &[u8], keep: usize) -> std::io::Result<()> {
        self.db.execute("INSERT OR IGNORE INTO bbs (id, msg) VALUES (?1, ?2)", rusqlite::params![id, msg]).map_err(err)?;
        if keep < usize::MAX {
            self.db
                .execute("DELETE FROM bbs WHERE seq NOT IN (SELECT seq FROM bbs ORDER BY seq DESC LIMIT ?1)", [keep as i64])
                .map_err(err)?;
        }
        Ok(())
    }

    /// A whole copy of the database at `to`, safe while the server writes it (`VACUUM INTO`, on
    /// a connection of its own: a backup's thread).
    pub fn copy_to(path: &Path, to: &Path) -> std::io::Result<()> {
        let db = rusqlite::Connection::open_with_flags(path, rusqlite::OpenFlags::SQLITE_OPEN_READ_ONLY).map_err(err)?;
        db.busy_timeout(std::time::Duration::from_secs(5)).map_err(err)?;
        db.execute("VACUUM INTO ?1", [to.to_string_lossy()]).map_err(err)?;
        Ok(())
    }

    /// Characters kept, the deleted ones left out (the metrics).
    pub fn accounts(&self) -> usize {
        self.db.query_row("SELECT COUNT(DISTINCT key) FROM parts WHERE key NOT LIKE 'trash-%'", [], |r| r.get::<_, i64>(0)).unwrap_or(0) as usize
    }
}

#[cfg(test)]
mod tests {
    #[test]
    fn lasting_player_ids_and_kept_mail() {
        let dir = std::env::temp_dir().join(format!("imoq_mmo_store_ids_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let s = super::Store::open(&dir).unwrap();
        let a = s.player_id("aaaa").unwrap();
        let b = s.player_id("bbbb").unwrap();
        assert_ne!(a, b);
        assert_eq!(s.player_id("aaaa"), Some(a), "lasting");
        assert_eq!(s.player_key(b).as_deref(), Some("bbbb"));
        assert_eq!(s.player_id("not a key!"), None);
        for i in 0..5u8 {
            s.add_mail("bbbb", &[17, i], 3).unwrap();
        }
        assert_eq!(s.take_mail("bbbb"), vec![vec![17, 2], vec![17, 3], vec![17, 4]], "the newest 3, oldest first");
        assert!(s.take_mail("bbbb").is_empty(), "taken");
        let _ = std::fs::remove_dir_all(&dir);
    }

    use super::*;

    #[test]
    fn used_springs_are_kept_as_the_game_does() {
        let mut r = Vec::new();
        assert!(add_spring(&mut r, [7, 0]));
        assert!(!add_spring(&mut r, [7, 0]), "once");
        assert!(add_spring(&mut r, [7, 1]), "the same words on another server: another spring");
        for z in 0..SPRINGS_KEPT as i32 - 1 {
            add_spring(&mut r, [100 + z, 0]);
        }
        assert_eq!(r.len(), SPRINGS_KEPT);
        assert!(!r.contains(&[7, 0]), "the 101st takes the oldest's place");
        assert!(r.contains(&[7, 1]));
    }

    #[test]
    fn saves_and_loads() {
        let dir = std::env::temp_dir().join(format!("imoq_store_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let s = Store::open(&dir).unwrap();
        let mut a = Account { key: "abc-1".into(), characters: vec![Character { name: "Kite".into(), level: 5, ..Default::default() }], ..Default::default() };
        a.time_ranks = Some(TimeRanks { own: 2, entries: vec![("Kite".into(), 3600)] });
        a.story = "53544231".into();
        a.springs = vec![[1_002_003, 0], [-5, 1]];
        s.save(&a).unwrap();
        assert_eq!(s.load("abc-1"), Some(a.clone()));
        assert_eq!(s.load("nobody"), None);
        assert_eq!(s.load("../etc/passwd"), None);
        assert!(s.save(&Account { key: "../x".into(), ..Default::default() }).is_err());
        // only a changed part is written (its time moves; the others' stay)
        s.db.execute("UPDATE parts SET updated = 1", []).unwrap();
        a.save = "00ff".into();
        s.save(&a).unwrap();
        let changed: Vec<String> = {
            let mut st = s.db.prepare("SELECT part FROM parts WHERE updated != 1").unwrap();
            let rows: Vec<String> = st.query_map([], |r| r.get(0)).unwrap().flatten().collect();
            rows
        };
        assert_eq!(changed, vec!["save".to_string()]);
        assert_eq!(s.accounts(), 1);
        // the board: in order, a post once, the oldest dropped
        for i in 0..5 {
            s.add_post(&format!("p{i}"), &[i as u8], 3).unwrap();
        }
        s.add_post("p4", &[9], 3).unwrap();
        assert_eq!(s.posts(), vec![("p2".into(), vec![2]), ("p3".into(), vec![3]), ("p4".into(), vec![4])]);
        // a copy while it's open, which opens whole
        let copy = dir.join("copy.db");
        Store::copy_to(&dir.join("mmo.db"), &copy).unwrap();
        drop(s);
        let c = rusqlite::Connection::open(&copy).unwrap();
        assert_eq!(c.query_row("SELECT COUNT(*) FROM bbs", [], |r| r.get::<_, i64>(0)).unwrap(), 3);
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn the_files_of_before_are_taken_in() {
        let dir = std::env::temp_dir().join(format!("imoq_store_in_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(dir.join("accounts")).unwrap();
        let a = Account { key: "old-1".into(), save: "abcd".into(), story: "53544231".into(), ..Default::default() };
        std::fs::create_dir_all(dir.join("players")).unwrap();
        std::fs::write(dir.join("players/account_00ff.json"), "{\"visits\":3}").unwrap();
        std::fs::write(dir.join("accounts/old-1.json"), serde_json::to_vec(&a).unwrap()).unwrap();
        std::fs::write(dir.join("accounts/junk.json"), "not json").unwrap();
        let s = Store::open(&dir).unwrap();
        assert_eq!(s.load("old-1"), Some(a.clone()));
        assert!(dir.join("accounts/old-1.json").is_file(), "left where it was");
        // once only: a later change isn't undone by the file at the next start
        let mut b = a.clone();
        b.save = "ef".into();
        s.save(&b).unwrap();
        drop(s);
        let s = Store::open(&dir).unwrap();
        assert_eq!(s.load("old-1"), Some(b));
        // the scripts' data: taken in, kept, read back; once only too
        let mut sd = s.script_data().unwrap();
        use imoq_script::DataStore;
        assert_eq!(sd.read("account_00ff"), Some(b"{\"visits\":3}".to_vec()));
        sd.write("account_00ff", b"{\"visits\":4}").unwrap();
        assert_eq!(sd.read("nobody"), None);
        drop((sd, s));
        let s = Store::open(&dir).unwrap();
        assert_eq!(s.script_data().unwrap().read("account_00ff"), Some(b"{\"visits\":4}".to_vec()));
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn the_zeit_statue_judges_as_the_game() {
        let m = |mins: u32| mins * 3600;
        let list: Vec<(String, u32)> = ["A", "B", "C", "D", "E"].iter().enumerate().map(|(i, n)| (n.to_string(), m(2 + i as u32))).collect();
        let mut r = TimeRanks::new(&list);
        // 3:30 is under C's 4:00: place 2, a prize for each place from 2 to the end
        assert_eq!(r.judge("Kite", m(3) + 1800), vec![TIME_PRIZES[2], TIME_PRIZES[3], TIME_PRIZES[4]]);
        assert_eq!((r.own, r.entries[2].0.as_str(), r.entries[3].0.as_str(), r.entries.len()), (2, "Kite", "C", 5));
        // slower than the list: the consolation
        assert_eq!(r.judge("Kite", m(30)), vec![TIME_OFF]);
        // 2:30: from place 1 up to their old 2, one prize; the list moves down a place
        assert_eq!(r.judge("Kite", m(2) + 1800), vec![TIME_PRIZES[1]]);
        assert_eq!((r.own, r.entries[1].0.as_str(), r.entries[2].0.as_str(), r.entries[3].0.as_str()), (1, "Kite", "B", "C"));
        // their own place again (2:15, under their 2:30): the held prize, the new time kept
        assert_eq!(r.judge("Kite", m(2) + 900), vec![TIME_HELD]);
        assert_eq!(r.entries[1].1, m(2) + 900);
        // a slower time in the list below their place (2:45): the held prize, nothing kept
        assert_eq!(r.judge("Kite", m(2) + 2700), vec![TIME_HELD]);
        assert_eq!(r.entries[1].1, m(2) + 900);
    }
}
