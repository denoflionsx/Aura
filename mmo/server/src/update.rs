//! Updating the server from inside: reads where the latest package is, downloads it, and puts its
//! files over the server's folder, as the game does itself (port/host/updater.cpp). When, and the
//! restart: updates.rs. curl and tar do the work, as both come with Windows 10 (1803 and later) and
//! every Linux: no crates for HTTP, TLS or archives. Windows' tar is bsdtar, which also reads zip.
//!
//! The source is one JSON file (`--update-url`; else the URL the server was built with,
//! IMOQ_SERVER_UPDATE_URL; else the project's site), which tools/build_mmo_package.py writes as
//! server-update.json beside the packages:
//!     {
//!       "commit": "f50d593c...",            the packages' commit (-dirty: built with changes)
//!       "notes": "what changed",            optional
//!       "built": 1763800000,                when the commit was made (seconds since 1970)
//!       "windows-x64": { "url": "imoq_mmo-f50d593-windows-x64.zip", "size": 123, "sha256": "..." },
//!       "linux-x64": { "url": "imoq_mmo-f50d593-linux-x64.tar.gz", "size": 456, "sha256": "..." }
//!     }
//! A url without a scheme is next to the JSON file. The download is checked against size and
//! sha256. A server whose certificate isn't a public one's (tools/update_server.py's, for testing)
//! is trusted through `--update-ca`.
//!
//! The installed commit is version.txt's first line; a folder without one isn't a package (a
//! development build) and isn't updated. Another commit is an update, unless it's older: built.txt
//! says when the installed commit was made, and a release made before it, or one that doesn't say,
//! is refused, however the update file got there.

use std::fs;
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

pub const DEFAULT_URL: &str = match option_env!("IMOQ_SERVER_UPDATE_URL") {
    Some(u) => u,
    None => "https://dothack.online/server-update.json",
};
const PLATFORM: &str = match (cfg!(windows), cfg!(target_arch = "aarch64")) {
    (true, true) => "windows-arm64",
    (true, false) => "windows-x64",
    (false, true) => "linux-arm64",
    (false, false) => "linux-x64",
};
pub const EXE: &str = if cfg!(windows) { ".exe" } else { "" };
const VERSION_FILE: &str = "version.txt";
const BUILT_FILE: &str = "built.txt";
const WORK: &str = ".update"; // in the server's folder, so its files move into place by rename

/// What an update never touches, should a package ever hold it: the admin's options, the game data
/// made from their disc, their mods and scripts, the server's data and logs.
fn kept(rel: &Path) -> bool {
    let first = rel.components().next().map(|c| c.as_os_str().to_string_lossy().to_lowercase()).unwrap_or_default();
    let name = rel.file_name().map(|n| n.to_string_lossy().to_lowercase()).unwrap_or_default();
    matches!(first.as_str(), "mods" | "server-content" | "mmo-data" | WORK) || matches!(name.as_str(), "imoq_mmo.ini" | "base.zip") || name.ends_with(".log")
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
    // (its first line; the rest is for people. Older packages' VERSION.txt, the same file on
    // Windows, has no commit of its own line: not a package that updates itself)
    let v = v.lines().next()?.trim();
    (v.len() >= 7 && !v.contains(' ')).then(|| v.to_owned())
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
        cmd.creation_flags(0x0800_0000); // CREATE_NO_WINDOW: not in the server's console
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
    text.push_str("user-agent = \"imoq-mmo-updater\"\n");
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
            return Err("the server's certificate isn't trusted (update-ca)".into());
        }
        return Err(if err.is_empty() { format!("curl failed ({})", out.status) } else { err });
    }
    Ok(out.stdout)
}

fn quote(s: &str) -> String {
    format!("\"{}\"", s.replace('\\', "\\\\").replace('"', "\\\""))
}

// ---- asking for the latest packages ----

fn trust(cfg: &mut Vec<String>, ca: Option<&Path>) {
    if let Some(ca) = ca {
        cfg.push(format!("cacert = {}", quote(&ca.to_string_lossy())));
        cfg.push("ssl-no-revoke".into()); // Windows' Schannel: a self-made certificate has no revocation list
    }
}

pub fn check(url: &str, ca: Option<&Path>) -> Result<Release, String> {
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
    let j: serde_json::Value = serde_json::from_str(text).map_err(|_| "the update file isn't valid JSON")?;
    let version = j.get("commit").and_then(|v| v.as_str()).filter(|c| !c.trim().is_empty()).ok_or("the update file has no commit")?;
    let p = j.get(PLATFORM).ok_or_else(|| format!("the update file has no {PLATFORM} package"))?;
    let url = p.get("url").and_then(|v| v.as_str()).filter(|u| !u.is_empty()).ok_or_else(|| format!("the {PLATFORM} package has no url"))?;
    let url = resolve(base, url);
    Ok(Release {
        version: version.trim().to_owned(),
        notes: j.get("notes").and_then(|v| v.as_str()).unwrap_or("").trim().to_owned(),
        asset: url.split(['?', '#']).next().unwrap_or("").rsplit('/').next().unwrap_or("update").to_owned(),
        size: p.get("size").and_then(|v| v.as_u64()).unwrap_or(0),
        sha256: p.get("sha256").and_then(|v| v.as_str()).filter(|h| !h.is_empty()).map(str::to_lowercase),
        built: j.get("built").and_then(|v| v.as_u64()).filter(|b| *b > 0),
        url,
    })
}

// ---- downloading ----

pub fn work_dir(dir: &Path) -> PathBuf {
    dir.join(WORK)
}

/// Downloads the release's package into the work folder, and checks it.
pub fn download(dir: &Path, rel: &Release, ca: Option<&Path>) -> Result<PathBuf, String> {
    let work = work_dir(dir);
    fs::create_dir_all(&work).map_err(|e| format!("couldn't make {}: {e}", work.display()))?;
    let name = rel.asset.replace(['/', '\\'], "_");
    let path = work.join(if name.is_empty() || name == "new" { "update".to_owned() } else { name });
    let _ = fs::remove_file(&path);
    // (given up when nothing comes for a minute)
    let mut cfg = vec![format!("url = {}", quote(&rel.url)), "speed-limit = 1".into(), "speed-time = 60".into()];
    trust(&mut cfg, ca);
    curl(&cfg, Some(&path))?;
    let len = fs::metadata(&path).map(|m| m.len()).unwrap_or(0);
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

fn old_name(path: &Path) -> PathBuf {
    let base = path.as_os_str().to_owned();
    for n in 0.. {
        let mut p = base.clone();
        p.push(if n == 0 { ".old".to_owned() } else { format!(".old{n}") });
        let p = PathBuf::from(p);
        // A previous update's leftover goes, unless it's still running (updates.rs: relaunch).
        if !p.exists() || fs::remove_file(&p).is_ok() {
            return p;
        }
    }
    unreachable!()
}

/// Unpacks a package into the work folder and checks it's a server's, and not older than the one
/// installed: the folder its files are in, for `place`.
pub fn unpack(dir: &Path, archive: &Path) -> Result<PathBuf, String> {
    let staging = work_dir(dir).join("new");
    let _ = fs::remove_dir_all(&staging);
    fs::create_dir_all(&staging).map_err(|e| format!("couldn't make {}: {e}", staging.display()))?;
    let out = quiet(Command::new(system_tool("tar")).arg("-xf").arg(archive).arg("-C").arg(&staging))
        .output()
        .map_err(|e| format!("couldn't run tar: {e}"))?;
    if !out.status.success() {
        return Err(format!("couldn't unpack the package: {}", String::from_utf8_lossy(&out.stderr).trim()));
    }
    let _ = fs::remove_file(archive);
    // (its files at the top, or in one folder)
    let mut root = staging;
    let entries: Vec<_> = fs::read_dir(&root).map_err(|e| e.to_string())?.flatten().collect();
    if entries.len() == 1 && entries[0].path().is_dir() {
        root = entries[0].path();
    }
    if !root.join(format!("imoq_mmo{EXE}")).is_file() || installed_version(&root).is_none() {
        return Err("the download isn't an imoq_mmo package".into());
    }
    // The package's own date, whatever the update file said.
    if older(installed_built(dir), installed_built(&root)) {
        return Err("the package is older than the server installed here: not installed".into());
    }
    Ok(root)
}

/// Puts an unpacked package's files over the server's folder (all but kept()'s), each moved into
/// place by rename after the file it replaces is renamed aside: Windows lets a running executable
/// (this server) be renamed but not overwritten. Any failure puts the old files back. The files
/// renamed aside go on the next start (cleanup).
pub fn place(dir: &Path, root: &Path) -> Result<(), String> {
    let mut list = Vec::new();
    files(root, Path::new(""), &mut list).map_err(|e| format!("couldn't read the package: {e}"))?;
    list.retain(|r| !kept(r));
    // (the version last: a folder half updated, the machine stopped meanwhile, still asks for it)
    list.sort_by_key(|r| (r == Path::new(VERSION_FILE) || r == Path::new(BUILT_FILE), r.clone()));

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
    // (beside any the last update left: the program waiting for this one, updates.rs)
    let list = work_dir(dir).join("old.txt");
    let mut olds = fs::read_to_string(&list).unwrap_or_default();
    for o in moved.iter().filter_map(|(_, o)| o.as_ref()) {
        olds += &format!("{}\n", o.display());
    }
    let _ = fs::write(&list, olds);
    let _ = fs::remove_dir_all(work_dir(dir).join("new"));
    Ok(())
}

/// At start: removes what the last update renamed aside, and anything it left half done.
pub fn cleanup(dir: &Path) {
    let work = work_dir(dir);
    if !work.is_dir() {
        return;
    }
    let list = work.join("old.txt");
    let text = fs::read_to_string(&list).unwrap_or_default();
    let mut left = Vec::new();
    for line in text.lines().filter(|l| !l.is_empty()) {
        let p = Path::new(line);
        // Only what place() made: <file>.old or .oldN, in this folder.
        let ours = p.starts_with(dir) && p.extension().is_some_and(|e| e.to_string_lossy().starts_with("old"));
        if ours && p.exists() && fs::remove_file(p).is_err() {
            left.push(line);
        }
    }
    let _ = fs::remove_dir_all(&work);
    if !left.is_empty() && fs::create_dir_all(&work).is_ok() {
        let _ = fs::write(&list, left.join("\n") + "\n");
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
            "windows-x64":{"url":"server-windows-x64.zip","size":10,"sha256":"ABCD"},
            "windows-arm64":{"url":"server-windows-arm64.zip","size":10,"sha256":"ABCD"},
            "linux-x64":{"url":"https://other.example/linux-x64.tar.gz"},
            "linux-arm64":{"url":"https://other.example/linux-arm64.tar.gz"}}"#;
        let release = parse(text, "https://host.example/imoq/server-update.json?x=1").unwrap();
        assert_eq!(release.version, "f50d593c0ffee");
        assert_eq!(release.notes, "Fixes");
        if cfg!(windows) {
            assert_eq!(release.url, format!("https://host.example/imoq/server-{PLATFORM}.zip"));
            assert_eq!((release.size, release.sha256.as_deref()), (10, Some("abcd")));
            assert_eq!(release.asset, format!("server-{PLATFORM}.zip"));
        }
        else {
            assert_eq!(release.url, format!("https://other.example/{PLATFORM}.tar.gz"));
            assert_eq!((release.size, release.sha256.as_deref()), (0, None));
            assert_eq!(release.asset, format!("{PLATFORM}.tar.gz"));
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
    fn keeps_the_admins_files() {
        for p in ["imoq_mmo.ini", "base.zip", "mods/x/DATA/a.ccs", "server-content/a.lua", "mmo-data/mmo.db", "server.log", ".update/x"] {
            assert!(kept(Path::new(p)), "{p}");
        }
        for p in ["imoq_mmo.exe", "imoq_mmo", "imoq_mmo.ini.example", "mmo-admins.md", "version.txt", "built.txt"] {
            assert!(!kept(Path::new(p)), "{p}");
        }
    }

    /// A server's folder and a package of one, at these dates: (the folder, the package's archive).
    fn folders(name: &str, installed: u64, package: u64) -> (PathBuf, PathBuf, PathBuf) {
        let base = std::env::temp_dir().join(format!("imoq_mmo_update_{name}_{}", std::process::id()));
        let _ = fs::remove_dir_all(&base);
        let (dir, pkg) = (base.join("server"), base.join("pkg"));
        fs::create_dir_all(dir.join("mmo-data")).unwrap();
        fs::create_dir_all(&pkg).unwrap();
        let exe = format!("imoq_mmo{EXE}");
        for (f, t) in [(exe.as_str(), "old"), ("imoq_mmo.ini", "mine"), ("mmo-data/mmo.db", "data"), ("version.txt", "aaaaaaa\nold"), ("built.txt", &installed.to_string())] {
            fs::write(dir.join(f), t).unwrap();
        }
        for (f, t) in [(exe.as_str(), "new"), ("imoq_mmo.ini", "theirs"), ("mmo-admins.md", "new"), ("version.txt", "bbbbbbb\nnew"), ("built.txt", &package.to_string())] {
            fs::write(pkg.join(f), t).unwrap();
        }
        let archive = base.join("p.tar.gz");
        assert!(Command::new(system_tool("tar")).arg("-czf").arg(&archive).arg("-C").arg(&pkg).arg(".").status().unwrap().success());
        (base, dir, archive)
    }

    #[test]
    fn a_package_goes_over_the_folder() {
        let (base, dir, archive) = folders("place", 100, 200);
        let read = |f: &str| fs::read_to_string(dir.join(f)).unwrap();
        let root = unpack(&dir, &archive).unwrap();
        assert_eq!(read(&format!("imoq_mmo{EXE}")), "old", "nothing placed yet");
        place(&dir, &root).unwrap();
        assert_eq!(read(&format!("imoq_mmo{EXE}")), "new");
        assert_eq!(read("mmo-admins.md"), "new");
        assert_eq!(read("imoq_mmo.ini"), "mine");
        assert_eq!(read("mmo-data/mmo.db"), "data");
        assert_eq!(installed_version(&dir).as_deref(), Some("bbbbbbb"));
        assert_eq!(installed_built(&dir), Some(200));
        let old = dir.join(format!("imoq_mmo{EXE}.old"));
        assert!(old.exists());
        cleanup(&dir);
        assert!(!old.exists() && !work_dir(&dir).exists());
        let _ = fs::remove_dir_all(&base);
    }

    #[test]
    fn an_older_package_is_refused() {
        let (base, dir, archive) = folders("older", 200, 100);
        assert!(unpack(&dir, &archive).unwrap_err().contains("older"));
        assert_eq!(installed_version(&dir).as_deref(), Some("aaaaaaa"));
        let _ = fs::remove_dir_all(&base);
    }

    #[test]
    fn old_version_text_is_no_package() {
        let dir = std::env::temp_dir().join(format!("imoq_mmo_update_text_{}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        fs::write(dir.join("version.txt"), "imoq_mmo, online 0382f54 (2026-12-11): game protocol 4\n").unwrap();
        assert_eq!(installed_version(&dir), None);
        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn older_builds() {
        assert!(older(Some(200), Some(100)));
        assert!(!older(Some(100), Some(200)));
        assert!(!older(Some(100), Some(100))); // (the same commit, or another made the same second)
        assert!(older(Some(100), None)); // an update file from before "built": an older package
        assert!(!older(None, Some(100))); // nothing known here (a development folder): as before
        assert!(!older(None, None));
        let rel = parse(r#"{"commit":"abcdef0","built":1763800000,"linux-x64":{"url":"a.tar.gz"},"windows-x64":{"url":"a.zip"},"linux-arm64":{"url":"a.tar.gz"},"windows-arm64":{"url":"a.zip"}}"#, "https://x/u.json").unwrap();
        assert_eq!(rel.built, Some(1763800000));
        let rel = parse(r#"{"commit":"abcdef0","linux-x64":{"url":"a.tar.gz"},"windows-x64":{"url":"a.zip"},"linux-arm64":{"url":"a.tar.gz"},"windows-arm64":{"url":"a.zip"}}"#, "https://x/u.json").unwrap();
        assert_eq!(rel.built, None);
    }
}
