//! A field's layout from its keywords, draw for draw as the game makes it (docs/mmo-server.md,
//! milestone 4b): `WORLD::Init` and `WORLD::Generate` (world.cpp), `FIELD` (field.cpp), the hills'
//! `FRACTAL2` (fractal.cpp), then `WORLD_MAN::EntryGimmick`'s `SetFood` and `SetMagicCircle`.
//!
//! Every `fieldrand` draw before the magic circles shifts where they go, so the effects drawn on
//! the way (snow, smoke, rain, fireflies, the town object) are counted too, without their looks.
//! What the server keeps: the heightmap, the occupied chips, the start point, the dungeon
//! entrance, the objects and the circle spots (portals and free enemy groups).

use crate::fieldgen::{FieldCode, FieldRand};
use imoq_data::world::{FieldObject, WorldTables};

/// Chips per side (`kFieldChipGrid`), world units per chip and per height quad.
pub const CHIPS: usize = 40;
pub const QUADS: usize = CHIPS * 2;
pub const CHIP_UNITS: f32 = 1200.0;
pub const QUAD_UNITS: f32 = CHIP_UNITS / 2.0;
/// The field's width and height (`FIELD::maxx`).
pub const SIZE: f32 = CHIPS as f32 * CHIP_UNITS;

/// What the player's story makes of a field's looks, which takes part in its draws: during or
/// after the crisis (`saveData->crisis`) and the hacked fields (`isHacked` 3) light fireflies;
/// a field hacked otherwise (`isHacked` 2) loads other models, with other food points.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Story {
    pub crisis: bool,
    /// `WORLD::isHacked`: 0, 2 or 3.
    pub hacked: u8,
    /// An event area's field (`game->field` set): every circle is a magic portal
    /// (`SetMagicCircle`), its draws the same.
    pub numbered: bool,
}

/// An object placed on the chip grid.
#[derive(Clone, Debug, PartialEq)]
pub struct Placed {
    /// The game's `FOBJECT` type: 0 the dungeon entrance, 1 key, 2 sub, 3 base, 4 tree, 7 lake.
    pub ty: u8,
    /// Its row in its table.
    pub idx: usize,
    pub chip: [usize; 2],
    pub w: usize,
    pub h: usize,
    /// Its centre (`wp`).
    pub pos: [f32; 3],
}

/// A magic circle spot: a portal, or (not a portal) a free enemy group.
#[derive(Clone, Debug, PartialEq)]
pub struct CircleSpot {
    pub pos: [f32; 3],
    pub portal: bool,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Layout {
    /// The generator's state after each stage (as IMOQ_TEST_FIELDDUMP marks it): stage, seed,
    /// draws since the layout was seeded.
    pub marks: Vec<(&'static str, u32, u32)>,
    /// Heights, `heights[x * QUADS + y]` (`FIELD::map`).
    pub heights: Vec<f32>,
    /// Occupied chips (`FIELD::check`), `[x * CHIPS + y]`.
    pub check: Vec<u8>,
    /// Hidden chips (`check3`: under an object, the ground reads -500).
    pub hidden: Vec<u8>,
    pub start: [f32; 3],
    pub dungeon: [f32; 3],
    pub objects: Vec<Placed>,
    pub circles: Vec<CircleSpot>,
}

/// `WORLD_MAN::GetWeather`: the field's weather from its background number.
pub fn weather_of(field_type: i32, bg: i32) -> i32 {
    match field_type {
        0..=3 => match bg {
            3 => 1,
            _ => 0,
        },
        4 | 7..=10 => match bg {
            3 => 1,
            4 | 5 => 2,
            6 | 7 => 3,
            _ => 0,
        },
        _ => {
            if bg <= 3 {
                4
            } else {
                5
            }
        }
    }
}

/// `WORLD_MAN::GetTime`: 0 day, 1 evening, 2 night.
pub fn time_of(field_type: i32, bg: i32) -> i32 {
    match field_type {
        4 | 7..=10 => match bg {
            0 | 3 | 4 | 6 => 0,
            1 => 1,
            _ => 2,
        },
        5 | 6 => match bg {
            0 | 3 | 4 => 0,
            1 => 1,
            _ => 2,
        },
        _ => match bg {
            0 | 3 => 0,
            1 => 1,
            _ => 2,
        },
    }
}

/// The field being made (`FIELD`): the heightmap and the chip grids.
struct Grid {
    map: Vec<f32>,
    check: Vec<u8>,
    hidden: Vec<u8>,
    mnt: Vec<u8>,
    /// The quads' corner heights as `InitQuad` last took them (`quad[i][j].pos[k][2]`).
    quad: Vec<[f32; 4]>,
}

fn c(x: usize, y: usize) -> usize {
    x * CHIPS + y
}

impl Grid {
    fn new() -> Grid {
        Grid { map: vec![0.0; QUADS * QUADS], check: vec![0; CHIPS * CHIPS], hidden: vec![0; CHIPS * CHIPS], mnt: vec![0; CHIPS * CHIPS], quad: vec![[0.0; 4]; QUADS * QUADS] }
    }

    /// `FIELD::GetHeight(int, int)`: one wrap each way (a negative one lands a quad short).
    fn height(&self, x: i32, y: i32) -> f32 {
        height_at(&self.map, x, y)
    }

    /// `FIELD::SetHeight`: wraps once, never below 0.
    fn set_height(&mut self, mut x: usize, mut y: usize, z: f32) {
        if x >= QUADS {
            x -= QUADS;
        }
        if y >= QUADS {
            y -= QUADS;
        }
        self.map[x * QUADS + y] = if z < 0.0 { 0.0 } else { z };
    }

    /// `CheckArea`: whether any chip of x..x2, y..y2 is taken.
    fn area_taken(&self, x: usize, y: usize, x2: usize, y2: usize) -> bool {
        (y..y2).any(|j| (x..x2).any(|i| self.check[c(i, j)] != 0))
    }

    /// `CheckMount`: whether any chip of x..x2, y..y2 is on a hill.
    fn on_hill(&self, x: usize, y: usize, x2: usize, y2: usize) -> bool {
        (y..y2).any(|j| (x..x2).any(|i| self.mnt[c(i, j)] != 0))
    }

    /// `CheckAreaHeight`: whether the ground under w x h chips varies by more than 64.
    fn uneven(&self, x: usize, y: usize, w: usize, h: usize) -> bool {
        let (mut min, mut max) = (65535.0f32, -65535.0f32);
        for j in y * 2..(y + h) * 2 {
            for i in x * 2..(x + w) * 2 {
                for z in self.quad[i * QUADS + j] {
                    if z > max {
                        max = z;
                    }
                    if z < min {
                        min = z;
                    }
                }
            }
        }
        max - min > 64.0
    }

    /// `FIELD::Flat`: quads from (2x, 2y), w by h of them, to 0 (wrapping once).
    fn flat(&mut self, x: usize, y: usize, w: usize, h: usize) {
        for j in y * 2..h + y * 2 {
            for i in x * 2..w + x * 2 {
                let (i, j) = (if i >= QUADS { i - QUADS } else { i }, if j >= QUADS { j - QUADS } else { j });
                self.map[i * QUADS + j] = 0.0;
            }
        }
    }

    /// `FIELD::Hide`.
    fn hide(&mut self, x: usize, y: usize, w: usize, h: usize) {
        for j in y..y + h {
            for i in x..x + w {
                if i < CHIPS && j < CHIPS {
                    self.hidden[c(i, j)] = 1;
                }
            }
        }
    }

    fn take(&mut self, x: usize, y: usize, w: usize, h: usize) {
        for j in y..y + h {
            for i in x..x + w {
                if i < CHIPS && j < CHIPS {
                    self.check[c(i, j)] = 1;
                }
            }
        }
    }

    /// `FIELD::InitQuad`, for what placement reads of it: each quad's corner heights.
    fn init_quad(&mut self) {
        for j in 0..QUADS {
            for i in 0..QUADS {
                let (ii, jj) = (i as i32, j as i32);
                self.quad[i * QUADS + j] = [self.height(ii, jj), self.height(ii + 1, jj), self.height(ii, jj + 1), self.height(ii + 1, jj + 1)];
            }
        }
    }

    /// `WORLD::GetHeight(float, float)`: the ground under a point, from the quad's two triangles;
    /// -500 over a hidden chip.
    fn ground(&self, x: f32, y: f32) -> f32 {
        ground_at(&self.map, &self.hidden, x, y)
    }
}

fn height_at(map: &[f32], mut x: i32, mut y: i32) -> f32 {
    let q = QUADS as i32;
    if x >= q {
        x -= q;
    }
    if x < 0 {
        x += q - 1;
    }
    if y >= q {
        y -= q;
    }
    if y < 0 {
        y += q - 1;
    }
    let (x, y) = (x.rem_euclid(q) as usize, y.rem_euclid(q) as usize);
    map[x * QUADS + y]
}

/// `WORLD::GetHeight(float, float)`: the ground under a point, from the quad's two triangles;
/// -500 over a hidden chip.
pub(crate) fn ground_at(map: &[f32], hidden: &[u8], x: f32, y: f32) -> f32 {
    let mx = (x / QUAD_UNITS) as i32;
    let my = (y / QUAD_UNITS) as i32;
    let wrap = |v: i32| {
        let n = CHIPS as i32;
        if v >= n {
            v - n
        } else if v < 0 {
            v + n
        } else {
            v
        }
    };
    let (cx, cy) = (wrap(mx / 2), wrap(my / 2));
    if !x.is_finite() || !y.is_finite() || cx < 0 || cy < 0 || cx >= CHIPS as i32 || cy >= CHIPS as i32 {
        return -500.0;
    }
    if hidden[c(cx as usize, cy as usize)] == 1 {
        return -500.0;
    }
    // a ray from 2500 down to -1200 against the quad's two triangles (`collisionLP`), as the
    // game asks: on an edge rounding can miss both, and the answer is -1
    let (xo, yo) = (x % QUAD_UNITS, y % QUAD_UNITS);
    let q = QUAD_UNITS;
    let tris = [
        [[0.0, q, height_at(map, mx, my + 1)], [0.0, 0.0, height_at(map, mx, my)], [q, q, height_at(map, mx + 1, my + 1)]],
        [[q, 0.0, height_at(map, mx + 1, my)], [q, q, height_at(map, mx + 1, my + 1)], [0.0, 0.0, height_at(map, mx, my)]],
    ];
    for v in tris {
        let ([x1, y1, z1], [x2, y2, z2], [x3, y3, z3]) = (v[0], v[1], v[2]);
        let ln = [(y2 - y1) * (z3 - z2) - (z2 - z1) * (y3 - y2), (z2 - z1) * (x3 - x2) - (x2 - x1) * (z3 - z2), (x2 - x1) * (y3 - y2) - (y2 - y1) * (x3 - x2)];
        if let Some(z) = line_triangle([xo, yo, 2500.0], [xo, yo, -1200.0], v, vnormalize(ln)) {
            return z;
        }
    }
    -1.0
}

fn vsub(a: [f32; 3], b: [f32; 3]) -> [f32; 3] {
    [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
}
fn vdot(a: [f32; 3], b: [f32; 3]) -> f32 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}
fn vcross(a: [f32; 3], b: [f32; 3]) -> [f32; 3] {
    [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
}
/// `sceVu0Normalize` (by the reciprocal; zero stays zero).
fn vnormalize(a: [f32; 3]) -> [f32; 3] {
    let l = vdot(a, a).sqrt();
    let r = if l > 0.0 { 1.0 / l } else { f32::MAX };
    [a[0] * r, a[1] * r, a[2] * r]
}

/// `collisionLP`: where a segment crosses a triangle from its front, as the height there.
fn line_triangle(ls: [f32; 3], le: [f32; 3], v: [[f32; 3]; 3], n: [f32; 3]) -> Option<f32> {
    let lv = vnormalize(vsub(le, ls));
    let pd = -vdot(n, v[0]);
    let ds = pd + vdot(n, ls);
    let de = pd + vdot(n, le);
    if ds < 0.0 || !(de <= 0.0) {
        return None;
    }
    let den = vdot(n, lv);
    if den == 0.0 {
        return None;
    }
    for (a, b) in [(0, 1), (1, 2), (2, 0)] {
        let op = vcross(vsub(v[b], v[a]), lv);
        if vdot(op, vnormalize(vsub(ls, v[a]))) < -0.001 {
            return None;
        }
    }
    // (`sceVu0DivVector` multiplies by the reciprocal)
    let inv = 1.0 / den;
    let t = [lv[0] * -ds * inv, lv[1] * -ds * inv, lv[2] * -ds * inv];
    Some(ls[2] + t[2])
}

/// `FRACTAL2::InitNaturalSpline` and its stepping, for one row of five keys over `size` steps.
struct Spline {
    size: i32,
    val: [f32; 5],
    a: [f32; 5],
    b: [f32; 5],
    c: [f32; 5],
    d: [f32; 5],
    framespan: [f32; 5],
    frameno: [i32; 5],
    now_frame: i32,
    now_key: usize,
}

impl Spline {
    const KEYS: usize = 5;

    fn new(size: i32) -> Spline {
        Spline { size, val: [0.0; 5], a: [0.0; 5], b: [0.0; 5], c: [0.0; 5], d: [0.0; 5], framespan: [0.0; 5], frameno: [0; 5], now_frame: 0, now_key: 0 }
    }

    fn init(&mut self) {
        let n = Self::KEYS;
        let step = self.size / (n as i32 - 1);
        self.now_frame = 0;
        self.now_key = 0;
        let mut local = [0.0f32; 7];
        local[..n].copy_from_slice(&self.val);
        local[n] = self.val[n - 1];
        local[n + 1] = self.val[n - 1];
        for i in 0..n {
            self.frameno[i] = step * i as i32;
            if i == 0 {
                self.frameno[i] = 0;
            }
            if i == n - 1 {
                self.frameno[i] = self.size;
            }
        }
        for i in 0..n {
            self.framespan[i] = if i < n - 1 { (self.frameno[i + 1] - self.frameno[i]) as f32 } else { 10.0 };
        }
        for i in 0..n {
            let r0 = local[i];
            let r1 = local[i + 1];
            let r2 = if i == 0 {
                local[i + 1] - local[i]
            } else {
                (self.framespan[i - 1] * (local[i + 1] - local[i]) + self.framespan[i] * (local[i] - local[i - 1])) / (self.framespan[i - 1] + self.framespan[i])
            };
            let r3 = if i == n - 1 {
                local[i + 2] - local[i + 1]
            } else {
                (self.framespan[i] * (local[i + 2] - local[i + 1]) + self.framespan[i + 1] * (local[i + 1] - local[i])) / (self.framespan[i] + self.framespan[i + 1])
            };
            self.a[i] = 2.0 * r0 - 2.0 * r1 + r2 + r3;
            self.b[i] = -3.0 * r0 + 3.0 * r1 - 2.0 * r2 - r3;
            self.c[i] = r2;
            self.d[i] = r0;
        }
    }

    fn update_key(&mut self) {
        let k = self.now_key;
        if !((self.now_frame as f32) < self.frameno[k] as f32 + self.framespan[k]) {
            self.now_key += 1;
        }
    }

    fn next(&mut self) -> f32 {
        self.now_frame += 1;
        self.update_key();
        let k = self.now_key.min(Self::KEYS - 1);
        let t = (self.now_frame - self.frameno[k]) as f32 / self.framespan[k];
        let t2 = t * t;
        let t3 = t2 * t;
        t3 * self.a[k] + t2 * self.b[k] + t * self.c[k] + self.d[k]
    }
}

/// `FRACTAL2::Generate`: a size x size hill, `height[x + y * size]`.
fn fractal(r: &mut FieldRand, size: usize) -> Vec<f32> {
    const KEYS: usize = 5;
    let (min, max) = (128u32, 768u32);
    let mut val = vec![0.0f32; size * KEYS];
    let mut height = vec![0.0f32; size * size];
    let mut s = Spline::new(size as i32);
    for j in 0..KEYS {
        for i in 0..KEYS {
            s.val[i] = if i == 0 || i == KEYS - 1 || j == 0 || j == KEYS - 1 { r.next(min) } else { r.next(max) } as f32;
        }
        s.init();
        for i in 0..size {
            val[i + j * size] = s.next();
        }
    }
    for j in 0..size {
        for i in 0..KEYS {
            s.val[i] = val[j + i * size];
        }
        s.init();
        s.update_key();
        for i in 0..size {
            let h = s.next();
            height[i + j * size] = if h < 0.0 { 0.0 } else { h };
        }
    }
    height
}

/// The objects of one placer (`SetKeyObject`, `SetSubObject`, `SetBaseObject`, `SetTreeObject`).
#[derive(Clone, Copy, PartialEq)]
enum Placer {
    Key,
    Sub,
    Base,
    Tree,
}

struct Maker<'a> {
    r: FieldRand,
    g: Grid,
    marks: Vec<(&'static str, u32, u32)>,
    objects: Vec<Placed>,
    /// The key objects (`fobj2`: the entrance, the lake, key and sub objects) by index into
    /// `objects`, and the grid ones (`fobj[x][y]`: base and tree).
    fobj2: Vec<usize>,
    fobj: Vec<Option<usize>>,
    /// `water`: the lake's index in `fobj2` (0: none).
    water: usize,
    t: &'a WorldTables,
}

impl Maker<'_> {
    fn mark(&mut self, stage: &'static str) {
        self.marks.push((stage, self.r.seed, self.r.count));
    }

    fn skip(&mut self, draws: u32) {
        for _ in 0..draws {
            self.r.next(1);
        }
    }

    fn place(&mut self, ty: u8, idx: usize, x: usize, y: usize, w: usize, h: usize, flat_zero: bool, key: bool) {
        self.g.take(x, y, w, h);
        let px = CHIP_UNITS * x as f32 + CHIP_UNITS * w as f32 / 2.0;
        let py = CHIP_UNITS * y as f32 + CHIP_UNITS * h as f32 / 2.0;
        let z = if flat_zero { 0.0 } else { self.g.ground(px, py) };
        self.objects.push(Placed { ty, idx, chip: [x, y], w, h, pos: [px, py, z] });
        let i = self.objects.len() - 1;
        if key {
            self.fobj2.push(i);
        } else {
            self.fobj[c(x, y)] = Some(i);
        }
    }

    /// `MakeHill`: a hill of `size` quads somewhere off the other hills (100 tries).
    fn make_hill(&mut self, size: usize) -> bool {
        let hill = fractal(&mut self.r, size);
        for _ in 0..100 {
            let x = self.r.next((QUADS - size) as u32) as usize;
            let y = self.r.next((QUADS - size) as u32) as usize;
            let half = size / 2;
            if !self.g.on_hill(x / 2, y / 2, x / 2 + half, y / 2 + half) {
                for i in 0..size {
                    for j in 0..size {
                        self.g.set_height(i + x / 2 * 2, j + y / 2 * 2, hill[i + j * size]);
                        self.g.mnt[c(x / 2 + i / 2, y / 2 + j / 2)] = 1;
                    }
                }
                return true;
            }
        }
        false
    }

    /// One of the four placers: `loop` objects drawn from `table`, 300 failed spots in all ends it.
    fn placer(&mut self, kind: Placer, table: &[FieldObject], loop_n: i32) {
        if table.is_empty() {
            return;
        }
        let mut cnt = 0;
        for _ in 0..loop_n {
            let idx = self.r.next(table.len() as u32) as usize;
            let o = &table[idx];
            let (w, h, flat) = (o.w.max(1) as usize, o.h.max(1) as usize, o.flat);
            let (x, y);
            loop {
                let xx = self.r.next((CHIPS - w) as u32) as usize;
                let yy = self.r.next((CHIPS - h) as u32) as usize;
                let ok = if flat & 2 != 0 || flat & 4 != 0 {
                    !self.g.on_hill(xx, yy, xx + w, yy + h) && !self.g.area_taken(xx, yy, xx + w, yy + h)
                } else if flat & 8 != 0 {
                    !self.g.on_hill(xx, yy, xx + w, yy + h) && !self.g.uneven(xx, yy, w, h) && !self.g.area_taken(xx, yy, xx + w, yy + h)
                } else {
                    !self.g.area_taken(xx, yy, xx + w, yy + h)
                };
                if ok {
                    (x, y) = (xx, yy);
                    break;
                }
                cnt += 1;
                if cnt == 300 {
                    return;
                }
            }
            let levels = if kind == Placer::Sub { flat & 2 != 0 || flat & 4 != 0 } else { flat & 2 != 0 };
            if levels {
                self.g.flat(x, y, w * 3, h * 3);
                self.g.hide(x, y, w, h);
            }
            let (ty, key) = match kind {
                Placer::Key => (1, true),
                Placer::Sub => (2, true),
                Placer::Base => (3, false),
                Placer::Tree => (4, false),
            };
            self.place(ty, idx, x, y, w, h, levels, key);
        }
    }

    /// `SetTreeObject_B` (field type 1): rows of 3-5 trees.
    fn tree_rows(&mut self, table: &[FieldObject], loop_n: i32) {
        let mut cnt = 0;
        for _ in 0..loop_n {
            let len = self.r.next(3) as usize + 3;
            let (x, y);
            loop {
                let xx = self.r.next((CHIPS - len) as u32) as usize;
                let yy = self.r.next((CHIPS - 1) as u32) as usize;
                if !self.g.on_hill(xx, yy, xx + len, yy + 1) && !self.g.area_taken(xx, yy, xx + len, yy + 1) {
                    (x, y) = (xx, yy);
                    break;
                }
                cnt += 1;
                if cnt == 300 {
                    return;
                }
            }
            self.g.flat(x, y, len * 3, 3);
            self.g.hide(x, y, len, 1);
            let size = |i: usize| table.get(i).map_or((1, 1), |o| (o.w.max(1) as usize, o.h.max(1) as usize));
            let idx = self.r.next(2) as usize;
            let (w, h) = size(idx);
            self.place(4, idx, x, y, w, h, true, false);
            for j in 0..len - 2 {
                let idx = self.r.next(2) as usize + 2;
                let (w, h) = size(idx);
                self.place(4, idx, x + j + 1, y, w, h, true, false);
            }
            let (w, h) = size(4);
            self.place(4, 4, x + len - 1, y, w, h, true, false);
        }
    }
}

impl Layout {
    /// The layout of an ordinary field (`game->field` 0) with this code. Objects whose models
    /// have one to three food points (`FieldObject::food`) draw once more (`SetFood`).
    pub fn generate(code: &FieldCode, t: &WorldTables, story: Story) -> Layout {
        let ft = code.field_type;
        let objs = t.objects.get(ft.clamp(0, 10) as usize).cloned().unwrap_or_default();
        let mut m = Maker { r: FieldRand::new(code.field_seed), g: Grid::new(), marks: Vec::new(), objects: Vec::new(), fobj2: Vec::new(), fobj: vec![None; CHIPS * CHIPS], water: 0, t };
        let weather = weather_of(ft, code.weather);
        let time = time_of(ft, code.weather);
        m.mark("seeded");

        // WORLD::Init: snow and smoke
        if weather == 5 {
            m.skip(200 * 8); // SNOW type 1: 8 draws each
        } else if weather == 4 {
            m.skip(100 * 7);
        }
        if ft == 0 {
            m.skip(16 * 7); // SNOW type 2
        }
        if matches!(ft, 2 | 3 | 5 | 6) {
            m.skip(1 + 5 * 4); // the smoke's sleep, then SetSmoke2d five times
        }
        m.mark("init");

        // WORLD::Generate
        for x in 0..QUADS {
            for y in 0..QUADS {
                m.g.map[x * QUADS + y] = (m.r.next(64) & 0xFF) as f32;
            }
        }
        m.mark("makefield");
        if story.numbered {
            // an event area's field keeps its centre chip and its neighbours flat and clear
            // (its start)
            let mid = CHIPS / 2;
            for j in mid - 1..=mid + 1 {
                for i in mid - 1..=mid + 1 {
                    m.g.check[c(i, j)] = 1;
                    m.g.mnt[c(i, j)] = 1;
                }
            }
            m.g.flat(mid, mid, 3, 3);
        }
        let (mut small, mut large) = match code.ground {
            0 => (3, 1),
            1 => (5, 1),
            2 => (8, 1),
            _ => (0, 0),
        };
        while large > 0 {
            let size = m.r.next(10) as usize + 20;
            if m.make_hill(size) {
                large -= 1;
            }
        }
        while small > 0 {
            let size = m.r.next(10) as usize + 10;
            if m.make_hill(size) {
                small -= 1;
            }
        }
        m.mark("hills");

        let mut dungeon = [0.0; 3];
        // (an event area's field starts at its centre: `CalcWorldMeshPosition(chips / 2, chips / 2)`)
        let centre = [QUAD_UNITS + CHIP_UNITS * (CHIPS / 2) as f32, QUAD_UNITS + CHIP_UNITS * (CHIPS / 2) as f32, 0.0];
        let no_entrance = matches!(code.event_area, 28 | 39..=42 | 53..=57 | 78..=82 | 109..=113);
        if let (false, Some(o)) = (no_entrance, objs.enter.first()) {
            let (w, h) = (o.w.max(1) as usize, o.h.max(1) as usize);
            let (x, y) = loop {
                let x = m.r.next((CHIPS - w) as u32) as usize;
                let y = m.r.next((CHIPS - h) as u32) as usize;
                if m.g.on_hill(x, y, x + w, y + h) || m.g.area_taken(x, y, x + w, y + h) {
                    continue;
                }
                if story.numbered {
                    // an event area's field: away from its start (the centre, as the field before
                    // it left `fieldStartPos`), or near it in the tutorial's (14)
                    let d = [CHIP_UNITS * x as f32 + CHIP_UNITS * w as f32 / 2.0, CHIP_UNITS * y as f32 + CHIP_UNITS * h as f32 / 2.0];
                    let dist = ((d[0] - centre[0]).powi(2) + (d[1] - centre[1]).powi(2)).sqrt();
                    if (code.event_area != 14) == (dist < 8000.0) {
                        continue;
                    }
                }
                break (x, y);
            };
            if o.flat & 2 != 0 {
                m.g.flat(x, y, w * 3, h * 3);
                m.g.hide(x, y, w, h);
            }
            m.place(0, 0, x, y, w, h, true, true);
            let p = m.objects.last().unwrap().pos;
            dungeon = [p[0], p[1], 0.0];
        }
        m.mark("dungeon");

        if matches!(ft, 2 | 3 | 8 | 9 | 10) && !objs.lake.is_empty() {
            let idx = m.r.next(objs.lake.len() as u32) as usize;
            let (x, y) = loop {
                let x = m.r.next((CHIPS - 3) as u32) as usize;
                let y = m.r.next((CHIPS - 3) as u32) as usize;
                if !(m.g.on_hill(x, y, x + 3, y + 3) || m.g.area_taken(x, y, x + 3, y + 3)) {
                    break (x, y);
                }
            };
            m.g.hide(x + 1, y + 1, 1, 1);
            m.g.flat(x, y, 9, 9);
            m.g.take(x, y, 3, 3);
            let o = &objs.lake[idx];
            m.water = m.fobj2.len();
            m.place(7, idx, x + 1, y + 1, o.w.max(1) as usize, o.h.max(1) as usize, true, true);
        }
        m.mark("lake");

        let (mut max_key, mut max_base, max_sub, mut max_tree) = (20i32, 35i32, 30i32, 35i32);
        if ft == 7 {
            max_key /= 2;
            max_base /= 3;
            max_tree /= 2;
        }
        if ft == 1 {
            max_tree /= 6;
        }
        let percent: f32 = match code.object {
            0 => 0.8,
            1 => 0.9,
            _ => 1.0,
        };
        let scale = |n: i32| (n as f32 * percent) as i32;
        m.g.init_quad();
        m.placer(Placer::Key, &objs.key, scale(max_key));
        m.mark("key");
        m.placer(Placer::Sub, &objs.sub, scale(max_sub));
        m.mark("sub");
        m.placer(Placer::Base, &objs.base, scale(max_base));
        m.mark("base");
        if ft != 1 {
            m.placer(Placer::Tree, &objs.tree, scale(max_tree));
        } else {
            m.tree_rows(&objs.tree, scale(max_tree));
        }
        m.mark("tree");
        m.g.init_quad();

        // SetCover: two draws on each chip not hidden
        for x in 0..CHIPS {
            for y in 0..CHIPS {
                if m.g.hidden[c(x, y)] == 0 {
                    m.r.next(4);
                    m.r.next(objs.covers.max(1));
                }
            }
        }
        m.mark("cover");

        // the start point: a free 2 x 2 of chips, one in 25 (the scan reads one chip past the
        // last row and column as free, as retail's memory layout gave)
        let free = |g: &Grid, x: usize, y: usize| {
            let (mut x, mut y) = (x, y);
            if y >= CHIPS {
                x += 1;
                y -= CHIPS;
            }
            x >= CHIPS || g.check[c(x, y)] == 0
        };
        let protect = story.numbered && crate::fieldgen::event_area_info(t, code.event_area).is_some_and(|e| e.protect[1] != 0);
        let start = 'scan: loop {
            for y in 0..CHIPS {
                for x in 0..CHIPS {
                    if free(&m.g, x, y) && free(&m.g, x + 1, y) && free(&m.g, x, y + 1) && free(&m.g, x + 1, y + 1) && m.r.next(100) > 95 {
                        let at = [QUAD_UNITS + CHIP_UNITS * x as f32, QUAD_UNITS + CHIP_UNITS * y as f32, 0.0];
                        // IsProtectArea (an event area whose protect takes key items): not
                        // within 7000 of the dungeon's entrance
                        if protect && ((at[0] - dungeon[0]).powi(2) + (at[1] - dungeon[1]).powi(2)).sqrt() <= 7000.0 {
                            continue;
                        }
                        break 'scan at;
                    }
                }
            }
        };
        // (an event area's field: its centre, after the same draws)
        let start = if story.numbered { centre } else { start };
        m.mark("start");
        if (0..=4).contains(&code.server) && m.r.next(100) > 85 {
            m.skip(4); // TOBJ::Init
        }
        m.mark("tobj");
        if weather == 2 || weather == 3 {
            m.skip(50 * 2); // SetRainEffect
        }
        if (time == 2 || story.hacked == 3 || story.crisis) && ft != 9 {
            m.skip(5 * 13); // fireflies
        }
        if ft == 9 {
            m.skip(15 * 11); // FIREFLY2 (SetDirc makes it type 1: SetBasePosition draws 4)
        }
        m.mark("effects");

        // EntryGimmick: SetFood, then SetMagicCircle
        let mut order: Vec<usize> = m.fobj2.clone();
        for y in 0..CHIPS {
            for x in 0..CHIPS {
                if let Some(i) = m.fobj[c(x, y)] {
                    order.push(i);
                }
            }
        }
        for i in order {
            let o = &m.objects[i];
            let table = match o.ty {
                0 => &objs.enter,
                1 => &objs.key,
                2 => &objs.sub,
                3 => &objs.base,
                4 => &objs.tree,
                _ => &objs.lake,
            };
            let n = table.get(o.idx).map_or(0, |r| r.food[usize::from(story.hacked == 2)]);
            if (1..4).contains(&n) {
                m.r.next(n);
            }
        }
        m.mark("food");

        let mut circles = Vec::new();
        const SECTOR: usize = 10;
        let per_side = CHIPS / SECTOR;
        let sectors = per_side * per_side;
        let portals = match code.circle_ofs {
            0 => Some(sectors / 4),
            1 => Some(sectors / 2),
            2 => Some(sectors * 3 / 4),
            3 => None,
            _ => Some(sectors * 3 / 4),
        };
        if let Some(n) = portals {
            let mut portal = vec![false; sectors];
            for _ in 0..n {
                let w = loop {
                    let w = m.r.next(sectors as u32) as usize;
                    if !portal[w] {
                        break w;
                    }
                };
                portal[w] = true;
            }
            if story.numbered {
                portal.fill(true);
            }
            let dist = |a: [f32; 3], b: [f32; 3]| ((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1])).sqrt();
            'sectors: for j in (0..per_side * SECTOR).step_by(SECTOR) {
                for i in (0..per_side * SECTOR).step_by(SECTOR) {
                    // (the game retries until a spot fits; a cap only guards a field that has none)
                    for _ in 0..100_000 {
                        let k = m.r.next(SECTOR as u32) as usize;
                        let l = m.r.next(SECTOR as u32) as usize;
                        if m.g.check[c(i + k, j + l)] != 0 {
                            continue;
                        }
                        let mut pos = [QUAD_UNITS + CHIP_UNITS * (i + k) as f32, QUAD_UNITS + CHIP_UNITS * (j + l) as f32, 0.0];
                        pos[2] = m.g.ground(pos[0], pos[1]);
                        let mut d = dist(start, pos);
                        if circles.iter().any(|s: &CircleSpot| dist(s.pos, pos) < 6000.0) {
                            d = 4000.0;
                        }
                        if d > 3500.0 {
                            let n = circles.len();
                            circles.push(CircleSpot { pos, portal: code.event_area != 14 && portal[n] });
                            if circles.len() == sectors {
                                break 'sectors;
                            }
                            break;
                        }
                    }
                }
            }
        }
        m.mark("circles");
        let _ = m.t;
        Layout { marks: m.marks, heights: m.g.map, check: m.g.check, hidden: m.g.hidden, start, dungeon, objects: m.objects, circles }
    }

    /// The ground under a point (`WORLD::GetHeight`), in any copy of the field: -500 over a
    /// hidden chip.
    pub fn ground(&self, x: f32, y: f32) -> f32 {
        ground_at(&self.heights, &self.hidden, x.rem_euclid(SIZE), y.rem_euclid(SIZE))
    }
}
