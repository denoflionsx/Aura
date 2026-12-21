//! Import a character (docs/modernization.md: Importing a character): any rigged model (a
//! glTF from Blender, Mixamo or elsewhere; an Ocarina of Time player model, .zobj) made into a
//! body of the game. The source's bones are mapped to the bodies' shared bone names, its mesh
//! fitted onto the body's skeleton (each bone turned onto its counterpart and stretched to its
//! length), and the result written into the body's Blender export (`imoq --blender`), whose
//! import (port/assets/gltf.cpp) makes the CCS model, materials and textures.

pub mod fit;
pub mod gltf;
pub mod kit;
pub mod autorig;
pub mod math;
pub mod newbody;
pub mod obj;
pub mod preview;
pub mod simplify;
pub mod volrig;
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
    /// The source's named pieces (an .obj's objects or groups), and each triangle's piece
    /// (empty: one piece).
    pub parts: Vec<String>,
    pub tri_part: Vec<u16>,
    pub notes: Vec<String>,
    /// Its bones were made from its shape (autorig, volrig): it stands upright along +Y facing
    /// +Z with its soles on the ground, so the fit knows its up and its ground for certain.
    pub standing: bool,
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
/// A source's triangles brought down to this many by default (0: kept as they are).
pub const DEFAULT_TRIANGLES: usize = 8000;

/// No two materials by one name: each one's image is a file of that name in the export, and the
/// source's names lose their spaces and the like ("my head" and "my_head"), or were never given.
/// Case doesn't tell them apart, as files on Windows. The first keeps its name, a later one gets
/// a number (a face material's after its cells: `FACE_EYES_4_2` still has four).
fn name_apart(materials: &mut [Material]) {
    let mut taken = std::collections::HashSet::new();
    for m in materials {
        let plain = m.name.clone();
        let mut n = 2;
        while !taken.insert(m.name.to_ascii_lowercase()) {
            m.name = format!("{plain}_{n}");
            n += 1;
        }
    }
}

/// A source model read, brought down to about `max_triangles` (simplify.rs), and given a
/// skeleton if it has none (an .obj: autorig.rs).
pub fn read_source(path: &std::path::Path, max_triangles: usize) -> Result<Model, String> {
    let ext = path.extension().and_then(|e| e.to_str()).unwrap_or("").to_ascii_lowercase();
    let mut m = match ext.as_str() {
        "zobj" | "bin" => {
            let data = std::fs::read(path).map_err(|e| format!("{}: {e}", path.display()))?;
            zobj::read(&data)?
        }
        "gltf" | "glb" => gltf::read_source(path)?,
        "obj" => obj::read(path)?,
        _ => return Err(format!("{}: not a .zobj, .gltf, .glb or .obj file", path.display())),
    };
    name_apart(&mut m.materials);
    if let Some(n) = simplify::simplify(&mut m, max_triangles) {
        m.notes.push(n);
    }
    if ext == "obj" {
        // A skeleton from its volume; from its outline (the first rig) where that can't be
        // read (IMOQ_AUTORIG=outline: the first rig, to compare).
        let outline = std::env::var("IMOQ_AUTORIG").is_ok_and(|v| v == "outline");
        let notes = match if outline { Err("asked for".to_string()) } else { volrig::rig(&mut m) } {
            Ok(n) => n,
            Err(why) => {
                let mut n = autorig::rig(&mut m)?;
                if !outline {
                    n.push(format!("(Its bones were placed from its outline alone: {why}.)"));
                }
                n
            }
        };
        m.notes.extend(notes);
        m.standing = true;
    }
    Ok(m)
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
pub fn import(source: &std::path::Path, target: &std::path::Path, map: Option<Vec<Option<usize>>>, turns: &std::collections::HashMap<usize, f64>, tilts: &std::collections::HashMap<usize, f64>, own: bool) -> Result<Vec<String>, String> {
    let model = read_source(source, DEFAULT_TRIANGLES)?;
    let mut t = gltf::read_target(target)?;
    let map = map.unwrap_or_else(|| fit::guess(&model, &t));
    proportion(&model, &mut t, &map, own)?;
    let f = fit::fit(&model, &t, &map, turns, tilts)?;
    gltf::write_target(&mut t, &f.model, "imp_")?;
    let mut notes = model.notes.clone();
    notes.extend(f.notes);
    Ok(notes)
}

/// The body's limbs given the model's lengths (`own`), else back to its own: see
/// fit::proportions. The scales follow the bone map, so this comes before each fit.
pub fn proportion(model: &Model, t: &mut gltf::Target, map: &[Option<usize>], own: bool) -> Result<(), String> {
    t.rescale(Default::default())?;
    if own {
        let s = fit::proportions(model, t, map);
        t.rescale(s)?;
    }
    Ok(())
}

/// The body's skeleton for a preview: each joint and its parent's position.
pub fn target_bones(t: &gltf::Target) -> Vec<(V3, Option<V3>)> {
    (0..t.names.len()).map(|j| (t.pos(j), t.parents[j].map(|p| t.pos(p)))).collect()
}

/// A model in the body's bind pose moved by each joint's skinning matrix (`Target::skinning_at`:
/// a frame of a motion), as the game will draw it there.
pub fn pose(m: &Model, skin: &[M4]) -> Model {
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
}

/// The body's skeleton moved the same way, for a preview.
pub fn posed_bones(t: &gltf::Target, skin: &[M4]) -> Vec<(V3, Option<V3>)> {
    (0..t.names.len()).map(|j| (math::origin(&math::mul(&skin[j], &t.bind[j])), t.parents[j].map(|q| math::origin(&math::mul(&skin[q], &t.bind[q]))))).collect()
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
/// [--map <source bone>=<joint> ...] [--turn <joint>=<degrees> ...] [--tilt <joint>=<degrees> ...] [--dry] [--new-body <name>
/// [--base <cast member>] [--class <class>]] [--kit <kit> [--motion <motion>=<clip>[:own-arms |
/// :arms=<motion>[@<seconds>]] ...]] [--pose <motion>:<seconds>]`: the import without
/// the window, printing the bone map and the notes. --preview writes the fitted model from the
/// front and the side over the body's skeleton (--pose: posed as that moment of a motion);
/// --dry writes nothing into the export;
/// --body-proportions stretches the model's limbs to the body's instead of giving the body the
/// model's limb lengths; --triangles brings a heavier source down to about that many (8000 by
/// default, 0 keeps them all). --kit plays a motion kit's clips over the body's own motions
/// (kit.rs): a kit's folder or its kit.json, or `Universal`, the one built in. --motion gives
/// one of the body's motions (by the end of its name: nut2, wal0, run0) a clip of the kit's in
/// place of its table's line: `:own-arms` leaves the arms to the body's motion, `:arms=` holds
/// them as another of its motions has them at that moment, for a stand that carries a weapon
/// the way the game's own does. A clips file (.glb) as the kit has no table: only the
/// --motion lines are played, to try clips out.
pub fn cli(args: &[String]) -> Result<(), String> {
    let mut pos = Vec::new();
    let (mut preview_path, mut dry, mut own) = (None, false, true);
    let mut max_tris = DEFAULT_TRIANGLES;
    let mut pose_arg: Option<String> = None;
    let (mut new_body, mut new_base, mut new_class): (Option<String>, Option<String>, Option<String>) = (None, None, None);
    let (mut maps, mut turn_args, mut tilt_args) = (Vec::new(), Vec::new(), Vec::new());
    let (mut kit_arg, mut motion_args): (Option<String>, Vec<String>) = (None, Vec::new());
    let mut it = args.iter();
    while let Some(a) = it.next() {
        match a.as_str() {
            "--preview" => preview_path = it.next().map(std::path::PathBuf::from),
            "--map" => maps.extend(it.next().cloned()),
            "--turn" => turn_args.extend(it.next().cloned()),
            "--tilt" => tilt_args.extend(it.next().cloned()),
            "--dry" => dry = true,
            "--body-proportions" => own = false,
            "--triangles" => max_tris = it.next().and_then(|v| v.parse().ok()).unwrap_or(DEFAULT_TRIANGLES),
            "--pose" => pose_arg = it.next().cloned(),
            "--new-body" => new_body = it.next().cloned(),
            "--base" => new_base = it.next().cloned(),
            "--class" => new_class = it.next().cloned(),
            "--kit" => kit_arg = it.next().cloned(),
            "--motion" => motion_args.extend(it.next().cloned()),
            _ => pos.push(std::path::PathBuf::from(a)),
        }
    }
    if new_body.is_some() && !cfg!(feature = "new-bodies") {
        return Err("--new-body: this game doesn't read new bodies (bodies.json is the online game's); the Studio of the online builds adds them.".into());
    }
    let [source, target] = pos.as_slice() else {
        return Err("usage: --import-character <source .zobj/.gltf/.glb> <body export .gltf> [--preview <png>] [--map <bone>=<joint>] [--turn <joint>=<degrees>] [--tilt <joint>=<degrees>] [--dry] [--body-proportions] [--triangles <n>] [--new-body <name> [--base <cast member>] [--class <class>]] [--kit <a motion kit's folder, or Universal> [--motion <motion>=<clip>[:own-arms|:arms=<motion>[@<seconds>]]]] [--pose <motion>:<seconds>]".into());
    };
    let model = read_source(source, max_tris)?;
    println!("{}: {} bones, {} vertices, {} triangles, {} materials", source.display(), model.bones.len(), model.vertices.len(), model.triangles.len(), model.materials.len());
    let mut t = gltf::read_target(target)?;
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
    let mut tilts = std::collections::HashMap::new();
    for a in &tilt_args {
        let (j, d) = a.split_once('=').ok_or(format!("--tilt {a}: not joint=degrees"))?;
        let ji = t.part(j).or_else(|| t.joint(j)).ok_or(format!("--tilt: no joint {j}"))?;
        tilts.insert(ji, d.parse::<f64>().map_err(|e| format!("--tilt {a}: {e}"))?);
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
    if let Some(p) = &preview_path {
        // The source as read, from its own front (glTF and Link both face +Z, up +Y)...
        let src_bones: Vec<(V3, Option<V3>)> = model.bones.iter().map(|b| (math::origin(&b.world), b.parent.map(|q| math::origin(&model.bones[q].world)))).collect();
        let mut shown = model.clone();
        // IMOQ_PREVIEW_PART=<n>: only that piece of the source.
        if let Some(k) = std::env::var("IMOQ_PREVIEW_PART").ok().and_then(|v| v.parse::<u16>().ok()) {
            if shown.tri_part.len() == shown.triangles.len() {
                let keep: Vec<bool> = shown.tri_part.iter().map(|&p| p == k).collect();
                let mut i = 0;
                shown.triangles.retain(|_| {
                    i += 1;
                    keep[i - 1]
                });
            }
        }
        preview_box(&model, &mut shown);
        let pic = preview::render(&shown, &preview::View { up: [0.0, 1.0, 0.0], right: [-1.0, 0.0, 0.0] }, 512, &src_bones);
        let sp = p.with_file_name(format!("{}_source.png", p.file_stem().and_then(|s| s.to_str()).unwrap_or("preview")));
        crate::pictures::write_rgba(&sp, pic.w, pic.h, &pic.rgba)?;
    }
    proportion(&model, &mut t, &map, own)?;
    if own {
        for (&n, &k) in &t.doc.tscale {
            if (k - 1.0).abs() > 0.01 {
                println!("length {:<24} x{k:.2}", t.doc.node_name(n));
            }
        }
    }
    let f = fit::fit(&model, &t, &map, &turns, &tilts)?;
    println!("fitted in the pose: {}", t.rest_name.as_deref().unwrap_or("the bind pose (no idle animation)"));
    // --kit: a kit's clips played over the body's motions, each --motion a line of its table.
    let kit_spec = match &kit_arg {
        Some(k) => {
            let mut spec = kit::Spec::find(k)?;
            for m in &motion_args {
                spec.set(kit::Slot::parse(m).map_err(|e| format!("--motion {e}"))?);
            }
            Some(spec)
        }
        None if !motion_args.is_empty() => return Err("--motion needs the kit its clip is in (--kit).".into()),
        None => None,
    };
    let head_tilt = t.part("head").and_then(|h| tilts.get(&h)).copied().unwrap_or(0.0);
    let mut played = Vec::new();
    if let Some(spec) = &kit_spec {
        let did = kit::apply(&mut t, spec, head_tilt)?;
        println!("kit {}: {} motions", spec.name, did.played.len());
        for m in &did.played {
            println!("motion {}", m.note);
        }
        for n in &did.notes {
            println!("note: {n}");
        }
        played = did.played;
    }
    for n in model.notes.iter().chain(&f.notes) {
        println!("note: {n}");
    }
    if let Some(p) = &preview_path {
        // ...the body's own mesh in the rest pose (its bones are its skin's joints, in order)...
        if let Ok(mut body) = gltf::read_source(target) {
            if body.bones.len() == t.names.len() {
                let skin: Vec<M4> = (0..t.names.len()).map(|j| math::mul(&t.rest[j], &math::invert(&t.bind0[j]))).collect();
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
        let posed = |m: &Model| pose(m, &skin);
        let bones = posed_bones(&t, &skin);
        let mut fitted = posed(&f.model);
        // IMOQ_PREVIEW_ABOVE=<fraction>: only the model above that fraction of its height (a
        // close-up of the head).
        if let Some(fr) = std::env::var("IMOQ_PREVIEW_ABOVE").ok().and_then(|v| v.parse::<f64>().ok()) {
            if fitted.vertices.len() == model.vertices.len() {
                let (lo, hi) = model.vertices.iter().fold((f64::MAX, f64::MIN), |(a, b), v| (a.min(v.pos[1]), b.max(v.pos[1])));
                let keep: Vec<bool> = model.vertices.iter().map(|v| v.pos[1] >= lo + fr * (hi - lo)).collect();
                fitted.triangles.retain(|(tr, _)| tr.iter().all(|&i| keep[i as usize]));
                let mut used = vec![false; keep.len()];
                fitted.triangles.iter().for_each(|(tr, _)| tr.iter().for_each(|&i| used[i as usize] = true));
                let centre = fitted.vertices.iter().zip(&used).filter(|(_, u)| **u).map(|(v, _)| v.pos).fold(([0.0; 3], 0.0), |(s, n): (V3, f64), p| (math::add(s, p), n + 1.0));
                let c = math::scale(centre.0, 1.0 / centre.1.max(1.0));
                for (v, u) in fitted.vertices.iter_mut().zip(&used) {
                    if !u {
                        v.pos = c;
                    }
                }
            }
        }
        preview_box(&model, &mut fitted);
        preview_weapons(&t, &skin, &mut fitted);
        let a = preview::render(&fitted, &target_view(&t), 512, &bones);
        let mut both = preview::Picture { w: 1024, h: 1024, rgba: vec![0; 1024 * 1024 * 4] };
        both.rgba[..a.rgba.len()].copy_from_slice(&a.rgba);
        if let Ok(body) = gltf::read_source(target) {
            if body.bones.len() == t.names.len() {
                // (the body's mesh is in its original bind pose)
                let mut body = body;
                for v in &mut body.vertices {
                    let mut q = [0.0; 3];
                    for &(b, w) in &v.weights {
                        q = math::add(q, math::scale(math::point(&math::mul(&t.bind[b], &math::invert(&t.bind0[b])), v.pos), w));
                    }
                    v.pos = q;
                }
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
                if let Some(why) = newbody::silent_skills(base, class) {
                    println!("{why}");
                }
                let mut nt = gltf::read_target(&path)?;
                proportion(&model, &mut nt, &map, own)?;
                if let Some(spec) = &kit_spec {
                    played = kit::apply(&mut nt, spec, head_tilt)?.played;
                }
                nt
            }
            None => t,
        };
        for p in gltf::write_target(&mut t, &f.model, "imp_")? {
            println!("wrote {}", p.display());
        }
        // The motions' files: their new lengths and footsteps (the export carries only keys).
        if let Some(folder) = t.path.ancestors().nth(2) {
            for p in kit::write_motion_files(folder, &played)? {
                println!("wrote {}", p.display());
            }
        }
    }
    Ok(())
}

/// IMOQ_PREVIEW_WEAPON=<a weapon's unpacked .CCS folder>: its models drawn in a posed preview
/// where the game draws them (a weapon is its hand joint's own model: a pair's `...r` and `...l`
/// in each hand, a single one in the right), flat yellow, to see how a pose carries it.
fn preview_weapons(t: &gltf::Target, skin: &[M4], shown: &mut Model) {
    let Some(dir) = std::env::var_os("IMOQ_PREVIEW_WEAPON").map(std::path::PathBuf::from) else { return };
    let Ok(rd) = std::fs::read_dir(dir.join("models")) else { return };
    let stem = |p: &std::path::Path| p.file_stem().and_then(|s| s.to_str()).unwrap_or("").to_ascii_lowercase();
    let mut files: Vec<std::path::PathBuf> = rd.filter_map(|e| e.ok().map(|e| e.path())).filter(|p| p.extension().is_some_and(|e| e == "json") && !stem(p).contains("shadow")).collect();
    files.sort();
    let pair = files.iter().any(|p| stem(p).ends_with('l')) && files.iter().any(|p| stem(p).ends_with('r'));
    let material = shown.materials.len();
    shown.materials.push(Material { name: "weapon".into(), image: Image { w: 1, h: 1, rgba: vec![255, 214, 40, 255] }, face: None });
    for p in &files {
        let hand = match (pair, stem(p).chars().last()) {
            (true, Some('l')) => "l hand",
            (true, Some('r')) | (false, _) => "r hand",
            _ => continue,
        };
        let Some(j) = t.part(hand) else { continue };
        let world = math::mul(&skin[j], &t.bind[j]);
        let Some(v) = std::fs::read_to_string(p).ok().and_then(|text| crate::json::parse(&text).ok()) else { continue };
        let unit = v.get("scale").and_then(gltf::num).unwrap_or(4096.0) / 4096.0 * 0.01;
        for part in gltf::arr(&v, "parts") {
            // Each vertex: place, normal, a flag (set: no triangle ends here), colour, uv.
            let rows: Vec<Vec<f64>> = gltf::arr(part, "vertices").iter().map(|x| x.as_arr().map(|a| a.iter().filter_map(gltf::num).collect()).unwrap_or_default()).collect();
            if rows.iter().any(|r| r.len() < 7) {
                continue;
            }
            let base = shown.vertices.len() as u32;
            for r in &rows {
                // (the game's x, y, z are the export's x, z, -y)
                let pos = math::point(&world, [r[0] * unit, r[2] * unit, -r[1] * unit]);
                shown.vertices.push(Vertex { pos, normal: math::norm(math::dir(&world, [r[3], r[5], -r[4]])), ..Default::default() });
            }
            for i in 2..rows.len() {
                if rows[i][6] == 0.0 {
                    shown.triangles.push(([base + i as u32 - 2, base + i as u32 - 1, base + i as u32], material));
                    if !shown.tri_part.is_empty() {
                        shown.tri_part.push(0);
                    }
                }
            }
        }
    }
}

/// IMOQ_PREVIEW_BOX=<x0,x1,y0,y1>: a preview of only the part of the model in that box (as
/// fractions of the source's width and height, x from its right as seen from the front), its
/// other vertices drawn onto the box's middle so the picture frames the box.
fn preview_box(src: &Model, shown: &mut Model) {
    let Some(b) = std::env::var("IMOQ_PREVIEW_BOX").ok().map(|v| v.split(',').filter_map(|x| x.trim().parse::<f64>().ok()).collect::<Vec<_>>()) else { return };
    if b.len() != 4 || shown.vertices.len() != src.vertices.len() {
        return;
    }
    let (mut lo, mut hi) = ([f64::MAX; 3], [f64::MIN; 3]);
    for v in &src.vertices {
        for k in 0..3 {
            lo[k] = lo[k].min(v.pos[k]);
            hi[k] = hi[k].max(v.pos[k]);
        }
    }
    let keep: Vec<bool> = src
        .vertices
        .iter()
        .map(|v| {
            let x = (v.pos[0] - lo[0]) / (hi[0] - lo[0]).max(1e-9);
            let y = (v.pos[1] - lo[1]) / (hi[1] - lo[1]).max(1e-9);
            x >= b[0] && x <= b[1] && y >= b[2] && y <= b[3]
        })
        .collect();
    // (and with IMOQ_PREVIEW_PART, of that piece only)
    let part = std::env::var("IMOQ_PREVIEW_PART").ok().and_then(|v| v.parse::<u16>().ok());
    let mut ti = 0;
    shown.triangles.retain(|(tr, _)| {
        ti += 1;
        tr.iter().all(|&i| keep[i as usize]) && part.map_or(true, |k| src.tri_part.get(ti - 1).map_or(true, |&p| p == k))
    });
    let mut used = vec![false; keep.len()];
    shown.triangles.iter().for_each(|(tr, _)| tr.iter().for_each(|&i| used[i as usize] = true));
    let (sum, n) = shown.vertices.iter().zip(&used).filter(|(_, u)| **u).fold(([0.0; 3], 0.0), |(s, n): (V3, f64), (v, _)| (math::add(s, v.pos), n + 1.0));
    let c = math::scale(sum, 1.0 / n.max(1.0));
    for (v, u) in shown.vertices.iter_mut().zip(&used) {
        if !u {
            v.pos = c;
        }
    }
}

#[cfg(test)]
mod name_tests {
    use super::*;

    #[test]
    fn materials_get_names_of_their_own() {
        let named = |n: &str| Material { name: n.into(), image: gltf::solid([1.0; 4]), face: face_material(n) };
        let mut m: Vec<Material> = ["src_my_head", "src_my_head", "src_My_Head", "src_my_head_2", "FACE_EYES_4", "FACE_EYES_4"].map(named).into();
        name_apart(&mut m);
        let names: Vec<&str> = m.iter().map(|x| x.name.as_str()).collect();
        assert_eq!(names, ["src_my_head", "src_my_head_2", "src_My_Head_3", "src_my_head_2_2", "FACE_EYES_4", "FACE_EYES_4_2"]);
        assert_eq!(face_material(names[5]), Some(("EYES", 4)));
    }
}
