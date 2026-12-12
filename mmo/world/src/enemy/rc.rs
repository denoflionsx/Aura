//! Race 6 (enemyC.cpp: kinds 79-88).

use super::*;

impl Enemy {
    /// `ccEnemyC::ccEnemyC`: its model type by kind.
    pub(super) fn init_c(&mut self) {
        self.ene_type = match self.kind {
            80..=82 => 1,
            83..=85 => 2,
            86..=88 => 3,
            _ => 0,
        };
    }

    /// `ccEnemyC::action`.
    pub(super) fn action_c(&mut self, view: &View, rng: &mut impl CcRand) {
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
            0..=2 => self.move_ec(view, rng),
            3 => self.move_ecs(view, rng),
            _ => {}
        }
        self.move_flag = if self.anm_num == 7 { 1 } else { 0 };
    }

    /// `ccEnemyC::moveEC`.
    fn move_ec(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 | 6 => {
                if self.target_flag {
                    self.act_follow(self.target_dirc, 0.08, 0.0, 0.3, 0.0);
                } else if self.act == 0 {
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
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }

    /// `ccEnemyC::moveECS`: the car slides; it drifts to a stop (act 5).
    fn move_ecs(&mut self, view: &View, rng: &mut impl CcRand) {
        let max = self.max_spd;
        match self.act {
            0 => {
                if self.target_flag {
                    self.act_slide(self.target_dirc, 0.03, 0.0, 0.06, 0.0);
                }
            }
            2 => {
                if self.act_cnt & 0xF == 0 {
                    set_rad_disperse(&mut self.target_dirc, FRAC_PI_2, rng);
                }
                self.act_slide(self.target_dirc, 0.03, 0.5 * max, 0.06, 1.0);
            }
            3 => {
                if self.target_flag {
                    self.act_slide(self.target_dirc, 0.09, max, 0.28, 1.0);
                }
            }
            1 => self.act_escape(2, 1.8, view, rng),
            4 => self.act_slide(self.base_dirc, 0.06, 0.5 * max, 0.1, 1.0),
            5 => {
                if self.act_cnt == 0 {
                    let mut ldirc = 1.570_796_4f32;
                    ldirc *= self.speed / max;
                    self.opt_flag0 = e_rand(rng) & 1;
                    let base = if self.target_flag { self.target_dirc } else { self.dirc };
                    self.drift_angle = if self.opt_flag0 != 0 { base + ldirc } else { base - ldirc };
                    if self.drift_angle > 3.141_592_7 {
                        self.drift_angle -= 6.283_185_5;
                    }
                    if self.drift_angle < -3.141_592_7 {
                        self.drift_angle += 6.283_185_5;
                    }
                }
                let ldirc = self.drift_angle;
                self.act_move(self.dirc, 0.0, ldirc, 0.1, 0.0, 0.1, 0.0);
                if self.speed < 5.0 {
                    self.speed = 0.0;
                    self.act = 0;
                    self.act_cnt = 0;
                }
            }
            6 => {
                if self.target_flag {
                    self.act_slide(self.target_dirc, 0.24, 0.0, 0.3, 0.0);
                }
            }
            7 | 8 => set_dist(&mut self.speed, 0.0, 0.5),
            _ => {}
        }
    }
}
