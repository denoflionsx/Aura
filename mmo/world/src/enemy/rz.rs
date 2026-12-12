//! Race 21 (enemyz.cpp: kinds 288-302).

use super::*;

impl Enemy {
    /// `ccEnemyZ::ccEnemyZ`: its model type by kind.
    pub(super) fn init_z(&mut self) {
        self.ene_type = match self.kind {
            289..=291 => 1,
            292..=296 => 2,
            297..=302 => 3,
            _ => 0,
        };
    }

    /// `ccEnemyZ::action`.
    pub(super) fn action_z(&mut self, view: &View, rng: &mut impl CcRand) {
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
        self.move_ez(view, rng);
        self.move_flag = if self.anm_num == 7 { 1 } else { 0 };
    }

    /// `ccEnemyZ::moveEZ`.
    fn move_ez(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 => {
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
                self.act_follow(self.target_dirc, 0.01, 0.5 * max, 0.06, 1.0);
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.5);
                }
            }
            1 => self.act_escape_any(view, rng),
            4 => self.act_follow(self.base_dirc, 0.06, 0.5 * max, 0.1, 1.0),
            5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 1.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            6 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                }
            }
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }
}
