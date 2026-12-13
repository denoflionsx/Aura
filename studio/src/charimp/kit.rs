//! Motion kits (docs/modernization.md, "Motion kits"): clips made for another skeleton (a .glb
//! of animations on one rig, as the Quaternius Universal Animation Library's) played by a
//! body's own bones, written over motions of the body's export. A kit is a folder: its clips
//! (.glb or .gltf files, each a rig standing in a T-pose with its animations) and `kit.json`,
//! the table of which of a body's motions each clip is played over:
//!
//! ```json
//! { "name": "Universal", "about": "...",
//!   "motions": { "nut2": {"clip": "Idle_Loop", "arms": "nut4@1.2"}, "wal0": {"clip": "Walk_Loop"} } }
//! ```
//!
//! A motion is named by the end of its name (`nut0` to `nut4` the stands a still player goes
//! through, `wal0` the walk, `run0` the run), a clip by its animation's name in any of the
//! kit's files, or by the name of a file that holds one clip. `arms` is how the motion's arms
//! move (see `Arms`). One kit is built into the Studio (studio/kits/universal, made by
//! tools/make_motion_kit.py); `imoq_studio --import-character ... --kit <folder>` and the
//! import window's Motions choice use them.
//!
//! Each of the body's bones follows one of the kit's, in the world, not bone to bone: what
//! turns the kit's bone from its bind pose (a T-pose) to a frame of the clip turns the body's
//! bone the same way from where it would be in that T-pose. The body has no T-pose (its
//! export's bind pose is a fighter's crouch; the fit is made in its most upright frame, the
//! *rest*), so the rest is taken to the kit's bind bone by bone first: the trunk and the head
//! stood upright and squared to the hips (a model is fitted with its upright trunk along the
//! body's trunk bones, so those upright again is the model upright), each limb bone then swung
//! the shortest way onto the kit's direction, starting from its parent's turn (so a body
//! standing a little turned doesn't keep its knees turned), and the feet turned about the
//! vertical alone (flat on the ground in both).
//!
//! The body's skeleton isn't the kit's: a Biped's thighs hang from its lowest spine bone and
//! its collar bones from its neck, so those two follow the kit's hips and chest (the bones
//! the kit's thighs and shoulders hang from), and the spine between them the middle of the
//! kit's. The hips' place is the kit's by the legs' lengths (the two thigh joints' middle
//! above the ground), then moved up or down once for the whole clip so the lowest a sole comes
//! is the ground. Bones the kit has nothing for (belts, the weapons' places) keep the
//! motion's own keys under their parents.
//!
//! A walk or a run is made as long as takes its feet over the ground at the pace the game
//! moves the body (`ground_pace`), a stand as long as its clip, any other motion keeps its own
//! length (the game's timing follows it). A loop starts at the frame where its feet are as the
//! body's own were, and the footstep sounds marked in the motion's file move to where the
//! clip's feet come down (`write_motion_files`).

use super::fit::{canonical, guess_part};
use super::gltf::{self, arr, idx, obj_arr, Doc, Target};
use super::math::{self, M4, V3};
use crate::json::Value;
use std::collections::HashMap;
use std::path::{Path, PathBuf};

const FPS: f64 = 30.0;
const UP: V3 = [0.0, 1.0, 0.0];

fn flat(v: V3) -> V3 {
    math::sub(v, math::scale(UP, math::dot(v, UP)))
}

/// A matrix's rotation alone (its scale and place taken out).
fn rot_of(m: &M4) -> M4 {
    let col = |c: usize| math::norm([m[c], m[4 + c], m[8 + c]]);
    let (x, y, z) = (col(0), col(1), col(2));
    math::from3([[x[0], y[0], z[0]], [x[1], y[1], z[1]], [x[2], y[2], z[2]]])
}

fn transpose(m: &M4) -> M4 {
    math::from3([[m[0], m[4], m[8]], [m[1], m[5], m[9]], [m[2], m[6], m[10]]])
}

/// A rotation matrix as a quaternion (x y z w).
pub fn quat_of(m: &M4) -> [f64; 4] {
    let r = |i: usize, j: usize| m[i * 4 + j];
    let tr = r(0, 0) + r(1, 1) + r(2, 2);
    let q = if tr > 0.0 {
        let s = (tr + 1.0).sqrt() * 2.0;
        [(r(2, 1) - r(1, 2)) / s, (r(0, 2) - r(2, 0)) / s, (r(1, 0) - r(0, 1)) / s, 0.25 * s]
    }
    else if r(0, 0) > r(1, 1) && r(0, 0) > r(2, 2) {
        let s = (1.0 + r(0, 0) - r(1, 1) - r(2, 2)).sqrt() * 2.0;
        [0.25 * s, (r(0, 1) + r(1, 0)) / s, (r(0, 2) + r(2, 0)) / s, (r(2, 1) - r(1, 2)) / s]
    }
    else if r(1, 1) > r(2, 2) {
        let s = (1.0 + r(1, 1) - r(0, 0) - r(2, 2)).sqrt() * 2.0;
        [(r(0, 1) + r(1, 0)) / s, 0.25 * s, (r(1, 2) + r(2, 1)) / s, (r(0, 2) - r(2, 0)) / s]
    }
    else {
        let s = (1.0 + r(2, 2) - r(0, 0) - r(1, 1)).sqrt() * 2.0;
        [(r(0, 2) + r(2, 0)) / s, (r(1, 2) + r(2, 1)) / s, 0.25 * s, (r(1, 0) - r(0, 1)) / s]
    };
    let n = q.iter().map(|x| x * x).sum::<f64>().sqrt().max(1e-12);
    q.map(|x| x / n)
}

/// How a motion's arms move under a kit's clip. A body's own motions hold its weapon (always
/// in hand in this game) clear of it; a clip made for empty hands hangs them at the hips, a
/// long weapon through the legs.
#[derive(Clone, Debug, PartialEq)]
pub enum Arms {
    /// As the clip moves them.
    Clip,
    /// The motion's own keys, under the body the clip moves (`"arms": "own"`).
    Own,
    /// Held where another of the body's motions has them that many seconds in
    /// (`"arms": "nut4@1.2"`): turned as there in the world, not under the chest, which the
    /// clip holds another way than the body's own motions do.
    Held(String, f64),
}

impl Arms {
    fn parse(text: &str) -> Result<Arms, String> {
        if text.trim().eq_ignore_ascii_case("own") {
            return Ok(Arms::Own);
        }
        let (m, at) = match text.split_once('@') {
            Some((m, at)) => (m, at.trim().parse::<f64>().map_err(|_| format!("{at} isn't a time in seconds"))?),
            None => (text, 0.0),
        };
        if m.trim().is_empty() {
            return Err("no motion to take the arms from".into());
        }
        Ok(Arms::Held(m.trim().to_string(), at))
    }
}

/// A line of a kit's table: one of the body's motions (the end of its name: `nut2`, `wal0`)
/// and the clip played over it.
#[derive(Clone, Debug, PartialEq)]
pub struct Slot {
    pub motion: String,
    pub clip: String,
    pub arms: Arms,
}

impl Slot {
    /// A line as the command line gives one: `<motion>=<clip>`, then perhaps `:own-arms` or
    /// `:arms=<motion>[@<seconds>]`.
    pub fn parse(text: &str) -> Result<Slot, String> {
        let (motion, rest) = text.split_once('=').ok_or(format!("{text}: not <motion>=<clip>"))?;
        let (clip, arms) = match rest.split_once(':') {
            None => (rest, Arms::Clip),
            Some((c, "own-arms")) => (c, Arms::Own),
            Some((c, o)) => match o.strip_prefix("arms=") {
                Some(a) => (c, Arms::parse(a).map_err(|e| format!("{text}: {e}"))?),
                None => return Err(format!("{text}: after the clip, own-arms or arms=<motion>[@<seconds>]")),
            },
        };
        if motion.trim().is_empty() || clip.trim().is_empty() {
            return Err(format!("{text}: not <motion>=<clip>"));
        }
        Ok(Slot { motion: motion.trim().to_string(), clip: clip.trim().to_string(), arms })
    }
}

/// Where a kit's clips are: a file, or one built into the Studio (its name and bytes).
#[derive(Clone)]
pub enum Clips {
    File(PathBuf),
    Built(&'static str, &'static [u8]),
}

/// A motion kit: its clips and its table.
#[derive(Clone)]
pub struct Spec {
    pub name: String,
    /// A line about it for whoever chooses: what it holds, whose it is.
    pub about: String,
    pub clips: Vec<Clips>,
    pub slots: Vec<Slot>,
}

/// A `kit.json` read: the name (the folder's, if it gives none), the line about it, the table.
fn table(text: &str, folder_name: &str) -> Result<Spec, String> {
    let v = crate::json::parse(text)?;
    let word = |k: &str| v.get(k).and_then(Value::as_str).map(str::trim).filter(|s| !s.is_empty());
    let Some(Value::Obj(motions)) = v.get("motions") else { return Err("no \"motions\" (the table: which motion plays which clip)".into()) };
    let mut slots = Vec::new();
    for (motion, m) in motions {
        let (clip, arms) = match m {
            Value::Str(c) => (c.clone(), Arms::Clip),
            _ => {
                let clip = m.get("clip").and_then(Value::as_str).ok_or(format!("{motion}: no \"clip\""))?.to_string();
                let arms = match m.get("arms") {
                    None => Arms::Clip,
                    Some(a) => Arms::parse(a.as_str().ok_or(format!("{motion}: \"arms\" is \"own\" or \"<motion>@<seconds>\""))?).map_err(|e| format!("{motion}: {e}"))?,
                };
                (clip, arms)
            }
        };
        if motion.trim().is_empty() || clip.trim().is_empty() {
            return Err("a line of \"motions\" without its motion or its clip".into());
        }
        slots.push(Slot { motion: motion.trim().to_string(), clip: clip.trim().to_string(), arms });
    }
    Ok(Spec { name: word("name").unwrap_or(folder_name).to_string(), about: word("about").unwrap_or("").to_string(), clips: Vec::new(), slots })
}

fn is_clips(path: &Path) -> bool {
    path.extension().and_then(|e| e.to_str()).is_some_and(|e| e.eq_ignore_ascii_case("glb") || e.eq_ignore_ascii_case("gltf"))
}

impl Spec {
    /// The kit built into the Studio (studio/kits/universal).
    pub fn builtin() -> Spec {
        let mut s = table(include_str!("../../kits/universal/kit.json"), "Universal").expect("the built-in kit's table");
        s.clips = vec![Clips::Built("universal.glb", include_bytes!("../../kits/universal/universal.glb"))];
        s
    }

    /// A kit from its folder or its `kit.json`: the clips are the .glb and .gltf files beside
    /// the table. A clips file alone is a kit with no table yet (the command line's `--motion`
    /// gives its lines: for trying clips out).
    pub fn read(path: &Path) -> Result<Spec, String> {
        let stem = |p: &Path| p.file_stem().and_then(|s| s.to_str()).unwrap_or("kit").to_string();
        if path.is_file() && is_clips(path) {
            return Ok(Spec { name: stem(path), about: String::new(), clips: vec![Clips::File(path.to_path_buf())], slots: Vec::new() });
        }
        let (dir, file) = if path.is_dir() { (path.to_path_buf(), path.join("kit.json")) } else { (path.parent().unwrap_or(Path::new(".")).to_path_buf(), path.to_path_buf()) };
        let text = std::fs::read_to_string(&file).map_err(|e| format!("{}: {e}", file.display()))?;
        let mut s = table(&text, &stem(&dir)).map_err(|e| format!("{}: {e}", file.display()))?;
        let mut files: Vec<PathBuf> = std::fs::read_dir(&dir).map_err(|e| format!("{}: {e}", dir.display()))?.flatten().map(|e| e.path()).filter(|p| p.is_file() && is_clips(p)).collect();
        files.sort();
        if files.is_empty() {
            return Err(format!("{}: no clips beside kit.json (.glb or .gltf files)", dir.display()));
        }
        s.clips = files.into_iter().map(Clips::File).collect();
        Ok(s)
    }

    /// A kit as the command line names one: a path (`read`), or the built-in kit's name.
    pub fn find(arg: &str) -> Result<Spec, String> {
        if Path::new(arg).exists() {
            return Spec::read(Path::new(arg));
        }
        let b = Spec::builtin();
        if arg.eq_ignore_ascii_case(&b.name) {
            return Ok(b);
        }
        Err(format!("{arg}: not a kit's folder, its kit.json or a clips file, nor the built-in kit ({})", b.name))
    }

    /// Gives a motion its line (in place of the one the table has for it).
    pub fn set(&mut self, slot: Slot) {
        match self.slots.iter().position(|s| s.motion.eq_ignore_ascii_case(&slot.motion)) {
            Some(i) => self.slots[i] = slot,
            None => self.slots.push(slot),
        }
    }
}

/// The kits there are to choose from: the built-in one, then each folder of `dir` that holds a
/// `kit.json`, by name; and what was wrong with the folders that couldn't be read.
pub fn list(dir: Option<&Path>) -> (Vec<Spec>, Vec<String>) {
    let (mut kits, mut errors) = (vec![Spec::builtin()], Vec::new());
    let mut folders: Vec<PathBuf> = dir.and_then(|d| std::fs::read_dir(d).ok()).into_iter().flatten().flatten().map(|e| e.path()).filter(|p| p.join("kit.json").is_file()).collect();
    folders.sort();
    for f in folders {
        match Spec::read(&f) {
            Ok(s) => kits.push(s),
            Err(e) => errors.push(e),
        }
    }
    (kits, errors)
}

/// A kit's rig: its skin's joints, their parents among them, and the bind pose.
struct Kit {
    /// The file it is, for what is said about it.
    file: String,
    doc: Doc,
    nodes: Vec<usize>,
    names: Vec<String>,
    parents: Vec<Option<usize>>,
    bind: Vec<M4>,
}

fn kit_of(doc: Doc, file: &str) -> Result<Kit, String> {
    let skin = arr(&doc.json, "skins").iter().max_by_key(|s| arr(s, "joints").len()).ok_or(format!("{file}: no skeleton in it (no skin)."))?;
    let nodes: Vec<usize> = arr(skin, "joints").iter().filter_map(Value::as_i64).map(|j| j as usize).collect();
    let ibms = doc.read(idx(skin, "inverseBindMatrices").ok_or(format!("{file}: its skin has no bind pose."))?)?;
    let bind: Vec<M4> = ibms.iter().map(|m| math::invert(&math::from_gltf(m))).collect();
    if bind.len() != nodes.len() {
        return Err(format!("{file}: its bind pose doesn't match its joints."));
    }
    let node_parents = doc.parents();
    let parents = nodes
        .iter()
        .map(|&j| {
            let mut p = node_parents[j];
            while let Some(pn) = p {
                if let Some(k) = nodes.iter().position(|&x| x == pn) {
                    return Some(k);
                }
                p = node_parents[pn];
            }
            None
        })
        .collect();
    let names = nodes.iter().map(|&j| doc.node_name(j)).collect();
    Ok(Kit { file: file.to_string(), doc, nodes, names, parents, bind })
}

/// A kit's clips files, read.
fn load_kits(spec: &Spec) -> Result<Vec<Kit>, String> {
    if spec.clips.is_empty() {
        return Err(format!("The kit {} has no clips.", spec.name));
    }
    spec.clips
        .iter()
        .map(|c| match c {
            Clips::File(p) => kit_of(gltf::load(p)?, &p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default()),
            Clips::Built(name, bytes) => kit_of(gltf::load_bytes(bytes, Path::new("."), name)?, name),
        })
        .collect()
}

/// A clip among a kit's files, by its animation's name, else by the name of a file that holds
/// one clip (as each clip downloaded from Mixamo is a file of its own, its animation named the
/// same in all of them): the file and the animation in it.
fn find_clip(kits: &[Kit], clip: &str) -> Option<(usize, usize)> {
    if let Some(hit) = kits.iter().enumerate().find_map(|(i, k)| k.anim(clip).map(|a| (i, a))) {
        return Some(hit);
    }
    let stem = |n: &str| Path::new(n).file_stem().and_then(|s| s.to_str()).unwrap_or(n).to_ascii_lowercase();
    kits.iter().position(|k| stem(&k.file) == stem(clip) && k.anim_names().len() == 1).map(|i| (i, 0))
}

impl Kit {
    fn depth(&self, mut j: usize) -> usize {
        let mut d = 0;
        while let Some(p) = self.parents[j] {
            j = p;
            d += 1;
        }
        d
    }
    fn pos(&self, j: usize) -> V3 {
        math::origin(&self.bind[j])
    }
    /// The kit's bone for each of the bodies' parts (see the module's notes on the trunk).
    fn parts(&self) -> HashMap<String, usize> {
        let mut out: HashMap<String, usize> = HashMap::new();
        let guesses: Vec<Option<String>> = self.names.iter().map(|n| guess_part(n)).collect();
        // The limbs: the bone nearest the root named for the part (a hand before its fingers).
        for s in ["l", "r"] {
            for p in ["thigh", "calf", "foot", "toe0", "clavicle", "upperarm", "forearm", "hand"] {
                let part = format!("{s} {p}");
                if let Some(j) = (0..self.names.len()).filter(|&j| guesses[j].as_deref() == Some(part.as_str())).min_by_key(|&j| self.depth(j)) {
                    out.insert(part, j);
                }
            }
            // The one finger bone: the middle finger's first.
            if let Some(&hand) = out.get(&format!("{s} hand")) {
                let fingers = (0..self.names.len()).filter(|&j| j != hand && guesses[j].as_deref() == Some(&format!("{s} hand")[..]));
                let middle = fingers.clone().filter(|&j| self.names[j].to_ascii_lowercase().contains("middle")).min_by_key(|&j| self.depth(j));
                if let Some(j) = middle.or_else(|| fingers.min_by_key(|&j| self.depth(j))) {
                    out.insert(format!("{s} finger0"), j);
                }
            }
        }
        if let Some(j) = (0..self.names.len()).filter(|&j| guesses[j].as_deref() == Some("head")).min_by_key(|&j| self.depth(j)) {
            out.insert("head".into(), j);
        }
        // The hips: what the thighs hang from. The chest: what the shoulders hang from.
        let hips = out.get("l thigh").and_then(|&j| self.parents[j]);
        let chest = out.get("l clavicle").or(out.get("l upperarm")).and_then(|&j| self.parents[j]);
        if let (Some(hips), Some(chest)) = (hips, chest) {
            out.insert("pelvis".into(), hips);
            out.insert("spine".into(), hips);
            out.insert("neck".into(), chest);
            // The spine between them: its upper middle bone.
            let mut between = Vec::new();
            let mut p = self.parents[chest];
            while let Some(j) = p {
                if j == hips {
                    break;
                }
                between.push(j);
                p = self.parents[j];
            }
            out.insert("spine1".into(), if between.is_empty() { chest } else { between[(between.len() - 1) / 2] });
        }
        out
    }
    fn anim(&self, name: &str) -> Option<usize> {
        arr(&self.doc.json, "animations").iter().position(|a| a.get("name").and_then(Value::as_str).is_some_and(|n| n.eq_ignore_ascii_case(name)))
    }
    fn anim_names(&self) -> Vec<String> {
        arr(&self.doc.json, "animations").iter().filter_map(|a| a.get("name").and_then(Value::as_str)).map(str::to_owned).collect()
    }
    /// An animation's length in seconds (its last key).
    fn length(&self, anim: usize) -> Result<f64, String> {
        let a = &arr(&self.doc.json, "animations")[anim];
        let mut end = 0.0f64;
        for s in arr(a, "samplers") {
            if let Some(i) = idx(s, "input") {
                if let Some(last) = self.doc.read(i)?.last().and_then(|v| v.first().copied()) {
                    end = end.max(last);
                }
            }
        }
        Ok(end)
    }
    /// The joints' world matrices at a time of an animation.
    fn worlds_at(&self, anim: usize, time: f64) -> Result<Vec<M4>, String> {
        let w = self.doc.worlds_with(&self.doc.pose_locals_at(anim, Some(time))?);
        Ok(self.nodes.iter().map(|&n| w[n]).collect())
    }
}

/// The body's joints' world matrices at a time of one of its own animations, and each joint's
/// local matrix there.
fn body_at(t: &Target, anim: usize, time: f64) -> Result<(Vec<M4>, HashMap<usize, M4>), String> {
    let locals = t.doc.pose_locals_at(anim, Some(time))?;
    let w = t.doc.worlds_with(&locals);
    Ok((t.joint_nodes.iter().map(|&n| w[n]).collect(), locals))
}

fn push_f32(doc: &mut Doc, vals: &[f32], ty: &str, minmax: Option<(f64, f64)>) -> i64 {
    let per = match ty {
        "SCALAR" => 1,
        "VEC3" => 3,
        _ => 4,
    };
    let bin = &mut doc.buffers[0];
    while bin.len() % 4 != 0 {
        bin.push(0);
    }
    let off = bin.len();
    for v in vals {
        bin.extend_from_slice(&v.to_le_bytes());
    }
    let views = obj_arr(&mut doc.json, "bufferViews");
    views.push(Value::Obj(vec![("buffer".into(), Value::Int(0)), ("byteOffset".into(), Value::Int(off as i64)), ("byteLength".into(), Value::Int(vals.len() as i64 * 4))]));
    let view = views.len() as i64 - 1;
    let mut a = vec![("bufferView".to_string(), Value::Int(view)), ("componentType".into(), Value::Int(5126)), ("count".into(), Value::Int((vals.len() / per) as i64)), ("type".into(), Value::Str(ty.into()))];
    if let Some((lo, hi)) = minmax {
        a.push(("min".into(), Value::Arr(vec![Value::Float(lo)])));
        a.push(("max".into(), Value::Arr(vec![Value::Float(hi)])));
    }
    let acc = obj_arr(&mut doc.json, "accessors");
    acc.push(Value::Obj(a));
    acc.len() as i64 - 1
}

/// Gives an animation's channel for a node's path new keys (a sampler of its own), adding the
/// channel if the animation has none.
fn set_channel(doc: &mut Doc, anim: usize, node: usize, path: &str, input: i64, output: i64) {
    let Some(Value::Arr(anims)) = doc.json.get_mut("animations") else { return };
    let Some(a) = anims.get_mut(anim) else { return };
    let samplers = obj_arr(a, "samplers");
    samplers.push(Value::Obj(vec![("input".into(), Value::Int(input)), ("interpolation".into(), Value::Str("LINEAR".into())), ("output".into(), Value::Int(output))]));
    let sampler = samplers.len() as i64 - 1;
    let chans = obj_arr(a, "channels");
    for c in chans.iter_mut() {
        let hit = c.get("target").is_some_and(|tg| idx(tg, "node") == Some(node) && tg.get("path").and_then(Value::as_str) == Some(path));
        if hit {
            if let Some(v) = c.get_mut("sampler") {
                *v = Value::Int(sampler);
            }
            return;
        }
    }
    chans.push(Value::Obj(vec![("sampler".into(), Value::Int(sampler)), ("target".into(), Value::Obj(vec![("node".into(), Value::Int(node as i64)), ("path".into(), Value::Str(path.into()))]))]));
}

/// A motion played from the kit, for what the export can't carry: the motion's file in the
/// body's folder takes its new length and its footsteps (`write_motion_files`).
pub struct Played {
    /// The body's animation, as the export names it.
    pub anim: String,
    /// Its new length in frames, when that changed.
    pub frames: Option<usize>,
    /// The frames its feet come down on (a loop's; none known for another clip).
    pub plants: Option<Vec<usize>>,
    pub note: String,
}

/// What a kit did to a body: the motions it played, and what there is to tell about the lines
/// of its table it couldn't follow.
pub struct Applied {
    pub played: Vec<Played>,
    pub notes: Vec<String>,
}

/// What a kit's rig is matched to: the way the body faces and its legs' length.
struct Stance {
    /// Across the hips and across the shoulders, in the rest pose.
    right_rest: V3,
    right_sh: V3,
    /// Across the hips as the body moves (over its own walk: its rest may stand turned).
    right_ref: V3,
    leg_t: f64,
}

/// A kit's rig matched to a body.
struct Rig {
    /// The kit's bone for each of the body's parts.
    sp: HashMap<String, usize>,
    /// The kit's world to the body's, and back.
    g: M4,
    gt: M4,
    /// The body's rest taken to the kit's bind pose, bone by bone, and the kit's bone each of
    /// the body's follows.
    align: Vec<Option<M4>>,
    src: Vec<Option<usize>>,
    leg_s: f64,
    /// The body's legs' length over the kit's.
    scale: f64,
    bind_inv: Vec<M4>,
}

fn match_rig(t: &Target, k: &Kit, st: &Stance, head_tilt: f64, debug: bool) -> Result<Rig, String> {
    let sp = k.parts();
    for need in ["pelvis", "l thigh", "r thigh", "l calf", "r calf", "l foot", "r foot"] {
        if !sp.contains_key(need) {
            return Err(format!("{}: no bone for the body's {need}.", k.file));
        }
    }
    let nj = t.names.len();
    let tpart = |p: &str| t.part(p);
    let (sl, sr) = (sp["l thigh"], sp["r thigh"]);
    let (right_rest, right_sh, right_ref) = (st.right_rest, st.right_sh, st.right_ref);
    let right_s = math::norm(flat(math::sub(k.pos(sr), k.pos(sl))));
    let g = math::frame_to_frame(UP, right_s, UP, right_ref);
    let gt = transpose(&g);
    let mut align: Vec<Option<M4>> = vec![None; nj];
    let mut src: Vec<Option<usize>> = vec![None; nj];
    let trunk = [("pelvis", "spine", right_rest), ("spine", "spine1", right_rest), ("spine1", "neck", right_sh), ("neck", "head", right_sh)];
    for (part, next, right) in trunk {
        let (Some(j), Some(&s)) = (tpart(part), sp.get(part)) else { continue };
        let d = tpart(next).map(|n| math::sub(t.pos(n), t.pos(j))).filter(|d| math::len(*d) > 1e-6).unwrap_or(UP);
        align[j] = Some(math::frame_to_frame(d, right, UP, right_ref));
        src[j] = Some(s);
        if debug {
            eprintln!("kit: {part:<10} <- {:<18} leans {:.1} in the rest", k.names[s], math::dot(math::norm(d), UP).clamp(-1.0, 1.0).acos().to_degrees());
        }
    }
    if let (Some(j), Some(&s)) = (tpart("head"), sp.get("head")) {
        // As the fit sees the head: up along its bone's own X, its side the bone's axis nearest
        // the body's; then the fit's tilt.
        let hm = t.rest[j];
        let hx = math::norm(math::dir(&hm, [1.0, 0.0, 0.0]));
        let a = if math::dot(hx, UP) > 0.5 {
            let (hy, hz) = (math::norm(math::dir(&hm, [0.0, 1.0, 0.0])), math::norm(math::dir(&hm, [0.0, 0.0, 1.0])));
            let rr = math::norm(right_rest);
            let side = if math::dot(hy, rr).abs() > math::dot(hz, rr).abs() { hy } else { hz };
            let side = if math::dot(side, rr) < 0.0 { math::scale(side, -1.0) } else { side };
            let tilt = math::axis_angle(rr, head_tilt.to_radians());
            if debug {
                eprintln!("kit: head       <- {:<18} leans {:.1} in the rest (tilted {head_tilt})", k.names[s], math::dot(math::dir(&tilt, hx), UP).clamp(-1.0, 1.0).acos().to_degrees());
            }
            math::frame_to_frame(math::dir(&tilt, hx), math::dir(&tilt, side), UP, right_ref)
        }
        else {
            tpart("neck").and_then(|n| align[n]).unwrap_or(math::ident())
        };
        align[j] = Some(a);
        src[j] = Some(s);
    }
    // The limbs, each from its parent's turn.
    for s in ["l", "r"] {
        let chains: [(&str, &[&str]); 2] = [("neck", &["clavicle", "upperarm", "forearm", "hand", "finger0"]), ("spine", &["thigh", "calf", "foot", "toe0"])];
        for (from, chain) in chains {
            let mut prev = tpart(from).and_then(|j| align[j]).unwrap_or(math::ident());
            for (ci, p) in chain.iter().enumerate() {
                let part = format!("{s} {p}");
                let Some(j) = tpart(&part) else { continue };
                let next = chain.get(ci + 1).map(|n| format!("{s} {n}"));
                let (sj, snext) = (sp.get(&part).copied(), next.as_ref().and_then(|n| sp.get(n).copied()));
                let tnext = next.as_ref().and_then(|n| tpart(n));
                let a = match (*p, sj, tnext, snext) {
                    // A foot: about the vertical alone, by where it points.
                    ("foot", Some(sj), Some(tn), Some(sn)) => {
                        let (ht, hs) = (flat(math::sub(t.pos(tn), t.pos(j))), flat(math::dir(&g, math::sub(k.pos(sn), k.pos(sj)))));
                        if math::len(ht) > 1e-6 && math::len(hs) > 1e-6 { math::frame_to_frame(UP, ht, UP, hs) } else { prev }
                    }
                    // A toe and a finger go as the foot and the hand.
                    ("toe0" | "finger0", _, _, _) => prev,
                    (_, Some(sj), Some(tn), Some(sn)) => {
                        let (dt, ds) = (math::sub(t.pos(tn), t.pos(j)), math::dir(&g, math::sub(k.pos(sn), k.pos(sj))));
                        if math::len(dt) > 1e-6 && math::len(ds) > 1e-6 { math::mul(&math::swing(math::dir(&prev, dt), ds), &prev) } else { prev }
                    }
                    _ => prev,
                };
                // (a toe or a finger the kit lacks goes with the kit's foot or hand)
                let follow = sj.or_else(|| if ci > 0 { sp.get(&format!("{s} {}", chain[ci - 1])).copied() } else { None });
                if let Some(f) = follow {
                    align[j] = Some(a);
                    src[j] = Some(f);
                    if debug {
                        eprintln!("kit: {part:<10} <- {}", k.names[f]);
                    }
                }
                prev = a;
            }
        }
    }
    let leg_s: f64 = ["l", "r"]
        .iter()
        .map(|s| {
            let (a, b, c) = (sp[&format!("{s} thigh")], sp[&format!("{s} calf")], sp[&format!("{s} foot")]);
            math::len(math::sub(k.pos(b), k.pos(a))) + math::len(math::sub(k.pos(c), k.pos(b))) + k.pos(c)[1]
        })
        .sum::<f64>()
        / 2.0;
    let scale = st.leg_t / leg_s.max(1e-9);
    if debug {
        eprintln!("kit: {}: legs {:.3} to its {leg_s:.3} (x{scale:.3})", k.file, st.leg_t);
    }
    let bind_inv = k.bind.iter().map(|b| transpose(&rot_of(b))).collect();
    Ok(Rig { sp, g, gt, align, src, leg_s, scale, bind_inv })
}

/// A line of the kit's table as this body takes it.
struct Job {
    motion: String,
    clip: String,
    /// The body's animation, the kit's file and the clip in it.
    ai: usize,
    ki: usize,
    ci: usize,
    /// None: the arms go as the clip's. Some(None): they keep the motion's own keys.
    /// Some(Some): they are held as in these joints' world matrices.
    arms: Option<Option<Vec<M4>>>,
    arms_note: String,
}

/// Plays a kit's clips over the body's motions, each line of its table: the export in `t` is
/// changed in memory (write_target writes it). `head_tilt` is the tilt the fit gave the head
/// (degrees), so the head's upright is the model's.
pub fn apply(t: &mut Target, spec: &Spec, head_tilt: f64) -> Result<Applied, String> {
    let kits = load_kits(spec)?;
    let debug = std::env::var_os("IMOQ_IMPORT_BONES").is_some();
    let nj = t.names.len();
    for need in ["pelvis", "l thigh", "r thigh", "l calf", "r calf", "l foot", "r foot"] {
        if t.part(need).is_none() {
            return Err(format!("The body has no {need}."));
        }
    }
    let (tl, tr) = (t.part("l thigh").unwrap(), t.part("r thigh").unwrap());
    let anims: Vec<String> = arr(&t.doc.json, "animations").iter().map(|a| a.get("name").and_then(Value::as_str).unwrap_or("").to_string()).collect();
    let find_anim = |suffix: &str| anims.iter().position(|n| n.to_ascii_lowercase().ends_with(&suffix.to_ascii_lowercase()));
    // The way the body faces when it moves: across its hips over its own walk (its rest may
    // stand turned).
    let right_rest = flat(math::sub(t.pos(tr), t.pos(tl)));
    let mut right_ref = right_rest;
    if let Some(w) = find_anim("wal0") {
        let n = ((clip_end(&t.doc, w)? * FPS).round() as usize).max(1);
        let mut sum = [0.0; 3];
        for i in 0..n {
            let (wd, _) = body_at(t, w, i as f64 / FPS)?;
            sum = math::add(sum, math::norm(flat(math::sub(math::origin(&wd[tr]), math::origin(&wd[tl])))));
        }
        if math::len(sum) > 0.5 * n as f64 {
            right_ref = sum;
        }
    }
    let right_ref = math::norm(right_ref);
    let fwd_ref = math::cross(UP, right_ref);
    let right_sh = match (t.part("l upperarm"), t.part("r upperarm")) {
        (Some(l), Some(r)) => math::sub(t.pos(r), t.pos(l)),
        _ => right_rest,
    };
    // The root that carries the hips' place: the pelvis's parent joint (a Biped's centre), or
    // the pelvis itself.
    let pelvis = t.part("pelvis").unwrap();
    let root = t.parents[pelvis].unwrap_or(pelvis);
    let under_root: Vec<bool> = (0..nj)
        .map(|mut j| loop {
            if j == root {
                break true;
            }
            match t.parents[j] {
                Some(p) => j = p,
                None => break false,
            }
        })
        .collect();
    // The ground and the legs' lengths, for the hips' height.
    let feet: Vec<(usize, Option<usize>)> = ["l", "r"].iter().map(|s| (t.part(&format!("{s} foot")).unwrap(), t.part(&format!("{s} toe0")))).collect();
    let ground = feet.iter().map(|&(f, toe)| toe.map(|x| t.pos(x)[1]).unwrap_or(t.pos(f)[1])).fold(f64::MAX, f64::min);
    let ground = if feet.iter().all(|f| f.1.is_some()) { ground } else { 0.0 };
    let leg_t: f64 = ["l", "r"]
        .iter()
        .map(|s| {
            let (a, b, c) = (t.part(&format!("{s} thigh")).unwrap(), t.part(&format!("{s} calf")).unwrap(), t.part(&format!("{s} foot")).unwrap());
            math::len(math::sub(t.pos(b), t.pos(a))) + math::len(math::sub(t.pos(c), t.pos(b))) + (t.pos(c)[1] - ground)
        })
        .sum::<f64>()
        / 2.0;
    let stance = Stance { right_rest, right_sh, right_ref, leg_t };
    if debug {
        eprintln!("kit: ground {ground:.3}; root {}", t.names[root]);
    }
    // The table's lines as this body takes them, read before any motion is written over: a
    // line may hold the arms as a motion that another line replaces.
    let mut notes = Vec::new();
    let mut jobs: Vec<Job> = Vec::new();
    for slot in &spec.slots {
        let Some(ai) = find_anim(&slot.motion) else {
            notes.push(format!("The body has no motion {} of its own: {} isn't played.", slot.motion, slot.clip));
            continue;
        };
        let (ki, ci) = find_clip(&kits, &slot.clip).ok_or_else(|| format!("The kit has no clip {}. It has: {}", slot.clip, kits.iter().flat_map(|k| k.anim_names()).collect::<Vec<_>>().join(", ")))?;
        let (arms, arms_note) = match &slot.arms {
            Arms::Clip => (None, String::new()),
            Arms::Own => (Some(None), ", the arms the motion's own".to_string()),
            Arms::Held(m, at) => match find_anim(m) {
                Some(mi) => (Some(Some(body_at(t, mi, at.clamp(0.0, clip_end(&t.doc, mi)?))?.0)), format!(", the arms held as {at:.1} s into {}", anims[mi])),
                None => {
                    notes.push(format!("The body has no motion {m} to take the arms from: {}'s arms stay its own.", anims[ai]));
                    (Some(None), ", the arms the motion's own".to_string())
                }
            },
        };
        // (a motion named twice takes its last line)
        jobs.retain(|j| j.ai != ai);
        jobs.push(Job { motion: slot.motion.clone(), clip: slot.clip.clone(), ai, ki, ci, arms, arms_note });
    }
    let mut rigs: Vec<Option<Rig>> = kits.iter().map(|_| None).collect();
    for job in &jobs {
        if rigs[job.ki].is_none() {
            rigs[job.ki] = Some(match_rig(t, &kits[job.ki], &stance, head_tilt, debug)?);
        }
    }
    // Joints in an order with parents first.
    let mut order: Vec<usize> = (0..nj).collect();
    let depth = |mut j: usize| {
        let mut d = 0;
        while let Some(p) = t.parents[j] {
            j = p;
            d += 1;
        }
        d
    };
    order.sort_by_key(|&j| depth(j));
    let node_parents = t.doc.parents();
    let static_worlds = t.doc.worlds();
    let rest_rot: Vec<M4> = t.rest.iter().map(rot_of).collect();
    let footsteps = (0..nj).find(|&j| canonical(&t.names[j]) == "footsteps" && t.parents[j] == Some(root));
    let mut played = Vec::new();
    for job in &jobs {
        let (ai, ci, clip) = (job.ai, job.ci, job.clip.as_str());
        let (k, rig) = (&kits[job.ki], rigs[job.ki].as_ref().unwrap());
        let (sp, g, gt, scale, leg_s) = (&rig.sp, rig.g, rig.gt, rig.scale, rig.leg_s);
        let (sl, sr) = (sp["l thigh"], sp["r thigh"]);
        // The joints that follow the kit in this motion, and the turn each arm joint is held
        // at in the world.
        let mut follows: Vec<bool> = (0..nj).map(|j| rig.src[j].is_some() && rig.align[j].is_some()).collect();
        let mut held: Vec<Option<M4>> = vec![None; nj];
        if let Some(from) = &job.arms {
            for s in ["l", "r"] {
                let Some(top) = t.part(&format!("{s} clavicle")).or(t.part(&format!("{s} upperarm"))) else { continue };
                for j in 0..nj {
                    let mut up = Some(j);
                    while up.is_some_and(|x| x != top) {
                        up = t.parents[up.unwrap()];
                    }
                    if up == Some(top) {
                        follows[j] = false;
                        held[j] = from.as_ref().map(|o| rot_of(&o[j]));
                    }
                }
            }
        }
        let end = clip_end(&t.doc, ai)?;
        let own_steps = ((end * FPS).round() as usize).max(1);
        let len_s = k.length(ci)?;
        // A loop: the clip's last frame is its first.
        let looped = {
            let (a, b) = (k.worlds_at(ci, 0.0)?, k.worlds_at(ci, len_s)?);
            a.iter().zip(&b).all(|(x, y)| x.iter().zip(y).all(|(p, q)| (p - q).abs() < 2e-2))
        };
        // The body's own feet through the motion against the clip's: where in the clip the
        // motion starts (a part of the loop).
        let mut phase = 0.0;
        if looped && own_steps >= 8 {
            let (fl, fr) = (feet[0].0, feet[1].0);
            let (kl, kr) = (sp["l foot"], sp["r foot"]);
            let (mut own, mut new) = (Vec::new(), Vec::new());
            for i in 0..own_steps {
                let (w, _) = body_at(t, ai, i as f64 / FPS)?;
                own.push(math::dot(fwd_ref, math::sub(math::origin(&w[fl]), math::origin(&w[fr]))));
                let ws = k.worlds_at(ci, i as f64 / own_steps as f64 * len_s)?;
                new.push(math::dot(math::dir(&gt, fwd_ref), math::sub(math::origin(&ws[kl]), math::origin(&ws[kr]))));
            }
            let amp = |v: &[f64]| v.iter().fold(0.0f64, |m, x| m.max(x.abs()));
            if amp(&own) > 0.15 * leg_t && amp(&new) > 0.15 * leg_s {
                let score = |s: usize| (0..own_steps).map(|i| own[i] * new[(i + s) % own_steps]).sum::<f64>();
                phase = (0..own_steps).max_by(|&a, &b| score(a).total_cmp(&score(b))).unwrap_or(0) as f64 / own_steps as f64;
            }
        }
        // The body's joints in the world at each frame of the motion played over `steps` frames
        // (its own keys, for the bones the kit has nothing for, stretched over them too), and
        // each joint's parent's.
        let solve = |steps: usize| -> Result<(Vec<Vec<M4>>, Vec<Vec<M4>>), String> {
            let (mut worlds, mut parent_worlds) = (Vec::new(), Vec::new());
            for i in 0..=steps {
                let u = i as f64 / steps as f64;
                let (_, locals) = body_at(t, ai, u * end)?;
                let ws = k.worlds_at(ci, if looped { ((u + phase) % 1.0) * len_s } else { u * len_s })?;
                let mut w = vec![math::ident(); nj];
                let mut pw = vec![math::ident(); nj];
                for &j in &order {
                    let node = t.joint_nodes[j];
                    let parent = match t.parents[j] {
                        Some(p) => w[p],
                        None => node_parents[node].map(|n| static_worlds[n]).unwrap_or(math::ident()),
                    };
                    let local = locals.get(&node).copied().unwrap_or_else(|| t.doc.node_local(node));
                    let own = math::mul(&parent, &local);
                    let turned = match (rig.src[j], rig.align[j]) {
                        (Some(s), Some(a)) if follows[j] => {
                            // What turns the kit's bone from its bind pose, in the body's world.
                            let d = math::mul(&math::mul(&g, &math::mul(&rot_of(&ws[s]), &rig.bind_inv[s])), &gt);
                            Some(math::mul(&d, &math::mul(&a, &rest_rot[j])))
                        }
                        _ if j == root => Some(rest_rot[j]),
                        _ => held[j],
                    };
                    pw[j] = parent;
                    w[j] = match turned {
                        Some(r) => {
                            let mut m = r;
                            (m[3], m[7], m[11]) = (own[3], own[7], own[11]);
                            m
                        }
                        None => own,
                    };
                }
                // The hips where the kit's are, by the legs' lengths.
                let hips_s = math::scale(math::add(math::origin(&ws[sl]), math::origin(&ws[sr])), 0.5);
                let want = math::add([0.0, ground, 0.0], math::dir(&g, math::scale(hips_s, scale)));
                let have = math::scale(math::add(math::origin(&w[tl]), math::origin(&w[tr])), 0.5);
                let d = math::sub(want, have);
                for j in 0..nj {
                    if under_root[j] {
                        (w[j][3], w[j][7], w[j][11]) = (w[j][3] + d[0], w[j][7] + d[1], w[j][11] + d[2]);
                        if j != root {
                            (pw[j][3], pw[j][7], pw[j][11]) = (pw[j][3] + d[0], pw[j][7] + d[1], pw[j][11] + d[2]);
                        }
                    }
                }
                worlds.push(w);
                parent_worlds.push(pw);
            }
            Ok((worlds, parent_worlds))
        };
        let feet_of = |w: &[M4]| -> Vec<(V3, V3)> { feet.iter().map(|&(f, toe)| (math::origin(&w[f]), math::origin(&w[toe.unwrap_or(f)]))).collect() };
        let (mut worlds, mut parent_worlds) = solve(own_steps)?;
        // The motion's length. A walk or a run is as long as makes its feet go at the ground's
        // pace under them; another loop as long as its clip (nothing times it); anything else
        // the motion's own length (the game's timing follows it).
        let goal = ground_pace(&job.motion);
        let pace_at_own = pace(&worlds.iter().map(|w| feet_of(w)).collect::<Vec<_>>(), fwd_ref, leg_t);
        let steps = match (looped, goal, pace_at_own) {
            (true, Some(goal), Some(have)) => (own_steps as f64 * have / goal).round() as usize,
            (true, None, _) => (len_s * FPS).round() as usize,
            _ => own_steps,
        }
        .clamp((own_steps / 3).max(4), own_steps * 4);
        if steps != own_steps {
            (worlds, parent_worlds) = solve(steps)?;
        }
        if std::env::var_os("IMOQ_KIT_FEET").is_some() {
            for (i, f) in worlds.iter().map(|w| feet_of(w)).enumerate() {
                eprintln!("feet {} {i:>3}: l fwd {:+.3} ankle {:.3} toe {:.3} | r fwd {:+.3} ankle {:.3} toe {:.3}", anims[ai], math::dot(fwd_ref, f[0].1), f[0].0[1], f[0].1[1], math::dot(fwd_ref, f[1].1), f[1].0[1], f[1].1[1]);
            }
        }
        if std::env::var_os("IMOQ_KIT_HANDS").is_some() {
            // The line a weapon in each hand lies along (the hand's own Y; a sword's point is
            // the other way), the motion's own and the kit's: forward, up, to the right.
            let n = worlds.len() - 1;
            for i in (0..=n).step_by((n / 6).max(1)) {
                let (own, _) = body_at(t, ai, i as f64 / n as f64 * end)?;
                for s in ["l", "r"] {
                    let (Some(h), Some(f)) = (t.part(&format!("{s} hand")), t.part(&format!("{s} forearm"))) else { continue };
                    let parts = |v: V3| format!("{:+.2} {:+.2} {:+.2}", math::dot(fwd_ref, v), v[1], math::dot(right_ref, v));
                    let blade = |w: &[M4]| math::norm(math::dir(&w[h], [0.0, 1.0, 0.0]));
                    let arm = |w: &[M4]| math::norm(math::sub(math::origin(&w[h]), math::origin(&w[f])));
                    eprintln!("hands {} {i:>3} {s}: own weapon {} arm {} | kit weapon {} arm {}", anims[ai], parts(blade(&own)), parts(arm(&own)), parts(blade(&worlds[i])), parts(arm(&worlds[i])));
                }
            }
        }
        // The lowest a sole comes through the clip is the ground.
        let sole = |w: &[M4], f: usize, toe: Option<usize>| (w[f][7] - t.pos(f)[1]).min(toe.map(|x| w[x][7] - t.pos(x)[1]).unwrap_or(f64::MAX));
        let low = worlds.iter().flat_map(|w| feet.iter().map(|&(f, toe)| sole(w, f, toe))).fold(f64::MAX, f64::min);
        let lift = if low.abs() < 0.25 * leg_t { -low } else { 0.0 };
        // Where each foot comes down (the frames its sole first reaches the ground).
        let mut plants = Vec::new();
        if looped {
            for &(f, toe) in &feet {
                let down: Vec<bool> = worlds.iter().take(steps).map(|w| sole(w, f, toe) + lift < 0.03 * leg_t).collect();
                for i in 0..steps {
                    if down[i] && !down[(i + steps - 1) % steps] {
                        plants.push(i);
                    }
                }
            }
            plants.sort_unstable();
        }
        for (w, pw) in worlds.iter_mut().zip(&mut parent_worlds) {
            for j in 0..nj {
                if under_root[j] {
                    w[j][7] += lift;
                    if j != root {
                        pw[j][7] += lift;
                    }
                }
            }
        }
        // The keys: a rotation a frame for every bone that follows the kit, the root's place,
        // and the footsteps node held on the ground under the root's first frame.
        let times: Vec<f32> = (0..=steps).map(|i| (i as f64 / FPS) as f32).collect();
        let input = push_f32(&mut t.doc, &times, "SCALAR", Some((0.0, steps as f64 / FPS)));
        let mut set: Vec<(usize, &str)> = Vec::new();
        for j in 0..nj {
            let node = t.joint_nodes[j];
            if !(j == root || follows[j] || held[j].is_some()) {
                continue;
            }
            let mut quats: Vec<f32> = Vec::new();
            let mut last: Option<[f64; 4]> = None;
            for (w, pw) in worlds.iter().zip(&parent_worlds) {
                let local = math::mul(&transpose(&rot_of(&pw[j])), &rot_of(&w[j]));
                let mut q = quat_of(&local);
                if last.is_some_and(|l| l.iter().zip(&q).map(|(a, b)| a * b).sum::<f64>() < 0.0) {
                    q = q.map(|x| -x);
                }
                last = Some(q);
                quats.extend(q.iter().map(|&x| x as f32));
            }
            let out = push_f32(&mut t.doc, &quats, "VEC4", None);
            set_channel(&mut t.doc, ai, node, "rotation", input, out);
            set.push((node, "rotation"));
            if j == root {
                // (stored before the body's length scale, which every reader applies)
                let ks = t.doc.tscale.get(&node).copied().unwrap_or(1.0);
                let mut places: Vec<f32> = Vec::new();
                for (w, pw) in worlds.iter().zip(&parent_worlds) {
                    let p = math::point(&math::invert(&pw[j]), math::origin(&w[j]));
                    places.extend(p.iter().map(|&x| (x / ks) as f32));
                }
                let out = push_f32(&mut t.doc, &places, "VEC3", None);
                set_channel(&mut t.doc, ai, node, "translation", input, out);
                set.push((node, "translation"));
            }
        }
        if let Some(fj) = footsteps {
            let node = t.joint_nodes[fj];
            let (own, _) = body_at(t, ai, 0.0)?;
            let r0 = worlds[0][root];
            let mut m = rot_of(&own[fj]);
            (m[3], m[7], m[11]) = (r0[3], ground, r0[11]);
            let local = math::mul(&math::invert(&r0), &m);
            let ks = t.doc.tscale.get(&node).copied().unwrap_or(1.0);
            let one = push_f32(&mut t.doc, &[0.0], "SCALAR", Some((0.0, 0.0)));
            let p = math::origin(&local);
            let place = push_f32(&mut t.doc, &[(p[0] / ks) as f32, (p[1] / ks) as f32, (p[2] / ks) as f32], "VEC3", None);
            set_channel(&mut t.doc, ai, node, "translation", one, place);
            let q = quat_of(&rot_of(&local));
            let rq = push_f32(&mut t.doc, &q.map(|x| x as f32), "VEC4", None);
            set_channel(&mut t.doc, ai, node, "rotation", one, rq);
            set.extend([(node, "translation"), (node, "rotation")]);
        }
        // A motion of a new length: its other keys (the bones the kit has nothing for) are
        // stretched over it.
        if steps != own_steps {
            stretch_others(&mut t.doc, ai, &set, steps as f64 / own_steps as f64)?;
        }
        let note = format!(
            "{}: {clip} ({:.2} s{}{}){}{}",
            anims[ai],
            len_s,
            if looped { ", a loop" } else { "" },
            job.arms_note,
            if steps != own_steps { format!(", {} frames long where the body's own was {}", steps + 1, own_steps + 1) } else { format!(" over its {} frames", own_steps + 1) },
            match (goal, pace_at_own) {
                (Some(goal), Some(have)) => format!(" (its feet go {:.2} a second, the ground {goal:.2})", have * own_steps as f64 / steps as f64),
                _ => String::new(),
            }
        );
        if debug {
            eprintln!("kit: {note}; phase {phase:.2}; raised {lift:.3}; feet down at {plants:?}");
        }
        played.push(Played { anim: anims[ai].clone(), frames: (steps != own_steps).then_some(steps + 1), plants: looped.then_some(plants), note });
    }
    Ok(Applied { played, notes })
}

/// How far the game moves a body in a second of a motion played at its own speed, in the
/// export's units (the game's are 100 times those): it plays the run at the body's velocity
/// over 20 and moves it by the velocity each frame, so 20 units a frame of the motion (Kite's
/// 27.5 at 1.375 times); the walk at 1.1 times moving 3.1 a frame (player.cpp: `frameSpd`,
/// `tsp`). None for a motion that goes nowhere.
fn ground_pace(motion: &str) -> Option<f64> {
    let m = motion.to_ascii_lowercase();
    if m.ends_with("run0") {
        Some(20.0 * FPS / 100.0)
    }
    else if m.ends_with("wal0") {
        Some(3.1 / 1.1 * FPS / 100.0)
    }
    else {
        None
    }
}

/// Stretches an animation's keys in time by `ratio`, but for the channels in `skip` (node and
/// path): each such sampler gets times of its own.
fn stretch_others(doc: &mut Doc, anim: usize, skip: &[(usize, &str)], ratio: f64) -> Result<(), String> {
    let a = &arr(&doc.json, "animations")[anim];
    let samplers = arr(a, "samplers");
    let mut todo: Vec<(usize, usize, usize, Vec<f32>)> = Vec::new();
    for (ci, c) in arr(a, "channels").iter().enumerate() {
        let Some(tg) = c.get("target") else { continue };
        let (Some(node), Some(path)) = (idx(tg, "node"), tg.get("path").and_then(Value::as_str)) else { continue };
        if skip.iter().any(|&(n, p)| n == node && p == path) {
            continue;
        }
        let Some(sm) = idx(c, "sampler").and_then(|i| samplers.get(i)) else { continue };
        let (Some(input), Some(output)) = (idx(sm, "input"), idx(sm, "output")) else { continue };
        let times: Vec<f32> = doc.read(input)?.iter().filter_map(|v| v.first().copied()).map(|x| ((x * ratio * FPS).round() / FPS) as f32).collect();
        if times.len() > 1 {
            todo.push((ci, node, output, times));
        }
    }
    for (ci, node, output, times) in todo {
        let path = arr(&arr(&doc.json, "animations")[anim], "channels")[ci].get("target").and_then(|tg| tg.get("path")).and_then(Value::as_str).unwrap_or("").to_string();
        let (lo, hi) = (times[0] as f64, *times.last().unwrap() as f64);
        let input = push_f32(doc, &times, "SCALAR", Some((lo, hi)));
        set_channel(doc, anim, node, &path, input, output as i64);
    }
    Ok(())
}

/// A motion's file (`animations/<name>.json`, its text) given a new length and its footsteps:
/// `frames` and the list of frame marks made again, and every note moved to its place by the
/// lengths' ratio, but the footstep sounds marked in it (notes of event 2, sound 0) when the
/// frames the feet come down on are known (`plants`): one at each of those instead, none where
/// the feet stay down (a hop played as a stand makes no steps). None: nothing to change.
fn retimed(text: &str, frames: Option<usize>, plants: Option<&[usize]>) -> Result<Option<String>, String> {
    let mut v = crate::json::parse(text)?;
    let layout = crate::json::layout_of(text, &v).flatten();
    let old = v.get("frames").and_then(Value::as_i64).ok_or("no frames")? as usize;
    let new = frames.unwrap_or(old);
    let Some(Value::Arr(chunks)) = v.get("chunks") else { return Err("no chunks".into()) };
    // Each chunk with the frame it stands in; the list's last mark (past any frame) ends it.
    let (mut at, mut items, mut end_mark): (usize, Vec<(usize, Value)>, Option<Value>) = (0, Vec::new(), None);
    for c in chunks {
        match c.get("frame").and_then(Value::as_i64) {
            Some(f) if f as usize >= 0x8000_0000 => end_mark = Some(c.clone()),
            Some(f) => at = f as usize,
            None => items.push((at, c.clone())),
        }
    }
    let is_step = |c: &Value| c.get("type").and_then(Value::as_str) == Some("F_Note") && c.get("fields").is_some_and(|f| f.get("event").and_then(Value::as_i64) == Some(2) && f.get("parameter").and_then(Value::as_i64) == Some(0));
    let mut placed: Vec<(usize, Value)> = Vec::new();
    if let (Some(plants), Some((_, step))) = (plants, items.iter().find(|(_, c)| is_step(c))) {
        // (a note in frame 0 is with the keys, before the motion starts)
        placed.extend(plants.iter().map(|&f| (f.max(1).min(new.saturating_sub(1)), step.clone())));
    }
    for (f, c) in items {
        if plants.is_some() && is_step(&c) {
            continue;
        }
        let to = if f == 0 || old <= 1 {
            f
        }
        else {
            ((f as f64 * (new - 1) as f64 / (old - 1) as f64).round() as usize).max(1)
        };
        placed.push((to.min(new.saturating_sub(1)), c));
    }
    let mut out = Vec::new();
    for f in 0..new {
        out.push(Value::Obj(vec![("frame".into(), Value::Int(f as i64))]));
        out.extend(placed.iter().filter(|(to, _)| *to == f).map(|(_, c)| c.clone()));
    }
    out.extend(end_mark);
    if new == old && v.get("chunks") == Some(&Value::Arr(out.clone())) {
        return Ok(None);
    }
    if let Some(x) = v.get_mut("frames") {
        *x = Value::Int(new as i64);
    }
    if let Some(x) = v.get_mut("chunks") {
        *x = Value::Arr(out);
    }
    Ok(Some(crate::json::dumps(&v, layout)))
}

/// The motions' files of the body in `folder` (its .CCS folder: `animations/<name>.json`)
/// after an import. Each motion played from a kit takes its new length and footsteps, made
/// from the file as it was before any kit (kept the first time in
/// `blender/original/animations/`, beside the export's original, so importing again doesn't
/// build on the last time); a file an earlier import changed and this one doesn't is put back
/// as it was. Returns the files written.
pub fn write_motion_files(folder: &Path, played: &[Played]) -> Result<Vec<PathBuf>, String> {
    let (dir, keep) = (folder.join("animations"), folder.join("blender").join("original").join("animations"));
    let io = |p: &Path| { let p = p.display().to_string(); move |e: std::io::Error| format!("{p}: {e}") };
    let mut wrote = Vec::new();
    let mut put = |file: PathBuf, text: &str| -> Result<(), String> {
        if std::fs::read_to_string(&file).ok().as_deref() != Some(text) {
            std::fs::write(&file, text).map_err(io(&file))?;
            wrote.push(file);
        }
        Ok(())
    };
    let name_of = |m: &Played| format!("{}.json", m.anim);
    for m in played {
        let (file, kept) = (dir.join(name_of(m)), keep.join(name_of(m)));
        if !kept.is_file() {
            if !file.is_file() {
                continue;
            }
            std::fs::create_dir_all(&keep).map_err(io(&keep))?;
            std::fs::copy(&file, &kept).map_err(io(&kept))?;
        }
        let original = std::fs::read_to_string(&kept).map_err(io(&kept))?;
        let text = retimed(&original, m.frames, m.plants.as_deref()).map_err(|e| format!("{}: {e}", kept.display()))?;
        put(file, text.as_deref().unwrap_or(&original))?;
    }
    for e in std::fs::read_dir(&keep).into_iter().flatten().flatten() {
        let kept = e.path();
        if played.iter().any(|m| kept.file_name().is_some_and(|n| n.to_string_lossy() == name_of(m))) {
            continue;
        }
        if let (Some(name), Ok(original)) = (kept.file_name(), std::fs::read_to_string(&kept)) {
            put(dir.join(name), &original)?;
        }
    }
    Ok(wrote)
}

/// How fast the feet go back along the ground while they stand on it (units a second), from
/// each frame's feet (ankle and toe places): the game moves a body at its own motion's pace,
/// and feet that go slower or faster slide. None for a motion that stays in place.
fn pace(frames: &[Vec<(V3, V3)>], fwd: V3, reach: f64) -> Option<f64> {
    let n = frames.len().saturating_sub(1);
    if n < 4 {
        return None;
    }
    let feet = frames[0].len();
    let (mut sum, mut count) = (0.0, 0usize);
    for f in 0..feet {
        let height = |i: usize| frames[i][f].0[1].min(frames[i][f].1[1]);
        let low = (0..n).map(height).fold(f64::MAX, f64::min);
        for i in 0..n {
            if height(i) - low < 0.03 * reach && height(i + 1) - low < 0.03 * reach {
                sum += -math::dot(fwd, math::sub(frames[i + 1][f].1, frames[i][f].1)) * FPS;
                count += 1;
            }
        }
    }
    let v = sum / count.max(1) as f64;
    (count > 0 && v > 0.2 * reach).then_some(v)
}

/// How long one of the body's motions is (by the end of its name), in seconds.
pub fn motion_length(t: &Target, motion: &str) -> Option<f64> {
    let m = motion.to_ascii_lowercase();
    let i = arr(&t.doc.json, "animations").iter().position(|a| a.get("name").and_then(Value::as_str).is_some_and(|n| n.to_ascii_lowercase().ends_with(&m)))?;
    clip_end(&t.doc, i).ok()
}

/// An animation's last key's time.
fn clip_end(doc: &Doc, anim: usize) -> Result<f64, String> {
    let a = &arr(&doc.json, "animations")[anim];
    let mut end = 0.0f64;
    for s in arr(a, "samplers") {
        if let Some(i) = idx(s, "input") {
            if let Some(last) = doc.read(i)?.last().and_then(|v| v.first().copied()) {
                end = end.max(last);
            }
        }
    }
    Ok(end)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn quaternions_round_trip() {
        use std::f64::consts::FRAC_1_SQRT_2;
        for q in [[0.0, 0.0, 0.0, 1.0], [0.5, 0.5, 0.5, 0.5], [FRAC_1_SQRT_2, 0.0, 0.0, FRAC_1_SQRT_2], [0.1, -0.7, 0.2, 0.6782330], [0.9, 0.1, -0.3, 0.3]] {
            let n = q.iter().map(|x: &f64| x * x).sum::<f64>().sqrt();
            let q = q.map(|x| x / n);
            let m = math::trs([0.0; 3], q, [1.0; 3]);
            let mut r = quat_of(&m);
            if r.iter().zip(&q).map(|(a, b)| a * b).sum::<f64>() < 0.0 {
                r = r.map(|x| -x);
            }
            for k in 0..4 {
                assert!((r[k] - q[k]).abs() < 1e-6, "{q:?} came back {r:?}");
            }
        }
    }

    /// A motion's file of 4 frames with a footstep in frame 1 and another sound in frame 2.
    fn motion_file() -> String {
        let note = |event: i64, sound: i64| format!(r#"{{"type": "F_Note", "fields": {{"object": 7, "event": {event}, "parameter": {sound}}}}}"#);
        format!(
            r#"{{"animation": 1, "frames": 4, "chunks": [{{"frame": 0}}, {{"type": "Controller", "object": 3}}, {{"frame": 1}}, {}, {{"frame": 2}}, {}, {{"frame": 3}}, {{"frame": 4294967294}}]}}"#,
            note(2, 0),
            note(2, 5)
        )
    }

    /// A motion's file's length and where its notes stand (frame, event, sound).
    fn notes_of(text: &str) -> (usize, Vec<(usize, i64, i64)>) {
        let v = crate::json::parse(text).unwrap();
        let (mut at, mut notes, mut marks) = (0, Vec::new(), Vec::new());
        for c in arr(&v, "chunks") {
            match (c.get("frame").and_then(Value::as_i64), c.get("fields")) {
                (Some(f), _) => {
                    marks.push(f);
                    at = f as usize;
                }
                (None, Some(f)) => notes.push((at, f.get("event").and_then(Value::as_i64).unwrap(), f.get("parameter").and_then(Value::as_i64).unwrap())),
                _ => assert_eq!(at, 0, "the keys stay in frame 0"),
            }
        }
        let frames = v.get("frames").and_then(Value::as_i64).unwrap() as usize;
        let mut want: Vec<i64> = (0..frames as i64).collect();
        want.push(4294967294);
        assert_eq!(marks, want, "a mark for every frame, then the end");
        (frames, notes)
    }

    #[test]
    fn a_longer_motion_keeps_its_notes_in_place() {
        let after = |frames, plants: Option<&[usize]>| notes_of(&retimed(&motion_file(), frames, plants).unwrap().unwrap());
        // No steps known: every note by the lengths' ratio (frame 1 of 0..3 is frame 2 of 0..7).
        assert_eq!(after(Some(8), None), (8, vec![(2, 2, 0), (5, 2, 5)]));
        // The clip's steps: a footstep at each, the other sound by the ratio.
        assert_eq!(after(Some(8), Some(&[3, 6])), (8, vec![(3, 2, 0), (5, 2, 5), (6, 2, 0)]));
        // A clip that takes no steps makes no footsteps; the length may stay.
        assert_eq!(after(None, Some(&[])), (4, vec![(2, 2, 5)]));
        // Nothing to change: nothing written.
        assert_eq!(retimed(&motion_file(), None, None).unwrap(), None);
    }

    #[test]
    fn motion_files_start_from_the_original_each_time() {
        let folder = std::env::temp_dir().join(format!("imoq_studio_kit_files_{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&folder);
        std::fs::create_dir_all(folder.join("animations")).unwrap();
        let (walk, stand) = (folder.join("animations/ANM_xwal0.json"), folder.join("animations/ANM_xnut2.json"));
        std::fs::write(&walk, motion_file()).unwrap();
        std::fs::write(&stand, motion_file()).unwrap();
        let play = |anim: &str, frames, plants: &[usize]| Played { anim: anim.into(), frames, plants: Some(plants.to_vec()), note: String::new() };
        let read = |p: &Path| notes_of(&std::fs::read_to_string(p).unwrap());
        // A kit plays both: each file takes its clip's length and steps.
        assert_eq!(write_motion_files(&folder, &[play("ANM_xwal0", Some(8), &[3, 6]), play("ANM_xnut2", Some(6), &[])]).unwrap().len(), 2);
        assert_eq!(read(&walk), (8, vec![(3, 2, 0), (5, 2, 5), (6, 2, 0)]));
        assert_eq!(read(&stand), (6, vec![(3, 2, 5)]));
        // The same again changes nothing: it starts from the files as they were, not as it left them.
        assert!(write_motion_files(&folder, &[play("ANM_xwal0", Some(8), &[3, 6]), play("ANM_xnut2", Some(6), &[])]).unwrap().is_empty());
        // Another kit plays only the walk: the stand's file is put back.
        assert_eq!(write_motion_files(&folder, &[play("ANM_xwal0", Some(5), &[2])]).unwrap().len(), 2);
        assert_eq!(read(&walk), (5, vec![(2, 2, 0), (3, 2, 5)]));
        assert_eq!(std::fs::read_to_string(&stand).unwrap(), motion_file());
        // No kit: all as they were.
        write_motion_files(&folder, &[]).unwrap();
        assert_eq!(std::fs::read_to_string(&walk).unwrap(), motion_file());
        std::fs::remove_dir_all(&folder).ok();
    }

    #[test]
    fn a_kits_table_reads() {
        let s = table(r#"{"name": "Mine", "about": "Two clips.", "motions": {"nut2": {"clip": "Idle", "arms": "nut4@1.2"}, "nut0": {"clip": "Idle", "arms": "own"}, "wal0": "Walk", "run0": {"clip": "Run", "arms": "nut0"}}}"#, "folder").unwrap();
        assert_eq!((s.name.as_str(), s.about.as_str()), ("Mine", "Two clips."));
        let slot = |motion: &str, clip: &str, arms| Slot { motion: motion.into(), clip: clip.into(), arms };
        assert_eq!(s.slots, vec![slot("nut2", "Idle", Arms::Held("nut4".into(), 1.2)), slot("nut0", "Idle", Arms::Own), slot("wal0", "Walk", Arms::Clip), slot("run0", "Run", Arms::Held("nut0".into(), 0.0))]);
        // The name is the folder's where the table gives none; a table needs its motions.
        assert_eq!(table(r#"{"motions": {}}"#, "folder").unwrap().name, "folder");
        assert!(table(r#"{"name": "x"}"#, "folder").is_err());
        assert!(table(r#"{"motions": {"nut2": {"arms": "own"}}}"#, "folder").is_err());
        assert!(table(r#"{"motions": {"nut2": {"clip": "Idle", "arms": "nut4@soon"}}}"#, "folder").is_err());
        // The command line's lines say the same.
        assert_eq!(Slot::parse("nut2=Idle:arms=nut4@1.2").unwrap(), s.slots[0]);
        assert_eq!(Slot::parse("nut0=Idle:own-arms").unwrap(), s.slots[1]);
        assert_eq!(Slot::parse("wal0=Walk").unwrap(), s.slots[2]);
        assert!(Slot::parse("wal0").is_err());
        assert!(Slot::parse("wal0=Walk:fast").is_err());
    }

    #[test]
    fn the_built_in_kit_has_every_clip_its_table_names() {
        let spec = Spec::builtin();
        assert!(!spec.slots.is_empty());
        let kits = load_kits(&spec).unwrap();
        for s in &spec.slots {
            let (k, c) = find_clip(&kits, &s.clip).unwrap_or_else(|| panic!("no clip {} for {}", s.clip, s.motion));
            assert!(kits[k].length(c).unwrap() > 0.1, "{} has no length", s.clip);
        }
        // Its rig has every bone a body's legs and arms follow.
        let parts = kits[0].parts();
        for p in ["pelvis", "neck", "head", "l thigh", "r calf", "l foot", "r upperarm", "l forearm", "r hand"] {
            assert!(parts.contains_key(p), "the built-in kit has no {p}");
        }
        // A file's name finds its one clip, a clip's name comes first.
        assert_eq!(find_clip(&kits, "universal"), None, "a file of several clips isn't one clip");
        assert_eq!(find_clip(&kits, "walk_loop").map(|(k, _)| k), Some(0));
    }
}
