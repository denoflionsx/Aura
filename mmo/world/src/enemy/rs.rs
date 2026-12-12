//! Race 16 (enemyS.cpp: kinds 229-238).

use super::*;

impl Enemy {
    /// `ccEnemyS::ccEnemyS`: its model type by kind.
    pub(super) fn init_s(&mut self) {
        self.ene_type = match self.kind {
            230..=232 => 1,
            233..=235 => 2,
            236..=238 => 3,
            _ => 0,
        };
    }

    /// `ccEnemyS::action`.
    pub(super) fn action_s(&mut self, view: &View, rng: &mut impl CcRand) {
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
        self.move_es(view, rng);
        self.move_flag = if self.anm_num == 7 { 1 } else { 0 };
    }

    /// `ccEnemyS::moveES`.
    fn move_es(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 | 5 => {
                if self.target_flag {
                    let red = if self.act == 0 { 0.0 } else { 1.0 };
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, red);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                match self.ene_type {
                    0 | 1 => self.act_follow(self.target_dirc, 0.05, 0.5 * max, 0.06, 1.0),
                    3 => self.act_follow(self.target_dirc, 0.03, 0.5 * max, 0.03, 1.2),
                    2 => self.act_follow(self.target_dirc, 0.02, 0.5 * max, 0.02, 1.5),
                    _ => {}
                }
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.0);
                }
            }
            1 => match self.ene_type {
                0 | 1 | 3 => self.act_escape_any(view, rng),
                2 => self.act_escape(2, 0.3, view, rng),
                _ => {}
            },
            4 => self.act_follow(self.base_dirc, 0.06, 0.5 * max, 0.1, 1.0),
            6 => {
                // (its eneId 89 case is another race's kind: never here)
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                }
            }
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }
}
