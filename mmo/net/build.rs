// The commit the build is made from, as imoq_net::VERSION (cmake/version.cmake does the same for
// the game): sessions only let in games of the same one. "" without git: not checked.
use std::path::Path;
use std::process::Command;

fn git(args: &[&str]) -> Option<String> {
    let out = Command::new("git").args(args).output().ok()?;
    if !out.status.success() {
        return None;
    }
    Some(String::from_utf8(out.stdout).ok()?.trim().to_string())
}

fn watch(path: &str) {
    if Path::new(path).exists() {
        println!("cargo:rerun-if-changed={path}");
    }
}

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rustc-env=IMOQ_VERSION={}", git(&["rev-parse", "HEAD"]).unwrap_or_default());
    // looked at again when HEAD moves: its file, the branch's ref, packed refs
    if let Some(dir) = git(&["rev-parse", "--absolute-git-dir"]) {
        watch(&format!("{dir}/HEAD"));
    }
    if let (Some(common), Some(head)) = (git(&["rev-parse", "--git-common-dir"]), git(&["symbolic-ref", "-q", "HEAD"])) {
        let common = std::fs::canonicalize(&common).map(|p| p.display().to_string()).unwrap_or(common);
        watch(&format!("{common}/{head}"));
        watch(&format!("{common}/packed-refs"));
    }
}
