//! Import a character (docs/modernization.md: Importing a character): any rigged model (a
//! glTF from Blender, Mixamo or elsewhere; an Ocarina of Time player model, .zobj) made into a
//! body of the game. The source's bones are mapped to the bodies' shared bone names, its mesh
//! fitted onto the body's skeleton (each bone turned onto its counterpart and stretched to its
//! length), and the result written into the body's Blender export (`imoq --blender`), whose
//! import (port/assets/gltf.cpp) makes the CCS model, materials and textures.

pub mod fit;
pub mod gltf;
pub mod math;
pub mod newbody;
pub mod preview;
pub mod zobj;

use math::{M4, V3};

/// A bone of a source model: its name, parent, and its world matrix in the pose the mesh is in.
#[derive(Clone, Debug)]
pub struct Bone {
    pub name: String,
    pub parent: Option<usize>,
    pub world: M4,
}

#[derive(Clone, Debug)]
pub struct Image {
    pub w: usize,
    pub h: usize,
    pub rgba: Vec<u8>,
}

#[derive(Clone, Debug)]
pub struct Material {
    pub name: String,
    pub image: Image,
    /// FACE_EYES_<n> / FACE_MOUTH_<n> materials draw one cell of n side by side (port/game/face.cpp).
    pub face: Option<(&'static str, usize)>,
}

#[derive(Clone, Debug, Default)]
pub struct Vertex {
    pub pos: V3,
    pub normal: V3,
    pub uv: [f64; 2],
    /// Source bones and weights (summing to 1).
    pub weights: Vec<(usize, f64)>,
}

#[derive(Clone, Debug, Default)]
pub struct Model {
    pub bones: Vec<Bone>,
    pub vertices: Vec<Vertex>,
    /// Triangles: three vertex indices and a material index.
    pub triangles: Vec<([u32; 3], usize)>,
    pub materials: Vec<Material>,
    /// What kind of source it came from, for the bone map's guesses ("zobj" or "gltf").
    pub kind: &'static str,
    pub notes: Vec<String>,
}

impl Model {
    /// Normals where the source had none: each vertex the mean of its triangles'.
    pub fn fill_normals(&mut self) {
        let mut acc = vec![[0.0; 3]; self.vertices.len()];
        for (t, _) in &self.triangles {
            let p: Vec<V3> = t.iter().map(|&i| self.vertices[i as usize].pos).collect();
            let n = math::cross(math::sub(p[1], p[0]), math::sub(p[2], p[0]));
            for &i in t {
                acc[i as usize] = math::add(acc[i as usize], n);
            }
        }
        for (v, a) in self.vertices.iter_mut().zip(acc) {
            if math::len(v.normal) < 1e-6 {
                v.normal = math::norm(a);
            }
        }
    }

    /// The vertical extent of the mesh along `up`.
    pub fn height(&self, up: V3) -> f64 {
        let (mut lo, mut hi) = (f64::MAX, f64::MIN);
        for v in &self.vertices {
            let d = math::dot(v.pos, up);
            lo = lo.min(d);
            hi = hi.max(d);
        }
        if hi > lo {
            hi - lo
        } else {
            0.0
        }
    }
}

/// Reads a source model by its extension: .zobj, .gltf or .glb.
pub fn read_source(path: &std::path::Path) -> Result<Model, String> {
    let ext = path.extension().and_then(|e| e.to_str()).unwrap_or("").to_ascii_lowercase();
    match ext.as_str() {
        "zobj" | "bin" => {
            let data = std::fs::read(path).map_err(|e| format!("{}: {e}", path.display()))?;
            zobj::read(&data)
        }
        "gltf" | "glb" => gltf::read_source(path),
        _ => Err(format!("{}: not a .zobj, .gltf or .glb file", path.display())),
    }
}

/// A material name of the face kind (port/game/face.cpp): FACE_EYES_<n> or FACE_MOUTH_<n>.
pub fn face_material(name: &str) -> Option<(&'static str, usize)> {
    let (kind, rest) = if let Some(r) = name.strip_prefix("FACE_EYES_") {
        ("EYES", r)
    }
    else if let Some(r) = name.strip_prefix("FACE_MOUTH_") {
        ("MOUTH", r)
    }
    else {
        return None;
    };
    let n: usize = rest.chars().take_while(|c| c.is_ascii_digit()).collect::<String>().parse().ok()?;
    (2..=16).contains(&n).then_some((kind, n))
}

/// The whole import, as the Studio's window and `imoq_studio --import-character` run it: the
/// source read, fitted to the body in the export at `target` with the bone map `map` (None: the
/// guess), and written into that export. Returns the notes worth showing.
pub fn import(source: &std::path::Path, target: &std::path::Path, map: Option<Vec<Option<usize>>>, turns: &std::collections::HashMap<usize, f64>) -> Result<Vec<String>, String> {
    let model = read_source(source)?;
    let mut t = gltf::read_target(target)?;
    let map = map.unwrap_or_else(|| fit::guess(&model, &t));
    let f = fit::fit(&model, &t, &map, turns)?;
    gltf::write_target(&mut t, &f.model, "imp_")?;
    let mut notes = model.notes.clone();
    notes.extend(f.notes);
    Ok(notes)
}

/// The body's skeleton for a preview: each joint and its parent's position.
pub fn target_bones(t: &gltf::Target) -> Vec<(V3, Option<V3>)> {
    (0..t.names.len()).map(|j| (t.pos(j), t.parents[j].map(|p| t.pos(p)))).collect()
}

/// The preview's view of the body: its up, and its right (left thigh to right thigh).
pub fn target_view(t: &gltf::Target) -> preview::View {
    let right = match (t.part("l thigh"), t.part("r thigh")) {
        (Some(l), Some(r)) => math::sub(t.pos(r), t.pos(l)),
        _ => [1.0, 0.0, 0.0],
    };
    preview::View { up: t.up, right }
}

/// `imoq_studio --import-character <source> <body export .gltf> [--preview <png>]
/// [--map <source bone>=<joint> ...] [--turn <joint>=<degrees> ...] [--dry] [--new-body <name>
/// [--base <cast member>] [--class <class>]]`: the import without
/// the window, printing the bone map and the notes. --preview writes the fitted model from the
/// front and the side over the body's skeleton; --dry writes nothing into the export.
pub fn cli(args: &[String]) -> Result<(), String> {
    let mut pos = Vec::new();
    let (mut preview_path, mut dry) = (None, false);
    let mut pose_arg: Option<String> = None;
    let (mut new_body, mut new_base, mut new_class): (Option<String>, Option<String>, Option<String>) = (None, None, None);
    let (mut maps, mut turn_args) = (Vec::new(), Vec::new());
    let mut it = args.iter();
    while let Some(a) = it.next() {
        match a.as_str() {
            "--preview" => preview_path = it.next().map(std::path::PathBuf::from),
            "--map" => maps.extend(it.next().cloned()),
            "--turn" => turn_args.extend(it.next().cloned()),
            "--dry" => dry = true,
            "--pose" => pose_arg = it.next().cloned(),
            "--new-body" => new_body = it.next().cloned(),
            "--base" => new_base = it.next().cloned(),
            "--class" => new_class = it.next().cloned(),
            _ => pos.push(std::path::PathBuf::from(a)),
        }
    }
    let [source, target] = pos.as_slice() else {
        return Err("usage: --import-character <source .zobj/.gltf/.glb> <body export .gltf> [--preview <png>] [--map <bone>=<joint>] [--turn <joint>=<degrees>] [--dry] [--new-body <name> [--base <cast member>] [--class <class>]]".into());
    };
    let model = read_source(source)?;
    println!("{}: {} bones, {} vertices, {} triangles, {} materials", source.display(), model.bones.len(), model.vertices.len(), model.triangles.len(), model.materials.len());
    let t = gltf::read_target(target)?;
    let mut map = fit::guess(&model, &t);
    for m in &maps {
        let (b, j) = m.split_once('=').ok_or(format!("--map {m}: not bone=joint"))?;
        let bi = model.bones.iter().position(|x| x.name == b).ok_or(format!("--map: no source bone {b}"))?;
        map[bi] = if j.is_empty() { None } else { Some(t.part(j).or_else(|| t.joint(j)).ok_or(format!("--map: no joint {j}"))?) };
    }
    let mut turns = std::collections::HashMap::new();
    for a in &turn_args {
        let (j, d) = a.split_once('=').ok_or(format!("--turn {a}: not joint=degrees"))?;
        let ji = t.part(j).or_else(|| t.joint(j)).ok_or(format!("--turn: no joint {j}"))?;
        turns.insert(ji, d.parse::<f64>().map_err(|e| format!("--turn {a}: {e}"))?);
    }
    if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
        let ang = |a: V3, b: V3| math::dot(math::norm(a), math::norm(b)).clamp(-1.0, 1.0).acos().to_degrees();
        for sd in ["l", "r"] {
            let (c, f, toe) = (t.part(&format!("{sd} calf")).unwrap(), t.part(&format!("{sd} foot")).unwrap(), t.part(&format!("{sd} toe0")).unwrap());
            let bo = |j: usize| math::origin(&t.bind[j]);
            let mid = t.mesh_middle(f, "toe").unwrap();
            println!("ankle {sd}: rest {:.0} (mesh {:.0}), bind {:.0}", ang(math::sub(t.pos(c), t.pos(f)), math::sub(t.pos(toe), t.pos(f))), ang(math::sub(t.pos(c), t.pos(f)), math::sub(mid, t.pos(f))), ang(math::sub(bo(c), bo(f)), math::sub(bo(toe), bo(f))));
        }
        for (j, n) in t.names.iter().enumerate() {
            let o = t.pos(j);
            println!("body {:<24} {:.3} {:.3} {:.3}", n, o[0], o[1], o[2]);
        }
    }
    for (i, b) in model.bones.iter().enumerate() {
        if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
            let o = math::origin(&b.world);
            println!("      at {:.1} {:.1} {:.1}", o[0], o[1], o[2]);
        }
        println!("  {:>3} {:<28} -> {}", i, b.name, map[i].map(|j| fit::canonical(&t.names[j])).unwrap_or_else(|| "(its parent's)".into()));
    }
    let f = fit::fit(&model, &t, &map, &turns)?;
    println!("fitted in the pose: {}", t.rest_name.as_deref().unwrap_or("the bind pose (no idle animation)"));
    for n in model.notes.iter().chain(&f.notes) {
        println!("note: {n}");
    }
    if let Some(p) = &preview_path {
        // The source as read, from its own front (glTF and Link both face +Z, up +Y)...
        let src_bones: Vec<(V3, Option<V3>)> = model.bones.iter().map(|b| (math::origin(&b.world), b.parent.map(|q| math::origin(&model.bones[q].world)))).collect();
        let pic = preview::render(&model, &preview::View { up: [0.0, 1.0, 0.0], right: [-1.0, 0.0, 0.0] }, 512, &src_bones);
        let sp = p.with_file_name(format!("{}_source.png", p.file_stem().and_then(|s| s.to_str()).unwrap_or("preview")));
        crate::pictures::write_rgba(&sp, pic.w, pic.h, &pic.rgba)?;
        // ...the body's own mesh in the rest pose (its bones are its skin's joints, in order)...
        if let Ok(mut body) = gltf::read_source(target) {
            if body.bones.len() == t.names.len() {
                let skin: Vec<M4> = (0..t.names.len()).map(|j| math::invert(&t.to_bind(j))).collect();
                for v in &mut body.vertices {
                    let mut p = [0.0; 3];
                    for &(b, w) in &v.weights {
                        p = math::add(p, math::scale(math::point(&skin[b], v.pos), w));
                    }
                    v.pos = p;
                }
                let pic = preview::render(&body, &target_view(&t), 512, &target_bones(&t));
                let bp = p.with_file_name(format!("{}_body.png", p.file_stem().and_then(|s| s.to_str()).unwrap_or("preview")));
                crate::pictures::write_rgba(&bp, pic.w, pic.h, &pic.rgba)?;
            }
        }
        // ...and the fit.
        let pic = preview::render(&f.posed, &target_view(&t), 512, &target_bones(&t));
        crate::pictures::write_rgba(&p, pic.w, pic.h, &pic.rgba)?;
        println!("preview: {}", p.display());
    }
    // --pose <animation>:<seconds>: the fit and the body's own mesh in a frame of an animation,
    // as the game will draw them (<preview>_pose.png).
    if let (Some(pa), Some(p)) = (&pose_arg, &preview_path) {
        let (name, tm) = pa.rsplit_once(':').unwrap_or((pa.as_str(), "0"));
        let skin = t.skinning_at(name, tm.parse().unwrap_or(0.0))?;
        let posed = |m: &Model| -> Model {
            let mut m = m.clone();
            for v in &mut m.vertices {
                let (mut q, mut n) = ([0.0; 3], [0.0; 3]);
                for &(b, w) in &v.weights {
                    q = math::add(q, math::scale(math::point(&skin[b], v.pos), w));
                    n = math::add(n, math::scale(math::dir(&skin[b], v.normal), w));
                }
                v.pos = q;
                v.normal = math::norm(n);
            }
            m
        };
        let bones: Vec<(V3, Option<V3>)> = (0..t.names.len()).map(|j| (math::origin(&math::mul(&skin[j], &t.bind[j])), t.parents[j].map(|q| math::origin(&math::mul(&skin[q], &t.bind[q]))))).collect();
        let a = preview::render(&posed(&f.model), &target_view(&t), 512, &bones);
        let mut both = preview::Picture { w: 1024, h: 1024, rgba: vec![0; 1024 * 1024 * 4] };
        both.rgba[..a.rgba.len()].copy_from_slice(&a.rgba);
        if let Ok(body) = gltf::read_source(target) {
            if body.bones.len() == t.names.len() {
                let b = preview::render(&posed(&body), &target_view(&t), 512, &bones);
                both.rgba[a.rgba.len()..].copy_from_slice(&b.rgba);
            }
        }
        let pp = p.with_file_name(format!("{}_pose.png", p.file_stem().and_then(|s| s.to_str()).unwrap_or("preview")));
        crate::pictures::write_rgba(&pp, both.w, both.h, &both.rgba)?;
    }
    if !dry {
        // As a new body: the body's folder copied under a new name, listed in bodies.json.
        let mut t = match &new_body {
            Some(name) => {
                let ccs = target.ancestors().nth(2).ok_or("the export isn't in a body's folder")?;
                let mod_root = newbody::mod_root_of(target).ok_or("the export isn't in a mod")?;
                let pick = |v: &Option<String>, names: &[&str]| -> Result<Option<usize>, String> {
                    match v {
                        None => Ok(None),
                        Some(x) => x.parse::<usize>().ok().filter(|&i| i < names.len()).or_else(|| names.iter().position(|n| n.eq_ignore_ascii_case(x))).map(Some).ok_or(format!("{x}: not one of {}", names.join(", "))),
                    }
                };
                let base = pick(&new_base, &newbody::CAST)?.or_else(|| newbody::cast_of(ccs)).unwrap_or(0);
                let class = pick(&new_class, &newbody::CLASSES)?;
                let spc = ccs.parent().unwrap().to_path_buf();
                let file = newbody::file_for(name, &mod_root, &|f| spc.join(format!("{}.CCS", f.to_ascii_uppercase())).exists());
                let path = newbody::make(ccs, &mod_root, &file, name, base, class)?;
                println!("new body {name}: {file}, standing in for {}", newbody::CAST[base]);
                gltf::read_target(&path)?
            }
            None => t,
        };
        for p in gltf::write_target(&mut t, &f.model, "imp_")? {
            println!("wrote {}", p.display());
        }
    }
    Ok(())
}
