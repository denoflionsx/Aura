//! A field's walls and floors as the game tests them (docs/mmo-server.md, milestone 4d): the
//! placed objects' hit meshes (libhit.cpp: `collisionLM`, `collisionQM`, `ccModelHitCheckQ`) over
//! the heightmap (`ccLandHitCheck`, hit.cpp).
//!
//! Every placed object carries its own copy of its rows' hit meshes at its centre, unturned
//! (fobject.cpp; a field object's hit is entered with type 0, so tests only take the translation
//! off). The game keeps each object at the copy of the field nearest the player; here a test
//! takes each object at the copy nearest the point tested.

use crate::layout::{Layout, CHIPS, CHIP_UNITS, SIZE};
use imoq_data::world::{FieldObjects, HitMesh};
use std::collections::HashMap;
use std::sync::Arc;

/// Floor, wall and ceiling bits the loader puts on each triangle (`ccSetHitData`).
pub const FLOOR: u32 = 0x2000_0000;
pub const WALL: u32 = 0x4000_0000;
pub const CEILING: u32 = 0x8000_0000;
/// Whom a triangle stops (its low bits): 1 players, 2 enemies.
pub const PLAYERS: u32 = 1;
pub const ENEMIES: u32 = 2;

type V3 = [f32; 3];

fn sub(a: V3, b: V3) -> V3 {
    [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
}
fn add(a: V3, b: V3) -> V3 {
    [a[0] + b[0], a[1] + b[1], a[2] + b[2]]
}
fn scale(a: V3, s: f32) -> V3 {
    [a[0] * s, a[1] * s, a[2] * s]
}
fn dot(a: V3, b: V3) -> f32 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}
fn cross(a: V3, b: V3) -> V3 {
    [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
}
/// `sceVu0Normalize` (a zero vector stays zero here rather than turning NaN).
fn normalize(a: V3) -> V3 {
    let l = dot(a, a).sqrt();
    if l > 0.0 {
        scale(a, 1.0 / l)
    } else {
        a
    }
}

/// One triangle as `ccSetHitData` prepares it (`HIT_POLYGON`).
#[derive(Clone, Debug)]
pub struct Poly {
    pub min: V3,
    pub max: V3,
    pub attr: u32,
    pub d: f32,
    pub vp: [V3; 3],
    pub nv: V3,
    pub dv: [V3; 3],
    pub dvs: [f32; 3],
}

impl Poly {
    pub fn new(v: [V3; 3], raw: u32) -> Poly {
        let mut min = v[0];
        let mut max = v[0];
        for p in &v[1..] {
            for k in 0..3 {
                min[k] = min[k].min(p[k]);
                max[k] = max[k].max(p[k]);
            }
        }
        let nv = normalize(cross(sub(v[1], v[0]), sub(v[2], v[0])));
        // the normal's elevation as a 16-bit angle (0x4000: straight up)
        let flat = (nv[0] * nv[0] + nv[1] * nv[1]).sqrt();
        let e = (32768.0f32 * (std::f32::consts::PI + nv[2].atan2(flat))) / std::f32::consts::PI - 32768.0;
        let e = (e as i32) as u16;
        let class = if e > 0x1C00 && e < 0x6400 {
            FLOOR
        } else if e > 0xA000 && e < 0xE000 {
            CEILING
        } else {
            WALL
        };
        let mut dv = [[0.0; 3]; 3];
        let mut dvs = [0.0; 3];
        for (i, (a, b)) in [(0, 1), (1, 2), (2, 0)].into_iter().enumerate() {
            let e = sub(v[b], v[a]);
            dvs[i] = dot(e, e).sqrt();
            dv[i] = normalize(e);
        }
        Poly { min, max, attr: (raw & 0x1FFF_FFFF) | class, d: -dot(nv, v[0]), vp: v, nv, dv, dvs }
    }
}

/// A hit mesh ready to test (`HIT_MODEL`: one object, its bounds).
#[derive(Clone, Debug)]
pub struct Mesh {
    pub name: String,
    pub min: V3,
    pub max: V3,
    pub polys: Vec<Poly>,
}

impl Mesh {
    pub fn new(m: &HitMesh) -> Mesh {
        let polys: Vec<Poly> = m.tris.iter().map(|(v, a)| Poly::new(*v, *a)).collect();
        let mut min = [f32::MAX; 3];
        let mut max = [f32::MIN; 3];
        for p in &polys {
            for k in 0..3 {
                min[k] = min[k].min(p.min[k]);
                max[k] = max[k].max(p.max[k]);
            }
        }
        Mesh { name: m.name.clone(), min, max, polys }
    }
}

/// A placed object's hit: a mesh at a point.
#[derive(Clone, Debug)]
pub struct Model {
    pub mesh: Arc<Mesh>,
    pub pos: V3,
}

/// A hit `collisionLM` or `collisionQM` found (`HIT_RESULT`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Contact {
    pub dist: f32,
    /// The point touched, in the world.
    pub point: V3,
    /// The face's normal.
    pub nv: V3,
    pub attr: u32,
}

fn boxes_meet(amin: V3, amax: V3, bmin: V3, bmax: V3) -> bool {
    amin[0] <= bmax[0] && amax[0] >= bmin[0] && amin[1] <= bmax[1] && amax[1] >= bmin[1] && amin[2] <= bmax[2] && amax[2] >= bmin[2]
}

/// `(mask & attr) == mask`: maskType 1, every bit asked for.
fn takes(mask: u32, attr: u32) -> bool {
    mask & attr == mask
}

/// `collisionLM`: a segment from `sp` to `ep` (the model's own space) against one mesh. Faces
/// are one-sided: the start must be in front (or on it) and the end behind or on it.
fn line_mesh(sp: V3, ep: V3, mask: u32, mesh: &Mesh, at: V3, out: &mut Vec<Contact>) {
    let (lmin, lmax) = ([sp[0].min(ep[0]), sp[1].min(ep[1]), sp[2].min(ep[2])], [sp[0].max(ep[0]), sp[1].max(ep[1]), sp[2].max(ep[2])]);
    if !boxes_meet(lmin, lmax, mesh.min, mesh.max) {
        return;
    }
    let dv = normalize(sub(ep, sp));
    for p in &mesh.polys {
        if !takes(mask, p.attr) || !boxes_meet(lmin, lmax, p.min, p.max) {
            continue;
        }
        let ds = p.d + dot(p.nv, sp);
        let de = p.d + dot(p.nv, ep);
        if ds < 0.0 || !(de <= 0.0) {
            continue;
        }
        let den = dot(p.nv, dv);
        if den == 0.0 {
            continue;
        }
        if (0..3).any(|i| dot(cross(p.dv[i], dv), sub(sp, p.vp[i])) < -0.001) {
            continue;
        }
        // (`sceVu0DivVector` multiplies by the reciprocal)
        let tv = scale(scale(dv, -ds), 1.0 / den);
        out.push(Contact { dist: dot(tv, tv).sqrt(), point: add(add(sp, tv), at), nv: p.nv, attr: p.attr });
    }
}

/// `collisionQM`: a sphere at `cp` (the model's own space) against one mesh: the face itself
/// (step 1), else the nearest edge (step 2), else the nearest corner (step 3). One-sided too.
fn sphere_mesh(cp: V3, r: f32, mask: u32, mesh: &Mesh, at: V3, out: &mut Vec<Contact>) {
    let (qmin, qmax) = ([cp[0] - r, cp[1] - r, cp[2] - r], [cp[0] + r, cp[1] + r, cp[2] + r]);
    if !boxes_meet(qmin, qmax, mesh.min, mesh.max) {
        return;
    }
    let r2 = r * r;
    for p in &mesh.polys {
        if !takes(mask, p.attr) || !boxes_meet(qmin, qmax, p.min, p.max) {
            continue;
        }
        let ds = p.d + dot(p.nv, cp);
        if ds < 0.0 {
            continue;
        }
        let mut hp = [0.0f32; 3];
        let mut dist = 0.0f32;
        let mut ev = 0;
        if ds != 0.0 {
            if !(ds <= r) {
                continue;
            }
            dist = ds;
            let qv = scale(p.nv, -ds);
            let inside = (0..3).all(|i| !(dot(cross(p.dv[i], qv), normalize(sub(cp, p.vp[i]))) < -0.001));
            if inside {
                out.push(Contact { dist, point: add(add(cp, qv), at), nv: world_normal(p.nv, at), attr: p.attr });
                continue;
            }
        }
        // step 2: the edges (the game's order and ties)
        let mut done = false;
        for i in 0..3 {
            if p.dv[i] == [0.0; 3] {
                continue;
            }
            let t = dot(p.dv[i], cp) - dot(p.vp[i], p.dv[i]);
            if !(t >= 0.0 && t <= p.dvs[i]) {
                continue;
            }
            let e = add(scale(p.dv[i], t), p.vp[i]);
            let tv = sub(e, cp);
            let de = dot(tv, tv);
            if de > r2 {
                continue;
            }
            let de = de.sqrt();
            match i {
                0 => {
                    hp = e;
                    dist = de;
                    ev = 1;
                }
                1 => {
                    if ev == 0 || de <= dist {
                        hp = e;
                        dist = de;
                        ev = 2;
                    }
                }
                _ => {
                    if !(ev != 0 && !(de <= dist)) {
                        hp = e;
                        dist = de;
                        ev = 3;
                    }
                    done = true;
                }
            }
        }
        if !done && ev == 0 {
            // step 3: the corners
            for (i, v) in p.vp.iter().enumerate() {
                let tv = sub(*v, cp);
                let de = dot(tv, tv);
                if i < 2 {
                    if de <= r2 {
                        let de = de.sqrt();
                        if ev == 0 || de <= dist {
                            dist = de;
                            hp = *v;
                            ev = i + 1;
                        }
                    }
                } else {
                    if de > r2 && ev == 0 {
                        break;
                    }
                    let de = de.sqrt();
                    if ev == 0 || de <= dist {
                        dist = de;
                        hp = *v;
                        ev = 3;
                    }
                }
            }
            if ev == 0 {
                continue;
            }
        }
        out.push(Contact { dist, point: add(hp, at), nv: world_normal(p.nv, at), attr: p.attr });
    }
}

/// The face's normal as the game carries it into the world (`rm * nv - rm[3]`, normalized):
/// through the object's translation and back, which rounds its small parts in 32-bit floats.
fn world_normal(nv: V3, at: V3) -> V3 {
    let t = std::hint::black_box(add(nv, at));
    normalize(sub(t, at))
}

/// `ccHitResultGrouping` then `ccModelHitCheckQ`'s sum: of the first 32 contacts, those with the
/// same face normal count once (the nearest), each pushing out along its normal by how far the
/// sphere sinks in, flat (z 0).
fn push_of(hits: &[Contact], r: f32) -> V3 {
    let n = hits.len().min(32);
    let mut group: Vec<i64> = vec![-1; n];
    if n == 1 {
        group[0] = 0;
    } else {
        for i in 0..n.saturating_sub(1) {
            if group[i] == -1 {
                group[i] = i as i64;
                for j in i + 1..n {
                    if group[j] == -1 {
                        let t = sub(hits[i].nv, hits[j].nv);
                        if dot(t, t) < 0.000001 {
                            group[j] = i as i64;
                        }
                    }
                }
            }
        }
        if n > 0 && group[n - 1] == -1 {
            group[n - 1] = n as i64 - 1;
        }
        for i in 0..n.saturating_sub(1) {
            if group[i] == i as i64 {
                let mut k = i;
                for j in i + 1..n {
                    if group[k] == group[j] {
                        if hits[k].dist > hits[j].dist {
                            group[k] = -1;
                            k = j;
                        } else {
                            group[j] = -1;
                        }
                    }
                }
            }
        }
    }
    let mut off = [0.0f32; 3];
    for (i, h) in hits.iter().enumerate() {
        // (past the 32nd the game reads a stale mark: counted here)
        if i >= n || group[i] != -1 {
            let t = scale(h.nv, r - h.dist);
            off[0] += t[0];
            off[1] += t[1];
        }
    }
    off
}

/// A field's ground and objects, for movement.
#[derive(Clone, Debug, Default)]
pub struct Terrain {
    pub heights: Vec<f32>,
    pub hidden: Vec<u8>,
    pub models: Vec<Model>,
    /// The models whose bounds reach each chip, `[x * CHIPS + y]` (a dungeon floor's, which is
    /// larger than a field, fold onto the same chips).
    cells: Vec<Vec<u32>>,
    /// A field's: it wraps at its edges. A dungeon floor's doesn't (and has no heightmap).
    pub wraps: bool,
}

impl Terrain {
    /// The layout's heightmap and its objects' hit meshes (`hacked` 2: the hacked archive's).
    pub fn new(layout: &Layout, objects: &FieldObjects, hacked: u8) -> Terrain {
        let which = usize::from(hacked == 2);
        let mut meshes: HashMap<*const HitMesh, Arc<Mesh>> = HashMap::new();
        let mut models = Vec::new();
        for p in &layout.objects {
            let table = match p.ty {
                0 => &objects.enter,
                1 => &objects.key,
                2 => &objects.sub,
                3 => &objects.base,
                4 => &objects.tree,
                _ => &objects.lake,
            };
            let Some(row) = table.get(p.idx) else { continue };
            for h in &row.hits[which] {
                let mesh = meshes.entry(Arc::as_ptr(h)).or_insert_with(|| Arc::new(Mesh::new(h))).clone();
                models.push(Model { mesh, pos: p.pos });
            }
        }
        Terrain::from_models(layout.heights.clone(), layout.hidden.clone(), models)
    }

    pub fn from_models(heights: Vec<f32>, hidden: Vec<u8>, models: Vec<Model>) -> Terrain {
        let mut cells = vec![Vec::new(); CHIPS * CHIPS];
        for (i, m) in models.iter().enumerate() {
            for (x, y) in chips_under(add(m.pos, m.mesh.min), add(m.pos, m.mesh.max)) {
                let c = &mut cells[x * CHIPS + y];
                if !c.contains(&(i as u32)) {
                    c.push(i as u32);
                }
            }
        }
        Terrain { heights, hidden, models, cells, wraps: true }
    }

    /// A dungeon floor's: its rooms' walls and floors, already placed (milestone 6c).
    pub fn floor(models: Vec<Model>) -> Terrain {
        Terrain { wraps: false, ..Terrain::from_models(Vec::new(), Vec::new(), models) }
    }

    /// The models near a box, each with its position in the copy nearest `to`.
    fn near(&self, min: V3, max: V3, to: V3) -> Vec<(usize, V3)> {
        let mut seen: Vec<usize> = Vec::new();
        for (x, y) in chips_under(min, max) {
            for &i in &self.cells[x * CHIPS + y] {
                if !seen.contains(&(i as usize)) {
                    seen.push(i as usize);
                }
            }
        }
        seen.sort_unstable();
        let wrap = if self.wraps { [SIZE, SIZE] } else { [0.0; 2] };
        seen.into_iter().map(|i| (i, crate::near_copy(wrap, self.models[i].pos, to))).collect()
    }

    /// `ccHitCheckLM2`: the nearest face a segment crosses from its front, if any.
    pub fn line(&self, sp: V3, ep: V3, mask: u32) -> Option<Contact> {
        let (min, max) = ([sp[0].min(ep[0]), sp[1].min(ep[1]), sp[2].min(ep[2])], [sp[0].max(ep[0]), sp[1].max(ep[1]), sp[2].max(ep[2])]);
        let mut hits = Vec::new();
        for (i, at) in self.near(min, max, sp) {
            line_mesh(sub(sp, at), sub(ep, at), mask, &self.models[i].mesh, at, &mut hits);
        }
        // setNearest: the last of the nearest
        let mut best: Option<Contact> = None;
        for h in hits {
            if best.is_none_or(|b| h.dist <= b.dist) {
                best = Some(h);
            }
        }
        best
    }

    /// `ccModelHitCheckQ`: how far a sphere is pushed out of the faces it sinks into (flat), or
    /// None when it touches none.
    pub fn sphere(&self, cp: V3, r: f32, mask: u32) -> Option<V3> {
        let mut hits = Vec::new();
        for (i, at) in self.near(sub(cp, [r; 3]), add(cp, [r; 3]), cp) {
            sphere_mesh(sub(cp, at), r, mask, &self.models[i].mesh, at, &mut hits);
        }
        (!hits.is_empty()).then(|| push_of(&hits, r))
    }

    /// `WORLD::GetHeight` in any copy of the field (-500 over a hidden chip).
    pub fn height(&self, x: f32, y: f32) -> f32 {
        if self.heights.is_empty() {
            return 0.0; // (a dungeon floor: its floors are meshes)
        }
        crate::layout::ground_at(&self.heights, &self.hidden, x.rem_euclid(SIZE), y.rem_euclid(SIZE))
    }

    /// `ccLandHitCheck` on a field: a ray from 105 above to 1000 below against the objects'
    /// floors, else the heightmap (and where that reads below 0, the height as it was).
    pub fn land(&self, pos: V3, mask: u32) -> f32 {
        if let Some(c) = self.line([pos[0], pos[1], pos[2] + 105.0], [pos[0], pos[1], pos[2] - 1000.0], mask) {
            return c.point[2];
        }
        if self.heights.is_empty() {
            return pos[2]; // (a dungeon floor: no floor under it, as the game's own test misses)
        }
        let z = self.height(pos[0], pos[1]);
        if z < 0.0 {
            pos[2]
        } else {
            z
        }
    }
}

/// The chips a box covers, wrapped into the field.
fn chips_under(min: V3, max: V3) -> Vec<(usize, usize)> {
    let span = |lo: f32, hi: f32| {
        let a = (lo / CHIP_UNITS).floor() as i64;
        let b = (hi / CHIP_UNITS).floor() as i64;
        let n = CHIPS as i64;
        let mut v: Vec<usize> = (a..=b.min(a + n - 1)).map(|c| c.rem_euclid(n) as usize).collect();
        v.dedup();
        v
    };
    let xs = span(min[0], max[0]);
    let ys = span(min[1], max[1]);
    xs.iter().flat_map(|&x| ys.iter().map(move |&y| (x, y))).collect()
}
