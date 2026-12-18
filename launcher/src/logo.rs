// The ALTIMIT logo: a hexagon of six triangles, turned like a camera's aperture.
//
// The hexagon (flat top) is cut into its six triangles about the centre; each is moved a little
// across one of its inner edges, toward its next corner, then clipped back to the hexagon. The
// gaps that leaves turn round the centre. Shared by the build script (the Windows icon) and the
// launcher (the window icon, the start button, the watermark).

pub type Pt = (f32, f32);

/// The six triangles (each a convex polygon of 3 to 5 points) of a logo centred at (cx, cy) with
/// corner radius r; gap: how far the triangles move apart, as a share of r.
pub fn triangles(cx: f32, cy: f32, r: f32, gap: f32) -> Vec<Vec<Pt>> {
    // Corners going round clockwise on screen (y down) from the left one.
    let corner = |k: usize| -> Pt {
        let a = std::f32::consts::PI - (k as f32) * std::f32::consts::PI / 3.0;
        (cx + r * a.cos(), cy - r * a.sin())
    };
    let hexagon: Vec<Pt> = (0..6).map(corner).collect();
    let mut out = Vec::new();
    for i in 0..6 {
        let a = corner((i + 5) % 6);
        let b = corner(i);
        // Across the edge centre-a, toward b.
        let (ex, ey) = (a.0 - cx, a.1 - cy);
        let len = (ex * ex + ey * ey).sqrt();
        let (mut nx, mut ny) = (-ey / len, ex / len);
        if nx * (b.0 - cx) + ny * (b.1 - cy) < 0.0 {
            nx = -nx;
            ny = -ny;
        }
        let d = gap * r;
        let tri = vec![(cx + nx * d, cy + ny * d), (a.0 + nx * d, a.1 + ny * d), (b.0 + nx * d, b.1 + ny * d)];
        out.push(clip(&tri, &hexagon));
    }
    out
}

/// The hexagon's own corners (for outlines and hexagon shapes elsewhere).
pub fn hexagon(cx: f32, cy: f32, r: f32) -> Vec<Pt> {
    (0..6)
        .map(|k| {
            let a = std::f32::consts::PI - (k as f32) * std::f32::consts::PI / 3.0;
            (cx + r * a.cos(), cy - r * a.sin())
        })
        .collect()
}

// Sutherland-Hodgman: subject clipped to the convex polygon by (clockwise on screen).
fn clip(subject: &[Pt], by: &[Pt]) -> Vec<Pt> {
    let mut out: Vec<Pt> = subject.to_vec();
    for i in 0..by.len() {
        let (p, q) = (by[i], by[(i + 1) % by.len()]);
        let inside = |s: Pt| (q.0 - p.0) * (s.1 - p.1) - (q.1 - p.1) * (s.0 - p.0) >= 0.0;
        let input = std::mem::take(&mut out);
        for j in 0..input.len() {
            let (s, e) = (input[j], input[(j + 1) % input.len()]);
            let cross = |s: Pt, e: Pt| -> Pt {
                let (a1, b1) = (e.1 - s.1, s.0 - e.0);
                let c1 = a1 * s.0 + b1 * s.1;
                let (a2, b2) = (q.1 - p.1, p.0 - q.0);
                let c2 = a2 * p.0 + b2 * p.1;
                let det = a1 * b2 - a2 * b1;
                ((b2 * c1 - b1 * c2) / det, (a1 * c2 - a2 * c1) / det)
            };
            match (inside(s), inside(e)) {
                (true, true) => out.push(e),
                (true, false) => out.push(cross(s, e)),
                (false, true) => {
                    out.push(cross(s, e));
                    out.push(e);
                }
                (false, false) => {}
            }
        }
    }
    out
}

/// Whether (x, y) is inside the convex polygon (either winding).
pub fn inside(poly: &[Pt], x: f32, y: f32) -> bool {
    let mut sign = 0.0f32;
    for i in 0..poly.len() {
        let (p, q) = (poly[i], poly[(i + 1) % poly.len()]);
        let c = (q.0 - p.0) * (y - p.1) - (q.1 - p.1) * (x - p.0);
        if c != 0.0 {
            if sign != 0.0 && c.signum() != sign {
                return false;
            }
            sign = c.signum();
        }
    }
    true
}

/// The logo as RGBA pixels (size x size): the triangles in fg on a hexagon of bg (or clear).
pub fn rgba(size: u32, fg: [u8; 4], bg: Option<[u8; 4]>) -> Vec<u8> {
    let s = size as f32;
    let c = s / 2.0;
    let plate = hexagon(c, c, s * 0.5);
    let tris = triangles(c, c, s * if bg.is_some() { 0.40 } else { 0.48 }, 0.075);
    let n = 4; // subsamples per axis
    let mut px = vec![0u8; (size * size * 4) as usize];
    for y in 0..size {
        for x in 0..size {
            let (mut f, mut b) = (0u32, 0u32);
            for sy in 0..n {
                for sx in 0..n {
                    let (fx, fy) = (x as f32 + (sx as f32 + 0.5) / n as f32, y as f32 + (sy as f32 + 0.5) / n as f32);
                    if tris.iter().any(|t| inside(t, fx, fy)) {
                        f += 1;
                    }
                    else if bg.is_some() && inside(&plate, fx, fy) {
                        b += 1;
                    }
                }
            }
            let total = (n * n) as f32;
            let (wf, wb) = (f as f32 / total, b as f32 / total);
            let bgc = bg.unwrap_or([0, 0, 0, 0]);
            let a = wf * fg[3] as f32 + wb * bgc[3] as f32;
            let i = ((y * size + x) * 4) as usize;
            if a > 0.0 {
                for k in 0..3 {
                    px[i + k] = ((wf * fg[3] as f32 * fg[k] as f32 + wb * bgc[3] as f32 * bgc[k] as f32) / a) as u8;
                }
            }
            px[i + 3] = a.min(255.0) as u8;
        }
    }
    px
}
