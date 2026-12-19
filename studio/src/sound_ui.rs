//! The Sound view: voice lines, sound banks and cutscene audio; each sound played, exported,
//! replaced (converted to what its place holds) or put back.

use crate::sound::{self, Group, Kind, Sound};
use egui::{RichText, Ui};
use std::path::Path;

#[derive(Default)]
pub struct SoundView {
    groups: Option<Vec<Group>>,
    filter: String,
    open: Option<usize>,
    sounds: Vec<Sound>,
    player: Option<Player>,
    playing: Option<String>,
    pub status: Option<String>,
    pub error: Option<String>,
}

struct Player {
    _stream: rodio::OutputStream,
    handle: rodio::OutputStreamHandle,
    sink: Option<rodio::Sink>,
}

impl SoundView {
    pub fn select(&mut self, base: &Path, rel: &str) {
        let g = self.groups.get_or_insert_with(|| sound::groups(base));
        self.open = g.iter().position(|x| x.rel == Path::new(rel));
        self.sounds.clear();
    }

    pub fn nav(&mut self, ui: &mut Ui, base: &Path) {
        let groups = self.groups.get_or_insert_with(|| sound::groups(base));
        let l = ui.label("Find");
        ui.add(egui::TextEdit::singleline(&mut self.filter).hint_text("A name")).labelled_by(l.id);
        let f = self.filter.to_lowercase();
        egui::ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
            for (kind, title) in [(Kind::Voice, "Voices and music streams"), (Kind::Bank, "Sound banks (effects, music)"), (Kind::Cutscene, "Cutscene audio")] {
                let idx: Vec<usize> = groups
                    .iter()
                    .enumerate()
                    .filter(|(_, g)| g.kind == kind && (f.is_empty() || g.title.to_lowercase().contains(&f) || g.rel.to_string_lossy().to_lowercase().contains(&f)))
                    .map(|(i, _)| i)
                    .collect();
                if idx.is_empty() {
                    continue;
                }
                let open = !f.is_empty() || self.open.is_some_and(|o| groups[o].kind == kind);
                egui::CollapsingHeader::new(format!("{title}  ({})", idx.len())).id_salt(("sound", &title)).open(crate::editor::reveal(ui, ("sound", &title), open)).show(ui, |ui| {
                    for i in idx {
                        if ui.selectable_label(self.open == Some(i), &groups[i].title).on_hover_text(groups[i].rel.to_string_lossy()).clicked() {
                            self.open = Some(i);
                            self.sounds.clear();
                        }
                    }
                });
            }
        });
    }

    pub fn central(&mut self, ui: &mut Ui, base: &Path, mod_dir: &Path) {
        let Some(group) = self.open.and_then(|o| self.groups.as_ref()?.get(o)).cloned() else {
            ui.vertical_centered(|ui| {
                ui.add_space(80.0);
                ui.heading("Choose voices, a sound bank or a cutscene on the left.");
                ui.label("Any WAV can replace a sound: it's converted to what the game expects there.");
            });
            return;
        };
        if self.sounds.is_empty() {
            self.sounds = sound::sounds(base, &group);
        }
        ui.horizontal(|ui| {
            ui.heading(&group.title);
            ui.weak(group.rel.to_string_lossy());
        });
        ui.weak(match group.kind {
            Kind::Voice => "Each line is placed in the game by itself: replace as many as you like.",
            Kind::Bank => "The bank is rebuilt with your sounds (samples are re-encoded; sequences are MIDI files).",
            Kind::Cutscene => "The cutscene's sound track.",
        });
        ui.separator();
        let mut action: Option<(usize, &'static str)> = None;
        egui::ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
            egui::Grid::new("sounds").striped(true).num_columns(5).spacing([12.0, 6.0]).show(ui, |ui| {
                for (i, s) in self.sounds.iter().enumerate() {
                    let modded = mod_dir.join(&group.rel).join(&s.file);
                    let changed = modded.is_file() && std::fs::read(&modded).ok() != std::fs::read(base.join(&group.rel).join(&s.file)).ok();
                    let title = if changed { RichText::new(format!("{}  *", s.title)).color(crate::editor::CHANGED) } else { RichText::new(&s.title) };
                    ui.label(title).on_hover_text(&s.file);
                    let now = if changed { modded.clone() } else { base.join(&group.rel).join(&s.file) };
                    if s.midi {
                        ui.weak("MIDI");
                    } else {
                        match sound::read_wav(&now) {
                            Ok(w) => ui.weak(format!("{:.1} s, {} Hz{}", w.seconds(), w.rate, if w.channels == 2 { ", stereo" } else { "" })),
                            Err(_) => ui.weak("?"),
                        };
                    }
                    ui.horizontal(|ui| {
                        if !s.midi {
                            let playing = self.playing.as_deref() == Some(s.file.as_str());
                            if ui.button(if playing { "Stop" } else { "Play" }).clicked() {
                                action = Some((i, if playing { "stop" } else { "play" }));
                            }
                        }
                        if ui.button("Export...").clicked() {
                            action = Some((i, "export"));
                        }
                        if ui.button("Replace...").clicked() {
                            action = Some((i, "replace"));
                        }
                        if changed && ui.button("Put back").clicked() {
                            action = Some((i, "restore"));
                        }
                    });
                    ui.end_row();
                }
            });
        });
        if let Some((i, what)) = action {
            let s = self.sounds[i].clone();
            let modded = mod_dir.join(&group.rel).join(&s.file);
            let now = if modded.is_file() { modded } else { base.join(&group.rel).join(&s.file) };
            match what {
                "play" => self.play(&now, &s.file),
                "stop" => self.stop(),
                "export" => {
                    let ext = if s.midi { "mid" } else { "wav" };
                    if let Some(p) = rfd::FileDialog::new().set_file_name(&s.file).add_filter(ext, &[ext]).save_file() {
                        match std::fs::copy(&now, &p) {
                            Ok(_) => self.status = Some(format!("Exported to {}", p.display())),
                            Err(e) => self.error = Some(e.to_string()),
                        }
                    }
                }
                "replace" => {
                    let ext = if s.midi { "mid" } else { "wav" };
                    if let Some(p) = rfd::FileDialog::new().add_filter(ext, &[ext]).pick_file() {
                        self.stop();
                        match sound::replace(base, mod_dir, &group, &s, &p) {
                            Ok(()) => self.status = Some(format!("{} replaced (written to your mod)", s.title)),
                            Err(e) => self.error = Some(e),
                        }
                    }
                }
                "restore" => {
                    self.stop();
                    match sound::restore(base, mod_dir, &group, &s) {
                        Ok(()) => self.status = Some(format!("{}: the original is back", s.title)),
                        Err(e) => self.error = Some(e),
                    }
                }
                _ => {}
            }
        }
        // (a finished sound's button goes back to Play)
        if self.player.as_ref().and_then(|p| p.sink.as_ref()).is_some_and(|s| s.empty()) {
            self.playing = None;
        } else if self.playing.is_some() {
            ui.ctx().request_repaint_after(std::time::Duration::from_millis(200));
        }
    }

    fn play(&mut self, path: &Path, name: &str) {
        self.stop();
        if self.player.is_none() {
            match rodio::OutputStream::try_default() {
                Ok((s, h)) => self.player = Some(Player { _stream: s, handle: h, sink: None }),
                Err(e) => {
                    self.error = Some(format!("No sound output: {e}"));
                    return;
                }
            }
        }
        let p = self.player.as_mut().unwrap();
        let result = (|| -> Result<rodio::Sink, String> {
            let sink = rodio::Sink::try_new(&p.handle).map_err(|e| e.to_string())?;
            let f = std::fs::File::open(path).map_err(|e| e.to_string())?;
            sink.append(rodio::Decoder::new(std::io::BufReader::new(f)).map_err(|e| e.to_string())?);
            Ok(sink)
        })();
        match result {
            Ok(s) => {
                p.sink = Some(s);
                self.playing = Some(name.to_owned());
            }
            Err(e) => self.error = Some(format!("Can't play it: {e}")),
        }
    }

    fn stop(&mut self) {
        if let Some(s) = self.player.as_mut().and_then(|p| p.sink.take()) {
            s.stop();
        }
        self.playing = None;
    }
}
