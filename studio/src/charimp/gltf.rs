//! glTF in and out for the character importer: any rigged glTF (.gltf with its .bin and images,
//! or .glb) read as a source model in its bind pose, a body's Blender export read for its
//! skeleton, and the fitted mesh written into that export in place of the body's own skinned
//! mesh, with a material and PNG per image (the game's import makes CCS materials of them).

use super::math::{self, M4, V3};
use super::{Bone, Image, Material, Model, Vertex};
use crate::json::Value;
use std::path::{Path, PathBuf};

#[derive(Clone)]
pub struct Doc {
    pub json: Value,
    pub buffers: Vec<Vec<u8>>,
    pub dir: PathBuf,
    /// Nodes whose translations (their own and every animation's) are scaled: a body given a
    /// model's limb lengths (fit::proportions).
    pub tscale: std::collections::HashMap<usize, f64>,
}

pub(super) fn num(v: &Value) -> Option<f64> {
    match v {
        Value::Int(i) => Some(*i as f64),
        Value::Float(f) => Some(*f),
        _ => None,
    }
}

pub(super) fn arr<'a>(v: &'a Value, key: &str) -> &'a [Value] {
    v.get(key).and_then(Value::as_arr).map(Vec::as_slice).unwrap_or(&[])
}

pub(super) fn idx(v: &Value, key: &str) -> Option<usize> {
    v.get(key).and_then(Value::as_i64).map(|i| i as usize)
}

fn base64(s: &str) -> Vec<u8> {
    let mut out = Vec::new();
    let (mut acc, mut bits) = (0u32, 0);
    for c in s.bytes() {
        let v = match c {
            b'A'..=b'Z' => c - b'A',
            b'a'..=b'z' => c - b'a' + 26,
            b'0'..=b'9' => c - b'0' + 52,
            b'+' | b'-' => 62,
            b'/' | b'_' => 63,
            _ => continue,
        } as u32;
        acc = acc << 6 | v;
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            out.push((acc >> bits) as u8);
        }
    }
    out
}

fn uri_bytes(dir: &Path, uri: &str) -> Result<Vec<u8>, String> {
    if let Some(rest) = uri.strip_prefix("data:") {
        let comma = rest.find(',').ok_or("a data URI without data")?;
        return Ok(base64(&rest[comma + 1..]));
    }
    let decoded = percent_decode(uri);
    let p = dir.join(&decoded);
    std::fs::read(&p).map_err(|e| format!("{}: {e}", p.display()))
}

fn percent_decode(s: &str) -> String {
    let b = s.as_bytes();
    let mut out = Vec::new();
    let mut i = 0;
    while i < b.len() {
        if b[i] == b'%' && i + 2 < b.len() {
            if let Ok(v) = u8::from_str_radix(&s[i + 1..i + 3], 16) {
                out.push(v);
                i += 3;
                continue;
            }
        }
        out.push(b[i]);
        i += 1;
    }
    String::from_utf8_lossy(&out).into_owned()
}

pub fn load(path: &Path) -> Result<Doc, String> {
    let data = std::fs::read(path).map_err(|e| format!("{}: {e}", path.display()))?;
    load_bytes(&data, path.parent().unwrap_or(Path::new(".")), &path.display().to_string())
}

/// A glTF or .glb file's bytes read: `dir` is where its buffers' files are looked for, `name`
/// what an error calls it.
pub fn load_bytes(data: &[u8], dir: &Path, name: &str) -> Result<Doc, String> {
    let dir = dir.to_path_buf();
    let (text, bin) = if data.len() >= 12 && &data[..4] == b"glTF" {
        // GLB: a JSON chunk, then perhaps a binary one.
        let mut o = 12;
        let (mut text, mut bin) = (String::new(), None);
        while o + 8 <= data.len() {
            let n = u32::from_le_bytes(data[o..o + 4].try_into().unwrap()) as usize;
            let kind = &data[o + 4..o + 8];
            let body = data.get(o + 8..o + 8 + n).ok_or("a GLB chunk cut short")?;
            if kind == b"JSON" {
                text = String::from_utf8_lossy(body).into_owned();
            }
            else if kind == b"BIN\0" {
                bin = Some(body.to_vec());
            }
            o += 8 + n.div_ceil(4) * 4;
        }
        (text, bin)
    }
    else {
        (String::from_utf8_lossy(&data).into_owned(), None)
    };
    let json = crate::json::parse(&text).map_err(|e| format!("{name}: {e}"))?;
    let mut buffers = Vec::new();
    for (i, b) in arr(&json, "buffers").iter().enumerate() {
        match b.get("uri").and_then(Value::as_str) {
            Some(u) => buffers.push(uri_bytes(&dir, u)?),
            None if i == 0 => buffers.push(bin.clone().unwrap_or_default()),
            None => buffers.push(Vec::new()),
        }
    }
    Ok(Doc { json, buffers, dir, tscale: Default::default() })
}

impl Doc {
    fn view_bytes(&self, view: usize) -> Result<(&[u8], usize), String> {
        let v = arr(&self.json, "bufferViews").get(view).ok_or("a missing buffer view")?;
        let buf = self.buffers.get(idx(v, "buffer").unwrap_or(0)).ok_or("a missing buffer")?;
        let off = idx(v, "byteOffset").unwrap_or(0);
        let len = idx(v, "byteLength").unwrap_or(0);
        let s = buf.get(off..off + len).ok_or("a buffer view past its buffer's end")?;
        Ok((s, idx(v, "byteStride").unwrap_or(0)))
    }

    /// An accessor's elements as floats (normalized integers scaled as glTF says).
    pub fn read(&self, accessor: usize) -> Result<Vec<Vec<f64>>, String> {
        let a = arr(&self.json, "accessors").get(accessor).ok_or("a missing accessor")?;
        let count = idx(a, "count").unwrap_or(0);
        let comps = match a.get("type").and_then(Value::as_str).unwrap_or("SCALAR") {
            "SCALAR" => 1,
            "VEC2" => 2,
            "VEC3" => 3,
            "VEC4" => 4,
            "MAT4" => 16,
            t => return Err(format!("accessor type {t} isn't read")),
        };
        let ct = idx(a, "componentType").unwrap_or(5126);
        let size = match ct {
            5120 | 5121 => 1,
            5122 | 5123 => 2,
            _ => 4,
        };
        let normalized = matches!(a.get("normalized"), Some(Value::Bool(true)));
        let Some(view) = idx(a, "bufferView") else { return Ok(vec![vec![0.0; comps]; count]) };
        let (bytes, stride) = self.view_bytes(view)?;
        let stride = if stride == 0 { comps * size } else { stride };
        let off = idx(a, "byteOffset").unwrap_or(0);
        let mut out = Vec::with_capacity(count);
        for i in 0..count {
            let mut e = Vec::with_capacity(comps);
            for c in 0..comps {
                let o = off + i * stride + c * size;
                let b = bytes.get(o..o + size).ok_or("an accessor past its view's end")?;
                let v = match ct {
                    5120 => {
                        let v = b[0] as i8 as f64;
                        if normalized { (v / 127.0).max(-1.0) } else { v }
                    }
                    5121 => {
                        let v = b[0] as f64;
                        if normalized { v / 255.0 } else { v }
                    }
                    5122 => {
                        let v = i16::from_le_bytes([b[0], b[1]]) as f64;
                        if normalized { (v / 32767.0).max(-1.0) } else { v }
                    }
                    5123 => {
                        let v = u16::from_le_bytes([b[0], b[1]]) as f64;
                        if normalized { v / 65535.0 } else { v }
                    }
                    5125 => u32::from_le_bytes([b[0], b[1], b[2], b[3]]) as f64,
                    _ => f32::from_le_bytes([b[0], b[1], b[2], b[3]]) as f64,
                };
                e.push(v);
            }
            out.push(e);
        }
        Ok(out)
    }

    pub(super) fn node_local(&self, n: usize) -> M4 {
        let node = &arr(&self.json, "nodes")[n];
        if let Some(m) = node.get("matrix").and_then(Value::as_arr) {
            let c: Vec<f64> = m.iter().filter_map(num).collect();
            if c.len() == 16 {
                return math::from_gltf(&c);
            }
        }
        let v3 = |k: &str, d: V3| -> V3 {
            let a: Vec<f64> = arr(node, k).iter().filter_map(num).collect();
            if a.len() == 3 { [a[0], a[1], a[2]] } else { d }
        };
        let q: Vec<f64> = arr(node, "rotation").iter().filter_map(num).collect();
        let q = if q.len() == 4 { [q[0], q[1], q[2], q[3]] } else { [0.0, 0.0, 0.0, 1.0] };
        let k = self.tscale.get(&n).copied().unwrap_or(1.0);
        math::trs(math::scale(v3("translation", [0.0; 3]), k), q, v3("scale", [1.0; 3]))
    }

    pub fn parents(&self) -> Vec<Option<usize>> {
        let nodes = arr(&self.json, "nodes");
        let mut p = vec![None; nodes.len()];
        for (i, n) in nodes.iter().enumerate() {
            for c in arr(n, "children") {
                if let Some(c) = c.as_i64() {
                    if (c as usize) < p.len() {
                        p[c as usize] = Some(i);
                    }
                }
            }
        }
        p
    }

    pub fn worlds(&self) -> Vec<M4> {
        self.worlds_with(&std::collections::HashMap::new())
    }

    /// The nodes' world matrices with some nodes' local matrices replaced (a pose).
    pub fn worlds_with(&self, locals: &std::collections::HashMap<usize, M4>) -> Vec<M4> {
        let parents = self.parents();
        let n = parents.len();
        let mut w: Vec<Option<M4>> = vec![None; n];
        fn get(i: usize, d: &Doc, locals: &std::collections::HashMap<usize, M4>, parents: &[Option<usize>], w: &mut Vec<Option<M4>>, depth: usize) -> M4 {
            if let Some(m) = w[i] {
                return m;
            }
            let local = locals.get(&i).copied().unwrap_or_else(|| d.node_local(i));
            let m = match parents[i] {
                Some(p) if depth < 256 => math::mul(&get(p, d, locals, parents, w, depth + 1), &local),
                _ => local,
            };
            w[i] = Some(m);
            m
        }
        (0..n).map(|i| get(i, self, locals, &parents, &mut w, 0)).collect()
    }

    /// The local matrices an animation gives its nodes at its first key (nodes it leaves out
    /// keep their own), by the animation's name.
    pub fn pose_locals(&self, anim: usize) -> Result<std::collections::HashMap<usize, M4>, String> {
        self.pose_locals_at(anim, None)
    }

    /// The same at `time` seconds (None: each channel's first key), linear between keys
    /// (rotations normalized).
    pub fn pose_locals_at(&self, anim: usize, time: Option<f64>) -> Result<std::collections::HashMap<usize, M4>, String> {
        let a = &arr(&self.json, "animations")[anim];
        let samplers = arr(a, "samplers");
        let mut parts: std::collections::HashMap<usize, (V3, [f64; 4], V3)> = std::collections::HashMap::new();
        let nodes = arr(&self.json, "nodes");
        for c in arr(a, "channels") {
            let Some(t) = c.get("target") else { continue };
            let (Some(node), Some(path)) = (idx(t, "node"), t.get("path").and_then(Value::as_str)) else { continue };
            let Some(sm) = idx(c, "sampler").and_then(|i| samplers.get(i)) else { continue };
            let Some(out) = idx(sm, "output") else { continue };
            let vals = self.read(out)?;
            let v: Vec<f64> = match (time, idx(sm, "input")) {
                (Some(tm), Some(inp)) => {
                    let times: Vec<f64> = self.read(inp)?.into_iter().filter_map(|x| x.first().copied()).collect();
                    let k = times.iter().position(|&x| x >= tm).unwrap_or(times.len().saturating_sub(1));
                    if k == 0 || k >= vals.len() || times[k] <= times[k - 1] {
                        vals.get(k.min(vals.len().saturating_sub(1))).cloned().unwrap_or_default()
                    }
                    else {
                        let f = ((tm - times[k - 1]) / (times[k] - times[k - 1])).clamp(0.0, 1.0);
                        let (a, mut b) = (vals[k - 1].clone(), vals[k].clone());
                        if a.len() == 4 && a.iter().zip(&b).map(|(x, y)| x * y).sum::<f64>() < 0.0 {
                            b.iter_mut().for_each(|x| *x = -*x);
                        }
                        let mut v: Vec<f64> = a.iter().zip(&b).map(|(x, y)| x + (y - x) * f).collect();
                        if v.len() == 4 {
                            let n = v.iter().map(|x| x * x).sum::<f64>().sqrt().max(1e-12);
                            v.iter_mut().for_each(|x| *x /= n);
                        }
                        v
                    }
                }
                _ => vals.first().cloned().unwrap_or_default(),
            };
            let v = &v;
            if v.is_empty() {
                continue;
            }
            let e = parts.entry(node).or_insert_with(|| {
                let n = &nodes[node];
                let g = |k: &str, d: &[f64]| -> Vec<f64> {
                    let a: Vec<f64> = arr(n, k).iter().filter_map(num).collect();
                    if a.len() == d.len() { a } else { d.to_vec() }
                };
                let (t, r, s) = (g("translation", &[0.0; 3]), g("rotation", &[0.0, 0.0, 0.0, 1.0]), g("scale", &[1.0; 3]));
                ([t[0], t[1], t[2]], [r[0], r[1], r[2], r[3]], [s[0], s[1], s[2]])
            });
            match (path, v.len()) {
                ("translation", 3) => e.0 = [v[0], v[1], v[2]],
                ("rotation", 4) => e.1 = [v[0], v[1], v[2], v[3]],
                ("scale", 3) => e.2 = [v[0], v[1], v[2]],
                _ => {}
            }
        }
        Ok(parts.into_iter().map(|(n, (t, r, s))| (n, math::trs(math::scale(t, self.tscale.get(&n).copied().unwrap_or(1.0)), r, s))).collect())
    }

    pub fn node_name(&self, n: usize) -> String {
        arr(&self.json, "nodes").get(n).and_then(|x| x.get("name")).and_then(Value::as_str).map(str::to_owned).unwrap_or_else(|| format!("node {n}"))
    }

    fn image(&self, image: usize) -> Option<Image> {
        let im = arr(&self.json, "images").get(image)?;
        let bytes = if let Some(u) = im.get("uri").and_then(Value::as_str) {
            uri_bytes(&self.dir, u).ok()?
        }
        else {
            self.view_bytes(idx(im, "bufferView")?).ok()?.0.to_vec()
        };
        png_rgba(&bytes)
    }
}

/// A PNG's pixels as RGBA (JPEG and other formats give None).
pub fn png_rgba(bytes: &[u8]) -> Option<Image> {
    let mut dec = png::Decoder::new(std::io::Cursor::new(bytes));
    dec.set_transformations(png::Transformations::EXPAND | png::Transformations::STRIP_16 | png::Transformations::ALPHA);
    let mut r = dec.read_info().ok()?;
    let mut buf = vec![0; r.output_buffer_size()];
    let info = r.next_frame(&mut buf).ok()?;
    let (w, h) = (info.width as usize, info.height as usize);
    let rgba = match info.color_type {
        png::ColorType::Rgba => buf[..w * h * 4].to_vec(),
        png::ColorType::GrayscaleAlpha => buf[..w * h * 2].chunks(2).flat_map(|c| [c[0], c[0], c[0], c[1]]).collect(),
        png::ColorType::Rgb => buf[..w * h * 3].chunks(3).flat_map(|c| [c[0], c[1], c[2], 255]).collect(),
        _ => buf[..w * h].iter().flat_map(|&g| [g, g, g, 255]).collect(),
    };
    Some(Image { w, h, rgba })
}

pub(crate) fn solid(c: [f64; 4]) -> Image {
    let px = c.map(|v| (v.clamp(0.0, 1.0) * 255.0).round() as u8);
    Image { w: 8, h: 8, rgba: px.repeat(64) }
}

/// A rigged glTF as a source model, in its bind pose (the inverse bind matrices place the bones
/// where the mesh was skinned). Meshes without a skin under a bone go with that bone.
pub fn read_source(path: &Path) -> Result<Model, String> {
    let doc = load(path)?;
    let nodes = arr(&doc.json, "nodes");
    let skins = arr(&doc.json, "skins");
    if skins.is_empty() {
        return Err("This glTF has no skin (no armature the mesh is weighted to).".into());
    }
    let worlds = doc.worlds();
    let parents = doc.parents();
    // Bones: every skin's joints; each one's bind matrix from its inverse bind matrix.
    let mut bone_of_node = std::collections::HashMap::new();
    let mut bones: Vec<Bone> = Vec::new();
    let mut bind_node = Vec::new();
    for s in skins {
        let joints: Vec<usize> = arr(s, "joints").iter().filter_map(Value::as_i64).map(|j| j as usize).collect();
        let ibms = match idx(s, "inverseBindMatrices") {
            Some(a) => doc.read(a)?,
            None => vec![],
        };
        for (k, &j) in joints.iter().enumerate() {
            if bone_of_node.contains_key(&j) || j >= nodes.len() {
                continue;
            }
            let world = match ibms.get(k) {
                Some(m) if m.len() == 16 => math::invert(&math::from_gltf(m)),
                _ => worlds[j],
            };
            bone_of_node.insert(j, bones.len());
            bones.push(Bone { name: doc.node_name(j), parent: None, world });
            bind_node.push(j);
        }
    }
    for (b, &n) in bind_node.iter().enumerate() {
        let mut p = parents[n];
        while let Some(pn) = p {
            if let Some(&pb) = bone_of_node.get(&pn) {
                bones[b].parent = Some(pb);
                break;
            }
            p = parents[pn];
        }
    }
    let mut model = Model { kind: "gltf", bones, ..Default::default() };
    // Materials: base colour texture times factor, else the factor alone.
    let mats = arr(&doc.json, "materials");
    let mut mat_index = std::collections::HashMap::new();
    let mut material_of = |m: Option<usize>, model: &mut Model| -> usize {
        let key = m.unwrap_or(usize::MAX);
        if let Some(&i) = mat_index.get(&key) {
            return i;
        }
        let mv = m.and_then(|m| mats.get(m));
        let pbr = mv.and_then(|m| m.get("pbrMetallicRoughness"));
        let factor: Vec<f64> = pbr.map(|p| arr(p, "baseColorFactor").iter().filter_map(num).collect()).unwrap_or_default();
        let factor = if factor.len() == 4 { [factor[0], factor[1], factor[2], factor[3]] } else { [1.0; 4] };
        let tex = pbr.and_then(|p| p.get("baseColorTexture")).and_then(|t| idx(t, "index"));
        let img = tex.and_then(|t| arr(&doc.json, "textures").get(t)).and_then(|t| idx(t, "source")).and_then(|i| doc.image(i));
        let image = match img {
            Some(mut im) => {
                if factor != [1.0; 4] {
                    for p in im.rgba.chunks_mut(4) {
                        for k in 0..4 {
                            p[k] = (p[k] as f64 * factor[k]).round().clamp(0.0, 255.0) as u8;
                        }
                    }
                }
                im
            }
            None => {
                if tex.is_some() {
                    model.notes.push(format!("Material '{}': its image isn't a PNG, so it takes its colour alone.", mv.and_then(|m| m.get("name")).and_then(Value::as_str).unwrap_or("?")));
                }
                solid(factor)
            }
        };
        let raw = mv.and_then(|m| m.get("name")).and_then(Value::as_str).unwrap_or("material");
        let clean: String = raw.chars().map(|c| if c.is_ascii_alphanumeric() { c } else { '_' }).collect();
        let face = super::face_material(&clean);
        let name = if face.is_some() { clean.clone() } else { format!("src_{}", clean) };
        let i = model.materials.len();
        model.materials.push(Material { name, image, face });
        mat_index.insert(key, i);
        i
    };
    for (n, node) in nodes.iter().enumerate() {
        let Some(mesh) = idx(node, "mesh") else { continue };
        let skin = idx(node, "skin");
        let joints: Vec<usize> = skin.and_then(|s| skins.get(s)).map(|s| arr(s, "joints").iter().filter_map(Value::as_i64).map(|j| j as usize).collect()).unwrap_or_default();
        // An unskinned mesh: placed by its node, weighted to the nearest bone above it.
        let rigid = if skin.is_none() {
            let mut p = Some(n);
            let mut found = None;
            while let Some(pn) = p {
                if let Some(&b) = bone_of_node.get(&pn) {
                    found = Some((b, pn));
                    break;
                }
                p = parents[pn];
            }
            match found {
                Some((b, bn)) => Some((b, math::mul(&model.bones[b].world, &math::mul(&math::invert(&worlds[bn]), &worlds[n])))),
                None => continue,
            }
        }
        else {
            None
        };
        let Some(mv) = arr(&doc.json, "meshes").get(mesh) else { continue };
        for prim in arr(mv, "primitives") {
            if idx(prim, "mode").unwrap_or(4) != 4 {
                continue;
            }
            let attrs = prim.get("attributes").ok_or("a primitive without attributes")?;
            let Some(pa) = idx(attrs, "POSITION") else { continue };
            let pos = doc.read(pa)?;
            let nor = idx(attrs, "NORMAL").map(|a| doc.read(a)).transpose()?;
            let uv = idx(attrs, "TEXCOORD_0").map(|a| doc.read(a)).transpose()?;
            let j0 = idx(attrs, "JOINTS_0").map(|a| doc.read(a)).transpose()?;
            let w0 = idx(attrs, "WEIGHTS_0").map(|a| doc.read(a)).transpose()?;
            let j1 = idx(attrs, "JOINTS_1").map(|a| doc.read(a)).transpose()?;
            let w1 = idx(attrs, "WEIGHTS_1").map(|a| doc.read(a)).transpose()?;
            let m = material_of(idx(prim, "material"), &mut model);
            let base = model.vertices.len() as u32;
            for i in 0..pos.len() {
                let p = [pos[i][0], pos[i][1], pos[i][2]];
                let nr = nor.as_ref().map(|n| [n[i][0], n[i][1], n[i][2]]).unwrap_or([0.0; 3]);
                let mut weights: Vec<(usize, f64)> = Vec::new();
                let (p, nr) = if let Some((b, m)) = rigid {
                    weights.push((b, 1.0));
                    (math::point(&m, p), math::norm(math::dir(&m, nr)))
                }
                else {
                    for (js, ws) in [(&j0, &w0), (&j1, &w1)] {
                        if let (Some(js), Some(ws)) = (js, ws) {
                            for k in 0..js[i].len().min(ws[i].len()) {
                                let w = ws[i][k];
                                if w > 0.0 {
                                    if let Some(&b) = joints.get(js[i][k] as usize).and_then(|jn| bone_of_node.get(jn)) {
                                        weights.push((b, w));
                                    }
                                }
                            }
                        }
                    }
                    (p, nr)
                };
                let total: f64 = weights.iter().map(|w| w.1).sum();
                if total > 0.0 {
                    weights.iter_mut().for_each(|w| w.1 /= total);
                }
                else {
                    weights = vec![(0, 1.0)];
                }
                let t = uv.as_ref().map(|u| [u[i][0], u[i][1]]).unwrap_or([0.5, 0.5]);
                model.vertices.push(Vertex { pos: p, normal: nr, uv: t, weights });
            }
            let index: Vec<u32> = match idx(prim, "indices") {
                Some(a) => doc.read(a)?.iter().map(|e| e[0] as u32).collect(),
                None => (0..pos.len() as u32).collect(),
            };
            for t in index.chunks_exact(3) {
                model.triangles.push(([base + t[0], base + t[1], base + t[2]], m));
            }
        }
    }
    if model.triangles.is_empty() {
        return Err("This glTF's skinned meshes have no triangles.".into());
    }
    model.fill_normals();
    Ok(model)
}

/// A body's skeleton from its Blender export: the skinned mesh's node and mesh, its joints'
/// names, and each joint's bind matrix.
#[derive(Clone)]
pub struct Target {
    pub doc: Doc,
    pub path: PathBuf,
    pub mesh_node: usize,
    pub mesh: usize,
    pub joint_nodes: Vec<usize>,
    pub names: Vec<String>,
    pub parents: Vec<Option<usize>>,
    pub bind: Vec<M4>,
    /// The pose the fit is made in: the most upright first frame among the body's animations
    /// (or the bind pose, if none is straighter). Kite's bind pose is a fencer's stance
    /// (hips and shoulders turned apart, knees bent), a poor match for a model standing straight.
    pub rest: Vec<M4>,
    pub rest_name: Option<String>,
    /// The animation the rest pose is the first frame of.
    pub rest_anim: Option<usize>,
    pub skin: usize,
    /// The bind pose the export's own mesh is in (before a rescale).
    pub bind0: Vec<M4>,
    /// Each joint's own vertices in the rest pose: their sum and count.
    pub centroids: Vec<(V3, usize)>,
    /// The body's own mesh's height, for the scale.
    pub height: f64,
    pub up: V3,
}

/// How far a pose is from standing straight, in degrees: the knees' bend, the shoulders'
/// turn against the hips, and the feet apart (the angle of each leg off vertical).
fn upright_score(rest: &[M4], jn: &dyn Fn(&str) -> Option<usize>) -> f64 {
    let p = |n: &str| jn(n).map(|j| math::origin(&rest[j]));
    let ang = |a: V3, b: V3| math::dot(math::norm(a), math::norm(b)).clamp(-1.0, 1.0).acos().to_degrees();
    let mut score = 0.0;
    let (Some(head), Some(pelvis)) = (p("head"), p("pelvis")) else { return f64::MAX };
    let up = math::norm(math::sub(head, pelvis));
    let flat = |v: V3| math::sub(v, math::scale(up, math::dot(v, up)));
    for s in ["l", "r"] {
        if let (Some(t), Some(c), Some(f)) = (p(&format!("{s} thigh")), p(&format!("{s} calf")), p(&format!("{s} foot"))) {
            score += 180.0 - ang(math::sub(t, c), math::sub(f, c));
            score += ang(math::sub(t, f), up);
        }
    }
    if let (Some(lt), Some(rt), Some(la), Some(ra)) = (p("l thigh"), p("r thigh"), p("l upperarm"), p("r upperarm")) {
        score += ang(flat(math::sub(rt, lt)), flat(math::sub(ra, la)));
    }
    score
}

/// Where the body's export is kept as it was before the first import: `blender/original/`
/// (the game reads only the files directly in `blender/`). Each import starts from it, so a
/// second import doesn't build on the first.
pub fn original_of(path: &Path) -> PathBuf {
    path.parent().unwrap_or(Path::new(".")).join("original").join(path.file_name().unwrap_or_default())
}

/// Puts the body's export back as it was before any import.
pub fn restore_original(path: &Path) -> Result<(), String> {
    let orig = original_of(path);
    let doc = load(&orig)?;
    let dir = path.parent().unwrap_or(Path::new("."));
    for b in arr(&doc.json, "buffers") {
        if let Some(u) = b.get("uri").and_then(Value::as_str).filter(|u| !u.starts_with("data:")) {
            let name = percent_decode(u);
            std::fs::copy(orig.parent().unwrap().join(&name), dir.join(&name)).map_err(|e| e.to_string())?;
        }
    }
    std::fs::copy(&orig, path).map_err(|e| e.to_string())?;
    Ok(())
}

pub fn read_target(path: &Path) -> Result<Target, String> {
    let orig = original_of(path);
    let doc = load(if orig.is_file() { &orig } else { path })?;
    let nodes = arr(&doc.json, "nodes");
    let (mesh_node, mesh, skin) = nodes
        .iter()
        .enumerate()
        .filter_map(|(i, n)| Some((i, idx(n, "mesh")?, idx(n, "skin")?)))
        .next()
        .ok_or("This body's export has no skinned mesh.")?;
    let s = &arr(&doc.json, "skins")[skin];
    let joint_nodes: Vec<usize> = arr(s, "joints").iter().filter_map(Value::as_i64).map(|j| j as usize).collect();
    let ibms = doc.read(idx(s, "inverseBindMatrices").ok_or("the body's skin has no inverse bind matrices")?)?;
    let bind: Vec<M4> = ibms.iter().map(|m| math::invert(&math::from_gltf(m))).collect();
    let names = joint_nodes.iter().map(|&j| doc.node_name(j)).collect();
    let node_parents = doc.parents();
    let parents = joint_nodes
        .iter()
        .map(|&j| {
            let mut p = node_parents[j];
            while let Some(pn) = p {
                if let Some(k) = joint_nodes.iter().position(|&x| x == pn) {
                    return Some(k);
                }
                p = node_parents[pn];
            }
            None
        })
        .collect();
    // The body's own mesh: its height along the axis from the feet to the head.
    let mut pts = Vec::new();
    for prim in arr(&arr(&doc.json, "meshes")[mesh], "primitives") {
        if let Some(a) = prim.get("attributes").and_then(|a| idx(a, "POSITION")) {
            pts.extend(doc.read(a)?.into_iter().map(|p| [p[0], p[1], p[2]]));
        }
    }
    // The rest pose: the idle's first frame.
    // Skinning moves a bind-pose point by posed world x inverse bind, so a joint's own frame
    // (its bind matrix) lands on its posed world matrix: a pose's rest matrices are those.
    let anims = arr(&doc.json, "animations");
    let jn = |nm: &str| joint_nodes.iter().position(|&j| super::fit::canonical(&doc.node_name(j)) == nm);
    let mut best: Option<(f64, usize, Vec<M4>)> = None;
    for i in 0..anims.len() {
        let worlds = doc.worlds_with(&doc.pose_locals(i)?);
        let rest: Vec<M4> = joint_nodes.iter().map(|&j| worlds[j]).collect();
        let score = upright_score(&rest, &jn);
        if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
            eprintln!("pose {:<18} {:.1}", anims[i].get("name").and_then(Value::as_str).unwrap_or("?"), score);
        }
        if best.as_ref().is_none_or(|b| score < b.0) {
            best = Some((score, i, rest));
        }
    }
    let bind_score = upright_score(&bind, &jn);
    let (rest, rest_name, rest_anim) = match best {
        Some((score, i, rest)) if score < bind_score - 1.0 => (rest, anims[i].get("name").and_then(Value::as_str).map(str::to_owned), Some(i)),
        _ => (bind.clone(), None, None),
    };
    // The middle of each joint's own mesh in the rest pose (each vertex by its heaviest joint,
    // moved as skinning moves it), for parts the skeleton alone gives no facing (the feet).
    let mut acc = vec![([0.0; 3], 0usize); joint_nodes.len()];
    for prim in arr(&arr(&doc.json, "meshes")[mesh], "primitives") {
        let Some(attrs) = prim.get("attributes") else { continue };
        let (Some(pa), Some(ja), Some(wa)) = (idx(attrs, "POSITION"), idx(attrs, "JOINTS_0"), idx(attrs, "WEIGHTS_0")) else { continue };
        let (ps, js, ws) = (doc.read(pa)?, doc.read(ja)?, doc.read(wa)?);
        for ((p, j), w) in ps.iter().zip(&js).zip(&ws) {
            let k = (0..4).max_by(|&a, &b| w[a].total_cmp(&w[b])).unwrap_or(0);
            let jt = j[k] as usize;
            if jt < acc.len() {
                // (kept in the joint's own space, so they follow a rescaled skeleton)
                let q = math::point(&math::invert(&bind[jt]), [p[0], p[1], p[2]]);
                acc[jt].0 = math::add(acc[jt].0, q);
                acc[jt].1 += 1;
            }
        }
    }
    let centroids: Vec<(V3, usize)> = acc;
    let bind0 = bind.clone();
    let mut t = Target { doc, path: path.to_path_buf(), mesh_node, mesh, joint_nodes, names, parents, bind, rest, rest_name, rest_anim, skin, bind0, centroids, height: 0.0, up: [0.0, 1.0, 0.0] };
    t.up = t.up_axis();
    t.height = {
        let (lo, hi) = pts.iter().fold((f64::MAX, f64::MIN), |(lo, hi), p| (lo.min(math::dot(*p, t.up)), hi.max(math::dot(*p, t.up))));
        if hi > lo { hi - lo } else { 1.0 }
    };
    Ok(t)
}

impl Target {
    /// Each joint's skinning matrix (posed world x inverse bind) at a frame of an animation.
    pub fn skinning_at(&self, anim: &str, time: f64) -> Result<Vec<M4>, String> {
        let anims = arr(&self.doc.json, "animations");
        let i = anims.iter().position(|a| a.get("name").and_then(Value::as_str).is_some_and(|n| n.eq_ignore_ascii_case(anim) || n.to_ascii_lowercase().ends_with(&anim.to_ascii_lowercase()))).ok_or(format!("no animation {anim}"))?;
        let worlds = self.doc.worlds_with(&self.doc.pose_locals_at(i, Some(time))?);
        Ok(self.joint_nodes.iter().enumerate().map(|(k, &j)| math::mul(&worlds[j], &math::invert(&self.bind[k]))).collect())
    }

    pub fn joint(&self, name: &str) -> Option<usize> {
        self.names.iter().position(|n| n == name)
    }
    /// A joint by its shared name ("l thigh"), whatever the body's prefix.
    pub fn part(&self, part: &str) -> Option<usize> {
        self.names.iter().position(|n| super::fit::canonical(n) == part)
    }
    /// The middle of a joint's mesh with its children's whose names have `with` in them (a
    /// foot's toes), in the rest pose.
    pub fn mesh_middle(&self, j: usize, with: &str) -> Option<V3> {
        // A joint's sum of points, moved: its rotation applied to the sum plus its place once per point.
        let world = |k: usize| math::add(math::dir(&self.rest[k], self.centroids[k].0), math::scale(math::origin(&self.rest[k]), self.centroids[k].1 as f64));
        let (mut sum, mut n) = (world(j), self.centroids[j].1);
        for k in 0..self.names.len() {
            if self.parents[k] == Some(j) && super::fit::canonical(&self.names[k]).contains(with) {
                sum = math::add(sum, world(k));
                n += self.centroids[k].1;
            }
        }
        (n > 0).then(|| math::scale(sum, 1.0 / n as f64))
    }

    /// Gives the body new limb lengths: the nodes' translations scaled (`scales`, by node), its
    /// bind and rest poses made again from them.
    pub fn rescale(&mut self, scales: std::collections::HashMap<usize, f64>) -> Result<(), String> {
        self.doc.tscale = Default::default();
        let before = self.doc.worlds();
        self.doc.tscale = scales;
        let after = self.doc.worlds();
        // (the bind matrices moved as their nodes moved, should the skin's differ from its nodes)
        self.bind = self.joint_nodes.iter().zip(&self.bind).map(|(&j, b)| math::mul(&math::mul(&after[j], &math::invert(&before[j])), b)).collect();
        self.rest = match self.rest_anim {
            Some(i) => {
                let w = self.doc.worlds_with(&self.doc.pose_locals(i)?);
                self.joint_nodes.iter().map(|&j| w[j]).collect()
            }
            None => self.bind.clone(),
        };
        self.up = self.up_axis();
        Ok(())
    }
    /// A joint's place in the rest pose.
    pub fn pos(&self, j: usize) -> V3 {
        math::origin(&self.rest[j])
    }
    /// What moves a point of the rest pose with joint `j` to the bind pose.
    pub fn to_bind(&self, j: usize) -> M4 {
        math::mul(&self.bind[j], &math::invert(&self.rest[j]))
    }
    /// Up: from the feet's middle to the head.
    fn up_axis(&self) -> V3 {
        let find = |k: &str| self.names.iter().position(|n| n.ends_with(k));
        match (find(" head"), find(" l foot"), find(" r foot")) {
            (Some(h), Some(l), Some(r)) => math::norm(math::sub(self.pos(h), math::scale(math::add(self.pos(l), self.pos(r)), 0.5))),
            _ => [0.0, 1.0, 0.0],
        }
    }
}

/// The fitted mesh written over the body's skinned mesh in its export (the body's own faces
/// gone), each material a new glTF material with its PNG beside the file.
pub fn write_target(t: &mut Target, model: &Model, prefix: &str) -> Result<Vec<PathBuf>, String> {
    let dir = t.path.parent().unwrap_or(Path::new(".")).to_path_buf();
    // The export as it was, kept before the first import overwrites it.
    let orig = original_of(&t.path);
    if !orig.is_file() {
        let od = orig.parent().unwrap();
        std::fs::create_dir_all(od).map_err(|e| format!("{}: {e}", od.display()))?;
        for b in arr(&t.doc.json, "buffers") {
            if let Some(u) = b.get("uri").and_then(Value::as_str).filter(|u| !u.starts_with("data:")) {
                let name = percent_decode(u);
                std::fs::copy(dir.join(&name), od.join(&name)).map_err(|e| format!("{name}: {e}"))?;
            }
        }
        std::fs::copy(&t.path, &orig).map_err(|e| format!("{}: {e}", t.path.display()))?;
    }
    let mut written = Vec::new();
    // A body given new limb lengths: every animation's translation keys on the scaled nodes, read
    // before the buffer is taken.
    let tscale = t.doc.tscale.clone();
    let mut scaled_keys = Vec::new();
    for (ai, a) in arr(&t.doc.json, "animations").iter().enumerate() {
        let samplers = arr(a, "samplers");
        for c in arr(a, "channels") {
            let Some(tg) = c.get("target") else { continue };
            let (Some(node), Some("translation")) = (idx(tg, "node"), tg.get("path").and_then(Value::as_str)) else { continue };
            let (Some(&k), Some(si)) = (tscale.get(&node), idx(c, "sampler")) else { continue };
            let Some(out) = samplers.get(si).and_then(|sm| idx(sm, "output")) else { continue };
            let vals: Vec<f32> = t.doc.read(out)?.iter().flat_map(|v| v.iter().map(move |x| (x * k) as f32)).collect();
            scaled_keys.push((ai, si, vals));
        }
    }
    let mut bin = std::mem::take(&mut t.doc.buffers[0]);
    let json = &mut t.doc.json;
    let push_view = |bin: &mut Vec<u8>, json: &mut Value, data: &[u8], target: Option<i64>| -> i64 {
        while bin.len() % 4 != 0 {
            bin.push(0);
        }
        let off = bin.len();
        bin.extend_from_slice(data);
        let mut v = vec![("buffer".to_string(), Value::Int(0)), ("byteOffset".into(), Value::Int(off as i64)), ("byteLength".into(), Value::Int(data.len() as i64))];
        if let Some(tg) = target {
            v.push(("target".into(), Value::Int(tg)));
        }
        let views = obj_arr(json, "bufferViews");
        views.push(Value::Obj(v));
        views.len() as i64 - 1
    };
    let push_accessor = |json: &mut Value, view: i64, ct: i64, count: usize, ty: &str, minmax: Option<(V3, V3)>| -> i64 {
        let mut a = vec![("bufferView".to_string(), Value::Int(view)), ("componentType".into(), Value::Int(ct)), ("count".into(), Value::Int(count as i64)), ("type".into(), Value::Str(ty.into()))];
        if let Some((lo, hi)) = minmax {
            a.push(("min".into(), Value::Arr(lo.iter().map(|&v| Value::Float(v)).collect())));
            a.push(("max".into(), Value::Arr(hi.iter().map(|&v| Value::Float(v)).collect())));
        }
        let acc = obj_arr(json, "accessors");
        acc.push(Value::Obj(a));
        acc.len() as i64 - 1
    };
    if !tscale.is_empty() {
        // The nodes' own translations.
        if let Some(Value::Arr(nodes)) = json.get_mut("nodes") {
            for (&n, &k) in &tscale {
                if let Some(Value::Arr(tr)) = nodes.get_mut(n).and_then(|v| v.get_mut("translation")) {
                    for v in tr.iter_mut() {
                        if let Some(x) = num(v) {
                            *v = Value::Float(x * k);
                        }
                    }
                }
            }
        }
        // The inverse bind matrices of the new bind pose.
        let data: Vec<u8> = t
            .bind
            .iter()
            .flat_map(|b| {
                let m = math::invert(b);
                (0..16).map(move |i| m[(i % 4) * 4 + i / 4] as f32)
            })
            .flat_map(f32::to_le_bytes)
            .collect();
        let view = push_view(&mut bin, json, &data, None);
        let acc = push_accessor(json, view, 5126, t.bind.len(), "MAT4", None);
        if let Some(Value::Obj(sk)) = json.get_mut("skins").and_then(|s| match s {
            Value::Arr(a) => a.get_mut(t.skin),
            _ => None,
        }) {
            match sk.iter_mut().find(|(k, _)| k == "inverseBindMatrices") {
                Some((_, v)) => *v = Value::Int(acc),
                None => sk.push(("inverseBindMatrices".into(), Value::Int(acc))),
            }
        }
        // The animations' translation keys.
        for (ai, si, vals) in &scaled_keys {
            let data: Vec<u8> = vals.iter().flat_map(|x| x.to_le_bytes()).collect();
            let view = push_view(&mut bin, json, &data, None);
            let acc = push_accessor(json, view, 5126, vals.len() / 3, "VEC3", None);
            let sampler = json.get_mut("animations").and_then(|a| match a {
                Value::Arr(a) => a.get_mut(*ai),
                _ => None,
            });
            if let Some(Value::Obj(sm)) = sampler.and_then(|a| a.get_mut("samplers")).and_then(|s| match s {
                Value::Arr(s) => s.get_mut(*si),
                _ => None,
            }) {
                if let Some((_, v)) = sm.iter_mut().find(|(k, _)| k == "output") {
                    *v = Value::Int(acc);
                }
            }
        }
    }
    // Materials and their images.
    let mut mat_ids = Vec::new();
    for m in &model.materials {
        let file = format!("{prefix}{}.png", m.name);
        let p = dir.join(&file);
        crate::pictures::write_rgba(&p, m.image.w, m.image.h, &m.image.rgba)?;
        written.push(p);
        let images = obj_arr(json, "images");
        images.push(Value::Obj(vec![("uri".into(), Value::Str(file.clone()))]));
        let image = images.len() as i64 - 1;
        let textures = obj_arr(json, "textures");
        textures.push(Value::Obj(vec![("source".into(), Value::Int(image))]));
        let tex = textures.len() as i64 - 1;
        let mats = obj_arr(json, "materials");
        let name = if m.face.is_some() { m.name.clone() } else { format!("{prefix}{}", m.name) };
        mats.push(Value::Obj(vec![
            ("name".into(), Value::Str(name)),
            ("pbrMetallicRoughness".into(), Value::Obj(vec![("baseColorTexture".into(), Value::Obj(vec![("index".into(), Value::Int(tex))]))])),
        ]));
        mat_ids.push(mats.len() as i64 - 1);
    }
    // One primitive per material, the vertices each uses.
    let mut prims = Vec::new();
    for (mi, &mid) in mat_ids.iter().enumerate() {
        let tris: Vec<[u32; 3]> = model.triangles.iter().filter(|(_, m)| *m == mi).map(|(t, _)| *t).collect();
        if tris.is_empty() {
            continue;
        }
        let mut remap = std::collections::HashMap::new();
        let mut order = Vec::new();
        let index: Vec<u32> = tris
            .iter()
            .flatten()
            .map(|&v| {
                *remap.entry(v).or_insert_with(|| {
                    order.push(v);
                    order.len() as u32 - 1
                })
            })
            .collect();
        let (mut pos, mut nor, mut uv, mut jo, mut we) = (Vec::new(), Vec::new(), Vec::new(), Vec::new(), Vec::new());
        let (mut lo, mut hi) = ([f64::MAX; 3], [f64::MIN; 3]);
        for &v in &order {
            let vx = &model.vertices[v as usize];
            for k in 0..3 {
                lo[k] = lo[k].min(vx.pos[k]);
                hi[k] = hi[k].max(vx.pos[k]);
                pos.extend_from_slice(&(vx.pos[k] as f32).to_le_bytes());
                nor.extend_from_slice(&(vx.normal[k] as f32).to_le_bytes());
            }
            uv.extend_from_slice(&(vx.uv[0] as f32).to_le_bytes());
            uv.extend_from_slice(&(vx.uv[1] as f32).to_le_bytes());
            let mut ws = vx.weights.clone();
            ws.sort_by(|a, b| b.1.total_cmp(&a.1));
            ws.truncate(4);
            let total: f64 = ws.iter().map(|w| w.1).sum::<f64>().max(1e-9);
            for k in 0..4 {
                let (j, w) = ws.get(k).copied().unwrap_or((0, 0.0));
                jo.extend_from_slice(&(j as u16).to_le_bytes());
                we.extend_from_slice(&((w / total) as f32).to_le_bytes());
            }
        }
        let n = order.len();
        let vp = push_view(&mut bin, json, &pos, Some(34962));
        let ap = push_accessor(json, vp, 5126, n, "VEC3", Some((lo, hi)));
        let vn = push_view(&mut bin, json, &nor, Some(34962));
        let an = push_accessor(json, vn, 5126, n, "VEC3", None);
        let vu = push_view(&mut bin, json, &uv, Some(34962));
        let au = push_accessor(json, vu, 5126, n, "VEC2", None);
        let vj = push_view(&mut bin, json, &jo, Some(34962));
        let aj = push_accessor(json, vj, 5123, n, "VEC4", None);
        let vw = push_view(&mut bin, json, &we, Some(34962));
        let aw = push_accessor(json, vw, 5126, n, "VEC4", None);
        let ib: Vec<u8> = index.iter().flat_map(|i| i.to_le_bytes()).collect();
        let vi = push_view(&mut bin, json, &ib, Some(34963));
        let ai = push_accessor(json, vi, 5125, index.len(), "SCALAR", None);
        prims.push(Value::Obj(vec![
            (
                "attributes".into(),
                Value::Obj(vec![
                    ("POSITION".into(), Value::Int(ap)),
                    ("NORMAL".into(), Value::Int(an)),
                    ("TEXCOORD_0".into(), Value::Int(au)),
                    ("JOINTS_0".into(), Value::Int(aj)),
                    ("WEIGHTS_0".into(), Value::Int(aw)),
                ]),
            ),
            ("indices".into(), Value::Int(ai)),
            ("material".into(), Value::Int(mid)),
        ]));
    }
    let mesh = json.get_mut("meshes").and_then(|m| match m {
        Value::Arr(a) => a.get_mut(t.mesh),
        _ => None,
    });
    let Some(Value::Obj(mesh)) = mesh else { return Err("the body's mesh is missing".into()) };
    match mesh.iter_mut().find(|(k, _)| k == "primitives") {
        Some((_, v)) => *v = Value::Arr(prims),
        None => mesh.push(("primitives".into(), Value::Arr(prims))),
    }
    // The buffer: written back to its file.
    let uri = arr(json, "buffers").first().and_then(|b| b.get("uri")).and_then(Value::as_str).map(str::to_owned).ok_or("the body's export has no .bin buffer")?;
    if let Some(Value::Arr(bufs)) = json.get_mut("buffers") {
        if let Some(Value::Obj(b)) = bufs.get_mut(0) {
            for (k, v) in b.iter_mut() {
                if k == "byteLength" {
                    *v = Value::Int(bin.len() as i64);
                }
            }
        }
    }
    let bin_path = dir.join(percent_decode(&uri));
    std::fs::write(&bin_path, &bin).map_err(|e| format!("{}: {e}", bin_path.display()))?;
    std::fs::write(&t.path, crate::json::dump(json)).map_err(|e| format!("{}: {e}", t.path.display()))?;
    t.doc.buffers[0] = bin;
    written.push(bin_path);
    written.push(t.path.clone());
    Ok(written)
}

pub(super) fn obj_arr<'a>(json: &'a mut Value, key: &str) -> &'a mut Vec<Value> {
    let Value::Obj(m) = json else { panic!("the glTF's top level isn't an object") };
    if !m.iter().any(|(k, _)| k == key) {
        m.push((key.to_string(), Value::Arr(Vec::new())));
    }
    match m.iter_mut().find(|(k, _)| k == key) {
        Some((_, Value::Arr(a))) => a,
        _ => panic!("glTF '{key}' isn't an array"),
    }
}
