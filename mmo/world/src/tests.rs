// A zone with made-up tables (no game data in the repository).
use super::*;
use imoq_data::{Attribute, BattleAbility, Enemy as EnemyRow, Equipment, MonsterParam, MonsterSkills, Skill, Think};

fn skill(name: &str, ty: i32, trigger: f32) -> Skill {
    Skill { name: Some(name.into()), atk: 20, hit: 100, ty, trigger_range: trigger, target_range: 45.0, dmg_rate: 100, level: 1, ..Default::default() }
}

fn tables() -> Arc<Tables> {
    let mut t = Tables::default();
    t.skills = vec![skill("NOTHING", 0, 0.0), skill("ATTACK", 1, 500.0)];
    let mut param = MonsterParam { max_hp: 60, max_pp: 50, p_def_pp: 10, m_def_pp: 10, ..Default::default() };
    param.base.name = Some("Goblin".into());
    param.base.ty = 0x20;
    param.base.level = 3;
    param.base.width = 60.0;
    param.elm.battle_ability = BattleAbility { p_atk: 40, p_def: 10, p_hit: 200, p_eva: 0, m_atk: 0, m_def: 10, m_hit: 100, m_eva: 0 };
    let think = Think {
        area: 10000.0,
        territory: 6000.0,
        view_range: 3000.0,
        atk_range_a: 0.0,
        atk_range_b: 200.0,
        atk_range_c: 300.0,
        attack_delay: 30,
        max_spd: 20.0,
        anm_spd: 1.0,
        target_type: 0,
    };
    let none = Skill { ty: -1, ..Default::default() };
    let skills = MonsterSkills { atc0: skill("hit", 1, 400.0), atc1: none.clone(), mag0: 0, mag1: 0, ski0: none.clone(), ski1: none };
    t.enemies = vec![EnemyRow { param, entry: Default::default(), think, skill: skills }];
    t.equipment.head = vec![Equipment::default()];
    t.equipment.body = vec![Equipment::default()];
    t.equipment.arm = vec![Equipment::default()];
    t.equipment.leg = vec![Equipment::default()];
    t.equipment.weapons[0] = vec![Equipment::default()];
    Arc::new(t)
}

fn player(t: &Tables, pos: [f32; 3]) -> Player {
    let elm = Element {
        battle_ability: BattleAbility { p_atk: 60, p_def: 20, p_hit: 200, p_eva: 0, m_atk: 20, m_def: 20, m_hit: 100, m_eva: 0 },
        attribute: Attribute::default(),
        ..Default::default()
    };
    Player::new(t, 7, pos, 5, 500, 50, elm, Gear::default())
}

#[test]
fn an_enemy_sees_chases_and_hits() {
    let t = tables();
    let mut z = Zone::new(t.clone(), 1);
    z.add_player(player(&t, [1500.0, 0.0, 0.0]));
    let e = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    assert!(matches!(z.take_events()[0], Event::Spawned { kind: 0, .. }));
    let mut hits = 0;
    let mut closest = f32::MAX;
    for _ in 0..(20 * FRAMES_PER_SECOND) {
        z.step();
        let en = z.enemies.iter().find(|x| x.id == e).unwrap();
        closest = closest.min(dist2d(en.pos, z.players[0].pos));
        hits += z.take_events().iter().filter(|ev| matches!(ev, Event::Hit { by: Who::Enemy(_), dmg, .. } if *dmg > 0)).count();
    }
    assert!(closest < 300.0, "it came to the player: {closest}");
    assert!(hits > 0, "it landed a hit");
    assert!(z.players[0].hp < 500);
}

#[test]
fn a_player_kills_an_enemy() {
    let t = tables();
    let mut z = Zone::new(t.clone(), 2);
    z.add_player(player(&t, [100.0, 0.0, 0.0]));
    let e = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    z.take_events();
    let mut died = false;
    for _ in 0..40 {
        z.player_hit(7, e, 1);
        died |= z.take_events().iter().any(|ev| matches!(ev, Event::Died { enemy, .. } if *enemy == e));
        if died {
            break;
        }
    }
    assert!(died);
    for _ in 0..(6 * FRAMES_PER_SECOND) {
        z.step();
    }
    assert!(z.enemies.is_empty(), "the dead are gone after their death plays");
}

#[test]
fn hits_out_of_reach_are_refused() {
    let t = tables();
    let mut z = Zone::new(t.clone(), 3);
    z.add_player(player(&t, [5000.0, 0.0, 0.0]));
    let e = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    z.take_events();
    z.player_hit(7, e, 1);
    assert_eq!(z.take_events(), vec![Event::Refused { player: 7, why: "out of reach" }]);
    z.player_hit(7, e, 999);
    assert_eq!(z.take_events(), vec![Event::Refused { player: 7, why: "no such skill" }]);
}

#[test]
fn a_hit_on_a_runner_is_measured_where_it_just_was() {
    // a goblin that runs reaches the player's screen late: their hit lands where it was up to
    // half a second ago, not where the server has it now; older places and ones it never was don't count
    let t = tables();
    let struck = |frames: usize, at: [f32; 3]| {
        let mut z = Zone::new(t.clone(), 3);
        z.add_player(player(&t, at));
        let e = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
        z.step(); // (its trail holds where it came in)
        z.enemies[0].pos = [3000.0, 0.0, 0.0];
        z.enemies[0].home = [3000.0, 0.0, 0.0];
        for _ in 1..frames {
            z.step();
        }
        assert!(z.dist(z.players[0].pos, z.enemies[0].pos) > 1000.0, "the player isn't beside it now");
        z.take_events();
        z.player_hit(7, e, 1);
        !z.take_events().iter().any(|ev| matches!(ev, Event::Refused { .. }))
    };
    assert!(struck(1, [0.0, 0.0, 0.0]));
    assert!(struck(TRAIL_FRAMES, [0.0, 0.0, 0.0]), "half a second ago");
    assert!(!struck(TRAIL_FRAMES + 1, [0.0, 0.0, 0.0]), "longer ago");
    assert!(!struck(1, [1500.0, 0.0, 0.0]), "where it never was");
}

#[test]
fn across_the_seam_is_near() {
    // a field 48000 wide that wraps: the player's game reports them at -100, beside an enemy at
    // 47800 the short way round (100 off); it sees them and their hit is taken
    let t = tables();
    let mut z = Zone::new(t.clone(), 3);
    z.wrap = [48000.0, 48000.0];
    z.add_player(player(&t, [-100.0, 0.0, 0.0]));
    let e = z.spawn(0, [47800.0, 0.0, 0.0], 0.0).unwrap();
    z.take_events();
    assert!((z.dist(z.players[0].pos, z.enemies[0].pos) - 100.0).abs() < 0.01);
    for _ in 0..FRAMES_PER_SECOND {
        z.step();
    }
    assert_eq!(z.enemies[0].target(), Some(7), "it sees them across the seam");
    z.player_hit(7, e, 1);
    assert!(!z.take_events().iter().any(|ev| matches!(ev, Event::Refused { .. })));
}

#[test]
fn an_enemy_goes_home_past_its_area() {
    let t = tables();
    let mut z = Zone::new(t.clone(), 4);
    let e = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    z.enemies[0].pos = [12000.0, 0.0, 0.0];
    for _ in 0..(30 * FRAMES_PER_SECOND) {
        z.step();
    }
    let en = z.enemies.iter().find(|x| x.id == e).unwrap();
    // (it heads home until back inside its area, then, with no one about, may stop: the game's)
    assert!(dist2d(en.pos, en.home) <= 10000.0, "back within its area: {:?}", en.pos);
}

#[test]
fn a_ranged_enemy_casts_from_afar_and_never_swings_out_of_reach() {
    // a caster: keeps 400-800 away (atkRangeA/B), its attack reaches 200, its spell 1500
    let mut t = (*tables()).clone();
    let mut spell = skill("Fire", 0x142, 1500.0); // (an attack spell: 0x10000 would be one on its own side)
    spell.target_range = 45.0;
    t.skills.push(spell); // skill 2
    let e = &mut t.enemies[0];
    e.think.atk_range_a = 400.0;
    e.think.atk_range_b = 800.0;
    e.think.atk_range_c = 1500.0;
    e.skill.atc0.trigger_range = 200.0;
    e.skill.mag0 = 2;
    e.param.max_sp = 200; // (spells cost SP: the game's)
    let t = Arc::new(t);
    let mut z = Zone::new(t.clone(), 9);
    z.add_player(player(&t, [1200.0, 0.0, 0.0]));
    z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    let (mut landed, mut swings) = (0, 0);
    for _ in 0..(30 * FRAMES_PER_SECOND) {
        z.step();
        let en = &z.enemies[0];
        if en.act == 6 && en.act_cnt == 1 {
            swings += 1;
            assert!(en.target_dist <= 1500.0, "it only starts what reaches");
        }
        landed += z.take_events().iter().filter(|ev| matches!(ev, Event::Hit { by: Who::Enemy(_), dmg, .. } if *dmg != -1)).count();
    }
    assert!(swings > 0 && landed > 0, "it cast and hit from range: {swings} {landed}");
}

/// A made-up field: flat at 0, with these hit meshes at the origin (raw attribute 0xE00FEF: in
/// everyone's way).
fn terrain_with(tris: Vec<[[f32; 3]; 3]>) -> Arc<crate::collide::Terrain> {
    use crate::collide::{Mesh, Model, Terrain};
    use crate::layout::{CHIPS, QUADS};
    let mesh = imoq_data::world::HitMesh { name: "HIT_test".into(), tris: tris.into_iter().map(|v| (v, 0xE0_0FEF)).collect() };
    let models = vec![Model { mesh: Arc::new(Mesh::new(&mesh)), pos: [0.0; 3] }];
    Arc::new(Terrain::from_models(vec![0.0; QUADS * QUADS], vec![0; CHIPS * CHIPS], models))
}

#[test]
fn a_wall_stops_a_chase() {
    // a wall across x = 1000 facing back toward the enemy (-x), 1000 high; the player beyond it
    let wall = vec![
        [[1000.0, -2000.0, 0.0], [1000.0, -2000.0, 1000.0], [1000.0, 2000.0, 0.0]],
        [[1000.0, 2000.0, 0.0], [1000.0, -2000.0, 1000.0], [1000.0, 2000.0, 1000.0]],
    ];
    let t = tables();
    let mut z = Zone::new(t.clone(), 1);
    z.terrain = Some(terrain_with(wall.clone()));
    assert_eq!(z.terrain.as_ref().unwrap().models[0].mesh.polys[0].attr & 0xF000_0000, crate::collide::WALL);
    z.add_player(player(&t, [2500.0, 0.0, 0.0]));
    let e = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    let mut furthest = f32::MIN;
    for _ in 0..(10 * FRAMES_PER_SECOND) {
        z.step();
        z.take_events();
        let en = z.enemies.iter().find(|x| x.id == e).unwrap();
        furthest = furthest.max(en.pos[0]);
    }
    assert!(furthest < 1000.0, "it stayed on its side: {furthest}");
    assert!(furthest > 700.0, "it came up to the wall: {furthest}");
    // without the wall it reaches the player
    let mut z = Zone::new(t.clone(), 1);
    z.add_player(player(&t, [2500.0, 0.0, 0.0]));
    let e = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    for _ in 0..(10 * FRAMES_PER_SECOND) {
        z.step();
    }
    assert!(z.enemies.iter().find(|x| x.id == e).unwrap().pos[0] > 1500.0);
}

#[test]
fn an_enemy_stands_on_a_floor() {
    // a platform 300 up from -2000 to 2000; the ground beside it is 0
    let floor = vec![
        [[-2000.0, -2000.0, 300.0], [2000.0, -2000.0, 300.0], [-2000.0, 2000.0, 300.0]],
        [[2000.0, -2000.0, 300.0], [2000.0, 2000.0, 300.0], [-2000.0, 2000.0, 300.0]],
    ];
    let t = tables();
    let mut z = Zone::new(t.clone(), 5);
    z.terrain = Some(terrain_with(floor));
    assert_eq!(z.terrain.as_ref().unwrap().models[0].mesh.polys[0].attr & 0xF000_0000, crate::collide::FLOOR);
    z.add_player(player(&t, [800.0, 0.0, 300.0]));
    let e = z.spawn(0, [0.0, 0.0, 300.0], 0.0).unwrap();
    for _ in 0..(3 * FRAMES_PER_SECOND) {
        z.step();
        z.take_events();
        let en = z.enemies.iter().find(|x| x.id == e).unwrap();
        assert!((en.pos[2] - 300.0).abs() < 0.01, "on the platform: {:?}", en.pos);
    }
    assert!(z.enemies[0].pos[0] > 100.0, "it moved: {:?}", z.enemies[0].pos);
}

/// The tables with condition skills at their ids: poison (156) and charm (159).
fn tables_with_conditions() -> Arc<Tables> {
    let mut t = (*tables()).clone();
    t.skills.resize(160, Skill::default());
    t.skills[156] = Skill { ty: 0x20000, trigger_range: 600.0, ..skill("Poison", 0x20000, 600.0) };
    t.skills[159] = Skill { ty: 0x20000, trigger_range: 600.0, ..skill("Charm", 0x20000, 600.0) };
    Arc::new(t)
}

#[test]
fn a_charmed_enemy_fights_its_own_side() {
    let t = tables_with_conditions();
    let mut z = Zone::new(t.clone(), 3);
    z.add_player(player(&t, [400.0, 0.0, 0.0]));
    let a = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    let b = z.spawn(0, [0.0, 250.0, 0.0], 0.0).unwrap();
    assert_eq!(z.player_condition(7, a, 159), Some(cond::Took::Ailment));
    assert_eq!(z.player_condition(7, a, 159), Some(cond::Took::Held), "a second charm fails");
    assert!(z.enemies[0].cond_bits() & (1 << 11) != 0, "the snapshots show the charm");
    let (mut on_b, mut on_self) = (0, 0);
    for _ in 0..(16 * FRAMES_PER_SECOND) {
        z.step();
        for ev in z.take_events() {
            if let Event::Hit { by: Who::Enemy(x), to: Who::Enemy(y), .. } = ev {
                on_b += usize::from(x == a && y == b);
                on_self += usize::from(x == a && y == a);
            }
        }
    }
    assert!(on_b > 0, "it swung at its own side");
    // (with its side gone and still charmed, the game's turns on itself)
    assert!(z.enemies.iter().all(|x| x.id != b) && on_self > 0);
}

#[test]
fn poison_wears_an_enemy_down() {
    let t = tables_with_conditions();
    let mut z = Zone::new(t.clone(), 4);
    z.add_player(player(&t, [5000.0, 0.0, 0.0]));
    let a = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    z.players[0].pos = [300.0, 0.0, 0.0];
    assert_eq!(z.player_condition(7, a, 156), Some(cond::Took::Ailment));
    z.players[0].pos = [5000.0, 0.0, 0.0];
    for _ in 0..(20 * FRAMES_PER_SECOND) {
        z.step();
    }
    let en = z.enemies.iter().find(|x| x.id == a).unwrap();
    // 60 HP: 1 every 90 frames (at least 1)
    assert_eq!(en.hp, 60 - 6, "six ticks in twenty seconds");
}

#[test]
fn on_a_dungeon_floor_an_enemy_sees_only_its_own_room() {
    use crate::dungeon::{CELLS, CELL_UNITS, NO_ROOM};
    let t = tables();
    // two rooms side by side: cells x < 42 room 0, x >= 42 room 1 (the boundary at 31500)
    let mut cells = vec![NO_ROOM; (CELLS * CELLS) as usize];
    for x in 36..48 {
        for y in 36..44 {
            cells[(x * CELLS + y) as usize] = if x < 42 { 0 } else { 1 };
        }
    }
    let edge = 42.0 * CELL_UNITS;
    let at = [edge - 400.0, 30000.0, 0.0];
    let run = |player_x: f32| {
        let mut z = Zone::new(t.clone(), 3);
        z.rooms = Some(Arc::new(cells.clone()));
        z.add_player(player(&t, [player_x, 30000.0, 0.0]));
        z.spawn(0, at, 0.0).unwrap();
        z.take_events();
        let mut hits = 0;
        for _ in 0..(10 * FRAMES_PER_SECOND) {
            z.step();
            hits += z.take_events().iter().filter(|ev| matches!(ev, Event::Hit { by: Who::Enemy(_), .. })).count();
        }
        hits
    };
    assert_eq!(run(edge + 400.0), 0, "a player in the next room, 800 away, is out of its sight");
    assert!(run(edge - 1200.0) > 0, "a player in its room, as far, is fought");
}

/// IMOQ_MMO_BASE: the generated event areas' fields (milestone 7e2), the tutorial's among them.
#[test]
fn generated_event_areas_have_fields() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let w = imoq_data::world::WorldTables::load(&[std::path::PathBuf::from(base)]).unwrap();
    let t = crate::fieldgen::FieldCode::of_event_area(&w, 14).expect("the tutorial's field (Delta Bursting Passed Over Aqua Field)");
    assert_eq!(t.event_area, 14);
    assert_eq!(crate::fieldgen::FieldCode::of_zone(&w, -14, 0, false).map(|c| c.words), Some(t.words));
    assert!(crate::fieldgen::FieldCode::of_event_area(&w, 5).is_none(), "a hand-made map");
    let n = w.event_areas.iter().filter(|e| crate::fieldgen::FieldCode::of_event_area(&w, e.code).is_some()).count();
    let made = w.event_areas.iter().filter(|e| e.model != 0).count();
    eprintln!("{n} generated event fields, {made} hand-made, of {}", w.event_areas.len());
    assert!(n > 50);
}

/// IMOQ_MMO_BASE: event dungeons from their edit data (milestone 7e2c): the tutorial's laid out
/// as `MakeRealMap` and `MakeFloor` have it, and every one's rooms with models and walls.
#[test]
fn event_dungeons_lay_out() {
    use crate::dungeon::{edit_dungeon, Dungeon, GimKind};
    use crate::fieldgen::FieldCode;
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let w = imoq_data::world::WorldTables::load(&[std::path::PathBuf::from(base)]).unwrap();
    let code = FieldCode::of_zone(&w, -14, 0, true).unwrap();
    let d = Dungeon::of_field(&w, &code, 0, 1, false).expect("the tutorial's dungeon");
    let e = edit_dungeon(14, 0).unwrap();
    assert_eq!(d.floors.len(), 2);
    for (f, fl) in d.floors.iter().enumerate() {
        assert_eq!(fl.rooms.iter().flatten().count(), 5, "floor {f}");
        assert!(fl.rooms.iter().flatten().all(|r| !r.model.is_empty()), "floor {f}: {:?}", fl.rooms);
        assert!(fl.start[0].is_some(), "floor {f}: the way in");
        // each edit room's corner cell is its own
        for r in e.rooms.iter().filter(|r| r.floor == f as i32) {
            assert_eq!(fl.cell(r.x, r.y).map(|c| c.here), Some(r.index as u16));
        }
        let terrain = d.floor_terrain(&w, f);
        assert!(!terrain.models.is_empty(), "floor {f}: walls");
    }
    assert_eq!(d.floors[0].down, Some(4), "room 4 of floor 0 has the way down (dirc 34)");
    assert_eq!(d.statue, Some((1, 4)), "the statue's room (type 14)");
    // only the edit data's circles (the trap room's two): no marker circle in a room with edit
    // gimmicks or an event point (`CheckEntryCircle`), and every tutorial room has one
    let circles: Vec<_> = d.gims.iter().filter(|g| g.kind == GimKind::Circle).map(|g| (g.floor, g.room)).collect();
    assert_eq!(circles, [(1, 3), (1, 2)]);
    // the edit boxes, at 250 up
    let boxes: Vec<_> = d.gims.iter().filter(|g| g.kind == GimKind::Box && g.pos[2] == 250.0).collect();
    assert_eq!(boxes.len(), e.gims.iter().filter(|g| g.ty == 0).count());
    eprintln!("tutorial dungeon: type {}, gims {:?}", d.ty, d.gims.iter().map(|g| (g.kind, g.floor, g.room)).collect::<Vec<_>>());
    // every event dungeon: each modelled room's model is in the archives
    let mut missing = Vec::new();
    for e in crate::edit_dungeons::EDIT_DUNGEONS.iter() {
        let Some(code) = FieldCode::of_zone(&w, -e.ev, 0, true) else {
            missing.push(format!("event area {}: no keywords", e.ev));
            continue;
        };
        let Some(d) = Dungeon::of_field(&w, &code, e.index as usize, 1, false) else {
            missing.push(format!("event area {} dungeon {}: no layout", e.ev, e.index));
            continue;
        };
        for (f, fl) in d.floors.iter().enumerate() {
            for (i, r) in fl.rooms.iter().enumerate() {
                let Some(r) = r else { continue };
                let has = w.dungeon_rooms.get(d.ty as usize).is_some_and(|a| a.contains_key(&r.model)) || w.event_rooms.contains_key(&r.model);
                if !r.model.is_empty() && !has {
                    missing.push(format!("event area {} dungeon {} floor {f} room {i}: {} (type {})", e.ev, e.index, r.model, d.ty));
                }
            }
        }
    }
    eprintln!("{} missing:\n{}", missing.len(), missing.join("\n"));
    assert!(missing.len() <= 4, "{missing:?}");
}

/// IMOQ_MMO_BASE: the hand-made maps' walls (milestone 7e2b): each listed model's hit mesh is in
/// its archive.
#[test]
fn hand_made_maps_have_walls() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let w = imoq_data::world::WorldTables::load(&[std::path::PathBuf::from(base)]).unwrap();
    for (code, block) in [(13, 0), (15, 0), (15, 1), (16, 0), (16, 1), (43, 0), (66, 0), (67, 0), (91, 0)] {
        let (t, without) = crate::handmade::terrain(&w, code, block).unwrap();
        let tris: usize = t.models.iter().map(|m| m.mesh.polys.len()).sum();
        eprintln!("event area {code} block {block}: {} meshes ({tris} triangles), {without} models without one", t.models.len());
        assert!(!t.models.is_empty(), "event area {code} block {block}");
    }
    assert!(crate::handmade::terrain(&w, 14, 0).is_none(), "a generated field");
}

/// IMOQ_MMO_BASE: Skeith (boss 0, milestone 7f) fights one player: it acts through its
/// patterns and hits them; their hits can't take it below half HP until its protection breaks
/// and a Data Drain turns it to its Epitaph, after which it dies and goes.
#[test]
fn skeith_fights_is_drained_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    assert!(t.boss_skills.len() >= 3, "BossSkilltbl");
    let mut z = Zone::new(t.clone(), 5);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    let mut p = Player::new(&t, 7, [0.0, 600.0, 0.0], 50, 30000, 50, elm, Gear::default());
    p.max_hp = 30000;
    p.hp = 30000;
    z.add_player(p);
    assert!(z.spawn_boss(0, [0.0, 600.0, 0.0], 0.0, [0.0; 3]));
    let max_hp = z.boss.as_ref().unwrap().max_hp;
    let mut acts = std::collections::BTreeSet::new();
    let (mut boss_hits, mut drained, mut gone_at) = (0, None, None);
    for f in 0..20000 {
        // stand by it, kept alive
        let bpos = z.boss.as_ref().unwrap().pos;
        z.players[0].pos = [bpos[0], bpos[1] + 150.0, 0.0];
        z.players[0].hp = z.players[0].max_hp;
        if f % 20 == 0 {
            z.player_hit_boss(7, 1);
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() && b.pp_count > 0 && z.drain_boss(7) {
            drained = Some(f);
        }
        z.step();
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                if let Event::Refused { why, .. } = &e { eprintln!("{f}: refused {why}"); }
                if let Event::Hit { by: Who::Player(_), dmg, .. } = &e { let b = z.boss.as_ref().unwrap(); eprintln!("{f}: hit {dmg} hp {} pp {}/{} count {}", b.hp, b.pp, b.max_pp, b.pp_count); }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                }
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(7), dmg, .. } if dmg > 0 => boss_hits += 1,
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() {
            assert!(b.hp >= max_hp / 2, "below half before the drain at frame {f}: {}", b.hp);
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Skeith: acts {acts:?}, {boss_hits} hits landed, drained at {drained:?}, gone at {gone_at:?}");
    assert!(acts.contains(&18) && acts.contains(&3) && (acts.contains(&4) || acts.contains(&13)), "chase, cross and a wave: {acts:?}");
    assert!(boss_hits > 0);
    let d = drained.expect("its protection broke and the drain took");
    assert!(acts.contains(&12), "Epitaph");
    let g = gone_at.expect("it died and went");
    assert!(g > d);
    assert!(z.boss.as_ref().unwrap().down());
}

/// IMOQ_MMO_BASE: Innis (boss 1, boss02.cpp) runs its own list of moves: its spin attack, its
/// summoned monsters and magic square (the copies told the element and the monster), its
/// spells, its drain once its protection breaks, its Epitaph and its death.
#[test]
fn innis_fights_is_drained_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    assert!(t.boss_skills.len() >= 9, "BossSkilltbl to 8");
    let mut z = Zone::new(t.clone(), 9);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    let mut p = Player::new(&t, 7, [0.0, 0.0, 0.0], 50, 30000, 50, elm, Gear::default());
    p.max_hp = 30000;
    p.hp = 30000;
    z.add_player(p);
    assert!(z.spawn_boss(1, [0.0, 0.0, 0.0], 0.0, [0.0; 3]));
    assert_eq!(z.boss.as_ref().unwrap().pos, [0.0, 1500.0, 20.0], "1500 ahead, 20 up");
    let max_hp = z.boss.as_ref().unwrap().max_hp;
    let mut acts = std::collections::BTreeSet::new();
    let mut hints = std::collections::BTreeSet::new();
    let mut skills = std::collections::BTreeSet::new();
    let (mut boss_hits, mut drains, mut drained, mut gone_at) = (0, 0, None, None);
    for f in 0..100000 {
        // kept alive; up to it while it can be hit, else where they stand
        z.players[0].hp = z.players[0].max_hp;
        let b = z.boss.as_ref().unwrap();
        if b.targetable() && !b.lock {
            // (walking, 40 a tick: its retreats outrun them)
            let (bpos, me) = (b.pos, z.players[0].pos);
            let (dx, dy) = (bpos[0] - me[0], bpos[1] - 150.0 - me[1]);
            let d = (dx * dx + dy * dy).sqrt();
            let k = if d > 40.0 { 40.0 / d } else { 1.0 };
            z.players[0].pos = [me[0] + dx * k, me[1] + dy * k, 0.0];
            if f % 120 == 0 {
                z.player_hit_boss(7, 1);
            }
        }
        let b = z.boss.as_ref().unwrap();
        // (once it has summoned: its list's later parts, which its gauge brings)
        if drained.is_none() && acts.contains(&5) && b.pp_count > 0 && z.drain_boss(7) {
            drained = Some(f);
        }
        z.step();
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossHint { kind, a } => eprintln!("{f}: hint {kind} {a}"),
                    Event::BossSkill { id, .. } => eprintln!("{f}: spell {id}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                }
                Event::BossHint { kind, .. } => {
                    hints.insert(kind);
                }
                Event::BossSkill { id, .. } => {
                    skills.insert(id);
                }
                Event::BossDrain { stream, .. } => {
                    assert_eq!(stream, 42);
                    drains += 1;
                }
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(7), dmg, .. } if dmg > 0 => boss_hits += 1,
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() {
            assert!(b.hp >= max_hp / 2, "below half before the drain at frame {f}: {}", b.hp);
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Innis: acts {acts:?}, hints {hints:?}, spells {skills:?}, {boss_hits} hits landed, {drains} drains of the player, drained at {drained:?}, gone at {gone_at:?}");
    assert!(acts.contains(&3) && acts.contains(&4) && acts.contains(&5), "spin attack, magic, summoning: {acts:?}");
    use crate::boss::hint;
    for k in [hint::TARGET, hint::ELEMENT, hint::MONSTER, hint::SKILL, hint::SHOWN] {
        assert!(hints.contains(&k), "hint {k}: {hints:?}");
    }
    assert!(skills.iter().all(|s| (156..=174).contains(s)) && !skills.is_empty(), "its spells: {skills:?}");
    assert!(boss_hits > 0);
    let d = drained.expect("its protection broke and the drain took");
    assert!(acts.contains(&12), "Epitaph");
    let g = gone_at.expect("it died and went");
    assert!(g > d);
}

/// IMOQ_MMO_BASE: Magus (boss 2, boss03.cpp): its leaves drop and count down; a player breaks
/// some, the rest set off its blast (it rises, they burst, it comes down); its laser once its
/// gauge is half full; its drain, its Epitaph's table and its death.
#[test]
fn magus_drops_its_leaves_is_drained_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    assert!(t.boss_skills.len() >= 13 && t.bosses.len() >= 12, "BossSkilltbl to 12, the leaves' table");
    let mut z = Zone::new(t.clone(), 11);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    let mut p = Player::new(&t, 7, [0.0, 0.0, 0.0], 50, 30000, 50, elm, Gear::default());
    p.max_hp = 30000;
    p.hp = 30000;
    z.add_player(p);
    assert!(z.spawn_boss(2, [0.0, 0.0, 0.0], 0.0, [0.0; 3]));
    let max_hp = z.boss.as_ref().unwrap().max_hp;
    let mut acts = std::collections::BTreeSet::new();
    let mut leaf_orders = std::collections::BTreeSet::new();
    let (mut boss_hits, mut leaf_hits, mut drained, mut gone_at) = (0, 0, None, None);
    for f in 0..100000 {
        z.players[0].hp = z.players[0].max_hp;
        // every third leaf broken while it can be; Magus hit every 60 ticks
        let b = z.boss.as_ref().unwrap();
        let leaf = (0..crate::boss::LEAVES).find(|&n| n % 3 == 0 && b.leaf(n).is_some());
        let goal = match leaf {
            Some(n) => b.leaf(n).unwrap().0,
            None => b.pos,
        };
        let me = z.players[0].pos;
        let (dx, dy) = (goal[0] - me[0], goal[1] - 150.0 - me[1]);
        let d = (dx * dx + dy * dy).sqrt();
        let k = if d > 40.0 { 40.0 / d } else { 1.0 };
        z.players[0].pos = [me[0] + dx * k, me[1] + dy * k, 0.0];
        if f % 60 == 0 {
            match leaf {
                Some(n) => z.player_hit_leaf(7, n, 1),
                None if b.targetable() && !b.lock => z.player_hit_boss(7, 1),
                None => {}
            }
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() && acts.contains(&25) && b.pp_count > 0 && z.drain_boss(7) {
            drained = Some(f);
        }
        z.step();
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossLeaf { n, what } => eprintln!("{f}: leaf {n} {what}"),
                    Event::BossSkill { id, .. } => eprintln!("{f}: spell {id}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                }
                Event::BossLeaf { what, .. } => {
                    leaf_orders.insert(what);
                }
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(7), dmg, .. } if dmg > 0 => boss_hits += 1,
                Event::Hit { by: Who::Player(7), to: Who::Enemy(e), dmg, .. } if e > zone_boss::BOSS && dmg > 0 => leaf_hits += 1,
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() {
            assert!(b.hp >= max_hp / 2, "below half before the drain at frame {f}: {}", b.hp);
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Magus: acts {acts:?}, leaf orders {leaf_orders:?}, {boss_hits} hits landed, {leaf_hits} on leaves, drained at {drained:?}, gone at {gone_at:?}");
    use crate::boss::leaf_order;
    assert!(acts.contains(&20) && acts.contains(&27) && acts.contains(&28) && acts.contains(&26), "drops, blast, regrowth: {acts:?}");
    assert!(acts.contains(&25), "its laser: {acts:?}");
    for o in [leaf_order::DROP, leaf_order::BURST, leaf_order::BROKEN] {
        assert!(leaf_orders.contains(&o), "leaf order {o}: {leaf_orders:?}");
    }
    assert!(boss_hits > 0 && leaf_hits > 0);
    let d = drained.expect("its protection broke and the drain took");
    assert!(acts.contains(&12), "Epitaph");
    let g = gone_at.expect("it died and went");
    assert!(g > d);
}

/// IMOQ_MMO_BASE: Fidchell (boss 3, boss04.cpp): its tables (normal, super at half its gauge,
/// Epitaph), its prediction said and brought down (the copies told which first), its skill
/// attack, its back dash, its drain on a player, its Epitaph and its death.
#[test]
fn fidchell_predicts_is_drained_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    assert!(t.boss_skills.len() >= 18, "BossSkilltbl to 17");
    let mut z = Zone::new(t.clone(), 13);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    let mut p = Player::new(&t, 7, [0.0, 0.0, 0.0], 50, 30000, 50, elm, Gear::default());
    p.max_hp = 30000;
    p.hp = 30000;
    z.add_player(p);
    assert!(z.spawn_boss(3, [0.0, 0.0, 0.0], 0.0, [0.0; 3]));
    let max_hp = z.boss.as_ref().unwrap().max_hp;
    let mut acts = std::collections::BTreeSet::new();
    let mut predictions = std::collections::BTreeSet::new();
    let mut skills = std::collections::BTreeSet::new();
    let mut boss_skills = std::collections::BTreeSet::new();
    let (mut drains, mut drained, mut gone_at) = (0, None, None);
    for f in 0..100000 {
        z.players[0].hp = z.players[0].max_hp;
        let b = z.boss.as_ref().unwrap();
        let (goal, me) = (b.pos, z.players[0].pos);
        let (dx, dy) = (goal[0] - me[0], goal[1] - 150.0 - me[1]);
        let d = (dx * dx + dy * dy).sqrt();
        let k = if d > 40.0 { 40.0 / d } else { 1.0 };
        z.players[0].pos = [me[0] + dx * k, me[1] + dy * k, 0.0];
        if f % 60 == 0 && b.targetable() && !b.lock {
            z.player_hit_boss(7, 1);
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() && acts.contains(&5) && acts.contains(&6) && b.pp_count > 0 && z.drain_boss(7) {
            drained = Some(f);
        }
        z.step();
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossHint { kind, a } => eprintln!("{f}: hint {kind} {a}"),
                    Event::BossSkill { id, .. } => eprintln!("{f}: spell {id}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                }
                Event::BossHint { kind: crate::boss::hint::PREDICT, a } => {
                    predictions.insert(a);
                }
                Event::BossSkill { id, .. } => {
                    skills.insert(id);
                }
                Event::BossDrain { player: 7, stream } => {
                    assert_eq!(stream, 68);
                    drains += 1;
                }
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(7), skill, .. } => {
                    boss_skills.insert(skill);
                }
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() {
            assert!(b.hp >= max_hp / 2, "below half before the drain at frame {f}: {}", b.hp);
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Fidchell: acts {acts:?}, predictions {predictions:?}, spells {skills:?}, boss skills {boss_skills:?}, {drains} drains of the player, drained at {drained:?}, gone at {gone_at:?}");
    for a in [3, 4, 5, 6, 16, 18, 22, 24] {
        assert!(acts.contains(&a), "act {a}: {acts:?}");
    }
    assert!(!predictions.is_empty());
    assert!(skills.iter().any(|s| [0xAB, 0xAA, 0xAD, 0xA9].contains(s)), "a prediction's spell: {skills:?}");
    assert!(drains > 0);
    let d = drained.expect("its protection broke and the drain took");
    assert!(acts.contains(&12), "Epitaph");
    let g = gone_at.expect("it died and went");
    assert!(g > d);
}

/// IMOQ_MMO_BASE: Macha (boss 5, boss06.cpp): its normal and expert tables, its light ball
/// (boss skill 21), wave (22), charm (0x9F on all), skill attack (0xA1), magic, its drain on a
/// player (stream 98), its Epitaph and its death.
#[test]
fn macha_charms_is_drained_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    assert!(t.boss_skills.len() >= 23, "BossSkilltbl to 22");
    let mut z = Zone::new(t.clone(), 19);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    let mut p = Player::new(&t, 7, [0.0, 0.0, 0.0], 50, 30000, 50, elm, Gear::default());
    p.max_hp = 30000;
    p.hp = 30000;
    z.add_player(p);
    assert!(z.spawn_boss(5, [0.0, 0.0, 0.0], 0.0, [0.0; 3]));
    let max_hp = z.boss.as_ref().unwrap().max_hp;
    let mut acts = std::collections::BTreeSet::new();
    let mut skills = std::collections::BTreeSet::new();
    let mut boss_skills = std::collections::BTreeSet::new();
    let (mut drains, mut drained, mut gone_at, mut last_act) = (0, None, None, 0);
    let mut sp_lost = std::collections::BTreeSet::new();
    for f in 0..100000 {
        z.players[0].hp = z.players[0].max_hp;
        z.players[0].sp = z.players[0].max_sp;
        let b = z.boss.as_ref().unwrap();
        let (goal, me) = (b.pos, z.players[0].pos);
        let (dx, dy) = (goal[0] - me[0], goal[1] - 150.0 - me[1]);
        let d = (dx * dx + dy * dy).sqrt();
        let k = if d > 40.0 { 40.0 / d } else { 1.0 };
        z.players[0].pos = [me[0] + dx * k, me[1] + dy * k, 0.0];
        if f % 60 == 0 && b.targetable() {
            z.player_hit_boss(7, 1);
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() && [3, 5, 22, 23, 24].iter().all(|a| acts.contains(a)) && b.pp_count > 0 && z.drain_boss(7) {
            drained = Some(f);
        }
        z.step();
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossHint { kind, a } => eprintln!("{f}: hint {kind} {a}"),
                    Event::BossSkill { id, .. } => eprintln!("{f}: spell {id}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                    last_act = act;
                }
                Event::BossSkill { id, .. } => {
                    skills.insert(id);
                }
                Event::BossDrain { player: 7, stream } => {
                    assert_eq!(stream, 98);
                    drains += 1;
                }
                // (its boss skills' hits, by the action they came in)
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(7), .. } => {
                    boss_skills.insert(last_act);
                }
                // (its waves drain SP: half the hit, at most what they have)
                Event::BossSp { player: 7, lost } => {
                    assert!(lost > 0 && lost <= 50, "SP lost {lost}");
                    sp_lost.insert(last_act);
                }
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() {
            assert!(b.hp >= max_hp / 2, "below half before the drain at frame {f}: {}", b.hp);
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Macha: acts {acts:?}, spells {skills:?}, boss skills' hits in acts {boss_skills:?}, {drains} drains of the player, drained at {drained:?}, gone at {gone_at:?}");
    for a in [3, 4, 5, 16, 18, 22, 23, 24, 12, 13] {
        assert!(acts.contains(&a), "act {a}: {acts:?}");
    }
    assert!(skills.contains(&0x9F) && skills.contains(&0xA1), "its charm and skill attack: {skills:?}");
    assert!(boss_skills.contains(&3) && boss_skills.contains(&4), "its light ball's and wave's hits: {boss_skills:?}");
    assert!(drains > 0, "its drain on the player");
    assert!(sp_lost.contains(&4) && sp_lost.contains(&13), "its waves drain SP: {sp_lost:?}");
    assert!(sp_lost.iter().all(|a| [4, 13].contains(a)), "only its waves drain SP: {sp_lost:?}");
    let d = drained.expect("its protection broke and the drain took");
    let g = gone_at.expect("it died and went");
    assert!(g > d);
}

/// IMOQ_MMO_BASE: Corbenik (boss 7, boss08.cpp then boss08_b.cpp): the first stage's seeds
/// (launched, landing, counting down, bursting with boss skill 31, or broken by a player), its
/// magic (252) and wave jumps (27); its death, its scene and the second stage (table 8): its
/// wave (28), body press (29), star dust (30), magic (0xF4), 0x9D on all, root drain (57,
/// drawing HP and SP), its barrier (table 48), the crack and its death.
#[test]
fn corbenik_seeds_then_barrier_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    assert!(t.boss_skills.len() >= 58 && t.bosses.len() >= 49, "BossSkilltbl to 57, the seeds' and barrier's tables");
    let mut z = Zone::new(t.clone(), 29);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    let mut p = Player::new(&t, 7, [0.0, 0.0, 0.0], 50, 30000, 50, elm, Gear::default());
    p.max_hp = 30000;
    p.hp = 30000;
    z.add_player(p);
    assert!(z.spawn_boss(7, [0.0, 0.0, 0.0], 0.0, [0.0; 3]));
    assert_eq!(z.boss.as_ref().unwrap().max_hp, 10000);
    let mut acts = [std::collections::BTreeSet::new(), std::collections::BTreeSet::new()];
    let mut skills = std::collections::BTreeSet::new();
    let mut hits_in = [std::collections::BTreeSet::new(), std::collections::BTreeSet::new()];
    let (mut launched, mut bursts, mut broken, mut seed_hits) = (0, 0, 0, 0);
    let (mut stage_b_at, mut barrier_at, mut gone_at, mut last_act, mut sp_lost) = (None, None, None, 0, 0);
    for f in 0..200000 {
        z.players[0].hp = z.players[0].max_hp;
        z.players[0].sp = z.players[0].max_sp;
        let b = z.boss.as_ref().unwrap();
        let stage = b.corbenik_stage() as usize;
        let (goal, me) = (b.pos, z.players[0].pos);
        let (dx, dy) = (goal[0] - me[0], goal[1] - 150.0 - me[1]);
        let d = (dx * dx + dy * dy).sqrt();
        let k = if d > 40.0 { 40.0 / d } else { 1.0 };
        z.players[0].pos = [me[0] + dx * k, me[1] + dy * k, 0.0];
        // (the first stage: hits on it slowly, so its seeds play out; one seed broken)
        let shown = b.targetable();
        if stage == 0 && f % (if f < 20000 { 600 } else { 30 }) == 0 && shown {
            z.player_hit_boss(7, 1);
        }
        // (its root drain gives it back what it draws: mercy once that has been seen)
        if stage == 1 {
            let normal_seen = [3, 4, 6, 22].iter().all(|a| acts[1].contains(a));
            let super_on = z.boss.as_ref().unwrap().hp <= 12500;
            z.mercy = sp_lost > 0 && normal_seen && (!super_on || acts[1].contains(&5));
        }
        if stage == 1 && f % 60 == 0 && shown {
            z.player_hit_boss(7, 1);
        }
        if stage == 0 && broken == 0 && f % 30 == 0 {
            if let Some(n) = (0..8).find(|&n| z.boss.as_ref().unwrap().leaf(n).is_some()) {
                let at = z.boss.as_ref().unwrap().leaf(n).unwrap().0;
                z.players[0].pos = [at[0], at[1] - 100.0, 0.0];
                for _ in 0..3 {
                    z.player_hit_part(7, n, 1);
                }
            }
        }
        z.step();
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossHint { kind, a } => eprintln!("{f}: hint {kind} {a}"),
                    Event::BossSkill { id, .. } => eprintln!("{f}: spell {id}"),
                    Event::BossLeaf { n, what } => eprintln!("{f}: seed {n} {}", what & 15),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts[stage].insert(act);
                    last_act = act;
                }
                Event::BossSkill { id, .. } => {
                    skills.insert(id);
                }
                Event::BossLeaf { what, .. } => match what & 15 {
                    boss::seed_order::LAUNCH => launched += 1,
                    boss::seed_order::BURST => bursts += 1,
                    boss::seed_order::DEAD => broken += 1,
                    _ => {}
                },
                Event::BossHint { kind: boss::hint::STAGE, a: 1 } => stage_b_at = Some(f),
                Event::BossHint { kind: boss::hint::BARRIER, a: 1 } => barrier_at = Some(f),
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(7), .. } => {
                    if stage == 0 && last_act != 6 && last_act != 20 {
                        seed_hits += 1;
                    }
                    hits_in[stage].insert(last_act);
                }
                Event::BossSp { player: 7, lost } => sp_lost += lost,
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Corbenik: acts {acts:?}, spells {skills:?}, hits in acts {hits_in:?}, seeds {launched} launched, {bursts} burst, {broken} broken, {seed_hits} seed hits; second stage at {stage_b_at:?}, barrier at {barrier_at:?}, SP drawn {sp_lost}, gone at {gone_at:?}");
    for a in [6, 14, 16, 20, 21] {
        assert!(acts[0].contains(&a), "first stage act {a}: {:?}", acts[0]);
    }
    for a in [3, 4, 5, 6, 14, 16, 21, 22, 23, 24] {
        assert!(acts[1].contains(&a), "second stage act {a}: {:?}", acts[1]);
    }
    assert!(skills.contains(&252) && skills.contains(&0xF4) && skills.contains(&0x9D), "its spells: {skills:?}");
    assert!(launched >= 8 && bursts > 0 && broken > 0, "its seeds");
    assert!(seed_hits > 0, "its seeds' bursts hit");
    assert!(hits_in[0].contains(&6), "its waves hit: {:?}", hits_in[0]);
    for a in [3, 4, 5, 22] {
        assert!(hits_in[1].contains(&a), "second stage hits in act {a}: {:?}", hits_in[1]);
    }
    assert!(sp_lost > 0, "its root drain draws SP");
    let (s, b, g) = (stage_b_at.expect("its second stage"), barrier_at.expect("its barrier"), gone_at.expect("it died and went"));
    assert!(s < b && b < g);
    assert_ne!(z.boss.as_ref().unwrap().corbenik_stage(), 2, "not beaten yet: its last stage is to come");
}

/// IMOQ_MMO_BASE: Corbenik's last stage (boss08_c.cpp, table 9): its wave (boss skill 59),
/// laser (58), tera laser (56), Data Drain on a player (stream 107, then affect 13), its Seekers
/// (tables 45-47: summoned, flung out, circling, diving with boss skill 60, their casts, broken by
/// hits, taken by its tera laser), its second table and scene (88) at half, and its death.
#[test]
fn corbenik_last_stage_seekers_lasers_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    assert!(t.boss_skills.len() >= 61 && t.bosses.len() >= 48, "BossSkilltbl to 60, the Seekers' tables");
    let mut z = Zone::new(t.clone(), 31);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    let mut p = Player::new(&t, 7, [0.0, 0.0, 0.0], 50, 30000, 50, elm, Gear::default());
    p.max_hp = 30000;
    p.hp = 30000;
    z.add_player(p);
    assert!(z.spawn_boss_at(7, [0.0, 0.0, 0.0], 0.0, [0.0; 3], true));
    assert_eq!(z.boss.as_ref().unwrap().max_hp, 27000);
    assert_eq!(z.boss.as_ref().unwrap().corbenik_stage(), 2);
    let mut acts = std::collections::BTreeSet::new();
    let mut skills = std::collections::BTreeSet::new();
    let mut boss_skills_hit = std::collections::BTreeSet::new();
    let (mut generated, mut killer_dead, mut part_pos, mut part_casts, mut scenes, mut drained) = (0, 0, 0, 0, std::collections::BTreeSet::new(), 0);
    let (mut gone_at, mut last_act, mut press_hits, mut broke) = (None, 0, 0, 0);
    for f in 0..300000 {
        z.players[0].hp = z.players[0].max_hp;
        let b = z.boss.as_ref().unwrap();
        let (goal, me) = (b.pos, z.players[0].pos);
        let (dx, dy) = (goal[0] - me[0], goal[1] - 150.0 - me[1]);
        let d = (dx * dx + dy * dy).sqrt();
        let k = if d > 40.0 { 40.0 / d } else { 1.0 };
        z.players[0].pos = [me[0] + dx * k, me[1] + dy * k, 0.0];
        let shown = b.targetable();
        // (slowly at first, so its moves and Seekers play out)
        let every = if f < 30000 { 400 } else { 40 };
        if f % every == 0 && shown {
            z.player_hit_boss(7, 1);
        }
        // (one Seeker broken by hits, once its dive has been seen)
        if broke == 0 && press_hits > 0 && f % 30 == 0 {
            if let Some(n) = (0..3).find(|&n| z.boss.as_ref().unwrap().leaf(n).is_some()) {
                let at = z.boss.as_ref().unwrap().leaf(n).unwrap().0;
                z.players[0].pos = [at[0], at[1] - 100.0, 0.0];
                for _ in 0..4 {
                    z.player_hit_part(7, n, 1);
                }
                broke = 1;
            }
        }
        z.step();
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossSkill { id, by, .. } => eprintln!("{f}: spell {id} by {by}"),
                    Event::BossLeaf { n, what } => eprintln!("{f}: seeker {n} {} act {}", what & 15, (what >> 4) & 0xFF),
                    Event::BossDrain { stream, .. } => eprintln!("{f}: scene {stream}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                    last_act = act;
                }
                Event::BossSkill { id, by, .. } => {
                    skills.insert(id);
                    if by > 0 {
                        part_casts += 1;
                    }
                }
                Event::BossLeaf { what, .. } => match what & 15 {
                    boss::killer_order::GENERATE => generated += 1,
                    boss::killer_order::DEAD => killer_dead += 1,
                    _ => {}
                },
                Event::BossPart { .. } => part_pos += 1,
                Event::BossDrain { stream, .. } => {
                    scenes.insert(stream);
                }
                Event::BossAffect { t: 13, .. } => drained += 1,
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(7), .. } => {
                    boss_skills_hit.insert(last_act);
                    if last_act == 21 || ![3, 5, 6].contains(&last_act) {
                        press_hits += 1;
                    }
                }
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Corbenik's last stage: acts {acts:?}, spells {skills:?}, hits in acts {boss_skills_hit:?}, seekers {generated} out, {killer_dead} gone, {part_pos} places, {part_casts} casts; scenes {scenes:?}, drained {drained}, gone at {gone_at:?}");
    for a in [3, 4, 5, 6, 8, 14, 20, 21] {
        assert!(acts.contains(&a), "act {a}: {acts:?}");
    }
    for a in [3, 5, 6] {
        assert!(boss_skills_hit.contains(&a), "its hits in act {a}: {boss_skills_hit:?}");
    }
    assert!(generated >= 3 && killer_dead > 0 && part_pos > 100, "its Seekers");
    assert!(part_casts > 0, "its Seekers cast");
    assert!(press_hits > 0, "its Seekers dive");
    assert!(scenes.contains(&107) && scenes.contains(&88) && drained > 0, "its drain and its half's scene: {scenes:?}");
    gone_at.expect("it died and went");
    assert_eq!(z.boss.as_ref().unwrap().corbenik_stage(), 2);
}

/// IMOQ_MMO_BASE: Tarvos (boss 6, boss07.cpp): its tables, its two defences and the transfer
/// between them, its spike rain (boss skill 24), wave (23), sacrifice (stream 103, then a 9999
/// hit), phantom (25), skill attack, magic (0x11C), its drain on a player (stream 104), its
/// Epitaph when the drain ends, and its death.
#[test]
fn tarvos_transfers_is_drained_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    assert!(t.boss_skills.len() >= 26 && t.bosses.len() >= 44, "BossSkilltbl to 25, its defences' tables");
    let mut z = Zone::new(t.clone(), 23);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    let mut p = Player::new(&t, 7, [0.0, 0.0, 0.0], 50, 30000, 50, elm, Gear::default());
    p.max_hp = 30000;
    p.hp = 30000;
    z.add_player(p);
    assert!(z.spawn_boss(6, [0.0, 0.0, 0.0], 0.0, [0.0; 3]));
    assert_eq!(z.boss.as_ref().unwrap().table_code(), 42, "it starts in its first defence");
    let max_hp = z.boss.as_ref().unwrap().max_hp;
    let mut acts = std::collections::BTreeSet::new();
    let mut skills = std::collections::BTreeSet::new();
    let mut boss_skills = std::collections::BTreeSet::new();
    let mut streams = std::collections::BTreeSet::new();
    let mut defences = vec![];
    let (mut drained, mut drain_end, mut strikes, mut gone_at, mut last_act) = (None, None, 0, None, 0);
    for f in 0..200000 {
        z.players[0].hp = z.players[0].max_hp;
        let b = z.boss.as_ref().unwrap();
        let (goal, me) = (b.pos, z.players[0].pos);
        let (dx, dy) = (goal[0] - me[0], goal[1] - 150.0 - me[1]);
        let d = (dx * dx + dy * dy).sqrt();
        let k = if d > 40.0 { 40.0 / d } else { 1.0 };
        z.players[0].pos = [me[0] + dx * k, me[1] + dy * k, 0.0];
        // (magic in its first defence, which keeps physical hits off its gauge)
        if f % 60 == 0 && b.targetable() {
            z.player_hit_boss(7, if b.table_code() == 42 { 193 } else { 1 });
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() && [3, 5, 6, 21].iter().all(|a| acts.contains(a)) && b.pp_count > 0 && z.drain_boss(7) {
            drained = Some(f);
        }
        // (the drain's scene closes: Affect 21)
        if let Some(d) = drained.filter(|_| drain_end.is_none()) {
            if f > d + 200 && z.drain_ended_boss() {
                drain_end = Some(f);
            }
        }
        z.step();
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossHint { kind, a } => eprintln!("{f}: hint {kind} {a}"),
                    Event::BossSkill { id, .. } => eprintln!("{f}: spell {id}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                    last_act = act;
                }
                Event::BossSkill { id, .. } => {
                    skills.insert(id);
                }
                Event::BossHint { kind: boss::hint::DEFENCE, a } => defences.push(a),
                Event::BossDrain { player: 7, stream } => {
                    streams.insert(stream);
                }
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(7), skill, dmg, .. } => {
                    if last_act == 5 && dmg == 9999 && skill == -1 {
                        strikes += 1;
                    }
                    boss_skills.insert(last_act);
                }
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        let b = z.boss.as_ref().unwrap();
        if drain_end.is_none() {
            assert!(b.hp >= max_hp / 2, "below half before the drain's end at frame {f}: {}", b.hp);
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Tarvos: acts {acts:?}, spells {skills:?}, boss hits in acts {boss_skills:?}, streams {streams:?}, defences {defences:?}, drained at {drained:?}, drain ended at {drain_end:?}, gone at {gone_at:?}");
    for a in [3, 4, 5, 6, 21, 22, 23, 25, 12, 13] {
        assert!(acts.contains(&a), "act {a}: {acts:?}");
    }
    assert!(skills.contains(&0x11C) && skills.iter().any(|s| [0x9D, 0x9E, 0xA0].contains(s)), "its magic and skill attack: {skills:?}");
    for a in [3, 4, 6] {
        assert!(boss_skills.contains(&a), "its hits in act {a}: {boss_skills:?}");
    }
    assert!(strikes > 0, "its sacrifice's 9999");
    assert!(streams.contains(&103) && streams.contains(&104), "its sacrifice and drain scenes: {streams:?}");
    assert!(defences.starts_with(&[1, 0]) && defences.ends_with(&[2]), "its defences: {defences:?}");
    let d = drain_end.expect("its protection broke, the drain took and ended");
    assert!(drained.unwrap() < d);
    let g = gone_at.expect("it died and went");
    assert!(g > d);
}

/// IMOQ_MMO_BASE: Gorre (boss 4, boss05.cpp): hit only through its brothers (their own
/// tables, its HP), its tables, the brothers' wave and tornado, its curse, talk and drain on a
/// player, its Epitaph and its death (the brothers' death effects ending it).
#[test]
fn gorre_fights_through_its_brothers_is_drained_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    assert!(t.boss_skills.len() >= 21 && t.bosses.len() >= 42, "BossSkilltbl to 20, the brothers' tables");
    let mut z = Zone::new(t.clone(), 17);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 200, m_def: 200, m_hit: 200, m_eva: 0 }, ..Default::default() };
    let mut p = Player::new(&t, 7, [0.0, 0.0, 0.0], 50, 30000, 50, elm, Gear::default());
    p.max_hp = 30000;
    p.hp = 30000;
    z.add_player(p);
    assert!(z.spawn_boss(4, [0.0, 0.0, 0.0], 0.0, [0.0; 3]));
    let max_hp = z.boss.as_ref().unwrap().max_hp;
    let mut acts = std::collections::BTreeSet::new();
    let mut boss_skills = std::collections::BTreeSet::new();
    let mut streams = std::collections::BTreeSet::new();
    let (mut hits_on, mut drained, mut gone_at) = ([0; 2], None, None);
    let (mut curse_at, mut curses) = (None, Vec::new());
    // (the boss itself can't be hit)
    let before = z.events.len();
    z.player_hit_boss(7, 1);
    assert!(z.events[before..].iter().any(|e| matches!(e, Event::Refused { .. })), "the boss unseen");
    z.take_events();
    for f in 0..100000 {
        z.players[0].hp = z.players[0].max_hp;
        let b = z.boss.as_ref().unwrap();
        let n = (f / 600) % 2;
        let goal = b.brother(n).unwrap_or(b.pos);
        let me = z.players[0].pos;
        let (dx, dy) = (goal[0] - me[0], goal[1] - 150.0 - me[1]);
        let d = (dx * dx + dy * dy).sqrt();
        let k = if d > 40.0 { 40.0 / d } else { 1.0 };
        z.players[0].pos = [me[0] + dx * k, me[1] + dy * k, 0.0];
        if f % 60 == 0 && b.brother(n).is_some() {
            z.player_hit_part(7, n, 1);
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() && [3, 5, 6, 21].iter().all(|a| acts.contains(a)) && b.pp_count > 0 && z.drain_boss(7) {
            drained = Some(f);
        }
        z.step();
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossSkill { id, .. } => eprintln!("{f}: spell {id}"),
                    Event::Refused { why, .. } => eprintln!("{f}: refused {why}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                    if let Some(at) = curse_at.take() {
                        curses.push(f - at);
                    }
                    if act == 3 {
                        curse_at = Some(f);
                    }
                }
                Event::BossDrain { player: 7, stream } => {
                    streams.insert(stream);
                }
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(7), skill, .. } => {
                    boss_skills.insert(skill);
                }
                // (the plus brother shrugs off physical hits: 0 counts)
                Event::Hit { by: Who::Player(7), to: Who::Enemy(e), dmg, .. } if e > zone_boss::BOSS && dmg >= 0 => hits_on[(e - zone_boss::BOSS - 1) as usize] += 1,
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        let b = z.boss.as_ref().unwrap();
        if drained.is_none() {
            assert!(b.hp >= max_hp / 2, "below half before the drain at frame {f}: {}", b.hp);
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Gorre: acts {acts:?}, streams {streams:?}, hits on the brothers {hits_on:?}, drained at {drained:?}, gone at {gone_at:?}");
    for a in [3, 4, 5, 6, 21] {
        assert!(acts.contains(&a), "act {a}: {acts:?}");
    }
    assert!(hits_on[0] > 0 && hits_on[1] > 0, "both brothers hit");
    assert!(streams.contains(&71) && streams.contains(&72), "its talk and its drain: {streams:?}");
    // (the game's: steps of 1, 16, 110, 71, 16, 16 and 16 ticks, IMOQ_LOG_BOSS)
    let full = *curses.iter().max().unwrap();
    assert!((243..=250).contains(&full), "its curse takes as long as the game's: {curses:?}");
    let d = drained.expect("its protection broke and the drain took");
    assert!(acts.contains(&12), "Epitaph");
    let g = gone_at.expect("it died and went");
    assert!(g > d);
}

/// Magus's leaf burst: its draws until it's over (boss03.cpp `ccBoss03LeafExplode::Draw`).
#[test]
fn magus_leaf_bursts_end_when_their_draw_does() {
    assert_eq!(crate::boss::burst_ticks(), 31);
}

/// Innis's missiles: when each first calls `MagicDamage` after it comes (bosseff.cpp).
#[test]
fn innis_missiles_land_when_the_effects_do() {
    let (ice, thunder, blaze) = (crate::boss::missile_ticks(0), crate::boss::missile_ticks(1), crate::boss::missile_ticks(2));
    eprintln!("missiles: ice {ice}, thunder {thunder}, blaze {blaze}");
    // ice: t past 0.984 at 0.02 then 0.025 a draw, then 26 draws of fading at 0.04
    assert!((60..=75).contains(&ice), "{ice}");
    // thunder at 0.015 (66 draws) and blaze at 0.013 (76), each 21 more
    assert!((85..=90).contains(&thunder), "{thunder}");
    assert!((95..=100).contains(&blaze), "{blaze}");
}

/// enemy.cpp `affectEnemy`, `virusFlag`: a Data Bug takes a tenth of a hit and keeps half its HP
/// whatever hits it; one whose protection can't be broken, and any other enemy, dies of hits.
#[test]
fn hits_never_kill_a_data_bug() {
    for (ty, max_pp, dies) in [(0x40, 6740, false), (0x40, -1, true), (0x20, 6740, true)] {
        let mut t = (*tables()).clone();
        t.enemies[0].param.base.ty = ty;
        t.enemies[0].param.max_pp = max_pp;
        t.enemies[0].param.max_hp = 21092;
        let t = Arc::new(t);
        let mut z = Zone::new(t.clone(), 3);
        z.add_player(player(&t, [100.0, 0.0, 0.0]));
        z.mercy = true; // (every hit that lands: 9999)
        let id = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
        let hp = |z: &Zone| z.enemies.iter().find(|e| e.id == id).map_or(0, |e| e.hp);
        for _ in 0..20 {
            if hp(&z) == 21092 { // (a miss)
                z.player_hit(7, id, 1);
            }
        }
        assert_eq!(hp(&z), 21092 - if dies { 9999 } else { 999 });
        let broken = z.enemies.iter().any(|e| e.id == id && e.pp_count > 0);
        assert_eq!(broken, !dies, "its protection breaks at once, with mercy");
        for _ in 0..40 {
            z.player_hit(7, id, 1);
        }
        assert_eq!(hp(&z), if dies { 0 } else { 10546 }, "type {ty:#x}, protection {max_pp}");
    }
}

/// IMOQ_MMO_TEST_MERCY: as the debug build's runs, players take no damage and their landed
/// hits do the most there is.
#[test]
fn mercy_spares_players_and_their_hits_kill() {
    let mut z = Zone::new(Arc::new(Tables::default()), 1);
    z.mercy = true;
    assert_eq!(z.mercy_on_player(120), 0);
    assert_eq!(z.mercy_on_player(-1), -1, "a miss stays a miss");
    assert_eq!(z.mercy_by_player(12), 9999);
    assert_eq!(z.mercy_by_player(-1), -1);
    assert_eq!(z.mercy_on_boss(12), 9999);
    z.boss_hit = 400;
    assert_eq!((z.mercy_on_boss(12), z.mercy_on_boss(-1), z.mercy_by_player(12)), (400, -1, 9999), "a boss's fight runs its course");
    z.mercy = false;
    assert_eq!(z.mercy_on_boss(12), 12);
    assert_eq!(z.mercy_on_player(120), 120);
    assert_eq!(z.mercy_by_player(12), 12);
}

/// IMOQ_MMO_BASE: an event area's field (`game->field` set, `Story::numbered`) as the game lays
/// it out: its centre kept clear and its start, its dungeon's entrance away from there, and every
/// circle a portal. Chosen Hopeless Nothingness (27, Vol. 1's last; hacked), against what its
/// IMOQ_TEST_FIELDDUMP showed: a runner run found the game's portals where the server had none.
#[test]
fn an_event_areas_field_is_laid_out_as_the_games() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    use crate::layout::{Layout, Story};
    let w = imoq_data::world::WorldTables::load(&[std::path::PathBuf::from(base)]).unwrap();
    let code = crate::fieldgen::FieldCode::of_zone(&w, -27, 0, false).expect("field 27");
    let l = Layout::generate(&code, &w, Story { crisis: false, hacked: 3, numbered: true });
    assert_eq!(l.start, [24600.0, 24600.0, 0.0], "its centre");
    assert_eq!(l.dungeon, [42600.0, 10200.0, 0.0]);
    assert_eq!(l.circles.len(), 16);
    assert!(l.circles.iter().all(|c| c.portal), "all portals");
    let at: Vec<(i32, i32)> = l.circles.iter().map(|c| (c.pos[0] as i32, c.pos[1] as i32)).collect();
    assert_eq!(&at[..4], &[(9000, 10200), (16200, 600), (30600, 3000), (40200, 10200)]);
    assert_eq!(l.marks.iter().find(|m| m.0 == "circles").map(|m| m.2), Some(10401), "the game's draws");
}

/// IMOQ_MMO_BASE: Kyvia 1 (boss 12, kyvia01.cpp, on field 9's disc): its core comes once the
/// disc is at rest, sends out its minions (their casts, charges, Para Repth on it), escapes and
/// swaps its shield (physical hits do nothing on attribute 0, magic on 1), the body's three
/// attacks in turn with their hits, its flinch, and its death with the core's.
#[test]
fn kyvia1_core_minions_attacks_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    let mut z = Zone::new(t.clone(), 12);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 900, m_def: 200, m_hit: 400, m_eva: 0 }, ..Default::default() };
    for id in [7, 8] {
        let mut p = Player::new(&t, id, [0.0, -900.0, 5200.0], 50, 30000, 50, elm.clone(), Gear::default());
        p.max_hp = 30000;
        p.hp = 30000;
        z.add_player(p);
    }
    z.boss_field = 9;
    assert!(z.spawn_boss(12, [0.0, -900.0, 5200.0], 0.0, [0.0; 3]));
    assert_eq!(z.boss.as_ref().unwrap().pos, [0.0, 0.0, 5000.0], "at DMY_marker01");
    let (mut acts, mut orders, mut spells) = (std::collections::BTreeSet::new(), std::collections::BTreeMap::new(), std::collections::BTreeSet::new());
    let (mut hits_in, mut part_pos, mut scenes, mut entered_at, mut gone_at, mut last_act) = (std::collections::BTreeSet::new(), 0, 0, None, None, 0);
    let (mut phys_zero, mut magic_zero, mut core_dmg, mut minion_dmg, mut swaps) = (0, 0, 0, 0, 0);
    for f in 0..200000 {
        for p in z.players.iter_mut() {
            p.hp = p.max_hp;
        }
        z.step();
        // (once in a while, both players hit whichever part is a target: physical and magic)
        if f % 25 == 0 {
            for n in 0..6 {
                // (its minions only now and then, so their ways play out)
                if (n > 0 && f % 1500 != 0) || (n == 0 && f % 150 != 0) {
                    continue;
                }
                let Some((pos, code, _)) = z.boss.as_ref().unwrap().kyvia_part(n) else { continue };
                for (pid, skill) in [(7, 1), (8, 213)] {
                    let pi = z.players.iter().position(|p| p.id == pid).unwrap();
                    z.players[pi].pos = [pos[0], pos[1] - 100.0, pos[2]];
                    z.player_hit_part(pid, n, skill);
                }
                let _ = code;
            }
        }
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossSkill { id, by, .. } => eprintln!("{f}: spell {id} by {by}"),
                    Event::BossPartSkill { id, by, .. } => eprintln!("{f}: spell {id} by {by} on the core"),
                    Event::BossLeaf { n, what } => eprintln!("{f}: part {n} order {} value {}", what & 15, what >> 4),
                    Event::BossDrain { stream, .. } => eprintln!("{f}: scene {stream}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                    last_act = act;
                }
                Event::BossLeaf { n, what } => {
                    *orders.entry((n, what & 15)).or_insert(0) += 1;
                    if n == 0 && what & 15 == boss::kyvia_order::ENTER && entered_at.is_none() {
                        entered_at = Some(f);
                    }
                    if n == 0 && what & 15 == boss::kyvia_order::SWAP {
                        swaps += 1;
                    }
                }
                Event::BossSkill { id, .. } | Event::BossPartSkill { id, .. } => {
                    spells.insert(id);
                }
                Event::BossPart { .. } => part_pos += 1,
                Event::BossDrain { stream: 0x30, .. } => scenes += 1,
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(_), .. } => {
                    hits_in.insert(last_act);
                }
                Event::Hit { by: Who::Player(pid), to: Who::Enemy(e), dmg, .. } if e > zone_boss::BOSS => {
                    if e == zone_boss::BOSS + 1 {
                        core_dmg += dmg;
                        let attr = z.boss.as_ref().unwrap().kyvia_part(0).map(|p| p.1);
                        if dmg == 0 && pid == 7 && attr == Some(0x20) {
                            phys_zero += 1;
                        }
                        if dmg == 0 && pid == 8 && attr == Some(0x21) {
                            magic_zero += 1;
                        }
                    } else {
                        minion_dmg += dmg;
                    }
                }
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Kyvia 1: acts {acts:?}, hits in acts {hits_in:?}, part orders {orders:?}, spells {spells:?}, {part_pos} places, {scenes} scenes; core entered at {entered_at:?}, {core_dmg} on the core, {minion_dmg} on minions, {swaps} swaps, zero hits phys {phys_zero} magic {magic_zero}; gone at {gone_at:?}");
    let entered = entered_at.expect("its core came");
    assert!(entered >= 430 && entered < 600, "its core after the disc's rest and 50 ticks: {entered}");
    for a in [3, 4, 5, 14] {
        assert!(acts.contains(&a), "act {a}: {acts:?}");
    }
    for a in [3, 4, 5] {
        assert!(hits_in.contains(&a), "its hits in act {a}: {hits_in:?}");
    }
    assert!(orders.keys().any(|&(n, o)| n > 0 && o == boss::kyvia_order::ENTER), "its minions came");
    assert!(swaps > 0, "its core swapped its shield");
    assert!(scenes >= 2, "Megid Flame's scene for both players");
    assert!(part_pos > 100);
    assert!(spells.contains(&0x127) && spells.iter().any(|s| (156..=174).contains(s)), "its minions' Para Repth and curses: {spells:?}");
    assert!(hits_in.contains(&0), "a minion's charge (the body idle): {hits_in:?}");
    assert!(minion_dmg > 0 && core_dmg > 0);
    gone_at.expect("it died and went");
}

/// IMOQ_MMO_BASE: Kyvia 3 (boss 14, kyvia03.cpp, on field 11's disc): three cores, one at each
/// of the disc's stops (it moves on after each dies); its hand at the first two, its
/// thunderbolt at both strengths (hint THUNDER), its light, Megid Flame (scene 0x6C) and magic
/// ball at the last; its death with the third core's.
#[test]
fn kyvia3_three_cores_thunder_ball_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    let mut z = Zone::new(t.clone(), 14);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 900, m_def: 200, m_hit: 400, m_eva: 0 }, ..Default::default() };
    for id in [7, 8] {
        let mut p = Player::new(&t, id, [0.0, -900.0, 5200.0], 50, 30000, 50, elm.clone(), Gear::default());
        p.max_hp = 30000;
        p.hp = 30000;
        z.add_player(p);
    }
    z.boss_field = 11;
    assert!(z.spawn_boss(14, [0.0, -900.0, 5200.0], 0.0, [0.0; 3]));
    assert_eq!(z.boss.as_ref().unwrap().pos, [0.0, 0.0, 5000.0], "at DMY_marker01");
    let (mut acts, mut orders, mut spells) = (std::collections::BTreeSet::new(), std::collections::BTreeMap::new(), std::collections::BTreeSet::new());
    let (mut hits_in, mut part_pos, mut scenes, mut entered_at, mut gone_at, mut last_act) = (std::collections::BTreeSet::new(), 0, 0, None, None, 0);
    let mut thunders = std::collections::BTreeSet::new();
    let (mut phys_zero, mut magic_zero, mut core_dmg, mut minion_dmg, mut swaps) = (0, 0, 0, 0, 0);
    for f in 0..200000 {
        for p in z.players.iter_mut() {
            p.hp = p.max_hp;
        }
        z.step();
        // (once in a while, both players hit whichever part is a target: physical and magic)
        if f % 25 == 0 {
            for n in 0..6 {
                // (its minions only now and then, so their ways play out)
                if (n > 0 && f % 1500 != 0) || (n == 0 && f % 50 != 0) {
                    continue;
                }
                let Some((pos, code, _)) = z.boss.as_ref().unwrap().kyvia_part(n) else { continue };
                for (pid, skill) in [(7, 1), (8, 213)] {
                    let pi = z.players.iter().position(|p| p.id == pid).unwrap();
                    z.players[pi].pos = [pos[0], pos[1] - 100.0, pos[2]];
                    z.player_hit_part(pid, n, skill);
                }
                let _ = code;
            }
        }
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossSkill { id, by, .. } => eprintln!("{f}: spell {id} by {by}"),
                    Event::BossPartSkill { id, by, .. } => eprintln!("{f}: spell {id} by {by} on the core"),
                    Event::BossLeaf { n, what } => eprintln!("{f}: part {n} order {} value {}", what & 15, what >> 4),
                    Event::BossDrain { stream, .. } => eprintln!("{f}: scene {stream}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                    last_act = act;
                }
                Event::BossLeaf { n, what } => {
                    *orders.entry((n, what & 15)).or_insert(0) += 1;
                    if n == 0 && what & 15 == boss::kyvia_order::ENTER && entered_at.is_none() {
                        entered_at = Some(f);
                    }
                    if n == 0 && what & 15 == boss::kyvia_order::SWAP {
                        swaps += 1;
                    }
                }
                Event::BossSkill { id, .. } | Event::BossPartSkill { id, .. } => {
                    spells.insert(id);
                }
                Event::BossPart { .. } => part_pos += 1,
                Event::BossDrain { stream: 0x6C, .. } => scenes += 1,
                Event::BossHint { kind: boss::hint::THUNDER, a } => {
                    thunders.insert(a);
                }
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(_), .. } => {
                    hits_in.insert(last_act);
                }
                Event::Hit { by: Who::Player(pid), to: Who::Enemy(e), dmg, .. } if e > zone_boss::BOSS => {
                    if e == zone_boss::BOSS + 1 {
                        core_dmg += dmg;
                        let attr = z.boss.as_ref().unwrap().kyvia_part(0).map(|p| p.1);
                        if dmg == 0 && pid == 7 && attr == Some(0x20) {
                            phys_zero += 1;
                        }
                        if dmg == 0 && pid == 8 && attr == Some(0x21) {
                            magic_zero += 1;
                        }
                    } else {
                        minion_dmg += dmg;
                    }
                }
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Kyvia 3: thunders {thunders:?}, acts {acts:?}, hits in acts {hits_in:?}, part orders {orders:?}, spells {spells:?}, {part_pos} places, {scenes} scenes; core entered at {entered_at:?}, {core_dmg} on the core, {minion_dmg} on minions, {swaps} swaps, zero hits phys {phys_zero} magic {magic_zero}; gone at {gone_at:?}");
    let entered = entered_at.expect("its core came");
    assert!(entered >= 400 && entered < 600, "its core after the disc's first stop and 50 ticks: {entered}");
    assert_eq!(orders.get(&(0, boss::kyvia_order::ENTER)), Some(&3), "a core at each of its three stops");
    for a in [3, 4, 5, 6, 14] {
        assert!(acts.contains(&a), "act {a}: {acts:?}");
    }
    for a in [3, 4, 5, 6] {
        assert!(hits_in.contains(&a), "its hits in act {a}: {hits_in:?}");
    }
    assert!(thunders.contains(&1) && thunders.contains(&2), "both strengths: {thunders:?}");
    assert!(acts.contains(&20) && hits_in.contains(&20), "its magic ball (its core below 70%): {acts:?} {hits_in:?}");
    assert!(scenes >= 2, "Megid Flame's scene for both players");
    assert!(spells.contains(&0x127), "its healers: {spells:?}");
    gone_at.expect("it died and went");
}

/// IMOQ_MMO_BASE: Kyvia 2 (boss 13, kyvia02.cpp, on field 10's disc): two cores, one at each
/// of the disc's stops; its hand and thunderbolt (strengths 0 and 1) at the first, its light,
/// Megid Flame (scene 0x49) and strength 2 at the last; its death with the second core's.
#[test]
fn kyvia2_two_cores_thunder_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    let mut z = Zone::new(t.clone(), 13);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 900, m_def: 200, m_hit: 400, m_eva: 0 }, ..Default::default() };
    for id in [7, 8] {
        let mut p = Player::new(&t, id, [0.0, -900.0, 5200.0], 50, 30000, 50, elm.clone(), Gear::default());
        p.max_hp = 30000;
        p.hp = 30000;
        z.add_player(p);
    }
    z.boss_field = 10;
    assert!(z.spawn_boss(13, [0.0, -900.0, 5200.0], 0.0, [0.0; 3]));
    assert_eq!(z.boss.as_ref().unwrap().pos, [0.0, 0.0, 5000.0], "at DMY_marker01");
    let (mut acts, mut orders, mut spells) = (std::collections::BTreeSet::new(), std::collections::BTreeMap::new(), std::collections::BTreeSet::new());
    let (mut hits_in, mut part_pos, mut scenes, mut entered_at, mut gone_at, mut last_act) = (std::collections::BTreeSet::new(), 0, 0, None, None, 0);
    let mut thunders = std::collections::BTreeSet::new();
    let (mut phys_zero, mut magic_zero, mut core_dmg, mut minion_dmg, mut swaps) = (0, 0, 0, 0, 0);
    for f in 0..200000 {
        for p in z.players.iter_mut() {
            p.hp = p.max_hp;
        }
        z.step();
        // (once in a while, both players hit whichever part is a target: physical and magic)
        if f % 25 == 0 {
            for n in 0..6 {
                // (its minions only now and then, so their ways play out)
                if (n > 0 && f % 1500 != 0) || (n == 0 && f % 50 != 0) {
                    continue;
                }
                let Some((pos, code, _)) = z.boss.as_ref().unwrap().kyvia_part(n) else { continue };
                for (pid, skill) in [(7, 1), (8, 213)] {
                    let pi = z.players.iter().position(|p| p.id == pid).unwrap();
                    z.players[pi].pos = [pos[0], pos[1] - 100.0, pos[2]];
                    z.player_hit_part(pid, n, skill);
                }
                let _ = code;
            }
        }
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossSkill { id, by, .. } => eprintln!("{f}: spell {id} by {by}"),
                    Event::BossPartSkill { id, by, .. } => eprintln!("{f}: spell {id} by {by} on the core"),
                    Event::BossLeaf { n, what } => eprintln!("{f}: part {n} order {} value {}", what & 15, what >> 4),
                    Event::BossDrain { stream, .. } => eprintln!("{f}: scene {stream}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                    last_act = act;
                }
                Event::BossLeaf { n, what } => {
                    *orders.entry((n, what & 15)).or_insert(0) += 1;
                    if n == 0 && what & 15 == boss::kyvia_order::ENTER && entered_at.is_none() {
                        entered_at = Some(f);
                    }
                    if n == 0 && what & 15 == boss::kyvia_order::SWAP {
                        swaps += 1;
                    }
                }
                Event::BossSkill { id, .. } | Event::BossPartSkill { id, .. } => {
                    spells.insert(id);
                }
                Event::BossPart { .. } => part_pos += 1,
                Event::BossDrain { stream: 0x49, .. } => scenes += 1,
                Event::BossHint { kind: boss::hint::THUNDER, a } => {
                    thunders.insert(a);
                }
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(_), .. } => {
                    hits_in.insert(last_act);
                }
                Event::Hit { by: Who::Player(pid), to: Who::Enemy(e), dmg, .. } if e > zone_boss::BOSS => {
                    if e == zone_boss::BOSS + 1 {
                        core_dmg += dmg;
                        let attr = z.boss.as_ref().unwrap().kyvia_part(0).map(|p| p.1);
                        if dmg == 0 && pid == 7 && attr == Some(0x20) {
                            phys_zero += 1;
                        }
                        if dmg == 0 && pid == 8 && attr == Some(0x21) {
                            magic_zero += 1;
                        }
                    } else {
                        minion_dmg += dmg;
                    }
                }
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Kyvia 2: thunders {thunders:?}, acts {acts:?}, hits in acts {hits_in:?}, part orders {orders:?}, spells {spells:?}, {part_pos} places, {scenes} scenes; core entered at {entered_at:?}, {core_dmg} on the core, {minion_dmg} on minions, {swaps} swaps, zero hits phys {phys_zero} magic {magic_zero}; gone at {gone_at:?}");
    let entered = entered_at.expect("its core came");
    assert!(entered >= 420 && entered < 600, "its core after the disc's first stop and 50 ticks: {entered}");
    assert_eq!(orders.get(&(0, boss::kyvia_order::ENTER)), Some(&2), "a core at each of its two stops");
    for a in [3, 4, 5, 6, 14] {
        assert!(acts.contains(&a), "act {a}: {acts:?}");
    }
    for a in [3, 4, 5, 6] {
        assert!(hits_in.contains(&a), "its hits in act {a}: {hits_in:?}");
    }
    assert_eq!(thunders, [0, 1, 2].into_iter().collect(), "its three strengths");
    assert!(scenes >= 2, "Megid Flame's scene for both players");
    gone_at.expect("it died and went");
}

/// IMOQ_MMO_BASE: Kyvia 4 (boss 15, kyvia04.cpp, field 12: no disc): a player at each of its four
/// points calls its core there (hand, thunderbolts, magic ball, Hell's Gate by point); the fourth
/// brings its last form (its spells, light, Hell's Gate, BIG Megid Flame: scene 0x6F), whose core's
/// death brings its rebirth (scene 0x55, its magic ball first now), and the next, its death.
#[test]
fn kyvia4_points_last_form_rebirth_and_goes() {
    let Some(base) = std::env::var_os("IMOQ_MMO_BASE") else {
        eprintln!("IMOQ_MMO_BASE not set: skipped");
        return;
    };
    const POINTS: [[f32; 3]; 4] = [[-576.0, -9903.0, 910.0], [-2975.0, -7733.0, 910.0], [-733.0, -4163.0, 900.0], [145.0, -2176.0, 900.0]];
    let t = Arc::new(Tables::load(std::path::Path::new(&base), &[]).unwrap());
    let mut z = Zone::new(t.clone(), 15);
    let elm = Element { battle_ability: BattleAbility { p_atk: 900, p_def: 200, p_hit: 400, p_eva: 0, m_atk: 900, m_def: 200, m_hit: 400, m_eva: 0 }, ..Default::default() };
    for id in [7, 8] {
        let mut p = Player::new(&t, id, [0.0, -12000.0, 1000.0], 50, 30000, 50, elm.clone(), Gear::default());
        p.max_hp = 30000;
        p.hp = 30000;
        z.add_player(p);
    }
    z.boss_field = 12;
    assert!(z.spawn_boss(15, [0.0, -12000.0, 1000.0], 0.0, [0.0; 3]));
    assert_eq!(z.boss.as_ref().unwrap().pos, [0.0; 3], "at the stage's origin");
    let (mut acts, mut orders, mut spells, mut points) = (std::collections::BTreeSet::new(), std::collections::BTreeMap::new(), std::collections::BTreeSet::new(), Vec::new());
    let (mut hits_in, mut scenes, mut gone_at, mut last_act) = (std::collections::BTreeSet::new(), std::collections::BTreeMap::new(), None, 0);
    let (mut thunders, mut strikes, mut ex_hits) = (std::collections::BTreeSet::new(), 0, 0);
    for f in 0..400000 {
        for p in z.players.iter_mut() {
            p.hp = p.max_hp;
        }
        // (no core out: the players walk to its next point, a while after)
        if f % 300 == 0 && z.boss.as_ref().unwrap().kyvia_part(0).is_none() {
            if let Some(&at) = POINTS.get(points.len()) {
                for p in z.players.iter_mut() {
                    p.pos = [at[0] + 50.0, at[1], at[2]];
                }
            }
        }
        z.step();
        if f % 25 == 0 {
            for n in 0..6 {
                if n > 0 && f % 300 != 0 {
                    continue;
                }
                let Some((pos, code, _)) = z.boss.as_ref().unwrap().kyvia_part(n) else { continue };
                if n == 0 && code == 0xF {
                    ex_hits += 1;
                }
                for (pid, skill) in [(7, 1), (8, 213)] {
                    let pi = z.players.iter().position(|p| p.id == pid).unwrap();
                    z.players[pi].pos = [pos[0], pos[1] - 100.0, pos[2]];
                    z.player_hit_part(pid, n, skill);
                }
            }
        }
        for e in z.take_events() {
            if std::env::var_os("IMOQ_TEST_VERBOSE").is_some() {
                match &e {
                    Event::BossAct { act, .. } => eprintln!("{f}: act {act}"),
                    Event::BossSkill { id, by, .. } => eprintln!("{f}: spell {id} by {by}"),
                    Event::BossLeaf { n, what } => eprintln!("{f}: part {n} order {} value {}", what & 15, what >> 4),
                    Event::BossDrain { stream, .. } => eprintln!("{f}: scene {stream}"),
                    Event::BossHint { kind, a } => eprintln!("{f}: hint {kind} {a}"),
                    _ => {}
                }
            }
            match e {
                Event::BossAct { act, .. } => {
                    acts.insert(act);
                    last_act = act;
                }
                Event::BossLeaf { n, what } => *orders.entry((n, what & 15)).or_insert(0) += 1,
                Event::BossSkill { id, .. } => {
                    spells.insert(id);
                }
                Event::BossDrain { stream, .. } => *scenes.entry(stream).or_insert(0) += 1,
                Event::BossHint { kind: boss::hint::THUNDER, a } => {
                    thunders.insert(a);
                }
                Event::BossHint { kind: boss::hint::KYVIA_POINT, a } => points.push(a),
                Event::Hit { by: Who::Enemy(zone_boss::BOSS), to: Who::Player(_), dmg, .. } => {
                    hits_in.insert(last_act);
                    if last_act == 21 && dmg >= 400 {
                        strikes += 1;
                    }
                }
                Event::BossGone => gone_at = Some(f),
                _ => {}
            }
        }
        if gone_at.is_some() {
            break;
        }
    }
    eprintln!("Kyvia 4: points {points:?}, thunders {thunders:?}, acts {acts:?}, hits in acts {hits_in:?}, part orders {orders:?}, spells {spells:?}, scenes {scenes:?}, {strikes} Hell's Gate blows, {ex_hits} hits on its last form; gone at {gone_at:?}");
    assert_eq!(points, vec![0, 1, 2, 3], "its four points in turn");
    assert_eq!(orders.get(&(0, boss::kyvia_order::ENTER)), Some(&5), "a core at three points, its last form's, and again risen");
    for a in [3, 6, 20, 21, 23, 4, 22, 24, 14] {
        assert!(acts.contains(&a), "act {a}: {acts:?}");
    }
    for a in [3, 6, 20, 4, 22] {
        assert!(hits_in.contains(&a), "its hits in act {a}: {hits_in:?}");
    }
    assert!(strikes >= 2, "Hell's Gate's blows");
    assert_eq!(thunders, [0, 1, 2].into_iter().collect(), "every strength");
    assert!(scenes.get(&0x6F).is_some_and(|n| *n >= 2) && scenes.get(&0x55) == Some(&2), "BIG Megid Flame's and its rebirth's scenes: {scenes:?}");
    assert!(spells.iter().any(|s| (0x9C..=0xA2).contains(s)), "its last form's spells: {spells:?}");
    assert!(ex_hits > 0);
    gone_at.expect("it died and went");
}


#[test]
fn event_boxes_hold_their_own_items() {
    // Putrid Hot-blooded Scaffold (event area 31): a remedy in a box on each floor (G22), named
    // by edit code; the item tables give the key items 15:54-57
    let mut t = (*tables()).clone();
    // (made-up rows: the lookup finds a row by its code, the category by the code's letter)
    t.items[5] = (0..58).map(|i| imoq_data::Item { name: Some(format!("key {i}")), code: Some(format!("E{i:03}")), ..Default::default() }).collect();
    t.items[0] = (0..3).map(|i| imoq_data::Item { code: Some(format!("R{i:03}")), ..Default::default() }).collect();
    let e = crate::dungeon::edit_dungeon(31, 0).unwrap();
    let d = crate::dungeon::Dungeon::event(&t.world, e, 0, 1, 2);
    let mut got: Vec<(usize, String)> = d
        .gims
        .iter()
        .filter(|g| g.item != 0)
        .map(|g| (g.floor, g.item.to_be_bytes().iter().map(|&b| b as char).collect()))
        .collect();
    got.sort();
    assert_eq!(got, [(0, "E054".to_string()), (1, "E055".into()), (2, "E056".into()), (3, "E057".into())]);
    {
        let (code, name) = t.item_by_edit_code(d.gims.iter().find(|g| g.floor == 0 && g.item != 0).unwrap().item).unwrap();
        assert_eq!(code, 15 << 16 | 54, "{name}");
        assert!(t.item_by_edit_code(u32::from_be_bytes(*b"E999")).is_none());
        assert_eq!(t.item_by_edit_code(u32::from_be_bytes(*b"R001")).unwrap().0, 10 << 16 | 1);
    }
    assert_eq!(crate::dungeon::room_item_code(0x45 << 16 | 123), u32::from_be_bytes(*b"E123"));
}

/// Struck again and again while held, beside the player: the enemy's swings at them.
fn swings_when_struck_while_held(scene: bool) -> usize {
    let t = tables();
    let mut z = Zone::new(t.clone(), 3);
    z.add_player(player(&t, [80.0, 0.0, 0.0]));
    let e = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    z.enemies[0].max_hp = 1_000_000;
    z.enemies[0].hp = 1_000_000;
    z.players[0].hp = 1_000_000;
    z.players[0].max_hp = 1_000_000;
    z.take_events();
    let (mut swings, mut landed) = (0, 0);
    for f in 0..(60 * FRAMES_PER_SECOND) {
        assert!(z.player_hold(7, e, scene), "scene {scene}: hold refused at frame {f}");
        if f % 20 == 0 {
            z.player_hit(7, e, 1);
        }
        z.step();
        let max = z.enemies[0].max_hp;
        z.enemies[0].hp = max; // (struck, never killed)
        for ev in z.take_events() {
            match ev {
                Event::Hit { by: Who::Enemy(_), .. } => swings += 1,
                Event::Hit { by: Who::Player(_), dmg, .. } if dmg > 0 => landed += 1,
                _ => {}
            }
        }
    }
    assert!(landed > 20, "the player's hits landed ({landed})");
    swings
}

#[test]
fn a_scene_held_enemy_never_hits_back() {
    // Orca's lesson (the tutorial's Goblin): the game's thinks keep a held enemy still in a puppet
    // show (enemy.cpp: mycon->hold && eventMng->puppetShow), however often it's struck; a
    // skill's hold outside one lets it hit back.
    assert_eq!(swings_when_struck_while_held(true), 0, "a scene's hold: no swing back");
    assert!(swings_when_struck_while_held(false) > 0, "a skill's hold: it hits back, as in the game");
}

#[test]
fn a_held_enemy_neither_moves_nor_hits() {
    // (gap 3, G3: Orca's lesson holds the tutorial's Goblin, EntryAffect 5 each frame)
    let t = tables();
    let mut z = Zone::new(t.clone(), 1);
    z.add_player(player(&t, [400.0, 0.0, 0.0]));
    let e = z.spawn(0, [0.0, 0.0, 0.0], 0.0).unwrap();
    z.take_events();
    let start = z.enemies[0].pos;
    let mut hits = 0;
    for _ in 0..(10 * FRAMES_PER_SECOND) {
        assert!(z.player_hold(7, e, true));
        z.step();
        hits += z.take_events().iter().filter(|ev| matches!(ev, Event::Hit { by: Who::Enemy(_), .. })).count();
    }
    assert_eq!(hits, 0, "held: no swing");
    assert!(dist2d(z.enemies[0].pos, start) < 1.0, "held: still where it was");
    // let go, it comes and hits
    for _ in 0..(10 * FRAMES_PER_SECOND) {
        z.step();
        hits += z.take_events().iter().filter(|ev| matches!(ev, Event::Hit { by: Who::Enemy(_), .. })).count();
    }
    assert!(hits > 0);
    // far beyond any skill's reach: refused
    z.players[0].pos = [90000.0, 0.0, 0.0];
    assert!(!z.player_hold(7, e, true));
}
