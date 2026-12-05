//! A skeleton for a model that has none (an .obj): a person standing up the model's +Y, arms
//! out or angled down (a T- or A-pose), found from the mesh's shape, its bones named as the
//! bodies' shared parts so the bone map needs no guessing, and each vertex weighted to the bones
//! it's nearest (by distance from each bone's line over that part's thickness, so a wide belly
//! isn't taken by the arms beside it).
//!
//! Where things are: the feet's toes point forwards (the model turned round first if they point
//! to -Z); the legs are the two clusters either side of the middle below the crotch (the highest
//! slice where nothing crosses the middle); the neck the narrowest slice in the top quarter; the
//! shoulders a little below it, inside the slice's outer edge; the hands the points furthest out
//! to each side.

use super::math::{self, V3};
use super::{Bone, Model};

struct Joint {
    name: &'static str,
    parent: Option<usize>,
    pos: V3,
}

fn mean(v: &[V3]) -> Option<V3> {
    (!v.is_empty()).then(|| math::scale(v.iter().fold([0.0; 3], |a, &b| math::add(a, b)), 1.0 / v.len() as f64))
}

/// The model seen from the front (+Z) and the back: per cell of a grid over x and y, the
/// frontmost and backmost surface's z (NaN: nothing there).
pub(crate) struct Depth {
    pub w: usize,
    pub h: usize,
    pub x0: f64,
    pub y0: f64,
    pub cell: f64,
    pub front: Vec<f64>,
    pub back: Vec<f64>,
}

impl Depth {
    pub fn of(ps: &[V3], tris: &[([u32; 3], usize)], rows: usize) -> Depth {
        let (mut lo, mut hi) = ([f64::MAX; 3], [f64::MIN; 3]);
        for p in ps {
            for k in 0..3 {
                lo[k] = lo[k].min(p[k]);
                hi[k] = hi[k].max(p[k]);
            }
        }
        let cell = (hi[1] - lo[1]).max(1e-9) / rows as f64;
        let w = (((hi[0] - lo[0]) / cell).ceil() as usize + 1).max(1);
        let h = rows + 1;
        let mut d = Depth { w, h, x0: lo[0], y0: lo[1], cell, front: vec![f64::NAN; w * h], back: vec![f64::NAN; w * h] };
        for (t, _) in tris {
            let [a, b, c] = t.map(|i| ps[i as usize]);
            let to = |p: V3| ((p[0] - d.x0) / cell, (p[1] - d.y0) / cell);
            let (pa, pb, pc) = (to(a), to(b), to(c));
            let area = (pb.0 - pa.0) * (pc.1 - pa.1) - (pc.0 - pa.0) * (pb.1 - pa.1);
            let (xl, xh) = (pa.0.min(pb.0).min(pc.0).floor().max(0.0) as usize, (pa.0.max(pb.0).max(pc.0).ceil() as usize).min(w - 1));
            let (yl, yh) = (pa.1.min(pb.1).min(pc.1).floor().max(0.0) as usize, (pa.1.max(pb.1).max(pc.1).ceil() as usize).min(h - 1));
            for y in yl..=yh {
                for x in xl..=xh {
                    let (px, py) = (x as f64 + 0.5, y as f64 + 0.5);
                    let z = if area.abs() < 1e-12 {
                        // (edge-on: its vertices' cells only)
                        let near = [pa, pb, pc].iter().any(|q| (q.0 - px).abs() <= 0.5 && (q.1 - py).abs() <= 0.5);
                        if !near {
                            continue;
                        }
                        a[2].max(b[2]).max(c[2])
                    }
                    else {
                        let w0 = ((pb.0 - px) * (pc.1 - py) - (pc.0 - px) * (pb.1 - py)) / area;
                        let w1 = ((pc.0 - px) * (pa.1 - py) - (pa.0 - px) * (pc.1 - py)) / area;
                        let w2 = 1.0 - w0 - w1;
                        if w0 < -1e-6 || w1 < -1e-6 || w2 < -1e-6 {
                            continue;
                        }
                        w0 * a[2] + w1 * b[2] + w2 * c[2]
                    };
                    let i = y * w + x;
                    if d.front[i].is_nan() || z > d.front[i] {
                        d.front[i] = z;
                    }
                    if d.back[i].is_nan() || z < d.back[i] {
                        d.back[i] = z;
                    }
                }
            }
        }
        d
    }

    /// A picture of it (front depth, near bright), top row first.
    pub fn write(&self, path: &std::path::Path) -> Result<(), String> {
        let (lo, hi) = self.front.iter().filter(|z| !z.is_nan()).fold((f64::MAX, f64::MIN), |(a, b), &z| (a.min(z), b.max(z)));
        let mut rgba = vec![0u8; self.w * self.h * 4];
        for y in 0..self.h {
            for x in 0..self.w {
                let z = self.front[(self.h - 1 - y) * self.w + x];
                let o = (y * self.w + x) * 4;
                if z.is_nan() {
                    rgba[o..o + 4].copy_from_slice(&[0, 0, 40, 255]);
                }
                else {
                    let v = (((z - lo) / (hi - lo).max(1e-9)) * 255.0) as u8;
                    rgba[o..o + 4].copy_from_slice(&[v, v, v, 255]);
                }
            }
        }
        crate::pictures::write_rgba(path, self.w, self.h, &rgba)
    }
}

/// Gives `model` a skeleton and weights; returns notes on what was assumed.
pub fn rig(model: &mut Model) -> Result<Vec<String>, String> {
    let mut notes = vec!["This model has no skeleton: one was made from its shape (a person standing up +Y, arms out or angled down). Check the bones in the preview.".to_string()];
    let ps: Vec<V3> = model.vertices.iter().map(|v| v.pos).collect();
    let (y0, y1) = ps.iter().fold((f64::MAX, f64::MIN), |(a, b), p| (a.min(p[1]), b.max(p[1])));
    let h = y1 - y0;
    if h <= 0.0 {
        return Err("The model is flat.".into());
    }
    let band = |lo: f64, hi: f64| -> Vec<V3> { ps.iter().copied().filter(|p| p[1] >= y0 + lo * h && p[1] < y0 + hi * h).collect() };
    let centre_x = {
        let (a, b) = ps.iter().fold((f64::MAX, f64::MIN), |(a, b), p| (a.min(p[0]), b.max(p[0])));
        (a + b) / 2.0
    };
    // Facing: the toes stick out forwards from the ankles.
    let low = band(0.0, 0.04);
    let ankle = band(0.06, 0.12);
    let (zl, za) = (mean(&low).map(|m| m[2]).unwrap_or(0.0), mean(&ankle).map(|m| m[2]).unwrap_or(0.0));
    let turned = zl < za;
    if turned {
        // Turned round about the vertical (the toes pointed to -Z).
        for v in &mut model.vertices {
            v.pos = [2.0 * centre_x - v.pos[0], v.pos[1], -v.pos[2]];
            v.normal = [-v.normal[0], v.normal[1], -v.normal[2]];
        }
        notes.push("It faced -Z (its toes did): turned round.".into());
    }
    let ps: Vec<V3> = model.vertices.iter().map(|v| v.pos).collect();
    // The body seen from the front with the thin parts left out: a cell is solid where the
    // surfaces in it lie well apart front to back (an arm, a leg, the trunk), not where a thin
    // sheet alone hangs (a cape or a coat's tail, which hid the crotch and took the arms' place).
    let rows = 200usize;
    let d = Depth::of(&ps, &model.triangles, rows);
    let thick = 0.028 * h;
    let solid = |c: isize, r: isize| -> bool {
        if c < 0 || r < 0 || c as usize >= d.w || r as usize >= d.h {
            return false;
        }
        let i = r as usize * d.w + c as usize;
        !d.front[i].is_nan() && d.front[i] - d.back[i] >= thick
    };
    let row_of = |yf: f64| -> isize { ((yf * h) / d.cell).round() as isize };
    let col_of = |x: f64| -> isize { ((x - d.x0) / d.cell - 0.5).round() as isize };
    let x_of = |c: isize| -> f64 { d.x0 + (c as f64 + 0.5) * d.cell };
    // Solid runs across a row (gaps of one cell bridged).
    let runs = |r: isize| -> Vec<(isize, isize)> {
        let mut out: Vec<(isize, isize)> = Vec::new();
        for c in 0..d.w as isize {
            if solid(c, r) {
                match out.last_mut() {
                    Some(last) if c - last.1 <= 2 => last.1 = c,
                    _ => out.push((c, c)),
                }
            }
        }
        out
    };
    let centre_x = {
        let (mut lo, mut hi) = (isize::MAX, isize::MIN);
        for r in row_of(0.3)..row_of(0.9) {
            for (a, b) in runs(r) {
                lo = lo.min(a);
                hi = hi.max(b);
            }
        }
        if lo <= hi { (x_of(lo) + x_of(hi)) / 2.0 } else { centre_x }
    };
    let cc = col_of(centre_x);
    let central = |r: isize| -> Option<(isize, isize)> {
        let rs = runs(r);
        rs.iter().copied().find(|&(a, b)| a <= cc + 1 && b >= cc - 1).or_else(|| rs.iter().copied().min_by_key(|&(a, b)| (a - cc).abs().min((b - cc).abs())))
    };
    if let Some(p) = std::env::var_os("IMOQ_AUTORIG_DEPTH") {
        let _ = d.write(std::path::Path::new(&p));
    }
    // A slice of the surface: where the triangles' edges cross the plane at that height (dense
    // however few vertices a low-poly model has), the outline sampled at a few heights in a band.
    let edges: Vec<(V3, V3)> = model.triangles.iter().flat_map(|(t, _)| [(t[0], t[1]), (t[1], t[2]), (t[2], t[0])]).map(|(a, b)| (ps[a as usize], ps[b as usize])).collect();
    let cut = |y: f64| -> Vec<V3> {
        edges
            .iter()
            .filter(|(a, b)| (a[1] - y) * (b[1] - y) <= 0.0 && a[1] != b[1])
            .map(|(a, b)| {
                let t = (y - a[1]) / (b[1] - a[1]);
                math::add(*a, math::scale(math::sub(*b, *a), t))
            })
            .collect()
    };
    let band = |lo: f64, hi: f64| -> Vec<V3> { [0.0, 0.5, 0.999].iter().flat_map(|f| cut(y0 + (lo + (hi - lo) * f) * h)).collect() };
    // The crotch: scanning up, the highest row where the middle is still open between the legs.
    let mut crotch = None;
    for r in row_of(0.1)..row_of(0.7) {
        let closed = (cc - 1..=cc + 1).any(|c| solid(c, r));
        if closed {
            if crotch.is_some() {
                break;
            }
        }
        else {
            crotch = Some(r);
        }
    }
    let crotch = crotch.map(|r| r as f64 * d.cell / h).filter(|&c| c > 0.15).unwrap_or(0.45);
    // A leg in a row: that side's solid run nearest the middle; its middle across, and its depth
    // half its width behind its front (a leg's round).
    let leg_at = |side: f64, yf: f64| -> Option<(V3, f64)> {
        let r = row_of(yf);
        let run = runs(r).into_iter().filter(|&(a, b)| ((a + b) as f64 / 2.0 - cc as f64) * side > 0.0).min_by_key(|&(a, b)| if side > 0.0 { a - cc } else { cc - b })?;
        let mid = (run.0 + run.1) / 2;
        let half = (run.1 - run.0 + 1) as f64 * d.cell / 2.0;
        let front = d.front[r as usize * d.w + mid as usize];
        Some(([x_of(mid), y0 + yf * h, front - half], half))
    };
    let leg = |side: f64, lo: f64, hi: f64| -> Option<V3> {
        let ps: Vec<V3> = [lo, (lo + hi) / 2.0, hi].iter().filter_map(|&y| leg_at(side, y).map(|l| l.0)).collect();
        mean(&ps)
    };
    // The neck: the narrowest middle run from 0.75 to 0.93 of the height.
    let width = |lo: f64, hi: f64| -> f64 {
        let ws: Vec<f64> = (row_of(lo)..=row_of(hi)).filter_map(|r| central(r)).map(|(a, b)| (b - a + 1) as f64 * d.cell).collect();
        if ws.is_empty() { 0.0 } else { ws.iter().sum::<f64>() / ws.len() as f64 }
    };
    let mut neck = 0.85;
    let mut best = f64::MAX;
    let mut k = 0.75;
    while k < 0.93 {
        let w = width(k, k + 0.01);
        if w > 0.0 && w < best {
            best = w;
            neck = k;
        }
        k += 0.005;
    }
    let mid_z = |lo: f64, hi: f64| -> f64 {
        let b: Vec<V3> = band(lo, hi).into_iter().filter(|p| (p[0] - centre_x).abs() < 0.08 * h).collect();
        mean(&b).map(|m| m[2]).unwrap_or(0.0)
    };
    let shoulder_y = neck - 0.05;
    let shoulder_half = (width(shoulder_y - 0.01, shoulder_y + 0.01) / 2.0 - 0.04 * h).max(0.06 * h);
    let at = |x: f64, yf: f64, z: f64| -> V3 { [centre_x + x, y0 + yf * h, z] };
    let hip_y = crotch + 0.04;
    let ankle_y = 0.05;
    let knee_y = (hip_y + ankle_y) / 2.0;
    // Each arm: the solid cells beside the trunk's own run from the hips' height up to the
    // shoulders, the largest piece on that side (a hand hanging by the hips, an arm held out).
    let arm_cells = |side: f64| -> Vec<(isize, isize)> {
        let (r0, r1) = (row_of((crotch - 0.15).max(0.05)), row_of(shoulder_y + 0.03));
        let mut free = std::collections::HashSet::new();
        for r in r0..=r1 {
            let cen = central(r);
            for (a, b) in runs(r) {
                if Some((a, b)) == cen && r >= row_of(crotch) {
                    continue;
                }
                // (below the crotch, the legs' runs aren't arms either)
                if r < row_of(crotch) && leg_at(side, r as f64 * d.cell / h).is_some_and(|(p, half)| {
                    let m = col_of(p[0]);
                    let hw = (half / d.cell).ceil() as isize;
                    a <= m + hw && b >= m - hw
                }) {
                    continue;
                }
                for c in a..=b {
                    if ((c - cc) as f64) * side > 0.0 {
                        free.insert((c, r));
                    }
                }
            }
        }
        let mut best: Vec<(isize, isize)> = Vec::new();
        let mut seen = std::collections::HashSet::new();
        for &start in &free {
            if !seen.insert(start) {
                continue;
            }
            let mut piece = vec![start];
            let mut k = 0;
            while k < piece.len() {
                let (c, r) = piece[k];
                k += 1;
                for (dc, dr) in [(1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)] {
                    let n = (c + dc, r + dr);
                    if free.contains(&n) && seen.insert(n) {
                        piece.push(n);
                    }
                }
            }
            if piece.len() > best.len() {
                best = piece;
            }
        }
        best
    };
    let mut joints: Vec<Joint> = Vec::new();
    let mut add = |name: &'static str, parent: Option<usize>, pos: V3| -> usize {
        joints.push(Joint { name, parent, pos });
        joints.len() - 1
    };
    let pelvis = add("pelvis", None, at(0.0, hip_y, mid_z(hip_y - 0.02, hip_y + 0.02)));
    let spine = add("spine", Some(pelvis), at(0.0, hip_y + (neck - hip_y) * 0.3, mid_z(0.55, 0.6)));
    let spine1 = add("spine1", Some(spine), at(0.0, hip_y + (neck - hip_y) * 0.65, mid_z(0.65, 0.7)));
    let neck_j = add("neck", Some(spine1), at(0.0, neck, mid_z(neck - 0.01, neck + 0.01)));
    add("head", Some(neck_j), at(0.0, neck + 0.03, mid_z(neck + 0.03, neck + 0.08)));
    let mut hand_tips = Vec::new();
    let mut toe_tips: Vec<(usize, V3)> = Vec::new();
    let mut arm_sets: Vec<std::collections::HashSet<(isize, isize)>> = Vec::new();
    let mut leg_half: Vec<Vec<f64>> = Vec::new();
    let mut arm_half: Vec<f64> = Vec::new();
    let mut armpit = shoulder_y - 0.08;
    for (side, s) in [(1.0, "l"), (-1.0, "r")] {
        let knee = leg(side, knee_y - 0.02, knee_y + 0.02).unwrap_or(at(side * 0.08 * h, knee_y, 0.0));
        let ank = leg(side, ankle_y, ankle_y + 0.04).unwrap_or(at(side * 0.08 * h, ankle_y, 0.0));
        let top = leg(side, crotch - 0.06, crotch - 0.01).unwrap_or(knee);
        let names = if s == "l" { ["l thigh", "l calf", "l foot", "l toe0", "l upperarm", "l forearm", "l hand"] } else { ["r thigh", "r calf", "r foot", "r toe0", "r upperarm", "r forearm", "r hand"] };
        let thigh = add(names[0], Some(spine), [top[0], y0 + hip_y * h, top[2]]);
        let calf = add(names[1], Some(thigh), [knee[0], y0 + knee_y * h, knee[2]]);
        let foot = add(names[2], Some(calf), [ank[0], y0 + ankle_y * h, ank[2]]);
        // The toes: the foot's front at the bottom.
        let toes: Vec<V3> = band(0.0, 0.04).into_iter().filter(|p| (p[0] - centre_x) * side > 0.0).collect();
        let tip = toes.iter().copied().max_by(|a, b| a[2].total_cmp(&b[2])).unwrap_or(ank);
        let toe = add(names[3], Some(foot), [ank[0], y0 + 0.02 * h, (ank[2] + tip[2]) / 2.0]);
        toe_tips.push((toe, [ank[0], y0 + 0.02 * h, tip[2]]));
        leg_half.push((0..=rows).map(|r| leg_at(side, r as f64 * d.cell / h).map(|l| l.1).unwrap_or(0.05 * h)).collect());
        // The arm: from the shoulder to its piece's cell furthest from it (a hand held out or
        // hanging), else the furthest point out above the hips.
        let sh = at(side * shoulder_half, shoulder_y, mid_z(shoulder_y - 0.02, shoulder_y + 0.02));
        let cells = arm_cells(side);
        // Its thickness: its cells' area over its length (an arm hanging against a cape, the
        // cape behind it is further than that).
        let solid_end = cells.iter().copied().max_by(|a, b| {
            let da = math::len(math::sub([x_of(a.0), a.1 as f64 * d.cell + y0, sh[2]], sh));
            let db = math::len(math::sub([x_of(b.0), b.1 as f64 * d.cell + y0, sh[2]], sh));
            da.total_cmp(&db)
        });
        let half = match solid_end {
            Some((c, r)) if cells.len() > 8 => {
                let l = math::len(math::sub([x_of(c), y0 + r as f64 * d.cell, sh[2]], sh));
                (cells.len() as f64 * d.cell * d.cell / l.max(1e-9) / 2.0).clamp(0.02 * h, 0.06 * h)
            }
            _ => 0.04 * h,
        };
        // A place along the arm at its own depth: its front there less its half thickness (the
        // trunk's middle put a hanging arm's bones back in the cape behind it).
        let set: std::collections::HashSet<(isize, isize)> = cells.iter().copied().collect();
        let at_depth = |p: V3| -> V3 {
            let (c, r) = (col_of(p[0]), row_of((p[1] - y0) / h));
            if set.contains(&(c, r)) {
                [p[0], p[1], d.front[r as usize * d.w + c as usize] - half]
            }
            else {
                p
            }
        };
        let out = match solid_end {
            Some((c, r)) if cells.len() > 8 => {
                let front = d.front[r as usize * d.w + c as usize];
                let solid_tip = [x_of(c), y0 + r as f64 * d.cell, front - half];
                // On to the fingers (too thin to count as solid): the vertex nearby furthest
                // from the shoulder, no further back than the arm (a cape hangs behind it).
                ps.iter()
                    .copied()
                    .filter(|p| math::len(math::sub(*p, solid_tip)) < 0.07 * h && p[2] > front - 2.0 * half)
                    .max_by(|a, b| math::len(math::sub(*a, sh)).total_cmp(&math::len(math::sub(*b, sh))))
                    .unwrap_or(solid_tip)
            }
            _ => ps.iter().copied().filter(|p| p[1] > y0 + crotch * h).max_by(|a, b| ((a[0] - centre_x) * side).total_cmp(&((b[0] - centre_x) * side))).unwrap_or(at(side * 0.4 * h, 0.6, 0.0)),
        };
        if let Some(top) = cells.iter().map(|c| c.1).max() {
            armpit = armpit.max((top as f64 * d.cell / h).min(shoulder_y - 0.02));
        }
        arm_half.push(half);
        let dv = math::sub(out, sh);
        let len = math::len(dv);
        let dir = math::scale(dv, 1.0 / len.max(1e-9));
        let wrist = at_depth(math::add(sh, math::scale(dir, (len - 0.09 * h).max(len * 0.6))));
        let elbow = at_depth(math::scale(math::add(sh, wrist), 0.5));
        // The shoulder at its elbow's depth (straight above a hanging arm's, in line with a
        // held-out one's): the trunk's middle put it back in a cape draped over it.
        let sh = if set.contains(&(col_of(elbow[0]), row_of((elbow[1] - y0) / h))) { [sh[0], sh[1], elbow[2]] } else { sh };
        arm_sets.push(set);
        let ua = add(names[4], Some(spine1), sh);
        let fa = add(names[5], Some(ua), elbow);
        let hand = add(names[6], Some(fa), wrist);
        hand_tips.push((hand, out));
    }
    // Arms of very different lengths: the longer took in a cape's flare beside it (the two
    // fuse seen from the front), so it becomes the shorter one mirrored.
    if hand_tips.len() == 2 {
        let reach = |k: usize| math::len(math::sub(hand_tips[k].1, joints[hand_tips[k].0 - 2].pos));
        let (r0, r1) = (reach(0), reach(1));
        if r0.max(r1) > 1.15 * r0.min(r1) {
            let (short, long) = if r0 < r1 { (0, 1) } else { (1, 0) };
            let flip = |p: V3| [2.0 * centre_x - p[0], p[1], p[2]];
            for k in 0..3 {
                let p = flip(joints[hand_tips[short].0 - k].pos);
                joints[hand_tips[long].0 - k].pos = p;
            }
            hand_tips[long].1 = flip(hand_tips[short].1);
            arm_half[long] = arm_half[short];
            let mirrored: std::collections::HashSet<(isize, isize)> = arm_sets[short].iter().map(|&(c, r)| (col_of(2.0 * centre_x - x_of(c)), r)).collect();
            arm_sets[long] = mirrored;
            if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
                eprintln!("autorig: arms reach {r0:.1} and {r1:.1}: the longer is the shorter mirrored");
            }
        }
    }
    // Weights, by region: the head (all above the neck, a hat's brim or a hood included) to the
    // head; each arm (its cells, or out past the shoulder above the armpit, and near its bones)
    // and each leg (below the crotch and near its bones) to its own bones; the rest, a cape or a
    // coat's tail included, to the trunk's (split between the legs, a cape tore as they moved).
    // Within a region, the nearest part's bone, blended with the next part where a vertex lies
    // between them (each vertex nearest a part by plain distance: a thick belly's reach had
    // taken the arms and hat).
    let children: Vec<Vec<usize>> = (0..joints.len()).map(|j| (0..joints.len()).filter(|&c| joints[c].parent == Some(j)).collect()).collect();
    let segment_end = |j: usize| -> V3 {
        if let Some(&(_, tip)) = hand_tips.iter().chain(&toe_tips).find(|(hj, _)| *hj == j) {
            return tip;
        }
        match children[j].first() {
            Some(&c) => joints[c].pos,
            None => joints[j].pos,
        }
    };
    let ends: Vec<V3> = (0..joints.len()).map(segment_end).collect();
    let dist = |p: V3, a: V3, b: V3| -> f64 {
        let ab = math::sub(b, a);
        let t = (math::dot(math::sub(p, a), ab) / math::dot(ab, ab).max(1e-12)).clamp(0.0, 1.0);
        math::len(math::sub(p, math::add(a, math::scale(ab, t))))
    };
    let by_name = |n: &str| joints.iter().position(|j| j.name == n);
    let chain = |names: &[&str]| -> Vec<usize> { names.iter().filter_map(|n| by_name(n)).collect() };
    let trunk = chain(&["pelvis", "spine", "spine1", "neck"]);
    let arms = [chain(&["l upperarm", "l forearm", "l hand"]), chain(&["r upperarm", "r forearm", "r hand"])];
    let legs = [chain(&["l thigh", "l calf", "l foot", "l toe0"]), chain(&["r thigh", "r calf", "r foot", "r toe0"])];
    let torso_at: Vec<(f64, f64)> = (0..=rows as isize).map(|r| central(r).map(|(a, b)| (x_of(a) - centre_x - d.cell / 2.0, x_of(b) - centre_x + d.cell / 2.0)).unwrap_or((0.0, 0.0))).collect();
    let tor = |yf: f64| torso_at[(row_of(yf.clamp(0.0, 1.0)) as usize).min(rows)];
    let (al, ar) = tor(armpit);
    let neck_y = neck;
    if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
        eprintln!("autorig: crotch {crotch:.3} neck {neck:.3} shoulders {shoulder_y:.3} armpit {armpit:.3} (height {h:.1})");
    }
    // A model in pieces (a cape apart from the body under it): a piece follows only the limbs
    // it wraps round (straight out from points along the limb's bones, it lies on three sides
    // or more); a cape wraps none and follows the trunk alone (given the arms' share by
    // nearness, it bent with the arms like dough).
    let nparts = model.parts.len().max(1);
    let vpart: Vec<usize> = {
        let mut vp = vec![0usize; model.vertices.len()];
        if model.tri_part.len() == model.triangles.len() {
            for ((t, _), &p) in model.triangles.iter().zip(&model.tri_part) {
                for &i in t {
                    vp[i as usize] = p as usize;
                }
            }
        }
        vp
    };
    let limbs: [&[usize]; 4] = [&arms[0], &arms[1], &legs[0], &legs[1]];
    // Which pieces lie round each limb: its vertices close round the limb's bones (within the
    // limb's half thickness) counted by piece; a piece wraps it with a third of the most or
    // more. (Rays straight out from the bones, tried first, slipped through a reduced
    // sleeve's gaps and hit the cape behind.)
    let wraps: Vec<[bool; 4]> = if nparts == 1 {
        vec![[true; 4]]
    }
    else {
        // Per limb, points along its bones; at each, a piece's vertices within reach sorted
        // into eight directions round the bone. A piece round the limb fills six or more.
        let mut wr = vec![[false; 4]; nparts];
        for li in 0..4 {
            let mut round = vec![(0usize, 0usize); nparts];
            for &j in limbs[li] {
                let (a, b) = (joints[j].pos, ends[j]);
                let axis = math::sub(b, a);
                let l = math::len(axis);
                if l < 1e-9 {
                    continue;
                }
                let ax = math::scale(axis, 1.0 / l);
                let u = math::norm(math::cross(ax, if ax[1].abs() < 0.9 { [0.0, 1.0, 0.0] } else { [1.0, 0.0, 0.0] }));
                let w = math::cross(ax, u);
                for f in [0.25, 0.5, 0.75] {
                    let o = math::add(a, math::scale(axis, f));
                    let r = 1.6 * if li < 2 { arm_half[li] } else { leg_half[li - 2][(row_of((o[1] - y0) / h).clamp(0, rows as isize) as usize).min(rows)] };
                    // (round each piece's own middle there: bones a little off a sleeve's
                    // middle saw it on one side only)
                    let mut near: Vec<Vec<(f64, f64)>> = vec![Vec::new(); nparts];
                    for (vi, &p) in ps.iter().enumerate() {
                        let q = math::sub(p, o);
                        let along = math::dot(q, ax);
                        if along.abs() > 0.15 * l {
                            continue;
                        }
                        let (x, y) = (math::dot(q, u), math::dot(q, w));
                        if x * x + y * y > r * r {
                            continue;
                        }
                        near[vpart.get(vi).copied().unwrap_or(0).min(nparts - 1)].push((x, y));
                    }
                    let bins: Vec<u8> = near
                        .iter()
                        .map(|pts| {
                            if pts.len() < 6 {
                                return 0;
                            }
                            let (cx, cy) = pts.iter().fold((0.0, 0.0), |a, p| (a.0 + p.0, a.1 + p.1));
                            let (cx, cy) = (cx / pts.len() as f64, cy / pts.len() as f64);
                            pts.iter().fold(0u8, |m, p| {
                                let k = ((((p.1 - cy).atan2(p.0 - cx)) + std::f64::consts::PI) / (2.0 * std::f64::consts::PI) * 8.0) as usize;
                                m | 1 << k.min(7)
                            })
                        })
                        .collect();
                    for (part, &bm) in bins.iter().enumerate() {
                        round[part].1 += 1;
                        if bm.count_ones() >= 6 {
                            round[part].0 += 1;
                        }
                    }
                }
            }
            for part in 0..nparts {
                let (inside, total) = round[part];
                wr[part][li] = total > 0 && inside * 5 >= total * 2;
                if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
                    eprintln!("autorig: piece {} round limb {li} at {inside} of {total}", model.parts[part]);
                }
            }
        }
        wr
    };
    if nparts > 1 && std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
        for (p, w) in wraps.iter().enumerate() {
            eprintln!("autorig: piece {} wraps arms {} {} legs {} {}", model.parts[p], w[0], w[1], w[2], w[3]);
        }
    }
    let head_j = by_name("head");
    let chain_dist = |p: V3, ch: &[usize]| ch.iter().map(|&j| dist(p, joints[j].pos, ends[j])).fold(f64::MAX, f64::min);
    for (vi, v) in model.vertices.iter_mut().enumerate() {
        let p = v.pos;
        let yf = (p[1] - y0) / h;
        let x = p[0] - centre_x;
        let si = if x >= 0.0 { 0 } else { 1 };
        let (tl, tr) = tor(yf);
        // The chin and the neck under it: from the neck's joint to its head's in a blend (a
        // short neck's chin sits at the neck: held by the neck alone, it stayed as the head
        // turned and the mouth stretched).
        let (b0, b1) = (neck_y - 0.02, neck_y + 0.04);
        if let (Some(hj), Some(nj)) = (head_j, by_name("neck")) {
            if yf > b0 && yf < b1 && (x.abs() < (tr - tl) / 2.0 + 0.02 * h) {
                let w = ((yf - b0) / (b1 - b0)).clamp(0.0, 1.0);
                v.weights = vec![(hj, w), (nj, 1.0 - w)];
                continue;
            }
        }
        let cell = (col_of(p[0]), row_of(yf));
        let near_cells = (-1..=1).any(|dc| (-1..=1).any(|dr| arm_sets[si].contains(&(cell.0 + dc, cell.1 + dr))));
        // The nearest part's bone in a region, blended with the next part where a vertex lies
        // between them.
        let nearest = |region: &[usize]| -> Vec<(usize, f64)> {
            let mut scores: Vec<(usize, f64)> = region.iter().map(|&j| (j, dist(p, joints[j].pos, ends[j]))).collect();
            scores.sort_by(|a, b| a.1.total_cmp(&b.1));
            let blend = 0.03 * h;
            match scores.get(1) {
                Some(&b) if (joints[scores[0].0].parent == Some(b.0) || joints[b.0].parent == Some(scores[0].0)) && b.1 - scores[0].1 < blend => {
                    let wa = 0.5 + 0.5 * (b.1 - scores[0].1) / blend;
                    vec![(scores[0].0, wa), (b.0, 1.0 - wa)]
                }
                _ => vec![(scores[0].0, 1.0)],
            }
        };
        // A limb's share: all of it near its bones, none past `outer` (cloth hanging off it,
        // a cape behind an arm or a leg, stretches to the trunk instead of tearing).
        let limb = |chain: &[usize], inner: f64, outer: f64| -> f64 { ((outer - chain_dist(p, chain)) / (outer - inner).max(1e-9)).clamp(0.0, 1.0) };
        let (share, part): (f64, &[usize]) = if yf >= b1 {
            v.weights = head_j.map(|j| vec![(j, 1.0)]).unwrap_or_default();
            continue;
        }
        else if yf < shoulder_y + 0.05 && (near_cells || (yf > armpit && (x > ar || x < al)) || chain_dist(p, &arms[si]) < arm_half[si]) {
            // (a sleeve in a piece of its own, the cape apart, follows the arm out to a flared
            // cuff and the fingers: the narrow reach for cloth off an arm left them to the
            // trunk, stretched from the hand to the hip)
            let (inner, outer) = if nparts > 1 { (2.5 * arm_half[si], 3.5 * arm_half[si] + 0.01 * h) } else { (1.15 * arm_half[si], 1.8 * arm_half[si] + 0.01 * h) };
            (limb(&arms[si], inner, outer), &arms[si])
        }
        else if yf < crotch {
            let half = leg_half[si][(row_of(yf).max(0) as usize).min(rows)];
            (limb(&legs[si], 1.3 * half + 0.01 * h, 2.2 * half + 0.05 * h), &legs[si])
        }
        else {
            (0.0, &arms[si])
        };
        // (a piece that doesn't wrap this limb doesn't follow it)
        let li = if std::ptr::eq(part, &arms[0][..]) { 0 } else if std::ptr::eq(part, &arms[1][..]) { 1 } else if std::ptr::eq(part, &legs[0][..]) { 2 } else { 3 };
        let share = if wraps[vpart[vi].min(nparts - 1)][li] { share } else { 0.0 };
        let mut w: Vec<(usize, f64)> = Vec::new();
        if share > 0.0 && !part.is_empty() {
            w.extend(nearest(part).into_iter().map(|(j, x)| (j, x * share)));
        }
        if share < 1.0 && !trunk.is_empty() {
            w.extend(nearest(&trunk).into_iter().map(|(j, x)| (j, x * (1.0 - share))));
        }
        w.sort_by(|a, b| b.1.total_cmp(&a.1));
        w.truncate(4);
        let total: f64 = w.iter().map(|x| x.1).sum();
        if total > 0.0 {
            w.iter_mut().for_each(|x| x.1 /= total);
        }
        v.weights = w;
    }
    model.bones = joints.iter().map(|j| Bone { name: j.name.to_string(), parent: j.parent, world: math::trans(j.pos) }).collect();
    Ok(notes)
}
