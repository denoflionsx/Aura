//! Wavefront .obj models (with their .mtl's diffuse colour and texture, PNG) read as a source
//! model. An .obj has no skeleton: autorig.rs gives it one.

use super::gltf::{png_rgba, solid};
use super::{Material, Model, Vertex};
use std::collections::HashMap;
use std::path::Path;

struct Mtl {
    colour: [f64; 4],
    texture: Option<std::path::PathBuf>,
}

fn read_mtl(path: &Path) -> Vec<(String, Mtl)> {
    let mut out: Vec<(String, Mtl)> = Vec::new();
    let Ok(text) = std::fs::read_to_string(path) else { return out };
    let dir = path.parent().unwrap_or(Path::new("."));
    for line in text.lines() {
        let line = line.trim();
        let (key, rest) = line.split_once(char::is_whitespace).unwrap_or((line, ""));
        let rest = rest.trim();
        match key {
            "newmtl" => out.push((rest.to_owned(), Mtl { colour: [1.0; 4], texture: None })),
            "Kd" => {
                if let Some(m) = out.last_mut() {
                    let c: Vec<f64> = rest.split_whitespace().filter_map(|x| x.parse().ok()).collect();
                    if c.len() >= 3 {
                        m.1.colour = [c[0], c[1], c[2], m.1.colour[3]];
                    }
                }
            }
            "d" => {
                if let (Some(m), Ok(a)) = (out.last_mut(), rest.parse::<f64>()) {
                    m.1.colour[3] = a;
                }
            }
            "map_Kd" => {
                if let Some(m) = out.last_mut() {
                    // (options before the file name, as in "-s 1 1 1 file.png", skipped)
                    let file = rest.split_whitespace().last().unwrap_or(rest);
                    let p = dir.join(rest);
                    m.1.texture = Some(if p.is_file() { p } else { dir.join(file) });
                }
            }
            _ => {}
        }
    }
    out
}

pub fn read(path: &Path) -> Result<Model, String> {
    let text = std::fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let dir = path.parent().unwrap_or(Path::new("."));
    let (mut vs, mut vts, mut vns): (Vec<[f64; 3]>, Vec<[f64; 2]>, Vec<[f64; 3]>) = (Vec::new(), Vec::new(), Vec::new());
    let mut mtls: Vec<(String, Mtl)> = Vec::new();
    let mut model = Model { kind: "obj", ..Default::default() };
    let mut mat_of: HashMap<String, usize> = HashMap::new();
    let mut current: Option<usize> = None;
    let mut verts: HashMap<(usize, Option<usize>, Option<usize>, usize, u16), u32> = HashMap::new();
    let mut part: u16 = 0;
    let mut notes = Vec::new();
    let mut material = |name: &str, model: &mut Model, mtls: &[(String, Mtl)]| -> usize {
        if let Some(&m) = mat_of.get(name) {
            return m;
        }
        // The .mtl's material of that name, else one whose name starts with it (Blender's
        // "g0m0.007" for "g0m0"), else its only one.
        let found = mtls.iter().find(|(n, _)| n == name).or_else(|| mtls.iter().find(|(n, _)| n.starts_with(name))).or_else(|| (mtls.len() == 1).then(|| &mtls[0]));
        let image = found
            .and_then(|(_, m)| m.texture.as_ref())
            .and_then(|t| std::fs::read(t).ok())
            .and_then(|b| png_rgba(&b))
            .unwrap_or_else(|| solid(found.map(|(_, m)| m.colour).unwrap_or([0.8, 0.8, 0.8, 1.0])));
        let clean: String = name.chars().map(|c| if c.is_ascii_alphanumeric() { c } else { '_' }).collect();
        let face = super::face_material(name);
        model.materials.push(Material { name: if face.is_some() { name.to_owned() } else { format!("src_{clean}") }, image, face });
        let m = model.materials.len() - 1;
        mat_of.insert(name.to_owned(), m);
        m
    };
    for line in text.lines() {
        let line = line.trim();
        let (key, rest) = line.split_once(char::is_whitespace).unwrap_or((line, ""));
        let nums = || rest.split_whitespace().filter_map(|x| x.parse::<f64>().ok()).collect::<Vec<f64>>();
        match key {
            "v" => {
                let n = nums();
                if n.len() >= 3 {
                    vs.push([n[0], n[1], n[2]]);
                }
            }
            "vt" => {
                let n = nums();
                // (an .obj's v counts from the image's bottom; the model's from its top)
                vts.push([n.first().copied().unwrap_or(0.0), 1.0 - n.get(1).copied().unwrap_or(0.0)]);
            }
            "vn" => {
                let n = nums();
                if n.len() >= 3 {
                    vns.push([n[0], n[1], n[2]]);
                }
            }
            // A named piece: its own triangles and vertices (a cape apart from the body under it).
            "o" | "g" => {
                let name = rest.trim();
                if !name.is_empty() {
                    part = match model.parts.iter().position(|p| p == name) {
                        Some(i) => i as u16,
                        None => {
                            model.parts.push(name.to_owned());
                            (model.parts.len() - 1) as u16
                        }
                    };
                }
            }
            "mtllib" => mtls.extend(read_mtl(&dir.join(rest.trim()))),
            "usemtl" => current = Some(material(rest.trim(), &mut model, &mtls)),
            "f" => {
                let m = match current {
                    Some(m) => m,
                    None => {
                        let m = material("default", &mut model, &mtls);
                        current = Some(m);
                        m
                    }
                };
                let resolve = |i: &str, len: usize| -> Option<usize> {
                    let k: i64 = i.parse().ok()?;
                    let k = if k < 0 { len as i64 + k } else { k - 1 };
                    (k >= 0 && (k as usize) < len).then_some(k as usize)
                };
                let mut corner = Vec::new();
                for c in rest.split_whitespace() {
                    let mut parts = c.split('/');
                    let Some(v) = parts.next().and_then(|x| resolve(x, vs.len())) else { continue };
                    let t = parts.next().and_then(|x| resolve(x, vts.len()));
                    let n = parts.next().and_then(|x| resolve(x, vns.len()));
                    let key = (v, t, n, m, part);
                    let id = *verts.entry(key).or_insert_with(|| {
                        model.vertices.push(Vertex { pos: vs[v], normal: n.map(|n| vns[n]).unwrap_or([0.0; 3]), uv: t.map(|t| vts[t]).unwrap_or([0.5, 0.5]), weights: Vec::new() });
                        (model.vertices.len() - 1) as u32
                    });
                    corner.push(id);
                }
                for k in 1..corner.len().saturating_sub(1) {
                    model.triangles.push(([corner[0], corner[k], corner[k + 1]], m));
                    model.tri_part.push(part);
                }
            }
            _ => {}
        }
    }
    if model.triangles.is_empty() {
        return Err(format!("{}: no faces", path.display()));
    }
    if model.materials.iter().any(|m| m.image.w == 8 && m.image.h == 8) && mtls.iter().any(|(_, m)| m.texture.is_some()) {
        notes.push("A texture the .mtl names wasn't found or isn't a PNG: its material is a flat colour.".into());
    }
    if model.parts.len() < 2 {
        model.parts.clear();
        model.tri_part.clear();
    }
    // Z up (Blender's and many exporters' own axes): turned to Y up, its front (-Y) to +Z.
    let (mut lo, mut hi) = ([f64::MAX; 3], [f64::MIN; 3]);
    for v in &model.vertices {
        for k in 0..3 {
            lo[k] = lo[k].min(v.pos[k]);
            hi[k] = hi[k].max(v.pos[k]);
        }
    }
    let ext = [hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]];
    if ext[2] > 1.5 * ext[1] && ext[2] > ext[0] {
        for v in &mut model.vertices {
            v.pos = [v.pos[0], v.pos[2], -v.pos[1]];
            v.normal = [v.normal[0], v.normal[2], -v.normal[1]];
        }
        notes.push("It stood along Z: turned upright (Y up).".into());
    }
    model.notes = notes;
    model.fill_normals();
    Ok(model)
}
