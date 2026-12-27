//! The bone map and the fit: each source bone named for one of the body's (or for none, going
//! with its parent), then the whole model turned, scaled and moved onto the body (up from the
//! hips to the head, sideways from the left limbs to the right, its height the body's), and
//! each mapped bone's part turned onto its counterpart's direction, stretched to its length
//! and moved to its joint. Vertices follow their bones by their weights.

use super::gltf::Target;
use super::math::{self, M4, V3};
use super::{Model, Vertex};

/// A target joint name's shared part: "OBJ_t0 l thigh" -> "l thigh".
pub fn canonical(name: &str) -> String {
    let n = name.to_ascii_lowercase();
    match n.strip_prefix("obj_") {
        Some(rest) => rest.split_once(' ').map(|(_, r)| r.to_string()).unwrap_or(rest.to_string()),
        None => n,
    }
}

/// Link's limbs (zobj.rs LIMB_NAMES) as the bodies' parts; the sheath goes with nothing.
const LINK_MAP: [Option<&str>; 21] = [
    Some("pelvis"),
    Some("pelvis"),
    Some("pelvis"),
    Some("r thigh"),
    Some("r calf"),
    Some("r foot"),
    Some("l thigh"),
    Some("l calf"),
    Some("l foot"),
    Some("spine"),
    Some("head"),
    Some("head"),
    Some("neck"),
    Some("l upperarm"),
    Some("l forearm"),
    Some("l hand"),
    Some("r upperarm"),
    Some("r forearm"),
    Some("r hand"),
    None,
    Some("spine1"),
];

/// A guess at a bone's part from its name (Mixamo's, Blender's Rigify-like, 3ds Max's Biped and the
/// usual ones).
pub fn guess_part(name: &str) -> Option<String> {
    let raw = name.to_ascii_lowercase();
    let raw = raw.rsplit(':').next().unwrap_or(&raw).to_string(); // ("mixamorig:LeftArm")
    let words: String = raw.chars().map(|c| if c.is_ascii_alphanumeric() { c } else { ' ' }).collect();
    let toks: Vec<&str> = words.split_whitespace().collect();
    let joined: String = toks.concat();
    // The side's letter may stand anywhere: "L_Thigh", "thigh.L.001", 3ds Max's "Bip001 L Thigh".
    let side = if joined.starts_with("left") || toks.contains(&"l") || joined.contains("left") {
        Some("l")
    }
    else if joined.starts_with("right") || toks.contains(&"r") || joined.contains("right") {
        Some("r")
    }
    else {
        None
    };
    // (a "string", a "spring" or an "earring" is no ring finger)
    let body = joined.replace("left", "").replace("right", "").replace("string", "").replace("spring", "").replace("earring", "");
    let has = |k: &str| body.contains(k);
    let sided = |p: &str| side.map(|s| format!("{s} {p}"));
    if has("thumb") || has("index") || has("middle") || has("ring") || has("pinky") || has("finger") {
        return sided("hand");
    }
    if has("upleg") || has("thigh") || has("upperleg") {
        return sided("thigh");
    }
    if has("toe") {
        return sided("toe0");
    }
    if has("foot") || has("ankle") {
        return sided("foot");
    }
    if has("leg") || has("calf") || has("shin") || has("knee") {
        return sided("calf");
    }
    if has("forearm") || has("lowerarm") || has("elbow") {
        return sided("forearm");
    }
    if has("hand") || has("wrist") || has("palm") {
        return sided("hand");
    }
    if has("shoulder") || has("clavicle") || has("collar") {
        return sided("clavicle");
    }
    if has("arm") {
        return sided("upperarm");
    }
    if has("hips") || has("pelvis") {
        return Some("pelvis".into());
    }
    if has("spine1") || has("spine2") || has("spine3") || has("chest") {
        return Some("spine1".into());
    }
    if has("spine") || has("torso") || has("waist") {
        return Some("spine".into());
    }
    if has("neck") {
        return Some("neck".into());
    }
    if has("head") {
        return Some("head".into());
    }
    None
}

/// The first guess at the bone map: for each source bone, the body's joint it goes with.
pub fn guess(model: &Model, target: &Target) -> Vec<Option<usize>> {
    let by_part = |p: &str| target.names.iter().position(|n| canonical(n) == p);
    let mut map: Vec<Option<usize>> = model
        .bones
        .iter()
        .enumerate()
        .map(|(i, b)| {
            // A bone named as a body's part (a made skeleton's, a Kite export's) is that part.
            let exact = by_part(&canonical(&b.name)).map(|_| canonical(&b.name));
            let part = if model.kind == "zobj" && model.bones.len() == 21 { LINK_MAP[i].map(str::to_owned) } else { exact.or_else(|| guess_part(&b.name)) };
            part.and_then(|p| by_part(&p))
        })
        .collect();
    if model.kind != "zobj" {
        drop_backward(&model.bones, &target.parents, &mut map);
    }
    map
}

/// A helper bone lower down a limb than the part it's named for ("Clavicle_A" on the upper arm, a
/// shoulder's padding) moves with the bone it's on: matched, it would pull that skin back up.
fn drop_backward(bones: &[super::Bone], parents: &[Option<usize>], map: &mut [Option<usize>]) {
    let above = |a: usize, mut j: usize| {
        for _ in 0..256 {
            match parents[j] {
                Some(p) if p == a => return true,
                Some(p) => j = p,
                None => return false,
            }
        }
        false
    };
    let named = map.to_vec();
    for b in 0..bones.len() {
        let Some(t) = named[b] else { continue };
        let mut up = bones[b].parent;
        for _ in 0..256 {
            let Some(p) = up else { break };
            if let Some(over) = named[p] {
                if above(t, over) {
                    map[b] = None;
                }
                break;
            }
            up = bones[p].parent;
        }
    }
}

pub struct Fit {
    /// The fitted vertices (weights on the body's joints) and the source's triangles and
    /// materials, in the body's bind pose (as the export holds its mesh).
    pub model: Model,
    /// The same in the rest pose the fit was made in, for the previews.
    pub posed: Model,
    pub notes: Vec<String>,
}

fn depth(model: &Model, mut b: usize) -> usize {
    let mut d = 0;
    while let Some(p) = model.bones[b].parent {
        d += 1;
        b = p;
        if d > 256 {
            break;
        }
    }
    d
}

fn is_ancestor(model: &Model, a: usize, mut b: usize) -> bool {
    for _ in 0..256 {
        match model.bones[b].parent {
            Some(p) if p == a => return true,
            Some(p) => b = p,
            None => return false,
        }
    }
    false
}

/// Fits `model` onto the body with the bone map `map` (source bone -> body joint, None: its
/// parent's). `turns` adds a turn (degrees about the bone's own axis, the body's frame) per body
/// joint, for a part the automatic fit leaves twisted.
/// `turns` and `tilts` are a part's adjustments by hand, in degrees by the body's joint: a turn
/// about its own length, a tilt about the body's side-to-side line (positive lifts its front: a
/// head looks up, a foot's toes rise).
pub fn fit(model: &Model, target: &Target, map: &[Option<usize>], turns: &std::collections::HashMap<usize, f64>, tilts: &std::collections::HashMap<usize, f64>) -> Result<Fit, String> {
    let nb = model.bones.len();
    let mut notes = Vec::new();
    // Each source bone's effective joint: its own, else its nearest mapped ancestor's.
    let mut eff: Vec<Option<usize>> = vec![None; nb];
    for b in 0..nb {
        let mut c = Some(b);
        while let Some(x) = c {
            if let Some(t) = map.get(x).copied().flatten() {
                eff[b] = Some(t);
                break;
            }
            c = model.bones[x].parent;
        }
    }
    let root_t = target.names.iter().position(|n| canonical(n) == "pelvis").or_else(|| target.parents.iter().position(|p| p.is_none())).unwrap_or(0);
    // Each joint's owner: the shallowest source bone mapped to it.
    let mut owner: Vec<Option<usize>> = vec![None; target.names.len()];
    for b in 0..nb {
        if let Some(t) = map.get(b).copied().flatten() {
            if owner[t].is_none_or(|o| depth(model, b) < depth(model, o)) {
                owner[t] = Some(b);
            }
        }
    }
    let spos = |b: usize| math::origin(&model.bones[b].world);
    let part = |p: &str| target.names.iter().position(|n| canonical(n) == p);
    let land = |p: &str| part(p).and_then(|t| owner[t]).map(spos);
    // The whole model's turn, scale and place.
    // Placed by the hips: the middle of the hip joints where both have them (a root joint
    // marks different places on different skeletons: Link's waist, Kite's hip height), else the
    // pelvis joints.
    let (sp, tp) = {
        let sp = land("pelvis").ok_or("Map a bone to the pelvis (the hips).")?;
        let tp = target.pos(root_t);
        match (land("l thigh"), land("r thigh"), part("l thigh"), part("r thigh")) {
            (Some(sl), Some(sr), Some(tl), Some(tr)) => (math::scale(math::add(sl, sr), 0.5), math::scale(math::add(target.pos(tl), target.pos(tr)), 0.5)),
            _ => (sp, tp),
        }
    };
    let sh = land("head").ok_or("Map a bone to the head.")?;
    let th = target.pos(part("head").ok_or("The body has no head bone.")?);
    let side = |s: &str| -> Option<(V3, V3)> {
        for p in ["thigh", "upperarm", "clavicle", "calf", "foot", "hand"] {
            if let (Some(l), Some(r), Some(tl), Some(tr)) = (land(&format!("l {p}")), land(&format!("r {p}")), part(&format!("l {p}")), part(&format!("r {p}"))) {
                let _ = s;
                return Some((math::sub(r, l), math::sub(target.pos(tr), target.pos(tl))));
            }
        }
        None
    };
    let (s_right, t_right) = side("").ok_or("Map a left and right pair (the thighs or the upper arms).")?;
    let s_up = math::sub(sh, sp);
    let t_up = math::sub(th, tp);
    // The hips set the roll, the head only the lean (a head off the middle, as in Link's pause
    // pose, rolled the whole model).
    let g_rot = math::frame_to_frame(s_right, s_up, t_right, t_up);
    let src_height = model.height(math::norm(s_up));
    // The scale: hips to shoulders, which skeletons mark alike (a head joint or the mesh's
    // height, hair and all, varies far more); the mesh's height without both arms mapped.
    let shoulders = |l: Option<V3>, r: Option<V3>| l.zip(r).map(|(l, r)| math::scale(math::add(l, r), 0.5));
    let s_sh = shoulders(land("l upperarm"), land("r upperarm"));
    let t_sh = shoulders(part("l upperarm").map(|j| target.pos(j)), part("r upperarm").map(|j| target.pos(j)));
    let k = match (s_sh, t_sh) {
        (Some(s), Some(t)) if math::len(math::sub(s, sp)) > 1e-9 => math::len(math::sub(t, tp)) / math::len(math::sub(s, sp)),
        _ if src_height > 1e-9 => target.height / src_height,
        _ => 1.0,
    };
    let g = |x: V3| math::add(tp, math::scale(math::dir(&g_rot, math::sub(x, sp)), k));
    // Each joint's part transform: from its owner's joint (fitted whole) to the joint.
    #[derive(Clone, Copy)]
    struct Xf {
        a: V3,
        b: V3,
        rot: M4,
        axis: V3,
        stretch: f64,
        length: f64, // of the source bone: only the mesh along it stretches
    }
    let apply = |x: &Xf, p: V3| -> V3 {
        let mut d = math::sub(g(p), x.a);
        if x.stretch != 1.0 {
            // Stretched between the joint and the next; the mesh beyond either end moves whole.
            let along = math::dot(d, x.axis);
            let within = along.clamp(0.0, x.length);
            d = math::add(d, math::scale(x.axis, within * (x.stretch - 1.0)));
        }
        math::add(x.b, math::dir(&x.rot, d))
    };
    let nt = target.names.len();
    let mut xf: Vec<Option<Xf>> = vec![None; nt];
    // The middle of each joint's mesh (source space): its vertices, by their heaviest bone.
    let mut centroid: Vec<Option<V3>> = vec![None; nt];
    {
        let mut acc = vec![([0.0; 3], 0usize); nt];
        for v in &model.vertices {
            if let Some(&(b, _)) = v.weights.iter().max_by(|x, y| x.1.total_cmp(&y.1)) {
                if let Some(t) = eff.get(b).copied().flatten() {
                    acc[t].0 = math::add(acc[t].0, v.pos);
                    acc[t].1 += 1;
                }
            }
        }
        // A foot's with its toes', as the body's own (Target::mesh_middle) are taken.
        let mut both = acc.clone();
        for t in 0..nt {
            let c = canonical(&target.names[t]);
            if c == "foot" || c.ends_with(" foot") {
                for k in 0..nt {
                    if target.parents[k] == Some(t) && canonical(&target.names[k]).contains("toe") {
                        both[t].0 = math::add(both[t].0, acc[k].0);
                        both[t].1 += acc[k].1;
                    }
                }
            }
        }
        for (t, (sum, n)) in both.into_iter().enumerate() {
            if n > 0 {
                centroid[t] = Some(math::scale(sum, 1.0 / n as f64));
            }
        }
    }
    // Joints in the body's hierarchy order (parents before children).
    let mut order: Vec<usize> = (0..nt).collect();
    let tdepth = |mut j: usize| {
        let mut d = 0;
        while let Some(p) = target.parents[j] {
            j = p;
            d += 1;
            if d > 256 {
                break;
            }
        }
        d
    };
    order.sort_by_key(|&j| tdepth(j));
    let chain_rank = |name: &str| -> usize {
        let c = canonical(name);
        if c.starts_with("spine") || c == "neck" || c == "head" { 0 } else { 1 }
    };
    for &t in &order {
        let Some(o) = owner[t] else { continue };
        let a = g(spos(o));
        // The fitted parent part, whose turn a part with no direction of its own keeps.
        let parent = {
            let mut p = target.parents[t];
            let mut r = None;
            while let Some(pj) = p {
                if let Some(x) = xf[pj] {
                    r = Some((pj, x));
                    break;
                }
                p = target.parents[pj];
            }
            r
        };
        let inherited = parent.map(|(_, x)| x.rot).unwrap_or_else(math::ident);
        // Where the part goes: onto the body's joint when the parent carries the source joint
        // near it (a shoulder, a hip, a knee); else where the parent carries it, for a joint
        // that sits elsewhere than its namesake (Link's torso and collar turn at the waist).
        let b = match parent {
            Some((pj, px)) => {
                let carried = apply(&px, spos(o));
                let bone = math::len(math::sub(target.pos(t), target.pos(pj))).max(1e-9);
                // Only a joint something bends below needs to sit on its counterpart; the
                // head, hands and feet stay where they come (Link's head turns at the skull's
                // base, Kite's higher up: snapped, the neck grew long).
                // A limb's joints (hips, knees, shoulders, elbows) always sit on the body's, so
                // each limb bends where the body's does; along the trunk only when near (a
                // Biped's thighs hang from its spine, a short way off: carried, one leg started
                // wide of the body's hip and its shin was squashed).
                let articulates = (0..nt).any(|c| target.parents[c] == Some(t) && owner[c].is_some_and(|oc| oc != o));
                let limb = chain_rank(&target.names[t]) != 0;
                if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
                    let tp = target.pos(t);
                    eprintln!("carry {:<12} off by {:.3} (bone {:.3}) carried {:.3} {:.3} {:.3} joint {:.3} {:.3} {:.3}", canonical(&target.names[t]), math::len(math::sub(carried, tp)), bone, carried[0], carried[1], carried[2], tp[0], tp[1], tp[2]);
                }
                // With the model's own proportions (the body rescaled to it) the trunk keeps
                // its own joints: each snapped a different way (Big Smoke's spine down, its
                // chest and neck up), the parts parted and the skin between them stretched
                // into a long neck.
                let own = !target.doc.tscale.is_empty();
                if articulates && (limb || (!own && math::len(math::sub(carried, target.pos(t))) <= 0.5 * bone)) { target.pos(t) } else { carried }
            }
            // The root stays where the whole model's placement (by the hips) puts it.
            None => a,
        };
        let mut rot = inherited;
        let mut axis = [0.0; 3];
        let mut stretch = 1.0;
        let mut length = 0.0;
        if t != root_t {
            // The direction: towards a child joint whose owner is below this one's.
            let mut kids: Vec<usize> = (0..nt).filter(|&c| target.parents[c] == Some(t) && owner[c].is_some()).collect();
            kids.sort_by_key(|&c| (chain_rank(&target.names[c]), !is_ancestor(model, o, owner[c].unwrap())));
            if let Some(&c) = kids.first() {
                let ds = math::sub(g(spos(owner[c].unwrap())), a);
                let dt = math::sub(target.pos(c), b);
                // A bone much shorter or longer than its counterpart (Link's collar against a
                // neck) says little about the part's direction: then the parent's turn, unstretched.
                let ratio = math::len(dt) / math::len(ds).max(1e-12);
                if math::len(ds) > 1e-6 * target.height && math::len(dt) > 1e-9 && (0.5..=2.0).contains(&ratio) {
                    // Turned from where the parent's turn left it, the least further.
                    let ds_turned = math::dir(&inherited, ds);
                    rot = math::mul(&math::swing(ds_turned, dt), &inherited);
                    axis = math::norm(ds);
                    // Limbs stretch, so elbows and knees sit where the body's bend; the trunk
                    // only turns (the joints along it mark different places on different
                    // skeletons: stretched to Kite's head joint, Link's neck grew long).
                    if chain_rank(&target.names[t]) != 0 {
                        length = math::len(ds);
                        stretch = ratio;
                    }
                }
            }
        }
        // The chest and collar turned as a whole frame: up towards the head, across by the
        // shoulders. Kite's bind pose is a fencer's stance, shoulders side-on against the hips;
        // swung only, the chest kept facing the hips' way and the animations wrung it. Not the
        // lowest spine joint (a Biped's thighs hang from it) nor the head (it looks the hips' way).
        let c = canonical(&target.names[t]);
        let lowest_spine = target.parents[t].is_some_and(|p| !canonical(&target.names[p]).starts_with("spine"));
        if c == "head" {
            // Along the body's head bone (a Biped's runs up its local X, the face across its
            // others), so the face looks where the body's does in every motion: by its mesh's
            // middle, a body's hair swept back had tipped a short-necked head back.
            let hm = target.rest[t];
            let hx = math::norm(math::dir(&hm, [1.0, 0.0, 0.0]));
            let (hy, hz) = (math::norm(math::dir(&hm, [0.0, 1.0, 0.0])), math::norm(math::dir(&hm, [0.0, 0.0, 1.0])));
            let tr = math::norm(t_right);
            let side = if math::dot(hy, tr).abs() > math::dot(hz, tr).abs() { hy } else { hz };
            let side = if math::dot(side, tr) < 0.0 { math::scale(side, -1.0) } else { side };
            // (A model rigged from its shape stands upright, and its own up goes along the bone:
            // the line from its hips to its head joint leant back where a hood's bulk drew the
            // joint back, and the face looked that much further down.)
            let upright = if model.standing { math::dir(&g_rot, [0.0, 1.0, 0.0]) } else { t_up };
            rot = if math::dot(hx, math::norm(t_up)) > 0.5 { math::frame_to_frame(upright, t_right, hx, side) } else { math::ident() };
            if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
                eprintln!("head axis: up {:.2}", math::dot(hx, math::norm(t_up)));
            }
        }
        if (c.starts_with("spine") && !lowest_spine) || c == "neck" {
            let s_sh = land("l upperarm").zip(land("r upperarm"));
            let t_sh = part("l upperarm").zip(part("r upperarm"));
            if let (Some((sl, sr)), Some((tl, tr)), Some(th)) = (s_sh, t_sh, part("head")) {
                let s_up = math::sub(g(sh), a);
                // Up from the body's own joint: carried (with the model's proportions) the
                // part may sit above a head joint close over it (CTU2BODY's, 3 cm over its
                // neck), and from there up pointed down: the neck turned over and the
                // shoulders under it rose past the face.
                let t_up = math::sub(target.pos(th), target.pos(t));
                if math::len(s_up) > 1e-9 && math::len(t_up) > 1e-9 {
                    // The shoulders set the roll and the head only the lean: a head joint off
                    // the body's middle (Link's in its pause pose) slanted the whole chest.
                    rot = math::frame_to_frame(math::sub(g(sr), g(sl)), s_up, math::sub(target.pos(tr), target.pos(tl)), t_up);
                }
            }
        }
        // A foot has no joint below it in most sources (Link has no toes) and so no direction of
        // its own: turned so its mesh (ankle to the foot's middle) points as the body's own
        // foot mesh does in the rest pose. (Neither the leg's accumulated turn nor the body's
        // toe joint gives the foot's real facing.)
        let is_foot = c == "foot" || c.ends_with(" foot");
        if is_foot && model.standing {
            // A model rigged from its shape stands on its soles, as the body does in the fit's
            // pose: its feet only turn about the vertical, to point as the body's do, and keep
            // their length. (Turned by the joints, an ankle found lower than the body's tipped
            // the toes down; stretched to the body's toe joint, one boot grew long.)
            let ground = [0.0, 1.0, 0.0];
            let flat = |v: V3| math::sub(v, math::scale(ground, math::dot(v, ground)));
            let toe = (0..nt).find(|&k| target.parents[k] == Some(t) && canonical(&target.names[k]).contains("toe"));
            let fs = toe.and_then(|k| owner[k]).filter(|&ok| ok != o).map(|ok| math::sub(spos(ok), spos(o))).or(centroid[t].map(|m| math::sub(m, spos(o)))).map(flat);
            let ft = toe.map(|k| math::sub(target.pos(k), b)).or(target.mesh_middle(t, "toe").map(|m| math::sub(m, b))).map(flat);
            if let (Some(fs), Some(ft)) = (fs, ft) {
                if math::len(fs) > 1e-9 && math::len(ft) > 1e-9 {
                    rot = math::mul(&math::frame_to_frame(ground, fs, ground, ft), &math::invert(&g_rot));
                    (axis, stretch, length) = ([0.0; 3], 1.0, 0.0);
                }
            }
        }
        else if is_foot {
            if let (Some(tmid), Some(mid)) = (target.mesh_middle(t, "toe"), centroid[t]) {
                let ds = math::dir(&rot, math::sub(g(mid), a));
                let dt = math::sub(tmid, b);
                if math::len(ds) > 1e-9 && math::len(dt) > 1e-9 {
                    rot = math::mul(&math::swing(ds, dt), &rot);
                }
            }
        }
        if let Some(&deg) = turns.get(&t) {
            // About the joint's own direction in the body (towards its first child), else up.
            let kid = (0..nt).find(|&c| target.parents[c] == Some(t));
            let ax = kid.map(|c| math::norm(math::sub(target.pos(c), b))).unwrap_or(math::norm(t_up));
            rot = math::mul(&math::axis_angle(ax, deg.to_radians()), &rot);
        }
        if let Some(&deg) = tilts.get(&t) {
            // About the line from the body's left to its right: what points forwards rises.
            rot = math::mul(&math::axis_angle(math::norm(t_right), deg.to_radians()), &rot);
        }
        if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
            let snapped = math::len(math::sub(b, target.pos(t))) < 1e-9;
            eprintln!("fit {:<12} owner {:<12} {} stretch {:.2}", canonical(&target.names[t]), model.bones[o].name, if snapped { "on the joint" } else { "carried" }, stretch);
        }
        xf[t] = Some(Xf { a, b, rot, axis, stretch, length });
    }
    let unmapped_joints: Vec<&str> = ["pelvis", "spine", "head", "l thigh", "r thigh", "l upperarm", "r upperarm"]
        .into_iter()
        .filter(|p| part(p).is_some_and(|t| owner[t].is_none()))
        .collect();
    if !unmapped_joints.is_empty() {
        notes.push(format!("No source bone is mapped to: {}.", unmapped_joints.join(", ")));
    }
    let mut out = Model { kind: model.kind, materials: model.materials.clone(), triangles: model.triangles.clone(), parts: model.parts.clone(), tri_part: model.tri_part.clone(), ..Default::default() };
    let mut posed = out.clone();
    let to_bind: Vec<M4> = (0..nt).map(|j| target.to_bind(j)).collect();
    for v in &model.vertices {
        let mut grouped: Vec<(usize, f64)> = Vec::new();
        for &(b, w) in &v.weights {
            let t = eff.get(b).copied().flatten().unwrap_or(root_t);
            match grouped.iter_mut().find(|x| x.0 == t) {
                Some(x) => x.1 += w,
                None => grouped.push((t, w)),
            }
        }
        let (mut p, mut n) = ([0.0; 3], [0.0; 3]);
        let mut total = 0.0;
        for &(t, w) in &grouped {
            let x = xf[t].or(xf[root_t]).unwrap_or(Xf { a: tp, b: tp, rot: math::ident(), axis: [0.0; 3], stretch: 1.0, length: 0.0 });
            p = math::add(p, math::scale(apply(&x, v.pos), w));
            n = math::add(n, math::scale(math::dir(&x.rot, math::dir(&g_rot, v.normal)), w));
            total += w;
        }
        if total > 0.0 {
            p = math::scale(p, 1.0 / total);
        }
        // Fitted in the rest pose; the export's mesh is in the bind pose: each joint's share
        // moved back as skinning will move it forward.
        let (mut bp, mut bn) = ([0.0; 3], [0.0; 3]);
        for &(t, w) in &grouped {
            let m = &to_bind[t];
            bp = math::add(bp, math::scale(math::point(m, p), w));
            bn = math::add(bn, math::scale(math::dir(m, n), w));
        }
        if total > 0.0 {
            bp = math::scale(bp, 1.0 / total);
        }
        posed.vertices.push(Vertex { pos: p, normal: math::norm(n), uv: v.uv, weights: grouped.clone() });
        out.vertices.push(Vertex { pos: bp, normal: math::norm(bn), uv: v.uv, weights: grouped });
    }
    Ok(Fit { model: out, posed, notes })
}

/// The body's limbs given the model's lengths (an import keeping the model's proportions, not
/// stretching its limbs to the body's): for each bone of the arms and legs, the scale of its
/// child joint's translation (by node) that makes it as long as the model's at the fit's
/// scale, both sides alike; the hips' height (the nodes above the pelvis, and a "footsteps"
/// node under them at the ground) by the legs'. Empty when the model's limbs aren't mapped.
pub fn proportions(model: &Model, target: &Target, map: &[Option<usize>]) -> std::collections::HashMap<usize, f64> {
    let mut out = std::collections::HashMap::new();
    let mut owner: Vec<Option<usize>> = vec![None; target.names.len()];
    for (b, t) in map.iter().enumerate() {
        if let Some(t) = *t {
            if owner[t].is_none_or(|o| depth(model, b) < depth(model, o)) {
                owner[t] = Some(b);
            }
        }
    }
    let part = |p: &str| target.names.iter().position(|n| canonical(n) == p);
    let land = |p: &str| part(p).and_then(|t| owner[t]).map(|b| math::origin(&model.bones[b].world));
    let tpos = |p: &str| part(p).map(|j| target.pos(j));
    let mid = |a: Option<V3>, b: Option<V3>| a.zip(b).map(|(a, b)| math::scale(math::add(a, b), 0.5));
    // The fit's scale: hips to shoulders.
    let (Some(sh), Some(th), Some(ss), Some(ts)) =
        (mid(land("l thigh"), land("r thigh")), mid(tpos("l thigh"), tpos("r thigh")), mid(land("l upperarm"), land("r upperarm")), mid(tpos("l upperarm"), tpos("r upperarm")))
    else {
        return out;
    };
    // The model at the body's height (the fit's scale, hips to shoulders, matches it once the
    // trunk below has the model's length too).
    let up = match (land("head"), land("pelvis")) {
        (Some(h), Some(p)) if !model.standing && math::len(math::sub(h, p)) > 1e-9 => math::norm(math::sub(h, p)),
        _ => [0.0, 1.0, 0.0],
    };
    let src_height = model.height(up);
    if src_height < 1e-9 || math::len(math::sub(ss, sh)) < 1e-9 {
        return out;
    }
    let k = target.height / src_height;
    let node_parents = target.doc.parents();
    let len = |f: &dyn Fn(&str) -> Option<V3>, a: &str, b: &str| f(a).zip(f(b)).map(|(a, b)| math::len(math::sub(b, a)));
    let mut legs = (0.0, 0.0);
    for (from, to) in [("thigh", "calf"), ("calf", "foot"), ("upperarm", "forearm"), ("forearm", "hand")] {
        let (mut src, mut dst, mut joints) = (0.0, 0.0, Vec::new());
        for s in ["l", "r"] {
            let (a, b) = (format!("{s} {from}"), format!("{s} {to}"));
            let (Some(ja), Some(jb)) = (part(&a), part(&b)) else { continue };
            // Only a child joint straight under its parent's node.
            if node_parents[target.joint_nodes[jb]] != Some(target.joint_nodes[ja]) {
                continue;
            }
            if let (Some(ls), Some(lt)) = (len(&land, &a, &b), len(&tpos, &a, &b)) {
                if lt > 1e-9 {
                    src += ls * k;
                    dst += lt;
                    joints.push(jb);
                }
            }
        }
        if joints.is_empty() || dst < 1e-9 {
            continue;
        }
        let r = (src / dst).clamp(0.4, 2.5);
        if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
            println!("proportion {from}->{to}: model {src:.3} body {dst:.3} (k {k:.4})");
        }
        for jb in joints {
            out.insert(target.joint_nodes[jb], r);
        }
        if from == "thigh" || from == "calf" {
            legs.0 += src;
            legs.1 += dst;
        }
    }
    // The feet: the ankles as high above the ground as the model's (the body's above its toe
    // joints, which lie on the ground: the toe joints' translations scaled), and the hips'
    // height below counts them. (Left at the body's, a model with lower ankles than Kite's
    // boots stood in the air by the difference.)
    {
        let lowest = model.vertices.iter().map(|v| math::dot(v.pos, up)).fold(f64::MAX, f64::min);
        let (mut src, mut dst, mut joints) = (0.0, 0.0, Vec::new());
        for s in ["l", "r"] {
            let (Some(jf), Some(jt)) = (part(&format!("{s} foot")), part(&format!("{s} toe0"))) else { continue };
            if node_parents[target.joint_nodes[jt]] != Some(target.joint_nodes[jf]) {
                continue;
            }
            let (Some(sf), tf, tt) = (land(&format!("{s} foot")), target.pos(jf), target.pos(jt)) else { continue };
            let (hs, ht) = ((math::dot(sf, up) - lowest) * k, tf[1] - tt[1]);
            if hs > 1e-9 && ht > 1e-9 {
                src += hs;
                dst += ht;
                joints.push(jt);
            }
        }
        if joints.len() == 2 {
            let r = (src / dst).clamp(0.4, 2.5);
            if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
                println!("proportion ankle height: model {src:.3} body {dst:.3}");
            }
            for jt in joints {
                out.insert(target.joint_nodes[jt], r);
            }
            legs.0 += dst * r;
            legs.1 += dst;
        }
    }
    // The trunk: the joints from the pelvis up to the neck and head and out to the collars
    // (the arms' roots) by the model's hips-to-shoulders length; the shoulders' and hips'
    // widths by the model's.
    let trunk = (math::len(math::sub(ss, sh)) * k / math::len(math::sub(ts, th)).max(1e-9)).clamp(0.4, 2.5);
    let width = |p: &str| -> Option<f64> {
        let (sl, sr, tl, tr) = (land(&format!("l {p}"))?, land(&format!("r {p}"))?, tpos(&format!("l {p}"))?, tpos(&format!("r {p}"))?);
        let t = math::len(math::sub(tr, tl));
        (t > 1e-9).then(|| (math::len(math::sub(sr, sl)) * k / t).clamp(0.4, 2.5))
    };
    let (w_arms, w_legs) = (width("upperarm"), width("thigh"));
    let is_limb = |n: &str| ["thigh", "calf", "foot", "toe", "upperarm", "forearm", "hand", "finger"].iter().any(|l| n.contains(l));
    if let Some(p) = part("pelvis") {
        for j in 0..target.names.len() {
            let n = canonical(&target.names[j]);
            let node = target.joint_nodes[j];
            // Only joints under the pelvis, not the arms' and legs' own.
            let mut a = target.parents[j];
            let mut under = false;
            while let Some(x) = a {
                if x == p {
                    under = true;
                    break;
                }
                a = target.parents[x];
            }
            if !under || out.contains_key(&node) {
                continue;
            }
            let parent_n = target.parents[j].map(|q| canonical(&target.names[q])).unwrap_or_default();
            let r = if n.ends_with("upperarm") && !is_limb(&parent_n) {
                w_arms.unwrap_or(trunk)
            }
            else if n.ends_with("thigh") && !is_limb(&parent_n) {
                w_legs.unwrap_or(1.0)
            }
            else if is_limb(&n) || is_limb(&parent_n) {
                continue;
            }
            else {
                trunk
            };
            out.insert(node, r);
        }
    }
    if std::env::var_os("IMOQ_IMPORT_BONES").is_some() {
        println!("proportion trunk {trunk:.2} shoulders {w_arms:?} hips {w_legs:?}");
    }
    if legs.1 > 1e-9 {
        let r = (legs.0 / legs.1).clamp(0.4, 2.5);
        if let Some(p) = part("pelvis") {
            let mut n = node_parents[target.joint_nodes[p]];
            while let Some(x) = n {
                out.insert(x, r);
                for (c, pc) in node_parents.iter().enumerate() {
                    if *pc == Some(x) && target.doc.node_name(c).to_ascii_lowercase().contains("footsteps") {
                        out.insert(c, r);
                    }
                }
                n = node_parents[x];
            }
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn part(n: &str) -> String {
        guess_part(n).unwrap_or_default()
    }

    #[test]
    fn sides_are_found_anywhere_in_a_name() {
        for (n, p) in [
            ("Bip001 L Thigh", "l thigh"),
            ("Bip002 R UpperArm", "r upperarm"),
            ("Bip01_L_Forearm", "l forearm"),
            ("Bip002 L Clavicle", "l clavicle"),
            ("Bip002 R Toe0", "r toe0"),
            ("Bip002 L Finger01", "l hand"),
            ("thigh.L.001", "l thigh"),
            ("mixamorig:LeftArm", "l upperarm"),
            ("mixamorig:RightHandRing1", "r hand"),
            ("L_Calf", "l calf"),
            ("hand.R", "r hand"),
            ("Bip002 Spine2", "spine1"),
            ("Bip002 Pelvis", "pelvis"),
        ] {
            assert_eq!(part(n), p, "{n}");
        }
    }

    #[test]
    fn strings_are_no_ring_fingers() {
        for n in ["Ctr_Wis_R_String_C_01", "Ctr_L_CheString_02", "Spring_L", "Earring.R"] {
            assert_eq!(guess_part(n), None, "{n}");
        }
    }

    #[test]
    fn helpers_below_their_part_go_with_their_parent() {
        let bone = |name: &str, parent| crate::charimp::Bone { name: name.into(), parent, world: math::ident() };
        let bones = [bone("L Clavicle", None), bone("L UpperArm", Some(0)), bone("L Clavicle_A", Some(1)), bone("L UpperArm_Twist", Some(1))];
        // the body: clavicle 0, upper arm 1
        let mut map = vec![Some(0), Some(1), Some(0), Some(1)];
        drop_backward(&bones, &[None, Some(0)], &mut map);
        assert_eq!(map, [Some(0), Some(1), None, Some(1)]);
    }
}
