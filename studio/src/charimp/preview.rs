//! A small software renderer for the importer's previews: the model from the front and from
//! the side (orthographic, textured, lit from the viewer), and its skeleton over it.

use super::math::{self, V3};
use super::Model;

pub struct View {
    pub up: V3,
    pub right: V3, // the character's right
}

pub struct Picture {
    pub w: usize,
    pub h: usize,
    pub rgba: Vec<u8>,
}

/// Renders `model` from the front (left half) and the right side (right half), each `size`
/// square, with `bones` (joint positions and parents) drawn over it.
pub fn render(model: &Model, view: &View, size: usize, bones: &[(V3, Option<V3>)]) -> Picture {
    let up = math::norm(view.up);
    let right = math::norm(math::sub(view.right, math::scale(up, math::dot(view.right, up))));
    let fwd = math::cross(up, right);
    let (w, h) = (size * 2, size);
    let mut rgba = vec![0u8; w * h * 4];
    for p in rgba.chunks_mut(4) {
        p.copy_from_slice(&[40, 44, 48, 255]);
    }
    // Screen axes per view: (screen x, depth towards the viewer).
    let views = [(math::scale(right, -1.0), fwd), (fwd, right)];
    let (mut lo, mut hi) = ([f64::MAX; 3], [f64::MIN; 3]);
    for v in &model.vertices {
        for k in 0..3 {
            lo[k] = lo[k].min(v.pos[k]);
            hi[k] = hi[k].max(v.pos[k]);
        }
    }
    if model.vertices.is_empty() {
        return Picture { w, h, rgba };
    }
    let centre = math::scale(math::add(lo, hi), 0.5);
    let extent = model.vertices.iter().map(|v| math::len(math::sub(v.pos, centre))).fold(0.0, f64::max).max(1e-9);
    let scale = size as f64 * 0.48 / extent;
    for (vi, (sx, sd)) in views.iter().enumerate() {
        let ox = vi * size;
        let mut zbuf = vec![f64::MIN; size * size];
        let project = |p: V3| -> (f64, f64, f64) {
            let d = math::sub(p, centre);
            (size as f64 / 2.0 + math::dot(d, *sx) * scale, size as f64 / 2.0 - math::dot(d, up) * scale, math::dot(d, *sd))
        };
        let pts: Vec<(f64, f64, f64)> = model.vertices.iter().map(|v| project(v.pos)).collect();
        for (tri, m) in &model.triangles {
            let [a, b, c] = tri.map(|i| i as usize);
            let (pa, pb, pc) = (pts[a], pts[b], pts[c]);
            let img = &model.materials[*m].image;
            let area = (pb.0 - pa.0) * (pc.1 - pa.1) - (pc.0 - pa.0) * (pb.1 - pa.1);
            if area.abs() < 1e-9 {
                continue;
            }
            let x0 = pa.0.min(pb.0).min(pc.0).floor().max(0.0) as usize;
            let x1 = (pa.0.max(pb.0).max(pc.0).ceil() as usize).min(size - 1);
            let y0 = pa.1.min(pb.1).min(pc.1).floor().max(0.0) as usize;
            let y1 = (pa.1.max(pb.1).max(pc.1).ceil() as usize).min(size - 1);
            for y in y0..=y1 {
                for x in x0..=x1 {
                    let (px, py) = (x as f64 + 0.5, y as f64 + 0.5);
                    let w0 = ((pb.0 - px) * (pc.1 - py) - (pc.0 - px) * (pb.1 - py)) / area;
                    let w1 = ((pc.0 - px) * (pa.1 - py) - (pa.0 - px) * (pc.1 - py)) / area;
                    let w2 = 1.0 - w0 - w1;
                    if w0 < 0.0 || w1 < 0.0 || w2 < 0.0 {
                        continue;
                    }
                    let z = w0 * pa.2 + w1 * pb.2 + w2 * pc.2;
                    if z <= zbuf[y * size + x] {
                        continue;
                    }
                    let (va, vb, vc) = (&model.vertices[a], &model.vertices[b], &model.vertices[c]);
                    let u = w0 * va.uv[0] + w1 * vb.uv[0] + w2 * vc.uv[0];
                    let v = w0 * va.uv[1] + w1 * vb.uv[1] + w2 * vc.uv[1];
                    let tx = ((u.rem_euclid(1.0) * img.w as f64) as usize).min(img.w - 1);
                    let ty = ((v.rem_euclid(1.0) * img.h as f64) as usize).min(img.h - 1);
                    let t = &img.rgba[(ty * img.w + tx) * 4..(ty * img.w + tx) * 4 + 4];
                    if t[3] < 64 {
                        continue;
                    }
                    zbuf[y * size + x] = z;
                    let n = math::norm(math::add(math::add(math::scale(va.normal, w0), math::scale(vb.normal, w1)), math::scale(vc.normal, w2)));
                    let light = 0.45 + 0.55 * math::dot(n, *sd).abs();
                    let o = (y * w + ox + x) * 4;
                    for k in 0..3 {
                        rgba[o + k] = (t[k] as f64 * light).min(255.0) as u8;
                    }
                }
            }
        }
        // The skeleton: lines from each joint to its parent, and dots.
        for (p, parent) in bones {
            let (x, y, _) = project(*p);
            if let Some(q) = parent {
                let (qx, qy, _) = project(*q);
                let steps = ((qx - x).abs().max((qy - y).abs()).min(4.0 * size as f64) as usize).max(1);
                for s in 0..=steps {
                    let f = s as f64 / steps as f64;
                    dot(&mut rgba, w, ox, size, x + (qx - x) * f, y + (qy - y) * f, 0, [255, 210, 60]);
                }
            }
            dot(&mut rgba, w, ox, size, x, y, 2, [255, 80, 60]);
        }
    }
    Picture { w, h, rgba }
}

fn dot(rgba: &mut [u8], w: usize, ox: usize, size: usize, x: f64, y: f64, r: i64, c: [u8; 3]) {
    for dy in -r..=r {
        for dx in -r..=r {
            let (px, py) = (x as i64 + dx, y as i64 + dy);
            if px >= 0 && py >= 0 && (px as usize) < size && (py as usize) < size {
                let o = (py as usize * w + ox + px as usize) * 4;
                rgba[o..o + 3].copy_from_slice(&c);
            }
        }
    }
}
