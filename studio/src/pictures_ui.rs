//! The Pictures view: the game's model files, cutscenes and fonts by what they are, each one's
//! textures, and a texture's colours, other colourings, export, import and the way back.

use crate::pictures::{self, Folder, Indexed, Texture};
use egui::{Color32, RichText, Ui};
use std::collections::HashMap;
use std::path::{Path, PathBuf};

#[derive(Default)]
pub struct PicturesView {
    folders: Option<Vec<Folder>>,
    filter: String,
    open: Option<usize>,
    textures: Vec<Texture>,
    selected: usize,
    /// Which palette shows the selected texture: None its own, else an other colouring's file.
    palette: Option<String>,
    images: HashMap<String, egui::TextureHandle>,
    pending_import: Option<(PathBuf, usize, usize, Vec<u8>)>,
    pub status: Option<String>,
    pub error: Option<String>,
}

impl PicturesView {
    /// Opens the folder (by its tree path) and texture (by index): for tests and links.
    pub fn select(&mut self, base: &Path, names: &HashMap<String, String>, rel: &str, texture: usize) {
        let folders = self.folders.get_or_insert_with(|| pictures::folders(base, names));
        self.open = folders.iter().position(|f| f.rel == Path::new(rel));
        self.textures.clear();
        self.selected = texture;
    }

    pub fn nav(&mut self, ui: &mut Ui, base: &Path, names: &HashMap<String, String>) {
        let folders = self.folders.get_or_insert_with(|| pictures::folders(base, names));
        let l = ui.label("Find");
        ui.add(egui::TextEdit::singleline(&mut self.filter).hint_text("A name or file")).labelled_by(l.id);
        let f = self.filter.to_lowercase();
        let mut by_cat: Vec<(String, Vec<usize>)> = Vec::new();
        for (i, fo) in folders.iter().enumerate() {
            let hay = format!("{} {} {}", fo.file, fo.title.as_deref().unwrap_or(""), pictures::category_title(&fo.category)).to_lowercase();
            if !f.is_empty() && !hay.contains(&f) {
                continue;
            }
            match by_cat.iter_mut().find(|(c, _)| *c == fo.category) {
                Some((_, v)) => v.push(i),
                None => by_cat.push((fo.category.clone(), vec![i])),
            }
        }
        let order = |c: &str| pictures::CATEGORIES.iter().position(|(k, _)| *k == c).unwrap_or(99);
        by_cat.sort_by_key(|(c, _)| order(c));
        egui::ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
            for (cat, idx) in by_cat {
                let title = match cat.as_str() {
                    "cutscenes" => "Cutscenes".to_owned(),
                    "fonts" => "Fonts".to_owned(),
                    c => pictures::category_title(c),
                };
                let open = !f.is_empty() || self.open.is_some_and(|o| folders[o].category == cat);
                egui::CollapsingHeader::new(format!("{title}  ({})", idx.len())).id_salt(&cat).open(crate::editor::reveal(ui, ("pictures", &cat), open)).show(ui, |ui| {
                    for i in idx {
                        let fo = &folders[i];
                        let label = match &fo.title {
                            Some(t) => format!("{t}  ·  {}", fo.file),
                            None => fo.file.clone(),
                        };
                        if ui.selectable_label(self.open == Some(i), label).clicked() {
                            self.open = Some(i);
                            self.textures.clear();
                            self.selected = 0;
                            self.palette = None;
                        }
                    }
                });
            }
        });
    }

    pub fn central(&mut self, ui: &mut Ui, base: &Path, mod_dir: &Path) {
        let Some(folder) = self.open.and_then(|o| self.folders.as_ref()?.get(o)).cloned() else {
            ui.vertical_centered(|ui| {
                ui.add_space(80.0);
                ui.heading("Choose a model file, a cutscene or the fonts on the left.");
                ui.label("Each texture can be exported to a picture, painted, and put back in.");
            });
            return;
        };
        let in_mod = mod_dir.join(&folder.rel).is_dir();
        let dir = if in_mod { mod_dir.join(&folder.rel) } else { base.join(&folder.rel) };
        if self.textures.is_empty() {
            self.textures = pictures::textures(&dir);
        }
        ui.horizontal(|ui| {
            ui.heading(folder.title.clone().unwrap_or_else(|| folder.file.clone()));
            ui.weak(folder.rel.to_string_lossy());
        });
        if self.textures.is_empty() {
            ui.label("No textures in this one.");
            return;
        }
        ui.separator();
        // The textures as a strip of thumbnails.
        egui::ScrollArea::horizontal().id_salt("thumbs").max_height(120.0).show(ui, |ui| {
            ui.horizontal(|ui| {
                for (i, t) in self.textures.clone().iter().enumerate() {
                    let changed = pictures::changed(base, mod_dir, &folder.rel.join(&t.images[0]));
                    ui.vertical(|ui| {
                        if let Some(h) = self.image(ui.ctx(), &dir, &t.images[0], None) {
                            let size = h.size_vec2();
                            let s = (88.0 / size.x.max(size.y)).min(4.0);
                            let r = ui.add(egui::Image::new(&h).fit_to_exact_size(size * s).sense(egui::Sense::click()));
                            if self.selected == i {
                                ui.painter().rect_stroke(r.rect.expand(2.0), 2.0, egui::Stroke::new(2.0, Color32::from_rgb(0x60, 0xa0, 0xff)), egui::StrokeKind::Outside);
                            }
                            if r.clicked() {
                                self.selected = i;
                                self.palette = None;
                            }
                        }
                        let name = if changed { RichText::new(format!("{} *", t.name)).color(crate::editor::CHANGED) } else { RichText::new(&t.name).small() };
                        ui.label(name);
                    });
                }
            });
        });
        ui.separator();
        let Some(tex) = self.textures.get(self.selected.min(self.textures.len() - 1)).cloned() else { return };
        let Ok(img) = pictures::read_indexed(&dir.join(&tex.images[0])) else {
            ui.colored_label(Color32::LIGHT_RED, "This texture's picture can't be read.");
            return;
        };
        ui.horizontal_top(|ui| {
            // The texture, large, in the chosen colours.
            ui.vertical(|ui| {
                let pal = self.palette.as_ref().and_then(|p| pictures::read_palette(&dir.join(p)).ok());
                let which = self.palette.clone();
                if let Some(h) = self.image(ui.ctx(), &dir, &tex.images[0], which.as_deref().zip(pal.as_deref())) {
                    let size = h.size_vec2();
                    let s = (420.0 / size.x.max(size.y)).clamp(0.5, 8.0);
                    // A checkerboard behind, for the transparent parts.
                    let (rect, _) = ui.allocate_exact_size(size * s, egui::Sense::hover());
                    checker(ui, rect);
                    ui.painter().image(h.id(), rect, egui::Rect::from_min_max(egui::pos2(0.0, 0.0), egui::pos2(1.0, 1.0)), Color32::WHITE);
                }
                ui.label(format!("{} × {}, {} colours, {} size{}", img.w, img.h, tex.colours, tex.images.len(), if tex.images.len() == 1 { "" } else { "s (mip levels)" }));
            });
            ui.separator();
            ui.vertical(|ui| self.side(ui, base, mod_dir, &folder, &dir, &tex, &img));
        });
    }

    #[allow(clippy::too_many_arguments)]
    fn side(&mut self, ui: &mut Ui, base: &Path, mod_dir: &Path, folder: &Folder, dir: &Path, tex: &Texture, img: &Indexed) {
        ui.label(RichText::new(&tex.name).strong().size(16.0));
        if !tex.other_palettes.is_empty() {
            ui.horizontal_wrapped(|ui| {
                ui.label("Colours:");
                if ui.selectable_label(self.palette.is_none(), "its own").clicked() {
                    self.palette = None;
                }
                for p in &tex.other_palettes {
                    let n = Path::new(p).file_stem().map(|s| s.to_string_lossy().into_owned()).unwrap_or_default();
                    if ui.selectable_label(self.palette.as_deref() == Some(p), n).on_hover_text("Another colouring of the same picture").clicked() {
                        self.palette = Some(p.clone());
                    }
                }
            });
        }
        // The palette: click a colour to change it.
        let colours = match &self.palette {
            Some(p) => pictures::read_palette(&dir.join(p)).unwrap_or_default(),
            None => img.palette.clone(),
        };
        let used: std::collections::HashSet<u8> = img.pixels.iter().copied().collect();
        ui.label(RichText::new("Palette (click a colour to change it; faded: not used)").weak());
        let mut edit: Option<(usize, [u8; 4])> = None;
        ui.spacing_mut().interact_size = egui::vec2(16.0, 16.0);
        egui::Grid::new("palette").spacing([2.0, 2.0]).show(ui, |ui| {
            for (i, c) in colours.iter().enumerate() {
                let mut col = Color32::from_rgba_unmultiplied(c[0], c[1], c[2], c[3]);
                let r = ui.color_edit_button_srgba(&mut col).on_hover_text(format!("Colour {i}: {}, {}, {}, alpha {}", c[0], c[1], c[2], c[3]));
                if !used.contains(&(i as u8)) {
                    ui.painter().rect_filled(r.rect, 0.0, Color32::from_black_alpha(140));
                }
                let n = col.to_srgba_unmultiplied();
                if n != *c {
                    edit = Some((i, n));
                }
                if (i + 1) % 16 == 0 {
                    ui.end_row();
                }
            }
        });
        if let Some((i, c)) = edit {
            let r = pictures::mod_folder(base, mod_dir, &folder.rel).and_then(|m| match &self.palette {
                None => pictures::set_colour(&m, tex, i, c),
                Some(p) => {
                    let mut pal = pictures::read_palette(&m.join(p))?;
                    pal[i] = c;
                    pictures::write_palette(&m.join(p), &pal)
                }
            });
            self.after_write(r, "Colour changed");
        }
        ui.add_space(8.0);
        ui.horizontal(|ui| {
            if ui.button("Export picture...").on_hover_text("Save it as a PNG to paint in any program").clicked() {
                if let Some(p) = rfd::FileDialog::new().set_file_name(format!("{}.png", tex.name)).add_filter("PNG", &["png"]).save_file() {
                    let pal = self.palette.as_ref().and_then(|p| pictures::read_palette(&dir.join(p)).ok());
                    let r = pictures::write_rgba(&p, img.w, img.h, &img.rgba(pal.as_deref()));
                    self.after_write(r.map(|_| ()), &format!("Exported to {}", p.display()));
                }
            }
            if ui.button("Import picture...").on_hover_text("Put a painted PNG in (the same size)").clicked() {
                if let Some(p) = rfd::FileDialog::new().add_filter("PNG", &["png"]).pick_file() {
                    match pictures::read_rgba(&p) {
                        Ok((w, h, rgba)) => self.pending_import = Some((p, w, h, rgba)),
                        Err(e) => self.error = Some(e),
                    }
                }
            }
        });
        if let Some((path, w, h, rgba)) = self.pending_import.clone() {
            egui::Frame::group(ui.style()).show(ui, |ui| {
                ui.label(format!("Put {} in:", path.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default()));
                let (w, h, rgba) = if (w, h) != (img.w, img.h) {
                    ui.colored_label(crate::editor::CHANGED, format!("It's {w}×{h}; the texture is {}×{}: it will be scaled to fit.", img.w, img.h));
                    (img.w, img.h, pictures::resize(&rgba, w, h, img.w, img.h))
                } else {
                    (w, h, rgba)
                };
                let mut done = None;
                if ui.button("Keep the texture's colours").on_hover_text("Each pixel becomes the nearest of the palette's colours: other colourings stay right").clicked() {
                    done = Some(true);
                }
                let shared = !tex.other_palettes.is_empty();
                let b = ui.button(format!("Make new colours ({} at most)", tex.colours));
                let b = if shared { b.on_hover_text("This texture has other colourings: they'd show the new picture with the old colours") } else { b };
                if b.clicked() {
                    done = Some(false);
                }
                if shared {
                    ui.weak("(it has other colourings: new colours would make them wrong)");
                }
                if ui.button("Cancel").clicked() {
                    self.pending_import = None;
                }
                if let Some(keep) = done {
                    let r = pictures::mod_folder(base, mod_dir, &folder.rel).and_then(|m| pictures::import(&m, tex, &rgba, w, h, keep).map(|_| ()));
                    self.pending_import = None;
                    self.after_write(r, "Picture put in");
                }
            });
        }
        if tex.images.iter().any(|i| pictures::changed(base, mod_dir, &folder.rel.join(i))) || tex.other_palettes.iter().any(|p| pictures::changed(base, mod_dir, &folder.rel.join(p))) {
            ui.add_space(8.0);
            if ui.button("Put back the original").clicked() {
                let mut r = Ok(());
                for f in tex.images.iter().chain(tex.other_palettes.iter()) {
                    if r.is_ok() {
                        r = std::fs::copy(base.join(&folder.rel).join(f), mod_dir.join(&folder.rel).join(f)).map(|_| ()).map_err(|e| e.to_string());
                    }
                }
                if r.is_ok() {
                    let _ = pictures::tidy(base, mod_dir, &folder.rel);
                }
                self.after_write(r, "Original put back");
            }
        }
    }

    fn after_write(&mut self, r: Result<(), String>, what: &str) {
        match r {
            Ok(()) => self.status = Some(format!("{what} (written to your mod)")),
            Err(e) => self.error = Some(e),
        }
        self.images.clear();
        self.textures.clear();
    }

    /// A picture as a texture to draw (cached by its file and palette).
    fn image(&mut self, ctx: &egui::Context, dir: &Path, file: &str, palette: Option<(&str, &[[u8; 4]])>) -> Option<egui::TextureHandle> {
        let key = format!("{}|{}|{}", dir.display(), file, palette.map_or("", |p| p.0));
        if let Some(h) = self.images.get(&key) {
            return Some(h.clone());
        }
        let img = pictures::read_indexed(&dir.join(file)).ok()?;
        let rgba = img.rgba(palette.map(|p| p.1));
        let ci = egui::ColorImage::from_rgba_unmultiplied([img.w, img.h], &rgba);
        let h = ctx.load_texture(key.clone(), ci, egui::TextureOptions::NEAREST);
        self.images.insert(key, h.clone());
        Some(h)
    }
}

fn checker(ui: &Ui, rect: egui::Rect) {
    let p = ui.painter();
    let n = 12.0;
    let (cols, rows) = ((rect.width() / n).ceil() as i32, (rect.height() / n).ceil() as i32);
    for y in 0..rows {
        for x in 0..cols {
            let c = if (x + y) % 2 == 0 { Color32::from_gray(70) } else { Color32::from_gray(100) };
            let r = egui::Rect::from_min_size(rect.min + egui::vec2(x as f32 * n, y as f32 * n), egui::vec2(n, n)).intersect(rect);
            p.rect_filled(r, 0.0, c);
        }
    }
}
