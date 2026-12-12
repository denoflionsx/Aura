//! Race 20 (enemyW.cpp: kinds 279-287). Types 0 and 1 hover: their zoffs and radCnt are set
//! in action (its exclusive only drives the weapon and dust: visual).

use super::*;

impl Enemy {
    /// `ccEnemyW::ccEnemyW`: its model type by kind.
    pub(super) fn init_w(&mut self) {
        self.ene_type = match self.kind {
            280 | 281 => 1,
            282..=284 => 2,
            285..=287 => 3,
            _ => 0,
        };
    }

    /// `ccEnemyW::action`.
    pub(super) fn action_w(&mut self, view: &View, rng: &mut impl CcRand) {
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
                    set_rad_disperse(&mut self.target_dirc, PI, rng);
                }
                self.act_follow(self.target_dirc, 0.004, 0.5 * max, 0.06, 1.0);
            }
            3 => {
                if self.act_cnt == 0 {
                    self.act_cnt = short(self.act_cnt + 1);
                    self.anm_num = 7;
                }
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.02, max, 0.02, 1.0);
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
                self.act_follow(self.base_dirc, 0.06, 0.8 * max, 0.1, 1.0);
            }
            5 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 1.0);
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
                    if matches!(self.ene_type, 0 | 1) && self.atk_num == 0 {
                        self.act_follow(self.target_dirc, 0.08, 1.2 * max, 0.2, 1.0);
                    } else {
                        self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                    }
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

        if matches!(self.ene_type, 0 | 1) {
            match self.act {
                6 => {
                    if self.atk_num == 0 {
                        self.rad_cnt = from_short(to_short(self.rad_cnt).wrapping_add(291));
                    }
                }
                8 | 9 => set_dist(&mut self.zoffs, 0.0, 0.1),
                _ => {
                    self.rad_cnt = from_short(to_short(self.rad_cnt).wrapping_add(584));
                    self.zoffs = 100.0 + 60.0 * self.rad_cnt.sin();
                }
            }
        }

        self.move_flag = if self.anm_num == 7 { 1 } else { 0 };
    }
}
