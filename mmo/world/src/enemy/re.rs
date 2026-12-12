//! Race 8 (enemyE.cpp: kinds 104-115).

use super::*;

impl Enemy {
    /// `ccEnemyE::ccEnemyE`: its model type by kind.
    pub(super) fn init_e(&mut self) {
        self.ene_type = match self.kind {
            105..=107 => 1,
            108..=112 => 2,
            113..=115 => 3,
            _ => 0,
        };
    }

    /// `ccEnemyE::action`. (exclusive and note: weapon trails and dust only)
    pub(super) fn action_e(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 => {
                if self.act_cnt == 0 {
                    self.anm_num = 6;
                }
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                match self.ene_type {
                    0 => self.act_follow(self.target_dirc, 0.05, 0.5 * max, 0.03, 1.0),
                    1 => self.act_follow(self.target_dirc, 0.02, 0.5 * max, 0.03, 1.0),
                    2 | 3 => self.act_follow(self.target_dirc, 0.005, 0.5 * max, 0.03, 0.5),
                    _ => {}
                }
            }
            3 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.5);
                }
            }
            1 => match self.ene_type {
                0 | 1 | 3 => self.act_escape_any(view, rng),
                2 => {
                    if self.act_cnt == 0 {
                        self.opt_flag0 = e_rand(rng) & 1;
                    }
                    match self.opt_flag0 {
                        0 => self.act_escape(1, 0.5, view, rng),
                        1 => self.act_escape(2, 0.5, view, rng),
                        _ => {}
                    }
                }
                _ => {}
            },
            4 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                self.act_follow(self.base_dirc, 0.01, 0.6 * max, 0.06, 0.0);
            }
            5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.2, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.2);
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
                if self.target_flag {
                    if self.ene_type == 0 {
                        if self.atk_cnt < 32 && self.target_dist > 200.0 {
                            self.act_follow(self.target_dirc, 0.125, 40.0, 0.1, 0.0);
                        } else {
                            self.act_follow(self.target_dirc, 0.125, 0.0, 0.3, 0.0);
                        }
                    } else {
                        self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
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
                set_dist(&mut self.speed, 0.0, 0.5);
            }
            8 => {
                if self.act_cnt == 0 {
                    self.anm_num = 10;
                    self.speed = 0.0;
                }
            }
            _ => {}
        }
        self.move_flag = if self.anm_num == 7 { 1 } else { 0 };
    }
}
