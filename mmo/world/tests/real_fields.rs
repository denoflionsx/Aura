// With the real tables (IMOQ_MMO_BASE=<an unpacked base>; skipped without): fields from keywords.
use imoq_data::Tables;
use imoq_world::fieldgen::FieldCode;

#[test]
fn field_13026_has_the_kinds_the_client_showed() {
    let Ok(base) = std::env::var("IMOQ_MMO_BASE") else { return };
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    for server in 0..t.world.enemy_lists.len() as i32 {
        let c = FieldCode::generate(&t.world, [0, 13, 26], server).unwrap();
        let names: Vec<String> = c.enemy_kinds(&t.world).iter().map(|&k| format!("{k} {}", t.enemy(k).map_or("?", |e| e.param.base.name.as_deref().unwrap_or("?")))).collect();
        println!("server {server}: {c:?}\n  attr {} rank {:?}: {names:?}", c.attribute(), c.enemy_rank());
    }
    // the client's run on 2026-12-06 (server 3) showed Maxwell, Miasma Wyvern and Forest Hsien
    let c = FieldCode::generate(&t.world, [0, 13, 26], 3).unwrap();
    assert_eq!(c.enemy_kinds(&t.world), vec![92, 276, 26]);
    // on server 0 the same keywords open event area 14 (Bursting Passed Over Aqua Field)
    assert_eq!(FieldCode::generate(&t.world, [0, 13, 26], 0).unwrap().event_area, 14);
}

/// Event area 71 (Chatting Snaring Twins) after event 217: its stand-in's enemies (FindEventAreaInfo),
/// as G218's game loaded them; before, the server drew area 71's first entry's and its kinds were
/// none of the game's.
#[test]
fn event_area_71s_stand_in_has_its_own_enemies() {
    use imoq_world::fieldgen::StandIns;
    let Ok(base) = std::env::var("IMOQ_MMO_BASE") else { return };
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let first = FieldCode::of_zone_in(&t.world, -71, 3, false, StandIns::default()).unwrap();
    let alt = FieldCode::of_zone_in(&t.world, -71, 3, false, StandIns { alt71: true, vol: 3 }).unwrap();
    println!("first {:?}, stand-in {:?}", first.enemy_kinds(&t.world), alt.enemy_kinds(&t.world));
    assert_eq!(first.enemy_kinds(&t.world), vec![42, 92, 276], "the kinds the server drew in G218");
    assert_ne!(alt.enemy_kinds(&t.world), first.enemy_kinds(&t.world));
    // the game's report in G218 (the kinds it had loaded there)
    let loaded = [0, 9, 13, 18, 22, 27, 32, 48, 53, 62, 89, 101, 104, 109, 116, 124, 125, 127, 193, 209, 267, 273, 277, 288, 291, 293];
    assert!(alt.enemy_kinds(&t.world).iter().all(|k| loaded.contains(k)), "the stand-in's kinds are the game's");
}

/// IMOQ_MMO_FIELDDUMP=<a dump the client wrote with IMOQ_TEST_FIELDDUMP> (with IMOQ_MMO_BASE):
/// the server's layout of that field, stage by stage, against the game's.
#[test]
fn the_layout_matches_the_games_dump() {
    use imoq_world::layout::{Layout, Story};
    let (Ok(base), Ok(dump)) = (std::env::var("IMOQ_MMO_BASE"), std::env::var("IMOQ_MMO_FIELDDUMP")) else { return };
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let d: serde_json::Value = serde_json::from_str(&std::fs::read_to_string(&dump).unwrap()).unwrap();
    let words: Vec<i32> = d["words"].as_array().unwrap().iter().map(|v| v.as_i64().unwrap() as i32).collect();
    let code = FieldCode::generate(&t.world, [words[0], words[1], words[2]], d["server"].as_i64().unwrap() as i32).unwrap();
    assert_eq!(code.field_seed as u64, d["fieldSeed"].as_u64().unwrap());
    // (an event area's field: its hacked state and all its circles portals, as the dump says)
    let hacked = d["hacked"].as_u64().unwrap_or(0) as u8;
    let story = Story { crisis: d["crisis"].as_i64() == Some(1), hacked, numbered: d["eventArea"].as_i64().unwrap_or(0) != 0 };
    let l = Layout::generate(&code, &t.world, story);
    // the food points the game found on each object, against the tables'
    let objs = &t.world.objects[code.field_type as usize];
    for f in d["food"].as_array().into_iter().flatten() {
        let (ty, idx, n) = (f[0].as_u64().unwrap(), f[1].as_u64().unwrap() as usize, f[2].as_u64().unwrap() as u32);
        let table = match ty {
            0 => &objs.enter,
            1 => &objs.key,
            2 => &objs.sub,
            3 => &objs.base,
            4 => &objs.tree,
            _ => &objs.lake,
        };
        let ours = table.get(if ty == 0 { 0 } else { idx }).map(|o| o.food[0]);
        assert_eq!(ours, Some(n), "food points of object type {ty} row {idx}");
    }
    let mut first_bad = None;
    for (i, m) in d["marks"].as_array().unwrap().iter().enumerate() {
        let (stage, seed, count) = (m["stage"].as_str().unwrap(), m["seed"].as_u64().unwrap() as u32, m["count"].as_u64().unwrap() as u32);
        // (by stage: an event area's field marks no "seeded" or "init", its generator seeded elsewhere)
        let _ = i;
        let ours = l.marks.iter().find(|o| o.0 == stage).copied();
        let ok = ours == Some((stage, seed, count));
        println!("{} {stage:>10}: game {seed:>10} {count:>6}  ours {:?}", if ok { " " } else { "X" }, ours);
        if !ok && first_bad.is_none() {
            first_bad = Some(stage.to_string());
        }
    }
    let start: Vec<f32> = d["start"].as_array().unwrap().iter().map(|v| v.as_f64().unwrap() as f32).collect();
    println!("start: game {start:?} ours {:?}; dungeon: game {:?} ours {:?}", l.start, d["dungeon"], l.dungeon);
    let games: Vec<(Vec<f32>, bool)> = d["circles"].as_array().unwrap().iter().map(|c| (c["pos"].as_array().unwrap().iter().map(|v| v.as_f64().unwrap() as f32).collect(), c["portal"].as_i64() == Some(1))).collect();
    for (i, (p, portal)) in games.iter().enumerate() {
        println!("circle {i}: game {p:?} {portal}  ours {:?}", l.circles.get(i).map(|c| (c.pos, c.portal)));
    }
    let gh: Vec<f32> = d["heights"].as_array().unwrap().iter().map(|v| v.as_f64().unwrap() as f32).collect();
    // the dump's heights run y-major: heights[y * 80 + x]
    let mut worst = (0.0f32, 0, 0);
    for y in 0..80 {
        for x in 0..80 {
            let diff = (gh[y * 80 + x] - l.heights[x * 80 + y]).abs();
            if diff > worst.0 {
                worst = (diff, x, y);
            }
        }
    }
    println!("heights: worst difference {worst:?}");
    let gc = d["check"].as_str().unwrap().as_bytes();
    let check_diff = (0..40 * 40).filter(|&k| (gc[k] != b'0') != (l.check[(k % 40) * 40 + k / 40] != 0)).count();
    println!("occupied chips differing: {check_diff}");
    // the first of our objects on chips the game left free (where the layouts part)
    if let Some(o) = l.objects.iter().find(|o| (o.chip[0]..o.chip[0] + o.w).any(|x| (o.chip[1]..o.chip[1] + o.h).any(|y| x < 40 && y < 40 && gc[y * 40 + x] == b'0'))) {
        let n = l.objects.iter().position(|q| q == o).unwrap();
        println!("first object the game hasn't: #{n} {o:?} (of {})", l.objects.len());
    }
    assert_eq!(first_bad, None, "the first stage that differs");
    assert!(worst.0 < 0.01);
    assert_eq!(check_diff, 0);
    assert_eq!(l.start, [start[0], start[1], start[2]]);
    assert_eq!(l.circles.len(), games.len());
    for (c, (p, portal)) in l.circles.iter().zip(&games) {
        assert_eq!((c.pos[0], c.pos[1], c.portal), (p[0], p[1], *portal));
        assert!((c.pos[2] - p[2]).abs() < 0.01, "{:?} {:?}", c.pos, p);
    }
}

/// IMOQ_MMO_PICK=1: keyword triples of each field type and weather on server 3, to dump.
#[test]
fn pick_fields() {
    let (Ok(base), Ok(_)) = (std::env::var("IMOQ_MMO_BASE"), std::env::var("IMOQ_MMO_PICK")) else { return };
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let ids = |p: u8| t.world.words.iter().filter(|(q, _)| *q == p).flat_map(|(_, w)| w.iter().map(|w| w.id)).collect::<Vec<_>>();
    let (a, b, cc) = (ids(0), ids(1), ids(2));
    let mut seen = std::collections::BTreeMap::new();
    for &x in a.iter().take(12) {
        for &y in b.iter().take(12) {
            for &z in cc.iter().take(12) {
                let Some(c) = FieldCode::generate(&t.world, [x, y, z], 3) else { continue };
                if c.event_area != 0 {
                    continue;
                }
                let key = (c.field_type, imoq_world::layout::weather_of(c.field_type, c.weather), c.ground, c.circle_ofs.min(3));
                seen.entry((c.field_type, imoq_world::layout::weather_of(c.field_type, c.weather))).or_insert((x, y, z, key));
            }
        }
    }
    for (k, v) in seen {
        println!("type {} weather {}: {},{},{} {:?}", k.0, k.1, v.0, v.1, v.2, v.3);
    }
}

/// IMOQ_MMO_OBJECTS=<a field dump> (with IMOQ_MMO_BASE): the server's placed objects of that
/// field as JSON lines (type, row, anm, clump, centre), to set against IMOQ_TEST_HITDUMP.
#[test]
fn print_objects() {
    use imoq_world::layout::{Layout, Story};
    let (Ok(base), Ok(dump)) = (std::env::var("IMOQ_MMO_BASE"), std::env::var("IMOQ_MMO_OBJECTS")) else { return };
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let d: serde_json::Value = serde_json::from_str(&std::fs::read_to_string(&dump).unwrap()).unwrap();
    let w: Vec<i32> = d["words"].as_array().unwrap().iter().map(|v| v.as_i64().unwrap() as i32).collect();
    let code = FieldCode::generate(&t.world, [w[0], w[1], w[2]], d["server"].as_i64().unwrap() as i32).unwrap();
    let l = Layout::generate(&code, &t.world, Story { crisis: d["crisis"].as_i64() == Some(1), hacked: 0, numbered: false });
    let objs = &t.world.objects[code.field_type as usize];
    for p in &l.objects {
        let table = match p.ty {
            0 => &objs.enter,
            1 => &objs.key,
            2 => &objs.sub,
            3 => &objs.base,
            4 => &objs.tree,
            _ => &objs.lake,
        };
        let o = &table[p.idx];
        println!("OBJ {}", serde_json::json!({"type": p.ty, "row": p.idx, "anm": o.anmname, "clump": o.clumpname, "pos": p.pos, "flat": o.flat}));
    }
    println!("TYPE {}", code.field_type);
}

/// IMOQ_MMO_HITDUMP=<a dump the client wrote with IMOQ_TEST_HITDUMP> and IMOQ_MMO_FIELDDUMP=<the
/// same run's field dump> (with IMOQ_MMO_BASE): the server's walls and floors of that field
/// against the game's: every mesh's triangles and the attributes the loader gave them, and every
/// sampled ground, wall-ray and sphere query.
#[test]
fn the_hits_match_the_games_dump() {
    use imoq_world::collide::Terrain;
    use imoq_world::layout::{Layout, Story};
    let (Ok(base), Ok(fd), Ok(hd)) = (std::env::var("IMOQ_MMO_BASE"), std::env::var("IMOQ_MMO_FIELDDUMP"), std::env::var("IMOQ_MMO_HITDUMP")) else { return };
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let d: serde_json::Value = serde_json::from_str(&std::fs::read_to_string(&fd).unwrap()).unwrap();
    let h: serde_json::Value = serde_json::from_str(&std::fs::read_to_string(&hd).unwrap()).unwrap();
    let w: Vec<i32> = d["words"].as_array().unwrap().iter().map(|v| v.as_i64().unwrap() as i32).collect();
    let code = FieldCode::generate(&t.world, [w[0], w[1], w[2]], d["server"].as_i64().unwrap() as i32).unwrap();
    // isHacked from the dump (IMOQ_MMO_HACKED for dumps written before it was recorded)
    let hacked = std::env::var("IMOQ_MMO_HACKED").ok().and_then(|v| v.parse().ok()).or(d["hacked"].as_u64().map(|v| v as u8)).unwrap_or(0);
    let l = Layout::generate(&code, &t.world, Story { crisis: d["crisis"].as_i64() == Some(1), hacked, numbered: false });
    let terrain = Terrain::new(&l, &t.world.objects[code.field_type as usize], hacked);
    let f = |v: &serde_json::Value| v.as_f64().unwrap() as f32;
    // meshes: the game's triangles are one of ours, with the same attributes
    let mut bad_attr = 0;
    for (k, objs) in h["meshes"].as_object().unwrap() {
        let tris: Vec<&serde_json::Value> = objs.as_array().unwrap().iter().flat_map(|o| o.as_array().unwrap()).collect();
        let ours = terrain.models.iter().map(|m| &m.mesh).find(|m| {
            m.polys.len() == tris.len() && m.polys.iter().zip(&tris).all(|(p, t)| (0..9).all(|i| (p.vp[i / 3][i % 3] - f(&t[i])).abs() < 0.01))
        });
        let Some(m) = ours else {
            println!("mesh {k} ({} triangles): not one of the server's (an object the server doesn't place?)", tris.len());
            continue;
        };
        for (p, tr) in m.polys.iter().zip(&tris) {
            let game = tr[9].as_u64().unwrap() as u32;
            if p.attr != game {
                bad_attr += 1;
                if bad_attr <= 5 {
                    println!("{}: attribute {:#x}, the game's {:#x} (normal {:?})", m.name, p.attr, game, p.nv);
                }
            }
        }
    }
    // queries
    let (mut n, mut bad) = (0, [0usize; 4]);
    for s in h["samples"].as_array().unwrap() {
        let v: Vec<f32> = s.as_array().unwrap().iter().map(f).collect();
        n += 1;
        let (x, y, z0) = (v[0], v[1], v[2]);
        let ze = terrain.land([x, y, z0], 0x2000_0002);
        let zp = terrain.land([x, y, z0], 0x2000_0001);
        let wall = terrain.line([x, y, z0 + 100.0], [x + 400.0, y, z0 + 100.0], 0x4000_0002);
        let push = terrain.sphere([x, y, z0 + 100.0], 150.0, 0x4000_0002);
        let mut report = |i: usize, what: String| {
            bad[i] += 1;
            if bad[i] <= 5 {
                println!("at {x},{y} z0 {z0}: {what}");
            }
        };
        if (ze - v[3]).abs() > 0.05 {
            report(0, format!("enemy ground {ze}, the game's {}", v[3]));
        }
        if (zp - v[4]).abs() > 0.05 {
            report(1, format!("player ground {zp}, the game's {}", v[4]));
        }
        match (wall, v[5]) {
            (None, g) if g == -1.0 => {}
            (Some(c), g) if (c.dist - g).abs() < 0.05 => {}
            (ours, g) => report(2, format!("wall ray {:?}, the game's {g}", ours.map(|c| c.dist))),
        }
        match (push, v[8]) {
            (None, g) if g == -1.0 => {}
            (Some(o), g) if g != -1.0 && (o[0] - v[9]).abs() < 0.05 && (o[1] - v[10]).abs() < 0.05 => {}
            (ours, g) => report(3, format!("sphere push {ours:?}, the game's {g} {:?}", (v[9], v[10]))),
        }
    }
    let hit = h["samples"].as_array().unwrap().iter().filter(|s| s[5].as_f64() != Some(-1.0) || s[8].as_f64() != Some(-1.0)).count();
    println!("{n} samples ({hit} touch a wall); mismatches: enemy ground {}, player ground {}, wall {}, sphere {}; attributes {bad_attr}", bad[0], bad[1], bad[2], bad[3]);
    assert_eq!((bad, bad_attr), ([0; 4], 0));
}

/// IMOQ_MMO_PROBE=x,y with IMOQ_MMO_FIELDDUMP (and IMOQ_MMO_BASE): what the server's layout says
/// at one point (heights round it, hidden, objects near).
#[test]
fn probe_point() {
    use imoq_world::layout::{Layout, Story};
    let (Ok(base), Ok(fd), Ok(pt)) = (std::env::var("IMOQ_MMO_BASE"), std::env::var("IMOQ_MMO_FIELDDUMP"), std::env::var("IMOQ_MMO_PROBE")) else { return };
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let d: serde_json::Value = serde_json::from_str(&std::fs::read_to_string(&fd).unwrap()).unwrap();
    let w: Vec<i32> = d["words"].as_array().unwrap().iter().map(|v| v.as_i64().unwrap() as i32).collect();
    let code = FieldCode::generate(&t.world, [w[0], w[1], w[2]], d["server"].as_i64().unwrap() as i32).unwrap();
    let l = Layout::generate(&code, &t.world, Story { crisis: d["crisis"].as_i64() == Some(1), hacked: 2, numbered: false });
    let p: Vec<f32> = pt.split(',').map(|v| v.parse().unwrap()).collect();
    let (qx, qy) = ((p[0] / 600.0) as usize, (p[1] / 600.0) as usize);
    println!("ground {}", l.ground(p[0], p[1]));
    for (dx, dy) in [(0, 0), (1, 0), (0, 1), (1, 1)] {
        println!("height[{},{}] = {} (game {})", qx + dx, qy + dy, l.heights[(qx + dx) * 80 + qy + dy], d["heights"][(qy + dy) * 80 + qx + dx]);
    }
    println!("chip {},{} hidden {} check {}", qx / 2, qy / 2, l.hidden[(qx / 2) * 40 + qy / 2], l.check[(qx / 2) * 40 + qy / 2]);
    for o in l.objects.iter().filter(|o| (o.pos[0] - p[0]).abs() < 3000.0 && (o.pos[1] - p[1]).abs() < 3000.0) {
        println!("object {:?}", o);
    }
}

/// IMOQ_MMO_KINDS=LO-HI: fields (keyword triples, per server) whose kinds are in LO..=HI (at least
/// IMOQ_MMO_KINDS_MIN of the three, default all):
/// a field to record a race's enemies on (race 1 is kinds 0-12).
#[test]
fn find_fields_of_kinds() {
    let (Ok(base), Ok(range)) = (std::env::var("IMOQ_MMO_BASE"), std::env::var("IMOQ_MMO_KINDS")) else { return };
    let (lo, hi) = range.split_once('-').map(|(a, b)| (a.parse::<i32>().unwrap(), b.parse::<i32>().unwrap())).unwrap();
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let ids = |p: u8| t.world.words.iter().filter(|(q, _)| *q == p).flat_map(|(_, w)| w.iter().map(|w| w.id)).collect::<Vec<_>>();
    let (a, b, cc) = (ids(0), ids(1), ids(2));
    for server in 0..t.world.enemy_lists.len() as i32 {
        let mut found = 0;
        'all: for &x in &a {
            for &y in &b {
                for &z in &cc {
                    let Some(c) = FieldCode::generate(&t.world, [x, y, z], server) else { continue };
                    let kinds = c.enemy_kinds(&t.world);
                    if !kinds.is_empty() && kinds.iter().filter(|k| (lo..=hi).contains(*k)).count() >= std::env::var("IMOQ_MMO_KINDS_MIN").ok().and_then(|n| n.parse().ok()).unwrap_or(3) {
                        println!("server {server}: {x}-{y}-{z} type {} kinds {kinds:?} event {}", c.field_type, c.event_area);
                        found += 1;
                        if found == 6 {
                            break 'all;
                        }
                    }
                }
            }
        }
    }
}

/// IMOQ_MMO_COVER=N (with IMOQ_MMO_BASE): a few keyword fields, any server, that together hold N
/// kinds of every race (greedy), for recording each race's think records (milestone 4f).
#[test]
fn fields_covering_every_race() {
    let (Ok(base), Ok(n)) = (std::env::var("IMOQ_MMO_BASE"), std::env::var("IMOQ_MMO_COVER")) else { return };
    let need: usize = n.parse().unwrap();
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let ids = |p: u8| t.world.words.iter().filter(|(q, _)| *q == p).flat_map(|(_, w)| w.iter().map(|w| w.id)).collect::<Vec<_>>();
    let (a, b, cc) = (ids(0), ids(1), ids(2));
    let mut fields: Vec<(i32, [i32; 3], Vec<i32>)> = Vec::new();
    let mut seen = std::collections::HashSet::new();
    for server in 0..t.world.enemy_lists.len() as i32 {
        for &x in &a {
            for &y in &b {
                for &z in &cc {
                    let Some(c) = FieldCode::generate(&t.world, [x, y, z], server) else { continue };
                    let mut kinds = c.enemy_kinds(&t.world);
                    kinds.sort();
                    kinds.dedup();
                    if kinds.is_empty() || c.event_area != 0 || !seen.insert((server, kinds.clone())) {
                        continue;
                    }
                    fields.push((server, [x, y, z], kinds));
                }
            }
        }
    }
    let races = 22;
    let mut have: Vec<std::collections::HashSet<i32>> = vec![Default::default(); races];
    loop {
        let gain = |k: &Vec<i32>, have: &Vec<std::collections::HashSet<i32>>| {
            let mut add: Vec<std::collections::HashSet<i32>> = vec![Default::default(); races];
            for &kind in k {
                let r = t.enemy_race(kind).0 as usize;
                if r < races && have[r].len() + add[r].len() < need && !have[r].contains(&kind) {
                    add[r].insert(kind);
                }
            }
            add.iter().map(|s| s.len()).sum::<usize>()
        };
        let Some(best) = fields.iter().max_by_key(|f| (gain(&f.2, &have), f.0 == 3)) else { break };
        if gain(&best.2, &have) == 0 {
            break;
        }
        let names: Vec<String> = best.2.iter().map(|&k| format!("{k} {} (race {})", t.enemy(k).and_then(|e| e.param.base.name.clone()).unwrap_or_default(), t.enemy_race(k).0)).collect();
        println!("server {}: {}_{}_{}_{}  {}", best.0, best.1[0], best.1[1], best.1[2], best.0, names.join(", "));
        for &kind in &best.2 {
            let r = t.enemy_race(kind).0 as usize;
            if r < races && have[r].len() < need {
                have[r].insert(kind);
            }
        }
    }
    let short: Vec<usize> = (0..races).filter(|&r| have[r].len() < need).collect();
    println!("races short of {need}: {short:?}");
}

/// Gap 3 (S61, G22): an event dungeon's statue gives its room's item (`SetIDOL`: the Gott Statue's
/// Spiral Edge in event area 35), and its boxes their edit gimmicks' (area 31's remedies).
#[test]
fn event_statues_and_boxes_hold_their_own_items() {
    let Ok(base) = std::env::var("IMOQ_MMO_BASE") else { return };
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let own = |ev: i32, kind: imoq_world::dungeon::GimKind| -> Vec<String> {
        let e = imoq_world::dungeon::edit_dungeon(ev, 0).unwrap();
        let d = imoq_world::dungeon::Dungeon::event(&t.world, e, 0, 1, 2);
        d.gims.iter().filter(|g| g.kind == kind && g.item != 0).map(|g| t.item_by_edit_code(g.item).map_or("?".into(), |(c, n)| format!("{c:#x} {n}"))).collect()
    };
    let statue = own(35, imoq_world::dungeon::GimKind::Statue);
    assert_eq!(statue.len(), 1, "{statue:?}");
    assert!(statue[0].starts_with("0x3c "), "{statue:?}");
    let boxes = own(31, imoq_world::dungeon::GimKind::Box);
    assert_eq!(boxes.len(), 4, "{boxes:?}");
    assert!(boxes.iter().all(|b| b.contains("Remedy")), "{boxes:?}");
}

/// The statues' items the event scripts want (`wanted_items`), and who is on such a quest: S61's
/// Spiral Edge once Natsume's quest has begun and until it's done; the plain ones nobody's.
#[test]
fn quests_want_their_statues_items() {
    let Ok(base) = std::env::var("IMOQ_MMO_BASE") else { return };
    let t = Tables::load(base.as_ref(), &[]).unwrap();
    let (events, _) = imoq_data::events::Events::load(&[std::path::PathBuf::from(&base)]).unwrap();
    let wanted = imoq_world::story::wanted_items(&events);
    let mut got = std::collections::BTreeMap::new();
    for ev in 0..200 {
        for i in 0..6 {
            let Some(e) = imoq_world::dungeon::edit_dungeon(ev, i) else { continue };
            for g in imoq_world::dungeon::Dungeon::event(&t.world, e, i, 1, 2).gims.iter().filter(|g| g.kind == imoq_world::dungeon::GimKind::Statue) {
                if let Some((code, _)) = t.item_by_edit_code(g.item) {
                    if let Some(of) = wanted.get(&code) {
                        got.insert(ev, of.clone());
                    }
                }
            }
        }
    }
    let list: Vec<(i32, Vec<i32>)> = got.into_iter().collect();
    assert_eq!(list, [(32, vec![58]), (35, vec![61]), (60, vec![157]), (63, vec![160]), (88, vec![260]), (89, vec![261]), (114, vec![355])]);
}
