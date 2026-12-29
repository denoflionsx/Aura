//! The admin panel (docs/mmo-admins.md, "The admin panel"): a web page this server serves on a
//! port of its own (`--panel-port`; off without it, and this machine's alone unless
//! `--panel-bind` says more), for the accounts and characters kept here and the places it runs.
//!
//! Its requests are answered on threads of their own. What the database knows they read through a
//! read-only connection, so a long list never holds the game's frames up; what only the running
//! server knows (who is on, the places), and everything that changes something, they ask of the
//! server's loop (`Ask`), which answers once a frame. What's done goes through the same code as the
//! console's commands and into the staff's record.
//!
//! The owner's key opens it (`panel-key.txt` in the data folder, made once), from this machine
//! only; admins sign in from anywhere with a login of their own (logins.rs), over https, which a
//! web server in front adds. An account's whole id is never
//! sent: it may be a device's key, which plays its characters (`public_id`).

use super::logins::{self, Gate, Login};
use super::accounts::{backups, short, slot_key, split_key, Deleted, SLOTS};
use super::roles::{self, By, Role, Target};
use super::*;
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::collections::{HashMap, HashSet};
use std::io::Read;
use std::net::{IpAddr, SocketAddr, TcpListener, TcpStream};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::mpsc::{Receiver, Sender, SyncSender};
use std::sync::Mutex;

/// The key's file in the data folder (backups leave it out).
pub const KEY_FILE: &str = "panel-key.txt";
/// A key the owner chose themselves must be at least this long.
const KEY_LEAST: usize = 16;
/// How long a sign-in lasts.
const SESSION: Duration = Duration::from_secs(12 * 3600);
/// Requests answered at once; more are turned away.
const THREADS: usize = 16;
const HEAD_MOST: usize = 16 * 1024;
const BODY_MOST: usize = 16 * 1024;
/// Requests the loop answers in one frame.
const ASKS_A_FRAME: usize = 8;
/// Accounts on a page of the list.
const PAGE: usize = 50;

const HTML: &str = include_str!("panel/panel.html");
const CSS: &str = include_str!("panel/panel.css");
const JS: &str = include_str!("panel/panel.js");

/// A request for the server's loop, and where its answer goes.
pub struct Ask {
    what: What,
    reply: SyncSender<Result<Value, String>>,
}

enum What {
    /// The server, its players and places; one place with all that's in it.
    Live(Option<String>),
    /// Something to do (`Server::panel_do`), and whose login asks (None: the owner's key).
    Do(Value, Option<String>),
    /// A sign-in judged right, to be kept: the login, its code's step, the address it's from.
    SignIn(Login, i64, IpAddr),
    SetUp(logins::SetUp, IpAddr),
}

/// The listener, while the server runs.
pub struct Panel {
    asks: Receiver<Ask>,
    stop: Arc<AtomicBool>,
    listener: Option<std::thread::JoinHandle<()>>,
    pub at: SocketAddr,
}

impl Drop for Panel {
    fn drop(&mut self) {
        // (the port is free when this returns: a restarted server takes it)
        self.stop.store(true, Ordering::SeqCst);
        if let Some(l) = self.listener.take() {
            let _ = l.join();
        }
    }
}

/// What the request threads share.
struct Shared {
    asks: Mutex<Sender<Ask>>,
    data: PathBuf,
    tables: Arc<Tables>,
    key: [u8; 32],
    sessions: Mutex<HashMap<String, Session>>,
    gate: Gate,
    busy: AtomicUsize,
}

#[derive(Clone)]
struct Session {
    until: Instant,
    /// The login's name and set-up (None: the owner's key).
    who: Option<(String, String)>,
}

fn sha(text: &[u8]) -> [u8; 32] {
    Sha256::digest(text).into()
}

/// 256 bits nobody can guess.
fn secret() -> String {
    hex(&logins::random::<32>())
}

/// A file only the server's user reads.
pub fn write_secret(path: &Path, text: &str) -> Result<(), String> {
    let mut o = std::fs::OpenOptions::new();
    o.write(true).create(true).truncate(true);
    #[cfg(unix)]
    {
        use std::os::unix::fs::OpenOptionsExt;
        o.mode(0o600);
    }
    o.open(path).and_then(|mut f| f.write_all(text.as_bytes())).map_err(|e| format!("{}: {e}", path.display()))
}

/// An account's id for the panel: says nothing of the account's own, which may open it.
pub fn public_id(account: &str) -> String {
    hex(&sha(format!("panel account {account}").as_bytes())[..12])
}

/// The panel's key: the file's, made the first time.
fn key_of(data: &Path) -> Result<String, String> {
    let path = data.join(KEY_FILE);
    match std::fs::read_to_string(&path) {
        Ok(t) if t.trim().len() >= KEY_LEAST => return Ok(t.trim().to_string()),
        Ok(t) if !t.trim().is_empty() => return Err(format!("the key in {} is shorter than {KEY_LEAST} characters: choose a longer one, or delete the file for a new one", path.display())),
        Err(e) if e.kind() != std::io::ErrorKind::NotFound => return Err(format!("{}: {e}", path.display())),
        _ => {}
    }
    let key = secret()[..40].to_string();
    write_secret(&path, &format!("{key}\n"))?;
    Ok(key)
}

impl Panel {
    pub fn start(at: SocketAddr, data: &Path, tables: Arc<Tables>) -> Result<Panel, String> {
        let key = key_of(data)?;
        let listener = TcpListener::bind(at).map_err(|e| format!("can't listen on {at}: {e}"))?;
        listener.set_nonblocking(true).map_err(|e| e.to_string())?;
        let at = listener.local_addr().map_err(|e| e.to_string())?;
        let (tx, asks) = std::sync::mpsc::channel();
        let stop = Arc::new(AtomicBool::new(false));
        let shared = Arc::new(Shared { asks: Mutex::new(tx), data: data.to_path_buf(), tables, key: sha(key.as_bytes()), sessions: Mutex::default(), gate: Gate::default(), busy: AtomicUsize::new(0) });
        let stopped = stop.clone();
        let thread = std::thread::Builder::new()
            .name("panel".into())
            .spawn(move || {
                while !stopped.load(Ordering::SeqCst) {
                    let Ok((s, from)) = listener.accept() else {
                        std::thread::sleep(Duration::from_millis(20));
                        continue;
                    };
                    if shared.busy.fetch_add(1, Ordering::SeqCst) >= THREADS {
                        shared.busy.fetch_sub(1, Ordering::SeqCst);
                        continue; // (closed)
                    }
                    let sh = shared.clone();
                    std::thread::spawn(move || {
                        struct Done(Arc<Shared>);
                        impl Drop for Done {
                            fn drop(&mut self) {
                                self.0.busy.fetch_sub(1, Ordering::SeqCst);
                            }
                        }
                        let done = Done(sh);
                        serve(&done.0, s, from.ip());
                    });
                }
            })
            .map_err(|e| e.to_string())?;
        Ok(Panel { asks, stop, listener: Some(thread), at })
    }
}

// ---- HTTP ----

struct Request {
    method: String,
    path: String,
    query: HashMap<String, String>,
    head: HashMap<String, String>,
    body: Vec<u8>,
    /// The connection's other end: the player's, or a proxy's.
    from: IpAddr,
}

/// Whether a host as a header has it (`127.0.0.1:47270`) is this machine, or one on its network.
fn near(host: &str, network: bool) -> bool {
    let name = host.strip_prefix('[').and_then(|h| h.split(']').next()).unwrap_or_else(|| host.rsplit_once(':').map_or(host, |h| h.0));
    name.eq_ignore_ascii_case("localhost")
        || name.parse::<IpAddr>().is_ok_and(|ip| match ip.to_canonical() {
            ip if ip.is_loopback() => true,
            IpAddr::V4(a) => network && (a.is_private() || a.is_link_local()),
            IpAddr::V6(a) => network && (a.is_unique_local() || a.is_unicast_link_local()),
        })
}

impl Request {
    /// The page's own address, as the browser says it: scheme, host.
    fn origin(&self) -> Option<(&str, &str)> {
        self.head.get("origin")?.split_once("://")
    }

    /// Who asks: a proxy on this machine says whom it asks for (the last it names: the ones before
    /// are the asker's own word).
    fn client(&self) -> IpAddr {
        let told = || self.head.get("x-forwarded-for")?.rsplit(',').next()?.trim().parse().ok();
        Some(self.from.to_canonical()).filter(|ip| !ip.is_loopback()).or_else(told).unwrap_or(self.from)
    }

    /// Asked on this machine itself (or through a tunnel to it), not through a proxy: the owner's
    /// key works.
    fn local(&self) -> bool {
        self.from.to_canonical().is_loopback()
            && !self.head.keys().any(|k| k.starts_with("x-forwarded") || k == "forwarded" || k == "x-real-ip" || k == "via")
            && self.head.get("host").is_none_or(|h| near(h, false))
            && (self.head.get("origin").is_none() || self.origin().is_some_and(|o| near(o.1, false)))
    }

    fn https(&self) -> bool {
        self.origin().is_some_and(|o| o.0 == "https")
    }

    /// A password may come this way: over https, or without leaving the machine or its network.
    fn private(&self) -> bool {
        self.https() || self.origin().is_some_and(|o| near(o.1, true))
    }
}

struct Answer {
    status: &'static str,
    kind: &'static str,
    body: Vec<u8>,
    cookie: Option<String>,
}

impl Answer {
    fn json(status: &'static str, v: &Value) -> Answer {
        Answer { status, kind: "application/json", body: v.to_string().into_bytes(), cookie: None }
    }
    fn fail(status: &'static str, why: &str) -> Answer {
        Answer::json(status, &json!({ "error": why }))
    }
    fn file(kind: &'static str, text: &str) -> Answer {
        Answer { status: "200 OK", kind, body: text.as_bytes().to_vec(), cookie: None }
    }
}

fn unescape(s: &str) -> String {
    let b = s.as_bytes();
    let (mut out, mut i) = (Vec::new(), 0);
    while i < b.len() {
        let coded = (b[i] == b'%').then(|| b.get(i + 1..i + 3)).flatten().and_then(|h| std::str::from_utf8(h).ok()).and_then(|h| u8::from_str_radix(h, 16).ok());
        match coded {
            Some(c) => {
                out.push(c);
                i += 3;
            }
            None => {
                out.push(if b[i] == b'+' { b' ' } else { b[i] });
                i += 1;
            }
        }
    }
    String::from_utf8_lossy(&out).into_owned()
}

/// One request, within ten seconds and the sizes allowed.
fn read_request(s: &mut TcpStream, from: IpAddr) -> Option<Request> {
    let until = Instant::now() + Duration::from_secs(10);
    let mut buf = Vec::new();
    let mut more = |buf: &mut Vec<u8>| -> Option<()> {
        let left = until.checked_duration_since(Instant::now()).filter(|d| !d.is_zero())?;
        s.set_read_timeout(Some(left)).ok()?;
        let mut b = [0u8; 4096];
        let n = s.read(&mut b).ok().filter(|&n| n > 0)?;
        buf.extend_from_slice(&b[..n]);
        Some(())
    };
    let end = loop {
        if let Some(i) = buf.windows(4).position(|w| w == b"\r\n\r\n") {
            break i;
        }
        if buf.len() > HEAD_MOST {
            return None;
        }
        more(&mut buf)?;
    };
    let text = String::from_utf8_lossy(&buf[..end]).into_owned();
    let mut lines = text.split("\r\n");
    let mut first = lines.next()?.split(' ');
    let (method, target) = (first.next()?.to_string(), first.next()?.to_string());
    let head: HashMap<String, String> = lines.filter_map(|l| l.split_once(':')).map(|(k, v)| (k.trim().to_ascii_lowercase(), v.trim().to_string())).collect();
    let size: usize = head.get("content-length").map_or(Some(0), |n| n.parse().ok())?;
    if size > BODY_MOST {
        return None;
    }
    let mut body = buf.split_off(end + 4);
    while body.len() < size {
        more(&mut body)?;
    }
    body.truncate(size);
    let (path, query) = target.split_once('?').unwrap_or((&target, ""));
    let query = query.split('&').filter_map(|p| p.split_once('=')).map(|(k, v)| (unescape(k), unescape(v))).collect();
    Some(Request { method, path: path.to_string(), query, head, body, from })
}

fn serve(sh: &Shared, mut s: TcpStream, from: IpAddr) {
    if s.set_nonblocking(false).is_err() {
        return;
    }
    let _ = s.set_write_timeout(Some(Duration::from_secs(10)));
    let Some(r) = read_request(&mut s, from) else { return };
    let a = answer(sh, &r);
    let cookie = a.cookie.map_or(String::new(), |c| format!("Set-Cookie: {c}\r\n"));
    let head = format!(
        "HTTP/1.1 {}\r\nContent-Type: {}; charset=utf-8\r\nContent-Length: {}\r\nConnection: close\r\nCache-Control: no-store\r\n\
         X-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n\
         Content-Security-Policy: default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; img-src data:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n{cookie}\r\n",
        a.status,
        a.kind,
        a.body.len()
    );
    let _ = s.write_all(head.as_bytes()).and_then(|_| if r.method == "HEAD" { Ok(()) } else { s.write_all(&a.body) });
}

const COOKIE: &str = "aura_panel";

impl Shared {
    /// The request's sign-in: its token, and whose login (None: the owner's).
    fn session(&self, r: &Request) -> Option<(String, Option<String>)> {
        let t = r.head.get("cookie")?.split(';').filter_map(|c| c.trim().split_once('=')).find(|c| c.0 == COOKIE)?.1.to_string();
        let s = {
            let mut all = self.sessions.lock().unwrap_or_else(|e| e.into_inner());
            all.retain(|_, s| s.until > Instant::now());
            all.get(&t).cloned()?
        };
        let Some((name, gen)) = s.who else {
            return r.local().then_some((t, None));
        };
        // (a login taken away or started over ends what's signed in by it)
        let there = self.store().ok()?.login(&name).is_some_and(|l| l.gen == gen);
        there.then_some((t, Some(name)))
    }

    /// Signed in: the answer with its cookie.
    fn sign_in(&self, r: &Request, who: Option<(String, String)>) -> Answer {
        let t = secret();
        self.sessions.lock().unwrap_or_else(|e| e.into_inner()).insert(t.clone(), Session { until: Instant::now() + SESSION, who });
        let secure = if r.https() { "; Secure" } else { "" };
        let mut a = Answer::json("200 OK", &json!({ "ok": true }));
        // (no Path: the folder the page is served under, also behind a proxy)
        a.cookie = Some(format!("{COOKIE}={t}; HttpOnly; SameSite=Strict; Max-Age={}{secure}", SESSION.as_secs()));
        a
    }

    /// What's asked without being signed in: signing in, and setting a login up.
    fn at_the_door(&self, r: &Request, body: &Value) -> Result<Answer, String> {
        let text = |k: &str| body[k].as_str().unwrap_or("");
        if r.path == "/api/login" && !body["key"].is_null() {
            // (the hashes compared, so how long it takes says nothing of the key)
            if !r.local() {
                return Err("The server's key works on its own machine only. Sign in with your name.".into());
            }
            if sha(text("key").trim().as_bytes()) != self.key {
                std::thread::sleep(Duration::from_millis(700));
                return Err("That isn't the key.".into());
            }
            return Ok(self.sign_in(r, None));
        }
        if !r.private() {
            return Err("Open this page over https to sign in.".into());
        }
        let (store, ip) = (self.store()?, r.client());
        match r.path.as_str() {
            "/api/login" => {
                let (l, step) = self.gate.sign_in(&store, ip, text("name"), text("password"), text("code"))?;
                let who = (l.name.clone(), l.gen.clone());
                self.ask(What::SignIn(l, step, ip))?;
                Ok(self.sign_in(r, Some(who)))
            }
            "/api/invite" => {
                let (name, secret) = self.gate.open_invite(&store, ip, text("invite"))?;
                let s = logins::base32(&secret);
                let link = format!("otpauth://totp/Aura%20server:{name}?secret={s}&issuer=Aura%20server");
                Ok(Answer::json("200 OK", &json!({ "name": name, "secret": s, "qr": crate::qr::rows(&link), "link": link })))
            }
            _ => {
                let up = self.gate.set_up(&store, ip, text("invite"), text("password"), text("code"))?;
                let name = up.name.clone();
                self.ask(What::SetUp(up, ip))?;
                self.gate.set_up_done(text("invite"));
                let l = self.store()?.login(&name).ok_or("the login wasn't kept")?;
                Ok(self.sign_in(r, Some((l.name, l.gen))))
            }
        }
    }

    /// Asks the server's loop, and waits for it.
    fn ask(&self, what: What) -> Result<Value, String> {
        let (reply, rx) = std::sync::mpsc::sync_channel(1);
        self.asks.lock().unwrap_or_else(|e| e.into_inner()).send(Ask { what, reply }).map_err(|_| "the server is stopping")?;
        rx.recv_timeout(Duration::from_secs(5)).map_err(|_| "the server didn't answer (its log may say why)")?
    }

    fn store(&self) -> Result<Store, String> {
        Store::open_to_read(&self.data).map_err(|e| format!("the database: {e}"))
    }
}

fn answer(sh: &Shared, r: &Request) -> Answer {
    let get = matches!(r.method.as_str(), "GET" | "HEAD");
    match r.path.as_str() {
        "/" if get => return Answer::file("text/html", HTML),
        "/panel.css" if get => return Answer::file("text/css", CSS),
        "/panel.js" if get => return Answer::file("text/javascript", JS),
        _ => {}
    }
    // (another site's page can't send this header here, so it can't have a signed-in browser act)
    if !get && !r.head.contains_key("x-aura-panel") {
        return Answer::fail("403 Forbidden", "not from the panel's own page");
    }
    let body: Value = if get { Value::Null } else { serde_json::from_slice(&r.body).unwrap_or(Value::Null) };
    if matches!(r.path.as_str(), "/api/login" | "/api/invite" | "/api/setup") && r.method == "POST" {
        return sh.at_the_door(r, &body).unwrap_or_else(|why| Answer::fail("401 Unauthorized", &why));
    }
    if r.path == "/api/hello" && get {
        return Answer::json("200 OK", &json!({ "local": r.local() }));
    }
    let Some((session, who)) = sh.session(r) else { return Answer::fail("401 Unauthorized", "Sign in first.") };
    let q = |k: &str| r.query.get(k).map(String::as_str).unwrap_or("");
    let done = match (r.method.as_str(), r.path.as_str()) {
        ("GET", "/api/live") => sh.ask(What::Live(r.query.get("place").cloned())).map(|mut v| {
            v["me"] = json!(who);
            v
        }),
        // (who may sign in is the owner's to see and change)
        ("GET", "/api/logins") if who.is_none() => sh.store().map(|s| {
            json!({ "logins": s.logins().iter().map(|l| json!({ "name": l.name, "since": l.since, "seen": l.seen, "ready": l.ready, "invited": l.invited })).collect::<Vec<_>>() })
        }),
        ("GET", "/api/accounts") => sh.store().map(|s| accounts(&s, q("find"), q("show"), q("page").parse().unwrap_or(0))),
        ("GET", "/api/account") => sh.store().and_then(|s| account(&s, q("id"))),
        ("GET", "/api/character") => sh.store().and_then(|s| character(&s, &sh.tables, &sh.data, q("id"), q("slot").parse().unwrap_or(0))),
        ("GET", "/api/deleted") => sh.store().map(|s| json!({ "deleted": s.deleted().iter().map(deleted).collect::<Vec<_>>(), "days": super::accounts::TRASH_DAYS })),
        ("GET", "/api/record") => sh.store().map(|s| json!({ "lines": s.recorded(300).into_iter().rev().collect::<Vec<_>>() })),
        ("GET", "/api/reports") => sh.store().map(|s| json!({ "waiting": s.reports(false).iter().map(report).collect::<Vec<_>>(), "closed": s.reports(true).iter().map(report).collect::<Vec<_>>() })),
        ("GET", "/api/items") => Ok(items(&sh.tables)),
        ("POST", "/api/do") => sh.ask(What::Do(body, who)),
        ("POST", "/api/logout") => {
            sh.sessions.lock().unwrap_or_else(|e| e.into_inner()).remove(&session);
            Ok(json!({ "ok": true }))
        }
        _ => return Answer::fail("404 Not Found", "nothing here"),
    };
    match done {
        Ok(v) => Answer::json("200 OK", &v),
        Err(why) => Answer::fail("400 Bad Request", &why),
    }
}

// ---- What the database knows (on a request's thread) ----

/// One account as the list has it.
#[derive(Default)]
struct Row {
    devices: i64,
    seen: i64,
    /// Its characters' keys and names.
    kept: Vec<(String, String)>,
}

impl Store {
    /// The database, to read: a connection of its own (WAL: the server goes on writing).
    fn open_to_read(data: &Path) -> std::io::Result<Store> {
        let path = data.join("mmo.db");
        let db = rusqlite::Connection::open_with_flags(&path, rusqlite::OpenFlags::SQLITE_OPEN_READ_ONLY).map_err(store::err)?;
        db.busy_timeout(Duration::from_secs(5)).map_err(store::err)?;
        Ok(Store { db, path })
    }

    fn rows(&self) -> BTreeMap<String, Row> {
        let mut all: BTreeMap<String, Row> = BTreeMap::new();
        if let Ok(mut st) = self.db.prepare("SELECT account, COUNT(*), MAX(seen) FROM devices GROUP BY account") {
            let l = st.query_map([], |r| Ok((r.get::<_, String>(0)?, r.get(1)?, r.get(2)?)));
            for (a, devices, seen) in l.into_iter().flatten().flatten() {
                all.insert(a, Row { devices, seen, kept: Vec::new() });
            }
        }
        let sql = "SELECT p.key, p.updated, COALESCE(n.name, '') FROM parts p LEFT JOIN names n ON n.key = p.key
                   WHERE p.part = 'save' AND p.value != '' AND p.key NOT LIKE 'trash-%' ORDER BY p.key";
        if let Ok(mut st) = self.db.prepare(sql) {
            let l = st.query_map([], |r| Ok((r.get::<_, String>(0)?, r.get::<_, i64>(1)?, r.get(2)?)));
            for (key, updated, name) in l.into_iter().flatten().flatten() {
                let row = all.entry(split_key(&key).0.to_string()).or_default();
                row.seen = row.seen.max(updated);
                row.kept.push((key, name));
            }
        }
        all
    }

    /// The account `public_id` stands for.
    pub(super) fn account_of(&self, id: &str) -> Option<String> {
        self.rows().into_keys().chain(self.deleted().into_iter().map(|d| d.account)).find(|a| public_id(a) == id)
    }
}

fn penalty(p: Option<roles::Penalty>) -> Value {
    p.map_or(Value::Null, |p| json!({ "lasts": p.lasts(), "why": p.why, "by": p.by }))
}

fn report(r: &super::safety::Report) -> Value {
    let id = |a: &str| super::safety::known(a).map(|_| public_id(a));
    json!({
        "number": r.id, "at": r.at, "by": r.by_name, "by_id": id(&r.by), "name": r.name, "id": id(&r.account), "why": r.why, "lines": r.lines,
        "done": r.done, "done_by": r.done_by,
    })
}

fn summary(s: &accounts::Summary, name: Option<String>) -> Value {
    json!({ "slot": s.slot, "name": name.unwrap_or_else(|| s.name.clone()), "level": s.level, "class": s.class(), "volume": s.volume, "saved": s.updated })
}

fn deleted(d: &Deleted) -> Value {
    json!({ "number": d.id, "id": public_id(&d.account), "account": short(&d.account), "slot": d.slot, "name": d.name, "at": d.deleted })
}

fn accounts(s: &Store, find: &str, show: &str, page: usize) -> Value {
    let find = find.trim().to_lowercase();
    let staff: HashMap<String, Role> = s.staff().into_iter().map(|x| (x.0, x.1)).collect();
    let [bans, mutes] = ["bans", "mutes"].map(|t| s.penalties(t, None).into_iter().map(|p| p.account).collect::<HashSet<String>>());
    let mut all: Vec<(String, Row)> = s
        .rows()
        .into_iter()
        .filter(|(a, r)| match show {
            "all" => true,
            "staff" => staff.contains_key(a),
            "banned" => bans.contains(a),
            "muted" => mutes.contains(a),
            _ => !r.kept.is_empty(),
        })
        .filter(|(a, r)| find.is_empty() || short(a).to_lowercase().starts_with(&find) || r.kept.iter().any(|k| k.1.to_lowercase().contains(&find)))
        .collect();
    all.sort_by_key(|x| std::cmp::Reverse(x.1.seen));
    let total = all.len();
    let list: Vec<Value> = all
        .iter()
        .skip(page.saturating_mul(PAGE))
        .take(PAGE)
        .map(|(a, r)| {
            let kept: Vec<Value> = r.kept.iter().filter_map(|(k, n)| Some(summary(&s.summary(k)?, Some(n.clone()).filter(|n| !n.is_empty())))).collect();
            json!({
                "id": public_id(a), "account": short(a), "devices": r.devices, "seen": r.seen, "characters": kept,
                "role": staff.get(a).copied().unwrap_or_default().id(), "banned": bans.contains(a), "muted": mutes.contains(a),
            })
        })
        .collect();
    json!({ "total": total, "page": page, "size": PAGE, "accounts": list })
}

fn account(s: &Store, id: &str) -> Result<Value, String> {
    let a = s.account_of(id).ok_or("no such account")?;
    let devices: Vec<Value> = s
        .db
        .prepare("SELECT added, seen FROM devices WHERE account = ?1 ORDER BY seen DESC")
        .and_then(|mut st| st.query_map([&a], |r| Ok(json!({ "since": r.get::<_, i64>(0)?, "seen": r.get::<_, i64>(1)? }))).map(|l| l.flatten().collect()))
        .map_err(|e| e.to_string())?;
    let slots: Vec<Value> = s.slots(&a).iter().map(|c| c.as_ref().map_or(Value::Null, |c| summary(c, s.name_of(&c.key)))).collect();
    Ok(json!({
        "id": id, "account": short(&a), "devices": devices, "slots": slots, "role": s.role(&a).id(),
        "ban": penalty(s.ban(&a)), "mute": penalty(s.mute(&a)),
        "discord": s.discord_of(&a).map(|l| json!({ "name": l.name, "id": l.user.to_string(), "since": l.since })),
        "deleted": s.deleted().iter().filter(|d| d.account == a).map(deleted).collect::<Vec<_>>(),
    }))
}

/// An item's name and code (categories as `item_in_tables`).
fn item_name(t: &Tables, c: i32, id: i32) -> Option<(String, String)> {
    let i = usize::try_from(id).ok()?;
    let e = &t.equipment;
    let gear = |l: &[imoq_data::Equipment]| l.get(i).map(|x| (x.name.clone(), x.code.clone()));
    let (name, code) = match c {
        0..=5 => e.weapon(c, id).map(|x| (x.name.clone(), x.code.clone())),
        6 => gear(&e.head),
        7 => gear(&e.body),
        8 => gear(&e.arm),
        9 => gear(&e.leg),
        10..=15 => t.items[c as usize - 10].get(i).map(|x| (x.name.clone(), x.code.clone())),
        _ => None,
    }?;
    Some((name.filter(|n| !n.is_empty())?, code.unwrap_or_default()))
}

/// Everything `give` can give.
fn items(t: &Tables) -> Value {
    let all: Vec<Value> = (0..16u8)
        .flat_map(|c| (0..400u16).map(move |i| (c, i)))
        .chain(t.equipment.added.weapons.keys().map(|&(c, i)| (c as u8, i as u16)))
        .filter(|&(c, i)| item_in_tables(t, c, i))
        .filter_map(|(c, i)| item_name(t, c as i32, i as i32).map(|(n, code)| json!({ "category": c, "id": i, "name": n, "code": code })))
        .collect();
    json!({ "items": all })
}

fn character(s: &Store, t: &Tables, data: &Path, id: &str, slot: u8) -> Result<Value, String> {
    let a = s.account_of(id).ok_or("no such account")?;
    if !(1..=SLOTS).contains(&slot) {
        return Err("no such slot".into());
    }
    let key = slot_key(&a, slot);
    let c = s.summary(&key).ok_or("no character in that slot")?;
    let kept = s.load(&key).ok_or("no character in that slot")?;
    let file = unhex(&kept.save).ok_or("its save doesn't read")?;
    let sheet = saves::sheet(&file).ok_or("its save doesn't read")?;
    let named = |c: i32, i: i32, n: i32| {
        let (name, code) = item_name(t, c, i).unwrap_or_else(|| (format!("item {c}:{i}"), String::new()));
        json!({ "name": name, "code": code, "count": n })
    };
    let parts = ["Head", "Body", "Arms", "Legs", "Weapon"];
    let gear: Vec<Value> = parts
        .iter()
        .zip(sheet.gear)
        .enumerate()
        .map(|(k, (part, i))| json!({ "part": part, "name": item_name(t, if k == 4 { c.job } else { 6 + k as i32 }, i).map(|n| n.0) }))
        .collect();
    let story = unhex(&kept.story).and_then(|b| Story::from_capture(&b).ok()).or_else(|| Story::from_file(&file).ok());
    Ok(json!({
        "id": id, "account": short(&a), "character": summary(&c, s.name_of(&key)), "save_name": c.name,
        "gold": sheet.gold, "max_hp": sheet.max_hp, "max_sp": sheet.max_sp, "gear": gear,
        "items": sheet.items.iter().map(|&(c, i, n)| named(c, i, n)).collect::<Vec<_>>(),
        "key_items": sheet.key_items.iter().map(|&(i, n)| named(15, i, n)).collect::<Vec<_>>(),
        "story": story.map(|s| { let d = s.completed(); json!({ "volume": s.game_volume(), "events": d.len(), "last": d.last() }) }),
        "gifts": s.held_gifts(Some(&key)).iter().map(|g| named(g.item.0 as i32, g.item.1 as i32, g.count as i32)).collect::<Vec<_>>(),
        "backups": backups(data).into_iter().rev().collect::<Vec<_>>(),
    }))
}

// ---- What the running server knows, and does (on its loop) ----

const TOWNS: [&str; 5] = ["Mac Anu", "Dun Loireag", "Carmina Gadelica", "Fort Ouph", "Lia Fail"];
const SERVERS: [&str; 5] = ["Delta", "Theta", "Lambda", "Sigma", "Omega"];

fn of<'a>(l: &[&'a str], i: i8) -> &'a str {
    usize::try_from(i).ok().and_then(|i| l.get(i).copied()).unwrap_or("?")
}

/// A place by its keywords ("Bursting Passed Over Aqua Field"), or its number.
fn place_name(t: &Tables, zone: i32) -> String {
    let words: Option<Vec<String>> = match imoq_world::fieldgen::FieldCode::words_of_zone(zone) {
        Some(w) => (0..3u8)
            .map(|part| t.world.words.iter().filter(|l| l.0 == part).flat_map(|l| &l.1).find(|p| p.id == w[part as usize]).and_then(|p| p.word.clone()))
            .collect(),
        None => t.world.event_areas.iter().find(|a| a.code == -zone).and_then(|a| [&a.word_a, &a.word_b, &a.word_c].into_iter().map(|w| w.clone().filter(|w| !w.is_empty())).collect()),
    };
    words.map_or_else(|| if zone < 0 { format!("Event area {}", -zone) } else { format!("Field {zone}") }, |w| w.join(" "))
}

impl Key {
    /// Its id for the panel.
    fn id(&self) -> String {
        format!("{}.{}.{}.{}.{}", self.party, self.area, self.zone, self.floor, self.dungeon)
    }
}

fn round(v: f32) -> i32 {
    v as i32 // (a NaN is 0)
}

impl Server {
    pub(super) fn start_panel(&mut self) {
        let Some(port) = self.args.panel_port else { return };
        let at = SocketAddr::from((self.args.panel_bind, port));
        match Panel::start(at, &self.args.data, self.tables.clone()) {
            Ok(p) => {
                log(&format!("panel: http://{}/ (its key: {})", p.at, self.args.data.join(KEY_FILE).display()));
                if !self.args.panel_bind.is_loopback() {
                    log("panel: other machines can reach it, and plain http can be read on the way: put it behind an https proxy");
                }
                self.panel = Some(p);
            }
            Err(e) => log(&format!("panel: none: {e}")),
        }
    }

    /// The panel's requests since the last frame.
    pub(super) fn panel_frame(&mut self) {
        for _ in 0..ASKS_A_FRAME {
            let Some(Ok(ask)) = self.panel.as_ref().map(|p| p.asks.try_recv()) else { return };
            let answer = match &ask.what {
                What::Live(place) => Ok(self.panel_live(place.as_deref())),
                What::Do(v, who) => self.panel_asked(v, who.as_deref()),
                What::SignIn(l, step, ip) => self.panel_signed_in(&l.name, self.store.use_step(l, *step), "signed in", *ip),
                What::SetUp(up, ip) => self.panel_signed_in(&up.name, self.store.set_login_up(up), "set their login up", *ip),
            };
            let _ = ask.reply.try_send(answer);
        }
    }

    /// A sign-in kept (`done`: false when its code or invite was used meanwhile). The address goes in
    /// the staff's record, not the log.
    fn panel_signed_in(&mut self, name: &str, done: std::io::Result<bool>, what: &str, ip: IpAddr) -> Result<Value, String> {
        if !done.map_err(|e| e.to_string())? {
            return Err("That code was used already. Wait for the next one.".into());
        }
        self.store.record(&By::panel(Some(name)), &format!("{what} from {ip}"));
        log(&format!("panel: {name} {what}"));
        self.hooks.staff(&format!("{} {what} on the panel", webhook::plain(name)));
        Ok(Value::Null)
    }

    fn where_is(&self, c: &Conn) -> (String, Option<String>) {
        let Some(s) = &c.state else { return ("Choosing a character".into(), None) };
        let id = c.field.filter(|k| self.fields.contains_key(k)).map(|k| k.id());
        let text = match s.area {
            0 if c.channel > 1 => format!("{} (channel {})", of(&TOWNS, s.town), c.channel),
            0 => of(&TOWNS, s.town).to_string(),
            1 => place_name(&self.tables, s.zone),
            _ => format!("{}, floor B{}", place_name(&self.tables, s.zone), s.floor as i32 + 1),
        };
        (text, id)
    }

    fn panel_live(&self, one: Option<&str>) -> Value {
        let players: Vec<Value> = self
            .conns
            .iter()
            .map(|(&p, c)| {
                let (place, place_id) = self.where_is(c);
                let leader = self.leader_of(p);
                let party = (self.parties.contains_key(&leader)).then(|| self.conns.get(&leader).map(|l| Self::shown(l).to_string())).flatten();
                json!({
                    "peer": p, "name": Self::shown(c), "level": c.info.as_ref().map(|i| i.level),
                    "id": c.account.as_deref().map(public_id), "slot": c.key.as_deref().map(|k| split_key(k).1),
                    "role": c.role.id(), "ping": self.host.rtt_ms(p), "place": place, "place_id": place_id, "party": party,
                })
            })
            .collect();
        let mut towns: BTreeMap<(i8, u8), usize> = BTreeMap::new();
        for c in self.conns.values() {
            if let Some(s) = c.state.as_ref().filter(|s| s.area == 0) {
                *towns.entry((s.town, c.channel.max(1))).or_default() += 1;
            }
        }
        let mut v = json!({
            "server": self.panel_status(),
            "players": players,
            "towns": towns.iter().map(|(&(t, ch), n)| json!({ "name": of(&TOWNS, t), "server": of(&SERVERS, t), "channel": ch, "players": n })).collect::<Vec<_>>(),
            "places": self.fields.iter().map(|(k, f)| self.panel_place(k, f, false)).collect::<Vec<_>>(),
        });
        if let Some(id) = one {
            v["place"] = self.fields.iter().find(|(k, _)| k.id() == id).map_or(Value::Null, |(k, f)| self.panel_place(k, f, true));
        }
        v
    }

    /// A place run here; `whole`: with where everything in it is.
    fn panel_place(&self, k: &Key, f: &Field, whole: bool) -> Value {
        let t = &self.tables;
        let name_of = |p: Peer| self.conns.get(&p).map(|c| Self::shown(c).to_string());
        let enemy = |kind: i32| t.enemies.get(kind as usize).and_then(|e| e.param.base.name.clone()).unwrap_or_else(|| format!("Enemy {kind}"));
        let alive = || f.zone.enemies.iter().filter(|e| e.dead == 0 && e.hp > 0);
        let mut kinds: BTreeMap<String, usize> = BTreeMap::new();
        for e in alive() {
            *kinds.entry(enemy(e.kind)).or_default() += 1;
        }
        let boss = f.zone.boss.as_ref().map(|b| {
            let name = t.bosses.get(b.code as usize).and_then(|p| p.base.name.clone()).unwrap_or_else(|| format!("Boss {}", b.code));
            json!({ "name": name, "hp": b.hp, "max_hp": b.max_hp, "x": round(b.pos[0]), "y": round(b.pos[1]) })
        });
        let kind = match (k.area, k.event(), f.stage) {
            (_, _, Some(_)) => "boss",
            (2, true, _) => "event dungeon",
            (2, ..) => "dungeon",
            (_, true, _) => "event field",
            _ => "field",
        };
        let mut v = json!({
            "id": k.id(), "kind": kind, "name": place_name(t, k.zone), "zone": k.zone,
            "floor": (k.area == 2).then_some(k.floor as i32 + 1),
            "server": of(&SERVERS, f.server), "level": f.code.as_ref().map(|c| c.area_level),
            // (whose copy: a party's leader, or whose story it is)
            "owner": (k.party != SHARED).then(|| name_of(k.party)).flatten(),
            "players": f.players.iter().filter_map(|&p| name_of(p)).collect::<Vec<_>>(),
            "enemies": alive().count(), "kinds": kinds, "boxes": f.drops.len(), "rolls": f.rolls.len(), "boss": boss,
            "empty": f.players.is_empty().then_some(f.empty_frames / imoq_world::FRAMES_PER_SECOND),
        });
        if whole {
            v["wrap"] = json!([round(f.zone.wrap[0]), round(f.zone.wrap[1])]);
            v["there"] = f
                .zone
                .players
                .iter()
                .map(|p| {
                    let who = p.ai_of.unwrap_or(p.id) as Peer;
                    json!({ "peer": who, "name": name_of(who), "ai": p.ai_of.is_some(), "level": p.level, "hp": p.hp, "max_hp": p.max_hp, "sp": p.sp, "max_sp": p.max_sp, "quiet": p.quiet, "x": round(p.pos[0]), "y": round(p.pos[1]) })
                })
                .collect();
            v["monsters"] = alive().map(|e| json!({ "name": enemy(e.kind), "hp": e.hp, "max_hp": e.max_hp, "x": round(e.pos[0]), "y": round(e.pos[1]) })).collect();
            v["drops"] = f.drops.iter().map(|d| json!({ "item": d.item.as_ref().map(|i| &i.1), "risky": d.gimmick == 1, "x": round(d.pos[0]), "y": round(d.pos[1]) })).collect();
            v["portals"] = f
                .spawners
                .iter()
                .filter(|s| s.kind != field::SpotKind::Ring)
                .map(|s| json!({ "portal": s.kind == field::SpotKind::Portal, "used": s.filled, "x": round(s.pos[0]), "y": round(s.pos[1]) }))
                .collect();
        }
        v
    }

    /// An account as the staff's actions take it: whoever is on from it, and a name for it.
    fn panel_target(&self, account: String) -> Target {
        let peer = self.peers_of(&account).first().copied();
        let on = peer.and_then(|p| self.conns.get(&p)).filter(|c| c.key.is_some()).map(|c| Self::shown(c).to_string());
        let name = on.or_else(|| self.store.slots(&account).into_iter().flatten().next().map(|s| self.store.name_of(&s.key).unwrap_or(s.name)));
        Target { name: name.unwrap_or_else(|| format!("account {}", short(&account))), peer, account: Some(account), key: None }
    }

    /// Does what the panel asked, and puts it in the staff's record.
    fn panel_asked(&mut self, v: &Value, who: Option<&str>) -> Result<Value, String> {
        roles::copy_log(true);
        let done = self.panel_do(v, who);
        let lines = roles::copy_log(false);
        match done {
            Ok(mut v) => {
                if v.is_null() {
                    v = json!({ "said": lines.join("\n") });
                }
                Ok(v)
            }
            Err(why) => {
                log(&format!("panel: {}: {why}", v["op"].as_str().unwrap_or("?")));
                Err(why)
            }
        }
    }

    fn panel_do(&mut self, v: &Value, who: Option<&str>) -> Result<Value, String> {
        let by = By::panel(who);
        let text = |k: &str| v[k].as_str().unwrap_or("").chars().filter(|c| !c.is_control()).collect::<String>().trim().to_string();
        let op = text("op");
        // the server's own
        match op.as_str() {
            "say" => {
                let t = text("text");
                if t.is_empty() {
                    return Err("nothing to say".into());
                }
                self.panel_did(&by, &format!("say {t}"));
                self.say(&t);
                return Ok(Value::Null);
            }
            "invite" | "remove-login" if who.is_none() => {
                let name = text("name");
                let done = if op == "invite" { self.store.invite_login(&name).map(|code| json!({ "code": code, "said": format!("{name} is invited") })) } else { self.store.remove_login(&name).map(|_| json!({ "said": format!("{name} can't sign in any more") })) }?;
                self.panel_did(&by, &format!("panel-{} {name}", if op == "invite" { "invite" } else { "remove" }));
                log(&format!("panel: {}", done["said"].as_str().unwrap_or("")));
                return Ok(done);
            }
            "report-done" => {
                let n = v["number"].as_i64().ok_or("which?")?;
                let said = self.finish_report(n, &by.name)?;
                self.store.record(&by, &format!("reports {n} done"));
                return Ok(json!({ "said": said }));
            }
            "backup" => {
                self.panel_did(&by, "backup");
                self.start_backup(true);
                return Ok(Value::Null);
            }
            "restore" => {
                let n = v["number"].as_i64().ok_or("which?")?;
                let said = self.restore_character(n)?;
                self.panel_did(&by, &format!("restore {n}: {said}"));
                log(&format!("panel: {said}"));
                return Ok(json!({ "said": said }));
            }
            // (someone on who has no account here yet, or none at all)
            "kick" if v["id"].is_null() => {
                let peer = v["peer"].as_u64().and_then(|p| Peer::try_from(p).ok()).ok_or("who?")?;
                let name = self.conns.get(&peer).map(|c| Self::shown(c).to_string()).ok_or("they aren't on any more")?;
                self.kick(&Target { name: name.clone(), peer: Some(peer), account: None, key: None }, text("why"), &by)?;
                self.panel_did(&by, format!("kick {name} {}", text("why")).trim());
                return Ok(Value::Null);
            }
            _ => {}
        }
        // an account's, or one of its characters'
        let account = self.store.account_of(&text("id")).ok_or("no such account")?;
        let t = self.panel_target(account.clone());
        let time = text("time");
        if !time.is_empty() && roles::parse_span(&time).is_none() {
            return Err(format!("{time}: a time is 30m, 2h, 7d or forever"));
        }
        let why = text("why");
        let character = |s: &Server| {
            let slot = v["slot"].as_u64().filter(|n| (1..=SLOTS as u64).contains(n)).ok_or("which character?")?;
            s.store.summary(&slot_key(&account, slot as u8)).ok_or("no character in that slot".to_string())
        };
        let who = format!("{} ({})", t.name, short(&account));
        let (line, done) = match op.as_str() {
            "kick" => (format!("kick {who} {why}"), self.kick(&t, why, &by).map(|_| Value::Null)),
            "warn" => {
                let m = text("text");
                (format!("warn {who} {m}"), self.warn(&t, &m).map(|_| Value::Null))
            }
            "ban" | "mute" => {
                // (a time always said, so a reason's first word is never taken for one)
                let more = format!("{} {why}", if !time.is_empty() { &time } else if op == "ban" { "forever" } else { "30m" });
                (format!("{op} {who} {more}"), self.penalize(&t, &more, &by, op == "ban").map(|_| Value::Null))
            }
            "unban" => (format!("unban {who}"), self.lift_from(&t, &by, "bans").map(|_| Value::Null)),
            "unmute" => (format!("unmute {who}"), self.lift_from(&t, &by, "mutes").map(|_| Value::Null)),
            "unlink" => (format!("unlink {who}"), self.unlink_target(&t, &by).map(|_| Value::Null)),
            "role" => {
                let role = Role::parse(&text("role")).ok_or("player, moderator, gm or admin")?;
                (format!("role {who} {}", role.id()), self.make_role(&t, role, &by).map(|_| Value::Null))
            }
            "code" => {
                // (shown to the panel alone: the log and the record don't have it)
                let code = self.admin_code(&account);
                log(&format!("panel: a code for account {} ({}), good for a day", short(&account), t.name));
                (format!("code {who}"), Ok(json!({ "code": code })))
            }
            "forget" => (format!("forget {who}"), self.forget_account(&account).map(|said| json!({ "said": said }))),
            "delete-account" => (format!("delete-account {who}"), self.delete_account(&account).map(|said| json!({ "said": said }))),
            "rename" => {
                let (s, to) = (character(self)?, text("name"));
                (format!("rename {} ({}/{}) {to}", s.name, short(&account), s.slot), self.rename_character(&s, &to).map(|said| json!({ "said": said })))
            }
            "delete" | "rollback" => {
                let s = character(self)?;
                let (more, done) = if op == "delete" {
                    (String::new(), self.delete_character(&s))
                } else {
                    let stamp = text("backup");
                    (stamp.clone(), self.roll_back_to(&s, &stamp))
                };
                (format!("{op} {} ({}/{}) {more}", s.name, short(&account), s.slot), done.map(|said| json!({ "said": said })))
            }
            "give" => {
                let s = character(self)?;
                let n = v["count"].as_u64().filter(|n| (1..=99).contains(n)).ok_or("how many? (1 to 99)")? as u8;
                let (c, i) = (v["category"].as_u64().and_then(|c| u8::try_from(c).ok()), v["item"].as_u64().and_then(|i| u16::try_from(i).ok()));
                let (c, i) = c.zip(i).filter(|&(c, i)| item_in_tables(&self.tables, c, i)).ok_or("no such item")?;
                let (name, code) = item_name(&self.tables, c as i32, i as i32).ok_or("no such item")?;
                let peer = self.playing(&s.key);
                let to = peer.and_then(|p| self.conns.get(&p)).map(|c| Self::shown(c).to_string()).or_else(|| self.store.name_of(&s.key)).unwrap_or(s.name);
                let line = format!("give {to} {name} x{n}");
                let done = match peer {
                    Some(p) => {
                        self.give(p, &to, (c, i, code, name), n, &by);
                        Ok(Value::Null)
                    }
                    None => self.hold_gift(&s.key, &to, (c, i), &name, n, &by).map(|said| json!({ "said": said })),
                };
                (line, done)
            }
            _ => return Err(format!("{op}? (not something the panel does)")),
        };
        if let Ok(v) = &done {
            self.panel_did(&by, line.trim());
            if let Some(said) = v["said"].as_str() {
                log(&format!("panel: {said}"));
            }
        }
        done
    }
}

#[cfg(test)]
pub(super) mod tests {
    use super::*;

    /// One request to a panel: the status line's number, the cookie it set, the body.
    pub fn http(at: SocketAddr, method: &str, path: &str, head: &str, body: &str) -> (u16, Option<String>, String) {
        let mut s = TcpStream::connect(at).unwrap();
        s.set_read_timeout(Some(Duration::from_secs(10))).unwrap();
        write!(s, "{method} {path} HTTP/1.1\r\nHost: localhost\r\n{head}Content-Length: {}\r\n\r\n{body}", body.len()).unwrap();
        let mut all = Vec::new();
        s.read_to_end(&mut all).unwrap();
        let text = String::from_utf8_lossy(&all).into_owned();
        let (h, b) = text.split_once("\r\n\r\n").unwrap();
        let cookie = h.lines().find_map(|l| l.strip_prefix("Set-Cookie: ")).and_then(|c| c.split(';').next()).map(String::from);
        (h.split(' ').nth(1).unwrap().parse().unwrap(), cookie, b.to_string())
    }

    #[test]
    fn queries_are_read() {
        assert_eq!(unescape("Mia%20%26+Elk%zz%"), "Mia & Elk%zz%");
        assert_ne!(public_id("ab"), public_id("ac"));
        assert!(!public_id("0a0a0a0a0a0a").contains("0a0a0a"));
    }

    #[test]
    fn near_hosts_are_told_from_far_ones() {
        assert!(["127.0.0.1:47270", "localhost:80", "LOCALHOST", "[::1]:47270"].iter().all(|h| near(h, false)));
        assert!(["192.168.1.4:47270", "10.0.0.2", "172.20.1.1"].iter().all(|h| near(h, true) && !near(h, false)));
        assert!(["example.org", "127.0.0.1.example.org", "localhost.example.org:80", "8.8.8.8", "172.32.0.1", ""].iter().all(|h| !near(h, true)));
    }

    #[test]
    fn the_key_is_made_once_and_a_short_one_refused() {
        let dir = std::env::temp_dir().join(format!("imoq_panel_key_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        let k = key_of(&dir).unwrap();
        assert!(k.len() == 40 && key_of(&dir).unwrap() == k);
        std::fs::write(dir.join(KEY_FILE), "hunter2\n").unwrap();
        assert!(key_of(&dir).unwrap_err().contains("shorter"));
        let _ = std::fs::remove_dir_all(dir);
    }
}
