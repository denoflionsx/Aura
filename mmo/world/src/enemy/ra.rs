//! Race 4 (enemyA.cpp: kinds 48-65).

use super::*;

impl Enemy {
    /// `ccEnemyA::ccEnemyA`: its model type by kind.
    pub(super) fn init_a(&mut self) {
        self.ene_type = match self.kind {
            49..=51 => 1,
            52..=55 => 2,
            56..=60 => 3,
            61..=65 => 4,
            _ => 0,
        };
        self.anm_flag = true;
    }

    /// `ccEnemyA::action`.
    pub(super) fn action_a(&mut self, view: &View, rng: &mut impl CcRand) {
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
                    set_rad_disperse(&mut self.target_dirc, 0.785_398_2, rng);
                }
                self.act_follow(self.target_dirc, 0.01, 0.6 * max, 0.06, 1.0);
            }
            3 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.5);
                }
            }
            1 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                    self.opt_flag0 = e_rand(rng) & 1;
                    self.opt_flag1 = e_rand(rng) & 1;
                }
                if self.ene_type == 0 {
                    self.act_escape_any(view, rng);
                } else {
                    let (le, ls) = match self.ene_type {
                        1 => (if self.opt_flag0 == 0 { 0 } else { 2 }, 0.8),
                        2 => (if self.opt_flag0 == 0 { 0 } else { 2 }, 0.6),
                        3 => (if self.opt_flag0 == 0 { 1 } else { 2 }, 0.8),
                        4 => (1, 1.0),
                        _ => (0, 0.0),
                    };
                    self.act_escape(le, ls, view, rng);
                }
            }
            4 => {
                if self.act_cnt == 0 {
                    self.anm_num = 7;
                }
                self.act_follow(self.base_dirc, 0.01, 0.6 * max, 0.06, 0.0);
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
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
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
