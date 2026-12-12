//! The mmo server's layout of keyword dungeons, in the lines `IMOQ_TEST_DUNGEONTOUR` logs
//! (port/game/debug_tools.cpp), for tools/mmo_dungeon_check.py to compare (milestone 6a).
//!
//! cargo run -q -p imoq_world --example dungeon_dump -- <unpacked base> <server> <volume> A,B,C [A,B,C]...

use imoq_world::dungeon::{Dungeon, GimKind};
use imoq_world::fieldgen::FieldCode;

fn main() {
    let a: Vec<String> = std::env::args().skip(1).collect();
    if a.len() < 4 {
        eprintln!("usage: dungeon_dump <unpacked base> <server> <volume> A,B,C [A,B,C]...");
        std::process::exit(2);
    }
    let t = imoq_data::Tables::load(std::path::Path::new(&a[0]), &[]).unwrap_or_else(|e| panic!("tables: {e:?}"));
    let server: i32 = a[1].parse().expect("server");
    let volume: i32 = a[2].parse().expect("volume");
    let models: usize = t.world.dungeon_rooms.iter().map(|m| m.len()).sum();
    println!("# {} room lists, {models} room models", t.world.room_lists.len());
    for (i, w) in a[3..].iter().enumerate() {
        let n: Vec<i32> = w.split(',').filter_map(|x| x.parse().ok()).collect();
        println!("[dungeon] tour {i}: keywords {} {} {}", n[0], n[1], n[2]);
        let Some(code) = FieldCode::generate(&t.world, [n[0], n[1], n[2]], server) else {
            println!("[dungeon] no field");
            continue;
        };
        let Some(d) = Dungeon::generate(&t.world, &code, 0, volume) else {
            println!("[dungeon] no dungeon (event area {})", code.event_area);
            continue;
        };
        println!("[dungeon] made type {} floors {}", d.ty, d.floors.len());
        for (f, fl) in d.floors.iter().enumerate() {
            let s = |k: usize| fl.start[k].map_or("0.0 0.0 0.0 0.0000".to_string(), |(p, r)| format!("{:.1} {:.1} {:.1} {:.4}", p[0], p[1], p[2], r));
            println!("[dungeon] floor {f} up {} down {} start {} / {}", fl.up, fl.down.unwrap_or(15), s(0), s(1));
            for (r, room) in fl.rooms.iter().enumerate() {
                if let Some(room) = room {
                    let model = if d.statue == Some((f, r)) { "(statue)" } else { room.model.as_str() };
                    println!("[dungeon] room {f} {r} {model} {:.1} {:.1} {:.4} size {}", room.pos[0], room.pos[1], room.rot, room.size);
                }
            }
        }
        for g in &d.gims {
            let k = match g.kind {
                GimKind::Box => 0,
                GimKind::Circle => 1,
                GimKind::Statue => 2,
                GimKind::Forest(k) => k,
            };
            println!("[dungeon] gim {} {} {k} {:.1} {:.1} {:.1} {:.4}", g.floor, g.room, g.pos[0], g.pos[1], g.pos[2], g.dir);
        }
        println!("[dungeon] made done");
    }
}
