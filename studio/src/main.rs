#![cfg_attr(windows, windows_subsystem = "windows")] // (no console window behind it)

use imoq_studio::{app, fonts, json, project};

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.get(1).map(String::as_str) == Some("--dump-json") {
        let t = std::fs::read_to_string(&args[2]).unwrap();
        let v = json::parse(&t).unwrap();
        print!("{}", json::dumps(&v, args.get(3).map(|s| s.parse().unwrap())));
        return;
    }
    if args.get(1).map(String::as_str) == Some("--check-json") {
        // Every .json under a folder read and written back: byte for byte the same?
        let mut bad = 0;
        let mut n = 0;
        let mut stack = vec![std::path::PathBuf::from(&args[2])];
        while let Some(d) = stack.pop() {
            for e in std::fs::read_dir(&d).unwrap().flatten() {
                let p = e.path();
                if p.is_dir() {
                    stack.push(p);
                } else if p.extension().is_some_and(|x| x == "json") {
                    n += 1;
                    let t = std::fs::read_to_string(&p).unwrap();
                    match json::parse(&t) {
                        Ok(v) if json::layout_of(&t, &v).is_some() => {}
                        Ok(_) => {
                            bad += 1;
                            if bad < 10 {
                                println!("differs: {}", p.display());
                            }
                        }
                        Err(e) => {
                            bad += 1;
                            println!("{}: {e}", p.display());
                        }
                    }
                }
            }
        }
        println!("{n} files, {bad} not the same");
        return;
    }
    let settings = project::Settings::load();
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_title("IMOQ Studio").with_inner_size([1200.0, 780.0]).with_min_inner_size([800.0, 500.0]),
        ..Default::default()
    };
    let _ = eframe::run_native("IMOQ Studio", options, Box::new(|cc| {
        fonts::install(&cc.egui_ctx);
        Ok(Box::new(app::Studio::new(settings)))
    }));
}
