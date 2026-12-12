//! How an enemy steps (docs/mmo-server.md, milestone 4d): `ccEnemy::moveEnemy` (enemy.cpp) with
//! `ccCharHit::CollisionDetection` (libhit.cpp): onto the ground, pushed off other bodies and
//! the objects' walls, up to six tries turning and slowing, then a ray along the step that stops
//! it at a wall.
//!
//! Angles here are the game's (`ccGetDirc`: 0 along -y, a step is (sin a, -cos a)), as the
//! enemy's own `mdirc` (the way it moves).

use crate::collide::Terrain;
use crate::enemy::Enemy;
use std::f32::consts::{FRAC_PI_2, PI};

/// A body others are pushed off (`ccCharHit`): an enemy (its table's type and width) or a
/// player (type 7; chartbl's width, 45 for most).
#[derive(Clone, Copy, Debug)]
pub struct Body {
    /// The enemy's id, or 0 for a player.
    pub enemy: u32,
    pub pos: [f32; 3],
    pub radius: f32,
    pub ty: i32,
}

/// A player's body (`ccSpcChar`: type 7; Kite's width).
pub const PLAYER_BODY_TYPE: i32 = 7;
pub const PLAYER_BODY_RADIUS: f32 = 45.0;

/// What a step meets.
#[derive(Clone, Copy, Debug, Default)]
pub struct Surroundings<'a> {
    pub terrain: Option<&'a Terrain>,
    pub bodies: &'a [Body],
}

/// The enemy masks (`bodyHit.mask2`, `ccLandHitCheck`'s): enemies' walls and floors.
const ENEMY_WALLS: u32 = 0x4000_0002;
const ENEMY_FLOORS: u32 = 0x2000_0002;

pub(crate) fn pi_limit(mut a: f32) -> f32 {
    if a > PI {
        a -= 2.0 * PI;
    }
    if a < -PI {
        a += 2.0 * PI;
    }
    a
}

/// `RAD2DEG`: to the game's 16-bit angle.
pub(crate) fn to_short(r: f32) -> i16 {
    (r * (32768.0 / PI)) as i32 as i16
}

/// `DEG2RAD`.
pub(crate) fn from_short(d: i16) -> f32 {
    d as f32 * (PI / 32768.0)
}

/// `ccGetDircChg` at a fixed tick: a share (16 / rate) of the turn from `nd` to `td`, at least
/// one unit, at most 0x6000.
fn dirc_chg(nd: i16, td: i16, param: i32) -> i16 {
    let mut d = td as i32 - nd as i32;
    if d == 0 {
        return 0;
    }
    d &= 0xFFFF;
    d <<= 4;
    let neg = d > 0x80000;
    if neg {
        d = 0x100000 - d;
    }
    let div = param & 0xFFFF;
    d = if div != 0 { d / div } else { d };
    if d == 0 {
        d = 1;
    }
    d = d.min(0x6000);
    (if neg { -d } else { d }) as i16
}

/// `ccSetDirc`: `nd` turned toward `td` by that share.
pub(crate) fn set_dirc(nd: f32, td: f32, param: i32) -> f32 {
    let d0 = to_short(nd);
    from_short(d0.wrapping_add(dirc_chg(d0, to_short(td), param)))
}

/// `ccGetDircChgF`.
fn dirc_chg_f(nd: f32, td: f32, param: i32) -> f32 {
    from_short(dirc_chg(to_short(nd), to_short(td), param))
}

/// `ccGetDirc`: the game's angle from one point to another.
pub(crate) fn dirc(from: [f32; 3], to: [f32; 3]) -> f32 {
    pi_limit(FRAC_PI_2 + (to[1] - from[1]).atan2(to[0] - from[0]))
}

/// `CollisionDetection` at `pos`: 0 nothing, 1 bodies, 2 walls, 3 both, and the push.
fn collision(me: u32, pos: [f32; 3], radius: f32, height: f32, s: &Surroundings) -> (i32, [f32; 3]) {
    let mut result = 0;
    let mut off = [0.0f32; 3];
    for b in s.bodies {
        // (an enemy's mask takes every type but 0)
        if b.enemy == me || b.ty == 0 {
            continue;
        }
        let mut t = [pos[0] - b.pos[0], pos[1] - b.pos[1], pos[2] - b.pos[2]];
        let dist = (t[0] * t[0] + t[1] * t[1] + t[2] * t[2]).sqrt();
        let sink = b.radius + radius - dist;
        if sink >= 0.0 {
            if t == [0.0; 3] {
                t[0] = 1.0;
            }
            let l = (t[0] * t[0] + t[1] * t[1] + t[2] * t[2]).sqrt();
            for k in 0..3 {
                off[k] += t[k] / l * sink;
            }
            result = 1;
        }
    }
    if let Some(terrain) = s.terrain {
        if let Some(push) = terrain.sphere([pos[0], pos[1], pos[2] + height], radius, ENEMY_WALLS) {
            off[0] += push[0];
            off[1] += push[1];
            result += 2;
        }
    }
    (result, off)
}

impl Enemy {
    /// `moveEnemy`: one step along its heading at its speed.
    pub fn step_move(&mut self, s: &Surroundings, rng: &mut impl crate::rng::CcRand) {
        let base = &self.table.param.base;
        let (width, height) = (base.width, base.height);
        let land = |p: [f32; 3]| s.terrain.map_or(p[2], |t| t.land(p, ENEMY_FLOORS));
        let mdirc = self.mdirc;
        let mut radius = width;
        let mut body_h = height / 2.0;
        let mut correct = 128;
        let over = self.speed / 30.0;
        if over > 1.0 {
            radius = (radius * (0.6 + over)).min(600.0);
            correct = 32;
        }
        let mut ss = self.speed;
        let mut ff = mdirc;
        let mut mm = 0.0f32;
        let mut lpos = self.pos;
        let mut result = 0;
        let mut retry = 0;
        while retry < 6 {
            let mvec = [ss * ff.sin(), -(ss * ff.cos()), 0.0];
            lpos = [self.pos[0] + mvec[0], self.pos[1] + mvec[1], self.pos[2]];
            // (a flier's height is above its ground: `zoffs`)
            lpos[2] -= self.zoffs;
            lpos[2] = self.zoffs + land(lpos);
            let (r, off) = collision(self.id, lpos, radius, body_h, s);
            result = r;
            if r == 0 {
                break;
            }
            let pushed = [self.pos[0] + mvec[0] + off[0], self.pos[1] + mvec[1] + off[1], self.pos[2] + off[2]];
            mm = dirc(self.pos, pushed);
            ff = set_dirc(ff, mm, correct);
            ss *= 1.0 - 0.0005 * width;
            if retry == 4 && radius > 200.0 {
                radius = 200.0;
                ff = set_dirc(ff, mdirc, correct >> 1);
                ss *= 2.0;
                correct >>= 2;
            } else {
                radius *= 0.9;
            }
            if height >= 300.0 {
                body_h *= 0.9;
            }
            retry += 1;
        }
        // a wall along the step at half its height stops it
        let hp1 = lpos;
        let half = height / 2.0;
        let blocked = s.terrain.is_some_and(|t| t.line([self.pos[0], self.pos[1], self.pos[2] + half], [hp1[0], hp1[1], hp1[2] + half], ENEMY_WALLS).is_some());
        let mut mvec = if blocked { [0.0; 3] } else { [hp1[0] - self.pos[0], hp1[1] - self.pos[1], hp1[2] - self.pos[2]] };
        let mut to = [self.pos[0] + mvec[0], self.pos[1] + mvec[1], self.pos[2] + mvec[2]];
        if retry > 0 {
            if result > 1 {
                self.speed += (0.0 - self.speed) * 0.1;
                mvec = [mvec[0] * 0.5, mvec[1] * 0.5, mvec[2] * 0.5];
                to = [to[0] - mvec[0], to[1] - mvec[1], to[2] - mvec[2]];
            }
            // it turns the way it slid
            let lcc = dirc_chg_f(ff, mm, correct);
            let mut lcd = 0.1308997 * retry as f32;
            if lcc < 0.0 {
                lcd = -lcd;
            }
            let max = self.max_spd;
            lcd *= if max > 0.0 { (self.speed / max).min(1.0) } else { 1.0 };
            lcd *= 1.0 + 0.05 * self.hit_cnt as f32;
            let (rate_a, rate_b) = match self.table.entry.esize {
                4 => (correct >> 2, correct),
                3 => (correct >> 1, correct << 1),
                _ => (correct << 2, correct << 4),
            };
            let lcd = pi_limit(mdirc + lcd);
            if self.speed != 0.0 {
                let mut d = set_dirc(mdirc, ff, rate_a);
                d = set_dirc(d, lcd, rate_b);
                self.mdirc = d;
            }
            self.hit_cnt += 1;
            // (it slows the more it meets: maxSpd's hitSpd)
            for _ in 0..retry {
                self.hit_spd += (0.8 - self.hit_spd) * 0.06;
            }
        } else {
            self.hit_cnt = 0;
            self.opt_flag1 = rng.cc_rand() & 1;
            self.hit_spd += (1.0 - self.hit_spd) * 0.06;
        }
        self.pos = to;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn turns_are_the_games() {
        // a quarter of 16/128 of a quarter turn
        let a = set_dirc(0.0, FRAC_PI_2, 128);
        assert!((a - FRAC_PI_2 / 8.0).abs() < 0.001, "{a}");
        // half the gap (16/32), the short way round through pi
        let b = set_dirc(3.0, -3.0, 32);
        assert!(b.abs() > 3.1, "{b}");
        // 16 / 16: the whole gap
        assert!((set_dirc(3.0, -3.0, 16) + 3.0).abs() < 0.001);
        assert_eq!(dirc([0.0; 3], [0.0, -1.0, 0.0]), 0.0);
    }
}
