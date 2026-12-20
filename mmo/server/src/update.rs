//! Download and stage an Aura server package. The running server decides when to restart.

use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};
use std::process::Command;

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
const WORK: &str = ".update";

fn kept(rel: &Path) -> bool {
    let first = rel.components().next().map(|c| c.as_os_str().to_string_lossy().to_lowercase()).unwrap_or_default();
    let name = rel.file_name().map(|n| n.to_string_lossy().to_lowercase()).unwrap_or_default();
    matches!(first.as_str(), "mods" | "server-content" | "mmo-data" | WORK) || matches!(name.as_str(), "imoq_mmo.ini" | "base.zip") || name.ends_with(".log")
}

#[derive(Clone, Debug)]
pub struct Release {
    pub version: String,
    pub notes: String,
    pub asset: String,
    url: String,
    pub size: u64, // 0: unknown
    sha256: Option<String>,
    pub built: Option<u64>,
}

pub fn installed_version(dir: &Path) -> Option<String> {
    let v = fs::read_to_string(dir.join(VERSION_FILE)).ok()?;
    // Older VERSION.txt files lack a commit on the first line.
    let v = v.lines().next()?.trim();
    (v.len() >= 7 && !v.contains(' ')).then(|| v.to_owned())
}

pub fn installed_built(dir: &Path) -> Option<u64> {
    fs::read_to_string(dir.join(BUILT_FILE)).ok()?.trim().parse().ok()
}

pub fn older(installed: Option<u64>, release: Option<u64>) -> bool {
    // Undated packages predate built.txt.
    release < installed
}

fn split_version(v: &str) -> (&str, &str) {
    match v.find("-dirty") {
        Some(i) => (&v[..i], &v[i..]),
        None => (v, ""),
    }
}

// Match abbreviated commits only when dirty suffixes agree.
pub fn same_commit(a: &str, b: &str) -> bool {
    let (a, b) = (a.trim().to_lowercase(), b.trim().to_lowercase());
    let ((ac, ad), (bc, bd)) = (split_version(&a), split_version(&b));
    ad == bd && ac.len().min(bc.len()) >= 7 && (ac.starts_with(bc) || bc.starts_with(ac))
}

pub fn short(commit: &str) -> String {
    let (commit, suffix) = split_version(commit.trim());
    format!("{commit:.7}{suffix}")
}

pub fn quiet(cmd: &mut Command) -> &mut Command {
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x0800_0000); // CREATE_NO_WINDOW
    }
    cmd
}

pub fn system_tool(name: &str) -> PathBuf {
    // Windows tar accepts ZIP archives.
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

fn curl(url: &str, ca: Option<&Path>, out: Option<&Path>) -> Result<Vec<u8>, String> {
    let mut cmd = Command::new(system_tool("curl"));
    cmd.args(["-q", "--fail", "--silent", "--show-error", "--location", "--globoff", "--proto", "=https",
              "--connect-timeout", "20", "--user-agent", "Aura-server-updater", "--url", url]);
    if let Some(ca) = ca {
        cmd.arg("--cacert").arg(ca);
        if cfg!(windows) {
            cmd.arg("--ssl-no-revoke");
        }
    }
    if let Some(path) = out {
        cmd.args(["--speed-limit", "1", "--speed-time", "60", "-o"]).arg(path);
    }
    else {
        cmd.args(["--max-time", "30"]);
    }
    let out = quiet(&mut cmd).output().map_err(|error| format!("couldn't run curl: {error}"))?;
    if !out.status.success() {
        let err = String::from_utf8_lossy(&out.stderr).lines().next().unwrap_or("").trim().replace("curl: ", "");
        if err.starts_with("(60)") {
            return Err("the server's certificate isn't trusted (update-ca in imoq_mmo.ini)".into());
        }
        return Err(if err.is_empty() { format!("curl failed ({})", out.status) } else { err });
    }
    Ok(out.stdout)
}

pub fn check(url: &str, ca: Option<&Path>) -> Result<Release, String> {
    let url = url.trim();
    if url.is_empty() {
        return Err("missing update-url in imoq_mmo.ini".into());
    }
    let body = curl(url, ca, None)?;
    parse(&String::from_utf8_lossy(&body), url)
}

fn resolve(base: &str, url: &str) -> String {
    if url.contains("://") {
        return url.to_owned();
    }
    let dir = base.split(['?', '#']).next().unwrap_or(base);
    let dir = &dir[..dir.rfind('/').map(|i| i + 1).unwrap_or(dir.len())];
    format!("{dir}{}", url.trim_start_matches("./"))
}

fn parse(text: &str, base: &str) -> Result<Release, String> {
    let manifest: serde_json::Value = serde_json::from_str(text).map_err(|error| format!("Invalid update file: {error}"))?;
    let version = manifest["commit"].as_str().map(str::trim).filter(|commit| !commit.is_empty()).ok_or("the update file has no commit")?;
    let package = manifest.get(PLATFORM).ok_or_else(|| format!("the update file has no {PLATFORM} package"))?;
    let url = package["url"].as_str().filter(|u| !u.is_empty()).ok_or_else(|| format!("the {PLATFORM} package has no url"))?;
    let url = resolve(base, url);
    if package.get("size").is_some_and(|size| !size.is_u64()) || manifest.get("built").is_some_and(|time| !time.is_u64()) {
        return Err("invalid build date or package size".into());
    }
    Ok(Release {
        version: version.to_owned(),
        notes: manifest["notes"].as_str().unwrap_or_default().trim().to_owned(),
        asset: url.split(['?', '#']).next().unwrap_or("").rsplit('/').next().unwrap_or("update").to_owned(),
        size: package["size"].as_u64().unwrap_or(0),
        sha256: package["sha256"].as_str().filter(|hash| !hash.is_empty()).map(str::to_lowercase),
        built: manifest["built"].as_u64().filter(|&time| time > 0),
        url,
    })
}

fn work_dir(dir: &Path) -> PathBuf {
    dir.join(WORK)
}

pub fn download(dir: &Path, rel: &Release, ca: Option<&Path>) -> Result<PathBuf, String> {
    let work = work_dir(dir);
    fs::create_dir_all(&work).map_err(|error| format!("couldn't make {}: {error}", work.display()))?;
    let path = work.join("package");
    let _ = fs::remove_file(&path);
    curl(&rel.url, ca, Some(&path))?;
    let len = fs::metadata(&path).map_err(|error| error.to_string())?.len();
    if rel.size != 0 && len != rel.size {
        return Err(format!("the download is {len} bytes, not {}", rel.size));
    }
    if let Some(want) = &rel.sha256 {
        let got = fs::File::open(&path).and_then(digest).map_err(|error| format!("couldn't read the download: {error}"))?;
        if &got != want {
            let _ = fs::remove_file(&path);
            return Err("the download doesn't match the update file's checksum".into());
        }
    }
    Ok(path)
}

fn files(root: &Path, rel: &Path, out: &mut Vec<PathBuf>) -> std::io::Result<()> {
    for e in fs::read_dir(root.join(rel))? {
        let e = e?;
        let r = rel.join(e.file_name());
        let kind = e.file_type()?;
        if kind.is_dir() {
            files(root, &r, out)?;
        }
        else if kind.is_file() {
            out.push(r);
        }
        else {
            return Err(std::io::Error::other("unexpected archive entry"));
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
        if !p.exists() {
            return p;
        }
    }
    unreachable!()
}

pub fn unpack(dir: &Path, archive: &Path, expected_version: &str) -> Result<PathBuf, String> {
    let staging = work_dir(dir).join("new");
    if staging.exists() {
        fs::remove_dir_all(&staging).map_err(|error| format!("couldn't clear {}: {error}", staging.display()))?;
    }
    fs::create_dir_all(&staging).map_err(|e| format!("couldn't make {}: {e}", staging.display()))?;
    // Pass the archive by handle so Windows tar never has to decode the installation path.
    let input = fs::File::open(archive).map_err(|error| error.to_string())?;
    let flags = if cfg!(windows) { "-xf" } else { "-xzf" };
    let out = quiet(Command::new(system_tool("tar")).args([flags, "-"]).stdin(input).current_dir(&staging))
        .output()
        .map_err(|e| format!("couldn't run tar: {e}"))?;
    if !out.status.success() {
        return Err(format!("couldn't unpack the package: {}", String::from_utf8_lossy(&out.stderr).trim()));
    }
    let _ = fs::remove_file(archive);
    let entries = fs::read_dir(&staging)
        .and_then(|entries| entries.collect::<Result<Vec<_>, _>>())
        .map_err(|error| error.to_string())?;
    let root = match entries.as_slice() {
        [folder] if folder.file_type().is_ok_and(|kind| kind.is_dir()) => folder.path(),
        _ => staging,
    };
    let invalid = "the download isn't an Aura server package";
    if !root.join(format!("imoq_mmo{EXE}")).is_file() {
        return Err(invalid.into());
    }
    let version = installed_version(&root).ok_or(invalid)?;
    if older(installed_built(dir), installed_built(&root)) {
        return Err("the package is older than the server installed here: not installed".into());
    }
    if !same_commit(&version, expected_version) {
        return Err("the server package does not match the update manifest".into());
    }
    Ok(root)
}

// Windows permits renaming the running server. Keep the old files until restart.
pub fn place(dir: &Path, root: &Path) -> Result<(), String> {
    let mut list = Vec::new();
    files(root, Path::new(""), &mut list).map_err(|e| format!("couldn't read the package: {e}"))?;
    list.retain(|r| !kept(r));
    // Replace the version last so an interrupted update is retried.
    let last = |path: &Path| path == Path::new(VERSION_FILE) || path == Path::new(BUILT_FILE);
    list.sort_by(|a, b| (last(a), a).cmp(&(last(b), b)));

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
            if let Err(error) = fs::create_dir_all(parent) {
                undo(&moved);
                return Err(format!("could not create {}: {error}", parent.display()));
            }
        }
        let old = if let Ok(metadata) = target.metadata() {
            if !metadata.is_file() {
                undo(&moved);
                return Err(format!("expected a file at {}", target.display()));
            }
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
    let list = work_dir(dir).join("old.txt");
    let mut olds = fs::read_to_string(&list).unwrap_or_default();
    for o in moved.iter().filter_map(|(_, o)| o.as_ref()) {
        olds += &format!("{}\n", o.display());
    }
    let _ = fs::write(&list, olds);
    let _ = fs::remove_dir_all(work_dir(dir).join("new"));
    Ok(())
}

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
        let ours = p.strip_prefix(dir).is_ok_and(|path| path.components().all(|c| matches!(c, std::path::Component::Normal(_))))
            && p.extension().and_then(|e| e.to_str()?.strip_prefix("old")).is_some_and(|n| n.bytes().all(|b| b.is_ascii_digit()));
        if ours && p.exists() && fs::remove_file(p).is_err() {
            left.push(line);
        }
    }
    let _ = fs::remove_dir_all(&work);
    if !left.is_empty() && fs::create_dir_all(&work).is_ok() {
        let _ = fs::write(&list, left.join("\n") + "\n");
    }
}

fn digest(mut input: impl Read) -> std::io::Result<String> {
    use sha2::{Digest, Sha256};

    let mut hash = Sha256::new();
    let mut bytes = [0; 16384];
    loop {
        let count = input.read(&mut bytes)?;
        if count == 0 {
            return Ok(crate::hex(&hash.finalize()));
        }
        hash.update(&bytes[..count]);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn known() {
        assert_eq!(digest(&b""[..]).unwrap(), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
        assert_eq!(digest(&b"abc"[..]).unwrap(), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        let a = vec![b'a'; 1_000_000];
        assert_eq!(digest(&a[..]).unwrap(), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    }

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
        let (flags, file) = if cfg!(windows) { ("-caf", "p.zip") } else { ("-czf", "p.tar.gz") };
        let archive = base.join(file);
        assert!(Command::new(system_tool("tar")).current_dir(&base).args([flags, file, "-C", "pkg", "."]).status().unwrap().success());
        (base, dir, archive)
    }

    #[test]
    fn a_package_goes_over_the_folder() {
        let (base, dir, archive) = folders("place", 100, 200);
        let read = |f: &str| fs::read_to_string(dir.join(f)).unwrap();
        let root = unpack(&dir, &archive, "bbbbbbb").unwrap();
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
        assert!(unpack(&dir, &archive, "bbbbbbb").unwrap_err().contains("older"));
        assert_eq!(installed_version(&dir).as_deref(), Some("aaaaaaa"));
        let _ = fs::remove_dir_all(&base);
    }

    #[test]
    fn a_mismatched_package_is_refused() {
        let (base, dir, archive) = folders("mismatch", 100, 200);
        assert!(unpack(&dir, &archive, "ccccccc").unwrap_err().contains("manifest"));
        fs::remove_dir_all(base).unwrap();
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
        let manifest = |built: &str| {
            let json = format!(r#"{{"commit":"abcdef0",{built}"{PLATFORM}":{{"url":"package"}}}}"#);
            parse(&json, "https://x/server-update.json")
        };
        assert_eq!(manifest(r#""built":1763800000,"#).unwrap().built, Some(1763800000));
        assert_eq!(manifest("").unwrap().built, None);
        assert!(manifest(r#""built":-1,"#).is_err());
    }

    #[test]
    fn failed_install_restores_files() {
        let (base, dir, archive) = folders("rollback", 100, 200);
        let root = unpack(&dir, &archive, "bbbbbbb").unwrap();
        fs::write(dir.join("a.txt"), "original").unwrap();
        fs::write(root.join("a.txt"), "updated").unwrap();
        fs::create_dir(dir.join("mmo-admins.md")).unwrap();
        assert!(place(&dir, &root).is_err());
        assert_eq!(fs::read_to_string(dir.join("a.txt")).unwrap(), "original");
        assert!(dir.join("mmo-admins.md").is_dir());
        assert_eq!(installed_version(&dir).as_deref(), Some("aaaaaaa"));
        fs::remove_dir_all(base).unwrap();
    }
}
