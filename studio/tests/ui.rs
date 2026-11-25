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
    for (unit, table, name) in [("itemtbl", "itemTblR", "items"), ("enemytbl", "enemyTbl", "enemies"), ("mailtbl", "MailTbl", "mail"), ("shoplist", "itemShopItemList_01", "shop"), ("equiptbl", "equipmentWeapon1Tbl", "weapons"), ("skilltbl", "skillTbl", "skills"), ("tradelst", "npcDefTradeList", "trade"), ("enelist", "enemyList01", "enemylist"), ("bosstbl", "bossTbl", "bosses"), ("evmsg", "evMsgM101", "dialogue"), ("bbsmsg", "bbsMsgTbl", "board")] {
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
