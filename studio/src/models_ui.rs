//! The Models view: a model file made editable in Blender through the game's own export
//! (`imoq --blender <folder>`: glTF files in the folder's blender/ folder; the game imports what
//! Blender saves there when it packs the folder). The studio doesn't edit models itself.

use crate::pictures::{self, Folder};
use egui::{Color32, RichText, Ui};
use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::process::Child;

#[derive(Default)]
pub struct ModelsView {
    folders: Option<Vec<Folder>>,
    filter: String,
    open: Option<usize>,
    export: Option<(PathBuf, Child)>,
    confirm_remove: bool,
    pub blender: Option<PathBuf>,
    importer: Option<crate::charimp_ui::Importer>,
    pub status: Option<String>,
    pub error: Option<String>,
}

/// Blender's executable: the one given, else on the PATH or where its installer puts it.
pub fn find_blender(given: Option<&Path>) -> Option<PathBuf> {
    if let Some(g) = given.filter(|g| g.is_file()) {
        return Some(g.to_path_buf());
    }
    let exe = if cfg!(windows) { "blender.exe" } else { "blender" };
    if let Some(p) = std::env::var_os("PATH").and_then(|p| std::env::split_paths(&p).map(|d| d.join(exe)).find(|p| p.is_file())) {
        return Some(p);
    }
    let roots: &[&str] = if cfg!(windows) { &["C:\\Program Files\\Blender Foundation"] } else { &["/usr/bin", "/snap/bin", "/opt"] };
    for r in roots {
        let mut found: Vec<PathBuf> = std::fs::read_dir(r).into_iter().flatten().flatten().map(|e| e.path().join(exe)).filter(|p| p.is_file()).collect();
        found.sort();
        if let Some(p) = found.pop() {
            return Some(p); // (the newest version's)
        }
    }
    None
}

fn show_folder(dir: &Path) {
    let opener = if cfg!(windows) { "explorer" } else if cfg!(target_os = "macos") { "open" } else { "xdg-open" };
    let _ = std::process::Command::new(opener).arg(dir).spawn();
}

impl ModelsView {
    pub fn select(&mut self, base: &Path, names: &HashMap<String, String>, rel: &str) {
        let f = self.folders.get_or_insert_with(|| pictures::folders(base, names).into_iter().filter(|f| f.category != "fonts").collect());
        self.open = f.iter().position(|x| x.rel == Path::new(rel));
    }

    pub fn nav(&mut self, ui: &mut Ui, base: &Path, names: &HashMap<String, String>) {
        let folders = self.folders.get_or_insert_with(|| pictures::folders(base, names).into_iter().filter(|f| f.category != "fonts").collect());
        let l = ui.label("Find");
        ui.add(egui::TextEdit::singleline(&mut self.filter).hint_text("A name or file")).labelled_by(l.id);
        let f = self.filter.to_lowercase();
        egui::ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
            let mut cats: Vec<&str> = Vec::new();
            for fo in folders.iter() {
                if !cats.contains(&fo.category.as_str()) {
                    cats.push(&fo.category);
                }
            }
            cats.sort_by_key(|c| pictures::CATEGORIES.iter().position(|(k, _)| k == c).unwrap_or(99));
            for cat in cats {
                let idx: Vec<usize> = folders
                    .iter()
                    .enumerate()
                    .filter(|(_, x)| x.category == cat && (f.is_empty() || format!("{} {}", x.file, x.title.as_deref().unwrap_or("")).to_lowercase().contains(&f)))
                    .map(|(i, _)| i)
                    .collect();
                if idx.is_empty() {
                    continue;
                }
                let title = if cat == "cutscenes" { "Cutscenes".to_owned() } else { pictures::category_title(cat) };
                let open = !f.is_empty() || self.open.is_some_and(|o| folders[o].category == cat);
                egui::CollapsingHeader::new(format!("{title}  ({})", idx.len())).id_salt(cat).open(crate::editor::reveal(ui, ("models", cat), open)).show(ui, |ui| {
                    for i in idx {
                        let x = &folders[i];
                        let label = x.title.as_ref().map_or_else(|| x.file.clone(), |t| format!("{t}  ·  {}", x.file));
                        if ui.selectable_label(self.open == Some(i), label).clicked() {
                            self.open = Some(i);
                            self.confirm_remove = false;
                        }
                    }
                });
            }
        });
    }

    pub fn central(&mut self, ui: &mut Ui, base: &Path, mod_dir: &Path, game_exe: Option<&Path>) {
        let Some(folder) = self.open.and_then(|o| self.folders.as_ref()?.get(o)).cloned() else {
            ui.vertical_centered(|ui| {
                ui.add_space(80.0);
                ui.heading("Choose a model file on the left.");
                ui.label("Models are edited in Blender: the studio puts a model in your mod, exported for Blender,");
                ui.label("and the game takes what you save there the next time it starts.");
            });
            return;
        };
        let mine = mod_dir.join(&folder.rel);
        let blender_dir = mine.join("blender");
        // The import screen, for a body of this folder.
        if let Some(imp) = &mut self.importer {
            if imp.target_path.starts_with(&blender_dir) && !imp.closed {
                imp.ui(ui);
                if let Some(s) = imp.status.take() {
                    self.status = Some(s);
                }
                if let Some(e) = imp.error.take() {
                    self.error = Some(e);
                }
                return;
            }
            self.importer = None;
        }
        ui.horizontal(|ui| {
            ui.heading(folder.title.clone().unwrap_or_else(|| folder.file.clone()));
            ui.weak(folder.rel.to_string_lossy());
        });
        let src = if mine.is_dir() { mine.clone() } else { base.join(&folder.rel) };
        let count = |d: &str| std::fs::read_dir(src.join(d)).map(|r| r.count()).unwrap_or(0);
        ui.label(format!("{} models, {} textures, {} animations", count("models"), count("textures"), count("animations")));
        ui.separator();
        // An export running: wait for it.
        if let Some((dir, child)) = &mut self.export {
            match child.try_wait() {
                Ok(Some(st)) => {
                    if st.success() && dir.join("blender").is_dir() {
                        self.status = Some("Exported for Blender".into());
                    } else {
                        self.error = Some("The export didn't finish (see imoq.log in the game's folder).".into());
                    }
                    self.export = None;
                }
                Ok(None) => {
                    ui.horizontal(|ui| {
                        ui.spinner();
                        ui.label("Exporting for Blender (the game's window shows how far it is)...");
                    });
                    ui.ctx().request_repaint_after(std::time::Duration::from_millis(300));
                    return;
                }
                Err(_) => self.export = None,
            }
        }
        let gltfs: Vec<PathBuf> = std::fs::read_dir(&blender_dir)
            .into_iter()
            .flatten()
            .flatten()
            .map(|e| e.path())
            .filter(|p| p.extension().is_some_and(|x| x == "gltf"))
            .collect();
        if gltfs.is_empty() {
            ui.label("Not editable in Blender yet.");
            let can = game_exe.is_some();
            if ui.add_enabled(can, egui::Button::new(RichText::new("Make it editable in Blender").size(16.0))).on_hover_text("Copies this model file into your mod and exports it as glTF").clicked() {
                let r = pictures::mod_folder(base, mod_dir, &folder.rel).and_then(|dir| {
                    let child = std::process::Command::new(game_exe.unwrap())
                        .arg("--blender")
                        .arg(&dir)
                        .current_dir(game_exe.unwrap().parent().unwrap_or(Path::new(".")))
                        .spawn()
                        .map_err(|e| e.to_string())?;
                    Ok((dir, child))
                });
                match r {
                    Ok(x) => self.export = Some(x),
                    Err(e) => self.error = Some(e),
                }
            }
            if !can {
                ui.weak("(the game's executable isn't known: choose the game's folder in the setup)");
            }
            return;
        }
        ui.label(RichText::new("Editable in Blender").strong().color(Color32::from_rgb(0x70, 0xd0, 0x80)));
        for g in &gltfs {
            ui.monospace(g.to_string_lossy());
        }
        ui.label("Open it in Blender, change it, and export it back over the same .gltf file (glTF Separate). The game imports it when it next starts: use Test in game.");
        // A skinned body: another rigged model can become it.
        if let Some(g) = gltfs.iter().find(|g| std::fs::read_to_string(g).is_ok_and(|t| t.contains("\"skins\""))) {
            ui.add_space(4.0);
            if ui.button("Import a character...").on_hover_text("Make another rigged model (.zobj, .gltf, .glb) this body").clicked() {
                self.importer = Some(crate::charimp_ui::Importer::new(g.clone(), base.join(&folder.rel).parent().map(Path::to_path_buf), base.parent().map(|d| d.join("kits"))));
            }
        }
        ui.add_space(6.0);
        ui.horizontal(|ui| {
            let blender = find_blender(self.blender.as_deref());
            if ui.add_enabled(blender.is_some(), egui::Button::new("Open in Blender")).clicked() {
                let g = gltfs[0].to_string_lossy().replace('\\', "/");
                let expr = format!("import bpy; bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath=r'{g}')");
                if let Err(e) = std::process::Command::new(blender.unwrap()).arg("--python-expr").arg(expr).spawn() {
                    self.error = Some(format!("Blender didn't start: {e}"));
                }
            }
            if ui.button("Where's Blender?").on_hover_text("Choose Blender's executable").clicked() {
                if let Some(p) = rfd::FileDialog::new().set_title("Blender's executable").pick_file() {
                    self.blender = Some(p);
                }
            }
            if ui.button("Show the folder").clicked() {
                show_folder(&blender_dir);
            }
        });
        if find_blender(self.blender.as_deref()).is_none() {
            ui.weak("Blender wasn't found: open the .gltf from Blender (File > Import > glTF), or say where it is.");
        }
        ui.add_space(10.0);
        if !self.confirm_remove {
            if ui.button("Take this model out of my mod").clicked() {
                self.confirm_remove = true;
            }
        } else {
            ui.horizontal(|ui| {
                ui.colored_label(crate::editor::CHANGED, "Its Blender files and any changes to it go. Sure?");
                if ui.button("Take it out").clicked() {
                    match std::fs::remove_dir_all(&mine) {
                        Ok(()) => self.status = Some("The model is back to the original".into()),
                        Err(e) => self.error = Some(e.to_string()),
                    }
                    self.confirm_remove = false;
                }
                if ui.button("Keep it").clicked() {
                    self.confirm_remove = false;
                }
            });
        }
    }
}
