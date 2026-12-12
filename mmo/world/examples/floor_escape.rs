//! Milestone 6c: do enemies stay on a dungeon floor's floors? A player stands in a room (or walks
//! round its circle), enemies of the given kinds come out of its circle (else its middle), and every step that ends
//! with no floor under an enemy is reported with where it came from.
//!
//! cargo run -q --release -p imoq_world --example floor_escape -- <unpacked base> <server> <volume> A,B,C ROOM KIND,KIND,...

use std::sync::Arc;

use imoq_data::{Attribute, BattleAbility, Element};
use imoq_world::collide::{ENEMIES, FLOOR, WALL};
use imoq_world::dungeon::Dungeon;
use imoq_world::fieldgen::FieldCode;
use imoq_data::stats::Gear;
use imoq_world::{Player, Zone};

fn main() {
    let a: Vec<String> = std::env::args().skip(1).collect();
    let t = Arc::new(imoq_data::Tables::load(std::path::Path::new(&a[0]), &[]).expect("tables"));
    let server: i32 = a[1].parse().unwrap();
    let volume: i32 = a[2].parse().unwrap();
    let n: Vec<i32> = a[3].split(',').map(|x| x.parse().unwrap()).collect();
    let room: usize = a[4].parse().unwrap();
    let kinds: Vec<i32> = a[5].split(',').map(|x| x.parse().unwrap()).collect();
    let code = FieldCode::generate(&t.world, [n[0], n[1], n[2]], server).expect("field");
    let d = Dungeon::generate(&t.world, &code, 0, volume).expect("dungeon");
    let terr = Arc::new(d.floor_terrain(&t.world, 0));
    // round the room's circle, where a portal opens (else its centre)
    let centre = d.floors[0].rooms[room].as_ref().expect("room").pos;
    let c = d.gims.iter().find(|g| g.floor == 0 && g.room == room && g.kind == imoq_world::dungeon::GimKind::Circle).map_or(centre, |g| [g.pos[0], g.pos[1]]);
    let no_floor = |p: [f32; 3]| terr.land([p[0], p[1], p[2] + 50.0], ENEMIES | FLOOR) == p[2] + 50.0;
    let elm = Element {
        battle_ability: BattleAbility { p_atk: 60, p_def: 200, p_hit: 200, p_eva: 0, m_atk: 20, m_def: 200, m_hit: 100, m_eva: 0 },
        attribute: Attribute::default(),
        ..Default::default()
    };
    if let Ok(file) = std::env::var("SAMPLES") {
        // IMOQ_TEST_HITDUMP's samples (x y z0 ze zp wall bx by sd offx offy): the game's answers
        // beside the server's
        let (mut same, mut n) = (0, 0);
        for l in std::fs::read_to_string(file).unwrap().lines() {
            let v: Vec<f32> = l.split(' ').map(|x| x.parse().unwrap()).collect();
            let ze = terr.land([v[0], v[1], v[2]], ENEMIES | FLOOR);
            let wd = terr.line([v[0], v[1], v[2] + 100.0], [v[6], v[7], v[2] + 100.0], ENEMIES | WALL).map_or(-1.0, |c| ((c.point[0] - v[0]).powi(2) + (c.point[1] - v[1]).powi(2)).sqrt());
            let sd = terr.sphere([v[0], v[1], v[2] + 100.0], 150.0, ENEMIES | WALL);
            let ok = (ze - v[3]).abs() < 1.0 && (wd - v[5]).abs() < 2.0 && sd.is_some() == (v[8] > 0.0);
            n += 1;
            if ok {
                same += 1;
            } else {
                println!("at {:.0},{:.0},{:.0}: ground game {:.1} server {ze:.1}; wall east game {:.1} server {wd:.1}; sphere game {} ({:.0},{:.0}) server {:?}", v[0], v[1], v[2], v[3], v[5], v[8], v[9], v[10], sd);
            }
        }
        println!("{same} of {n} the same");
        return;
    }
    if std::env::var_os("SWEEP").is_some() {
        // the east arm's two sides and the north arm's two sides, relative to the room's centre
        let sides: [(&str, [f32; 2], [f32; 2], [f32; 2]); 4] = [
            ("east arm y+600", [0.0, 600.0], [1.0, 0.0], [0.0, 1.0]),
            ("east arm y-600", [0.0, -600.0], [1.0, 0.0], [0.0, -1.0]),
            ("north arm x-600", [-600.0, 0.0], [0.0, 1.0], [-1.0, 0.0]),
            ("north arm x+600", [600.0, 0.0], [0.0, 1.0], [1.0, 0.0]),
        ];
        for (label, o, along, out) in sides {
            let mut line = String::new();
            for k in 0..=50 {
                let s = k as f32 * 50.0;
                let p = [c[0] + o[0] + along[0] * s, c[1] + o[1] + along[1] * s];
                let a = [p[0] - out[0] * 200.0, p[1] - out[1] * 200.0, 60.0];
                let b = [p[0] + out[0] * 200.0, p[1] + out[1] * 200.0, 60.0];
                line += match (terr.line(a, b, ENEMIES | WALL).is_some(), terr.line(b, a, ENEMIES | WALL).is_some()) {
                    (true, true) => "X",
                    (true, false) => "|",
                    (false, true) => "b",
                    _ => ".",
                };
            }
            println!("{label:16} 0..2500 by 50: {line}");
        }
        return;
    }
    if let Ok(pr) = std::env::var("PROBE") {
        // PROBE=x0,y0,x1,y1: line tests along it at heights 0..400, each way, any mask
        let v: Vec<f32> = pr.split(',').map(|x| x.parse().unwrap()).collect();
        for h in [5.0f32, 30.0, 60.0, 100.0, 150.0, 200.0, 300.0, 400.0] {
            let fw = terr.line([v[0], v[1], h], [v[2], v[3], h], ENEMIES | WALL);
            let bw = terr.line([v[2], v[3], h], [v[0], v[1], h], ENEMIES | WALL);
            let f = |c: Option<imoq_world::collide::Contact>| c.map(|c| format!("{:.0},{:.0},{:.0} attr {:08x} n {:.2},{:.2},{:.2}", c.point[0], c.point[1], c.point[2], c.attr, c.nv[0], c.nv[1], c.nv[2]));
            println!("height {h}: forward {:?}; back {:?}", f(fw), f(bw));
        }
        for &k in &kinds {
            let e = t.enemy(k).unwrap();
            println!("kind {k}: width {} height {}", e.param.base.width, e.param.base.height);
        }
        return;
    }
    let mut z = Zone::new(t.clone(), 3);
    z.terrain = Some(terr.clone());
    z.add_player(Player::new(&t, 7, [c[0], c[1], 0.0], 50, 99999, 50, elm, Gear::default()));
    for (i, &k) in kinds.iter().enumerate() {
        let ang = i as f32 * std::f32::consts::TAU / kinds.len() as f32;
        z.spawn(k, [c[0] + 300.0 * ang.cos(), c[1] + 300.0 * ang.sin(), 0.0], ang).expect("kind");
    }
    let walk = std::env::var_os("WALK").is_some();
    let mut reported = 0;
    for f in 0..(60 * 60 * 3) {
        if walk {
            let ang = f as f32 / 200.0;
            z.move_player(7, [c[0] + 400.0 * ang.cos(), c[1] + 400.0 * ang.sin(), 0.0], ang);
        }
        let before: Vec<[f32; 3]> = z.enemies.iter().map(|e| e.pos).collect();
        z.step();
        z.take_events();
        for (i, e) in z.enemies.iter().enumerate() {
            let Some(&b) = before.get(i) else { continue };
            if no_floor(e.pos) && !no_floor(b) && reported < 12 {
                reported += 1;
                let wall = terr.line([b[0], b[1], b[2] + e.table.param.base.height / 2.0], [e.pos[0], e.pos[1], e.pos[2] + e.table.param.base.height / 2.0], ENEMIES | WALL);
                println!(
                    "frame {f}: enemy {} kind {} act {} from {:.0},{:.0},{:.0} to {:.0},{:.0},{:.0} (moved {:.0}; speed {:.1}; wall on the step {:?})",
                    e.id,
                    e.kind,
                    e.act,
                    b[0],
                    b[1],
                    b[2],
                    e.pos[0],
                    e.pos[1],
                    e.pos[2],
                    ((e.pos[0] - b[0]).powi(2) + (e.pos[1] - b[1]).powi(2)).sqrt(),
                    e.speed,
                    wall.map(|w| [w.point[0], w.point[1], w.point[2]])
                );
            }
        }
    }
    let out: Vec<String> = z.enemies.iter().map(|e| format!("{}:k{} {:.0},{:.0},{:.0}{}", e.id, e.kind, e.pos[0], e.pos[1], e.pos[2], if no_floor(e.pos) { " (no floor)" } else { "" })).collect();
    println!("after 3 minutes: {}", out.join(" "));
}
