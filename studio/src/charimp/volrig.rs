//! A skeleton and weights for a model that has none (an .obj), from its volume: a person
//! standing up the model's +Y in any pose with the arms clear of the body, its bones named as
//! the bodies' shared parts so the bone map needs no guessing.
//!
//! The model is filled with voxels, piece by piece (an .obj's objects or groups; one piece if
//! it has none), and each piece's thin parts are taken off (opened: what isn't within reach of
//! a voxel a few deep): a cape, a coat's tail, a hat's brim and the fingers go, and what is left
//! is the body's core. The skeleton is read from the core alone, so a cape hanging by an arm or
//! a hood over the head can't mislead it (seen from the front, as the first rig saw the model,
//! they are one outline with the body):
//!
//! - the head's top, the two feet and the two hands are the core's far ends, by distance
//!   travelled through it; paths from each to the trunk, kept to the middle of the limb they
//!   run through, are the limbs' centre lines;
//! - the crotch is where the two legs' slices first join without a pinch between them; the
//!   shoulders where the arms' paths leave the arms for the wider trunk; the chin where the
//!   body's front, followed up from the throat, has come halfway out to the face (the trunk's
//!   narrowest slice, the fallback, lies in mid-face under a hood or a hat);
//! - the head's joint is at the chin, as the bodies' is, and the trunk's joints stand on one
//!   upright line over the hips: at the core's middle at each height they zigzag front to back
//!   (a chest, a hood), and the fit, straightening them onto the body's spine, arches the back;
//! - the elbows, wrists and knees lie along the centre lines by a person's proportions;
//! - each foot's joints come from its own shape near the ground: the ankle where the leg comes
//!   down, a little over a quarter of the foot's length from the heel, and the toe joint under
//!   the ball, on the ground as a game body's is.
//!
//! Pieces that meet along a seam (a loop of vertices they share: where a splitter cut one
//! surface in two) are joined there and nowhere else, the largest seams first and as a tree: a
//! second seam between parts already joined is a touch (fingertips fused to a thigh), and
//! neither the core nor the weights cross it.
//!
//! Each core voxel is then weighted to the bones by the distance to each through the core over
//! the bone's own thickness (so a wide trunk and a thin arm meet halfway at the shoulder), and
//! only to bones near its own in the skeleton: a hand resting on a thigh is a long way from the
//! pelvis. Above the chin everything is the head's (by thicknesses alone a wide chest owns a
//! nose). A vertex takes the weights of the core just under it. A thin part takes those of
//! the core it hangs from, unless it is a large sheet (a cape, a long scarf): that follows the
//! trunk alone, by height (given the arms' and legs' weights by nearness, it bent with them
//! like dough).

use super::math::{self, V3};
use super::{Bone, Model};
use std::cmp::Ordering;
use std::collections::{BinaryHeap, HashMap, VecDeque};

/// Voxels up the model's height.
const ROWS: usize = 160;
/// A part of a piece fewer than 2 * THICK - 1 voxels through is thin: not the body's core.
const THICK: f32 = 3.0;
const NONE: u32 = u32::MAX;
const STEP: [f32; 4] = [0.0, 1.0, std::f32::consts::SQRT_2, 1.732_050_8];

struct Grid {
    n: [usize; 3],
    o: V3,
    cell: f64,
}

impl Grid {
    fn len(&self) -> usize {
        self.n[0] * self.n[1] * self.n[2]
    }
    fn idx(&self, c: [usize; 3]) -> usize {
        (c[2] * self.n[1] + c[1]) * self.n[0] + c[0]
    }
    fn at(&self, i: usize) -> [usize; 3] {
        [i % self.n[0], (i / self.n[0]) % self.n[1], i / (self.n[0] * self.n[1])]
    }
    fn cell_of(&self, p: V3) -> Option<[usize; 3]> {
        let mut c = [0usize; 3];
        for k in 0..3 {
            let f = ((p[k] - self.o[k]) / self.cell).floor();
            if f < 0.0 || f >= self.n[k] as f64 {
                return None;
            }
            c[k] = f as usize;
        }
        Some(c)
    }
    fn centre(&self, c: [usize; 3]) -> V3 {
        [0, 1, 2].map(|k| self.o[k] + (c[k] as f64 + 0.5) * self.cell)
    }
    /// The voxels round one (26 of them inside the grid), with how many axes each is off by.
    fn around(&self, i: usize, mut f: impl FnMut(usize, usize)) {
        let c = self.at(i);
        for dz in -1i64..=1 {
            for dy in -1i64..=1 {
                for dx in -1i64..=1 {
                    if dx == 0 && dy == 0 && dz == 0 {
                        continue;
                    }
                    let (x, y, z) = (c[0] as i64 + dx, c[1] as i64 + dy, c[2] as i64 + dz);
                    if x < 0 || y < 0 || z < 0 || x >= self.n[0] as i64 || y >= self.n[1] as i64 || z >= self.n[2] as i64 {
                        continue;
                    }
                    f(self.idx([x as usize, y as usize, z as usize]), (dx.abs() + dy.abs() + dz.abs()) as usize);
                }
            }
        }
    }
}

/// The voxels inside a surface: along each axis, a line of voxels crosses the surface in and
/// out (counted by the triangles' facing where they balance, so one closed shell inside another
/// is still inside; else by pairs; a line with an odd count has no say), and a voxel is inside
/// where most of the axes with a say agree (an open sleeve's end, a neck hole).
fn solid(g: &Grid, ps: &[V3], tris: &[[u32; 3]]) -> Vec<bool> {
    let mut ins = vec![0u8; g.len()];
    let mut valid = vec![0u8; g.len()];
    for a in 0..3 {
        let (u, v) = ((a + 1) % 3, (a + 2) % 3);
        let (nu, nv) = (g.n[u], g.n[v]);
        let mut cols: Vec<Vec<(f32, i8)>> = vec![Vec::new(); nu * nv];
        for t in tris {
            // In cells, the lines of voxels at whole numbers (a hair off, so none runs along
            // an edge of a model drawn on a grid).
            let q = t.map(|i| {
                let p = ps[i as usize];
                [(p[u] - g.o[u]) / g.cell - 0.5 - 1.3e-4, (p[v] - g.o[v]) / g.cell - 0.5 - 2.9e-4, (p[a] - g.o[a]) / g.cell]
            });
            let area = (q[1][0] - q[0][0]) * (q[2][1] - q[0][1]) - (q[2][0] - q[0][0]) * (q[1][1] - q[0][1]);
            if area.abs() < 1e-12 {
                continue;
            }
            // (facing up the axis: a line going up leaves through it)
            let sign: i8 = if area > 0.0 { -1 } else { 1 };
            let (ul, uh) = (q[0][0].min(q[1][0]).min(q[2][0]).ceil().max(0.0) as i64, (q[0][0].max(q[1][0]).max(q[2][0]).floor() as i64).min(nu as i64 - 1));
            let (vl, vh) = (q[0][1].min(q[1][1]).min(q[2][1]).ceil().max(0.0) as i64, (q[0][1].max(q[1][1]).max(q[2][1]).floor() as i64).min(nv as i64 - 1));
            for iv in vl..=vh {
                for iu in ul..=uh {
                    let (px, py) = (iu as f64, iv as f64);
                    let w0 = ((q[1][0] - px) * (q[2][1] - py) - (q[2][0] - px) * (q[1][1] - py)) / area;
                    let w1 = ((q[2][0] - px) * (q[0][1] - py) - (q[0][0] - px) * (q[2][1] - py)) / area;
                    let w2 = 1.0 - w0 - w1;
                    if w0 < 0.0 || w1 < 0.0 || w2 < 0.0 {
                        continue;
                    }
                    cols[iv as usize * nu + iu as usize].push(((w0 * q[0][2] + w1 * q[1][2] + w2 * q[2][2]) as f32, sign));
                }
            }
        }
        let na = g.n[a];
        for iv in 0..nv {
            for iu in 0..nu {
                let col = &mut cols[iv * nu + iu];
                let mut c = [0usize; 3];
                c[u] = iu;
                c[v] = iv;
                let signed = col.iter().map(|x| x.1 as i32).sum::<i32>() == 0;
                if !signed && col.len() % 2 == 1 {
                    continue;
                }
                for k in 0..na {
                    c[a] = k;
                    valid[g.idx(c)] += 1;
                }
                if col.is_empty() {
                    continue;
                }
                col.sort_by(|x, y| x.0.total_cmp(&y.0));
                let mut w = 0i32;
                for e in 0..col.len() - 1 {
                    w += if signed { col[e].1 as i32 } else { 1 };
                    let inside = if signed { w != 0 } else { w % 2 == 1 };
                    if !inside {
                        continue;
                    }
                    // (voxels whose middles lie between the two crossings)
                    let k0 = (col[e].0 - 0.5).ceil().max(0.0) as i64;
                    let k1 = ((col[e + 1].0 - 0.5).floor() as i64).min(na as i64 - 1);
                    for k in k0..=k1 {
                        c[a] = k as usize;
                        ins[g.idx(c)] += 1;
                    }
                }
            }
        }
    }
    (0..g.len()).map(|i| ins[i] >= 1 && 2 * ins[i] > valid[i]).collect()
}

/// The voxels a surface passes through.
fn surface(g: &Grid, ps: &[V3], tris: &[[u32; 3]], out: &mut [bool]) {
    for t in tris {
        let p = t.map(|i| ps[i as usize]);
        let (e1, e2) = (math::sub(p[1], p[0]), math::sub(p[2], p[0]));
        let longest = math::len(e1).max(math::len(e2)).max(math::len(math::sub(p[2], p[1])));
        let n = ((longest / (0.5 * g.cell)).ceil() as usize).clamp(1, 400);
        for i in 0..=n {
            for j in 0..=(n - i) {
                let q = math::add(p[0], math::add(math::scale(e1, i as f64 / n as f64), math::scale(e2, j as f64 / n as f64)));
                if let Some(c) = g.cell_of(q) {
                    out[g.idx(c)] = true;
                }
            }
        }
    }
}

/// One line of the distance transform below (Felzenszwalb and Huttenlocher's lower envelope of
/// parabolas).
fn dt1(f: &[f64], d: &mut [f64], v: &mut [usize], z: &mut [f64]) {
    let n = f.len();
    let cross = |q: usize, p: usize| ((f[q] + (q * q) as f64) - (f[p] + (p * p) as f64)) / (2.0 * (q as f64 - p as f64));
    let mut k = 0usize;
    v[0] = 0;
    z[0] = f64::NEG_INFINITY;
    z[1] = f64::INFINITY;
    for q in 1..n {
        let mut s = cross(q, v[k]);
        while s <= z[k] {
            k -= 1;
            s = cross(q, v[k]);
        }
        k += 1;
        v[k] = q;
        z[k] = s;
        z[k + 1] = f64::INFINITY;
    }
    k = 0;
    for (q, out) in d.iter_mut().enumerate().take(n) {
        while z[k + 1] < q as f64 {
            k += 1;
        }
        let p = v[k];
        *out = (q as f64 - p as f64).powi(2) + f[p];
    }
}

/// The squared distance, in cells, from every voxel to the nearest one in `feature`.
fn edt(g: &Grid, feature: &[bool]) -> Vec<f32> {
    const FAR: f32 = 1e12;
    let mut d: Vec<f32> = feature.iter().map(|&f| if f { 0.0 } else { FAR }).collect();
    let nmax = g.n[0].max(g.n[1]).max(g.n[2]);
    let (mut f, mut out, mut v, mut z) = (vec![0f64; nmax], vec![0f64; nmax], vec![0usize; nmax], vec![0f64; nmax + 1]);
    let stride = [1, g.n[0], g.n[0] * g.n[1]];
    for a in 0..3 {
        let (u, w) = ((a + 1) % 3, (a + 2) % 3);
        let n = g.n[a];
        for iw in 0..g.n[w] {
            for iu in 0..g.n[u] {
                let base = iu * stride[u] + iw * stride[w];
                for k in 0..n {
                    f[k] = d[base + k * stride[a]] as f64;
                }
                dt1(&f[..n], &mut out[..n], &mut v, &mut z);
                for k in 0..n {
                    d[base + k * stride[a]] = out[k].min(FAR as f64) as f32;
                }
            }
        }
    }
    d
}

/// `s` with its thin parts gone: what lies within reach of a voxel at least `t` cells deep;
/// and each voxel's depth in `s` (squared, in cells).
fn open(g: &Grid, s: &[bool], t: f32) -> (Vec<bool>, Vec<f32>) {
    let outside: Vec<bool> = s.iter().map(|&x| !x).collect();
    let depth = edt(g, &outside);
    let kernel: Vec<bool> = (0..s.len()).map(|i| s[i] && depth[i] >= t * t).collect();
    if !kernel.iter().any(|&k| k) {
        return (vec![false; s.len()], depth);
    }
    let reach = edt(g, &kernel);
    let r = t - 0.5;
    ((0..s.len()).map(|i| s[i] && reach[i] <= r * r).collect(), depth)
}

/// The set's connected pieces: each voxel's piece, and the pieces' sizes.
fn components(g: &Grid, set: &[bool]) -> (Vec<u32>, Vec<usize>) {
    let mut label = vec![NONE; set.len()];
    let mut sizes = Vec::new();
    let mut stack = Vec::new();
    for start in 0..set.len() {
        if !set[start] || label[start] != NONE {
            continue;
        }
        let l = sizes.len() as u32;
        label[start] = l;
        stack.push(start);
        let mut n = 0;
        while let Some(i) = stack.pop() {
            n += 1;
            g.around(i, |j, _| {
                if set[j] && label[j] == NONE {
                    label[j] = l;
                    stack.push(j);
                }
            });
        }
        sizes.push(n);
    }
    (label, sizes)
}

/// The body's core: its voxels numbered, and each one's depth (cells from the core's surface).
struct Core<'a> {
    g: &'a Grid,
    id: Vec<u32>,
    vox: Vec<u32>,
    cl: Vec<f32>,
    /// Each voxel's pieces (bits; none: a bridge), the seams it lies at (the pieces that meet
    /// there), and per piece the pieces it meets at seams.
    mask: Vec<u32>,
    seam: Vec<u32>,
    meets: Vec<u32>,
}

impl Core<'_> {
    /// Whether the core is one from a voxel to the next: within a piece always; from one piece
    /// to another only at a seam where the two were cut apart, if they have any (elsewhere they
    /// only touch: a hand resting on a thigh). Pieces with no seam between them are joined
    /// wherever they overlap (a head pushed into a collar).
    fn joined(&self, u: u32, v: u32) -> bool {
        let (mu, mv) = (self.mask[u as usize], self.mask[v as usize]);
        if mu & mv != 0 || mu == 0 || mv == 0 {
            return true;
        }
        if !(0..self.meets.len()).any(|a| mu >> a & 1 == 1 && self.meets[a] & mv != 0) {
            return true;
        }
        let (su, sv) = (self.seam[u as usize], self.seam[v as usize]);
        (su & mu != 0 && su & mv != 0) || (sv & mu != 0 && sv & mv != 0)
    }
    fn around(&self, c: u32, mut f: impl FnMut(u32, f32)) {
        self.g.around(self.vox[c as usize] as usize, |j, s| {
            let n = self.id[j];
            if n != NONE && self.joined(c, n) {
                f(n, STEP[s]);
            }
        });
    }
    fn pos(&self, c: u32) -> V3 {
        self.g.centre(self.g.at(self.vox[c as usize] as usize))
    }
    /// The core voxel at a point, or the nearest within `reach` cells of it.
    fn near(&self, p: V3, reach: i64) -> Option<u32> {
        let c = self.g.cell_of(p)?;
        let mut best: Option<(i64, u32)> = None;
        for dz in -reach..=reach {
            for dy in -reach..=reach {
                for dx in -reach..=reach {
                    let (x, y, z) = (c[0] as i64 + dx, c[1] as i64 + dy, c[2] as i64 + dz);
                    if x < 0 || y < 0 || z < 0 || x >= self.g.n[0] as i64 || y >= self.g.n[1] as i64 || z >= self.g.n[2] as i64 {
                        continue;
                    }
                    let id = self.id[self.g.idx([x as usize, y as usize, z as usize])];
                    let d = dx * dx + dy * dy + dz * dz;
                    if id != NONE && best.is_none_or(|b| d < b.0) {
                        best = Some((d, id));
                    }
                }
            }
        }
        best.map(|b| b.1)
    }
}

struct Item(f32, u32);
impl PartialEq for Item {
    fn eq(&self, o: &Self) -> bool {
        self.0 == o.0
    }
}
impl Eq for Item {}
impl PartialOrd for Item {
    fn partial_cmp(&self, o: &Self) -> Option<Ordering> {
        Some(self.cmp(o))
    }
}
impl Ord for Item {
    fn cmp(&self, o: &Self) -> Ordering {
        o.0.total_cmp(&self.0)
    }
}

/// The least cost from `sources` to every core voxel within `limit`, a step from one voxel to
/// the next costing what `step` says (None: no way through), and each voxel's voxel before it.
fn spread(core: &Core, sources: &[u32], limit: f32, step: impl Fn(u32, u32, f32) -> Option<f32>) -> (Vec<f32>, Vec<u32>) {
    let n = core.vox.len();
    let mut dist = vec![f32::INFINITY; n];
    let mut pred = vec![NONE; n];
    let mut heap = BinaryHeap::new();
    for &s in sources {
        dist[s as usize] = 0.0;
        heap.push(Item(0.0, s));
    }
    while let Some(Item(d, u)) = heap.pop() {
        if d > dist[u as usize] {
            continue;
        }
        core.around(u, |v, len| {
            if let Some(c) = step(u, v, len) {
                let nd = d + c;
                if nd < dist[v as usize] && nd <= limit {
                    dist[v as usize] = nd;
                    pred[v as usize] = u;
                    heap.push(Item(nd, v));
                }
            }
        });
    }
    (dist, pred)
}

/// Each core voxel's nearest source, by distance through the core over the source's own
/// radius (so a thick limb's ground reaches further than a thin one's): the distance in
/// radii, and the source's label.
fn nearest(core: &Core, sources: &[(u32, u16, f32)], limit: f32, allow: impl Fn(u32) -> bool) -> (Vec<f32>, Vec<u16>) {
    let n = core.vox.len();
    let mut key = vec![f32::INFINITY; n];
    let mut lab = vec![u16::MAX; n];
    let mut rad = vec![1f32; n];
    let mut heap = BinaryHeap::new();
    for &(s, l, r) in sources {
        if key[s as usize] > 0.0 || r > rad[s as usize] {
            key[s as usize] = 0.0;
            lab[s as usize] = l;
            rad[s as usize] = r;
            heap.push(Item(0.0, s));
        }
    }
    while let Some(Item(d, u)) = heap.pop() {
        if d > key[u as usize] {
            continue;
        }
        let (l, r) = (lab[u as usize], rad[u as usize]);
        core.around(u, |v, len| {
            let nd = d + len / r;
            if nd < key[v as usize] && nd <= limit && allow(v) {
                key[v as usize] = nd;
                lab[v as usize] = l;
                rad[v as usize] = r;
                heap.push(Item(nd, v));
            }
        });
    }
    (key, lab)
}

fn walk(pred: &[u32], from: u32) -> Vec<u32> {
    let mut out = vec![from];
    let mut c = from;
    while pred[c as usize] != NONE {
        c = pred[c as usize];
        out.push(c);
    }
    out
}

/// A path of voxels as a line: each point the mean of those around it (a path steps from
/// voxel to voxel in a zigzag, longer than the limb it follows).
fn smooth(pts: &[V3]) -> Vec<V3> {
    let n = pts.len();
    (0..n)
        .map(|i| {
            let (a, b) = (i.saturating_sub(3), (i + 3).min(n - 1));
            let k = (i - a).min(b - i);
            let sum = (i - k..=i + k).fold([0.0; 3], |s, j| math::add(s, pts[j]));
            math::scale(sum, 1.0 / (2 * k + 1) as f64)
        })
        .collect()
}

/// The point `along` a line of points from its start.
fn point_at(line: &[V3], along: f64) -> V3 {
    let mut left = along.max(0.0);
    for w in line.windows(2) {
        let l = math::len(math::sub(w[1], w[0]));
        if left <= l && l > 0.0 {
            return math::add(w[0], math::scale(math::sub(w[1], w[0]), left / l));
        }
        left -= l;
    }
    *line.last().unwrap()
}

fn length(line: &[V3]) -> f64 {
    line.windows(2).map(|w| math::len(math::sub(w[1], w[0]))).sum()
}

struct Joint {
    name: &'static str,
    parent: Option<usize>,
    pos: V3,
}

/// The row of the chin, from how far `front` the body's middle comes at each row (up to `last`):
/// from the throat (the furthest back between rows `a` and `b`) up, where it's come halfway out to
/// the face, which is at most `reach` rows up, and no higher than where the jaw, once out, goes
/// straight up for `level` rows.
fn chin_row(front: impl Fn(usize) -> Option<usize>, a: usize, b: usize, last: usize, reach: usize, level: usize) -> Option<usize> {
    let (jt, ft) = (a..=b.max(a)).filter_map(|j| front(j).map(|f| (j, f))).min_by_key(|&(j, f)| (f, std::cmp::Reverse(j)))?;
    let up = || jt..=(jt + reach).min(last);
    let face = up().filter_map(&front).max()?;
    // (a face stands out from its throat by a few voxels at least)
    if face < ft + 3 {
        return None;
    }
    let halfway = up().find(|&j| front(j).is_some_and(|f| 2 * (f - ft.min(f)) >= face - ft))?;
    let jaw = (jt..halfway).find(|&j| front(j).is_some_and(|f| f >= ft + 3 && (j..=j + level).all(|k| front(k).is_some_and(|n| n <= f + 1))));
    Some(jaw.unwrap_or(halfway))
}

/// Gives `model` a skeleton and weights; returns notes on what was assumed.
pub fn rig(model: &mut Model) -> Result<Vec<String>, String> {
    let debug = std::env::var_os("IMOQ_IMPORT_BONES").is_some();
    let mut notes = vec!["This model has no skeleton: one was made from its shape (a person standing up +Y). Check the bones in the preview.".to_string()];
    let nv = model.vertices.len();
    if nv == 0 || model.triangles.is_empty() {
        return Err("it has no mesh".into());
    }
    let bounds = |m: &Model| -> (V3, V3) {
        let (mut lo, mut hi) = ([f64::MAX; 3], [f64::MIN; 3]);
        for v in &m.vertices {
            for k in 0..3 {
                lo[k] = lo[k].min(v.pos[k]);
                hi[k] = hi[k].max(v.pos[k]);
            }
        }
        (lo, hi)
    };
    let (lo, hi) = bounds(model);
    let (y0, h) = (lo[1], hi[1] - lo[1]);
    if h <= 0.0 {
        return Err("it is flat".into());
    }
    // Facing: the toes stick out forwards from the ankles.
    {
        let mean_z = |a: f64, b: f64| -> f64 {
            let (s, n) = model.vertices.iter().filter(|v| v.pos[1] >= y0 + a * h && v.pos[1] < y0 + b * h).fold((0.0, 0.0), |(s, n), v| (s + v.pos[2], n + 1.0));
            if n > 0.0 { s / n } else { 0.0 }
        };
        if mean_z(0.0, 0.04) < mean_z(0.06, 0.12) {
            // Turned round about the vertical (the toes pointed to -Z).
            let cx = (lo[0] + hi[0]) / 2.0;
            for v in &mut model.vertices {
                v.pos = [2.0 * cx - v.pos[0], v.pos[1], -v.pos[2]];
                v.normal = [-v.normal[0], v.normal[1], -v.normal[2]];
            }
            notes.push("It faced -Z (its toes did): turned round.".into());
        }
    }
    let (lo, hi) = bounds(model);
    // The surface with its vertices joined where they share a place (a source splits one where
    // its texture coordinates or normals jump), and each place's normal from its triangles.
    let mut weld_of: HashMap<[u64; 3], u32> = HashMap::new();
    let mut wpos: Vec<V3> = Vec::new();
    let weld: Vec<u32> = model
        .vertices
        .iter()
        .map(|v| {
            *weld_of.entry(v.pos.map(f64::to_bits)).or_insert_with(|| {
                wpos.push(v.pos);
                wpos.len() as u32 - 1
            })
        })
        .collect();
    drop(weld_of);
    let nw = wpos.len();
    let wtris: Vec<[u32; 3]> = model.triangles.iter().map(|(t, _)| t.map(|i| weld[i as usize])).collect();
    let mut wn = vec![[0.0; 3]; nw];
    for t in &wtris {
        let n = math::cross(math::sub(wpos[t[1] as usize], wpos[t[0] as usize]), math::sub(wpos[t[2] as usize], wpos[t[0] as usize]));
        for &i in t {
            wn[i as usize] = math::add(wn[i as usize], n);
        }
    }
    for n in &mut wn {
        *n = math::norm(*n);
    }
    let np = if model.parts.len() >= 2 && model.parts.len() <= 24 && model.tri_part.len() == model.triangles.len() { model.parts.len() } else { 1 };
    let tpiece = |ti: usize| -> usize { if np > 1 { (model.tri_part[ti] as usize).min(np - 1) } else { 0 } };
    let mut vpiece = vec![0usize; nv];
    for (ti, (t, _)) in model.triangles.iter().enumerate() {
        for &i in t {
            vpiece[i as usize] = tpiece(ti);
        }
    }
    let rows = std::env::var("IMOQ_AUTORIG_ROWS").ok().and_then(|v| v.parse().ok()).unwrap_or(ROWS);
    let thick = std::env::var("IMOQ_AUTORIG_THICK").ok().and_then(|v| v.parse().ok()).unwrap_or(THICK);
    let cell = h / rows as f64;
    let g = Grid { n: [0, 1, 2].map(|k| ((hi[k] - lo[k]) / cell).ceil() as usize + 7), o: [0, 1, 2].map(|k| lo[k] - 3.0 * cell), cell };
    // Each piece's voxels, and its core.
    // (a core voxel's home is the one piece it lies deepest in: where two pieces meet, their
    // voxels overlap by a layer)
    let mut solid_mask = vec![0u32; g.len()];
    let mut home = vec![u8::MAX; g.len()];
    let mut home_depth = vec![0f32; g.len()];
    for p in 0..np {
        let tris: Vec<[u32; 3]> = (0..wtris.len()).filter(|&ti| tpiece(ti) == p).map(|ti| wtris[ti]).filter(|t| t[0] != t[1] && t[1] != t[2] && t[0] != t[2]).collect();
        if tris.is_empty() {
            continue;
        }
        let mut s = solid(&g, &wpos, &tris);
        let inside = s.iter().filter(|&&x| x).count();
        surface(&g, &wpos, &tris, &mut s);
        let (mut c, depth) = open(&g, &s, thick);
        // (its small scraps of core aside: a thick hem on a cape, a pouch on a belt)
        let (label, sizes) = components(&g, &c);
        let most = sizes.iter().copied().max().unwrap_or(0);
        for i in 0..c.len() {
            if c[i] && sizes[label[i] as usize] * 10 < most {
                c[i] = false;
            }
        }
        for i in 0..g.len() {
            if s[i] {
                solid_mask[i] |= 1 << p;
            }
            if c[i] && (home[i] == u8::MAX || depth[i] > home_depth[i]) {
                home[i] = p as u8;
                home_depth[i] = depth[i];
            }
        }
        if debug {
            eprintln!("volrig: piece {} ({}): {} voxels, {} inside, {} of them core", p, model.parts.get(p).map(|s| s.as_str()).unwrap_or("all"), s.iter().filter(|&&x| x).count(), inside, c.iter().filter(|&&x| x).count());
        }
    }
    // The core in one piece: its largest, and what lies a short gap from it bridged to it (a
    // head whose neck is hidden in a collar).
    drop(home_depth);
    let mut in_core: Vec<bool> = home.iter().map(|&m| m != u8::MAX).collect();
    {
        let (label, sizes) = components(&g, &in_core);
        let Some(main) = (0..sizes.len()).max_by_key(|&l| sizes[l]) else { return Err("no part of it is thick enough to be a body".into()) };
        let total: usize = sizes.iter().sum();
        let mut joined = vec![false; sizes.len()];
        joined[main] = true;
        let reach = (0.06 * rows as f64).ceil() as usize;
        for l in 0..sizes.len() {
            if l == main || sizes[l] * 500 < total {
                continue;
            }
            // Outwards from the piece through the grid to the main one.
            let mut from: HashMap<usize, usize> = HashMap::new();
            let mut q: VecDeque<(usize, usize)> = (0..g.len()).filter(|&i| label[i] == l as u32).map(|i| (i, 0)).collect();
            for &(i, _) in &q {
                from.insert(i, usize::MAX);
            }
            let mut hit = None;
            while let Some((i, d)) = q.pop_front() {
                if label[i] == main as u32 {
                    hit = Some(i);
                    break;
                }
                if d >= reach {
                    continue;
                }
                g.around(i, |j, _| {
                    if !from.contains_key(&j) {
                        from.insert(j, i);
                        q.push_back((j, d + 1));
                    }
                });
            }
            if let Some(mut i) = hit {
                joined[l] = true;
                while i != usize::MAX {
                    in_core[i] = true;
                    i = from[&i];
                }
            }
        }
        for i in 0..g.len() {
            if label[i] != NONE && !joined[label[i] as usize] {
                in_core[i] = false;
            }
        }
    }
    // (places on a seam that is a real join; a shared place on none is two parts touching)
    let mut seam_place = vec![false; nw];
    let mut shared_place = vec![false; nw];
    let core = {
        let mut id = vec![NONE; g.len()];
        let mut vox = Vec::new();
        for i in 0..g.len() {
            if in_core[i] {
                id[i] = vox.len() as u32;
                vox.push(i as u32);
            }
        }
        let outside: Vec<bool> = in_core.iter().map(|&x| !x).collect();
        let depth = edt(&g, &outside);
        let cl = vox.iter().map(|&i| depth[i as usize].sqrt()).collect();
        // The seams: places two pieces' triangles share, in loops (a waistline, a collar);
        // each loop's ground is the ball round it.
        let mut wmask = vec![0u32; nw];
        for (ti, t) in wtris.iter().enumerate() {
            for &i in t {
                wmask[i as usize] |= 1 << tpiece(ti);
            }
        }
        let shared = |w: u32| wmask[w as usize].count_ones() >= 2;
        let mut parent: Vec<u32> = (0..nw as u32).collect();
        fn root(p: &mut [u32], mut a: u32) -> u32 {
            while p[a as usize] != a {
                p[a as usize] = p[p[a as usize] as usize];
                a = p[a as usize];
            }
            a
        }
        for t in &wtris {
            for k in 0..3 {
                let (a, b) = (t[k], t[(k + 1) % 3]);
                if shared(a) && shared(b) {
                    let (ra, rb) = (root(&mut parent, a), root(&mut parent, b));
                    if ra != rb {
                        parent[ra as usize] = rb;
                    }
                }
            }
        }
        let mut loops: HashMap<u32, (V3, f64, u32, Vec<u32>)> = HashMap::new();
        for w in 0..nw as u32 {
            shared_place[w as usize] = shared(w);
            if shared(w) {
                let e = loops.entry(root(&mut parent, w)).or_insert(([0.0; 3], 0.0, 0, Vec::new()));
                e.0 = math::add(e.0, wpos[w as usize]);
                e.2 |= wmask[w as usize];
                e.3.push(w);
            }
        }
        // A body is a tree: two parts joined at one seam (the waist) and meeting again at
        // another (a hand's fingers run into the thigh, and cut apart there) only touch at the
        // second. The seams taken largest first, one that joins parts already joined is such a
        // touch, and no way through. (The parts: each piece's own connected surfaces.)
        let mut part_of: HashMap<(u32, usize), u32> = HashMap::new();
        let mut pp: Vec<u32> = Vec::new();
        for (ti, t) in wtris.iter().enumerate() {
            let ids: Vec<u32> = t
                .iter()
                .map(|&w| {
                    *part_of.entry((w, tpiece(ti))).or_insert_with(|| {
                        pp.push(pp.len() as u32);
                        pp.len() as u32 - 1
                    })
                })
                .collect();
            for k in 1..3 {
                let (ra, rb) = (root(&mut pp, ids[0]), root(&mut pp, ids[k]));
                if ra != rb {
                    pp[ra as usize] = rb;
                }
            }
        }
        let mut seams: Vec<(V3, f64, u32, Vec<u32>)> = loops.into_values().filter(|l| l.3.len() >= 6).collect();
        seams.sort_by_key(|l| std::cmp::Reverse(l.3.len()));
        let mut meets = vec![0u32; np];
        let mut balls: Vec<(V3, f64, u32)> = Vec::new();
        for (sum, _, m, ws) in seams {
            let mut nodes: Vec<u32> = Vec::new();
            for &w in &ws {
                for a in 0..np {
                    if wmask[w as usize] >> a & 1 == 1 {
                        nodes.extend(part_of.get(&(w, a)).copied());
                    }
                }
            }
            nodes.iter_mut().for_each(|n| *n = root(&mut pp, *n));
            nodes.sort_unstable();
            nodes.dedup();
            if nodes.len() < 2 {
                if debug {
                    eprintln!("volrig: a seam of {} places between pieces {:b} joins parts already joined: a touch", ws.len(), m);
                }
                continue;
            }
            for &n in &nodes[1..] {
                let (ra, rb) = (root(&mut pp, nodes[0]), root(&mut pp, n));
                if ra != rb {
                    pp[ra as usize] = rb;
                }
            }
            ws.iter().for_each(|&w| seam_place[w as usize] = true);
            let c = math::scale(sum, 1.0 / ws.len() as f64);
            let r = ws.iter().map(|&w| math::len(math::sub(wpos[w as usize], c))).fold(0.0, f64::max) + 2.0 * g.cell;
            for a in 0..np {
                if m >> a & 1 == 1 {
                    meets[a] |= m & !(1 << a);
                }
            }
            if debug {
                eprintln!("volrig: a seam of {} places between pieces {:b}, {:.3}h up, {:.3}h across", ws.len(), m, (c[1] - y0) / h, r / h);
            }
            balls.push((c, r, m));
        }
        let mask: Vec<u32> = vox.iter().map(|&i| if home[i as usize] == u8::MAX { 0 } else { 1 << home[i as usize] }).collect();
        let seam: Vec<u32> = vox
            .iter()
            .map(|&i| {
                let p = g.centre(g.at(i as usize));
                balls.iter().filter(|b| math::len(math::sub(p, b.0)) <= b.1).fold(0, |m, b| m | b.2)
            })
            .collect();
        Core { g: &g, id, vox, cl, mask, seam, meets }
    };
    let nc = core.vox.len();
    if nc < 200 {
        return Err("no part of it is thick enough to be a body".into());
    }
    let cells = |f: f64| -> f32 { (f * rows as f64) as f32 };
    let yf = |c: u32| -> f64 { (core.pos(c)[1] - y0) / h };
    let row_of = |f: f64| -> usize { (((y0 + f * h - g.o[1]) / g.cell).floor().max(0.0) as usize).min(g.n[1] - 1) };

    // Each vertex's core: the first core voxel of its own piece a little way in under it. A
    // vertex with none is on a thin part.
    let mut vcore = vec![NONE; nv];
    for vi in 0..nv {
        let (p, n) = (wpos[weld[vi] as usize], wn[weld[vi] as usize]);
        for t in [0.6, 1.2, 1.8, 2.5, 3.2, 4.0] {
            let Some(c) = g.cell_of(math::sub(p, math::scale(n, t * g.cell))) else { continue };
            let gi = g.idx(c);
            if core.id[gi] != NONE && (home[gi] as usize == vpiece[vi] || home[gi] == u8::MAX) {
                vcore[vi] = core.id[gi];
                break;
            }
        }
    }
    // The thin parts: those joined into a large sheet (a cape) follow the trunk; the small
    // ones (fingers, a cuff, a brim) the core they hang from, found through their own piece.
    let mut sheet = vec![false; nv];
    {
        let mut parent: Vec<u32> = (0..nv as u32).collect();
        fn root(p: &mut [u32], mut a: u32) -> u32 {
            while p[a as usize] != a {
                p[a as usize] = p[p[a as usize] as usize];
                a = p[a as usize];
            }
            a
        }
        let thin = |i: usize| vcore[i] == NONE;
        let join = |a: u32, b: u32, parent: &mut Vec<u32>| {
            let (ra, rb) = (root(parent, a), root(parent, b));
            if ra != rb {
                parent[ra as usize] = rb;
            }
        };
        for (t, _) in &model.triangles {
            for k in 0..3 {
                let (a, b) = (t[k], t[(k + 1) % 3]);
                if thin(a as usize) && thin(b as usize) {
                    join(a, b, &mut parent);
                }
            }
        }
        let mut first: HashMap<(u32, usize), u32> = HashMap::new();
        for vi in 0..nv {
            if thin(vi) {
                let f = *first.entry((weld[vi], vpiece[vi])).or_insert(vi as u32);
                join(vi as u32, f, &mut parent);
            }
        }
        let mut span: HashMap<u32, (f64, f64, usize)> = HashMap::new();
        for vi in 0..nv {
            if thin(vi) {
                let r = root(&mut parent, vi as u32);
                let y = model.vertices[vi].pos[1];
                let e = span.entry(r).or_insert((y, y, 0));
                *e = (e.0.min(y), e.1.max(y), e.2 + 1);
            }
        }
        for vi in 0..nv {
            if thin(vi) {
                let (a, b, n) = span[&root(&mut parent, vi as u32)];
                sheet[vi] = b - a >= 0.2 * h && n >= 30;
            }
        }
    }
    for p in 0..np {
        let bit = 1u32 << p;
        if !(0..nv).any(|vi| vpiece[vi] == p && vcore[vi] == NONE && !sheet[vi]) {
            continue;
        }
        let mut owner = vec![NONE; g.len()];
        let mut q = VecDeque::new();
        for (c, &gi) in core.vox.iter().enumerate() {
            if home[gi as usize] as usize == p {
                owner[gi as usize] = c as u32;
                q.push_back(gi as usize);
            }
        }
        while let Some(i) = q.pop_front() {
            let o = owner[i];
            g.around(i, |j, _| {
                if owner[j] == NONE && solid_mask[j] & bit != 0 {
                    owner[j] = o;
                    q.push_back(j);
                }
            });
        }
        for vi in 0..nv {
            if vpiece[vi] == p && vcore[vi] == NONE && !sheet[vi] {
                let (pos, n) = (wpos[weld[vi] as usize], wn[weld[vi] as usize]);
                for t in [0.3, 0.0, 0.8] {
                    if let Some(c) = g.cell_of(math::sub(pos, math::scale(n, t * g.cell))) {
                        if owner[g.idx(c)] != NONE {
                            vcore[vi] = owner[g.idx(c)];
                            break;
                        }
                    }
                }
            }
        }
    }
    // (a piece with no core of its own, a pouch or a buckle: the core nearest it)
    if (0..nv).any(|vi| vcore[vi] == NONE && !sheet[vi]) {
        let mut owner: Vec<u32> = core.id.clone();
        let mut q: VecDeque<usize> = core.vox.iter().map(|&i| i as usize).collect();
        while let Some(i) = q.pop_front() {
            let o = owner[i];
            g.around(i, |j, _| {
                if owner[j] == NONE {
                    owner[j] = o;
                    q.push_back(j);
                }
            });
        }
        for vi in 0..nv {
            if vcore[vi] == NONE && !sheet[vi] {
                if let Some(c) = g.cell_of(wpos[weld[vi] as usize]) {
                    vcore[vi] = owner[g.idx(c)];
                }
            }
        }
    }

    // The trunk's middle and a place deep inside it to measure from.
    let centre_x = {
        let (s, n) = (0..nc as u32).filter(|&c| (0.35..0.8).contains(&yf(c))).fold((0.0, 0.0), |(s, n), c| (s + core.pos(c)[0], n + 1.0));
        if n > 0.0 { s / n } else { (lo[0] + hi[0]) / 2.0 }
    };
    let seed = (0..nc as u32)
        .filter(|&c| (0.4..0.7).contains(&yf(c)) && (core.pos(c)[0] - centre_x).abs() <= 0.06 * h)
        .max_by(|&a, &b| core.cl[a as usize].total_cmp(&core.cl[b as usize]))
        .ok_or("it has no trunk in the middle")?;
    // Distances through the core, plain and keeping to the middle of whatever they run through
    // (a step near the surface costs far more than one deep inside).
    let plain = |_: u32, _: u32, len: f32| Some(len);
    let middle = |_: u32, v: u32, len: f32| Some(len * (0.02 + 1.0 / (core.cl[v as usize] * core.cl[v as usize])));
    let (d0, _) = spread(&core, &[seed], f32::INFINITY, plain);
    let (_, tree) = spread(&core, &[seed], f32::INFINITY, middle);
    // The head's top, and the feet: the far ends of the core's two lowest parts.
    let head_tip = (0..nc as u32)
        .filter(|&c| (core.pos(c)[0] - centre_x).abs() <= 0.15 * h && d0[c as usize].is_finite())
        .max_by(|&a, &b| core.pos(a)[1].total_cmp(&core.pos(b)[1]))
        .ok_or("it has no head")?;
    let feet: [u32; 2] = {
        let low: Vec<bool> = (0..g.len()).map(|i| core.id[i] != NONE && g.at(i)[1] <= row_of(0.1)).collect();
        let (label, sizes) = components(&g, &low);
        let mut order: Vec<usize> = (0..sizes.len()).collect();
        order.sort_by_key(|&l| std::cmp::Reverse(sizes[l]));
        let far = |pick: &dyn Fn(u32) -> bool| (0..nc as u32).filter(|&c| low[core.vox[c as usize] as usize] && d0[c as usize].is_finite() && pick(c)).max_by(|&a, &b| d0[a as usize].total_cmp(&d0[b as usize]));
        let pair = if order.len() >= 2 && sizes[order[1]] * 8 >= sizes[order[0]] {
            (far(&|c| label[core.vox[c as usize] as usize] == order[0] as u32), far(&|c| label[core.vox[c as usize] as usize] == order[1] as u32))
        }
        else {
            // (the feet together, or in a robe: the low part's two sides)
            (far(&|c| core.pos(c)[0] >= centre_x), far(&|c| core.pos(c)[0] < centre_x))
        };
        match pair {
            (Some(a), Some(b)) => if core.pos(a)[0] >= core.pos(b)[0] { [a, b] } else { [b, a] },
            _ => return Err("it has no two feet".into()),
        }
    };
    let trunk_path = walk(&tree, head_tip);
    let leg_path = [walk(&tree, feet[0]), walk(&tree, feet[1])];
    // A leg's place at a height: its path's voxels in that row (below where it joins the other).
    let leg_at_row = |s: usize, j: usize| -> Option<V3> {
        let pts: Vec<V3> = leg_path[s].iter().filter(|&&c| g.at(core.vox[c as usize] as usize)[1] == j).map(|&c| core.pos(c)).collect();
        (!pts.is_empty()).then(|| math::scale(pts.iter().fold([0.0; 3], |a, &b| math::add(a, b)), 1.0 / pts.len() as f64))
    };
    // The crotch: going up, the first row where the legs' slices are joined with no pinch
    // between them (legs that touch still pinch in where they meet).
    let crotch_row = {
        let col = |x: f64| -> usize { (((x - g.o[0]) / g.cell).floor().max(0.0) as usize).min(g.n[0] - 1) };
        let through = |i: usize, j: usize| -> usize { (0..g.n[2]).filter(|&k| core.id[g.idx([i, j, k])] != NONE).count() };
        let mut found = None;
        for j in row_of(0.15)..=row_of(0.65) {
            match (leg_at_row(0, j), leg_at_row(1, j)) {
                (Some(a), Some(b)) => {
                    let (il, ir) = (col(a[0].min(b[0])), col(a[0].max(b[0])));
                    if ir - il < 2 {
                        found = Some(j);
                        break;
                    }
                    let pinch = (il..=ir).map(|i| through(i, j)).min().unwrap_or(0);
                    if pinch > 0 && pinch as f64 >= 0.6 * through(il, j).min(through(ir, j)) as f64 {
                        found = Some(j);
                        break;
                    }
                }
                _ if j > row_of(0.3) => {
                    found = Some(j);
                    break;
                }
                _ => {}
            }
        }
        found.unwrap_or(row_of(0.45))
    };
    let frac_of_row = |j: usize| -> f64 { (g.o[1] + (j as f64 + 0.5) * g.cell - y0) / h };
    let crotch = frac_of_row(crotch_row).clamp(0.25, 0.62);
    let hip_y = crotch + 0.04;
    let ankle_y = 0.05;
    let knee_y = (hip_y + ankle_y) / 2.0;
    // A leg's place at a height on its path, from the foot's end up to the crotch.
    let leg_at = |s: usize, f: f64| -> V3 {
        let target = y0 + f * h;
        leg_path[s]
            .iter()
            .map(|&c| core.pos(c))
            .take_while(|p| p[1] <= y0 + (crotch + 0.01) * h)
            .min_by(|a, b| (a[1] - target).abs().total_cmp(&(b[1] - target).abs()))
            .unwrap_or(core.pos(feet[s]))
    };
    // The trunk's depth at a height: the middle of the core there, front to back.
    let core_z = {
        let (s, n) = (0..nc as u32).fold((0.0, 0.0), |(s, n), c| (s + core.pos(c)[2], n + 1.0));
        s / n
    };
    let mid_z = |f: f64| -> f64 {
        let j = row_of(f);
        let (mut s, mut n) = (0.0, 0.0);
        for i in 0..g.n[0] {
            let x = g.o[0] + (i as f64 + 0.5) * g.cell;
            if (x - centre_x).abs() > 0.03 * h {
                continue;
            }
            let ks: Vec<usize> = (0..g.n[2]).filter(|&k| core.id[g.idx([i, j, k])] != NONE).collect();
            if let (Some(&a), Some(&b)) = (ks.first(), ks.last()) {
                s += g.o[2] + ((a + b) as f64 / 2.0 + 0.5) * g.cell;
                n += 1.0;
            }
        }
        if n > 0.0 { s / n } else { core_z }
    };

    // The arms: with the legs out of the way (a hand resting on a thigh is one lump with it),
    // the two far ends of what is left, measured from the trunk's line.
    let blocked: Vec<bool> = {
        let sources: Vec<(u32, u16, f32)> = leg_path.iter().flat_map(|p| p.iter().copied()).filter(|&c| yf(c) < crotch - 0.01).map(|c| (c, 0, core.cl[c as usize].max(1.5))).collect();
        let (key, _) = nearest(&core, &sources, 1.6, |_| true);
        key.iter().map(|k| k.is_finite()).collect()
    };
    let mut trunk: Vec<u32> = trunk_path.clone();
    for p in &leg_path {
        trunk.extend(p.iter().copied().filter(|&c| !blocked[c as usize]));
    }
    let (da, _) = spread(&core, &trunk, f32::INFINITY, |_, v, len| (!blocked[v as usize]).then_some(len));
    let (_, arm_tree) = spread(&core, &trunk, f32::INFINITY, |u, v, len| if blocked[v as usize] { None } else { middle(u, v, len) });
    let mut hand_tip = [NONE; 2];
    for (s, side) in [1.0, -1.0].into_iter().enumerate() {
        let tip = (0..nc as u32)
            .filter(|&c| !blocked[c as usize] && da[c as usize].is_finite() && (core.pos(c)[0] - centre_x) * side > 0.03 * h && yf(c) >= crotch - 0.25)
            .max_by(|&a, &b| da[a as usize].total_cmp(&da[b as usize]));
        match tip {
            Some(t) if da[t as usize] >= cells(0.18) => hand_tip[s] = t,
            _ => return Err("it has no two arms clear of its body".into()),
        }
    }
    struct Arm {
        shoulder: V3,
        elbow: V3,
        wrist: V3,
        tip: V3,
    }
    let mut arms: Vec<Arm> = Vec::new();
    let mut arm_lines: Vec<Vec<V3>> = Vec::new();
    for s in 0..2 {
        // From the hand's end to the trunk's line.
        let path = walk(&arm_tree, hand_tip[s]);
        let cl: Vec<f32> = path.iter().map(|&c| core.cl[c as usize]).collect();
        let line = smooth(&path.iter().map(|&c| core.pos(c)).collect::<Vec<_>>());
        let mut along = vec![0.0; line.len()];
        for i in 1..line.len() {
            along[i] = along[i - 1] + math::len(math::sub(line[i], line[i - 1]));
        }
        let total = *along.last().unwrap();
        // The arm's own thickness, from its middle; the shoulder: coming from the trunk, where
        // the path is first no deeper than an arm and stays so.
        let mut mid: Vec<f32> = (0..line.len()).filter(|&i| along[i] >= 0.25 * total && along[i] <= 0.55 * total).map(|i| cl[i]).collect();
        mid.sort_by(|a, b| a.total_cmp(b));
        let r_arm = mid.get(mid.len() / 2).copied().unwrap_or(2.0).max(1.5);
        let mut sh = line.len() - 1;
        for i in (0..line.len()).rev() {
            let ahead_ok = (0..=i).rev().take_while(|&k| along[i] - along[k] <= 0.06 * h).all(|k| cl[k] <= 1.6 * r_arm);
            if cl[i] <= 1.3 * r_arm && ahead_ok {
                sh = i;
                break;
            }
        }
        // (that is the arm's top: the joint is an arm's thickness further in; never nearer the
        // middle than a shoulder is)
        let top = sh;
        while sh + 1 < line.len() && along[sh] - along[top] < r_arm as f64 * g.cell {
            sh += 1;
        }
        while sh > 0 && (line[sh][0] - centre_x).abs() < 0.05 * h {
            sh -= 1;
        }
        // On past the core's end to the fingertips: the furthest vertex that way among those
        // the hand's end holds.
        let (near_tip, _) = spread(&core, &[hand_tip[s]], cells(0.07), plain);
        let back = (0..line.len()).find(|&i| along[i] >= 0.06 * h).unwrap_or(line.len() - 1).max(1);
        let dir = math::norm(math::sub(line[0], line[back]));
        let mut tip = math::add(line[0], math::scale(dir, 0.01 * h));
        let mut best = math::dot(math::sub(tip, line[0]), dir);
        for vi in 0..nv {
            if vcore[vi] != NONE && near_tip[vcore[vi] as usize].is_finite() {
                let d = math::dot(math::sub(model.vertices[vi].pos, line[0]), dir);
                if d > best {
                    best = d;
                    tip = model.vertices[vi].pos;
                }
            }
        }
        if debug {
            eprintln!("volrig: arm {s}: path {:.3}h, thickness {:.1} cells, shoulder at {:.3}h up and {:.3}h out", total / h, r_arm, (line[sh][1] - y0) / h, (line[sh][0] - centre_x).abs() / h);
        }
        let mut arm_line: Vec<V3> = line[..=sh].iter().rev().copied().collect();
        arm_line.push(tip);
        arm_lines.push(arm_line);
    }
    // The two shoulders evened out where they are near enough a pair (each found a little off
    // its own way): the same height, depth and distance out.
    {
        let (a, b) = (arm_lines[0][0], arm_lines[1][0]);
        let (oa, ob) = ((a[0] - centre_x).abs(), (b[0] - centre_x).abs());
        if (a[1] - b[1]).abs() < 0.06 * h && (oa - ob).abs() < 0.06 * h && (a[2] - b[2]).abs() < 0.06 * h {
            let (out, up, fwd) = ((oa + ob) / 2.0, (a[1] + b[1]) / 2.0, (a[2] + b[2]) / 2.0);
            arm_lines[0][0] = [centre_x + out, up, fwd];
            arm_lines[1][0] = [centre_x - out, up, fwd];
        }
    }
    // The joints along each arm's line from the shoulder to the fingertips, by a person's
    // proportions (upper arm, forearm and hand as 0.186, 0.146 and 0.108 of the height).
    for line in &arm_lines {
        let l = length(line);
        arms.push(Arm { shoulder: line[0], elbow: point_at(line, 0.423 * l), wrist: point_at(line, 0.755 * l), tip: *line.last().unwrap() });
        if debug {
            eprintln!("volrig: shoulder to fingertips {:.3}h", l / h);
        }
    }
    // The neck: the core's narrowest slice between the shoulders and the head.
    let top = yf(head_tip);
    let shoulder_y = arms.iter().map(|a| (a.shoulder[1] - y0) / h).fold(f64::MIN, f64::max);
    let neck = {
        let area = |j: usize| -> usize {
            let mut n = 0;
            for i in 0..g.n[0] {
                if (g.o[0] + (i as f64 + 0.5) * g.cell - centre_x).abs() <= 0.2 * h {
                    n += (0..g.n[2]).filter(|&k| core.id[g.idx([i, j, k])] != NONE).count();
                }
            }
            n
        };
        let (a, b) = (row_of(shoulder_y + 0.01), row_of(top - 0.09));
        if a < b {
            let best = (a..=b).min_by_key(|&j| area(j - 1) + area(j) + area(j + 1)).unwrap();
            frac_of_row(best)
        }
        else {
            (shoulder_y + 0.04).min(top - 0.05)
        }
    };
    // The chin, where the head turns: seen from the side, the front of the body's middle goes
    // back from the chest to the throat and comes out again at the jaw; the chin is where it has
    // come halfway out to the face. (The narrowest slice is the throat on a slim neck, but on a
    // heavy one under a wide collar it lay across the face, at the nose.) Goggles, a visor or a
    // hood's brim stand out further than the face, and halfway out to them was above the eyes: the
    // chin is no higher than where the jaw, once out, goes straight up.
    let chin = {
        let front = |j: usize| -> Option<usize> {
            let mut best = None;
            for i in 0..g.n[0] {
                if (g.o[0] + (i as f64 + 0.5) * g.cell - centre_x).abs() > 0.025 * h {
                    continue;
                }
                if let Some(k) = (0..g.n[2]).rev().find(|&k| core.id[g.idx([i, j, k])] != NONE) {
                    best = best.max(Some(k));
                }
            }
            best
        };
        let (a, b) = (row_of(shoulder_y + 0.02), row_of(top - 0.07));
        let reach = ((0.12 * h / g.cell) as usize).max(2);
        let level = ((0.025 * h / g.cell) as usize).max(2);
        chin_row(front, a, b, g.n[1] - 1, reach, level).map(frac_of_row)
    };
    if debug {
        eprintln!("volrig: {} core voxels of {:?}; crotch {crotch:.3} shoulders {shoulder_y:.3} neck {neck:.3} chin {chin:?} top {top:.3} (height {h:.1})", nc, g.n);
    }

    // The joints.
    let at = |x: f64, f: f64, z: f64| -> V3 { [x, y0 + f * h, z] };
    let mut joints: Vec<Joint> = Vec::new();
    let mut ends: Vec<V3> = Vec::new();
    let mut add = |name: &'static str, parent: Option<usize>, pos: V3| -> usize {
        joints.push(Joint { name, parent, pos });
        joints.len() - 1
    };
    // The trunk's joints stand in one upright line over the hips, as a person's spine does and a
    // game body's joints do. (Each at the middle of the core at its own height, they zig-zagged:
    // forward at a belly, back at a hood's bulk, and the fit, turning each part onto the body's
    // line, leant the waist back and stuck the stomach out.) The head turns at the skull's
    // base, level with the chin (else the neck's narrowest slice); the neck's joint is part of
    // the way up to it from the shoulders. (With the head's joint higher, in the face, the mouth
    // and chin were the neck's: the head's nod stretched the face.)
    let skull = chin.unwrap_or(neck).clamp(shoulder_y + 0.03, (top - 0.07).max(shoulder_y + 0.03));
    let neck_y = shoulder_y + (skull - shoulder_y) * 0.58;
    let spine_y = hip_y + (neck_y - hip_y) * 0.27;
    let spine1_y = hip_y + (neck_y - hip_y) * 0.64;
    let trunk_z = (leg_at(0, crotch - 0.03)[2] + leg_at(1, crotch - 0.03)[2]) / 2.0;
    let pelvis = add("pelvis", None, at(centre_x, hip_y, trunk_z));
    let spine = add("spine", Some(pelvis), at(centre_x, spine_y, trunk_z));
    let spine1 = add("spine1", Some(spine), at(centre_x, spine1_y, trunk_z));
    let neck_j = add("neck", Some(spine1), at(centre_x, neck_y, trunk_z));
    let head_at = at(centre_x, skull, trunk_z);
    add("head", Some(neck_j), head_at);
    let head_top = at(centre_x, (top - 0.04).max(skull + 0.06), mid_z((top - 0.06).max(skull + 0.05)));
    let mut tips: Vec<(usize, V3)> = Vec::new();
    let mut soles: Vec<(usize, V3, V3)> = Vec::new();
    for (s, n) in [["l thigh", "l calf", "l foot", "l toe0", "l upperarm", "l forearm", "l hand"], ["r thigh", "r calf", "r foot", "r toe0", "r upperarm", "r forearm", "r hand"]].into_iter().enumerate() {
        let (top_at, knee, ank) = (leg_at(s, crotch - 0.03), leg_at(s, knee_y), leg_at(s, ankle_y));
        let thigh = add(n[0], Some(spine), [top_at[0], y0 + hip_y * h, top_at[2]]);
        let calf = add(n[1], Some(thigh), [knee[0], y0 + knee_y * h, knee[2]]);
        // The foot: what lies near the ground on this leg's side, measured along the way it
        // points (its length's, within 35 degrees of forwards). The ankle is where the leg comes
        // down, a little over a quarter of the way from the heel; the toe joint is under the
        // ball, on the ground, as a game body's is. (Taken from the leg's path, which ends at
        // the foot's far point, one ankle sat at the heel and the other at the foot's outer
        // edge.)
        let (leg, other) = (leg_at(s, 0.12), leg_at(1 - s, 0.12));
        let near: Vec<[f64; 2]> = model
            .vertices
            .iter()
            .map(|v| v.pos)
            .filter(|p| p[1] < y0 + 0.035 * h && (p[0] - leg[0]).abs() <= (p[0] - other[0]).abs() && (p[0] - leg[0]).hypot(p[2] - leg[2]) < 0.2 * h)
            .map(|p| [p[0], p[2]])
            .collect();
        let shape = (near.len() >= 8).then(|| {
            let n = near.len() as f64;
            let m = near.iter().fold([0.0; 2], |a, p| [a[0] + p[0] / n, a[1] + p[1] / n]);
            let (cxx, cxz, czz) = near.iter().fold((0.0, 0.0, 0.0), |c, p| (c.0 + (p[0] - m[0]).powi(2), c.1 + (p[0] - m[0]) * (p[1] - m[1]), c.2 + (p[1] - m[1]).powi(2)));
            let th = 0.5 * (2.0 * cxz).atan2(cxx - czz);
            let mut ax = [th.cos(), th.sin()];
            if ax[1] < 0.0 {
                ax = [-ax[0], -ax[1]];
            }
            if ax[1] < 35f64.to_radians().cos() {
                ax = [0.0, 1.0];
            }
            let perp = [ax[1], -ax[0]];
            let along = |p: &[f64; 2]| (p[0] - m[0]) * ax[0] + (p[1] - m[1]) * ax[1];
            let across = |p: &[f64; 2]| (p[0] - m[0]) * perp[0] + (p[1] - m[1]) * perp[1];
            let (t0, t1) = near.iter().fold((f64::MAX, f64::MIN), |r, p| (r.0.min(along(p)), r.1.max(along(p))));
            let (w0, w1) = near.iter().fold((f64::MAX, f64::MIN), |r, p| (r.0.min(across(p)), r.1.max(across(p))));
            let at = move |t: f64| [m[0] + ax[0] * t + perp[0] * (w0 + w1) / 2.0, m[1] + ax[1] * t + perp[1] * (w0 + w1) / 2.0];
            (t0, t1, along(&[leg[0], leg[2]]), at)
        });
        let (foot, toe) = match shape {
            Some((t0, t1, leg_t, at)) if t1 - t0 > 0.04 * h => {
                let len = t1 - t0;
                let (a, b, e, hl) = (at(leg_t.clamp(t0 + 0.22 * len, t0 + 0.4 * len)), at(t0 + 0.72 * len), at(t1), at(t0 + 0.08 * len));
                let sole = y0 + 0.01 * h;
                let foot = add(n[2], Some(calf), [a[0], y0 + (ankle_y * h).min(0.45 * len), a[1]]);
                let toe = add(n[3], Some(foot), [b[0], sole, b[1]]);
                tips.push((toe, [e[0], sole, e[1]]));
                // (the sole and the heel are the foot's too, not the shin's above them)
                soles.push((foot, [hl[0], sole, hl[1]], [b[0], sole, b[1]]));
                (foot, toe)
            }
            _ => {
                // No foot to speak of (a peg, a robe to the ground): the leg's end, and a little before it.
                let foot = add(n[2], Some(calf), [ank[0], y0 + ankle_y * h, ank[2]]);
                let toe = add(n[3], Some(foot), [ank[0], y0 + 0.01 * h, ank[2] + 0.04 * h]);
                tips.push((toe, [ank[0], y0 + 0.01 * h, ank[2] + 0.08 * h]));
                (foot, toe)
            }
        };
        let _ = (foot, toe);
        let a = &arms[s];
        let ua = add(n[4], Some(spine1), a.shoulder);
        let fa = add(n[5], Some(ua), a.elbow);
        let hand = add(n[6], Some(fa), a.wrist);
        tips.push((hand, a.tip));
    }
    let nb = joints.len();
    for j in 0..nb {
        let end = if joints[j].name == "head" {
            head_top
        }
        else if let Some(&(_, t)) = tips.iter().find(|(k, _)| *k == j) {
            t
        }
        else {
            (0..nb).find(|&c| joints[c].parent == Some(j)).map(|c| joints[c].pos).unwrap_or(joints[j].pos)
        };
        ends.push(end);
    }

    // The bones in the core: each one's voxels along its line, and its thickness there.
    let by_name = |n: &str| joints.iter().position(|j| j.name == n).unwrap();
    let mut bone_vox: Vec<Vec<u32>> = Vec::new();
    let mut bone_r: Vec<f32> = Vec::new();
    for j in 0..nb {
        let (a, b) = (joints[j].pos, ends[j]);
        let steps = ((math::len(math::sub(b, a)) / (0.5 * g.cell)).ceil() as usize).max(1);
        let mut vox: Vec<u32> = (0..=steps).filter_map(|i| core.near(math::add(a, math::scale(math::sub(b, a), i as f64 / steps as f64)), 3)).collect();
        for &(_, a, b) in soles.iter().filter(|x| x.0 == j) {
            let n = ((math::len(math::sub(b, a)) / (0.5 * g.cell)).ceil() as usize).max(1);
            vox.extend((0..=n).filter_map(|i| core.near(math::add(a, math::scale(math::sub(b, a), i as f64 / n as f64)), 3)));
        }
        // (only those joined to the bone's start: a hand's line ends at fingertips that lie
        // against the thigh, and seeded the hand in the thigh's core)
        if let Some(&first) = vox.first() {
            let (reach, _) = spread(&core, &[first], steps as f32 * 0.75 + 6.0, plain);
            vox.retain(|&c| reach[c as usize].is_finite());
        }
        vox.sort_unstable();
        vox.dedup();
        if vox.is_empty() {
            let m = math::scale(math::add(a, b), 0.5);
            let nearest = (0..nc as u32).min_by(|&x, &y| math::len(math::sub(core.pos(x), m)).total_cmp(&math::len(math::sub(core.pos(y), m)))).unwrap();
            vox.push(nearest);
        }
        bone_r.push((vox.iter().map(|&c| core.cl[c as usize]).sum::<f32>() / vox.len() as f32).max(1.5));
        bone_vox.push(vox);
    }
    // (one thickness along a chain: the trunk's three bones share theirs, a hand has its arm's
    // and a foot its leg's; measured each by its own, the chest's wider lower bone took the
    // upper one's ground, and a forearm its thin hand's)
    for group in [vec!["pelvis", "spine", "spine1"], vec!["l upperarm", "l forearm", "l hand"], vec!["r upperarm", "r forearm", "r hand"], vec!["l thigh", "l calf", "l foot", "l toe0"], vec!["r thigh", "r calf", "r foot", "r toe0"]] {
        let js: Vec<usize> = group.iter().map(|n| by_name(n)).collect();
        let n = if group[0] == "pelvis" { 3 } else { 2 };
        let r = js[..n].iter().map(|&j| bone_r[j]).sum::<f32>() / n as f32;
        js.iter().for_each(|&j| bone_r[j] = r);
    }
    // (a neck's own line, at the spine's depth, may run behind a thin neck's core: no thinner
    // than a good part of the head's)
    {
        let (n, hd) = (by_name("neck"), by_name("head"));
        bone_r[n] = bone_r[n].max(0.6 * bone_r[hd]);
    }
    // Each voxel's own bone: the nearest, in bone thicknesses.
    let sources: Vec<(u32, u16, f32)> = (0..nb).flat_map(|j| bone_vox[j].iter().map(move |&c| (c, j as u16, 0.0))).map(|(c, j, _)| (c, j, bone_r[j as usize])).collect();
    let (_, own) = nearest(&core, &sources, f32::INFINITY, |_| true);
    // How far apart two bones are in the skeleton, in joints.
    let hops: Vec<Vec<usize>> = {
        let mut links: Vec<(usize, usize)> = vec![
            (by_name("pelvis"), by_name("spine")),
            (by_name("spine"), by_name("spine1")),
            (by_name("spine1"), by_name("neck")),
            (by_name("neck"), by_name("head")),
        ];
        for s in ["l", "r"] {
            let b = |n: &str| joints.iter().position(|j| j.name.len() == n.len() + 2 && j.name.starts_with(s) && j.name.ends_with(n)).unwrap();
            links.extend([(by_name("pelvis"), b("thigh")), (by_name("spine"), b("thigh")), (b("thigh"), b("calf")), (b("calf"), b("foot")), (b("foot"), b("toe0")), (by_name("spine1"), b("upperarm")), (by_name("neck"), b("upperarm")), (b("upperarm"), b("forearm")), (b("forearm"), b("hand"))]);
        }
        (0..nb)
            .map(|from| {
                let mut d = vec![usize::MAX; nb];
                d[from] = 0;
                let mut q = VecDeque::from([from]);
                while let Some(a) = q.pop_front() {
                    for &(x, y) in &links {
                        let other = if x == a { y } else if y == a { x } else { continue };
                        if d[other] == usize::MAX {
                            d[other] = d[a] + 1;
                            q.push_back(other);
                        }
                    }
                }
                d
            })
            .collect()
    };
    // Each bone's reach through the core, into the ground of bones near it in the skeleton
    // only; a voxel's weights from its distances to the bones that reach it.
    let mut vw = vec![0f32; nc * nb];
    for j in 0..nb {
        let (dist, _) = spread(&core, &bone_vox[j], 5.0 * bone_r[j], |_, v, len| {
            let o = own[v as usize];
            (o != u16::MAX && hops[j][o as usize] <= 2).then_some(len)
        });
        for c in 0..nc {
            if dist[c].is_finite() {
                let k = dist[c] / bone_r[j] + 0.15;
                vw[c * nb + j] = 1.0 / (k * k * k * k);
            }
        }
    }
    for c in 0..nc {
        let row = &mut vw[c * nb..(c + 1) * nb];
        let total: f32 = row.iter().sum();
        if total > 0.0 {
            row.iter_mut().for_each(|x| *x /= total);
        }
        else if own[c] != u16::MAX {
            row[own[c] as usize] = 1.0;
        }
    }

    // The vertices' weights, by the places they share (pieces meet at shared places: a seam
    // weighted two ways would open). A sheet's are the trunk's by height.
    let chain = [pelvis, spine, spine1, neck_j, by_name("head")];
    let by_height = |y: f64, out: &mut [f32]| {
        let ys: Vec<f64> = chain.iter().map(|&j| joints[j].pos[1]).collect();
        if y <= ys[0] {
            out[chain[0]] += 1.0;
            return;
        }
        for i in 0..4 {
            if y < ys[i + 1] {
                let t = ((y - ys[i]) / (ys[i + 1] - ys[i]).max(1e-9)) as f32;
                if t < 0.5 && i > 0 {
                    out[chain[i]] += 0.5 + t;
                    out[chain[i - 1]] += 0.5 - t;
                }
                else if t >= 0.5 {
                    out[chain[i]] += 1.5 - t;
                    out[chain[i + 1]] += t - 0.5;
                }
                else {
                    out[chain[i]] += 1.0;
                }
                return;
            }
        }
        let t = (((y - ys[4]) / (0.03 * h)) as f32).min(0.5);
        out[chain[4]] += 0.5 + t;
        out[chain[3]] += 0.5 - t;
    };
    // (where two parts only touch, each keeps its own: the fingers' the hand's, the thigh's
    // the leg's)
    let (weld, nw, wtris) = {
        let mut ids: HashMap<(u32, usize), u32> = HashMap::new();
        let weld: Vec<u32> = (0..nv)
            .map(|vi| {
                let w = weld[vi];
                let apart = shared_place[w as usize] && !seam_place[w as usize];
                let n = ids.len() as u32;
                // (nor does a sheet share with the body it lies against: a cape run into the
                // sleeves along a seam took half the arms' weights there, and gave the sleeves
                // half the trunk's)
                let group = if sheet[vi] { 1000 + vpiece[vi] } else if apart { vpiece[vi] } else { usize::MAX };
                *ids.entry((w, group)).or_insert(n)
            })
            .collect();
        let wtris: Vec<[u32; 3]> = model.triangles.iter().map(|(t, _)| t.map(|i| weld[i as usize])).collect();
        (weld, ids.len(), wtris)
    };
    let mut ww = vec![0f32; nw * nb];
    let mut count = vec![0f32; nw];
    let mut wsheet = vec![true; nw];
    for vi in 0..nv {
        let w = weld[vi] as usize;
        let row = &mut ww[w * nb..(w + 1) * nb];
        if sheet[vi] || vcore[vi] == NONE {
            by_height(model.vertices[vi].pos[1], row);
        }
        else {
            let c = vcore[vi] as usize;
            for j in 0..nb {
                row[j] += vw[c * nb + j];
            }
        }
        wsheet[w] &= sheet[vi];
        count[w] += 1.0;
    }
    for w in 0..nw {
        if count[w] > 0.0 {
            ww[w * nb..(w + 1) * nb].iter_mut().for_each(|x| *x /= count[w]);
        }
    }
    // Smoothed along the surface (voxels step; a sheet meets the core it hangs from over a
    // longer stretch).
    let mut near: Vec<Vec<u32>> = vec![Vec::new(); nw];
    for t in &wtris {
        for k in 0..3 {
            let (a, b) = (t[k], t[(k + 1) % 3]);
            if a != b {
                near[a as usize].push(b);
                near[b as usize].push(a);
            }
        }
    }
    for n in &mut near {
        n.sort_unstable();
        n.dedup();
    }
    for pass in 0..10 {
        let before = ww.clone();
        for w in 0..nw {
            if near[w].is_empty() || (pass >= 2 && !wsheet[w]) {
                continue;
            }
            for j in 0..nb {
                let mean = near[w].iter().map(|&o| before[o as usize * nb + j]).sum::<f32>() / near[w].len() as f32;
                ww[w * nb + j] = 0.5 * before[w * nb + j] + 0.5 * mean;
            }
        }
    }
    // The head is one solid thing: above the chin, what the trunk's bones hold is the head's
    // (a face shared with the neck bends across the mouth; and by nearness in thicknesses a
    // heavy chest's bone, thicker than the head's, took the nose and mouth: the face sheared
    // under the eyes). Over a short way below the chin it passes to the trunk's bones evenly.
    // An arm raised that high keeps its own.
    {
        let head = by_name("head");
        let trunk = [pelvis, spine, spine1, neck_j];
        let (line, band) = (joints[head].pos[1], 0.03 * h);
        let mut done = vec![false; nw];
        for vi in 0..nv {
            let w = weld[vi] as usize;
            let y = model.vertices[vi].pos[1];
            if done[w] || y <= line - band {
                continue;
            }
            done[w] = true;
            let share = (((y - (line - band)) / band) as f32).clamp(0.0, 1.0);
            let row = &mut ww[w * nb..(w + 1) * nb];
            for j in trunk {
                let moved = row[j] * share;
                row[j] -= moved;
                row[head] += moved;
            }
        }
    }
    for (vi, v) in model.vertices.iter_mut().enumerate() {
        let row = &ww[weld[vi] as usize * nb..(weld[vi] as usize + 1) * nb];
        let mut w: Vec<(usize, f64)> = (0..nb).filter(|&j| row[j] > 0.02).map(|j| (j, row[j] as f64)).collect();
        if w.is_empty() {
            w.push((pelvis, 1.0));
        }
        w.sort_by(|a, b| b.1.total_cmp(&a.1));
        w.truncate(4);
        let total: f64 = w.iter().map(|x| x.1).sum();
        w.iter_mut().for_each(|x| x.1 /= total);
        v.weights = w;
    }
    if debug {
        let thin = (0..nv).filter(|&vi| sheet[vi]).count();
        eprintln!("volrig: {} of {} vertices on sheets", thin, nv);
        for (j, jt) in joints.iter().enumerate() {
            eprintln!("volrig: {:<12} at {:.3} {:.3} {:.3} (of the height: out, up, forward), {} voxels, thickness {:.1}", jt.name, (jt.pos[0] - centre_x) / h, (jt.pos[1] - y0) / h, (jt.pos[2] - core_z) / h, bone_vox[j].len(), bone_r[j]);
        }
    }
    // IMOQ_AUTORIG_DEPTH=<png>: the core from the front and the side, each voxel in its own
    // bone's colour, the limbs' paths in white.
    if let Some(path) = std::env::var_os("IMOQ_AUTORIG_DEPTH") {
        const ZOOM: usize = 4;
        let (w, hh) = ((g.n[0] + g.n[2] + 4) * ZOOM, g.n[1] * ZOOM);
        let mut rgba = vec![0u8; w * hh * 4];
        for px in rgba.chunks_mut(4) {
            px.copy_from_slice(&[20, 22, 40, 255]);
        }
        let colour = |j: u16| -> [u8; 3] {
            [[230, 80, 80], [200, 200, 200], [120, 120, 200], [250, 130, 180], [140, 220, 120], [150, 110, 60], [240, 150, 60], [80, 210, 210], [200, 90, 220], [230, 200, 70], [90, 130, 240], [80, 200, 90], [160, 60, 60], [110, 110, 110], [60, 60, 150], [170, 80, 120], [200, 160, 60], [50, 90, 180], [40, 130, 60], [255, 255, 160]][j as usize % 20]
        };
        let mut on_path = vec![false; nc];
        for &c in trunk_path.iter().chain(&leg_path[0]).chain(&leg_path[1]).chain(&walk(&arm_tree, hand_tip[0])).chain(&walk(&arm_tree, hand_tip[1])) {
            on_path[c as usize] = true;
        }
        let mut put = |x: usize, y: usize, c: [u8; 3]| {
            for dy in 0..ZOOM {
                for dx in 0..ZOOM {
                    let o = ((hh - 1 - (y * ZOOM + dy)) * w + x * ZOOM + dx) * 4;
                    rgba[o..o + 3].copy_from_slice(&c);
                }
            }
        };
        // (from the front: the frontmost voxel; from the side: the one furthest to +X)
        for j in 0..g.n[1] {
            for i in 0..g.n[0] {
                if let Some(k) = (0..g.n[2]).rev().find(|&k| core.id[g.idx([i, j, k])] != NONE) {
                    put(i, j, colour(own[core.id[g.idx([i, j, k])] as usize]));
                }
                if (0..g.n[2]).any(|k| core.id[g.idx([i, j, k])] != NONE && on_path[core.id[g.idx([i, j, k])] as usize]) {
                    put(i, j, [255, 255, 255]);
                }
            }
            for k in 0..g.n[2] {
                if let Some(i) = (0..g.n[0]).rev().find(|&i| core.id[g.idx([i, j, k])] != NONE) {
                    put(g.n[0] + 4 + k, j, colour(own[core.id[g.idx([i, j, k])] as usize]));
                }
                if (0..g.n[0]).any(|i| core.id[g.idx([i, j, k])] != NONE && on_path[core.id[g.idx([i, j, k])] as usize]) {
                    put(g.n[0] + 4 + k, j, [255, 255, 255]);
                }
            }
        }
        let _ = crate::pictures::write_rgba(std::path::Path::new(&path), w, hh, &rgba);
    }
    model.bones = joints.iter().map(|j| Bone { name: j.name.to_string(), parent: j.parent, world: math::trans(j.pos) }).collect();
    Ok(notes)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn chin(rows: &[usize]) -> Option<usize> {
        chin_row(|j| rows.get(j).map(|f| f + 20), 0, rows.len() - 4, rows.len() - 1, 19, 4)
    }

    #[test]
    fn goggles_are_not_the_face() {
        // (two cats, measured: a bare face, and goggles far out over the brow)
        let bare = [0, 4, 5, 6, 6, 6, 6, 6, 6, 6, 7, 7, 8, 8, 9, 9, 9, 9, 9, 9, 8, 5, 4];
        let goggles = [0, 2, 3, 3, 3, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 4, 9, 10, 11, 11, 11, 10, 9];
        assert_eq!(chin(&bare), Some(2));
        assert_eq!(chin(&goggles), Some(2));
        assert_eq!(chin(&[0, 1, 1, 2, 2, 2, 2, 2]), None);
    }
}
