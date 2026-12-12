//! Milestone 6c: a keyword dungeon's baked walls and floors, checked at each room's centre (the
//! floor under it, nothing pushing a body there) and just outside each room's walls.
//!
//! cargo run -q -p imoq_world --example floor_terrain_check -- <unpacked base> <server> <volume> A,B,C [x,y;x,y...]
//!
//! With points (floor 0): the floor under each, its room by the layout, and any wall between that
//! room's centre and it.

use imoq_world::collide::{ENEMIES, FLOOR, WALL};
use imoq_world::dungeon::{Dungeon, CELL_UNITS};
use imoq_world::fieldgen::FieldCode;

fn main() {
    let a: Vec<String> = std::env::args().skip(1).collect();
    let t = imoq_data::Tables::load(std::path::Path::new(&a[0]), &[]).expect("tables");
    let server: i32 = a[1].parse().unwrap();
    let volume: i32 = a[2].parse().unwrap();
    let n: Vec<i32> = a[3].split(',').map(|x| x.parse().unwrap()).collect();
    let code = FieldCode::generate(&t.world, [n[0], n[1], n[2]], server).expect("field");
    let d = Dungeon::generate(&t.world, &code, 0, volume).expect("dungeon");
    for (f, fl) in d.floors.iter().enumerate() {
        let terr = d.floor_terrain(&t.world, f);
        let tris: usize = terr.models.iter().map(|m| m.mesh.polys.len()).sum();
        println!("floor {f}: {} hit meshes, {tris} triangles", terr.models.len());
        if std::env::var_os("DOORS").is_some() && f == 0 {
            for m in terr.models.iter().filter(|m| m.mesh.name.contains("OBJ_0pae0")) {
                let wall: Vec<String> = m.mesh.polys.iter().filter(|p| p.attr & WALL != 0).map(|p| format!("n {:.2},{:.2}", p.nv[0], p.nv[1])).collect();
                println!("  {}: {:.0},{:.0},{:.0} to {:.0},{:.0},{:.0}; walls {}", m.mesh.name, m.mesh.min[0], m.mesh.min[1], m.mesh.min[2], m.mesh.max[0], m.mesh.max[1], m.mesh.max[2], wall.join(" "));
            }
        }
        for (r, room) in fl.rooms.iter().enumerate() {
            let Some(room) = room else { continue };
            let c = [room.pos[0], room.pos[1], 0.0];
            let land = terr.land([c[0], c[1], 50.0], ENEMIES | FLOOR);
            let push = terr.sphere([c[0], c[1], 60.0], 40.0, ENEMIES | WALL);
            // a step out of the room's footprint along +x, at body height: walls between?
            let half = CELL_UNITS * [4.0, 8.0, 16.0][room.size as usize] / 2.0;
            let wall = terr.line([c[0], c[1], 60.0], [c[0] + half + 300.0, c[1], 60.0], ENEMIES | WALL);
            println!(
                "  room {r} {} size {} at {:.0},{:.0}: floor {land:.1}, push {:?}, wall toward +x {}",
                room.model,
                room.size,
                c[0],
                c[1],
                push,
                wall.map_or("none (a door?)".to_string(), |w| format!("at {:.0} (normal {:.2},{:.2})", w.point[0] - c[0], w.nv[0], w.nv[1]))
            );
        }
        if f == 0 && a.len() > 4 {
            for p in a[4].split(';') {
                let v: Vec<f32> = p.split(',').map(|x| x.parse().unwrap()).collect();
                let land = terr.land([v[0], v[1], 50.0], ENEMIES | FLOOR);
                let room = d.room_at(0, [v[0], v[1], 0.0]);
                let wall = room.and_then(|r| fl.rooms[r].as_ref()).and_then(|rm| {
                    terr.line([rm.pos[0], rm.pos[1], 60.0], [v[0], v[1], 60.0], ENEMIES | WALL).map(|w| [w.point[0], w.point[1]])
                });
                println!("  point {:.0},{:.0}: floor {land:.1}, room {room:?}, wall from its centre {wall:?}", v[0], v[1]);
                if std::env::var_os("PROFILE").is_some() {
                    if let Some(rm) = room.and_then(|r| fl.rooms[r].as_ref()) {
                        let (c, n) = (rm.pos, 16);
                        let mut line = String::new();
                        for k in 0..=n {
                            let t = k as f32 / n as f32;
                            let q = [c[0] + (v[0] - c[0]) * t, c[1] + (v[1] - c[1]) * t, 50.0];
                            line += if terr.land(q, ENEMIES | FLOOR) == 50.0 { "." } else { "F" };
                        }
                        let back = terr.line([v[0], v[1], 60.0], [c[0], c[1], 60.0], ENEMIES | WALL).map(|w| [w.point[0], w.point[1]]);
                        println!("    floor along centre->point: {line}; wall from the point back {back:?}");
                    }
                }
            }
        }
    }
}
