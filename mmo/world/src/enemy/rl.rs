//! Race 14 (enemyL.cpp: kinds 193-217): snakoids, wyrms and dragons, and the four of type 3
//! (203-206, event areas only) whose spells change while they fight (`setExtendSkill`). Their
//! breath, lights and colour are the players' games' to show: the breath never hits.

use super::*;

/// The spells types 1-3 pick from (`elgSkillTbl`).
const ELG_SKILLS: [[i32; 8]; 3] = [
    [0xC4, 0xC8, 0xCC, 0xD0, 0x104, 0x108, 0x10C, 0x110],
    [0xF4, 0xF8, 0xFC, 0x100, 0xD4, 0xD8, 0xDC, 0xE0],
    [0xE4, 0xE8, 0xEC, 0xF0, 0x114, 0x118, 0x11C, 0x120],
];

impl Enemy {
    /// `ccEnemyL::ccEnemyL`: its model type; type 3's skill list built as if it knew spell 1
    /// (`initELG`), with SP 999.
    pub(super) fn init_l(&mut self, tables: &imoq_data::Tables) {
        self.ene_type = match self.kind {
            194..=196 => 1,
            197..=202 => 2,
            203..=206 => 3,
            207..=217 => 4,
            _ => 0,
        };
        if self.ene_type == 3 {
            let (m0, m1) = (self.table.skill.mag0, self.table.skill.mag1);
            self.table.skill.mag0 = 1;
            self.table.skill.mag1 = 1;
            self.init_skill_list(tables);
            self.table.skill.mag0 = m0;
            self.table.skill.mag1 = m1;
            self.table.param.max_sp = 999;
        }
    }

    /// `elgType`: which of type 3 it is.
    fn elg_type(&self) -> i32 {
        self.kind - 203
    }

    /// `ccEnemyL::action`.
    pub(super) fn action_l(&mut self, view: &View, rng: &mut impl CcRand) {
        match self.act {
            0 => {
                if self.act_cnt == 0 {
                    self.anm_num = 6;
                }
            }
            1..=4 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
            }
            6 => {
                if self.act_cnt == 0 {
                    self.atk_cnt = 0;
                } else {
                    self.atk_cnt = short(self.atk_cnt + 1);
                    if self.anm_flag {
                        self.action_flag = true;
                    }
                }
            }
            7 => {
                if self.act_cnt == 0 {
                    self.anm_num = (e_rand(rng) & 1) + 8;
                }
                if self.anm_flag {
                    self.action_flag = true;
                }
            }
            8 => {
                if self.act_cnt == 0 {
                    self.anm_num = 10;
                    self.speed = 0.0;
                }
            }
            _ => {}
        }
        match self.ene_type {
            2 | 4 => self.move_el2(view, rng),
            3 => self.move_elg(view, rng),
            _ => self.move_el(view, rng),
        }
        self.move_flag = if self.anm_num == 7 { 1 } else { 0 };
    }

    /// `moveEL` (types 0 and 1).
    fn move_el(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 | 5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                self.act_follow(self.target_dirc, 0.02, 0.5 * max, 0.03, 1.0);
                set_rad(&mut self.dirc, self.mdirc, 0.05);
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.0);
                }
            }
            1 => self.act_escape_any(view, rng),
            4 => self.act_follow(self.base_dirc, 0.03, 0.6 * max, 0.3, 1.0),
            6 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                }
            }
            7 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }

    /// `moveEL2` (wyrms and dragons, types 2 and 4).
    fn move_el2(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 | 5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, 0.785_398_2, rng);
                }
                self.act_follow(self.target_dirc, 0.01, 0.5 * max, 0.06, 1.0);
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.5);
                }
            }
            1 => self.act_escape(1, 0.3, view, rng),
            4 => self.act_follow(self.base_dirc, 0.01, 0.5 * max, 0.06, 0.0),
            // (its breath, atkNum 4, steers the same as the rest)
            6 => self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0),
            7 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }

    /// `moveELG` (type 3).
    fn move_elg(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 | 5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.02, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, 0.785_398_2, rng);
                }
                self.act_follow(self.target_dirc, 0.01, 0.5 * max, 0.06, 1.0);
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.02, max, 0.02, 1.5);
                }
            }
            1 => self.act_escape(1, 0.3, view, rng),
            4 => self.act_follow(self.base_dirc, 0.02, 0.5 * max, 0.06, 0.0),
            6 => self.act_follow(self.target_dirc, 0.04, 0.0, 0.3, 0.0),
            7 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }

    /// `exclELG`'s `setExtendSkill`, once a frame after the animation: type 3 picks new spells
    /// while it isn't attacking, and its SP is full again. (The game does it only while the
    /// enemy is drawn; the server as if always.)
    pub(super) fn exclusive_l(&mut self, tables: &imoq_data::Tables, rng: &mut impl CcRand) {
        if self.ene_type != 3 || self.act == 6 {
            return;
        }
        let elg = self.elg_type();
        for i in 0..self.skills.len() {
            if !matches!(self.skills[i].atk_id, 2 | 3) {
                continue;
            }
            let (lsid, lspp) = match elg {
                0 => {
                    let mut lsid = (e_rand(rng) % 304).abs();
                    if lsid < 150 {
                        lsid += 150;
                    }
                    if lsid > 294 {
                        lsid -= 9;
                    }
                    if lsid == 152 || lsid == 155 || ((163..=192).contains(&lsid) && lsid != 177) {
                        lsid = (e_rand(rng) % 102).abs() + 193;
                    }
                    let lspp = tables.skill(lsid).cloned();
                    // (a first-level spell gives way to the next id, keeping the first's
                    // parameters: the game's)
                    if lsid >= 193 && lspp.as_ref().is_some_and(|p| p.level == 1) {
                        lsid += 1;
                    }
                    (lsid, lspp)
                }
                1..=3 => {
                    let k = (e_rand(rng) % 8).unsigned_abs() as usize;
                    let lsid = ELG_SKILLS[(elg - 1) as usize][k];
                    (lsid, tables.skill(lsid).cloned())
                }
                _ => (0, None),
            };
            self.skills[i].ski_id = lsid;
            self.skills[i].param = lspp.unwrap_or_default();
            self.set_skill_rate();
        }
        self.sp = 999;
    }
}
