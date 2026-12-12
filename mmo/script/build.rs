// Lua 5.5 from the repository's third_party/lua (the engine server's too): its core and the
// libraries scripts get (base, table, string, math, utf8, coroutine). Not io, os, package or debug:
// the sandbox opens none of them (docs/server-scripting.md: Principles).
fn main() {
    let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../third_party/lua");
    let skip = ["lua.c", "luac.c", "onelua.c", "ltests.c", "linit.c", "liolib.c", "loslib.c", "loadlib.c", "ldblib.c"];
    let mut b = cc::Build::new();
    b.include(&dir).warnings(false).opt_level(2);
    let mut n = 0;
    for e in std::fs::read_dir(&dir).expect("third_party/lua (git submodule update --init third_party/lua)") {
        let p = e.unwrap().path();
        let name = p.file_name().unwrap().to_string_lossy().to_string();
        if p.extension().is_some_and(|x| x == "c") && !skip.contains(&name.as_str()) {
            println!("cargo:rerun-if-changed={}", p.display());
            b.file(&p);
            n += 1;
        }
    }
    assert!(n > 20, "third_party/lua has only {n} sources");
    b.compile("lua55");
}
