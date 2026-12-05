//! Ocarina of Time player models (.zobj, the zzplayas layout ModLoader64 and the PlayAs tools
//! use) read as a source model: the skeleton's limbs, their display lists run through a small
//! F3DEX2 interpreter (after the Zobj Viewer's), each vertex weighted to the limb whose matrix it
//! was loaded under (Link's "flex" skeleton points vertices at a neighbouring limb's matrix
//! through segment 0x0D), and textures decoded with the colour combiner's tint drawn in.
//! The limbs take a T-pose (one frame of a player animation: arms out, legs straight, head
//! level), which the fit turns into the body's pose part by part.

use super::math::{self, M4, V3};
use super::{Bone, Image, Material, Model, Vertex};
use std::collections::HashMap;

/// Link's T-pose as one frame of a player animation (big-endian s16s: the root's position,
/// each of the 21 limbs' rotations x, y, z in 1/65536 turns, and the face's word).
const T_POSE: [u8; 134] = [
    0xFF, 0xC7, 0x0D, 0x31, 0x00, 0x02, 0x40, 0x02, 0x00, 0x00, 0x40, 0x02, 0x00, 0x00, 0x00, 0x00,
    0x80, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xBF, 0xFE, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xBF, 0xFE, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x02, 0x00, 0x00, 0x00, 0x00, 0x5C, 0x72, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x80, 0x04, 0xBF, 0xFE, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xBF, 0xFE, 0x80, 0x04, 0x40, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xBF, 0xFE, 0xC0, 0x00, 0x6A, 0x68, 0xFD, 0x26, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00
];

/// The 21 limbs' rotations (radians) in the T-pose.
fn t_pose() -> Vec<[f64; 3]> {
    let s16 = |o: usize| i16::from_be_bytes([T_POSE[o], T_POSE[o + 1]]) as f64 * std::f64::consts::PI / 32768.0;
    (0..21).map(|i| {
        let b = (i + 1) * 6;
        [s16(b), s16(b + 2), s16(b + 4)]
    }).collect()
}

pub const LIMB_NAMES: [&str; 21] = [
    "Root", "Waist", "Lower body", "R thigh", "R shin", "R foot", "L thigh", "L shin", "L foot", "Upper body", "Head", "Hat", "Collar", "L shoulder",
    "L forearm", "L hand", "R shoulder", "R forearm", "R hand", "Sheath", "Torso",
];

/// The face cells used for FACE_EYES_4 (OoT's eyes: open, half, closed) and FACE_MOUTH_4
/// (closed, a little open, open).
const EYE_CELLS: [usize; 4] = [0, 1, 2, 2];
const MOUTH_CELLS: [usize; 4] = [0, 1, 2, 1];

struct Limb {
    pos: [i16; 3],
    child: i32,
    sibling: i32,
    dl: u32,
}

fn be16(d: &[u8], o: usize) -> u16 {
    u16::from_be_bytes([d[o], d[o + 1]])
}
fn be32(d: &[u8], o: usize) -> u32 {
    u32::from_be_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]])
}

/// The skeleton: (limb table, count), from the MODLOADER64 header at 0x5000 or found by
/// scanning for a 21-limb table of segment-6 pointers.
fn find_skeleton(d: &[u8]) -> Option<(usize, usize, u8)> {
    let mut kind = 0;
    if d.len() > 0x5010 && &d[0x5000..0x500B] == b"MODLOADER64" {
        kind = d[0x500B];
        let p = be32(d, 0x500C);
        if p >> 24 == 6 {
            let h = (p & 0xFFFFFF) as usize;
            if h + 8 <= d.len() {
                let t = be32(d, h);
                let n = d[h + 4] as usize;
                if t >> 24 == 6 && n > 0 {
                    return Some(((t & 0xFFFFFF) as usize, n, kind));
                }
            }
        }
    }
    let mut o = 0;
    while o + 12 <= d.len() {
        let p = be32(d, o);
        let n = d[o + 4] as usize;
        if p >> 24 == 6 && n == 21 {
            let t = (p & 0xFFFFFF) as usize;
            if t + 4 * n <= d.len() && (0..n).all(|i| be32(d, t + 4 * i) >> 24 == 6 && ((be32(d, t + 4 * i) & 0xFFFFFF) as usize) + 12 <= d.len()) {
                return Some((t, n, kind));
            }
        }
        o += 4;
    }
    None
}

#[derive(Clone, Copy, Default)]
struct Tile {
    fmt: u32,
    siz: u32,
    line: u32,
    tmem: u32,
    pal: u32,
    cms: u32,
    cmt: u32,
    masks: u32,
    maskt: u32,
    uls: u32,
    ult: u32,
    lrs: u32,
    lrt: u32,
    size_set: bool,
}

#[derive(Clone, Copy)]
struct Loaded {
    seg_addr: u32, // the segmented address (segments 8 and 9: the face's, picked per cell)
}

#[derive(Clone)]
struct Vtx {
    pos: V3,
    normal: V3,
    s: f64,
    t: f64,
    limb: usize,
    id: usize,
}

/// A texture as a tile draws it: where its texels come from and how they're read.
#[derive(Clone, PartialEq, Eq, Hash)]
struct TexKey {
    seg_addr: u32,
    fmt: u32,
    siz: u32,
    w: u32,
    h: u32,
    stride: u32,
    tlut: Option<(u32, u32)>, // (segmented address of the palette entry 0, ia16)
    mirror_s: bool,
    mirror_t: bool,
}

#[derive(Clone, PartialEq, Eq, Hash)]
struct MatKey {
    tex: Option<TexKey>,
    cc: [u32; 16],
    prim: [u8; 4],
    env: [u8; 4],
    two_cycle: bool,
}

struct Interp<'a> {
    d: &'a [u8],
    tiles: [Tile; 8],
    timg: u32,
    tmem: HashMap<u32, Loaded>,
    tluts: HashMap<u32, u32>,
    tex_on: bool,
    tex_scale: [f64; 2],
    tex_tile: usize,
    geom: u32,
    om_h: u32,
    cc: [u32; 16],
    prim: [u8; 4],
    env: [u8; 4],
    vtx: Vec<Option<Vtx>>,
    mstack: Vec<(M4, usize)>,
    mtx_table: Vec<(M4, usize)>,
    next_id: usize,
    out: Model,
    mats: HashMap<MatKey, usize>,
    verts: HashMap<(usize, usize), u32>,
    back_verts: HashMap<u32, u32>,
    two_sided: usize,
    unknown_segments: std::collections::BTreeSet<u32>,
    clamp: HashMap<usize, (bool, bool)>,
}

fn rgba16(v: u16) -> [u8; 4] {
    let (r, g, b) = ((v >> 11) & 31, (v >> 6) & 31, (v >> 1) & 31);
    [(r << 3 | r >> 2) as u8, (g << 3 | g >> 2) as u8, (b << 3 | b >> 2) as u8, if v & 1 != 0 { 255 } else { 0 }]
}

impl<'a> Interp<'a> {
    /// A segmented address in the file (segment 6), or in the face block (8 eyes, 9 mouths)
    /// with face cell `cell`.
    fn resolve(&self, w: u32, cell: usize) -> Option<usize> {
        let seg = w >> 24;
        let off = (w & 0xFFFFFF) as usize;
        let a = match seg {
            6 => off,
            8 if self.d.len() >= 0x5000 => cell * 0x800 + off,
            9 if self.d.len() >= 0x5000 => 0x4000 + cell * 0x400 + off,
            _ => return None,
        };
        (a < self.d.len()).then_some(a)
    }

    fn texture_key(&self, ti: usize) -> Option<TexKey> {
        let t = self.tiles[ti & 7];
        let bits = [4, 8, 16, 32][t.siz as usize & 3];
        let (mut w, mut h) = if t.size_set {
            (((t.lrs - t.uls) >> 2) + 1, ((t.lrt - t.ult) >> 2) + 1)
        }
        else {
            (if t.masks != 0 { 1 << t.masks } else { (t.line * 64 / bits).max(1) }, if t.maskt != 0 { 1 << t.maskt } else { 32 })
        };
        if t.masks != 0 {
            w = w.min(1 << t.masks);
        }
        if t.maskt != 0 {
            h = h.min(1 << t.maskt);
        }
        w = w.clamp(1, 512);
        h = h.clamp(1, 512);
        let best = self.tmem.keys().filter(|&&k| k <= t.tmem).max()?;
        let l = self.tmem[best];
        let seg_addr = l.seg_addr + (t.tmem - best) * 8;
        let stride = if t.line != 0 { t.line * 8 } else { (w * bits).div_ceil(8).max(1) };
        let tlut = if t.fmt == 2 {
            let target = if bits == 4 { 256 + 16 * t.pal } else { 256 };
            let b = self.tluts.keys().filter(|&&k| k <= target).max().copied();
            b.map(|b| (self.tluts[&b] + (target - b) * 2, (self.om_h >> 14) & 3))
        }
        else {
            None
        };
        Some(TexKey {
            seg_addr,
            fmt: t.fmt,
            siz: t.siz,
            w,
            h,
            stride,
            tlut,
            mirror_s: t.cms & 1 != 0 && t.cms & 2 == 0 && t.masks != 0,
            mirror_t: t.cmt & 1 != 0 && t.cmt & 2 == 0 && t.maskt != 0,
        })
    }

    fn decode(&self, k: &TexKey, cell: usize) -> Image {
        let d = self.d;
        let (w, h) = (k.w as usize, k.h as usize);
        let bits = [4, 8, 16, 32][k.siz as usize & 3];
        let mut rgba = vec![0u8; w * h * 4];
        let base = self.resolve(k.seg_addr, cell);
        let pal = |idx: usize| -> [u8; 4] {
            let Some((pa, mode)) = k.tlut else { return [255, 0, 255, 255] };
            match self.resolve(pa, 0) {
                Some(a) if a + idx * 2 + 2 <= d.len() => {
                    let v = be16(d, a + idx * 2);
                    if mode == 3 {
                        let i = (v >> 8) as u8;
                        [i, i, i, v as u8]
                    }
                    else {
                        rgba16(v)
                    }
                }
                _ => [255, 0, 255, 255],
            }
        };
        for y in 0..h {
            for x in 0..w {
                let mut c = [255u8, 0, 255, 255];
                if let Some(b) = base {
                    let row = b + y * k.stride as usize;
                    let byte = |o: usize| d.get(o).copied();
                    c = match (k.fmt, bits) {
                        (0, 16) => byte(row + x * 2 + 1).map(|_| rgba16(be16(d, row + x * 2))).unwrap_or(c),
                        (0, 32) => (row + x * 4 + 4 <= d.len()).then(|| [d[row + x * 4], d[row + x * 4 + 1], d[row + x * 4 + 2], d[row + x * 4 + 3]]).unwrap_or(c),
                        (2, 4) => byte(row + x / 2).map(|v| pal(if x & 1 != 0 { v & 15 } else { v >> 4 } as usize)).unwrap_or(c),
                        (2, _) => byte(row + x).map(|v| pal(v as usize)).unwrap_or(c),
                        (3, 4) => byte(row + x / 2)
                            .map(|v| {
                                let n = if x & 1 != 0 { v & 15 } else { v >> 4 };
                                let i = ((n >> 1) as u32 * 255 / 7) as u8;
                                [i, i, i, if n & 1 != 0 { 255 } else { 0 }]
                            })
                            .unwrap_or(c),
                        (3, 8) => byte(row + x).map(|v| [(v >> 4) * 17, (v >> 4) * 17, (v >> 4) * 17, (v & 15) * 17]).unwrap_or(c),
                        (3, _) => (row + x * 2 + 2 <= d.len()).then(|| [d[row + x * 2], d[row + x * 2], d[row + x * 2], d[row + x * 2 + 1]]).unwrap_or(c),
                        (4, 4) => byte(row + x / 2)
                            .map(|v| {
                                let n = (if x & 1 != 0 { v & 15 } else { v >> 4 }) * 17;
                                [n, n, n, n]
                            })
                            .unwrap_or(c),
                        (4, 8) => byte(row + x).map(|v| [v, v, v, v]).unwrap_or(c),
                        (4, _) => byte(row + x * 2).map(|v| [v, v, v, 255]).unwrap_or(c),
                        _ => c,
                    };
                }
                rgba[(y * w + x) * 4..(y * w + x) * 4 + 4].copy_from_slice(&c);
            }
        }
        let mut img = Image { w, h, rgba };
        if k.mirror_s {
            img = mirror(&img, true);
        }
        if k.mirror_t {
            img = mirror(&img, false);
        }
        img
    }

    /// The colour combiner run over a texture's texels (shade taken as white: the game lights
    /// the model itself), so prim and env tints (a tunic's colour) are drawn into the image.
    fn bake(&self, key: &MatKey, tex: Option<&Image>) -> Image {
        let (w, h) = tex.map(|t| (t.w, t.h)).unwrap_or((8, 8));
        let mut out = vec![0u8; w * h * 4];
        let f = |c: [u8; 4]| c.map(|v| v as f64 / 255.0);
        let (prim, env) = (f(key.prim), f(key.env));
        for i in 0..w * h {
            let t0 = tex.map(|t| f([t.rgba[i * 4], t.rgba[i * 4 + 1], t.rgba[i * 4 + 2], t.rgba[i * 4 + 3]])).unwrap_or([1.0; 4]);
            let mut comb = [0.0f64; 4];
            let cycles = if key.two_cycle { 2 } else { 1 };
            for cyc in 0..cycles {
                let c = &key.cc[cyc * 8..cyc * 8 + 8];
                let col = |sel: u32, slot: usize| -> [f64; 3] {
                    // slot 0 a, 1 b, 2 c, 3 d
                    let v = match (slot, sel) {
                        (_, 0) => [comb[0], comb[1], comb[2]],
                        (_, 1) | (_, 2) => [t0[0], t0[1], t0[2]],
                        (_, 3) => [prim[0], prim[1], prim[2]],
                        (_, 4) => [1.0; 3],
                        (_, 5) => [env[0], env[1], env[2]],
                        (0, 6) | (3, 6) => [1.0; 3],
                        (2, 7) => [comb[3]; 3],
                        (2, 8) | (2, 9) => [t0[3]; 3],
                        (2, 10) => [prim[3]; 3],
                        (2, 11) => [1.0; 3],
                        (2, 12) => [env[3]; 3],
                        _ => [0.0; 3],
                    };
                    v
                };
                let al = |sel: u32, slot: usize| -> f64 {
                    match (slot, sel) {
                        (2, 0) => 0.0,
                        (_, 0) => comb[3],
                        (_, 1) | (_, 2) => t0[3],
                        (_, 3) => prim[3],
                        (_, 4) => 1.0,
                        (_, 5) => env[3],
                        (2, 6) => 0.0,
                        (_, 6) => 1.0,
                        _ => 0.0,
                    }
                };
                let (a, b, cc, dd) = (col(c[0], 0), col(c[1], 1), col(c[2], 2), col(c[3], 3));
                let mut n = [0.0; 4];
                for k in 0..3 {
                    n[k] = ((a[k] - b[k]) * cc[k] + dd[k]).clamp(0.0, 1.0);
                }
                n[3] = ((al(c[4], 0) - al(c[5], 1)) * al(c[6], 2) + al(c[7], 3)).clamp(0.0, 1.0);
                comb = n;
            }
            for k in 0..4 {
                out[i * 4 + k] = (comb[k] * 255.0).round() as u8;
            }
        }
        Image { w, h, rgba: out }
    }

    fn material(&mut self, key: MatKey) -> usize {
        if let Some(&m) = self.mats.get(&key) {
            return m;
        }
        let index = self.out.materials.len();
        let face = key.tex.as_ref().and_then(|t| match t.seg_addr >> 24 {
            8 => Some(("EYES", &EYE_CELLS[..])),
            9 => Some(("MOUTH", &MOUTH_CELLS[..])),
            _ => None,
        });
        let (image, face, name) = match (&key.tex.clone(), face) {
            (Some(t), Some((kind, cells))) => {
                let imgs: Vec<Image> = cells.iter().map(|&c| self.bake(&key, Some(&self.decode(t, c)))).collect();
                let (w, h) = (imgs[0].w, imgs[0].h);
                let mut rgba = vec![0u8; w * cells.len() * h * 4];
                for (k, im) in imgs.iter().enumerate() {
                    for y in 0..h {
                        let dst = (y * w * cells.len() + k * w) * 4;
                        rgba[dst..dst + w * 4].copy_from_slice(&im.rgba[y * w * 4..(y + 1) * w * 4]);
                    }
                }
                (Image { w: w * cells.len(), h, rgba }, Some((if kind == "EYES" { "EYES" } else { "MOUTH" }, cells.len())), format!("FACE_{kind}_{}", cells.len()))
            }
            (Some(t), None) => {
                let img = self.decode(t, 0);
                (self.bake(&key, Some(&img)), None, format!("zobj_{index:02}"))
            }
            (None, _) => (self.bake(&key, None), None, format!("zobj_{index:02}")),
        };
        // Two faces of the same kind (two eyes drawn apart) share one material name: keep them distinct.
        let name = if self.out.materials.iter().any(|m| m.name == name) { format!("zobj_{index:02}") } else { name };
        let face = if name.starts_with("FACE_") { face } else { None };
        self.out.materials.push(Material { name, image, face });
        self.mats.insert(key, index);
        index
    }

    fn emit(&mut self, tri: [usize; 3]) {
        let vs: Vec<Vtx> = match tri.iter().map(|&i| self.vtx.get(i).cloned().flatten()).collect::<Option<Vec<_>>>() {
            Some(v) => v,
            None => return,
        };
        let tex = if self.tex_on { self.texture_key(self.tex_tile) } else { None };
        let uses_tex = self.cc[..4].iter().chain(&self.cc[8..12]).any(|&c| c == 1 || c == 2) || self.cc[4..8].iter().chain(&self.cc[12..]).any(|&c| c == 1 || c == 2);
        let tex = if uses_tex { tex } else { None };
        let key = MatKey { tex: tex.clone(), cc: self.cc, prim: self.prim, env: self.env, two_cycle: (self.om_h >> 20) & 3 == 1 };
        let m = self.material(key);
        let t = self.tiles[self.tex_tile & 7];
        let (clamp_s, clamp_t) = (t.cms & 2 != 0 || t.masks == 0, t.cmt & 2 != 0 || t.maskt == 0);
        self.clamp.insert(m, (clamp_s, clamp_t));
        let face = self.out.materials[m].face.map(|(_, n)| n).unwrap_or(1);
        let mut idx = [0u32; 3];
        for (k, v) in vs.iter().enumerate() {
            let id = *self.verts.entry((v.id, m)).or_insert_with(|| {
                let (mut u, mut w): (f64, f64);
                if let Some(tk) = &tex {
                    u = (v.s / 32.0 * self.tex_scale[0] - t.uls as f64 / 4.0) / tk.w as f64;
                    w = (v.t / 32.0 * self.tex_scale[1] - t.ult as f64 / 4.0) / tk.h as f64;
                    if tk.mirror_s {
                        u /= 2.0;
                    }
                    if tk.mirror_t {
                        w /= 2.0;
                    }
                    if clamp_s {
                        u = u.clamp(0.0, 1.0);
                    }
                    if clamp_t {
                        w = w.clamp(0.0, 1.0);
                    }
                    if face > 1 {
                        u = u.clamp(0.0, 0.999) / face as f64;
                    }
                }
                else {
                    (u, w) = (0.5, 0.5);
                }
                self.out.vertices.push(Vertex { pos: v.pos, normal: v.normal, uv: [u, w], weights: vec![(v.limb, 1.0)] });
                (self.out.vertices.len() - 1) as u32
            });
            idx[k] = id;
        }
        self.out.triangles.push((idx, m));
        // Drawn with culling off (G_CULL_FRONT/BACK clear: a skirt, hair seen from inside): the
        // game culls back faces, so the other side as a triangle of its own, normals turned.
        if self.geom & 0x600 == 0 {
            let back = idx.map(|i| {
                *self.back_verts.entry(i).or_insert_with(|| {
                    let mut v = self.out.vertices[i as usize].clone();
                    v.normal = math::scale(v.normal, -1.0);
                    self.out.vertices.push(v);
                    (self.out.vertices.len() - 1) as u32
                })
            });
            self.out.triangles.push(([back[0], back[2], back[1]], m));
            self.two_sided += 1;
        }
    }

    fn load_vertices(&mut self, addr: usize, n: usize, start: usize) {
        let (m, limb) = *self.mstack.last().unwrap();
        let lit = self.geom & 0x20000 != 0;
        for i in 0..n {
            let o = addr + i * 16;
            if o + 16 > self.d.len() || start + i >= self.vtx.len() {
                break;
            }
            let s16 = |k: usize| be16(self.d, o + k) as i16 as f64;
            let p = [s16(0), s16(2), s16(4)];
            let normal = if lit {
                let n = [self.d[o + 12] as i8 as f64, self.d[o + 13] as i8 as f64, self.d[o + 14] as i8 as f64];
                math::norm(math::dir(&m, n))
            }
            else {
                [0.0; 3]
            };
            self.vtx[start + i] = Some(Vtx { pos: math::point(&m, p), normal, s: s16(8), t: s16(10), limb, id: self.next_id });
            self.next_id += 1;
        }
    }

    fn run(&mut self, addr: usize, depth: usize, limb: usize) {
        if depth > 24 {
            return;
        }
        let mut o = addr;
        let mut guard = 0;
        while o + 8 <= self.d.len() && guard < 200_000 {
            guard += 1;
            let (w0, w1) = (be32(self.d, o), be32(self.d, o + 4));
            o += 8;
            match w0 >> 24 {
                0x01 => {
                    let n = ((w0 >> 12) & 0xFF) as usize;
                    let end = ((w0 >> 1) & 0x7F) as usize;
                    match self.resolve(w1, 0) {
                        Some(a) if end >= n => self.load_vertices(a, n, end - n),
                        _ => {
                            self.unknown_segments.insert(w1 >> 24);
                        }
                    }
                }
                0x05 => self.emit([((w0 >> 16) & 0xFF) as usize / 2, ((w0 >> 8) & 0xFF) as usize / 2, (w0 & 0xFF) as usize / 2]),
                0x06 | 0x07 => {
                    self.emit([((w0 >> 16) & 0xFF) as usize / 2, ((w0 >> 8) & 0xFF) as usize / 2, (w0 & 0xFF) as usize / 2]);
                    self.emit([((w1 >> 16) & 0xFF) as usize / 2, ((w1 >> 8) & 0xFF) as usize / 2, (w1 & 0xFF) as usize / 2]);
                }
                0xD7 => {
                    self.tex_scale = [(w1 >> 16) as f64 / 65535.0, (w1 & 0xFFFF) as f64 / 65535.0];
                    self.tex_tile = ((w0 >> 8) & 7) as usize;
                    self.tex_on = (w0 >> 1) & 0x7F != 0;
                }
                0xD9 => self.geom = (self.geom & (w0 & 0xFFFFFF)) | w1,
                0xDA => {
                    let param = (w0 & 0xFF) ^ 1;
                    if param & 4 != 0 {
                        continue;
                    }
                    let m = if w1 >> 24 == 0x0D {
                        self.mtx_table.get(((w1 & 0xFFFFFF) >> 6) as usize).copied()
                    }
                    else {
                        self.resolve(w1, 0).and_then(|a| read_mtx(self.d, a)).map(|m| (m, self.mstack.last().unwrap().1))
                    };
                    let Some((m, ml)) = m else { continue };
                    let top = self.mstack.last().unwrap().0;
                    let nm = if param & 2 != 0 { (m, ml) } else { (math::mul(&top, &m), ml) };
                    if param & 1 != 0 {
                        self.mstack.push(nm);
                    }
                    else {
                        *self.mstack.last_mut().unwrap() = nm;
                    }
                }
                0xD8 => {
                    if self.mstack.len() > 1 {
                        self.mstack.pop();
                    }
                }
                0xDE => {
                    let branch = (w0 >> 16) & 0xFF == 1;
                    if w1 >> 24 == 0x0C {
                        if branch {
                            return;
                        }
                        continue;
                    }
                    match self.resolve(w1, 0) {
                        Some(a) if branch => o = a,
                        Some(a) => self.run(a, depth + 1, limb),
                        None if branch => return,
                        None => {
                            self.unknown_segments.insert(w1 >> 24);
                        }
                    }
                }
                0xDF => return,
                0xE3 => {
                    let len = (w0 & 0xFF) + 1;
                    let sft = 32 - ((w0 >> 8) & 0xFF) - len;
                    let mask = if len >= 32 { u32::MAX } else { ((1u32 << len) - 1) << sft };
                    self.om_h = (self.om_h & !mask) | (w1 & mask);
                }
                0xFC => {
                    let (a0, c0, aa0, ac0, a1, c1) = ((w0 >> 20) & 15, (w0 >> 15) & 31, (w0 >> 12) & 7, (w0 >> 9) & 7, (w0 >> 5) & 15, w0 & 31);
                    let (b0, b1, aa1, ac1, d0, ab0, ad0, d1, ab1, ad1) =
                        (w1 >> 28, (w1 >> 24) & 15, (w1 >> 21) & 7, (w1 >> 18) & 7, (w1 >> 15) & 7, (w1 >> 12) & 7, (w1 >> 9) & 7, (w1 >> 6) & 7, (w1 >> 3) & 7, w1 & 7);
                    self.cc = [a0, b0, c0, d0, aa0, ab0, ac0, ad0, a1, b1, c1, d1, aa1, ab1, ac1, ad1];
                }
                0xFA => self.prim = w1.to_be_bytes(),
                0xFB => self.env = w1.to_be_bytes(),
                0xFD => self.timg = w1,
                0xF5 => {
                    let t = &mut self.tiles[((w1 >> 24) & 7) as usize];
                    t.fmt = (w0 >> 21) & 7;
                    t.siz = (w0 >> 19) & 3;
                    t.line = (w0 >> 9) & 0x1FF;
                    t.tmem = w0 & 0x1FF;
                    t.pal = (w1 >> 20) & 15;
                    t.cmt = (w1 >> 18) & 3;
                    t.maskt = (w1 >> 14) & 15;
                    t.cms = (w1 >> 8) & 3;
                    t.masks = (w1 >> 4) & 15;
                }
                0xF2 => {
                    let t = &mut self.tiles[((w1 >> 24) & 7) as usize];
                    t.uls = (w0 >> 12) & 0xFFF;
                    t.ult = w0 & 0xFFF;
                    t.lrs = (w1 >> 12) & 0xFFF;
                    t.lrt = w1 & 0xFFF;
                    t.size_set = true;
                }
                0xF3 | 0xF4 => {
                    let t = self.tiles[((w1 >> 24) & 7) as usize];
                    self.tmem.insert(t.tmem, Loaded { seg_addr: self.timg });
                }
                0xF0 => {
                    let t = self.tiles[((w1 >> 24) & 7) as usize];
                    self.tluts.insert(t.tmem, self.timg);
                }
                _ => {}
            }
        }
    }
}

fn read_mtx(d: &[u8], a: usize) -> Option<M4> {
    if a + 64 > d.len() {
        return None;
    }
    let mut nm = [0.0; 16];
    for (i, v) in nm.iter_mut().enumerate() {
        *v = (be16(d, a + i * 2) as i16 as f64 * 65536.0 + be16(d, a + 32 + i * 2) as f64) / 65536.0;
    }
    let mut c = [0.0; 16];
    for r in 0..4 {
        for k in 0..4 {
            c[r * 4 + k] = nm[k * 4 + r];
        }
    }
    Some(c)
}

/// The image followed by its mirror image (what a mirroring tile repeats), side by side or
/// one above the other: the PS2 repeats but doesn't mirror.
fn mirror(img: &Image, horizontal: bool) -> Image {
    let (w, h) = (img.w, img.h);
    let (nw, nh) = if horizontal { (w * 2, h) } else { (w, h * 2) };
    let mut rgba = vec![0u8; nw * nh * 4];
    for y in 0..nh {
        for x in 0..nw {
            let (sx, sy) = if horizontal { (if x < w { x } else { 2 * w - 1 - x }, y) } else { (x, if y < h { y } else { 2 * h - 1 - y }) };
            rgba[(y * nw + x) * 4..(y * nw + x) * 4 + 4].copy_from_slice(&img.rgba[(sy * w + sx) * 4..(sy * w + sx) * 4 + 4]);
        }
    }
    Image { w: nw, h: nh, rgba }
}

/// The model in the zobj `d`, in Link's T-pose.
pub fn read(d: &[u8]) -> Result<Model, String> {
    let (table, count, kind) = find_skeleton(d).ok_or("No skeleton found in this .zobj (expected a player model, such as zzplayas's).")?;
    let mut limbs = Vec::new();
    for i in 0..count {
        let p = (be32(d, table + 4 * i) & 0xFFFFFF) as usize;
        if p + 12 > d.len() {
            return Err("a limb past the file's end".into());
        }
        let dl = be32(d, p + 8);
        limbs.push(Limb {
            pos: [be16(d, p) as i16, be16(d, p + 2) as i16, be16(d, p + 4) as i16],
            child: d[p + 6] as i8 as i32,
            sibling: d[p + 7] as i8 as i32,
            dl: if dl >> 24 == 6 { dl & 0xFFFFFF } else { 0 },
        });
    }
    let _ = kind; // adult or child: the same limbs, the same T-pose
    let mut notes = Vec::new();
    let pose = if count == 21 {
        Some(t_pose())
    }
    else {
        notes.push(format!("This skeleton has {count} limbs, not Link's 21: it stays in its unrotated pose."));
        None
    };
    // Each limb's world matrix: its parent's, moved to its joint and turned by the pose.
    let mut world = vec![math::ident(); count];
    let mut parent = vec![None; count];
    let mut order = Vec::new();
    let mut placed = vec![false; count];
    fn place(i: i32, pm: M4, par: Option<usize>, limbs: &[Limb], pose: Option<&Vec<[f64; 3]>>, world: &mut [M4], parent: &mut [Option<usize>], order: &mut Vec<usize>, placed: &mut [bool]) {
        if i < 0 || i as usize >= limbs.len() || placed[i as usize] {
            return;
        }
        let i = i as usize;
        placed[i] = true;
        let l = &limbs[i];
        let r = pose.and_then(|p| p.get(i)).copied().unwrap_or([0.0; 3]);
        let local = math::mul(&math::trans([l.pos[0] as f64, l.pos[1] as f64, l.pos[2] as f64]), &math::mul(&math::mul(&math::rot_z(r[2]), &math::rot_y(r[1])), &math::rot_x(r[0])));
        let w = math::mul(&pm, &local);
        world[i] = w;
        parent[i] = par;
        if l.dl != 0 {
            order.push(i);
        }
        place(l.child, w, Some(i), limbs, pose, world, parent, order, placed);
        place(l.sibling, pm, par, limbs, pose, world, parent, order, placed);
    }
    place(0, math::ident(), None, &limbs, pose.as_ref(), &mut world, &mut parent, &mut order, &mut placed);
    let names: Vec<String> = (0..count).map(|i| if count == 21 { LIMB_NAMES[i].to_string() } else { format!("Limb {i}") }).collect();
    let mut it = Interp {
        d,
        tiles: [Tile::default(); 8],
        timg: 0,
        tmem: HashMap::new(),
        tluts: HashMap::new(),
        tex_on: false,
        tex_scale: [1.0, 1.0],
        tex_tile: 0,
        geom: 0x20005,
        om_h: 1 << 20,
        cc: [15, 15, 31, 4, 7, 7, 7, 4, 15, 15, 31, 4, 7, 7, 7, 4],
        prim: [255; 4],
        env: [255; 4],
        vtx: vec![None; 64],
        mstack: Vec::new(),
        mtx_table: order.iter().map(|&i| (world[i], i)).collect(),
        next_id: 0,
        out: Model { kind: "zobj", ..Default::default() },
        mats: HashMap::new(),
        verts: HashMap::new(),
        back_verts: HashMap::new(),
        two_sided: 0,
        unknown_segments: Default::default(),
        clamp: HashMap::new(),
    };
    // The sheath (and what Link carries on his back) isn't part of a body.
    for &i in &order {
        if count == 21 && i == 19 {
            continue;
        }
        it.mstack = vec![(world[i], i)];
        it.run(limbs[i].dl as usize, 0, i);
    }
    if it.two_sided > 0 {
        notes.push(format!("{} triangles are drawn from both sides (doubled).", it.two_sided));
    }
    let unknown: Vec<String> = it.unknown_segments.iter().map(|s| format!("{s:02X}")).collect();
    if !unknown.is_empty() {
        notes.push(format!("Parts drawn from other files (segments {}) were left out.", unknown.join(", ")));
    }
    let mut out = it.out;
    out.bones = (0..count).map(|i| Bone { name: names[i].clone(), parent: parent[i], world: world[i] }).collect();
    out.notes = notes;
    out.fill_normals();
    if out.triangles.is_empty() {
        return Err("The model's display lists drew no triangles.".into());
    }
    Ok(out)
}
