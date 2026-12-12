//! Milestone 6f: a dungeon floor's breakables' spots, per room, to set beside what the game puts
//! there (its `[loot] IMOQ_TEST_OPENBOX=2` lines or the overlay).
//!
//! cargo run -q --release -p imoq_world --example breaks_check -- <unpacked base> <server> <volume> A,B,C FLOOR

fn main() {
    let a: Vec<String> = std::env::args().skip(1).collect();
    let t = imoq_data::Tables::load(std::path::Path::new(&a[0]), &[]).expect("tables");
    let n: Vec<i32> = a[3].split(',').map(|x| x.parse().unwrap()).collect();
    let code = imoq_world::fieldgen::FieldCode::generate(&t.world, [n[0], n[1], n[2]], a[1].parse().unwrap()).expect("field");
    let d = imoq_world::dungeon::Dungeon::generate(&t.world, &code, 0, a[2].parse().unwrap()).expect("dungeon");
    let floor: usize = a[4].parse().unwrap();
    for b in d.breaks.iter().filter(|b| b.floor == floor) {
        println!("room {} at {:.0} {:.0} {:.0}", b.room, b.pos[0], b.pos[1], b.pos[2]);
    }
}
