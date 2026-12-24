//! The server updating itself, as the game does: it looks for a newer package at start and every
//! few hours and says so; `update` at the console installs it. The package is downloaded, checked
//! and unpacked beside the running server, and its program tried on this server's options and game
//! data (`--check-start`); only then are players warned, the files put in place (update.rs) and
//! the server started again. Anything failing before that leaves the server running as it was.

use super::update::{self, Release};
use super::{log, webhook, Server};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::mpsc::{Receiver, TryRecvError};
use std::time::{Duration, Instant};

/// How often it looks for a newer package by itself.
const CHECK_EVERY: Duration = Duration::from_secs(6 * 3600);
/// The players' warning when `update` names none.
const WARNING_S: u64 = 60;
/// `update auto`: how often it looks, how often it tries a version that wouldn't install (its files
/// may still have been on their way to the site) and where the choice is kept, in the data folder.
const AUTO_CHECK_EVERY: Duration = Duration::from_secs(300);
const AUTO_TRIES: u32 = 3;
const AUTO_FILE: &str = "update-auto.txt";
/// Set for a server that another waits for (Windows): it exits with RESTART to be started again.
#[cfg(not(unix))]
const WAITED_FOR: &str = "IMOQ_MMO_WAITED_FOR";
#[cfg(not(unix))]
const RESTART: i32 = 75;

/// What its thread did.
enum Done {
    Checked(Result<Release, String>),
    Ready(Result<Ready, String>),
    /// `restart`: whether this server would start again as it is now.
    Starts(Result<(), String>),
}

/// A package unpacked and tried, to put in place.
struct Ready {
    version: String,
    files: PathBuf,
}

/// When to put it in place.
#[derive(Clone, Copy, PartialEq)]
enum When {
    /// `update [SECONDS]`: after the warning (none: WARNING_S if anyone is on).
    Asked(Option<u64>),
    /// `--update-auto`: once nobody is on.
    Empty,
    /// `update auto [SECONDS]`: after that warning, at once with nobody on.
    Warned(u64),
}

pub struct Updates {
    /// This program, as it was started (a running program's own path follows a rename on Linux).
    program: PathBuf,
    pub(super) dir: PathBuf,
    url: String,
    ca: Option<PathBuf>,
    /// Looks by itself / installs by itself.
    looks: bool,
    auto: bool,
    /// `update auto`: installs by itself with players on, after this many seconds' warning.
    auto_in: Option<u64>,
    last_check: Option<Instant>,
    job: Option<Receiver<Done>>,
    /// The check under way was asked for: its result is said whatever it is.
    asked: bool,
    when: Option<When>,
    ready: Option<Ready>,
    /// Its countdown runs (ops.stop_at).
    counting: bool,
    /// Versions already spoken of, and one that wouldn't install: not tried again by itself.
    said: String,
    failed: String,
    tries: u32,
    check_failed: bool,
    /// `restart`: its warning's seconds (None: WARNING_S if anyone is on), once it's known to start.
    restart_in: Option<Option<u64>>,
    /// The staff member's account an `update` or `restart` is answered to, besides the log.
    answer_to: Option<String>,
    /// Start again once stopped (an update's files are in place, or a `restart`).
    pub restart: bool,
}

impl Updates {
    pub fn new(url: Option<&str>, ca: Option<&Path>, looks: bool, auto: bool) -> Updates {
        let program = std::env::current_exe().unwrap_or_default();
        Updates {
            dir: program.parent().map(Path::to_path_buf).unwrap_or_default(),
            program,
            url: url.unwrap_or(update::DEFAULT_URL).to_string(),
            ca: ca.map(Path::to_path_buf),
            looks,
            auto,
            auto_in: None,
            last_check: None,
            job: None,
            asked: false,
            when: None,
            ready: None,
            counting: false,
            said: String::new(),
            failed: String::new(),
            tries: 0,
            check_failed: false,
            restart_in: None,
            answer_to: None,
            restart: false,
        }
    }

    /// At start: what the last update left goes.
    pub fn at_start(&mut self, data: &Path) {
        self.auto_in = std::fs::read_to_string(data.join(AUTO_FILE)).ok().and_then(|t| t.trim().parse().ok()).filter(|&n| n <= 86400);
        self.looks |= self.auto_in.is_some();
        match update::installed_version(&self.dir) {
            Some(v) => {
                update::cleanup(&self.dir);
                log(&format!("version {}{}", update::short(&v), if self.looks { "" } else { " (no-update-check: it doesn't look for updates)" }));
            }
            None => log("updates: not a package (no version.txt beside the server): it doesn't update itself"),
        }
        if let Some(n) = self.auto_in {
            log(&auto_text(n));
        }
    }

    fn run(&mut self, job: impl FnOnce() -> Done + Send + 'static) {
        let (tx, rx) = std::sync::mpsc::channel();
        self.job = Some(rx);
        std::thread::spawn(move || {
            let _ = tx.send(job());
        });
    }

    fn check(&mut self) {
        self.last_check = Some(Instant::now());
        let (url, ca) = (self.url.clone(), self.ca.clone());
        self.run(move || Done::Checked(update::check(&url, ca.as_deref())));
    }

    fn fetch(&mut self, rel: Release) {
        let (dir, ca) = (self.dir.clone(), self.ca.clone());
        self.run(move || {
            Done::Ready((|| {
                let archive = update::download(&dir, &rel, ca.as_deref())?;
                let files = update::unpack(&dir, &archive, &rel.version)?;
                try_start(&files.join(format!("imoq_mmo{}", update::EXE)))?;
                Ok(Ready { version: rel.version, files })
            })())
        });
    }

    /// A `restart` is still seeing whether it can.
    pub fn restart_asked(&self) -> bool {
        self.restart_in.is_some()
    }

    /// What comes of the command just given goes to that account's chat too (None: the console's).
    pub fn answer(&mut self, account: Option<String>) {
        self.answer_to = account;
    }

    #[cfg(test)]
    pub fn auto_is(&self) -> (bool, Option<u64>) {
        (self.looks, self.auto_in)
    }

    #[cfg(test)]
    pub fn set_program(&mut self, p: &str) {
        self.program = p.into();
    }

    fn give_up(&mut self) {
        self.when = None;
        self.restart_in = None;
        self.ready = None;
        self.counting = false;
    }
}

fn auto_text(secs: u64) -> String {
    format!("updates: new versions go in by themselves, players warned {secs} seconds before (update auto off stops that)")
}

/// Whether the new program starts here, with these options and this game data: a base made by an
/// older server may lack what it reads, and a server that can't start again is worse than an old one.
fn try_start(program: &Path) -> Result<(), String> {
    let out = Command::new(program)
        .args(std::env::args_os().skip(1))
        .arg("--check-start")
        .stdin(Stdio::null())
        .output()
        .map_err(|e| format!("the new server doesn't run here: {e}"))?;
    if out.status.success() {
        return Ok(());
    }
    let said = String::from_utf8_lossy(&out.stderr);
    Err(format!("the new server can't start here: {}", said.trim().trim_start_matches("imoq_mmo: ")))
}

impl Server {
    /// The console's `update`.
    pub(super) fn update_command(&mut self, rest: &str) {
        if let Some(how) = rest.strip_prefix("auto").filter(|h| h.is_empty() || h.starts_with(' ')) {
            return self.update_auto_command(how.trim());
        }
        let when = match rest {
            "" => Some(When::Asked(None)),
            "check" => None,
            n => match n.parse::<u64>() {
                Ok(n) if n <= 86400 => Some(When::Asked(Some(n))),
                _ => return log("console: update [SECONDS], update check, or update auto [SECONDS|off]"),
            },
        };
        if update::installed_version(&self.updates.dir).is_none() {
            return log("updates: not a package (no version.txt beside the server): it can't update itself");
        }
        if self.updates.counting {
            return log("update: already on its way (cancel takes it back)");
        }
        if when.is_some() {
            self.updates.when = when;
        }
        self.updates.asked = true;
        if self.updates.ready.is_some() {
            return; // (waiting for the server to empty: now it's asked for)
        }
        if self.updates.job.is_none() {
            log(&format!("updates: asking {}", self.updates.url));
            self.updates.check();
        } else {
            log("updates: one moment, already at it");
        }
    }

    /// `update auto [SECONDS|off]`: kept in the data folder, so it holds after a restart.
    fn update_auto_command(&mut self, how: &str) {
        let secs = match how {
            "" => Some(WARNING_S),
            "off" => None,
            n => match n.parse::<u64>() {
                Ok(n) if n <= 86400 => Some(n),
                _ => return log("console: update auto [SECONDS|off]"),
            },
        };
        let file = self.args.data.join(AUTO_FILE);
        let kept = match secs {
            Some(n) => std::fs::write(&file, format!("{n}\n")),
            None if file.exists() => std::fs::remove_file(&file),
            None => Ok(()),
        };
        if let Err(e) = kept {
            log(&format!("updates: {} couldn't be written ({e}): this lasts until the server stops", file.display()));
        }
        self.updates.auto_in = secs;
        self.updates.looks = secs.is_some() || self.args.update_check;
        self.updates.last_check = None; // (looks now)
        (self.updates.failed, self.updates.tries) = (String::new(), 0);
        log(&secs.map_or("updates: new versions wait for update again".into(), auto_text));
    }

    /// `restart [SECONDS]`: the same version again (its options file, base and mods read anew), once
    /// it's known to start: a mistake in the options would leave no server.
    pub(super) fn restart_command(&mut self, rest: &str) {
        let secs = match rest.parse::<u64>() {
            _ if rest.is_empty() => None,
            Ok(n) if n <= 86400 => Some(n),
            _ => return log("console: restart [SECONDS]"),
        };
        if self.updates.job.is_some() || self.updates.when.is_some() {
            return log("restart: an update is being looked for or on its way (cancel takes it back)");
        }
        log("restart: one moment, seeing that it can start again");
        self.updates.restart_in = Some(secs);
        let program = self.updates.program.clone();
        self.updates.run(move || Done::Starts(try_start(&program)));
    }

    /// `cancel`: an update not yet in place is dropped; false if there's none.
    pub(super) fn cancel_update(&mut self) -> bool {
        let had = self.updates.when.is_some();
        self.updates.give_up();
        had
    }

    /// Once a frame: `updates_step`, what it says going to the staff member who asked as well.
    pub(super) fn updates_frame(&mut self) {
        let Some(account) = self.updates.answer_to.clone() else { return self.updates_step() };
        super::roles::copy_log(true);
        self.updates_step();
        for l in super::roles::copy_log(false) {
            if !l.starts_with("said: ") {
                for p in self.peers_of(&account) {
                    self.tell(p, &l);
                }
            }
        }
        if self.updates.job.is_none() && self.updates.when.is_none() {
            self.updates.answer_to = None;
        }
    }

    /// The thread's results, a check due, an update ready to go in.
    fn updates_step(&mut self) {
        if self.ops.stopping {
            return;
        }
        let due = self.updates.looks && self.updates.last_check.is_none_or(|t| t.elapsed() >= if self.updates.auto_in.is_some() { AUTO_CHECK_EVERY } else { CHECK_EVERY });
        if due && self.updates.job.is_none() && self.updates.when.is_none() {
            if update::installed_version(&self.updates.dir).is_some() {
                self.updates.check();
            } else {
                self.updates.looks = false;
            }
        }
        match self.updates.job.as_ref().map(|j| j.try_recv()) {
            None | Some(Err(TryRecvError::Empty)) => {}
            Some(Ok(done)) => {
                self.updates.job = None;
                match done {
                    Done::Checked(r) => self.checked(r),
                    Done::Ready(r) => self.fetched(r),
                    Done::Starts(r) => self.starts(r),
                }
            }
            Some(Err(TryRecvError::Disconnected)) => {
                self.updates.job = None;
                self.updates.give_up();
                log("updates: failed (its thread stopped)");
            }
        }
        if self.updates.ready.is_none() || self.updates.counting {
            return;
        }
        match self.updates.when {
            Some(When::Asked(_) | When::Warned(_)) => {
                let secs = match self.updates.when {
                    Some(When::Asked(Some(n))) => n,
                    _ if self.conns.is_empty() => 0,
                    Some(When::Warned(n)) => n,
                    _ => WARNING_S,
                };
                if secs == 0 {
                    self.put_in_place();
                } else {
                    self.updates.counting = true;
                    self.stop_in(secs);
                }
            }
            Some(When::Empty) if self.conns.is_empty() => self.put_in_place(),
            Some(When::Empty) => {}
            None => self.updates.ready = None,
        }
    }

    fn checked(&mut self, r: Result<Release, String>) {
        let asked = std::mem::take(&mut self.updates.asked);
        let rel = match r {
            Ok(rel) => rel,
            Err(e) => {
                // (by itself: said once, not every few hours)
                if asked || !self.updates.check_failed {
                    log(&format!("updates: couldn't check: {e}"));
                }
                self.updates.check_failed = true;
                self.updates.give_up();
                return;
            }
        };
        self.updates.check_failed = false;
        let have = update::installed_version(&self.updates.dir).unwrap_or_default();
        if update::same_commit(&have, &rel.version) || update::older(update::installed_built(&self.updates.dir), rel.built) {
            if asked {
                log(&format!("updates: this server is the latest ({})", update::short(&have)));
            }
            self.updates.give_up();
            return;
        }
        if self.updates.when.is_none() {
            let failed = self.updates.failed == rel.version;
            self.updates.when = match self.updates.auto_in {
                Some(n) if !failed || self.updates.tries < AUTO_TRIES => Some(When::Warned(n)),
                None if self.updates.auto && !failed => Some(When::Empty),
                _ => None,
            };
        }
        let going = self.updates.when.is_some();
        if going || asked || self.updates.said != rel.version {
            self.updates.said = rel.version.clone();
            let size = if rel.size > 0 { format!(", {:.1} MB", rel.size as f64 / 1048576.0) } else { String::new() };
            let action = if going { "Downloading" } else { "Run update to install" };
            log(&format!("updates: {} available, running {}. {action} {}{size}", update::short(&rel.version), update::short(&have), rel.asset));
            if !asked {
                self.hooks.notice(&format!("A new server version is out ({}){}", webhook::plain(&update::short(&rel.version)), if going { ": it goes in by itself" } else { ": update installs it" }));
            }
            for line in rel.notes.lines() {
                log(&format!("updates: {line}"));
            }
        }
        if going {
            self.updates.fetch(rel);
        }
    }

    fn starts(&mut self, r: Result<(), String>) {
        let Some(secs) = self.updates.restart_in.take() else { return }; // (cancelled meanwhile)
        match r {
            Ok(()) => {
                self.ops.restarting = true;
                self.stop_in(secs.unwrap_or(if self.conns.is_empty() { 0 } else { WARNING_S }));
            }
            Err(e) => log(&format!("restart: not now, the server goes on: {}", e.replace("the new server", "it"))),
        }
    }

    fn fetched(&mut self, r: Result<Ready, String>) {
        match r {
            Ok(ready) if self.updates.when.is_some() => {
                log(&format!("updates: {} is downloaded and checked{}", update::short(&ready.version), if self.updates.when == Some(When::Empty) && !self.conns.is_empty() { ": it goes in when nobody is on (update: now)" } else { "" }));
                self.updates.ready = Some(ready);
            }
            Ok(_) => {} // (cancelled meanwhile)
            Err(e) => {
                log(&format!("updates: not installed: {e}"));
                self.updates.tries = if self.updates.failed == self.updates.said { self.updates.tries + 1 } else { 1 };
                self.updates.failed = self.updates.said.clone();
                self.updates.give_up();
            }
        }
    }

    /// The countdown to a stop ended: true if it was an update's, now in place or given up.
    pub(super) fn update_due(&mut self) -> bool {
        if !self.updates.counting {
            return false;
        }
        self.put_in_place();
        true
    }

    /// What a stop's warnings say.
    pub(super) fn stop_text(&self, when: &str) -> String {
        let what = if self.updates.counting { "restarts for an update" } else if self.ops.restarting { "restarts" } else { "stops" };
        format!("The server {what} in {when}.")
    }

    fn put_in_place(&mut self) {
        let Some(ready) = self.updates.ready.take() else { return };
        self.updates.give_up();
        match update::place(&self.updates.dir, &ready.files) {
            Ok(()) => {
                log(&format!("updates: {} is in place: restarting (imoq_mmo_lobby is updated too: if one runs here, restart it yourself)", update::short(&ready.version)));
                self.start_backup(false); // (the data as this version leaves it; the stop waits for it)
                self.updates.restart = true;
                self.ops.stopping = true;
            }
            Err(e) => {
                log(&format!("updates: not installed, the server goes on: {e}"));
                self.hooks.notice("The update couldn't be installed: the server goes on (its log says more)");
                self.say("The update didn't work: the server goes on.");
                self.updates.failed = ready.version;
                self.updates.tries = AUTO_TRIES; // (this folder's fault, not the site's)
            }
        }
    }
}

impl Updates {
    /// Starts the server again, the new files in place and this one stopped, with the same options.
    /// Linux: this process becomes it (a service manager sees one program). Windows: this one stays
    /// to wait for it, handing on what's typed, so the terminal or service that started it keeps
    /// it; its next restart is this one's to do.
    pub fn relaunch(program: &Path, console: Option<Receiver<String>>) -> ! {
        let mut cmd = Command::new(program);
        cmd.args(std::env::args_os().skip(1));
        #[cfg(unix)]
        {
            use std::os::unix::process::CommandExt;
            drop(console);
            let e = cmd.exec();
            log(&format!("updates: couldn't start {} again: {e}", program.display()));
            std::process::exit(1)
        }
        #[cfg(not(unix))]
        {
            if std::env::var_os(WAITED_FOR).is_some() {
                std::process::exit(RESTART);
            }
            cmd.env(WAITED_FOR, "1").stdin(Stdio::piped());
            super::admin::close_log(); // (the new server's to write and rotate)
            let mut console = console;
            loop {
                let mut child = match cmd.spawn() {
                    Ok(c) => c,
                    Err(e) => {
                        eprintln!("imoq_mmo: couldn't start {} again: {e}", program.display());
                        std::process::exit(1)
                    }
                };
                let mut to = child.stdin.take();
                let code = loop {
                    if let Ok(Some(s)) = child.try_wait() {
                        break s.code().unwrap_or(1);
                    }
                    use std::sync::mpsc::RecvTimeoutError::*;
                    match console.as_ref().map(|c| c.recv_timeout(Duration::from_millis(100))) {
                        Some(Ok(line)) => {
                            use std::io::Write;
                            let _ = to.as_mut().map(|t| t.write_all(line.as_bytes()));
                        }
                        Some(Err(Disconnected)) => {
                            console = None; // (the input ended: the new server's too)
                            to = None;
                        }
                        Some(Err(Timeout)) => {}
                        None => std::thread::sleep(Duration::from_millis(100)),
                    }
                };
                if code != RESTART {
                    std::process::exit(code);
                }
            }
        }
    }

    /// A stop's countdown is an update's.
    pub fn counting(&self) -> bool {
        self.counting
    }

    pub fn program(&self) -> PathBuf {
        self.program.clone()
    }
}
