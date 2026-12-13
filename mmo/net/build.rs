// Keep the server revision in sync with cmake/version.cmake.
use std::path::Path;
use std::process::Command;

fn git(args: &[&str]) -> Option<String> {
    let out = Command::new("git").args(args).output().ok()?;
    if !out.status.success() {
        return None;
    }
    Some(String::from_utf8(out.stdout).ok()?.trim().to_string())
}

fn watch(path: &Path) {
    println!("cargo:rerun-if-changed={}", path.display());
}

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rustc-env=IMOQ_VERSION={}", git(&["rev-parse", "HEAD"]).unwrap_or_default());
    if let Some(head) = git(&["rev-parse", "--git-path", "HEAD"]) {
        watch(Path::new(&head));
    }
    if let (Some(dir), Some(branch)) = (git(&["rev-parse", "--git-common-dir"]), git(&["symbolic-ref", "-q", "HEAD"])) {
        let common = Path::new(&dir);
        let reference = common.join(branch);
        if reference.exists() {
            watch(&reference);
        } else {
            // Committing on a packed branch creates a loose ref.
            watch(&common.join("packed-refs"));
            watch(&common.join("refs/heads"));
        }
    }
}
