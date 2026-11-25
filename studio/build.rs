// The characters the game's text can hold: every code point of the CP932 tables the port's text
// encoder uses (port/assets/cp932.inc, made by tools/gen_cp932.py), as a sorted list.
use std::fmt::Write as _;

fn numbers_after<'a>(text: &'a str, marker: &str) -> impl Iterator<Item = i64> + 'a {
    let start = text.find(marker).map(|p| p + text[p..].find('{').unwrap() + 1).unwrap_or(text.len());
    let end = start + text[start..].find('}').unwrap_or(0);
    text[start..end].split(',').filter_map(|n| {
        let n = n.trim();
        match n.strip_prefix("0x").or_else(|| n.strip_prefix("0X")) {
            Some(h) => i64::from_str_radix(h, 16).ok(),
            None => n.parse().ok(),
        }
    })
}

fn main() {
    let src = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../port/assets/cp932.inc");
    println!("cargo:rerun-if-changed={}", src.display());
    let text = std::fs::read_to_string(&src).unwrap_or_default();
    let mut cps: Vec<i64> = numbers_after(&text, "kCp932Single").filter(|&c| c >= 0).collect();
    cps.extend(numbers_after(&text, "kCp932Pair").filter(|&c| c > 0));
    if cps.is_empty() {
        cps.extend(0x20..0x7F); // (no table beside the source: ASCII only)
    }
    cps.sort_unstable();
    cps.dedup();
    let mut out = String::from("pub static ENCODABLE: &[u32] = &[");
    for c in cps {
        let _ = write!(out, "{c},");
    }
    out.push_str("];\n");
    std::fs::write(std::path::Path::new(&std::env::var("OUT_DIR").unwrap()).join("cp932.rs"), out).unwrap();
}
