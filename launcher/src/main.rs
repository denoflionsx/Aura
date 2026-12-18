// ALTIMIT, the transition release (docs/desktop.md, milestone 7): everything the launcher did is in
// the game now, on its desktop (the Options menu's Display, Game, Data and Updates pages; The
// World's sign-in; the first start's setup screen). This last launcher starts the game, moves its
// own settings (altimit.ini) into the game's imoq.ini once, and says it's going away. The next
// release leaves it out.
#![cfg_attr(windows, windows_subsystem = "windows")]

#[allow(dead_code)] // (shared with the server updater: some of it unused here)
mod config;
#[allow(dead_code)]
mod logo;
#[allow(dead_code)]
mod theme;
#[allow(dead_code)] // (shared with the server updater, imoq_server_update; here only its cleanup)
mod update;

use eframe::egui::{self, FontId, RichText};
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::Arc;
use std::time::{Duration, Instant};

const SHOWN_FOR: Duration = Duration::from_secs(20);

// altimit.ini's settings the game keeps now, in imoq.ini (port/main.cpp, port/host/updater.cpp):
// copied once, where imoq.ini doesn't say otherwise. (The theme, the last join address and the
// launcher's window have no place in the game.)
fn migrate(dir: &Path) {
    let mut own = config::Ini::load(&dir.join("altimit.ini"));
    if own.flag("migrated") {
        return;
    }
    let mut ini = config::Ini::load(&dir.join("imoq.ini"));
    if own.flag("quick-start") && ini.get("quick-start").is_none() {
        ini.set("quick-start", Some("true"));
    }
    for key in ["update-url", "update-ca", "update-check"] {
        if let Some(v) = own.get(key).filter(|v| !v.is_empty()) {
            if ini.get(key).is_none() {
                ini.set(key, Some(&v));
            }
        }
    }
    let _ = ini.save();
    own.set("migrated", Some("true"));
    let _ = own.save();
}

struct Notice {
    started: Result<(), String>,
    opened: Instant,
    game: PathBuf,
}

impl eframe::App for Notice {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        let t = theme::get(theme::Kind::Orange);
        let mut visuals = egui::Visuals::dark();
        visuals.panel_fill = t.window;
        ctx.set_visuals(visuals);
        egui::CentralPanel::default().show(ctx, |ui| {
            ui.add_space(8.0);
            ui.label(RichText::new("ALTIMIT is retiring").font(FontId::proportional(24.0)).color(t.active));
            ui.add_space(6.0);
            match &self.started {
                Ok(()) => ui.label(RichText::new("The World is starting.").color(t.complementary)),
                Err(e) => ui.label(RichText::new(e.as_str()).color(t.active)),
            };
            ui.add_space(10.0);
            ui.label(
                RichText::new(
                    "Everything this launcher did is in the game now. On the game's desktop, the start button (or Start) \
                     opens the Options menu, whose PC Settings has Display, Game, Data (game data, mods, folders) and Updates. Choosing The World \
                     asks how to log in: alone, hosting, or joining.",
                )
                .color(t.text),
            );
            ui.add_space(6.0);
            let exe = self.game.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
            ui.label(RichText::new(format!("From now on, start the game itself: {exe}. The next release leaves this launcher out.")).color(t.text));
            ui.add_space(12.0);
            if ui.button("Close").clicked() {
                ctx.send_viewport_cmd(egui::ViewportCommand::Close);
            }
        });
        if self.opened.elapsed() >= SHOWN_FOR {
            ctx.send_viewport_cmd(egui::ViewportCommand::Close);
        }
        ctx.request_repaint_after(Duration::from_millis(500));
    }
}

fn main() -> eframe::Result<()> {
    let exe = std::env::current_exe().unwrap_or_default();
    let dir = exe.parent().map(|d| d.to_path_buf()).unwrap_or_else(|| PathBuf::from("."));
    update::cleanup(&dir); // (what the last launcher's own update renamed aside)
    migrate(&dir);
    let game = dir.join(if cfg!(windows) { "imoq.exe" } else { "imoq" });
    let started = if game.exists() {
        Command::new(&game).current_dir(&dir).spawn().map(|_| ()).map_err(|e| format!("Couldn't start {}: {e}", game.display()))
    }
    else {
        Err(format!("The game isn't here: {}", game.display()))
    };
    let icon = egui::IconData { rgba: logo::rgba(64, [0xE0, 0xC9, 0xA8, 0xFF], Some([0x66, 0x33, 0x00, 0xFF])), width: 64, height: 64 };
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_title("ALTIMIT")
            .with_app_id("altimit")
            .with_inner_size([560.0, 300.0])
            .with_icon(Arc::new(icon)),
        ..Default::default()
    };
    eframe::run_native("ALTIMIT", options, Box::new(move |_| Ok(Box::new(Notice { started, opened: Instant::now(), game }))))
}
