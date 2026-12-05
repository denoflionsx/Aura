#![cfg_attr(windows, windows_subsystem = "windows")] // (no console window behind it)

use imoq_studio::{app, fonts, json, project};

// Why the studio couldn't start or stopped: a line in imoq_studio.log beside it, and a message box
// (a windowed program on Windows has no console to say it on).
fn report(msg: &str) {
    if let Some(dir) = std::env::current_exe().ok().and_then(|p| p.parent().map(|d| d.to_path_buf())) {
        let _ = std::fs::write(dir.join("imoq_studio.log"), format!("{msg}\n"));
    }
    eprintln!("{msg}");
    let _ = rfd::MessageDialog::new().set_level(rfd::MessageLevel::Error).set_title("IMOQ Studio").set_description(msg).show();
}

fn main() {
    std::panic::set_hook(Box::new(|info| report(&format!("The studio stopped: {info}"))));
    let args: Vec<String> = std::env::args().collect();
    if args.get(1).map(String::as_str) == Some("--dump-json") {
        let t = std::fs::read_to_string(&args[2]).unwrap();
        let v = json::parse(&t).unwrap();
        print!("{}", json::dumps(&v, args.get(3).map(|s| s.parse().unwrap())));
        return;
    }
    if args.get(1).map(String::as_str) == Some("--import-character") {
        if let Err(e) = imoq_studio::charimp::cli(&args[2..]) {
            eprintln!("{e}");
            std::process::exit(1);
        }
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
    // wgpu draws the window with its primary backends (Direct3D 12 or Vulkan on Windows, Vulkan on
    // Linux), not OpenGL: eframe's default also lists OpenGL's adapters, and AMD's Windows OpenGL
    // driver crashed doing that (atio6axx.dll; a crash, not an error). OpenGL only when no primary
    // backend works, or as WGPU_BACKEND asks.
    let mut settings = Some(settings);
    let mut errors = Vec::new();
    for with_gl in [false, true] {
        let mut setup = eframe::egui_wgpu::WgpuSetupCreateNew::without_display_handle();
        let primary = eframe::wgpu::Backends::PRIMARY;
        setup.instance_descriptor.backends =
            eframe::wgpu::Backends::from_env().unwrap_or(if with_gl { primary | eframe::wgpu::Backends::GL } else { primary });
        let mut options = eframe::NativeOptions {
            viewport: egui::ViewportBuilder::default().with_title("IMOQ Studio").with_inner_size([1200.0, 780.0]).with_min_inner_size([800.0, 500.0]),
            ..Default::default()
        };
        options.wgpu_options.wgpu_setup = eframe::egui_wgpu::WgpuSetup::CreateNew(setup);
        let s = settings.take().unwrap_or_else(project::Settings::load);
        match eframe::run_native("IMOQ Studio", options, Box::new(move |cc| {
            fonts::install(&cc.egui_ctx);
            Ok(Box::new(app::Studio::new(s)))
        })) {
            Ok(()) => return,
            Err(e) => errors.push(format!("{}: {e}", if with_gl { "with OpenGL" } else { "Direct3D 12 / Vulkan" })),
        }
    }
    report(&format!("The studio couldn't open its window ({})", errors.join("; ")));
}
