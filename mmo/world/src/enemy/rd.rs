//! Race 7 (enemyD.cpp: kinds 89-103).

use super::*;

impl Enemy {
    /// `ccEnemyD::ccEnemyD`: its model type by kind.
    pub(super) fn init_d(&mut self) {
        self.ene_type = match self.kind {
            90..=92 => 1,
            93..=96 => 2,
            97..=99 => 3,
            100..=103 => 4,
            _ => 0,
        };
    }

    /// `ccEnemyD::action`, and `exclusive`'s height for type 3 (sinking when down). The game
    /// runs `exclusive` after the step; here it runs at the action's end (the act it reads is
    /// the same; the step sees the new height a frame early).
    pub(super) fn action_d(&mut self, view: &View, rng: &mut impl CcRand) {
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
            2 | 4 => self.move_edd(view, rng),
            _ => self.move_ed(view, rng),
        }
        self.move_flag = if self.anm_num == 7 {
            1
        } else if self.ene_type == 0 && self.anm_num == 0 {
            2
        } else {
            0
        };
    }

    /// `ccEnemyD::exclusive`, after the step: type 3 sinks into the ground while it's down.
    pub(super) fn exclusive_d(&mut self) {
        if self.ene_type == 3 {
            match self.act {
                8 | 9 => set_dist(&mut self.zoffs, -50.0, 0.08),
                _ => set_dist(&mut self.zoffs, 0.0, 0.2),
            }
        }
    }

    /// `ccEnemyD::moveED`.
    fn move_ed(&mut self, view: &View, rng: &mut impl CcRand) {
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
                    self.act_follow(self.target_dirc, 0.03, max, 0.02, 1.0);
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
                    if self.kind == 89 && self.atk_cnt < 48 && self.target_dist > 200.0 {
                        self.act_follow(self.target_dirc, 0.08, 30.0, 0.3, 0.0);
                    } else {
                        self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                    }
                }
            }
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }

    /// `ccEnemyD::moveEDD`.
    fn move_edd(&mut self, view: &View, rng: &mut impl CcRand) {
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
                self.act_follow(self.target_dirc, 0.004, 0.6 * max, 0.2, 1.0);
            }
            3 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.0625, max, 0.3, 1.0);
                }
            }
            1 => {
                if self.act_cnt == 0 {
                    self.opt_flag0 = e_rand(rng) & 1;
                }
                let esc = if self.opt_flag0 == 0 { 2 } else { 1 };
                self.act_escape(esc, 0.8, view, rng);
            }
            4 => self.act_follow(self.base_dirc, 0.04, 0.6 * max, 0.3, 1.0),
            5 | 6 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.125, 0.0, 0.3, 0.0);
                } else if self.act == 5 {
                    set_dist(&mut self.speed, 0.0, 0.3);
                }
            }
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }
}
