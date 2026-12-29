//! Running the server (milestone 8a): its console's commands, a clean stop (the console's `stop`,
//! Ctrl-C, a service manager's stop), its metrics file and timed backups of its data folder.

use imoq_net::Peer;
use super::{log, Server, FRAMES_PER_SECOND};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU32, Ordering};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

/// Stop requests from the operating system (Ctrl-C, SIGTERM, a console window closed): how many.
static STOP_SIGNALS: AtomicU32 = AtomicU32::new(0);

/// How the server is run, beyond the game.
pub struct Ops {
    pub started: Instant,
    /// This minute's frames: how many, their total and longest time, and how often it fell behind.
    frames: u32,
    busy: Duration,
    longest: Duration,
    behind: u32,
    /// The last full minute's, for `status` and the metrics file.
    last: Minute,
    minute_start: Instant,
    last_metrics: Option<Instant>,
    last_purge: Option<Instant>,
    last_backup: Option<Instant>,
    /// A backup still copying (its thread).
    backing_up: Option<std::thread::JoinHandle<Result<PathBuf, String>>>,
    /// `stop`: the frame to stop at, and the warnings still to give (seconds before it).
    pub stop_at: Option<u64>,
    /// The stop is a `restart`'s: started again after.
    pub restarting: bool,
    warnings: Vec<u64>,
    /// Set once the server should leave its loop.
    pub stopping: bool,
    /// Players being sent away (`kick`): when, and why (they're told first).
    kicks: Vec<(Peer, u64, String)>,
}

#[derive(Clone, Copy, Default)]
struct Minute {
    frames: u32,
    busy_ms: f64,
    longest_ms: f64,
    behind: u32,
}

impl Ops {
    pub fn new() -> Ops {
        Ops {
            started: Instant::now(),
            frames: 0,
            busy: Duration::ZERO,
            longest: Duration::ZERO,
            behind: 0,
            last: Minute::default(),
            minute_start: Instant::now(),
            last_metrics: None,
            last_purge: None,
            last_backup: Some(Instant::now()), // (the first after a whole period)
            backing_up: None,
            stop_at: None,
            restarting: false,
            warnings: Vec::new(),
            stopping: false,
            kicks: Vec::new(),
        }
    }

    /// The last full minute's frames, or this one's before the first ends.
    fn minute(&self) -> Minute {
        if self.last.frames > 0 {
            return self.last;
        }
        Minute { frames: self.frames, busy_ms: self.busy.as_secs_f64() * 1000.0, longest_ms: self.longest.as_secs_f64() * 1000.0, behind: self.behind }
    }

    /// One frame's time (`run`), and whether it fell behind.
    pub fn frame_took(&mut self, took: Duration, behind: bool) {
        self.frames += 1;
        self.busy += took;
        self.longest = self.longest.max(took);
        self.behind += behind as u32;
        if self.minute_start.elapsed() >= Duration::from_secs(60) {
            self.last = Minute {
                frames: self.frames,
                busy_ms: self.busy.as_secs_f64() * 1000.0,
                longest_ms: self.longest.as_secs_f64() * 1000.0,
                behind: self.behind,
            };
            self.frames = 0;
            self.busy = Duration::ZERO;
            self.longest = Duration::ZERO;
            self.behind = 0;
            self.minute_start = Instant::now();
        }
    }
}

/// Ctrl-C and its kin ask the server to stop cleanly; a third forces it.
pub fn catch_stop_signals() {
    fn signalled() {
        if STOP_SIGNALS.fetch_add(1, Ordering::SeqCst) >= 2 {
            std::process::exit(130);
        }
    }
    #[cfg(unix)]
    {
        extern "C" fn on_signal(_: i32) {
            signalled();
        }
        extern "C" {
            fn signal(sig: i32, handler: extern "C" fn(i32)) -> usize;
        }
        // SIGINT, SIGTERM, SIGHUP
        for sig in [2, 15, 1] {
            unsafe { signal(sig, on_signal) };
        }
    }
    #[cfg(windows)]
    {
        extern "system" fn on_ctrl(kind: u32) -> i32 {
            signalled();
            // (closing the window, logging off, shutting down: Windows ends the process when this
            // returns, so it waits for the server's loop to save and stop, up to its 5 s)
            if kind >= 2 {
                std::thread::sleep(Duration::from_secs(4));
            }
            1
        }
        #[link(name = "kernel32")]
        extern "system" {
            fn SetConsoleCtrlHandler(handler: extern "system" fn(u32) -> i32, add: i32) -> i32;
        }
        unsafe { SetConsoleCtrlHandler(on_ctrl, 1) };
    }
}

/// The log file (`--log`): appended to, and when it passes its size renamed to `.1` (`.1` to
/// `.2`, …), the oldest past the count dropped.
struct LogFile {
    path: PathBuf,
    file: std::fs::File,
    size: u64,
    limit: u64,
    keep: usize,
}

static LOG_FILE: std::sync::Mutex<Option<LogFile>> = std::sync::Mutex::new(None);

impl LogFile {
    fn open(path: &Path, mb: u64, keep: usize) -> std::io::Result<LogFile> {
        if let Some(d) = path.parent().filter(|d| !d.as_os_str().is_empty()) {
            let _ = std::fs::create_dir_all(d);
        }
        let file = std::fs::OpenOptions::new().create(true).append(true).open(path)?;
        let size = file.metadata().map(|m| m.len()).unwrap_or(0);
        Ok(LogFile { path: path.to_path_buf(), file, size, limit: mb.max(1) * 1024 * 1024, keep })
    }

    /// False when the file can't be opened again after a rotation.
    fn write(&mut self, line: &str) -> bool {
        use std::io::Write;
        if self.size + line.len() as u64 > self.limit && self.size > 0 {
            let _ = self.file.flush();
            if self.keep == 0 {
                let _ = std::fs::remove_file(&self.path);
            } else {
                let _ = std::fs::remove_file(rotated(&self.path, self.keep));
                for n in (1..self.keep).rev() {
                    let _ = std::fs::rename(rotated(&self.path, n), rotated(&self.path, n + 1));
                }
                let _ = std::fs::rename(&self.path, rotated(&self.path, 1));
            }
            match std::fs::OpenOptions::new().create(true).append(true).open(&self.path) {
                Ok(f) => {
                    self.file = f;
                    self.size = 0;
                }
                Err(_) => return false,
            }
        }
        if self.file.write_all(line.as_bytes()).is_ok() {
            self.size += line.len() as u64;
        }
        true
    }
}

pub fn open_log(path: &Path, mb: u64, keep: usize) {
    match LogFile::open(path, mb, keep) {
        Ok(l) => *LOG_FILE.lock().unwrap_or_else(|e| e.into_inner()) = Some(l),
        Err(e) => eprintln!("imoq_mmo: can't write the log file {}: {e}", path.display()),
    }
}

fn rotated(path: &Path, n: usize) -> PathBuf {
    let mut s = path.as_os_str().to_owned();
    s.push(format!(".{n}"));
    PathBuf::from(s)
}

/// The log file let go of (another server writes it now).
#[cfg_attr(unix, allow(dead_code))]
pub fn close_log() {
    *LOG_FILE.lock().unwrap_or_else(|e| e.into_inner()) = None;
}

pub fn log_to_file(line: &str) {
    let mut g = LOG_FILE.lock().unwrap_or_else(|e| e.into_inner());
    if g.as_mut().is_some_and(|l| !l.write(line)) {
        *g = None;
    }
}

/// A UTC time as `YYYYMMDD-HHMMSS` (a backup's folder).
pub fn utc_stamp(secs: u64) -> String {
    let days = (secs / 86400) as i64;
    let rem = secs % 86400;
    // (civil from days: Howard Hinnant's)
    let z = days + 719468;
    let era = z.div_euclid(146097);
    let doe = z - era * 146097;
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = doy - (153 * mp + 2) / 5 + 1;
    let m = if mp < 10 { mp + 3 } else { mp - 9 };
    let y = yoe + era * 400 + (m <= 2) as i64;
    format!("{y:04}{m:02}{d:02}-{:02}{:02}{:02}", rem / 3600, rem / 60 % 60, rem % 60)
}

fn now_secs() -> u64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)
}

/// Copies the data folder into `<data>/backups/<UTC time>/` (all but the backups, the metrics file
/// the admin panel's key, the console's codes and half-written files; the database as a whole copy of itself, safe while it's written), then
/// keeps the newest `keep` backups.
pub fn backup(data: &Path, keep: usize) -> Result<PathBuf, String> {
    let root = data.join("backups");
    let to = root.join(utc_stamp(now_secs()));
    copy_tree(data, &to, &root).map_err(|e| format!("{}: {e}", to.display()))?;
    let db = data.join("mmo.db");
    if db.is_file() {
        super::store::Store::copy_to(&db, &to.join("mmo.db")).map_err(|e| format!("the database: {e}"))?;
    }
    let mut all: Vec<PathBuf> = std::fs::read_dir(&root).map_err(|e| e.to_string())?.flatten().map(|e| e.path()).filter(|p| p.is_dir()).collect();
    all.sort();
    let extra = all.len().saturating_sub(keep.max(1));
    for old in &all[..extra] {
        let _ = std::fs::remove_dir_all(old);
    }
    Ok(to)
}

fn copy_tree(from: &Path, to: &Path, skip: &Path) -> std::io::Result<()> {
    std::fs::create_dir_all(to)?;
    for e in std::fs::read_dir(from)?.flatten() {
        let p = e.path();
        let name = e.file_name();
        let name = name.to_string_lossy();
        // (the database and its journal: copied whole by SQLite instead)
        if p == skip || name.ends_with(".tmp") || name == "metrics.json" || name == super::panel::KEY_FILE || name == super::logins::INVITE_FILE || name == super::accounts::CODE_FILE || name.starts_with("mmo.db") {
            continue;
        }
        if p.is_dir() {
            copy_tree(&p, &to.join(&*name), skip)?;
        } else {
            std::fs::copy(&p, to.join(&*name))?;
        }
    }
    Ok(())
}

/// Text a player's game shows: printable ASCII, at most 70 characters (kChat's limit).
pub(super) fn chat_text(s: &str) -> String {
    s.chars().filter(|c| (' '..='~').contains(c)).take(70).collect()
}

const HELP: &str = "console: status, players, say TEXT, save, backup, stop [SECONDS], restart [SECONDS], update [SECONDS] (install a newer version), update check, cancel (a stop, restart or update), rolls on|off (each player hit's roll in the log), reload, lua CODE, help; \
    characters [NAME], rename WHO NEW NAME, delete WHO, delete-account WHO (for good: all its characters, devices and role), deleted, restore NUMBER, rollback WHO [BACKUP], code WHO (a code for one more device), forget WHO (their devices): \
    WHO a character's name or ACCOUNT/SLOT; \
    staff: role WHO player|moderator|gm|admin, staff, stafflog [COUNT], kick WHO [WHY], warn WHO TEXT, mute WHO [30m|2h|7d|forever] [WHY], unmute WHO, mutes, unlink WHO (from their Discord account), \
    ban WHO [TIME] [WHY], unban WHO, bans, item TEXT (finds items), give WHO ITEM [COUNT], summon WHO and teleport WHO (from the game); \
    the web panel's logins: panel-admins, panel-invite NAME, panel-remove NAME";

impl Server {
    /// A console line; false when it's the scripts' (reload, lua).
    pub(super) fn console_line(&mut self, line: &str) -> bool {
        let (cmd, rest) = line.split_once(' ').map_or((line, ""), |(c, r)| (c, r.trim()));
        match cmd {
            "help" => log(HELP),
            "status" => log(&self.status()),
            "rolls" if rest == "on" || rest == "off" => {
                crate::field::LOG_ROLLS.store(rest == "on", std::sync::atomic::Ordering::Relaxed);
                log(&format!("console: hit rolls {} the log", if rest == "on" { "go to" } else { "no longer go to" }));
            }
            "players" => self.list_players(),
            "say" if !rest.is_empty() => self.say(rest),
            "save" => {
                self.save_all();
                log("saved: stories, the scripts' player data (accounts and the board are written as they change)");
            }
            "backup" => self.start_backup(true),
            "stop" => {
                let secs: u64 = if rest.is_empty() { 0 } else { rest.parse().unwrap_or(u64::MAX) };
                if secs == u64::MAX {
                    log("console: stop SECONDS (a number)");
                } else {
                    self.cancel_update(); // (a stop is a stop)
                    self.ops.restarting = false;
                    self.stop_in(secs);
                }
            }
            "restart" => self.restart_command(rest),
            "update" => self.update_command(rest),
            "cancel" => {
                let asked = self.updates.restart_asked();
                let update = self.cancel_update();
                let restart = std::mem::take(&mut self.ops.restarting) || asked;
                let what = if update { "update" } else if restart { "restart" } else { "stop" };
                match self.ops.stop_at.take() {
                    Some(_) => {
                        self.ops.warnings.clear();
                        log(&format!("{what} cancelled"));
                        let text = if update || restart { "The server's restart is cancelled." } else { "The server's stop is cancelled." };
                        self.say(text);
                        self.hooks.tell(text);
                    }
                    None if update || restart => log(&format!("{what} cancelled")),
                    None => log("console: no stop, restart or update to cancel"),
                }
            }
            "reload" | "lua" => return false,
            _ if self.character_command(cmd, rest) || self.login_command(cmd, rest) => {}
            _ if self.staff_command(cmd, rest, &super::roles::By::console()) => {}
            _ => log(&format!("console: {line}? (help)")),
        }
        true
    }

    /// The server's numbers for the admin panel.
    pub(super) fn panel_status(&self) -> serde_json::Value {
        let m = self.ops.minute();
        serde_json::json!({
            "name": self.args.name,
            "up": self.ops.started.elapsed().as_secs(),
            "max_players": self.args.max_players,
            "frame_ms": if m.frames > 0 { m.busy_ms / m.frames as f64 } else { 0.0 },
            "longest_ms": m.longest_ms,
            "frame_budget_ms": 1000.0 / FRAMES_PER_SECOND as f64,
            "keep": self.args.keep,
            "stopping": self.ops.stop_at.map(|at| at.saturating_sub(self.frame) / FRAMES_PER_SECOND as u64),
        })
    }

    fn status(&self) -> String {
        let up = self.ops.started.elapsed().as_secs();
        let m = self.ops.minute();
        let (rx, tx) = self.host.traffic();
        let served = self.fields.values().filter(|f| f.party.is_none()).count();
        let mut s = format!(
            "status: up {}h{:02}m, {} players, {} places run ({} shared, {} parties' or stories'), {} parties, {} stories run, frame {}",
            up / 3600,
            up / 60 % 60,
            self.conns.len(),
            self.fields.len(),
            served,
            self.fields.len() - served,
            self.parties.len(),
            self.stories.len(),
            self.frame
        );
        if m.frames > 0 {
            s += &format!(
                "; the last minute: {} frames, {:.2} ms each on average, longest {:.1} ms, {} behind",
                m.frames,
                m.busy_ms / m.frames as f64,
                m.longest_ms,
                m.behind
            );
        }
        s += &format!("; traffic in {} KB, out {} KB", rx / 1024, tx / 1024);
        if let Some(h) = &self.scripts {
            s += &format!("; scripts {} KB", h.memory() / 1024);
        }
        if let Some(at) = self.ops.stop_at {
            s += &format!("; stopping in {} s", at.saturating_sub(self.frame) / FRAMES_PER_SECOND as u64);
        }
        s
    }

    fn list_players(&self) {
        if self.conns.is_empty() {
            log("players: none");
        }
        for (&p, c) in &self.conns {
            let place = c.state.as_ref().map_or("?".to_string(), |s| {
                let p = s.place();
                match p.area {
                    0 => format!("town {}", s.town),
                    1 => format!("field {}", p.zone),
                    _ => format!("dungeon {} floor {}", p.zone, p.floor),
                }
            });
            let run = c.field.and_then(|k| self.fields.get(&k)).map_or("", |_| " (run here)");
            let rtt = self.host.rtt_ms(p).map_or(String::new(), |r| format!(", {r} ms"));
            let story = self.stories.get(&p).map_or(String::new(), |o| format!(", {}", super::story_summary(&o.runner.story)));
            log(&format!("player {p}: {}{rtt}, at {place}{run}{story}", c.name));
        }
    }

    /// A line every player sees in their chat, from the server.
    pub(super) fn say(&mut self, text: &str) {
        let text = chat_text(text);
        if text.is_empty() {
            return;
        }
        let mut m = vec![super::proto::K_CHAT];
        m.extend_from_slice(text.as_bytes());
        self.host.send(super::BROADCAST, super::APP_CHANNEL, &m, true);
        log(&format!("said: {text}"));
    }

    pub(super) fn being_kicked(&self, peer: Peer) -> bool {
        self.ops.kicks.iter().any(|k| k.0 == peer)
    }

    /// Tells a player why, then ends their session a second later.
    pub(super) fn kick_peer(&mut self, peer: Peer, why: &str) {
        if self.being_kicked(peer) {
            return;
        }
        // told first, sent away a second later (a message queued to a link that's gone never goes)
        let mut m = vec![super::proto::K_TELL];
        m.extend_from_slice(chat_text(&format!("You are being removed: {why}")).as_bytes());
        self.host.send(peer, super::APP_CHANNEL, &m, true);
        self.ops.kicks.push((peer, self.frame + FRAMES_PER_SECOND as u64, why.to_string()));
    }

    /// What the server keeps that isn't written as it changes: every story run here, the board,
    /// the scripts' player data.
    pub(super) fn save_all(&mut self) {
        let peers: Vec<Peer> = self.stories.keys().copied().collect();
        for p in peers {
            self.keep_story(p);
        }
        if let Some(h) = &mut self.scripts {
            h.save_data();
        }
    }

    pub(super) fn start_backup(&mut self, asked: bool) {
        if self.ops.backing_up.is_some() {
            if asked {
                log("backup: one is still copying");
            }
            return;
        }
        self.save_all();
        let data = self.args.data.clone();
        let keep = self.args.backups;
        self.ops.last_backup = Some(Instant::now());
        self.ops.backing_up = Some(std::thread::spawn(move || backup(&data, keep)));
    }

    pub(super) fn stop_in(&mut self, secs: u64) {
        if secs == 0 {
            log(if self.ops.restarting { "restarting now" } else { "stopping now (the console)" });
            self.updates.restart = self.ops.restarting;
            self.ops.stopping = true;
            return;
        }
        self.ops.stop_at = Some(self.frame + secs * FRAMES_PER_SECOND as u64);
        self.ops.warnings = [600, 300, 120, 60, 30, 10, 5].into_iter().filter(|&w| w < secs).collect();
        log(&format!("{} in {secs} s", if self.updates.counting() { "restarting for an update" } else if self.ops.restarting { "restarting" } else { "stopping" }));
        let text = self.stop_text(&say_time(secs));
        self.say(&text);
        self.hooks.tell(&text);
    }

    /// The running side, once a frame: stop requests, warnings, kicks due, the metrics file,
    /// backups.
    pub(super) fn ops_frame(&mut self) {
        let signals = STOP_SIGNALS.load(Ordering::SeqCst);
        if signals > 0 && !self.ops.stopping {
            log("stopping now (asked by the system: Ctrl-C or a service stop)");
            self.ops.stopping = true;
        }
        if let Some(at) = self.ops.stop_at {
            let left = at.saturating_sub(self.frame) / FRAMES_PER_SECOND as u64;
            if self.ops.warnings.first().is_some_and(|&w| left <= w) {
                let w = self.ops.warnings.remove(0);
                self.say(&self.stop_text(&say_time(w)));
            }
            if self.frame >= at {
                if self.update_due() {
                    self.ops.stop_at = None; // (in place and stopping, or failed and going on)
                } else {
                    log(if self.ops.restarting { "restarting now (its time came)" } else { "stopping now (its time came)" });
                    self.updates.restart = self.ops.restarting;
                    self.ops.stopping = true;
                }
            }
        }
        self.updates_frame();
        self.staff_frame();
        self.moves_frame();
        self.gifts_frame();
        self.hooks_frame();
        self.bridge_frame();
        let due: Vec<(Peer, String)> = self.ops.kicks.iter().filter(|k| k.1 <= self.frame).map(|k| (k.0, k.2.clone())).collect();
        self.ops.kicks.retain(|k| k.1 > self.frame);
        for (p, why) in due {
            self.host.kick(p, &why);
        }
        if self.ops.last_purge.is_none_or(|t| t.elapsed() >= Duration::from_secs(3600)) {
            self.ops.last_purge = Some(Instant::now());
            let n = self.store.purge_trash(now_secs() as i64 - super::accounts::TRASH_DAYS * 86400);
            if n > 0 {
                log(&format!("characters: {n} deleted over {} days ago are gone for good", super::accounts::TRASH_DAYS));
            }
        }
        if self.args.metrics_s > 0 && self.ops.last_metrics.is_none_or(|t| t.elapsed() >= Duration::from_secs(self.args.metrics_s)) {
            self.ops.last_metrics = Some(Instant::now());
            self.write_metrics();
        }
        if self.ops.backing_up.as_ref().is_some_and(|h| h.is_finished()) {
            match self.ops.backing_up.take().unwrap().join() {
                Ok(Ok(to)) => log(&format!("backup: {}", to.display())),
                Ok(Err(e)) => {
                    log(&format!("backup failed: {e}"));
                    self.hooks.notice("A backup failed (the server's log says why)");
                }
                Err(_) => {
                    log("backup failed: its thread stopped");
                    self.hooks.notice("A backup failed (the server's log says why)");
                }
            }
        }
        if self.args.backup_hours > 0.0 && self.ops.last_backup.is_some_and(|t| t.elapsed().as_secs_f64() >= self.args.backup_hours * 3600.0) {
            self.start_backup(false);
        }
    }

    /// `<data>/metrics.json`: the server's numbers now, for whatever watches it.
    fn write_metrics(&self) {
        let m = self.ops.minute();
        let (rx, tx) = self.host.traffic();
        let served = self.fields.values().filter(|f| f.party.is_none()).count();
        let enemies: usize = self.fields.values().map(|f| f.enemy_count()).sum();
        let bosses = self.fields.values().filter(|f| f.has_boss()).count();
        let v = serde_json::json!({
            "time": now_secs(),
            "name": self.args.name,
            "uptime_s": self.ops.started.elapsed().as_secs(),
            "frame": self.frame,
            "players": self.conns.len(),
            "places": self.fields.len(),
            "places_shared": served,
            "parties": self.parties.len(),
            "stories": self.stories.len(),
            "enemies": enemies,
            "bosses": bosses,
            "minute": {
                "frames": m.frames,
                "frame_ms_avg": if m.frames > 0 { m.busy_ms / m.frames as f64 } else { 0.0 },
                "frame_ms_max": m.longest_ms,
                "behind": m.behind,
            },
            "bytes_in": rx,
            "bytes_out": tx,
            "scripts_bytes": self.scripts.as_ref().map_or(0, |h| h.memory()),
            "accounts": self.store.accounts(),
            "stopping_in_s": self.ops.stop_at.map(|at| at.saturating_sub(self.frame) / FRAMES_PER_SECOND as u64),
        });
        let path = self.args.data.join("metrics.json");
        let tmp = path.with_extension("tmp");
        if std::fs::write(&tmp, serde_json::to_vec_pretty(&v).unwrap_or_default()).is_ok() {
            let _ = std::fs::rename(tmp, path);
        }
    }

    /// The clean stop: everyone told, everything kept written, a last backup waited for.
    pub(super) fn shut_down(&mut self) {
        let text = if self.updates.restart && self.ops.restarting { "The server restarts now." } else if self.updates.restart { "The server restarts with an update now." } else { "The server is stopping now." };
        self.say(text);
        self.hooks.tell(text);
        self.save_all();
        if let Some(h) = self.ops.backing_up.take() {
            let _ = h.join();
        }
        self.write_metrics();
        log("saved: stories, the scripts' player data (accounts and the board are written as they change)");
        let until = std::time::Instant::now() + super::webhook::LAST;
        self.hooks.close();
        self.bridge.close(until);
    }
}

fn say_time(secs: u64) -> String {
    match secs {
        s if s >= 120 && s % 60 == 0 => format!("{} minutes", s / 60),
        60 => "1 minute".into(),
        1 => "1 second".into(),
        s => format!("{s} seconds"),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stamps_are_utc_dates() {
        assert_eq!(utc_stamp(0), "19700101-000000");
        assert_eq!(utc_stamp(951_782_400), "20000229-000000");
        assert_eq!(utc_stamp(1_796_886_577), "20261210-070937");
    }

    #[test]
    fn backups_copy_the_data_and_keep_the_newest() {
        let dir = std::env::temp_dir().join(format!("imoq_mmo_backup_test_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(dir.join("accounts")).unwrap();
        std::fs::write(dir.join("accounts/a.json"), "{}").unwrap();
        std::fs::write(dir.join("accounts/b.tmp"), "half").unwrap();
        std::fs::write(dir.join("bbs.txt"), "post").unwrap();
        std::fs::write(dir.join("metrics.json"), "{}").unwrap();
        // the database, open with an account in it while the copy is made
        let store = super::super::store::Store::open(&dir).unwrap();
        store.save(&super::super::store::Account { key: "k1".into(), save: "ab".into(), ..Default::default() }).unwrap();
        // older backups (their names sort before today's)
        for old in ["20000101-000000", "20000102-000000", "20000103-000000"] {
            std::fs::create_dir_all(dir.join("backups").join(old)).unwrap();
        }
        let to = backup(&dir, 2).unwrap();
        assert!(to.join("accounts/a.json").is_file());
        assert!(!to.join("mmo.db-wal").exists());
        drop(store);
        assert_eq!(super::super::store::Store::open(&to).unwrap().load("k1").map(|a| a.save), Some("ab".to_string()));
        assert!(to.join("bbs.txt").is_file());
        assert!(!to.join("accounts/b.tmp").exists());
        assert!(!to.join("metrics.json").exists());
        assert!(!to.join("backups").exists());
        let mut left: Vec<String> = std::fs::read_dir(dir.join("backups")).unwrap().flatten().map(|e| e.file_name().to_string_lossy().into_owned()).collect();
        left.sort();
        assert_eq!(left.len(), 2);
        assert_eq!(left[0], "20000103-000000");
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn the_log_file_rotates() {
        let dir = std::env::temp_dir().join(format!("imoq_mmo_log_test_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let path = dir.join("logs/server.log");
        let mut l = LogFile::open(&path, 1, 2).unwrap();
        let line = format!("{}\n", "x".repeat(1023)); // (1 KB: 1024 to a MB)
        for _ in 0..(1024 * 3 + 10) {
            assert!(l.write(&line));
        }
        drop(l);
        let size = |p: PathBuf| std::fs::metadata(p).map(|m| m.len()).unwrap_or(0);
        assert_eq!(size(rotated(&path, 1)), 1024 * 1024);
        assert_eq!(size(rotated(&path, 2)), 1024 * 1024);
        assert!(!rotated(&path, 3).exists(), "two old ones kept");
        assert_eq!(size(path.clone()), 10 * 1024);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn chat_is_the_games_text() {
        assert_eq!(chat_text("Héllo\tthere"), "Hllothere");
        assert_eq!(chat_text(&"x".repeat(100)).len(), 70);
        assert_eq!(say_time(300), "5 minutes");
        assert_eq!(say_time(90), "90 seconds");
    }
}
