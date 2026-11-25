//! The studio's window: the setup (the game's folder, its data unpacked once, the mod to edit),
//! then the editor (what's editable on the left, the selected table in the middle, saving and
//! testing along the top).

use crate::catalog;
use crate::editor::{self, TableState};
use crate::project::{self, Settings};
use crate::text::Text;
use egui::{Color32, RichText};
use std::collections::HashMap;
use std::path::PathBuf;
use std::process::Child;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Mode {
    Tables,
    Pictures,
    Sound,
    Models,
}

pub struct Studio {
    pub mode: Mode,
    pub pictures: crate::pictures_ui::PicturesView,
    pub sound: crate::sound_ui::SoundView,
    pub models: crate::models_ui::ModelsView,
    /// Model files' names from the tables (an enemy's, a weapon's ...).
    names: HashMap<String, String>,
    /// The base tree and the mod, given directly (tests), else from the settings.
    paths: Option<(PathBuf, PathBuf)>,
    settings: Settings,
    game_text: String,
    new_mod: String,
    unpack: Option<Child>,
    game: Option<Child>,
    text: Option<Text>,
    error: Option<String>,
    status: String,
    selected: Option<(String, String)>,
    tables: HashMap<(String, String), TableState>,
    nav_filter: String,
    confirm_leave: bool,
    refs: crate::refs::Index,
    font: std::cell::RefCell<Option<crate::textkit::GameFont>>,
    limits: HashMap<(String, String), HashMap<String, f32>>,
    /// Each table's text in lower case, for finding a line (made when first searched).
    search: HashMap<(String, String), String>,
}

impl Studio {
    pub fn new(settings: Settings) -> Studio {
        let game_text = settings.game_dir.as_ref().map(|p| p.to_string_lossy().into_owned()).unwrap_or_default();
        let mut s = Studio {
            mode: Mode::Tables,
            pictures: Default::default(),
            sound: Default::default(),
            models: Default::default(),
            names: HashMap::new(),
            paths: None,
            settings,
            game_text,
            new_mod: String::new(),
            unpack: None,
            game: None,
            text: None,
            error: None,
            status: String::new(),
            selected: None,
            tables: HashMap::new(),
            nav_filter: String::new(),
            confirm_leave: false,
            refs: Default::default(),
            font: Default::default(),
            limits: HashMap::new(),
            search: HashMap::new(),
        };
        if s.ready() && std::env::var_os("IMOQ_STUDIO_SETUP").is_none() {
            s.open();
        }
        s
    }

    /// A studio opened on a base tree and a mod folder directly (tests).
    #[allow(dead_code)]
    pub fn with_text(text: Text, selected: Option<(&str, &str)>) -> Studio {
        Studio::with_tree(text, selected, None)
    }

    /// As with_text, with the base tree's folder (the game's font, pictures) and the mod's.
    pub fn with_tree(text: Text, selected: Option<(&str, &str)>, base: Option<&std::path::Path>) -> Studio {
        Studio::with_paths(text, selected, base.map(|b| (b.to_path_buf(), std::env::temp_dir().join("imoq-studio-test-mod"))))
    }

    pub fn with_paths(text: Text, selected: Option<(&str, &str)>, paths: Option<(PathBuf, PathBuf)>) -> Studio {
        let mut s = Studio::new(Settings::default());
        *s.font.borrow_mut() = paths.as_ref().and_then(|p| crate::textkit::GameFont::load(&p.0));
        s.names = crate::pictures::names_from_tables(&text);
        s.paths = paths;
        s.refs = crate::refs::Index::build(&text);
        s.text = Some(text);
        s.settings.mod_name = Some("test".into());
        s.selected = selected.map(|(u, t)| (u.to_owned(), t.to_owned()));
        s
    }

    fn game_dir(&self) -> Option<PathBuf> {
        self.settings.game_dir.clone().filter(|g| project::is_game_dir(g))
    }

    fn mod_dir(&self) -> Option<PathBuf> {
        Some(project::mods_dir(&self.game_dir()?).join(self.settings.mod_name.as_ref()?))
    }

    fn base_path(&self) -> Option<PathBuf> {
        match &self.paths {
            Some(p) => Some(p.0.clone()),
            None => Some(project::base_dir(&self.game_dir()?)),
        }
    }

    fn mod_path(&self) -> Option<PathBuf> {
        match &self.paths {
            Some(p) => Some(p.1.clone()),
            None => self.mod_dir(),
        }
    }

    fn ready(&self) -> bool {
        self.game_dir().is_some_and(|g| project::base_ready(&g)) && self.mod_dir().is_some_and(|m| m.is_dir())
    }

    fn open(&mut self) {
        let (Some(g), Some(m)) = (self.game_dir(), self.mod_dir()) else { return };
        match Text::load(&project::base_dir(&g), &m) {
            Ok(t) => {
                self.names = crate::pictures::names_from_tables(&t);
                self.refs = crate::refs::Index::build(&t);
                *self.font.borrow_mut() = crate::textkit::GameFont::load(&project::base_dir(&g));
                self.text = Some(t);
                self.error = None;
                self.status = format!("Editing {}", self.settings.mod_name.as_deref().unwrap_or(""));
            }
            Err(e) => self.error = Some(e),
        }
    }

    fn save(&mut self) {
        let Some(m) = self.mod_dir() else { return };
        if let Some(t) = &mut self.text {
            match t.save(&m) {
                Ok(n) => self.status = format!("Saved ({n} file{} written)", if n == 1 { "" } else { "s" }),
                Err(e) => self.error = Some(e),
            }
        }
    }

    // ---------------------------------------------------------------- setup

    fn setup(&mut self, ui: &mut egui::Ui) {
        ui.vertical_centered(|ui| {
            ui.add_space(24.0);
            ui.heading(RichText::new("IMOQ Studio").size(28.0));
            ui.label("Edit the game's items, enemies, shops, dialogue and more, as a mod.");
            ui.add_space(16.0);
        });
        let width = ui.available_width().min(640.0);
        ui.vertical_centered(|ui| {
            ui.set_max_width(width);
            egui::Frame::group(ui.style()).inner_margin(16.0).show(ui, |ui| {
                ui.set_width(width - 32.0);
                ui.with_layout(egui::Layout::top_down(egui::Align::Min), |ui| {
                // 1. The game's folder.
                step(ui, 1, "The game's folder", self.game_dir().is_some());
                let l = ui.label("The folder with the game in it (imoq and base.zip).");
                ui.horizontal(|ui| {
                    let r = ui.add(egui::TextEdit::singleline(&mut self.game_text).desired_width(width - 150.0)).labelled_by(l.id);
                    if r.changed() {
                        self.settings.game_dir = Some(PathBuf::from(self.game_text.trim()));
                    }
                    if ui.button("Choose...").clicked() {
                        if let Some(p) = rfd::FileDialog::new().set_title("The game's folder").pick_folder() {
                            self.game_text = p.to_string_lossy().into_owned();
                            self.settings.game_dir = Some(p);
                        }
                    }
                });
                if !self.game_text.trim().is_empty() && self.game_dir().is_none() {
                    ui.colored_label(Color32::LIGHT_RED, "The game isn't in that folder.");
                }
                ui.add_space(12.0);
                // 2. The game's data, unpacked.
                let game = self.game_dir();
                let unpacked = game.as_ref().is_some_and(|g| project::base_ready(g));
                step(ui, 2, "The game's data", unpacked);
                if let Some(child) = &mut self.unpack {
                    match child.try_wait() {
                        Ok(Some(st)) => {
                            if !st.success() {
                                self.error = Some("Unpacking stopped before the end (see imoq.log in the game's folder).".into());
                            }
                            self.unpack = None;
                        }
                        Ok(None) => {
                            ui.horizontal(|ui| {
                                ui.spinner();
                                ui.label("Unpacking (the game's window shows how far it is; a few minutes)...");
                            });
                            ui.ctx().request_repaint_after(std::time::Duration::from_millis(500));
                        }
                        Err(_) => self.unpack = None,
                    }
                } else if unpacked {
                    ui.label(format!("Unpacked in {}", project::base_dir(game.as_ref().unwrap()).display()));
                } else {
                    ui.label("The studio reads the game's data from a copy it unpacks once (about 2 GB).");
                    if ui.add_enabled(game.is_some(), egui::Button::new("Unpack the game's data")).clicked() {
                        match project::start_unpack(game.as_ref().unwrap()) {
                            Ok(c) => self.unpack = Some(c),
                            Err(e) => self.error = Some(e.to_string()),
                        }
                    }
                }
                ui.add_space(12.0);
                // 3. The mod.
                step(ui, 3, "Your mod", self.mod_dir().is_some_and(|m| m.is_dir()));
                ui.label("Changes are saved in a mod in the game's mods folder; the game's own data stays as it is.");
                if let Some(g) = &game {
                    let mods = project::list_mods(g);
                    if !mods.is_empty() {
                        ui.horizontal_wrapped(|ui| {
                            ui.label("Open:");
                            for m in &mods {
                                let sel = self.settings.mod_name.as_deref() == Some(m.as_str());
                                if ui.selectable_label(sel, m).clicked() {
                                    self.settings.mod_name = Some(m.clone());
                                }
                            }
                        });
                    }
                    ui.horizontal(|ui| {
                        let l = ui.label("New:");
                        ui.add(egui::TextEdit::singleline(&mut self.new_mod).hint_text("My mod").desired_width(220.0)).labelled_by(l.id);
                        let ok = project::valid_mod_name(&self.new_mod) && !mods.contains(&self.new_mod.trim().to_owned());
                        if ui.add_enabled(ok, egui::Button::new("Create")).clicked() {
                            let name = self.new_mod.trim().to_owned();
                            match std::fs::create_dir_all(project::mods_dir(g).join(&name)) {
                                Ok(()) => {
                                    self.settings.mod_name = Some(name);
                                    self.new_mod.clear();
                                }
                                Err(e) => self.error = Some(e.to_string()),
                            }
                        }
                    });
                }
                ui.add_space(16.0);
                ui.vertical_centered(|ui| {
                    if ui.add_enabled(self.ready(), egui::Button::new(RichText::new("Start editing").size(18.0))).clicked() {
                        self.settings.save();
                        self.open();
                    }
                });
                });
            });
        });
    }

    // ---------------------------------------------------------------- editing

    fn top_bar(&mut self, ui: &mut egui::Ui) {
        egui::Panel::top("top").show(ui, |ui| {
            ui.horizontal(|ui| {
                ui.label(RichText::new("IMOQ Studio").strong());
                ui.separator();
                ui.label(format!("Mod: {}", self.settings.mod_name.as_deref().unwrap_or("?")));
                let unsaved = self.text.as_ref().is_some_and(Text::unsaved);
                ui.separator();
                if ui.add_enabled(unsaved, egui::Button::new("Save")).on_hover_text("Ctrl+S").clicked() {
                    self.save();
                }
                if ui.add_enabled(unsaved, egui::Button::new("Undo all")).on_hover_text("Back to the last save").clicked() {
                    if let Some(t) = &mut self.text {
                        t.discard();
                    }
                }
                let running = self.game.as_mut().is_some_and(|c| matches!(c.try_wait(), Ok(None)));
                if ui.add_enabled(!running, egui::Button::new("Test in game")).on_hover_text("Saves, then starts the game with your mod").clicked() {
                    self.save();
                    if let Some(g) = self.game_dir() {
                        let name = self.settings.mod_name.clone().unwrap_or_default();
                        if project::mod_turned_off(&g, &name) {
                            let _ = project::turn_mod_on(&g, &name);
                        }
                        match project::start_game(&g) {
                            Ok(c) => self.game = Some(c),
                            Err(e) => self.error = Some(e.to_string()),
                        }
                    }
                }
                if ui.button("Other mod...").clicked() {
                    if unsaved {
                        self.confirm_leave = true;
                    } else {
                        self.text = None;
                    }
                }
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    if unsaved {
                        ui.colored_label(editor::CHANGED, "Unsaved changes");
                    } else {
                        ui.weak(&self.status);
                    }
                });
            });
        });
    }

    fn nav(&mut self, ui: &mut egui::Ui) {
        egui::Panel::left("nav").default_size(280.0).show(ui, |ui| {
            ui.horizontal(|ui| {
                for (m, label) in [(Mode::Tables, "Tables and text"), (Mode::Pictures, "Pictures"), (Mode::Sound, "Sound"), (Mode::Models, "Models")] {
                    if ui.selectable_label(self.mode == m, RichText::new(label).strong()).clicked() {
                        self.mode = m;
                    }
                }
            });
            ui.separator();
            if self.mode == Mode::Pictures {
                if let Some(base) = self.base_path() {
                    self.pictures.nav(ui, &base, &self.names);
                }
                return;
            }
            if self.mode == Mode::Sound {
                if let Some(base) = self.base_path() {
                    self.sound.nav(ui, &base);
                }
                return;
            }
            if self.mode == Mode::Models {
                if let Some(base) = self.base_path() {
                    self.models.nav(ui, &base, &self.names);
                }
                return;
            }
            let l = ui.label("Find");
            ui.add(egui::TextEdit::singleline(&mut self.nav_filter).hint_text("A table, or words in it")).labelled_by(l.id);
            let Some(text) = &self.text else { return };
            let f = self.nav_filter.to_lowercase();
            if f.chars().count() >= 3 {
                for (unit, u) in &text.units {
                    if let crate::json::Value::Obj(m) = &u.cur {
                        for (k, v) in m {
                            self.search.entry((unit.clone(), k.clone())).or_insert_with(|| crate::json::dump(v).to_lowercase());
                        }
                    }
                }
            }
            let search = &self.search;
            egui::ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                let others = catalog::other_units(text.units.keys());
                let mut sections: Vec<(String, Vec<(String, String)>)> = catalog::SECTIONS
                    .iter()
                    .map(|s| (s.title.to_owned(), s.units.iter().map(|(u, t)| ((*u).to_owned(), (*t).to_owned())).collect()))
                    .collect();
                if !others.is_empty() {
                    sections.push(("Other".into(), others.iter().map(|u| (u.clone(), catalog::humanize(u))).collect()));
                }
                for (title, units) in sections {
                    ui.label(RichText::new(title).strong().size(15.0));
                    for (unit, utitle) in units {
                        let Some(u) = text.units.get(&unit) else { continue };
                        let crate::json::Value::Obj(tables) = &u.cur else {
                            continue;
                        };
                        let in_text = |k: &String| f.chars().count() >= 3 && search.get(&(unit.clone(), k.clone())).is_some_and(|t| t.contains(&f));
                        let matching: Vec<&String> = tables
                            .iter()
                            .map(|(k, _)| k)
                            .filter(|k| f.is_empty() || catalog::table_title(k).to_lowercase().contains(&f) || k.to_lowercase().contains(&f) || utitle.to_lowercase().contains(&f) || in_text(k))
                            .collect();
                        if matching.is_empty() {
                            continue;
                        }
                        let head = if u.modified() { RichText::new(format!("{utitle}  *")).color(editor::CHANGED) } else { RichText::new(&utitle) };
                        let open = !f.is_empty() || self.selected.as_ref().is_some_and(|(su, _)| *su == unit);
                        egui::CollapsingHeader::new(head).id_salt(&unit).open(if open { Some(true) } else { None }).show(ui, |ui| {
                            for k in matching {
                                let changed = u.base.get(k) != u.cur.get(k);
                                let t = catalog::table_title(k);
                                let text = if changed { RichText::new(format!("{t}  *")).color(editor::CHANGED) } else { RichText::new(t) };
                                let sel = self.selected.as_ref() == Some(&(unit.clone(), k.clone()));
                                if ui.selectable_label(sel, text).on_hover_text(format!("In the game's data: {unit} / {k}")).clicked() {
                                    self.selected = Some((unit.clone(), k.clone()));
                                }
                            }
                        });
                    }
                    ui.add_space(6.0);
                }
            });
        });
    }

    fn central(&mut self, ui: &mut egui::Ui) {
        if self.mode == Mode::Models {
            let (Some(base), Some(m)) = (self.base_path(), self.mod_path()) else { return };
            let exe = self.game_dir().and_then(|g| project::game_exe(&g));
            if self.models.blender.is_none() {
                self.models.blender = self.settings.blender.clone();
            }
            egui::CentralPanel::default().show(ui, |ui| self.models.central(ui, &base, &m, exe.as_deref()));
            if self.models.blender != self.settings.blender && self.models.blender.is_some() {
                self.settings.blender = self.models.blender.clone();
                self.settings.save();
            }
            if let Some(s) = self.models.status.take() {
                self.status = s;
            }
            if let Some(e) = self.models.error.take() {
                self.error = Some(e);
            }
            return;
        }
        if self.mode == Mode::Sound {
            let (Some(base), Some(m)) = (self.base_path(), self.mod_path()) else { return };
            egui::CentralPanel::default().show(ui, |ui| self.sound.central(ui, &base, &m));
            if let Some(s) = self.sound.status.take() {
                self.status = s;
            }
            if let Some(e) = self.sound.error.take() {
                self.error = Some(e);
            }
            return;
        }
        if self.mode == Mode::Pictures {
            let (Some(base), Some(m)) = (self.base_path(), self.mod_path()) else { return };
            egui::CentralPanel::default().show(ui, |ui| self.pictures.central(ui, &base, &m));
            if let Some(s) = self.pictures.status.take() {
                self.status = s;
            }
            if let Some(e) = self.pictures.error.take() {
                self.error = Some(e);
            }
            return;
        }
        egui::CentralPanel::default().show(ui, |ui| {
            let Some((unit, table)) = self.selected.clone() else {
                ui.vertical_centered(|ui| {
                    ui.add_space(80.0);
                    ui.heading("Choose something to edit on the left.");
                    ui.label("Changed things are marked with *. Hover over a field to see what it does.");
                });
                return;
            };
            let Some(text) = &mut self.text else { return };
            let Some(u) = text.units.get_mut(&unit) else { return };
            let base = u.base.get(&table).cloned().unwrap_or(crate::json::Value::Null);
            ui.horizontal(|ui| {
                ui.heading(catalog::table_title(&table));
                ui.weak(format!("{} / {}", catalog::unit_title(&unit), table));
            });
            ui.separator();
            let st = self.tables.entry((unit.clone(), table.clone())).or_default();
            let limits = self.limits.entry((unit.clone(), table.clone())).or_insert_with(|| {
                self.font.borrow().as_ref().map(|f| editor::text_limits(&base, f)).unwrap_or_default()
            });
            let cx = editor::Cx { refs: &self.refs, unit: &unit, font: &self.font, limits };
            let mut changed = false;
            if let Some(cur) = u.cur.get_mut(&table) {
                changed = editor::table(ui, cur, &base, st, cx);
            }
            if changed {
                self.search.remove(&(unit.clone(), table.clone()));
            }
            if changed && (unit == "itemtbl" || unit == "equiptbl" || unit == "skilltbl" || unit == "enemytbl") {
                self.refs = crate::refs::Index::build(text); // (names shown elsewhere follow)
            }
        });
    }
}

fn step(ui: &mut egui::Ui, n: u32, title: &str, done: bool) {
    ui.horizontal(|ui| {
        let mark = if done { RichText::new("✔").color(Color32::from_rgb(0x60, 0xc0, 0x70)) } else { RichText::new(format!("{n}.")).strong() };
        ui.label(mark);
        ui.label(RichText::new(title).strong().size(16.0));
    });
}

impl eframe::App for Studio {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let ctx = ui.ctx().clone();
        if ctx.input_mut(|i| i.consume_key(egui::Modifiers::COMMAND, egui::Key::S)) {
            self.save();
        }
        if let Some(e) = self.error.clone() {
            egui::Panel::bottom("error").show(ui, |ui| {
                ui.horizontal(|ui| {
                    ui.colored_label(Color32::LIGHT_RED, e);
                    if ui.small_button("OK").clicked() {
                        self.error = None;
                    }
                });
            });
        }
        if self.confirm_leave {
            egui::Window::new("Unsaved changes").collapsible(false).resizable(false).show(&ctx, |ui| {
                ui.label("Save your changes first?");
                ui.horizontal(|ui| {
                    if ui.button("Save").clicked() {
                        self.save();
                        self.text = None;
                        self.confirm_leave = false;
                    }
                    if ui.button("Don't save").clicked() {
                        self.text = None;
                        self.confirm_leave = false;
                    }
                    if ui.button("Cancel").clicked() {
                        self.confirm_leave = false;
                    }
                });
            });
        }
        if self.text.is_none() {
            egui::CentralPanel::default().show(ui, |ui| self.setup(ui));
            return;
        }
        self.top_bar(ui);
        self.nav(ui);
        self.central(ui);
    }
}
