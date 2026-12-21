//! `imoq_mmo --build-base DISC [OUT]`: the server's base (its game data) from the admin's own
//! disc image (or the game's own base.zip, unpacked from it), a zip of only what the server reads (imoq_data::disc).

use imoq_data::{disc, files, Tables};
use std::path::Path;

/// The base a server started without `--base` reads.
pub const DEFAULT: &str = "base.zip";

/// The base to read: a player's own game's base.zip has one made from it beside the server's data
/// (once: a few seconds), any other is used as it is.
pub fn usable(base: &Path, data: &Path) -> Result<std::path::PathBuf, String> {
    let iso = base.extension().is_some_and(|e| e.eq_ignore_ascii_case("iso"));
    if !base.is_file() || !iso && disc::GameBase::open(base).is_none() {
        return Ok(base.to_path_buf());
    }
    let made = data.join("server-base.zip");
    if disc::check(&made).is_err() {
        std::fs::create_dir_all(data).map_err(|e| format!("{}: {e}", data.display()))?;
        run(base, &made)?;
    }
    Ok(made)
}

pub fn run(from: &Path, out: &Path) -> Result<(), String> {
    if !out.extension().is_some_and(|e| e.eq_ignore_ascii_case("zip")) {
        return Err(format!("{}: the base is a .zip file", out.display()));
    }
    // (never over another file: the game's own base is called base.zip too)
    if out.exists() && !files::Zip::open(out).is_ok_and(|z| z.names().any(|n| n == disc::MARK)) {
        return Err(format!("{} is there already and isn't a server's base: name another file", out.display()));
    }
    let (path, mut source) = disc::Source::find(from)?;
    println!("reading {}", path.display());
    let made = disc::build(&mut source, &imoq_world::boss::archives(), &mut |line| println!("{line}"))?;
    // written beside it, read back, then put in its place
    let new = out.with_extension(format!("{}.zip", std::process::id()));
    let written = (|| {
        let mut f = std::io::BufWriter::new(std::fs::File::create(&new)?);
        files::write_zip(&mut f, &made)?;
        f.into_inner().map_err(|e| e.into_error())?.sync_all()
    })();
    let done = written.map_err(|e| format!("{}: {e}", new.display())).and_then(|()| {
        disc::check(&new).map_err(|e| format!("the base made doesn't read: {e}"))?;
        let t = Tables::load(&new, &[]).map_err(|e| format!("the base made doesn't read: {e}"))?;
        println!("{} skills, {} enemies, {} bosses", t.skills.len(), t.enemies.len(), t.bosses.len());
        std::fs::rename(&new, out).map_err(|e| format!("{}: {e}", out.display()))
    });
    if done.is_err() {
        let _ = std::fs::remove_file(&new);
    }
    done?;
    let size = std::fs::metadata(out).map_or(0, |m| m.len());
    println!("wrote {} ({:.1} MB, {} files): start the server with --base {}", out.display(), size as f64 / 1e6, made.len(), out.display());
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use imoq_data::{anims::KindAnims, events::Events, world};
    use imoq_world::boss;

    #[test]
    fn another_base_zip_is_never_written_over() {
        let d = std::env::temp_dir().join(format!("imoq_base_{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        let out = d.join("base.zip");
        std::fs::write(&out, b"the game's own").unwrap();
        assert!(run(Path::new("none.iso"), &out).unwrap_err().contains("isn't a server's base"));
        assert!(run(Path::new("none.iso"), &d.join("base")).unwrap_err().contains(".zip"));
        assert_eq!(std::fs::read(&out).unwrap(), b"the game's own");
        let _ = std::fs::remove_dir_all(&d);
    }

    /// The base made from a disc reads just as the whole one the game unpacks: with
    /// IMOQ_MMO_DISC=<Quarantine's .iso> and IMOQ_MMO_BASE=<a whole unpacked base>.
    #[test]
    fn a_made_base_reads_as_the_whole_one() {
        let (Some(disc), Some(whole)) = (std::env::var_os("IMOQ_MMO_DISC"), std::env::var_os("IMOQ_MMO_BASE")) else { return };
        let d = std::env::temp_dir().join(format!("imoq_made_{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        let out = d.join("base.zip");
        run(disc.as_ref(), &out).unwrap();
        let (whole, made) = (Path::new(&whole), out.as_path());
        let [mut a, mut b] = [whole, made].map(|p| Tables::load(p, &[]).unwrap());
        for id in 0..a.enemies.len() as i32 {
            assert_eq!(a.enemy_anims(id), b.enemy_anims(id), "enemy {id}");
        }
        // (a Japanese name reads differently: the server only asks whether there is one)
        for t in [&mut a, &mut b] {
            let monsters = t.enemies.iter_mut().flat_map(|e| [&mut e.skill.atc0, &mut e.skill.atc1, &mut e.skill.ski0, &mut e.skill.ski1]);
            for s in monsters.chain(&mut t.boss_skills) {
                for n in [&mut s.name, &mut s.filename].into_iter().flatten() {
                    if !n.is_ascii() {
                        *n = "(Japanese)".into();
                    }
                }
            }
        }
        assert_eq!(a.skills, b.skills);
        assert_eq!(a.enemies, b.enemies);
        assert_eq!(a.bosses, b.bosses);
        assert_eq!(a.boss_skills, b.boss_skills);
        assert!(a.equipment == b.equipment && a.items == b.items && a.level_up == b.level_up && a.races == b.races);
        let (w, m) = (&a.world, &b.world);
        assert!(w.words == m.words && w.event_areas == m.event_areas);
        assert_eq!((&w.event_area_alt71, &w.event_area_alt47), (&m.event_area_alt71, &m.event_area_alt47));
        assert!(w.enemy_lists == m.enemy_lists && w.boxes == m.boxes && w.time_ranks == m.time_ranks && w.room_lists == m.room_lists);
        assert!(w.objects == m.objects, "the fields' objects");
        assert!(w.dungeon_rooms == m.dungeon_rooms, "the dungeons' rooms");
        assert!(w.event_rooms == m.event_rooms, "the events' rooms");
        assert!(w.map_hits == m.map_hits, "the hand-made maps' hits");
        let (dw, dm) = ([whole.to_path_buf()], [made.to_path_buf()]);
        let [ew, em] = [&dw, &dm].map(|d| Events::load(d).unwrap());
        assert!(ew.0.scripts.len() > 100 && format!("{:?}", ew.0.scripts) == format!("{:?}", em.0.scripts) && em.1 .0.len() == ew.1 .0.len());
        // the bosses'
        let mut compared = 0;
        for (path, n) in boss::archives() {
            let (folder, archive) = path.split_once('/').unwrap();
            let names: Vec<&str> = n.notes.iter().map(|s| s.as_str()).collect();
            if !names.is_empty() {
                let x = KindAnims::load_boss(&dw, archive, &names);
                assert!(x.loaded > 0);
                assert_eq!(x, KindAnims::load_boss(&dm, archive, &names), "{path}");
                compared += x.loaded;
            }
            for dummy in &n.dummies {
                assert_eq!(world::dummy_pos(&dw, folder, archive, dummy), world::dummy_pos(&dm, folder, archive, dummy), "{path} {dummy}");
            }
            for (anim, object) in &n.tracks {
                let t = world::anim_track(&dw, folder, archive, anim, object);
                assert!(t.as_ref().is_some_and(|t| t.keys.len() > 1) && t == world::anim_track(&dm, folder, archive, anim, object), "{path} {anim}");
            }
        }
        println!("{compared} of the bosses' animations the same");
        assert_eq!(crate::content::of(whole, &[]).unwrap().fingerprints, crate::content::of(made, &[]).unwrap().fingerprints);
        let _ = std::fs::remove_dir_all(&d);
    }
}
