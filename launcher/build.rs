// The Windows build's icon: the ALTIMIT logo (src/logo.rs), drawn here into an .ico and linked
// in as resource 1 through llvm-mingw's windres (tools/build_launcher.sh puts it on PATH).
#[path = "src/logo.rs"]
mod logo;

use std::env;
use std::fs;
use std::path::PathBuf;
use std::process::Command;

// An .ico of 32-bit images (bitmaps with their alpha, and the AND mask Windows still expects).
fn ico(sizes: &[u32]) -> Vec<u8> {
    let mut images: Vec<(u32, Vec<u8>)> = Vec::new();
    for &s in sizes {
        // Cream triangles on the theme's dark brown hexagon (style guide: complementary, primary).
        let px = logo::rgba(s, [0xE0, 0xC9, 0xA8, 0xFF], Some([0x66, 0x33, 0x00, 0xFF]));
        let mut d = Vec::new();
        let header = |d: &mut Vec<u8>, v: u32| d.extend_from_slice(&v.to_le_bytes());
        header(&mut d, 40);
        header(&mut d, s);
        header(&mut d, s * 2); // the colour rows, then the mask's
        d.extend_from_slice(&1u16.to_le_bytes());
        d.extend_from_slice(&32u16.to_le_bytes());
        for _ in 0..6 {
            header(&mut d, 0);
        }
        for y in (0..s).rev() {
            for x in 0..s {
                let i = ((y * s + x) * 4) as usize;
                d.extend_from_slice(&[px[i + 2], px[i + 1], px[i], px[i + 3]]);
            }
        }
        let mask_row = ((s + 31) / 32 * 4) as usize;
        d.extend(std::iter::repeat(0u8).take(mask_row * s as usize));
        images.push((s, d));
    }
    let mut out = Vec::new();
    out.extend_from_slice(&[0, 0, 1, 0]);
    out.extend_from_slice(&(images.len() as u16).to_le_bytes());
    let mut offset = 6 + 16 * images.len() as u32;
    for (s, d) in &images {
        out.push((*s % 256) as u8);
        out.push((*s % 256) as u8);
        out.extend_from_slice(&[0, 0]);
        out.extend_from_slice(&1u16.to_le_bytes());
        out.extend_from_slice(&32u16.to_le_bytes());
        out.extend_from_slice(&(d.len() as u32).to_le_bytes());
        out.extend_from_slice(&offset.to_le_bytes());
        offset += d.len() as u32;
    }
    for (_, d) in &images {
        out.extend_from_slice(d);
    }
    out
}

// GAME_BUILD from the game's port/net/online_build.h, so the two never disagree.
fn online_build() {
    let header = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap()).join("../port/net/online_build.h");
    println!("cargo:rerun-if-changed={}", header.display());
    let text = fs::read_to_string(&header).expect("port/net/online_build.h");
    let build: u32 = text
        .lines()
        .find_map(|l| l.trim().strip_prefix("#define IMOQ_ONLINE_BUILD").map(|v| v.trim().parse().expect("IMOQ_ONLINE_BUILD's number")))
        .expect("#define IMOQ_ONLINE_BUILD in port/net/online_build.h");
    let out = PathBuf::from(env::var("OUT_DIR").unwrap()).join("online_build.rs");
    fs::write(out, format!("const GAME_BUILD: u32 = {build};\n")).unwrap();
}

fn main() {
    online_build();
    println!("cargo:rerun-if-changed=src/logo.rs");
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-env-changed=IMOQ_UPDATE_URL"); // src/update.rs: the default update source
    // ... and a certificate it trusts (tools/update_server.py's): built in, as the file's text.
    println!("cargo:rerun-if-env-changed=IMOQ_UPDATE_CA");
    let ca = match env::var("IMOQ_UPDATE_CA") {
        Ok(path) if !path.is_empty() => {
            // Cargo runs this in launcher/: a relative path may be the repository's (where
            // tools/package.py and tools/update_server.py run), or launcher/'s.
            let manifest = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
            let tried = [PathBuf::from(&path), manifest.parent().unwrap().join(&path), manifest.join(&path)];
            let found = tried.iter().find(|p| p.is_file()).unwrap_or_else(|| {
                let list: Vec<String> = tried.iter().map(|p| p.display().to_string()).collect();
                panic!("IMOQ_UPDATE_CA: no certificate at {path} (tried {})", list.join(", "))
            });
            println!("cargo:rerun-if-changed={}", found.display());
            fs::read_to_string(found).unwrap_or_else(|e| panic!("IMOQ_UPDATE_CA: {}: {e}", found.display()))
        }
        _ => String::new(),
    };
    fs::write(PathBuf::from(env::var("OUT_DIR").unwrap()).join("update_ca.pem"), ca).unwrap();
    if env::var("CARGO_CFG_TARGET_OS").as_deref() != Ok("windows") {
        return;
    }
    let out = PathBuf::from(env::var("OUT_DIR").unwrap());
    let icon = out.join("altimit.ico");
    fs::write(&icon, ico(&[16, 24, 32, 48, 64, 128, 256])).unwrap();
    let rc = out.join("altimit.rc");
    fs::write(&rc, format!("1 ICON \"{}\"\n", icon.display().to_string().replace('\\', "/"))).unwrap();
    let obj = out.join("altimit_icon.o");
    let windres = env::var("WINDRES").unwrap_or_else(|_| "x86_64-w64-mingw32-windres".into());
    let ok = Command::new(&windres)
        .args(["-O", "coff", "-i"])
        .arg(&rc)
        .arg("-o")
        .arg(&obj)
        .status()
        .map(|s| s.success())
        .unwrap_or(false);
    if ok {
        println!("cargo:rustc-link-arg-bins={}", obj.display());
    }
    else {
        println!("cargo:warning=no icon: {windres} failed (put llvm-mingw's bin folder on PATH, or set WINDRES)");
    }
}
