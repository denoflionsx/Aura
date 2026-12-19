//! Who may sign in to the admin panel from anywhere (panel.rs; docs/mmo-admins.md "Admins' own
//! logins"): a name, a password of their own and the six digits of their authenticator app. The
//! server's owner invites each with a code that works once; that code lets them choose the
//! password and takes their app's secret in.
//!
//! Passwords are kept as PBKDF2-HMAC-SHA256, invites as a hash. A code of the app's works once.

use super::store::{err, now, Store};
use super::*;
use rusqlite::{params, OptionalExtension};
use sha2::{Digest, Sha256};
use std::collections::HashMap;
use std::net::IpAddr;
use std::sync::Mutex;

pub const SCHEMA: &str = "
    CREATE TABLE IF NOT EXISTS panel_logins (lower TEXT PRIMARY KEY, name TEXT NOT NULL, since INTEGER NOT NULL, seen INTEGER NOT NULL,
        salt TEXT NOT NULL, pass TEXT NOT NULL, totp TEXT NOT NULL, step INTEGER NOT NULL, gen TEXT NOT NULL, invite TEXT NOT NULL, until INTEGER NOT NULL) WITHOUT ROWID;
";

/// The console's invites go here, not into its log (which may be shown around).
pub const INVITE_FILE: &str = "panel-invite.txt";
const INVITE_HOURS: i64 = 24;
pub const PASSWORD_LEAST: usize = 12;
const PASSWORD_MOST: usize = 200;
#[cfg(not(test))]
const ROUNDS: u32 = 600_000;
#[cfg(test)]
const ROUNDS: u32 = 1_000; // (a debug build's hashing is slow)

/// `N` bytes from the system's generator.
pub fn random<const N: usize>() -> [u8; N] {
    let mut b = [0u8; N];
    getrandom::fill(&mut b).expect("the system has no random numbers");
    b
}

fn sha_hex(text: &str) -> String {
    hex(&Sha256::digest(text.as_bytes()))
}

/// HMAC's two key pads (64-byte blocks both here).
fn pads(key: &[u8]) -> [[u8; 64]; 2] {
    [0x36u8, 0x5c].map(|x| std::array::from_fn(|i| key.get(i).copied().unwrap_or(0) ^ x))
}

/// PBKDF2-HMAC-SHA256, one block (32 bytes).
fn pbkdf2(password: &[u8], salt: &[u8], rounds: u32) -> [u8; 32] {
    let short: [u8; 32] = Sha256::digest(password).into();
    let [inner, outer] = pads(if password.len() > 64 { &short } else { password }).map(|p| Sha256::new().chain_update(p));
    let mac = |m: &[u8]| -> [u8; 32] { outer.clone().chain_update(inner.clone().chain_update(m).finalize()).finalize().into() };
    let mut u = mac(&[salt, &1u32.to_be_bytes()].concat());
    let mut out = u;
    for _ in 1..rounds {
        u = mac(&u);
        out.iter_mut().zip(u).for_each(|(o, u)| *o ^= u);
    }
    out
}

/// The app's six digits for a 30 second step (RFC 6238, SHA-1 as every app has it).
pub fn digits(secret: &[u8], step: i64) -> String {
    let [inner, outer] = pads(secret);
    let h = imoq_net::sha1(&[&outer[..], &imoq_net::sha1(&[&inner[..], &step.to_be_bytes()].concat())].concat());
    let at = (h[19] & 15) as usize;
    let n = u32::from_be_bytes([h[at] & 0x7f, h[at + 1], h[at + 2], h[at + 3]]);
    format!("{:06}", n % 1_000_000)
}

/// The step whose digits these are: now, or one to either side (clocks differ).
fn step_of(secret: &[u8], typed: &str) -> Option<i64> {
    let typed: String = typed.chars().filter(|c| !c.is_whitespace()).collect();
    let t = now() / 30;
    (t - 1..=t + 1).find(|&s| same(&digits(secret, s), &typed))
}

/// Compared in a time that says nothing of where they differ.
pub fn same(a: &str, b: &str) -> bool {
    Sha256::digest(a.as_bytes()) == Sha256::digest(b.as_bytes())
}

/// As the apps take a secret typed in.
pub fn base32(b: &[u8]) -> String {
    let bits: Vec<u8> = b.iter().flat_map(|x| (0..8).rev().map(move |i| x >> i & 1)).collect();
    bits.chunks(5).map(|c| b"ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"[(0..5).fold(0, |n, i| n << 1 | c.get(i).copied().unwrap_or(0)) as usize] as char).collect()
}

/// An admin's login as it's kept.
#[derive(Clone, Default)]
pub struct Login {
    pub name: String,
    salt: String,
    pass: String,
    totp: String,
    step: i64,
    /// Changes with each set-up: sign-ins from before one end.
    pub gen: String,
}

/// One for the owner's list.
pub struct Listed {
    pub name: String,
    pub since: i64,
    pub seen: i64,
    /// Whether they've set it up; else whether their invite still works.
    pub ready: bool,
    pub invited: bool,
}

/// What a finished set-up keeps.
pub struct SetUp {
    pub name: String,
    invite: String,
    salt: String,
    pass: String,
    totp: String,
    step: i64,
}

fn clean_invite(typed: &str) -> String {
    typed.chars().filter(|c| c.is_ascii_alphanumeric()).map(|c| c.to_ascii_uppercase()).collect()
}

impl Store {
    /// A code that lets `name` set their login up, good for a day. One they had stops working now.
    pub fn invite_login(&self, name: &str) -> Result<String, String> {
        if !(2..=24).contains(&name.len()) || !name.chars().all(|c| c.is_ascii_alphanumeric() || c == '-' || c == '_') {
            return Err("a login's name is 2 to 24 letters, digits, - or _".into());
        }
        const LETTERS: &[u8; 32] = b"ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // (32: no letter likelier)
        let code: String = random::<20>().iter().map(|b| LETTERS[(b & 31) as usize] as char).collect();
        self.db
            .execute(
                "INSERT OR REPLACE INTO panel_logins VALUES (?1, ?2, ?3, 0, '', '', '', 0, '', ?4, ?5)",
                params![name.to_lowercase(), name, now(), sha_hex(&code), now() + INVITE_HOURS * 3600],
            )
            .map_err(|e| e.to_string())?;
        Ok(code.as_bytes().chunks(5).map(|c| String::from_utf8_lossy(c).into_owned()).collect::<Vec<_>>().join("-"))
    }

    pub fn remove_login(&self, name: &str) -> Result<(), String> {
        match self.db.execute("DELETE FROM panel_logins WHERE lower = ?1", [name.to_lowercase()]) {
            Ok(0) => Err(format!("no panel login {name}")),
            Ok(_) => Ok(()),
            Err(e) => Err(e.to_string()),
        }
    }

    pub fn logins(&self) -> Vec<Listed> {
        let Ok(mut st) = self.db.prepare("SELECT name, since, seen, pass != '', until > ?1 FROM panel_logins ORDER BY lower") else { return Vec::new() };
        st.query_map([now()], |r| Ok(Listed { name: r.get(0)?, since: r.get(1)?, seen: r.get(2)?, ready: r.get(3)?, invited: r.get(4)? })).map(|l| l.flatten().collect()).unwrap_or_default()
    }

    /// The login of that name, once it's set up.
    pub fn login(&self, name: &str) -> Option<Login> {
        self.db
            .query_row("SELECT name, salt, pass, totp, step, gen FROM panel_logins WHERE lower = ?1 AND pass != ''", [name.to_lowercase()], |r| {
                Ok(Login { name: r.get(0)?, salt: r.get(1)?, pass: r.get(2)?, totp: r.get(3)?, step: r.get(4)?, gen: r.get(5)? })
            })
            .ok()
    }

    /// Whose invite a typed code is, if it still works.
    pub fn invited(&self, typed: &str) -> Option<String> {
        self.db.query_row("SELECT name FROM panel_logins WHERE invite = ?1 AND until > ?2", params![sha_hex(&clean_invite(typed)), now()], |r| r.get(0)).optional().ok()?
    }

    /// Keeps a set-up, and uses the invite up: false when it was already.
    pub fn set_login_up(&self, s: &SetUp) -> std::io::Result<bool> {
        self.db
            .execute(
                "UPDATE panel_logins SET salt = ?3, pass = ?4, totp = ?5, step = ?6, gen = ?7, invite = '', until = 0, seen = ?8 WHERE lower = ?1 AND invite = ?2 AND until > ?8",
                params![s.name.to_lowercase(), s.invite, s.salt, s.pass, s.totp, s.step, hex(&random::<16>()), now()],
            )
            .map(|n| n == 1)
            .map_err(err)
    }

    /// A sign-in with an app's code: false when that code, or a later one, was used before.
    pub fn use_step(&self, l: &Login, step: i64) -> std::io::Result<bool> {
        self.db
            .execute("UPDATE panel_logins SET step = ?3, seen = ?4 WHERE lower = ?1 AND gen = ?2 AND step < ?3", params![l.name.to_lowercase(), l.gen, step, now()])
            .map(|n| n == 1)
            .map_err(err)
    }
}

/// Wrong tries lately, by who made them and at whose login.
#[derive(Default)]
struct Tries(HashMap<String, Vec<Instant>>);

const TRIES_FOR: Duration = Duration::from_secs(15 * 60);
const TRIES_FROM: usize = 10;
const TRIES_AT: usize = 20;

impl Tries {
    /// Counts a try under each key before it's judged; false (and not counted) past a limit.
    fn begin(&mut self, keys: &[(String, usize)], at: Instant) -> bool {
        self.0.retain(|_, l| {
            l.retain(|t| at.saturating_duration_since(*t) < TRIES_FOR);
            !l.is_empty()
        });
        if keys.iter().any(|(k, most)| self.0.get(k).is_some_and(|l| l.len() >= *most)) {
            return false;
        }
        for (k, _) in keys {
            self.0.entry(k.clone()).or_default().push(at);
        }
        true
    }

    /// It was right: not a wrong try.
    fn right(&mut self, keys: &[(String, usize)]) {
        for (k, _) in keys {
            if let Some(l) = self.0.get_mut(k) {
                l.pop();
            }
        }
    }
}

/// Signing in, as the panel's request threads share it.
#[derive(Default)]
pub struct Gate {
    tries: Mutex<Tries>,
    /// One password at a time: a flood of sign-ins takes one core, not all.
    hashing: Mutex<()>,
    /// The app secrets offered to those setting up, by their invite's hash.
    offered: Mutex<HashMap<String, [u8; 20]>>,
}

const TOO_MANY: &str = "Too many wrong tries. Wait 15 minutes.";

/// Who a request is from, for the count of tries: an IPv6 network is one.
fn from_key(ip: IpAddr) -> String {
    match ip.to_canonical() {
        IpAddr::V4(a) => format!("from {a}"),
        IpAddr::V6(a) => format!("from {:x?}", &a.segments()[..4]),
    }
}

fn locked<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}

impl Gate {
    fn hash(&self, password: &str, salt: &[u8]) -> String {
        let _one = locked(&self.hashing);
        hex(&pbkdf2(password.as_bytes(), salt, ROUNDS))
    }

    /// Judges a sign-in: the login and the step its code is of (`Store::use_step` next).
    pub fn sign_in(&self, store: &Store, ip: IpAddr, name: &str, password: &str, code: &str) -> Result<(Login, i64), &'static str> {
        let name: String = name.trim().chars().take(24).collect();
        let keys = [(from_key(ip), TRIES_FROM), (format!("at {}", name.to_lowercase()), TRIES_AT)];
        if !locked(&self.tries).begin(&keys, Instant::now()) {
            return Err(TOO_MANY);
        }
        // (a name nobody has takes as long, and gets the same answer)
        let l = store.login(&name);
        let kept = l.clone().unwrap_or_default();
        let hashed = self.hash(&password.chars().take(PASSWORD_MOST).collect::<String>(), &unhex(&kept.salt).unwrap_or_default());
        let step = unhex(&kept.totp).and_then(|t| step_of(&t, code));
        match (l, step) {
            (Some(l), Some(step)) if same(&hashed, &l.pass) && step > l.step => {
                locked(&self.tries).right(&keys);
                Ok((l, step))
            }
            _ => Err("The name, password or code is wrong. Each code works once."),
        }
    }

    /// Whose invite it is, and the secret for their app (the same one until they finish).
    pub fn open_invite(&self, store: &Store, ip: IpAddr, code: &str) -> Result<(String, [u8; 20]), &'static str> {
        let keys = [(from_key(ip), TRIES_FROM)];
        if !locked(&self.tries).begin(&keys, Instant::now()) {
            return Err(TOO_MANY);
        }
        let name = store.invited(code).ok_or("That invite doesn't work. It may be used, or more than a day old.")?;
        locked(&self.tries).right(&keys);
        let secret = *locked(&self.offered).entry(sha_hex(&clean_invite(code))).or_insert_with(random);
        Ok((name, secret))
    }

    /// A set-up judged: what's to be kept (`Store::set_login_up` next).
    pub fn set_up(&self, store: &Store, ip: IpAddr, invite: &str, password: &str, code: &str) -> Result<SetUp, &'static str> {
        let (name, secret) = self.open_invite(store, ip, invite)?;
        let n = password.chars().count();
        if !(PASSWORD_LEAST..=PASSWORD_MOST).contains(&n) {
            return Err("The password needs 12 characters or more.");
        }
        if password.to_lowercase().contains(&name.to_lowercase()) {
            return Err("The password can't have your name in it.");
        }
        let step = step_of(&secret, code).ok_or("The code from the app is wrong. Check that your phone's clock is right.")?;
        let salt: [u8; 16] = random();
        Ok(SetUp { name, invite: sha_hex(&clean_invite(invite)), salt: hex(&salt), pass: self.hash(password, &salt), totp: hex(&secret), step })
    }

    /// It's kept: its app secret isn't offered any more.
    pub fn set_up_done(&self, invite: &str) {
        locked(&self.offered).remove(&sha_hex(&clean_invite(invite)));
    }
}

impl Server {
    /// The console's commands for the panel's logins; false when `cmd` isn't one.
    pub(super) fn login_command(&mut self, cmd: &str, rest: &str) -> bool {
        match cmd {
            "panel-admins" => {
                for l in self.store.logins() {
                    let state = if l.ready { format!("last signed in {}", admin::utc_stamp(l.seen.max(0) as u64)) } else if l.invited { "invited".into() } else { "its invite ran out".into() };
                    log(&format!("{}: {state}", l.name));
                }
                log("panel-admins: panel-invite NAME adds one (or starts one over), panel-remove NAME takes one away");
            }
            "panel-invite" if !rest.is_empty() => {
                let path = self.args.data.join(INVITE_FILE);
                let done = self.store.invite_login(rest).and_then(|code| panel::write_secret(&path, &format!("{rest}: {code}\n")));
                match done {
                    Ok(()) => {
                        self.store.record(&roles::By::console(), &format!("panel-invite {rest}"));
                        log(&format!("{rest}'s invite is in {} (not here: logs get around). It works once, for a day", path.display()));
                    }
                    Err(e) => log(&format!("console: {e}")),
                }
            }
            "panel-remove" if !rest.is_empty() => match self.store.remove_login(rest) {
                Ok(()) => {
                    self.store.record(&roles::By::console(), &format!("panel-remove {rest}"));
                    log(&format!("{rest} can't sign in to the panel any more"));
                }
                Err(e) => log(&format!("console: {e}")),
            },
            "panel-invite" | "panel-remove" => log(&format!("console: {cmd} NAME")),
            _ => return false,
        }
        true
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn hashes_and_codes_are_the_standards() {
        // RFC 7914 section 11 (PBKDF2-HMAC-SHA256), RFC 6238 appendix B (SHA-1; its last 6 digits), RFC 4648
        assert_eq!(hex(&pbkdf2(b"passwd", b"salt", 1)), "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc");
        assert_eq!(hex(&pbkdf2(b"Password", b"NaCl", 80000)), "4ddcd8f60b98be21830cee5ef22701f9641a4418d04c0414aeff08876b34ab56");
        let k = b"12345678901234567890";
        for (t, want) in [(59, "287082"), (1111111109, "081804"), (1234567890, "005924"), (2000000000, "279037")] {
            assert_eq!(digits(k, t / 30), want);
        }
        assert_eq!((base32(b"foobar"), base32(b"foob")), ("MZXW6YTBOI".into(), "MZXW6YQ".into()));
    }

    #[test]
    fn a_login_is_set_up_once_and_its_codes_work_once() {
        let dir = std::env::temp_dir().join(format!("imoq_logins_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let s = Store::open(&dir).unwrap();
        let g = Gate::default();
        let ip: IpAddr = "203.0.113.5".parse().unwrap();
        assert!(["", "x", "a b", "<b>", "M\u{ed}a"].iter().all(|n| s.invite_login(n).is_err()));
        let code = s.invite_login("Mia").unwrap();
        assert!(g.open_invite(&s, ip, "AAAAA-AAAAA-AAAAA-AAAAA").is_err());
        let (name, secret) = g.open_invite(&s, ip, &code.to_lowercase()).unwrap();
        assert_eq!((name.as_str(), g.open_invite(&s, ip, &code).unwrap().1), ("Mia", secret));
        let t = now() / 30;
        let otp = |d: i64| digits(&secret, t + d);
        assert!(g.sign_in(&s, ip, "Mia", "", &otp(0)).is_err(), "not set up");
        assert!(g.set_up(&s, ip, &code, "short", &otp(0)).is_err());
        assert!(g.set_up(&s, ip, &code, "the mia password", &otp(0)).is_err());
        assert!(g.set_up(&s, ip, &code, "correct horse battery", "000000x").is_err());
        let up = g.set_up(&s, ip, &code, "correct horse battery", &otp(-1)).unwrap();
        assert!(s.set_login_up(&up).unwrap() && !s.set_login_up(&up).unwrap(), "an invite works once");
        assert!(g.open_invite(&s, ip, &code).is_err());
        // the password is nowhere as typed
        let l = s.login("MIA").unwrap();
        assert!(l.pass.len() == 64 && l.salt.len() == 32);
        for (n, p, c) in [("Mia", "correct horse batterY", otp(0)), ("Elk", "correct horse battery", otp(0)), ("Mia", "correct horse battery", otp(-1)), ("Mia", "correct horse battery", otp(60))] {
            assert!(g.sign_in(&s, ip, n, p, &c).is_err(), "{n} {p}");
        }
        let (l, step) = g.sign_in(&s, ip, "mia", "correct horse battery", &otp(0)).unwrap();
        assert!(s.use_step(&l, step).unwrap() && !s.use_step(&l, step).unwrap(), "a code works once");
        assert!(g.sign_in(&s, ip, "mia", "correct horse battery", &otp(0)).is_err());
        // invited anew: the old password is nothing at once
        s.invite_login("mia").unwrap();
        assert!(s.login("Mia").is_none() && !s.use_step(&l, step + 9).unwrap());
        assert!(s.remove_login("Mia").is_ok() && s.remove_login("Mia").is_err());
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn wrong_tries_run_out() {
        let mut t = Tries::default();
        let at = Instant::now();
        let k = |ip: u8| [(from_key(IpAddr::from([203, 0, 113, ip])), TRIES_FROM), ("at mia".to_string(), TRIES_AT)];
        assert!((0..TRIES_FROM).all(|_| t.begin(&k(1), at)) && !t.begin(&k(1), at));
        // from elsewhere still, until there are too many at the one login
        assert!((0..TRIES_AT - TRIES_FROM).all(|_| t.begin(&k(2), at)) && !t.begin(&k(3), at));
        assert!(t.begin(&k(1), at + TRIES_FOR), "and they pass");
        t.right(&k(1));
        assert!(t.0.values().all(|l| l.is_empty()));
        assert_eq!(from_key("2001:db8:1:2::1".parse().unwrap()), from_key("2001:db8:1:2:ffff::9".parse().unwrap()));
        assert_eq!(from_key("::ffff:203.0.113.1".parse().unwrap()), k(1)[0].0);
    }
}
