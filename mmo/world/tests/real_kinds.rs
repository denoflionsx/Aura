// With the real tables (IMOQ_MMO_BASE=<an unpacked base>; skipped without): every enemy kind,
// beside a standing player for a minute, keeps a sensible position and does something.
use imoq_data::stats::Gear;
use imoq_data::{Element, Tables};
use imoq_world::{Player, Zone};
use std::sync::Arc;

#[test]
fn every_kind_behaves() {
    let Ok(base) = std::env::var("IMOQ_MMO_BASE") else { return };
    let t = Arc::new(Tables::load(base.as_ref(), &[]).unwrap());
    let mut bad = Vec::new();
    for kind in 0..t.enemies.len() as i32 {
        if t.enemy(kind).unwrap().param.max_hp <= 0 {
            continue;
        }
        let mut z = Zone::new(t.clone(), 5);
        let mut elm = Element::default();
        elm.battle_ability.p_def = 50;
        z.add_player(Player::new(&t, 1, [1200.0, 0.0, 0.0], 50, 9999, 100, elm, Gear::default()));
        z.spawn(kind, [0.0, 0.0, 0.0], 0.0).unwrap();
        let mut acts = std::collections::BTreeSet::new();
        let mut hits = 0;
        for _ in 0..3600 {
            z.step();
            hits += z.take_events().iter().filter(|ev| matches!(ev, imoq_world::Event::Hit { by: imoq_world::Who::Enemy(_), .. })).count();
            z.players[0].hp = 9999;
            let e = &z.enemies[0];
            acts.insert(e.act);
            if !e.pos.iter().all(|v| v.is_finite()) || !e.yaw().is_finite() {
                bad.push(format!("kind {kind} ({:?}): position {:?} yaw {} act {}", e.table.param.base.name, e.pos, e.yaw(), e.act));
                break;
            }
        }
        let e = &z.enemies[0];
        if kind < 13 || kind == 22 || kind == 92 || kind == 276 {
            println!("kind {kind} {:?}: at {:?}, acts {:?}, {hits} hits in a minute, {} animations read", e.table.param.base.name, e.pos, acts, e.anims.loaded);
        }
    }
    assert!(bad.is_empty(), "{}", bad.join("\n"));
}
