// The updater: reads where the latest package is, downloads it, and puts its files over the
// game's folder. Without crates for HTTP, TLS or archives: curl and tar do the work, as both
// come with Windows 10 (1803 and later) and every Linux desktop. Windows' tar is bsdtar, which
// also reads the Windows package's zip.
//
// The source is one JSON file (altimit.ini: update-url; else the URL the launcher was built
// with, IMOQ_UPDATE_URL; else the project's site, https://dothack.online/update.json), which
// tools/package.py writes as dist/update.json beside the packages:
//     {
//       "commit": "f50d593c...",            the packages' commit (-dirty: built with changes)
//       "notes": "what changed",            optional
//       "built": 1763800000,                when the commit was made (seconds since 1970)
//       "windows-x64": { "url": "IMOQ-online-f50d593-windows-x64.zip", "size": 123, "sha256": "..." },
//       "linux-x64": { "url": "IMOQ-online-f50d593-linux-x64.tar.gz", "size": 456, "sha256": "..." }
//     }
// A url without a scheme is next to the JSON file, so the dist folder can be put up anywhere
// as it is. size and sha256 are optional; when given, the download is checked against them.
//
// A server whose certificate isn't a public one's (tools/update_server.py's, for testing) is
// trusted through update-ca in altimit.ini (the certificate's file), or the certificate the
// launcher was built with (IMOQ_UPDATE_CA).
//
// The installed commit is version.txt's (tools/package.py writes it); a folder without one
// isn't a package (a development build) and isn't updated. Another commit is an update, unless
// it's older: built.txt (tools/package.py writes it, and an update brings the package's) says
// when the installed commit was made, and a release made before it, or one whose update file
// doesn't say (a package from before this check), is refused, however the update file got there
// (a site not yet given the latest packages, a test server's old ones).

use std::fs;
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::atomic::{AtomicU64, Ordering};

pub const SITE_URL: &str = "https://dothack.online/update.json"; // a public certificate: no update-ca
pub const DEFAULT_URL: Option<&str> = match option_env!("IMOQ_UPDATE_URL") {
    Some(u) => Some(u),
    None => Some(SITE_URL),
};
const BUILT_IN_CA: &str = include_str!(concat!(env!("OUT_DIR"), "/update_ca.pem")); // build.rs
const PLATFORM: &str = match (cfg!(windows), cfg!(target_arch = "aarch64")) {
    (true, true) => "windows-arm64",
    (true, false) => "windows-x64",
    (false, true) => "linux-arm64",
    (false, false) => "linux-x64",
};
const EXE: &str = if cfg!(windows) { ".exe" } else { "" };
const VERSION_FILE: &str = "version.txt";
const BUILT_FILE: &str = "built.txt";
const WORK: &str = ".update"; // in the game's folder, so its files move into place by rename

// What an update never touches: the player's options, saves and logs, the game data built from
// their disc (base.zip), their mods, and what the game keeps beside itself (online mail and
// posts, looks, the renderer's pipeline cache, the overlay's layout).
fn kept(rel: &Path) -> bool {
    let first = rel.components().next().map(|c| c.as_os_str().to_string_lossy().to_lowercase()).unwrap_or_default();
    let name = rel.file_name().map(|n| n.to_string_lossy().to_lowercase()).unwrap_or_default();
    // (and a dedicated server's: its scripts, what they keep, its instances' folders, the updater's
    // own options; UI mods' settings, ui-settings/)
    matches!(
        first.as_str(),
        "memcard" | "memcard-backup" | "mods" | "blender-export" | "base-build.tmp" | "ui-settings" | "server-content" | "server-data" | "instances" | WORK
    ) || matches!(
        name.as_str(),
        "imoq.ini" | "altimit.ini" | "imoq_input.ini" | "imgui.ini" | "base.zip" | "base.zip.tmp" | "pgs_pipelines.bin" | "server-update.ini" | VERSION_FILE
    )
        || name.ends_with(".log")
        || (name.starts_with("imoq_") && name.ends_with(".txt"))
}

#[derive(Clone, Debug)]
pub struct Release {
    pub version: String, // the commit
    pub notes: String,
    pub asset: String, // the file's name
    url: String,
    pub size: u64, // 0: unknown
    sha256: Option<String>,
    pub built: Option<u64>, // when its commit was made (none: an update file from before "built")
}

pub fn installed_version(dir: &Path) -> Option<String> {
    let v = fs::read_to_string(dir.join(VERSION_FILE)).ok()?;
    Some(v.trim().to_owned()).filter(|v| !v.is_empty())
}

/// When the installed commit was made (built.txt), or none (a development folder, or a package
/// from before built.txt).
pub fn installed_built(dir: &Path) -> Option<u64> {
    fs::read_to_string(dir.join(BUILT_FILE)).ok()?.trim().parse().ok()
}

/// Whether a release made at `release` is older than the installed one made at `installed`: made
/// before it, or not saying when while the installed one does (it's from before built.txt).
pub fn older(installed: Option<u64>, release: Option<u64>) -> bool {
    match (installed, release) {
        (Some(i), Some(r)) => r < i,
        (Some(_), None) => true,
        (None, _) => false,
    }
}

/// Splits a version into its commit and what follows it: "-dirty", or "-dirty-<hash of the
/// uncommitted changes>" (tools/package.py: every uncommitted build has its own).
fn split_version(v: &str) -> (&str, &str) {
    match v.find("-dirty") {
        Some(i) => (&v[..i], &v[i..]),
        None => (v, ""),
    }
}

/// Whether version a is b (the commit may be abbreviated, to 7 or more digits; what follows it
/// must be the same).
pub fn same_commit(a: &str, b: &str) -> bool {
    let (a, b) = (a.trim().to_lowercase(), b.trim().to_lowercase());
    let ((ac, ad), (bc, bd)) = (split_version(&a), split_version(&b));
    ad == bd && ac.len().min(bc.len()) >= 7 && (ac.starts_with(bc) || bc.starts_with(ac))
}

/// For showing: a commit's first 7 digits, and -dirty with its hash if any.
pub fn short(commit: &str) -> String {
    let (c, rest) = split_version(commit.trim());
    format!("{}{}", &c[..c.len().min(7)], rest)
}

// ---- running curl and tar ----

fn quiet(cmd: &mut Command) -> &mut Command {
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x0800_0000); // CREATE_NO_WINDOW: the launcher has no console to share
    }
    cmd
}

fn system_tool(name: &str) -> PathBuf {
    // Windows' own, ahead of the GNU builds Git or MSYS put on PATH (their tar can't read zip).
    if cfg!(windows) {
        if let Ok(root) = std::env::var("SystemRoot") {
            let p = Path::new(&root).join("System32").join(format!("{name}.exe"));
            if p.exists() {
                return p;
            }
        }
    }
    PathBuf::from(name)
}

// curl with its options on stdin (-K -): no quoting rules of a shell or of Windows to get right.
fn curl(config: &[String], out: Option<&Path>) -> Result<Vec<u8>, String> {
    let mut cmd = Command::new(system_tool("curl"));
    cmd.args(["-K", "-"]);
    if let Some(out) = out {
        cmd.arg("-o").arg(out);
    }
    let mut child = quiet(&mut cmd)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|e| format!("couldn't run curl: {e}"))?;
    let mut stdin = child.stdin.take().unwrap();
    let mut text = String::from("fail\nsilent\nshow-error\nlocation\nproto = \"=https\"\nconnect-timeout = 20\n");
    text.push_str("user-agent = \"altimit-updater\"\n");
    for line in config {
        text.push_str(line);
        text.push('\n');
    }
    stdin.write_all(text.as_bytes()).map_err(|e| format!("curl: {e}"))?;
    drop(stdin);
    let out = child.wait_with_output().map_err(|e| format!("curl: {e}"))?;
    if !out.status.success() {
        let err = String::from_utf8_lossy(&out.stderr).lines().next().unwrap_or("").trim().replace("curl: ", "");
        if err.starts_with("(60)") {
            return Err("the server's certificate isn't trusted (update-ca in altimit.ini)".into());
        }
        return Err(if err.is_empty() { format!("curl failed ({})", out.status) } else { err });
    }
    Ok(out.stdout)
}

fn quote(s: &str) -> String {
    format!("\"{}\"", s.replace('\\', "\\\\").replace('"', "\\\""))
}

// ---- asking for the latest packages ----

/// The certificate to trust beside the system's: setting (update-ca: a file, relative to the
/// game's folder), else the built-in one (written to the work folder for curl).
pub fn ca_file(dir: &Path, setting: &str) -> Option<PathBuf> {
    if !setting.trim().is_empty() {
        return Some(dir.join(setting.trim()));
    }
    if BUILT_IN_CA.trim().is_empty() {
        return None;
    }
    let path = work_dir(dir).join("ca.pem");
    fs::create_dir_all(work_dir(dir)).ok()?;
    fs::write(&path, BUILT_IN_CA).ok()?;
    Some(path)
}

fn trust(cfg: &mut Vec<String>, ca: Option<&Path>) {
    if let Some(ca) = ca {
        cfg.push(format!("cacert = {}", quote(&ca.to_string_lossy())));
        cfg.push("ssl-no-revoke".into()); // Windows' Schannel: a self-made certificate has no revocation list
    }
}

pub fn check(url: &str, ca: Option<&Path>) -> Result<Release, String> {
    let url = Some(url.trim()).filter(|u| !u.is_empty()).or(DEFAULT_URL).ok_or("no update source (update-url in altimit.ini)")?;
    let mut cfg = vec![format!("url = {}", quote(url)), "max-time = 30".into()];
    trust(&mut cfg, ca);
    let body = curl(&cfg, None)?;
    parse(&String::from_utf8_lossy(&body), url)
}

// A url next to base (the JSON file's), or as it is with a scheme.
fn resolve(base: &str, url: &str) -> String {
    if url.contains("://") {
        return url.to_owned();
    }
    let dir = base.split(['?', '#']).next().unwrap_or(base);
    let dir = &dir[..dir.rfind('/').map(|i| i + 1).unwrap_or(dir.len())];
    format!("{dir}{}", url.trim_start_matches("./"))
}

fn parse(text: &str, base: &str) -> Result<Release, String> {
    let j = json::parse(text).ok_or("the update file isn't valid JSON")?;
    let version = j.get("commit").and_then(|v| v.str()).filter(|c| !c.trim().is_empty()).ok_or("the update file has no commit")?;
    let p = j.get(PLATFORM).ok_or_else(|| format!("the update file has no {PLATFORM} package"))?;
    let url = p.get("url").and_then(|v| v.str()).filter(|u| !u.is_empty()).ok_or_else(|| format!("the {PLATFORM} package has no url"))?;
    let url = resolve(base, url);
    Ok(Release {
        version: version.trim().to_owned(),
        notes: j.get("notes").and_then(|v| v.str()).unwrap_or("").trim().to_owned(),
        asset: url.split(['?', '#']).next().unwrap_or("").rsplit('/').next().unwrap_or("update").to_owned(),
        size: p.get("size").and_then(|v| v.num()).unwrap_or(0.0) as u64,
        sha256: p.get("sha256").and_then(|v| v.str()).filter(|h| !h.is_empty()).map(str::to_lowercase),
        built: j.get("built").and_then(|v| v.num()).filter(|b| *b > 0.0).map(|b| b as u64),
        url,
    })
}

// ---- downloading ----

pub fn work_dir(dir: &Path) -> PathBuf {
    dir.join(WORK)
}

/// Downloads the release's package into the work folder; progress counts its bytes so far.
pub fn download(dir: &Path, rel: &Release, ca: Option<&Path>, progress: &AtomicU64) -> Result<PathBuf, String> {
    let work = work_dir(dir);
    fs::create_dir_all(&work).map_err(|e| format!("couldn't make {}: {e}", work.display()))?;
    let name = rel.asset.replace(['/', '\\'], "_");
    let path = work.join(if name.is_empty() { "update".to_owned() } else { name });
    let _ = fs::remove_file(&path);
    let mut cfg = vec![format!("url = {}", quote(&rel.url))];
    trust(&mut cfg, ca);
    // curl writes the file as it goes; its size is the progress.
    let done = std::sync::atomic::AtomicBool::new(false);
    let result = std::thread::scope(|s| {
        s.spawn(|| {
            while !done.load(Ordering::Relaxed) {
                if let Ok(m) = fs::metadata(&path) {
                    progress.store(m.len(), Ordering::Relaxed);
                }
                std::thread::sleep(std::time::Duration::from_millis(150));
            }
        });
        let r = curl(&cfg, Some(&path));
        done.store(true, Ordering::Relaxed);
        r
    });
    result?;
    let len = fs::metadata(&path).map(|m| m.len()).unwrap_or(0);
    progress.store(len, Ordering::Relaxed);
    if rel.size != 0 && len != rel.size {
        return Err(format!("the download is {len} bytes, not {}", rel.size));
    }
    if let Some(want) = &rel.sha256 {
        let got = sha256::file(&path).map_err(|e| format!("couldn't read the download: {e}"))?;
        if &got != want {
            let _ = fs::remove_file(&path);
            return Err("the download doesn't match the update file's checksum".into());
        }
    }
    Ok(path)
}

// ---- installing ----

fn files(root: &Path, rel: &Path, out: &mut Vec<PathBuf>) -> std::io::Result<()> {
    for e in fs::read_dir(root.join(rel))? {
        let e = e?;
        let r = rel.join(e.file_name());
        if e.file_type()?.is_dir() {
            files(root, &r, out)?;
        }
        else {
            out.push(r);
        }
    }
    Ok(())
}

fn in_use(path: &Path) -> bool {
    // Windows won't open a running executable for writing; Linux says ETXTBSY.
    path.exists() && fs::OpenOptions::new().write(true).open(path).is_err()
}

fn old_name(path: &Path) -> PathBuf {
    let base = path.as_os_str().to_owned();
    for n in 0.. {
        let mut p = base.clone();
        p.push(if n == 0 { ".old".to_owned() } else { format!(".old{n}") });
        let p = PathBuf::from(p);
        // A previous update's leftover goes, unless it's still running (the last launcher).
        if !p.exists() || fs::remove_file(&p).is_ok() {
            return p;
        }
    }
    unreachable!()
}

/// Puts the package's files over the game's folder (all but kept()'s), each moved into place by
/// rename after the file it replaces is renamed aside: Windows lets a running executable (this
/// launcher) be renamed but not overwritten. Any failure puts the old files back. The files
/// renamed aside go on the next start (cleanup).
pub fn install(dir: &Path, archive: &Path, version: &str) -> Result<(), String> {
    install_kind(dir, archive, version, Kind::Game)
}

/// Which package an update installs: the players' (the game and this launcher) or a dedicated
/// server's (imoq_server, the lobby; the server updater, src/server_update.rs).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
#[allow(dead_code)] // (Server: the server updater's only)
pub enum Kind {
    Game,
    Server,
}

impl Kind {
    // The executables that must not be running, and the files a package of this kind must hold.
    fn running(self) -> &'static [&'static str] {
        match self {
            Kind::Game => &["imoq"],
            Kind::Server => &["imoq_server", "imoq_lobby"],
        }
    }
    fn required(self) -> &'static [&'static str] {
        match self {
            Kind::Game => &["imoq", "altimit"],
            Kind::Server => &["imoq_server"],
        }
    }
}

pub fn install_kind(dir: &Path, archive: &Path, version: &str, kind: Kind) -> Result<(), String> {
    for exe in kind.running() {
        if in_use(&dir.join(format!("{exe}{EXE}"))) {
            return Err(match kind {
                Kind::Game => "close the game first".into(),
                Kind::Server => format!("stop the server first ({exe}{EXE} is running)"),
            });
        }
    }
    let staging = work_dir(dir).join("new");
    let _ = fs::remove_dir_all(&staging);
    fs::create_dir_all(&staging).map_err(|e| format!("couldn't make {}: {e}", staging.display()))?;
    let out = quiet(Command::new(system_tool("tar")).arg("-xf").arg(archive).arg("-C").arg(&staging))
        .output()
        .map_err(|e| format!("couldn't run tar: {e}"))?;
    if !out.status.success() {
        return Err(format!("couldn't unpack the package: {}", String::from_utf8_lossy(&out.stderr).trim()));
    }
    // The packages hold one folder, IMOQ-online- (or IMOQ-server-) <version>-<platform>-x64.
    let mut root = staging.clone();
    let entries: Vec<_> = fs::read_dir(&staging).map_err(|e| e.to_string())?.flatten().collect();
    if entries.len() == 1 && entries[0].path().is_dir() {
        root = entries[0].path();
    }
    if kind.required().iter().any(|f| !root.join(format!("{f}{EXE}")).exists()) {
        return Err(match kind {
            Kind::Game => "the download isn't an IMOQ package".into(),
            Kind::Server => "the download isn't an IMOQ server package".into(),
        });
    }
    // The package's own date, whatever the update file said.
    let package_built = fs::read_to_string(root.join(BUILT_FILE)).ok().and_then(|s| s.trim().parse().ok());
    if older(installed_built(dir), package_built) {
        let _ = fs::remove_dir_all(&staging);
        return Err("the package is older than the game installed here: not installed".into());
    }
    let mut list = Vec::new();
    files(&root, Path::new(""), &mut list).map_err(|e| format!("couldn't read the package: {e}"))?;
    list.retain(|r| !kept(r));

    let mut moved: Vec<(PathBuf, Option<PathBuf>)> = Vec::new(); // (target, where the old one went)
    let undo = |moved: &[(PathBuf, Option<PathBuf>)]| {
        for (target, old) in moved.iter().rev() {
            let _ = fs::remove_file(target);
            if let Some(old) = old {
                let _ = fs::rename(old, target);
            }
        }
    };
    for r in &list {
        let target = dir.join(r);
        if let Some(parent) = target.parent() {
            let _ = fs::create_dir_all(parent);
        }
        let old = if target.exists() {
            let o = old_name(&target);
            if let Err(e) = fs::rename(&target, &o) {
                undo(&moved);
                return Err(format!("couldn't move {} aside: {e}", r.display()));
            }
            Some(o)
        }
        else {
            None
        };
        if let Err(e) = fs::rename(root.join(r), &target) {
            if let Some(o) = &old {
                let _ = fs::rename(o, &target);
            }
            undo(&moved);
            return Err(format!("couldn't put {} in place: {e}", r.display()));
        }
        moved.push((target, old));
    }
    let olds: Vec<String> = moved.iter().filter_map(|(_, o)| o.as_ref()).map(|o| o.to_string_lossy().into_owned()).collect();
    let _ = fs::write(work_dir(dir).join("old.txt"), olds.join("\n"));
    if let Err(e) = fs::write(dir.join(VERSION_FILE), format!("{version}\n")) {
        return Err(format!("updated, but couldn't write {VERSION_FILE}: {e}"));
    }
    let _ = fs::remove_dir_all(&staging);
    let _ = fs::remove_file(archive);
    Ok(())
}

/// At start: removes what the last update renamed aside (now that its launcher has exited).
pub fn cleanup(dir: &Path) {
    let work = work_dir(dir);
    let list = work.join("old.txt");
    let Ok(text) = fs::read_to_string(&list) else { return };
    let mut left = Vec::new();
    for line in text.lines().filter(|l| !l.is_empty()) {
        let p = Path::new(line);
        // Only what install() made: <file>.old or .oldN, in this folder.
        let ours = p.starts_with(dir) && p.extension().is_some_and(|e| e.to_string_lossy().starts_with("old"));
        if ours && p.exists() && fs::remove_file(p).is_err() {
            left.push(line);
        }
    }
    if left.is_empty() {
        let _ = fs::remove_dir_all(&work);
    }
    else {
        let _ = fs::write(&list, left.join("\n"));
    }
}

// ---- a JSON reader, enough for the update file ----

mod json {
    #[allow(dead_code)] // every JSON value is read; not all are used
    pub enum Value {
        Null,
        Bool(bool),
        Num(f64),
        Str(String),
        Arr(Vec<Value>),
        Obj(Vec<(String, Value)>),
    }

    impl Value {
        pub fn get(&self, key: &str) -> Option<&Value> {
            match self {
                Value::Obj(m) => m.iter().find(|(k, _)| k == key).map(|(_, v)| v),
                _ => None,
            }
        }
        pub fn str(&self) -> Option<&str> {
            match self {
                Value::Str(s) => Some(s),
                _ => None,
            }
        }
        pub fn num(&self) -> Option<f64> {
            match self {
                Value::Num(n) => Some(*n),
                _ => None,
            }
        }
        #[allow(dead_code)]
        pub fn arr(&self) -> Option<&[Value]> {
            match self {
                Value::Arr(a) => Some(a),
                _ => None,
            }
        }
    }

    pub fn parse(text: &str) -> Option<Value> {
        let mut p = Parser { s: text.as_bytes(), i: 0 };
        let v = p.value(0)?;
        p.ws();
        (p.i == p.s.len()).then_some(v)
    }

    struct Parser<'a> {
        s: &'a [u8],
        i: usize,
    }

    impl Parser<'_> {
        fn ws(&mut self) {
            while self.i < self.s.len() && self.s[self.i].is_ascii_whitespace() {
                self.i += 1;
            }
        }
        fn eat(&mut self, c: u8) -> bool {
            self.ws();
            if self.s.get(self.i) == Some(&c) {
                self.i += 1;
                true
            }
            else {
                false
            }
        }
        fn lit(&mut self, word: &str, v: Value) -> Option<Value> {
            self.s[self.i..].starts_with(word.as_bytes()).then(|| {
                self.i += word.len();
                v
            })
        }
        fn value(&mut self, depth: u32) -> Option<Value> {
            if depth > 64 {
                return None;
            }
            self.ws();
            match *self.s.get(self.i)? {
                b'{' => {
                    self.i += 1;
                    let mut m = Vec::new();
                    if self.eat(b'}') {
                        return Some(Value::Obj(m));
                    }
                    loop {
                        self.ws();
                        let k = self.string()?;
                        if !self.eat(b':') {
                            return None;
                        }
                        m.push((k, self.value(depth + 1)?));
                        if self.eat(b'}') {
                            return Some(Value::Obj(m));
                        }
                        if !self.eat(b',') {
                            return None;
                        }
                    }
                }
                b'[' => {
                    self.i += 1;
                    let mut a = Vec::new();
                    if self.eat(b']') {
                        return Some(Value::Arr(a));
                    }
                    loop {
                        a.push(self.value(depth + 1)?);
                        if self.eat(b']') {
                            return Some(Value::Arr(a));
                        }
                        if !self.eat(b',') {
                            return None;
                        }
                    }
                }
                b'"' => self.string().map(Value::Str),
                b't' => self.lit("true", Value::Bool(true)),
                b'f' => self.lit("false", Value::Bool(false)),
                b'n' => self.lit("null", Value::Null),
                _ => {
                    let start = self.i;
                    while self.i < self.s.len() && matches!(self.s[self.i], b'-' | b'+' | b'.' | b'e' | b'E' | b'0'..=b'9') {
                        self.i += 1;
                    }
                    std::str::from_utf8(&self.s[start..self.i]).ok()?.parse().ok().map(Value::Num)
                }
            }
        }
        fn hex4(&mut self) -> Option<u32> {
            let h = std::str::from_utf8(self.s.get(self.i..self.i + 4)?).ok()?;
            self.i += 4;
            u32::from_str_radix(h, 16).ok()
        }
        fn string(&mut self) -> Option<String> {
            if self.s.get(self.i) != Some(&b'"') {
                return None;
            }
            self.i += 1;
            let mut out: Vec<u8> = Vec::new();
            loop {
                let c = *self.s.get(self.i)?;
                self.i += 1;
                match c {
                    b'"' => return String::from_utf8(out).ok(),
                    b'\\' => {
                        let e = *self.s.get(self.i)?;
                        self.i += 1;
                        let ch = match e {
                            b'n' => '\n',
                            b't' => '\t',
                            b'r' => '\r',
                            b'b' => '\u{8}',
                            b'f' => '\u{c}',
                            b'u' => {
                                let mut u = self.hex4()?;
                                if (0xD800..0xDC00).contains(&u) && self.s.get(self.i..self.i + 2) == Some(b"\\u") {
                                    self.i += 2;
                                    let lo = self.hex4()?;
                                    u = 0x10000 + ((u - 0xD800) << 10) + (lo.wrapping_sub(0xDC00) & 0x3ff);
                                }
                                char::from_u32(u).unwrap_or('\u{fffd}')
                            }
                            other => other as char,
                        };
                        let mut b = [0u8; 4];
                        out.extend_from_slice(ch.encode_utf8(&mut b).as_bytes());
                    }
                    _ => out.push(c),
                }
            }
        }
    }
}

// ---- SHA-256 (FIPS 180-4), to check a download against the update file's ----

mod sha256 {
    use super::*;

    const K: [u32; 64] = [
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
    ];

    fn block(h: &mut [u32; 8], b: &[u8]) {
        let mut w = [0u32; 64];
        for i in 0..16 {
            w[i] = u32::from_be_bytes([b[i * 4], b[i * 4 + 1], b[i * 4 + 2], b[i * 4 + 3]]);
        }
        for i in 16..64 {
            let s0 = w[i - 15].rotate_right(7) ^ w[i - 15].rotate_right(18) ^ (w[i - 15] >> 3);
            let s1 = w[i - 2].rotate_right(17) ^ w[i - 2].rotate_right(19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16].wrapping_add(s0).wrapping_add(w[i - 7]).wrapping_add(s1);
        }
        let mut v = *h;
        for i in 0..64 {
            let s1 = v[4].rotate_right(6) ^ v[4].rotate_right(11) ^ v[4].rotate_right(25);
            let ch = (v[4] & v[5]) ^ (!v[4] & v[6]);
            let t1 = v[7].wrapping_add(s1).wrapping_add(ch).wrapping_add(K[i]).wrapping_add(w[i]);
            let s0 = v[0].rotate_right(2) ^ v[0].rotate_right(13) ^ v[0].rotate_right(22);
            let maj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
            let t2 = s0.wrapping_add(maj);
            v = [t1.wrapping_add(t2), v[0], v[1], v[2], v[3].wrapping_add(t1), v[4], v[5], v[6]];
        }
        for i in 0..8 {
            h[i] = h[i].wrapping_add(v[i]);
        }
    }

    pub fn digest(mut r: impl Read) -> std::io::Result<String> {
        let mut h: [u32; 8] = [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19];
        let mut buf = vec![0u8; 1 << 16];
        let mut pending: Vec<u8> = Vec::with_capacity(128);
        let mut total: u64 = 0;
        loop {
            let n = r.read(&mut buf)?;
            if n == 0 {
                break;
            }
            total += n as u64;
            let mut data = &buf[..n];
            if !pending.is_empty() {
                let take = (64 - pending.len()).min(data.len());
                pending.extend_from_slice(&data[..take]);
                data = &data[take..];
                if pending.len() == 64 {
                    block(&mut h, &pending);
                    pending.clear();
                }
            }
            let whole = data.len() / 64 * 64;
            for c in data[..whole].chunks_exact(64) {
                block(&mut h, c);
            }
            pending.extend_from_slice(&data[whole..]);
        }
        pending.push(0x80);
        while pending.len() % 64 != 56 {
            pending.push(0);
        }
        pending.extend_from_slice(&(total * 8).to_be_bytes());
        for c in pending.chunks_exact(64) {
            block(&mut h, c);
        }
        Ok(h.iter().map(|x| format!("{x:08x}")).collect())
    }

    pub fn file(path: &Path) -> std::io::Result<String> {
        digest(fs::File::open(path)?)
    }

    #[cfg(test)]
    #[test]
    fn known() {
        assert_eq!(digest(&b""[..]).unwrap(), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
        assert_eq!(digest(&b"abc"[..]).unwrap(), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        let a = vec![b'a'; 1_000_000];
        assert_eq!(digest(&a[..]).unwrap(), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn update_file() {
        let text = r#"{"commit":"f50d593c0ffee","notes":"Fixes\r\n",
            "windows-x64":{"url":"IMOQ-online-f50d593-windows-x64.zip","size":10,"sha256":"ABCD"},
            "linux-x64":{"url":"https://other.example/l.tar.gz"}}"#;
        let r = parse(text, "https://host.example/imoq/update.json?x=1").unwrap();
        assert_eq!(r.version, "f50d593c0ffee");
        assert_eq!(r.notes, "Fixes");
        if cfg!(windows) {
            assert_eq!((r.url.as_str(), r.size, r.sha256.as_deref()), ("https://host.example/imoq/IMOQ-online-f50d593-windows-x64.zip", 10, Some("abcd")));
            assert_eq!(r.asset, "IMOQ-online-f50d593-windows-x64.zip");
        }
        else {
            assert_eq!((r.url.as_str(), r.size, r.sha256.as_deref()), ("https://other.example/l.tar.gz", 0, None));
            assert_eq!(r.asset, "l.tar.gz");
        }
        assert!(parse(r#"{"notes":"x"}"#, "https://h/u.json").is_err());
    }

    #[test]
    fn commits() {
        assert!(same_commit("f50d593", "F50D593c0ffee"));
        assert!(!same_commit("f50d593", "f50d593-dirty"));
        assert!(same_commit("f50d593c-dirty", "f50d593-dirty"));
        assert!(!same_commit("f50d593", "3e06488"));
        assert!(!same_commit("f50d", "f50d593"));
        assert_eq!(short("f50d593c0ffee-dirty"), "f50d593-dirty");
        assert_eq!(short("f50d593c0ffee-dirty-1a2b3c4d"), "f50d593-dirty-1a2b3c4d");
        assert!(!same_commit("f50d593c0ffee-dirty-1a2b3c4d", "f50d593c0ffee-dirty-99999999"));
        assert!(!same_commit("f50d593c0ffee-dirty", "f50d593c0ffee-dirty-1a2b3c4d"));
        assert!(same_commit("f50d593-dirty-1a2b3c4d", "f50d593c0ffee-dirty-1a2b3c4d"));
    }

    #[test]
    fn keeps_player_files() {
        for p in ["imoq.ini", "memcard/slot1.bin", "imoq.log", "version.txt", "altimit.ini", "base.zip", "mods/x/DATA/a.ccs", "mods/load_order.txt", "memcard-backup/a/b", "imoq_mail.txt"] {
            assert!(kept(Path::new(p)), "{p}");
        }
        for p in ["imoq.exe", "imoq", "README.txt", "imoq.ini.example", "parallel_gs.dll"] {
            assert!(!kept(Path::new(p)), "{p}");
        }
    }

    #[test]
    fn json_escapes() {
        let v = json::parse(r#"{"a":"x\"yé😀","b":[1,-2.5e1,true,null]}"#).unwrap();
        assert_eq!(v.get("a").unwrap().str().unwrap(), "x\"yé😀");
        assert_eq!(v.get("b").unwrap().arr().unwrap()[1].num(), Some(-25.0));
    }

    // From a real server: ALTIMIT_TEST_URL (update.json's URL) and ALTIMIT_TEST_DIR (a package's
    // folder to update). cargo test -- --ignored end_to_end
    #[test]
    #[ignore]
    fn end_to_end() {
        let url = std::env::var("ALTIMIT_TEST_URL").unwrap();
        let dir = PathBuf::from(std::env::var("ALTIMIT_TEST_DIR").unwrap());
        let ca = ca_file(&dir, &std::env::var("ALTIMIT_TEST_CA").unwrap_or_default());
        let rel = check(&url, ca.as_deref()).unwrap();
        println!("{rel:?}");
        let progress = AtomicU64::new(0);
        let archive = download(&dir, &rel, ca.as_deref(), &progress).unwrap();
        assert_eq!(progress.load(Ordering::Relaxed), rel.size);
        install(&dir, &archive, &rel.version).unwrap();
        assert_eq!(installed_version(&dir).as_deref(), Some(rel.version.as_str()));
    }

    // Unpacks a package made like tools/package.py's over a folder and checks what moved.
    #[test]
    fn install_over_folder() {
        let base = std::env::temp_dir().join(format!("altimit-update-test-{}", std::process::id()));
        let _ = fs::remove_dir_all(&base);
        let game = base.join("game");
        let pkg = base.join("pkg/IMOQ-online-v2-linux-x64");
        fs::create_dir_all(game.join("memcard")).unwrap();
        fs::create_dir_all(&pkg).unwrap();
        for (f, t) in [("imoq", "old"), ("altimit", "old"), ("imoq.ini", "mine"), ("memcard/a", "save"), ("version.txt", "v1")] {
            fs::write(game.join(f), t).unwrap();
        }
        for f in ["imoq", "altimit", "imoq.ini", "README.txt"] {
            fs::write(pkg.join(format!("{f}{}", if f == "imoq" || f == "altimit" { EXE } else { "" })), "new").unwrap();
        }
        if cfg!(windows) {
            fs::write(game.join("imoq.exe"), "old").unwrap();
        }
        let archive = base.join("p.tar.gz");
        let ok = Command::new("tar").arg("-czf").arg(&archive).arg("-C").arg(base.join("pkg")).arg("IMOQ-online-v2-linux-x64").status().unwrap();
        assert!(ok.success());
        install(&game, &archive, "v2").unwrap();
        let read = |f: &str| fs::read_to_string(game.join(f)).unwrap();
        assert_eq!(read(&format!("imoq{EXE}")), "new");
        assert_eq!(read("README.txt"), "new");
        assert_eq!(read("imoq.ini"), "mine");
        assert_eq!(read("memcard/a"), "save");
        assert_eq!(read("version.txt").trim(), "v2");
        assert!(game.join(format!("imoq{EXE}.old")).exists());
        cleanup(&game);
        assert!(!game.join(format!("imoq{EXE}.old")).exists());
        assert!(!work_dir(&game).exists());
        let _ = fs::remove_dir_all(&base);
    }

    #[test]
    fn older_builds() {
        assert!(older(Some(200), Some(100)));
        assert!(!older(Some(100), Some(200)));
        assert!(!older(Some(100), Some(100))); // (the same commit, or another made the same second)
        assert!(older(Some(100), None)); // an update file from before "built": an older package
        assert!(!older(None, Some(100))); // nothing known here (a development folder): as before
        assert!(!older(None, None));
        let rel = parse(r#"{"commit":"abcdef0","built":1763800000,"linux-x64":{"url":"a.tar.gz"},"windows-x64":{"url":"a.zip"}}"#, "https://x/u.json").unwrap();
        assert_eq!(rel.built, Some(1763800000));
        let rel = parse(r#"{"commit":"abcdef0","linux-x64":{"url":"a.tar.gz"},"windows-x64":{"url":"a.zip"}}"#, "https://x/u.json").unwrap();
        assert_eq!(rel.built, None);
    }

    #[test]
    fn older_package_refused() {
        let base = std::env::temp_dir().join(format!("altimit-older-test-{}", std::process::id()));
        let _ = fs::remove_dir_all(&base);
        let game = base.join("game");
        let pkg = base.join("pkg/IMOQ-online-v1-linux-x64");
        fs::create_dir_all(&game).unwrap();
        fs::create_dir_all(&pkg).unwrap();
        for (f, t) in [(format!("imoq{EXE}"), "new"), (format!("altimit{EXE}"), "new"), ("version.txt".to_owned(), "v2"), ("built.txt".to_owned(), "200")] {
            fs::write(game.join(f), t).unwrap();
        }
        for (f, t) in [(format!("imoq{EXE}"), "old"), (format!("altimit{EXE}"), "old"), ("built.txt".to_owned(), "100")] {
            fs::write(pkg.join(f), t).unwrap();
        }
        let archive = base.join("p.tar.gz");
        let ok = Command::new("tar").arg("-czf").arg(&archive).arg("-C").arg(base.join("pkg")).arg("IMOQ-online-v1-linux-x64").status().unwrap();
        assert!(ok.success());
        assert!(install(&game, &archive, "v1").is_err());
        assert_eq!(fs::read_to_string(game.join(format!("imoq{EXE}"))).unwrap(), "new");
        assert_eq!(fs::read_to_string(game.join("version.txt")).unwrap(), "v2");
        let _ = fs::remove_dir_all(&base);
    }
}
