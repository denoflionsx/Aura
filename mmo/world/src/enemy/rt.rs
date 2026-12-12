//! Race 17 (enemyT.cpp: kinds 239-244).

use super::*;

impl Enemy {
    /// `ccEnemyT::ccEnemyT`: its model type by kind.
    pub(super) fn init_t(&mut self) {
        self.ene_type = match self.kind {
            240..=244 => 1,
            _ => 0,
        };
    }

    /// Type 1 starts a walk with its rise (11), then walks (7).
    fn walk_t(&mut self) {
        match self.ene_type {
            0 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
            }
            1 => {
                if self.act_cnt == 0 && self.anm_num_old != 7 {
                    self.anm_num = 11;
                }
                if self.anm_num_old == 11 && self.anm_flag {
                    self.anm_num = 7;
                }
            }
            _ => {}
        }
    }

    /// `ccEnemyT::action`.
    pub(super) fn action_t(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 => {
                match self.ene_type {
                    0 => {
                        if self.act_cnt == 0 {
                            self.anm_num = 6;
                        }
                    }
                    1 => {
                        if self.act_cnt == 0 {
                            self.anm_num = if self.anm_num_old == 7 { 12 } else { 6 };
                        }
                        if self.anm_num_old == 12 && self.anm_flag {
                            self.anm_num = 6;
                        }
                    }
                    _ => {}
                }
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                } else {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            2 => {
                self.walk_t();
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                self.act_follow(self.target_dirc, 0.1, 0.5 * max, 0.06, 1.0);
            }
            3 => {
                self.walk_t();
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.0);
                }
            }
            1 => {
                self.walk_t();
                if self.ene_type == 1 && self.act_cnt > 48 {
                    self.act = 5;
                    self.act_cnt = 0;
                    return;
                }
                self.act_escape_any(view, rng);
            }
            4 => {
                self.walk_t();
                self.act_follow(self.base_dirc, 0.06, 0.5 * max, 0.1, 1.0);
            }
            5 => {
                if self.ene_type == 1 && self.act_cnt == 0 {
                    self.anm_num = 12;
                }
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
                    self.act_follow(self.target_dirc, 0.125, 0.0, 0.3, 0.0);
                }
            }
            7 => {
                if self.act_cnt == 0 {
                    self.anm_num = 8;
                    self.act_cnt = short(self.act_cnt + 1);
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
