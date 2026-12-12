// The oracle run on made-up traces (no game data in the repository).
use std::process::Command;

fn run(file: &str) -> (i32, String) {
    let path = format!("{}/tests/{file}", env!("CARGO_MANIFEST_DIR"));
    let out = Command::new(env!("CARGO_BIN_EXE_imoq_oracle")).args(["diff", &path]).output().unwrap();
    (out.status.code().unwrap_or(-1), String::from_utf8_lossy(&out.stdout).into_owned())
}

#[test]
fn matching_trace_passes() {
    let (code, out) = run("sample.jsonl");
    assert_eq!(code, 0, "{out}");
    assert!(out.contains("checked 2: 2 same, 0 different; 0 unreadable; 1 skipped"), "{out}");
    assert!(out.contains("no rule yet for \"drop\": 1 records"), "{out}");
    assert!(out.contains("outcome: protection broken: 1"), "{out}");
}

#[test]
fn differences_fail() {
    let (code, out) = run("wrong.jsonl");
    assert_eq!(code, 1, "{out}");
    assert!(out.contains("dmg 40 (engine 41)"), "{out}");
    assert!(out.contains("draws 1 (engine 2)"), "{out}");
}
