//! The Models view's "Import a character" screen (docs/modernization.md: Importing a character):
//! a rigged model (an Ocarina of Time .zobj, a glTF or .glb from Blender, Mixamo or a game rip)
//! read, its bones mapped to the body's in a table (guessed first), turned where the guess
//! leaves a part twisted, shown fitted onto the body from the front and the side, and written
//! into the body's Blender export, which the game imports the next time it starts.

use crate::charimp::{self, fit, gltf, preview, Model};
use egui::{Color32, RichText, Ui};
use std::collections::HashMap;
use std::path::PathBuf;

pub struct Importer {
    /// The body's export (`blender/<name>.gltf` in the mod).
    pub target_path: PathBuf,
    target: Result<gltf::Target, String>,
    source_path: Option<PathBuf>,
    model: Option<Model>,
    map: Vec<Option<usize>>,
    /// Turns (degrees) per body joint.
    turns: HashMap<usize, f64>,
    notes: Vec<String>,
    fit_error: Option<String>,
    preview: Option<egui::TextureHandle>,
    dirty: bool,
    pub closed: bool,
    pub status: Option<String>,
    pub error: Option<String>,
}

const PREVIEW: usize = 360;

impl Importer {
    pub fn new(target_path: PathBuf) -> Importer {
        let target = gltf::read_target(&target_path);
        Importer {
            target_path,
            target,
            source_path: None,
            model: None,
            map: Vec::new(),
            turns: HashMap::new(),
            notes: Vec::new(),
            fit_error: None,
            preview: None,
            dirty: false,
            closed: false,
            status: None,
            error: None,
        }
    }

    fn load_source(&mut self, path: PathBuf) {
        match charimp::read_source(&path) {
            Ok(m) => {
                if let Ok(t) = &self.target {
                    self.map = fit::guess(&m, t);
                }
                self.turns.clear();
                self.model = Some(m);
                self.source_path = Some(path);
                self.dirty = true;
            }
            Err(e) => self.error = Some(e),
        }
    }

    /// The fit made again (the map or a turn changed) and its preview drawn.
    fn refit(&mut self, ctx: &egui::Context) {
        self.dirty = false;
        let (Ok(t), Some(m)) = (&self.target, &self.model) else { return };
        match fit::fit(m, t, &self.map, &self.turns) {
            Ok(f) => {
                self.fit_error = None;
                self.notes = m.notes.iter().cloned().chain(f.notes).collect();
                let pic = preview::render(&f.posed, &charimp::target_view(t), PREVIEW, &charimp::target_bones(t));
                let ci = egui::ColorImage::from_rgba_unmultiplied([pic.w, pic.h], &pic.rgba);
                self.preview = Some(ctx.load_texture("charimp-preview", ci, egui::TextureOptions::LINEAR));
            }
            Err(e) => {
                self.fit_error = Some(e);
                self.preview = None;
            }
        }
    }

    fn write(&mut self) {
        let (Ok(t), Some(m)) = (&self.target, &self.model) else { return };
        let r = fit::fit(m, t, &self.map, &self.turns).and_then(|f| {
            // Written over a fresh read of the export's original (the fit's target stays as it is).
            let mut fresh = gltf::read_target(&self.target_path)?;
            gltf::write_target(&mut fresh, &f.model, "imp_")
        });
        match r {
            Ok(_) => self.status = Some("Written into the body. The game imports it the next time it starts: use Test in game.".into()),
            Err(e) => self.error = Some(e),
        }
    }

    pub fn ui(&mut self, ui: &mut Ui) {
        if self.dirty {
            self.refit(ui.ctx());
        }
        ui.horizontal(|ui| {
            if ui.button("< Back").clicked() {
                self.closed = true;
            }
            ui.heading("Import a character");
            ui.weak(self.target_path.file_name().map(|f| f.to_string_lossy().into_owned()).unwrap_or_default());
        });
        let (rest_name, joints): (Option<String>, Vec<(usize, String)>) = match &self.target {
            // Joints offered in the map: the body's, by their shared names.
            Ok(t) => (t.rest_name.clone(), (0..t.names.len()).map(|j| (j, fit::canonical(&t.names[j]))).collect()),
            Err(e) => {
                ui.colored_label(Color32::LIGHT_RED, format!("This body's export can't be read: {e}"));
                return;
            }
        };
        let mut pick = None;
        ui.label("Any rigged model becomes this body: an Ocarina of Time player model (.zobj), or a glTF / .glb from Blender, Mixamo or elsewhere. Map its bones to the body's below, check the fit, and write it.");
        ui.horizontal(|ui| {
            if ui.button(RichText::new("Choose a model...").size(15.0)).clicked() {
                pick = rfd::FileDialog::new().set_title("A rigged model").add_filter("Models", &["zobj", "gltf", "glb"]).pick_file();
            }
            match (&self.source_path, &self.model) {
                (Some(p), Some(m)) => {
                    ui.monospace(p.file_name().map(|f| f.to_string_lossy().into_owned()).unwrap_or_default());
                    ui.weak(format!("{} bones, {} triangles, {} materials", m.bones.len(), m.triangles.len(), m.materials.len()));
                }
                _ => {
                    ui.weak("No model chosen yet.");
                }
            }
        });
        if let Some(p) = pick {
            self.load_source(p);
            return;
        }
        if let Some(r) = &rest_name {
            ui.weak(format!("Fitted in the body's standing pose ({r}), then moved into its bind pose as the game's skinning will undo it."));
        }
        let Some(model) = &self.model else { return };
        let bone_names: Vec<String> = model.bones.iter().map(|b| b.name.clone()).collect();
        ui.separator();
        let (mut changed, mut write, mut restore) = (false, false, false);
        ui.horizontal_top(|ui| {
            ui.vertical(|ui| {
                ui.set_width(430.0);
                ui.label(RichText::new("Bones").strong());
                ui.weak("Each of the model's bones moves with the body's joint you choose (none: with its parent's). A turn twists a part about its own length when the fit leaves it facing wrong.");
                egui::ScrollArea::vertical().max_height(ui.available_height() - 60.0).show(ui, |ui| {
                    egui::Grid::new("charimp-map").striped(true).num_columns(3).show(ui, |ui| {
                        ui.label(RichText::new("The model's bone").weak());
                        ui.label(RichText::new("The body's joint").weak());
                        ui.label(RichText::new("Turn").weak());
                        ui.end_row();
                        for (i, name) in bone_names.iter().enumerate() {
                            ui.label(name);
                            let current = self.map.get(i).copied().flatten();
                            let text = current.map(|j| joints[j].1.clone()).unwrap_or_else(|| "(its parent's)".into());
                            egui::ComboBox::from_id_salt(("charimp-joint", i)).selected_text(text).width(170.0).show_ui(ui, |ui| {
                                if ui.selectable_label(current.is_none(), "(its parent's)").clicked() {
                                    self.map[i] = None;
                                    changed = true;
                                }
                                for (j, name) in &joints {
                                    if ui.selectable_label(current == Some(*j), name).clicked() {
                                        self.map[i] = Some(*j);
                                        changed = true;
                                    }
                                }
                            });
                            match current {
                                Some(j) => {
                                    let turn = self.turns.entry(j).or_insert(0.0);
                                    if ui.add(egui::DragValue::new(turn).range(-180.0..=180.0).speed(1.0).suffix("°")).changed() {
                                        changed = true;
                                    }
                                }
                                None => {
                                    ui.label("");
                                }
                            }
                            ui.end_row();
                        }
                    });
                });
            });
            ui.vertical(|ui| {
                ui.label(RichText::new("On the body (front, side)").strong());
                match (&self.preview, &self.fit_error) {
                    (_, Some(e)) => {
                        ui.colored_label(Color32::LIGHT_RED, e);
                    }
                    (Some(tex), None) => {
                        let w = ui.available_width().min(2.0 * PREVIEW as f32 * 1.5);
                        ui.add(egui::Image::new(tex).fit_to_exact_size(egui::vec2(w, w / 2.0)));
                    }
                    _ => {}
                }
                for n in &self.notes {
                    ui.weak(format!("• {n}"));
                }
                ui.add_space(8.0);
                ui.horizontal(|ui| {
                    if ui.add_enabled(self.fit_error.is_none(), egui::Button::new(RichText::new("Write it into the body").size(15.0))).on_hover_text("Replaces the body's mesh in its Blender export with this model (the original is kept in blender/original)").clicked() {
                        write = true;
                    }
                    if gltf::original_of(&self.target_path).is_file() && ui.button("Put the original body back").clicked() {
                        restore = true;
                    }
                });
            });
        });
        if changed {
            self.dirty = true;
        }
        if write {
            self.write();
        }
        if restore {
            match gltf::restore_original(&self.target_path) {
                Ok(()) => self.status = Some("The body is back to the original.".into()),
                Err(e) => self.error = Some(e),
            }
        }
    }
}
