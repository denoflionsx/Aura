//! Fewer triangles for a heavy source (a scan or an AI-made model of a million triangles; the
//! game's bodies have a few thousand and slow down past a few hundred thousand vertices):
//! edges collapsed one by one, the cheapest first by quadric error (each vertex's sum of its
//! triangles' planes: how far a point lies off the surface it stood for), until the triangles
//! fit. Each collapse moves one end onto the other (a half-edge collapse), so every vertex
//! left is one of the source's own, with its texture coordinates and weights. Open edges,
//! texture seams and material borders hold their shape by planes across them (weighted
//! heavily); a collapse that would turn a triangle over is skipped. Where a seam's vertex
//! moves onto a vertex off its island of the texture, its triangles keep its own coordinates.
//! (Clustering vertices in a grid, tried first, tore a cape and a face into holes at 8000
//! triangles.)

use super::math::{self, V3};
use super::{Model, Vertex};
use std::cmp::Ordering;
use std::collections::{BinaryHeap, HashMap};

type Q = [f64; 10];

fn plane_q(n: V3, p: V3, w: f64) -> Q {
    let d = -math::dot(n, p);
    let (x, y, z) = (n[0], n[1], n[2]);
    [x * x * w, x * y * w, x * z * w, x * d * w, y * y * w, y * z * w, y * d * w, z * z * w, z * d * w, d * d * w]
}

fn add_q(a: &mut Q, b: &Q) {
    for k in 0..10 {
        a[k] += b[k];
    }
}

fn eval(q: &Q, p: V3) -> f64 {
    let (x, y, z) = (p[0], p[1], p[2]);
    q[0] * x * x + 2.0 * q[1] * x * y + 2.0 * q[2] * x * z + 2.0 * q[3] * x + q[4] * y * y + 2.0 * q[5] * y * z + 2.0 * q[6] * y + q[7] * z * z + 2.0 * q[8] * z + q[9]
}

struct Entry {
    cost: f64,
    from: u32,
    to: u32,
    stamp: (u32, u32),
}
impl PartialEq for Entry {
    fn eq(&self, o: &Self) -> bool {
        self.cmp(o) == Ordering::Equal
    }
}
impl Eq for Entry {}
impl PartialOrd for Entry {
    fn partial_cmp(&self, o: &Self) -> Option<Ordering> {
        Some(self.cmp(o))
    }
}
impl Ord for Entry {
    fn cmp(&self, o: &Self) -> Ordering {
        // (a min-heap by cost; equal costs by the edge, so the order never hangs on chance)
        o.cost.total_cmp(&self.cost).then_with(|| (o.from, o.to, o.stamp).cmp(&(self.from, self.to, self.stamp)))
    }
}

fn push(heap: &mut BinaryHeap<Entry>, a: u32, b: u32, q: &[Q], pos: &[V3], stamp: &[u32]) {
    let mut s = q[a as usize];
    add_q(&mut s, &q[b as usize]);
    let (ca, cb) = (eval(&s, pos[b as usize]), eval(&s, pos[a as usize]));
    let (from, to, cost) = if ca <= cb { (a, b, ca) } else { (b, a, cb) };
    heap.push(Entry { cost, from, to, stamp: (stamp[from as usize], stamp[to as usize]) });
}

/// Brings `m` to about `target` triangles when it has many more; returns a note saying so.
pub fn simplify(m: &mut Model, target: usize) -> Option<String> {
    let before = m.triangles.len();
    if target == 0 || before <= target + target / 4 || m.vertices.is_empty() {
        return None;
    }
    m.fill_normals();
    // Vertices welded by position (a source splits one where its texture coordinates or
    // normals jump).
    let mut weld_of: HashMap<[u64; 3], u32> = HashMap::new();
    let mut pos: Vec<V3> = Vec::new();
    let weld: Vec<u32> = m
        .vertices
        .iter()
        .map(|v| {
            let k = v.pos.map(f64::to_bits);
            *weld_of.entry(k).or_insert_with(|| {
                pos.push(v.pos);
                pos.len() as u32 - 1
            })
        })
        .collect();
    drop(weld_of);
    let nv = pos.len();
    // Islands of the texture: source vertices joined through triangles.
    let mut parent: Vec<u32> = (0..m.vertices.len() as u32).collect();
    fn root(p: &mut [u32], mut a: u32) -> u32 {
        while p[a as usize] != a {
            p[a as usize] = p[p[a as usize] as usize];
            a = p[a as usize];
        }
        a
    }
    for &(t, _) in &m.triangles {
        let r = root(&mut parent, t[0]);
        for &i in &t[1..] {
            let q = root(&mut parent, i);
            if q != r {
                parent[q as usize] = r;
            }
        }
    }
    let island: Vec<u32> = (0..m.vertices.len() as u32).map(|i| root(&mut parent, i)).collect();
    drop(parent);
    // Triangles over welded vertices, with their corners' source vertices.
    let mut tv: Vec<[u32; 3]> = m.triangles.iter().map(|(t, _)| t.map(|i| weld[i as usize])).collect();
    let mut corner: Vec<[u32; 3]> = m.triangles.iter().map(|(t, _)| *t).collect();
    let mats: Vec<usize> = m.triangles.iter().map(|t| t.1).collect();
    let parts = std::mem::take(&mut m.tri_part);
    let mut alive: Vec<bool> = tv.iter().map(|t| t[0] != t[1] && t[1] != t[2] && t[0] != t[2]).collect();
    let mut vtris: Vec<Vec<u32>> = vec![Vec::new(); nv];
    for (ti, t) in tv.iter().enumerate() {
        if alive[ti] {
            for &v in t {
                vtris[v as usize].push(ti as u32);
            }
        }
    }
    // Quadrics: each triangle's plane by its area; open edges, seams and material borders by a
    // plane through the edge, upright on the triangle, weighted heavily.
    let mut q: Vec<Q> = vec![[0.0; 10]; nv];
    let mut edges: HashMap<(u32, u32), (u32, u32)> = HashMap::new();
    for (ti, t) in tv.iter().enumerate() {
        if !alive[ti] {
            continue;
        }
        let [a, b, c] = t.map(|i| pos[i as usize]);
        let nrm = math::cross(math::sub(b, a), math::sub(c, a));
        let area = math::len(nrm);
        if area < 1e-30 {
            continue;
        }
        let pq = plane_q(math::scale(nrm, 1.0 / area), a, area);
        for &v in t {
            add_q(&mut q[v as usize], &pq);
        }
        for k in 0..3 {
            let (x, y) = (t[k], t[(k + 1) % 3]);
            let e = edges.entry((x.min(y), x.max(y))).or_insert((u32::MAX, u32::MAX));
            if e.0 == u32::MAX {
                e.0 = ti as u32;
            }
            else {
                e.1 = ti as u32;
            }
        }
    }
    let src_at = |ti: usize, w: u32| -> u32 { corner[ti][tv[ti].iter().position(|&x| x == w).unwrap()] };
    let mut border_q: Vec<(u32, u32, Q)> = Vec::new();
    for (&(x, y), &(t0, t1)) in &edges {
        let border = if t1 == u32::MAX {
            true
        }
        else {
            let (t0, t1) = (t0 as usize, t1 as usize);
            mats[t0] != mats[t1] || parts.get(t0) != parts.get(t1) || island[src_at(t0, x) as usize] != island[src_at(t1, x) as usize] || island[src_at(t0, y) as usize] != island[src_at(t1, y) as usize]
        };
        if !border {
            continue;
        }
        let t = tv[t0 as usize].map(|i| pos[i as usize]);
        let n = math::norm(math::cross(math::sub(t[1], t[0]), math::sub(t[2], t[0])));
        let (px, py) = (pos[x as usize], pos[y as usize]);
        let e = math::sub(py, px);
        let side = math::cross(e, n);
        if math::len(side) < 1e-30 {
            continue;
        }
        border_q.push((x, y, plane_q(math::norm(side), px, math::dot(e, e) * 100.0)));
    }
    drop(edges);
    // (in the edges' order, not the map's, which changes from run to run: sums of floats and
    // the heap's ties would come out another way each time)
    border_q.sort_by_key(|b| (b.0, b.1));
    for (x, y, pq) in border_q {
        add_q(&mut q[x as usize], &pq);
        add_q(&mut q[y as usize], &pq);
    }
    // Each welded vertex's source vertex per island (what a triangle's corner there takes).
    let mut reps: Vec<Vec<(u32, u32)>> = vec![Vec::new(); nv];
    for (si, &w) in weld.iter().enumerate() {
        let r = &mut reps[w as usize];
        if !r.iter().any(|&(i, _)| i == island[si]) {
            r.push((island[si], si as u32));
        }
    }
    let mut stamp = vec![0u32; nv];
    let mut gone = vec![false; nv];
    let mut heap = BinaryHeap::new();
    for (ti, t) in tv.iter().enumerate() {
        if alive[ti] {
            for k in 0..3 {
                let (x, y) = (t[k], t[(k + 1) % 3]);
                if x < y {
                    push(&mut heap, x, y, &q, &pos, &stamp);
                }
            }
        }
    }
    let mut count = alive.iter().filter(|&&a| a).count();
    while count > target {
        let Some(e) = heap.pop() else { break };
        let (a, b) = (e.from as usize, e.to as usize);
        if gone[a] || gone[b] || e.stamp != (stamp[a], stamp[b]) {
            continue;
        }
        // Turning a triangle over (or flattening it to nothing) is not allowed.
        let pb = pos[b];
        let mut ok = true;
        for &ti in &vtris[a] {
            let ti = ti as usize;
            if !alive[ti] || tv[ti].contains(&(b as u32)) {
                continue;
            }
            let t = tv[ti];
            let p = t.map(|i| pos[i as usize]);
            let n0 = math::cross(math::sub(p[1], p[0]), math::sub(p[2], p[0]));
            let p2 = t.map(|i| if i as usize == a { pb } else { pos[i as usize] });
            let n1 = math::cross(math::sub(p2[1], p2[0]), math::sub(p2[2], p2[0]));
            let (l0, l1) = (math::len(n0), math::len(n1));
            if l1 < 1e-12 * l0.max(1e-30) || math::dot(n0, n1) < 0.3 * l0 * l1 {
                ok = false;
                break;
            }
        }
        if !ok {
            continue;
        }
        // Collapse a onto b.
        let around: Vec<u32> = std::mem::take(&mut vtris[a]);
        for &ti in &around {
            let ti = ti as usize;
            if !alive[ti] {
                continue;
            }
            if tv[ti].contains(&(b as u32)) {
                alive[ti] = false;
                count -= 1;
                continue;
            }
            let k = tv[ti].iter().position(|&x| x as usize == a).unwrap();
            tv[ti][k] = b as u32;
            let isl = island[corner[ti][k] as usize];
            corner[ti][k] = match reps[b].iter().find(|&&(i, _)| i == isl) {
                Some(&(_, s)) => s,
                None => {
                    let s = corner[ti][k];
                    reps[b].push((isl, s));
                    s
                }
            };
            vtris[b].push(ti as u32);
        }
        vtris[b].retain(|&ti| alive[ti as usize]);
        let qa = q[a];
        add_q(&mut q[b], &qa);
        gone[a] = true;
        stamp[b] += 1;
        let mut near: Vec<u32> = vtris[b].iter().flat_map(|&ti| tv[ti as usize]).filter(|&x| x as usize != b).collect();
        near.sort_unstable();
        near.dedup();
        for x in near {
            push(&mut heap, b as u32, x, &q, &pos, &stamp);
        }
    }
    // The output: a vertex per (welded place, source vertex) the triangles left use.
    let mut out_of: HashMap<(u32, u32), u32> = HashMap::new();
    let mut vertices: Vec<Vertex> = Vec::new();
    let mut tris = Vec::new();
    let mut tri_part = Vec::new();
    for ti in 0..tv.len() {
        if !alive[ti] {
            continue;
        }
        if let Some(&p) = parts.get(ti) {
            tri_part.push(p);
        }
        let t: [u32; 3] = std::array::from_fn(|k| {
            let (w, s) = (tv[ti][k], corner[ti][k]);
            *out_of.entry((w, s)).or_insert_with(|| {
                let mut v = m.vertices[s as usize].clone();
                v.pos = pos[w as usize];
                vertices.push(v);
                vertices.len() as u32 - 1
            })
        });
        tris.push((t, mats[ti]));
    }
    m.vertices = vertices;
    m.triangles = tris;
    m.tri_part = tri_part;
    Some(format!("It had {before} triangles: made {} (a game body has a few thousand).", m.triangles.len()))
}
