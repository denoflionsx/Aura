//! The studio's screens rendered offscreen (wgpu), saved as PNGs to look at, and its saving
//! checked. Needs an unpacked tree: IMOQ_STUDIO_BASE=<dir with TEXT/> (skipped without one).
//! Pictures go to target/ui-shots/.

use egui_kittest::kittest::Queryable;
use egui_kittest::Harness;
use imoq_studio::app::Studio;
use imoq_studio::json::Value;
use imoq_studio::text::Text;
use std::path::PathBuf;

fn base() -> Option<PathBuf> {
    std::env::var_os("IMOQ_STUDIO_BASE").map(PathBuf::from).filter(|p| p.join("TEXT").is_dir())
}

fn has_cjk() -> bool {
    imoq_studio::fonts::install(&egui::Context::default())
}

fn scratch(name: &str) -> PathBuf {
    let d = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(name);
    let _ = std::fs::remove_dir_all(&d);
    std::fs::create_dir_all(&d).unwrap();
    d
}

fn shot(h: &mut Harness<'_, Studio>, name: &str) {
    let img = h.render().expect("render");
    let dir = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("target").join("ui-shots");
    std::fs::create_dir_all(&dir).unwrap();
    img.save(dir.join(format!("{name}.png"))).unwrap();
}

#[test]
fn screens() {
    let Some(base) = base() else { return };
    let m = scratch("mod-screens");
    for (unit, table, name) in [("itemtbl", "itemTblR", "items"), ("enemytbl", "enemyTbl", "enemies"), ("mailtbl", "MailTbl", "mail"), ("shoplist", "itemShopItemList_01", "shop"), ("equiptbl", "equipmentWeapon1Tbl", "weapons"), ("skilltbl", "skillTbl", "skills"), ("tradelst", "npcDefTradeList", "trade"), ("enelist", "enemyList01", "enemylist"), ("bosstbl", "bossTbl", "bosses"), ("evmsg", "evMsgM101", "dialogue"), ("bbsmsg", "bbsMsgTbl", "board"), ("bbsmsgP", "bbsMsgTblP", "board_parody")] {
        let text = Text::load(&base, &m).unwrap();
        let mut b = Harness::builder().with_size([1280.0, 800.0]).wgpu();
        if !has_cjk() {
            b = b.allow_missing_glyphs(); // (no Japanese font on this machine: boxes)
        }
        let mut h = b.build_eframe(|cc| {
            imoq_studio::fonts::install(&cc.egui_ctx);
            Studio::with_tree(text, Some((unit, table)), Some(&base))
        });
        h.run();
        shot(&mut h, name);
    }
}

#[test]
fn setup_screen() {
    let mut h = Harness::builder().with_size([1000.0, 700.0]).wgpu().build_eframe(|_| Studio::new(Default::default()));
    h.run();
    let _ = h.get_by_label("Start editing");
    shot(&mut h, "setup");
}

#[test]
fn saving() {
    let Some(base) = base() else { return };
    let m = scratch("mod-save");
    let mut t = Text::load(&base, &m).unwrap();
    // A price changed: the mod gets itemtbl.json, nothing else, in the unpack's layout.
    let u = t.units.get_mut("itemtbl").unwrap();
    let Some(Value::Arr(rows)) = u.cur.get_mut("itemTblR") else { panic!() };
    *rows[0].get_mut("price").unwrap() = Value::Int(123);
    assert_eq!(t.save(&m).unwrap(), 1);
    let files: Vec<_> = std::fs::read_dir(m.join("TEXT")).unwrap().flatten().map(|e| e.file_name()).collect();
    assert_eq!(files, vec![std::ffi::OsString::from("itemtbl.json")]);
    let written = std::fs::read_to_string(m.join("TEXT/itemtbl.json")).unwrap();
    let original = std::fs::read_to_string(base.join("TEXT/itemtbl.json")).unwrap();
    let diff: Vec<_> = written.lines().zip(original.lines()).filter(|(a, b)| a != b).collect();
    assert_eq!(diff.len(), 1, "one line differs: {diff:?}");
    assert!(diff[0].0.contains("\"price\": 123"));
    // Loaded again: the edit is there; put back, the mod's file goes.
    let mut t = Text::load(&base, &m).unwrap();
    assert!(t.units["itemtbl"].modified());
    let u = t.units.get_mut("itemtbl").unwrap();
    u.cur = u.base.clone();
    t.save(&m).unwrap();
    assert!(!m.join("TEXT/itemtbl.json").exists());
}

#[test]
fn references_round_trip() {
    // Every item and enemy reference in the data parses, and writes back as it was.
    let Some(base) = base() else { return };
    let t = Text::load(&base, &scratch("mod-refs")).unwrap();
    let idx = imoq_studio::refs::Index::build(&t);
    let mut n = 0;
    fn walk(v: &Value, f: &mut dyn FnMut(&str)) {
        match v {
            Value::Str(s) => f(s),
            Value::Arr(a) => a.iter().for_each(|x| walk(x, f)),
            Value::Obj(m) => m.iter().for_each(|(_, x)| walk(x, f)),
            _ => {}
        }
    }
    for unit in imoq_studio::refs::ITEM_UNITS {
        walk(&t.units[*unit].base, &mut |s| {
            if let Some(r) = imoq_studio::refs::ItemRef::parse(s) {
                assert_eq!(r.write_keeping(&idx, imoq_studio::refs::name_in(s)), s, "in {unit}");
                n += 1;
            }
        });
    }
    walk(&t.units["enelist"].base, &mut |s| {
        if let Some(e) = imoq_studio::refs::parse_enemy(s) {
            assert_eq!(imoq_studio::refs::write_enemy(e, &idx), s);
            n += 1;
        }
    });
    assert!(n > 3000, "{n} references");
}

#[test]
fn games_own_text_has_no_problems() {
    // The checks must not flag the game's own text.
    let Some(base) = base() else { return };
    let t = Text::load(&base, &scratch("mod-text")).unwrap();
    let mut bad = Vec::new();
    let mut n = 0;
    fn walk(v: &Value, f: &mut dyn FnMut(&str)) {
        match v {
            Value::Str(s) => f(s),
            Value::Arr(a) => a.iter().for_each(|x| walk(x, f)),
            Value::Obj(m) => m.iter().for_each(|(_, x)| walk(x, f)),
            _ => {}
        }
    }
    for (name, u) in &t.units {
        walk(&u.base, &mut |s| {
            n += 1;
            let p = imoq_studio::textkit::problems(s);
            if !p.is_empty() && bad.len() < 10 {
                bad.push(format!("{name}: {s:?}: {p:?}"));
            }
        });
    }
    assert!(bad.is_empty(), "{n} strings; flagged: {bad:#?}");
}

#[test]
fn pictures() {
    // A model file's textures shown, and a picture put back in: the mod gets the folder, the
    // texture is still an indexed PNG of the same size, and putting the original back empties it.
    let Some(base) = base() else { return };
    let m = scratch("mod-pictures");
    let text = Text::load(&base, &m).unwrap();
    let names = imoq_studio::pictures::names_from_tables(&text);
    assert_eq!(names.get("CTU1BODY").map(String::as_str), Some("Kite"));
    let mut b = Harness::builder().with_size([1280.0, 800.0]).wgpu();
    if !has_cjk() {
        b = b.allow_missing_glyphs();
    }
    let (bb, mm) = (base.clone(), m.clone());
    let mut h = b.build_eframe(move |cc| {
        imoq_studio::fonts::install(&cc.egui_ctx);
        let mut s = Studio::with_paths(text, None, Some((bb.clone(), mm.clone())));
        s.mode = imoq_studio::app::Mode::Pictures;
        s.pictures.select(&bb, &names, "DATA/DATA.BIN/town/TOWN01D.CCS", 0);
        s
    });
    h.run();
    shot(&mut h, "pictures");

    let rel = std::path::Path::new("DATA/DATA.BIN/spc/CTU1BODY.CCS");
    let tex = imoq_studio::pictures::textures(&base.join(rel)).remove(0);
    let orig = imoq_studio::pictures::read_indexed(&base.join(rel).join(&tex.images[0])).unwrap();
    let mut rgba = orig.rgba(None);
    for px in rgba.chunks_mut(4).take(orig.w * 8) {
        px.copy_from_slice(&[255, 0, 0, 255]); // (a red band across the top)
    }
    let folder = imoq_studio::pictures::mod_folder(&base, &m, rel).unwrap();
    imoq_studio::pictures::import(&folder, &tex, &rgba, orig.w, orig.h, false).unwrap();
    let now = imoq_studio::pictures::read_indexed(&folder.join(&tex.images[0])).unwrap();
    assert_eq!((now.w, now.h, now.depth), (orig.w, orig.h, orig.depth));
    let top = now.rgba(None);
    assert!(top[0] > 200 && top[1] < 60, "red at the top: {:?}", &top[..4]);
    assert!(imoq_studio::pictures::changed(&base, &m, &rel.join(&tex.images[0])));
    std::fs::copy(base.join(rel).join(&tex.images[0]), folder.join(&tex.images[0])).unwrap();
    assert!(imoq_studio::pictures::tidy(&base, &m, rel).unwrap());
    assert!(!m.join(rel).exists());
}

#[test]
fn kite_red_band_mod() {
    // Writes a mod for an in-game check: Kite's texture with a red band (IMOQ_STUDIO_E2E=<mods dir>).
    let (Some(base), Some(out)) = (base(), std::env::var_os("IMOQ_STUDIO_E2E").map(PathBuf::from)) else { return };
    let m = out.join("studio-picture-test");
    let _ = std::fs::remove_dir_all(&m);
    let rel = std::path::Path::new("DATA/DATA.BIN/spc/CTU1BODY.CCS");
    let tex = imoq_studio::pictures::textures(&base.join(rel)).remove(0);
    let orig = imoq_studio::pictures::read_indexed(&base.join(rel).join(&tex.images[0])).unwrap();
    let mut rgba = orig.rgba(None);
    for px in rgba.chunks_mut(4) {
        px[0] = 255; // (everything redder)
    }
    let folder = imoq_studio::pictures::mod_folder(&base, &m, rel).unwrap();
    imoq_studio::pictures::import(&folder, &tex, &rgba, orig.w, orig.h, false).unwrap();
}

#[test]
fn font_blocks_mod() {
    // Writes a mod for an in-game check: the large English font all ink (IMOQ_STUDIO_E2E=<mods dir>).
    let (Some(base), Some(out)) = (base(), std::env::var_os("IMOQ_STUDIO_E2E").map(PathBuf::from)) else { return };
    let m = out.join("studio-font-test");
    let _ = std::fs::remove_dir_all(&m);
    let rel = std::path::Path::new("FONT");
    let tex = imoq_studio::pictures::textures(&base.join(rel)).into_iter().find(|t| t.name == "ef12x20").unwrap();
    let orig = imoq_studio::pictures::read_indexed(&base.join(rel).join(&tex.images[0])).unwrap();
    let rgba: Vec<u8> = (0..orig.w * orig.h).flat_map(|i| if (i / orig.w) % 20 < 10 { [255, 255, 255, 255] } else { [0, 0, 0, 255] }).collect();
    let folder = imoq_studio::pictures::mod_folder(&base, &m, rel).unwrap();
    imoq_studio::pictures::import(&folder, &tex, &rgba, orig.w, orig.h, true).unwrap();
}

#[test]
fn sounds() {
    // The voice lines named by the tables, a line replaced by any WAV (converted to the bank's
    // format), and put back.
    let Some(base) = base() else { return };
    let m = scratch("mod-sound");
    let groups = imoq_studio::sound::groups(&base);
    let g = groups.iter().find(|g| g.rel == std::path::Path::new("VOICE/PGUSO.BIN")).expect("the bank");
    let mut sounds = imoq_studio::sound::sounds(&base, g);
    let at = sounds.iter().position(|s| s.file == "chibiguso_000.wav").unwrap();
    sounds.swap(0, at);
    assert_eq!(sounds[0].title, "Chibiguso 1");
    let src = m.join("tone.wav");
    let tone = imoq_studio::sound::Wav { channels: 2, rate: 44100, samples: (0..44100 * 2).map(|i| ((i / 2) as f32 * 0.06).sin() * 0.5).collect() };
    imoq_studio::sound::write_wav(&src, &tone).unwrap();
    imoq_studio::sound::replace(&base, &m, g, &sounds[0], &src).unwrap();
    let w = imoq_studio::sound::read_wav(&m.join(&g.rel).join(&sounds[0].file)).unwrap();
    assert_eq!((w.channels, w.rate), (1, 48000));
    assert!((w.seconds() - 1.0).abs() < 0.01);
    imoq_studio::sound::restore(&base, &m, g, &sounds[0]).unwrap();
    assert!(!m.join(&g.rel).exists());

    let mut b = Harness::builder().with_size([1280.0, 800.0]).wgpu();
    if !has_cjk() {
        b = b.allow_missing_glyphs();
    }
    let text = Text::load(&base, &m).unwrap();
    let (bb, mm) = (base.clone(), m.clone());
    let mut h = b.build_eframe(move |cc| {
        imoq_studio::fonts::install(&cc.egui_ctx);
        let mut s = Studio::with_paths(text, None, Some((bb.clone(), mm.clone())));
        s.mode = imoq_studio::app::Mode::Sound;
        s.sound.select(&bb, "VOICE/PGUSO.BIN");
        s
    });
    h.run();
    shot(&mut h, "sound");
}

#[test]
fn models() {
    let Some(base) = base() else { return };
    let m = scratch("mod-models");
    let text = Text::load(&base, &m).unwrap();
    let names = imoq_studio::pictures::names_from_tables(&text);
    let mut b = Harness::builder().with_size([1280.0, 800.0]).wgpu();
    if !has_cjk() {
        b = b.allow_missing_glyphs();
    }
    let (bb, mm) = (base.clone(), m.clone());
    let mut h = b.build_eframe(move |cc| {
        imoq_studio::fonts::install(&cc.egui_ctx);
        let mut s = Studio::with_paths(text, None, Some((bb.clone(), mm.clone())));
        s.mode = imoq_studio::app::Mode::Models;
        s.models.select(&bb, &names, "DATA/DATA.BIN/spc/CTU1BODY.CCS");
        s
    });
    h.run();
    shot(&mut h, "models");
}

/// The import window with a model fitted, the built-in motion kit chosen and the preview
/// walking. Needs a body's export and a model: IMOQ_STUDIO_IMPORT="<export .gltf>;<model>"
/// (skipped without). The export is only read.
#[test]
fn import_window() {
    let Some(v) = std::env::var_os("IMOQ_STUDIO_IMPORT").and_then(|v| v.into_string().ok()) else { return };
    let (gltf, model) = v.split_once(';').expect("IMOQ_STUDIO_IMPORT=<export .gltf>;<model>");
    let dir = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("target").join("ui-shots");
    std::fs::create_dir_all(&dir).unwrap();
    for (name, kit, shown) in [("import-own-standing", None, 1), ("import-kit-standing", Some("Universal"), 1), ("import-kit-walking", Some("Universal"), 2)] {
        let mut imp = imoq_studio::charimp_ui::Importer::new(PathBuf::from(gltf), None, None);
        imp.set_up(PathBuf::from(model), kit, shown, 0.25);
        // (the bone table's boxes are named by their rows, not for a screen reader)
        let mut h = Harness::builder().with_size([1280.0, 800.0]).with_accessibility_check(false).wgpu().build_ui(move |ui| {
            imoq_studio::fonts::install(ui.ctx());
            imp.ui(ui);
            assert_eq!(imp.error, None);
        });
        h.run();
        h.render().expect("render").save(dir.join(format!("{name}.png"))).unwrap();
    }
}

#[test]
fn a_selected_tables_node_closes() {
    // A tree node holding the selected table was opened again every frame, so clicking it to
    // close did nothing. It opens when it comes to hold the selection, and then closes on a click.
    let Some(base) = base() else { return };
    let m = scratch("mod-tree");
    let text = Text::load(&base, &m).unwrap();
    let Some(Value::Obj(tables)) = text.units.get("world_man").map(|u| u.cur.clone()) else { panic!("world_man") };
    let first = tables.iter().next().map(|(k, _)| k.clone()).unwrap();
    let row = imoq_studio::catalog::table_title(&first);
    let mut b = Harness::builder().with_size([1280.0, 800.0]).wgpu();
    if !has_cjk() {
        b = b.allow_missing_glyphs();
    }
    let mut h = b.build_eframe(|cc| {
        imoq_studio::fonts::install(&cc.egui_ctx);
        Studio::with_tree(text, Some(("world_man", first.as_str())), Some(&base))
    });
    // (its name shows in the tree and as the editor's heading)
    let shown = |h: &Harness<'_, Studio>| h.query_all_by_label(&row).count();
    h.run();
    let open = shown(&h);
    h.get_by_label("Chaos Gate words and areas").click();
    h.run();
    assert_eq!(shown(&h), open - 1, "closed by a click");
    h.get_by_label("Chaos Gate words and areas").click();
    h.run();
    assert_eq!(shown(&h), open, "and open again");
}
