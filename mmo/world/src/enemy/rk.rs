//! Race 13 (enemyK.cpp: kinds 184-192).

use super::*;

impl Enemy {
    /// `ccEnemyK::ccEnemyK`: its model type by kind.
    pub(super) fn init_k(&mut self) {
        self.ene_type = match self.kind {
            185 | 186 => 1,
            187..=189 => 2,
            190..=192 => 3,
            _ => 0,
        };
    }

    /// `ccEnemyK::action`. (exclusive and note: weapon trails and dust only)
    pub(super) fn action_k(&mut self, view: &View, rng: &mut impl CcRand) {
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
                    0..=2 => self.act_follow(self.target_dirc, 0.1, 0.5 * max, 0.06, 1.0),
                    3 => self.act_follow(self.target_dirc, 0.01, 0.5 * max, 0.06, 1.0),
                    _ => {}
                }
            }
            3 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.0);
                }
            }
            1 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                    self.opt_flag0 = e_rand(rng) & 1;
                    self.opt_flag1 = e_rand(rng) & 1;
                }
                self.act_escape_any(view, rng);
            }
            4 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                self.act_follow(self.base_dirc, 0.06, 0.5 * max, 0.1, 1.0);
            }
            5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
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
                    if self.kind == 184 {
                        if self.atk_cnt == 0 {
                            self.mdirc = self.target_dirc;
                            self.dirc = self.mdirc;
                        }
                        if self.atk_cnt < 32 && self.target_dist > 200.0 {
                            self.act_follow(self.target_dirc, 0.08, 40.0, 0.3, 0.0);
                        } else {
                            self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                        }
                    } else {
                        self.act_follow(self.target_dirc, 0.125, 0.0, 0.3, 0.0);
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
