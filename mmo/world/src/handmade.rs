//! Hand-made event maps (milestone 7e2b): the event areas whose field is no keyword field but an
//! archive's static models (world_man.cpp `eventAreaCCS`, the `EVENTAREA0x` classes in
//! area0x.cpp). Each class makes a `STATICMODEL` for every row of its model table, and a model's
//! hit mesh stays where the archive has it (the constructor never sets a hit matrix): the map's
//! walls and floors are those meshes as they are. The boss stages (areas 1-12, `EVENTAREAB0`,
//! `EVENTAREAB8`) move theirs, and are 7f's.

use crate::collide::{Mesh, Model, Terrain};
use imoq_data::world::{HitMesh, WorldTables};
use std::sync::Arc;

/// An event area's static models in `block` (the two-part areas, 15 and 16, change map in
/// block 1), as its class's model table lists them; None for an area not hand-made here.
pub fn map_models(code: i32, block: i32) -> Option<&'static [&'static str]> {
    Some(match (code, block > 0) {
        // EVENTAREA01 (se1_1)
        (13, _) => &["MDL_se1_1fl1", "MDL_se1_1o_1", "MDL_se1_1o_2", "MDL_se1_1o_3", "MDL_se1_1o_4", "MDL_se1_1o_5", "MDL_se11obj2"],
        // EVENTAREA02 (se1_2): EA_MODELTABLE02, inside EA_MODELTABLE0202
        (15, false) => &["MDL_se1_2fl1_1", "MDL_se1_2ob1_1", "MDL_se1_2mou1", "MDL_se1_2ob2_1"],
        (15, true) => &["MDL_se1_2fl1_2", "MDL_se1_2ob1_2", "MDL_se1_2ob1_3", "MDL_se1_2do2_1", "MDL_se1_2do2_2", "MDL_se1_2ob1_4", "MDL_se1_2ob1_5"],
        // EVENTAREA07 (se1_7_1): EA_MODELTABLE07, inside EA_MODELTABLE0702
        (16, false) => &["MDL_se1_7ob1_1", "MDL_se1_7ob1_2", "MDL_se1_7ob1_3", "MDL_se1_7ob1_4", "MDL_se1_7ob2_1", "MDL_se1_7ob2_2", "MDL_se1_7ob2_3", "MDL_se1_7ob2_4"],
        (16, true) => &["MDL_se1_7fl1_2", "MDL_se1_7ob1_5"],
        // EVENTAREA03 (se2_1)
        (43, _) => &["MDL_se2_1fl1", "MDL_se2_1ba1"],
        // EVENTAREA04 (se2_6)
        (66, _) => &["MDL_se2_6f01", "MDL_se2_6f01b", "MDL_se2_6f04", "MDL_se2_6f05", "MDL_se2_6f06", "MDL_se2_6f07", "MDL_se2_6f09", "MDL_se2_6o01", "MDL_se2_6o02", "MDL_se2_6o03", "MDL_se2_6o04"],
        // EVENTAREA05 (se2_6)
        (67, _) => &["MDL_se2_6_2f01", "MDL_se2_6_2f02", "MDL_se2_6_2f03", "MDL_se2_6_2f04", "MDL_se2_6_2f05", "MDL_se2_6_2ob1", "MDL_se2_6_2ob2", "MDL_se2_6_2ob3", "MDL_se2_6_2ob5"],
        // EVENTAREA06 (se3_5_1)
        (91, _) => &["MDL_se3_5fl1", "MDL_se3_5ob1", "MDL_se3_5ob2"],
        _ => return None,
    })
}

/// Whether the area's map changes with the block (so the server's walls follow its players).
pub fn has_blocks(code: i32) -> bool {
    code == 15 || code == 16
}

/// The map's walls and floors in `block`: its models' hit meshes where the archive has them (no
/// heightmap; it doesn't wrap). Most models have none (their archives hold a hit mesh for a
/// few: floors and walls; elsewhere the ground is flat): those are counted in the second value.
pub fn terrain(t: &WorldTables, code: i32, block: i32) -> Option<(Terrain, usize)> {
    let names = map_models(code, block)?;
    let mut models = Vec::new();
    let mut without = 0;
    for n in names {
        match t.map_hits.get(*n) {
            Some(h) => models.push(Model { mesh: Arc::new(Mesh::new(h.as_ref() as &HitMesh)), pos: [0.0; 3] }),
            None => without += 1,
        }
    }
    Some((Terrain::floor(models), without))
}
