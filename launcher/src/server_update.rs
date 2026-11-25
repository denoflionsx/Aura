// imoq_server_update: the dedicated server's updater, on the command line (a server has no
// launcher). It reads its own update file, server-update.json (tools/package.py writes it beside
// the server packages, in update.json's form: launcher/src/update.rs), and puts the latest server
// package over the server's folder, keeping what's the admin's: imoq.ini, server-content/ (the
// scripts), server-data/ (what they keep, server-kept characters), instances/, base.zip, the
// saves and logs (update.rs: kept).
//
//   imoq_server_update [--check] [--url URL] [--ca FILE] [--dir DIR]
//
//   (none)      install the latest server package, if it's another (and not an older) build
//   --check     only say whether there's one (exit code 10 when there is)
//   --url URL   the update file (else server-update.ini's update-url, else the URL it was built
//               with, IMOQ_SERVER_UPDATE_URL, else https://dothack.online/server-update.json)
//   --ca FILE   trust this certificate for the update server (else server-update.ini's update-ca)
//   --dir DIR   the server's folder (else this program's)
//
// Stop the server (and its instances, and a lobby run from this folder) first: a running
// imoq_server or imoq_lobby is refused. Exit codes: 0 done or up to date, 10 an update is there
// (--check), 1 an error, 2 the folder isn't a server package (no version.txt).

#[allow(dead_code)]
#[path = "config.rs"]
mod config;
#[allow(dead_code)]
#[path = "update.rs"]
mod update;

use std::io::Write;
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};

const SITE_URL: &str = "https://dothack.online/server-update.json";
const DEFAULT_URL: &str = match option_env!("IMOQ_SERVER_UPDATE_URL") {
    Some(u) => u,
    None => SITE_URL,
};

struct Args {
    check: bool,
    url: Option<String>,
    ca: Option<String>,
    dir: Option<PathBuf>,
}

fn usage() -> ! {
    eprintln!("usage: imoq_server_update [--check] [--url URL] [--ca FILE] [--dir DIR]");
    eprintln!("  installs the latest IMOQ server package over this folder (stop the server first);");
    eprintln!("  --check only says whether there is one. Your imoq.ini, server-content/, server-data/,");
    eprintln!("  instances/, base.zip, saves and logs are kept.");
    std::process::exit(1);
}

fn parse_args() -> Args {
    let mut a = Args { check: false, url: None, ca: None, dir: None };
    let mut it = std::env::args().skip(1);
    while let Some(arg) = it.next() {
        match arg.as_str() {
            "--check" => a.check = true,
            "--url" => a.url = Some(it.next().unwrap_or_else(|| usage())),
            "--ca" => a.ca = Some(it.next().unwrap_or_else(|| usage())),
            "--dir" => a.dir = Some(PathBuf::from(it.next().unwrap_or_else(|| usage()))),
            "-h" | "--help" => usage(),
            other => {
                eprintln!("unknown option {other}");
                usage();
            }
        }
    }
    a
}

fn mib(n: u64) -> String {
    format!("{:.1} MiB", n as f64 / (1024.0 * 1024.0))
}

fn main() {
    let args = parse_args();
    let dir = match &args.dir {
        Some(d) => d.clone(),
        None => std::env::current_exe().ok().and_then(|e| e.parent().map(|p| p.to_path_buf())).unwrap_or_else(|| PathBuf::from(".")),
    };
    update::cleanup(&dir); // (what the last update renamed aside)
    let Some(have) = update::installed_version(&dir) else {
        eprintln!("{} isn't a server package's folder (no version.txt): nothing to update", dir.display());
        std::process::exit(2);
    };
    let own = config::Ini::load(&dir.join("server-update.ini"));
    let url = args.url.clone().unwrap_or_else(|| own.get_or("update-url", DEFAULT_URL));
    let ca = update::ca_file(&dir, &args.ca.clone().unwrap_or_else(|| own.get_or("update-ca", "")));
    println!("Installed: build {}", update::short(&have));
    println!("Checking {url}");
    let rel = match update::check(&url, ca.as_deref()) {
        Ok(r) => r,
        Err(e) => {
            eprintln!("couldn't check for an update: {e}");
            std::process::exit(1);
        }
    };
    if update::same_commit(&have, &rel.version) {
        println!("Up to date.");
        return;
    }
    if update::older(update::installed_built(&dir), rel.built) {
        println!("The update file offers build {}, older than this one: not installed.", update::short(&rel.version));
        return;
    }
    let size = if rel.size > 0 { format!(" ({})", mib(rel.size)) } else { String::new() };
    println!("Build {} is available{size}.", update::short(&rel.version));
    if !rel.notes.is_empty() {
        println!("{}", rel.notes);
    }
    if args.check {
        std::process::exit(10);
    }

    println!("Downloading {}", rel.asset);
    let progress = AtomicU64::new(0);
    let done = AtomicBool::new(false);
    let result = std::thread::scope(|s| {
        s.spawn(|| {
            let mut shown = u64::MAX;
            while !done.load(Ordering::Relaxed) {
                let now = progress.load(Ordering::Relaxed);
                if now != shown {
                    shown = now;
                    if rel.size > 0 {
                        print!("\r  {} of {} ({}%)   ", mib(now), mib(rel.size), now * 100 / rel.size.max(1));
                    }
                    else {
                        print!("\r  {}   ", mib(now));
                    }
                    let _ = std::io::stdout().flush();
                }
                std::thread::sleep(std::time::Duration::from_millis(250));
            }
        });
        let r = update::download(&dir, &rel, ca.as_deref(), &progress);
        done.store(true, Ordering::Relaxed);
        r
    });
    let archive = match result {
        Ok(a) => {
            let got = progress.load(Ordering::Relaxed);
            println!("\r  {} downloaded, checked              ", mib(got));
            a
        }
        Err(e) => {
            println!();
            eprintln!("couldn't download the update: {e}");
            std::process::exit(1);
        }
    };
    println!("Installing");
    if let Err(e) = update::install_kind(&dir, &archive, &rel.version, update::Kind::Server) {
        eprintln!("couldn't install the update: {e}");
        std::process::exit(1);
    }
    println!("Updated to build {}. Start the server again.", update::short(&rel.version));
}
