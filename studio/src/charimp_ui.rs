//! The Models view's "Import a character" screen (docs/modernization.md: Importing a character):
//! a rigged model (an Ocarina of Time .zobj, a glTF or .glb from Blender, Mixamo or a game rip, or an unrigged .obj)
//! read, its bones mapped to the body's in a table (guessed first), turned where the guess
//! leaves a part twisted, shown fitted onto the body from the front and the side, and written
//! into the body's Blender export, which the game imports the next time it starts.

use crate::charimp::{self, fit, gltf, kit, newbody, preview, Model};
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
    tilts: HashMap<usize, f64>,
    notes: Vec<String>,
    fit_error: Option<String>,
    preview: Option<egui::TextureHandle>,
    dirty: bool,
    pub closed: bool,
    pub status: Option<String>,
    pub error: Option<String>,
    /// Written as a new body (bodies.json) instead of over this one.
    as_new: bool,
    new_name: String,
    /// The body given the model's limb lengths (else the model's limbs stretched to the body's).
    own: bool,
    /// A heavier source brought down to about this many triangles when read (0: all kept).
    max_tris: usize,
    new_base: usize,
    new_class: Option<usize>,
    /// The game's own folder of this body's kind (`spc`), whose names a new body can't take.
    base_dir: Option<PathBuf>,
    /// The motion kits to choose from (the built-in one, then the kits folder's), what was
    /// wrong with the folders that couldn't be read, and the one chosen (None: the body's own
    /// motions).
    kits: Vec<kit::Spec>,
    kit_errors: Vec<String>,
    kit: Option<usize>,
    /// The motion the preview shows the model in (an index into SHOWN; 0: as fitted), how far
    /// through it (0 to 1), and what that takes: the body with the kit's clip played over that
    /// motion, the fitted model, and the motion's length in seconds.
    shown: usize,
    shown_at: f64,
    moving: Option<(gltf::Target, Model, f64)>,
    redraw: bool,
}

/// What the preview can show the model in: a label and the motion (the end of its name).
const SHOWN: [(&str, &str); 4] = [("As fitted", ""), ("Standing", "nut2"), ("Walking", "wal0"), ("Running", "run0")];

const PREVIEW: usize = 360;

impl Importer {
    /// `kits_dir`: the folder whose kits are offered beside the built-in one (`<game>/studio/kits`).
    pub fn new(target_path: PathBuf, base_dir: Option<PathBuf>, kits_dir: Option<PathBuf>) -> Importer {
        let target = gltf::read_target(&target_path);
        let (kits, kit_errors) = kit::list(kits_dir.as_deref());
        let new_base = target_path.ancestors().nth(2).and_then(newbody::cast_of).unwrap_or(0);
        Importer {
            as_new: false,
            new_name: String::new(),
            own: true,
            max_tris: charimp::DEFAULT_TRIANGLES,
            new_base,
            new_class: None,
            base_dir,
            kits,
            kit_errors,
            kit: None,
            shown: 0,
            shown_at: 0.0,
            moving: None,
            redraw: false,
            target_path,
            target,
            source_path: None,
            model: None,
            map: Vec::new(),
            turns: HashMap::new(),
            tilts: HashMap::new(),
            notes: Vec::new(),
            fit_error: None,
            preview: None,
            dirty: false,
            closed: false,
            status: None,
            error: None,
        }
    }

    /// For tests: a model chosen, a kit by its name (None: the body's own motions), and what
    /// the preview shows (an index into the Shown list, and how far through the motion).
    pub fn set_up(&mut self, model: PathBuf, kit: Option<&str>, shown: usize, at: f64) {
        self.load_source(model);
        self.kit = kit.and_then(|n| self.kits.iter().position(|k| k.name.eq_ignore_ascii_case(n)));
        (self.shown, self.shown_at) = (shown.min(SHOWN.len() - 1), at);
    }

    fn load_source(&mut self, path: PathBuf) {
        match charimp::read_source(&path, self.max_tris) {
            Ok(m) => {
                if let Ok(t) = &self.target {
                    self.map = fit::guess(&m, t);
                }
                self.turns.clear();
                self.tilts.clear();
                if self.new_name.is_empty() {
                    // A name from the file's ("zzplayas_malon_adult" -> "Malon"), to change.
                    let stem = path.file_stem().and_then(|x| x.to_str()).unwrap_or("New body").to_owned();
                    let word = stem.split(|c: char| !c.is_ascii_alphanumeric()).filter(|w| w.len() > 2 && !w.eq_ignore_ascii_case("zzplayas") && !w.eq_ignore_ascii_case("adult") && !w.eq_ignore_ascii_case("child")).next().unwrap_or("New body");
                    let mut c = word.chars();
                    self.new_name = c.next().map(|f| f.to_uppercase().collect::<String>() + c.as_str()).unwrap_or_default().chars().take(23).collect();
                }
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
        let (Ok(t), Some(m)) = (&mut self.target, &self.model) else { return };
        if let Err(e) = charimp::proportion(m, t, &self.map, self.own) {
            self.fit_error = Some(e);
            return;
        }
        let t = &*t;
        self.moving = None;
        match fit::fit(m, t, &self.map, &self.turns, &self.tilts) {
            Ok(f) => {
                self.fit_error = None;
                self.notes = m.notes.iter().cloned().chain(f.notes).collect();
                let motion = SHOWN[self.shown].1;
                if motion.is_empty() {
                    let pic = preview::render(&f.posed, &charimp::target_view(t), PREVIEW, &charimp::target_bones(t));
                    let ci = egui::ColorImage::from_rgba_unmultiplied([pic.w, pic.h], &pic.rgba);
                    self.preview = Some(ctx.load_texture("charimp-preview", ci, egui::TextureOptions::LINEAR));
                    return;
                }
                // In a motion: the body's own, or the chosen kit's clip played over it (that
                // one line of its table, on a copy of the body).
                let mut moved = t.clone();
                let head_tilt = moved.part("head").and_then(|h| self.tilts.get(&h)).copied().unwrap_or(0.0);
                let line = self.kit.and_then(|i| self.kits.get(i)).and_then(|k| k.slots.iter().find(|s| s.motion.eq_ignore_ascii_case(motion)).map(|s| kit::Spec { slots: vec![s.clone()], ..k.clone() }));
                if let Some(spec) = line {
                    if let Err(e) = kit::apply(&mut moved, &spec, head_tilt) {
                        self.fit_error = Some(e);
                        self.preview = None;
                        return;
                    }
                }
                match kit::motion_length(&moved, motion) {
                    Some(length) => {
                        self.moving = Some((moved, f.model, length));
                        self.draw_moving(ctx);
                    }
                    None => {
                        self.fit_error = Some(format!("This body has no motion {motion} of its own to show."));
                        self.preview = None;
                    }
                }
            }
            Err(e) => {
                self.fit_error = Some(e);
                self.preview = None;
            }
        }
    }

    /// The preview drawn at the moment shown of the motion shown.
    fn draw_moving(&mut self, ctx: &egui::Context) {
        self.redraw = false;
        let Some((t, model, length)) = &self.moving else { return };
        match t.skinning_at(SHOWN[self.shown].1, self.shown_at.clamp(0.0, 1.0) * length) {
            Ok(skin) => {
                let pic = preview::render(&charimp::pose(model, &skin), &charimp::target_view(t), PREVIEW, &charimp::posed_bones(t, &skin));
                let ci = egui::ColorImage::from_rgba_unmultiplied([pic.w, pic.h], &pic.rgba);
                self.preview = Some(ctx.load_texture("charimp-preview", ci, egui::TextureOptions::LINEAR));
            }
            Err(e) => {
                self.fit_error = Some(e);
                self.preview = None;
            }
        }
    }

    /// A new body's file: the one bodies.json gives its name already, else a new one.
    fn new_file(&self) -> Option<String> {
        let ccs = self.target_path.ancestors().nth(2)?;
        let spc = ccs.parent()?.to_path_buf();
        let mod_root = newbody::mod_root_of(&self.target_path)?;
        let base = self.base_dir.clone();
        Some(newbody::file_for(self.new_name.trim(), &mod_root, &|f| {
            let n = format!("{}.CCS", f.to_ascii_uppercase());
            spc.join(&n).exists() || base.as_ref().is_some_and(|b| b.join(&n).exists())
        }))
    }

    fn write(&mut self) {
        let (Ok(t), Some(m)) = (&self.target, &self.model) else { return };
        let r = fit::fit(m, t, &self.map, &self.turns, &self.tilts).and_then(|f| {
            // Written over a fresh read of the export's original (the fit's target stays as it is).
            let path = if self.as_new {
                let name = self.new_name.trim();
                if name.is_empty() {
                    return Err("Give the new body a name.".into());
                }
                let file = self.new_file().ok_or("This body's export isn't in a mod's body folder.")?;
                let ccs = self.target_path.ancestors().nth(2).unwrap();
                let mod_root = newbody::mod_root_of(&self.target_path).unwrap();
                newbody::make(ccs, &mod_root, &file, name, self.new_base, self.new_class)?
            }
            else {
                self.target_path.clone()
            };
            let mut fresh = gltf::read_target(&path)?;
            charimp::proportion(m, &mut fresh, &self.map, self.own)?;
            // The kit's clips over the body's motions; without a kit, the motions' files an
            // earlier import with one changed go back as they were.
            let (mut played, mut said) = (Vec::new(), String::new());
            if let Some(spec) = self.kit.and_then(|i| self.kits.get(i)) {
                let head_tilt = fresh.part("head").and_then(|h| self.tilts.get(&h)).copied().unwrap_or(0.0);
                let did = kit::apply(&mut fresh, spec, head_tilt)?;
                said = format!(" {} of its motions are the kit {}'s.", did.played.len(), spec.name);
                for n in did.notes {
                    said += &format!(" {n}");
                }
                played = did.played;
            }
            gltf::write_target(&mut fresh, &f.model, "imp_")?;
            if let Some(folder) = fresh.path.ancestors().nth(2) {
                kit::write_motion_files(folder, &played)?;
            }
            Ok(said)
        });
        match r {
            Ok(said) if self.as_new => {
                self.status = Some(format!("Added as a new body, {}. It's after the cast in character creation and the F7 list the next time the game starts.{said}", self.new_name.trim()))
            }
            Ok(said) => self.status = Some(format!("Written into the body. The game imports it the next time it starts: use Test in game.{said}")),
            Err(e) => self.error = Some(e),
        }
    }

    pub fn ui(&mut self, ui: &mut Ui) {
        if self.dirty {
            self.refit(ui.ctx());
        }
        else if self.redraw {
            self.draw_moving(ui.ctx());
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
        ui.label("Any rigged model becomes this body: an Ocarina of Time player model (.zobj), a glTF / .glb from Blender, Mixamo or elsewhere, or an unrigged .obj (given a skeleton by its shape: it should stand upright, arms out). Map its bones to the body's below, check the fit, and write it.");
        ui.horizontal(|ui| {
            if ui.button(RichText::new("Choose a model...").size(15.0)).clicked() {
                pick = rfd::FileDialog::new().set_title("A rigged model").add_filter("Models", &["zobj", "gltf", "glb", "obj"]).pick_file();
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
        let mut reload = false;
        ui.horizontal(|ui| {
            ui.label("Triangles at most");
            let r = ui.add(egui::DragValue::new(&mut self.max_tris).range(0..=200000).speed(100.0));
            if r.drag_stopped() || r.lost_focus() {
                reload = self.source_path.is_some();
            }
            ui.weak("A heavier model is brought down to about this many (a game body has a few thousand; 0 keeps them all).");
        });
        if reload && pick.is_none() {
            pick = self.source_path.clone();
        }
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
                ui.set_width(490.0);
                ui.label(RichText::new("Bones").strong());
                ui.weak("Each of the model's bones moves with the body's joint you choose (none: with its parent's). A turn twists a part about its own length when the fit leaves it facing wrong; a tilt tips its front up (the body's own standing pose looks a little down: lift a head whose hood hides the face).");
                egui::ScrollArea::vertical().max_height(ui.available_height() - 60.0).show(ui, |ui| {
                    egui::Grid::new("charimp-map").striped(true).num_columns(4).show(ui, |ui| {
                        ui.label(RichText::new("The model's bone").weak());
                        ui.label(RichText::new("The body's joint").weak());
                        ui.label(RichText::new("Turn").weak());
                        ui.label(RichText::new("Tilt").weak());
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
                                    let tilt = self.tilts.entry(j).or_insert(0.0);
                                    if ui.add(egui::DragValue::new(tilt).range(-90.0..=90.0).speed(1.0).suffix("°")).changed() {
                                        changed = true;
                                    }
                                }
                                None => {
                                    ui.label("");
                                    ui.label("");
                                }
                            }
                            ui.end_row();
                        }
                    });
                });
            });
            ui.vertical(|ui| {
                ui.horizontal(|ui| {
                    ui.label(RichText::new("On the body (front, side)").strong());
                    egui::ComboBox::from_id_salt("charimp-shown").selected_text(SHOWN[self.shown].0).show_ui(ui, |ui| {
                        for (i, (label, _)) in SHOWN.iter().enumerate() {
                            if ui.selectable_value(&mut self.shown, i, *label).changed() {
                                changed = true;
                            }
                        }
                    });
                    if self.shown != 0 {
                        let mut pct = self.shown_at * 100.0;
                        if ui.add(egui::Slider::new(&mut pct, 0.0..=100.0).fixed_decimals(0).suffix("%")).on_hover_text("How far through the motion").changed() {
                            self.shown_at = pct / 100.0;
                            self.redraw = true;
                        }
                    }
                });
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
                if ui.checkbox(&mut self.own, "Keep the model's proportions").on_hover_text("The body's arms and legs take the model's lengths, in every motion and its hip height with them. Off: the model's limbs are stretched to the body's.").changed() {
                    changed = true;
                }
                ui.horizontal(|ui| {
                    ui.label("Motions").on_hover_text("How the body stands, walks and runs: as the body it is made from does, or by a motion kit's clips played over those motions. Its attacks, spells and skills are its class's either way.");
                    let text = self.kit.and_then(|i| self.kits.get(i)).map_or("The body's own", |k| k.name.as_str()).to_owned();
                    egui::ComboBox::from_id_salt("charimp-kit").selected_text(text).show_ui(ui, |ui| {
                        if ui.selectable_value(&mut self.kit, None, "The body's own").changed() {
                            changed = true;
                        }
                        for (i, k) in self.kits.iter().enumerate() {
                            if ui.selectable_value(&mut self.kit, Some(i), &k.name).on_hover_text(&k.about).changed() {
                                changed = true;
                            }
                        }
                    });
                });
                if let Some(k) = self.kit.and_then(|i| self.kits.get(i)) {
                    let motions: Vec<&str> = k.slots.iter().map(|s| s.motion.as_str()).collect();
                    ui.weak(format!("{} Played over {}.", k.about, motions.join(", ")));
                }
                for e in &self.kit_errors {
                    ui.colored_label(Color32::LIGHT_RED, format!("A kit can't be read: {e}"));
                }
                ui.add_space(8.0);
                ui.horizontal(|ui| {
                    // (a new body is listed in bodies.json, which only the online game reads)
                    if cfg!(feature = "new-bodies") {
                        ui.radio_value(&mut self.as_new, false, "Replace this body");
                        ui.radio_value(&mut self.as_new, true, "Add it as a new body");
                    }
                });
                if self.as_new {
                    egui::Grid::new("charimp-new").num_columns(2).show(ui, |ui| {
                        let l = ui.label("Name");
                        ui.add(egui::TextEdit::singleline(&mut self.new_name).char_limit(23).desired_width(200.0)).labelled_by(l.id);
                        ui.end_row();
                        ui.label("Stands in for").on_hover_text("Whose voice, face and portrait, height and place in the story it takes");
                        egui::ComboBox::from_id_salt("charimp-base").selected_text(newbody::CAST[self.new_base]).show_ui(ui, |ui| {
                            for (i, n) in newbody::CAST.iter().enumerate() {
                                ui.selectable_value(&mut self.new_base, i, *n);
                            }
                        });
                        ui.end_row();
                        ui.label("Class");
                        let text = self.new_class.map_or("(its stand-in's)", |c| newbody::CLASSES[c]);
                        egui::ComboBox::from_id_salt("charimp-class").selected_text(text).show_ui(ui, |ui| {
                            ui.selectable_value(&mut self.new_class, None, "(its stand-in's)");
                            for (i, n) in newbody::CLASSES.iter().enumerate() {
                                ui.selectable_value(&mut self.new_class, Some(i), *n);
                            }
                        });
                        ui.end_row();
                    });
                    if let Some(why) = newbody::silent_skills(self.new_base, self.new_class) {
                        ui.label(why);
                    }
                    if let Some(f) = self.new_file().filter(|_| !self.new_name.trim().is_empty()) {
                        ui.weak(format!("A copy of this body's file as {f}, with all its moves, listed in the mod's bodies.json. Writing again under the same name replaces it."));
                    }
                }
                ui.horizontal(|ui| {
                    let label = if self.as_new { "Add the new body" } else { "Write it into the body" };
                    if ui.add_enabled(self.fit_error.is_none(), egui::Button::new(RichText::new(label).size(15.0))).on_hover_text("Replaces the body's mesh in its Blender export with this model (the original is kept in blender/original)").clicked() {
                        write = true;
                    }
                    if !self.as_new && gltf::original_of(&self.target_path).is_file() && ui.button("Put the original body back").clicked() {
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
            let back = gltf::restore_original(&self.target_path).and_then(|()| match self.target_path.ancestors().nth(2) {
                Some(folder) => kit::write_motion_files(folder, &[]).map(|_| ()),
                None => Ok(()),
            });
            match back {
                Ok(()) => self.status = Some("The body is back to the original.".into()),
                Err(e) => self.error = Some(e),
            }
        }
    }
}
