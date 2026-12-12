//! The server's random numbers: draws shaped like the game's `rand()` (0 to 2^31-1), from a
//! xorshift generator. The server needn't match any platform's C library: the oracle checks the
//! rules on recorded draws, and a server only needs its draws fair.

use imoq_rules::Draws;

#[derive(Clone, Debug)]
pub struct Rng(u64);

impl Rng {
    pub fn new(seed: u64) -> Rng {
        Rng(seed.wrapping_mul(0x9E37_79B9_7F4A_7C15) | 1)
    }

    pub fn next_u64(&mut self) -> u64 {
        // xorshift64*
        let mut x = self.0;
        x ^= x >> 12;
        x ^= x << 25;
        x ^= x >> 27;
        self.0 = x;
        x.wrapping_mul(0x2545_F491_4F6C_DD1D)
    }

    /// 0.0 to 1.0 (exclusive).
    pub fn unit(&mut self) -> f32 {
        (self.next_u64() >> 40) as f32 / (1u64 << 24) as f32
    }

    pub fn coin(&mut self) -> bool {
        self.next_u64() >> 63 == 1
    }
}

/// The game's `ccRand()`: a 32-bit draw as an int (negative half the time; the enemy AI's
/// draws). The game's is a Mersenne twister shared by everything it runs; a server's need only
/// be as fair, and the oracle replays the game's own.
pub trait CcRand {
    fn cc_rand(&mut self) -> i32;

    /// `ccRandS`, the game's other generator (one global 16-bit state shared by everything; only
    /// race G's gold carriers draw it for enemies, when they come in). The server's comes from
    /// this stream: its state can't be the game's.
    fn cc_rand_s(&mut self) -> i16 {
        (self.cc_rand() >> 8) as i16
    }

    /// `ccCheckConditionSkillSuccess` for a player of these tolerances: whether condition spell
    /// `sid` would take (a body or spirit of 1000 always resists; below that, a roll of libc
    /// `rand()`, which the server takes from this stream).
    fn cond_success(&mut self, sid: i32, body: i32, spirit: i32) -> bool {
        let mut ok = true;
        let resist = |tol: i32, r: &mut Self| tol >= 1000 || tol > (r.cc_rand() & 0x7FFF_FFFF) % 1000 + 100;
        if (156..=158).contains(&sid) || (163..=165).contains(&sid) || (169..=173).contains(&sid) || sid == 174 {
            if resist(body, self) {
                ok = false;
            }
        }
        if (159..=162).contains(&sid) || (166..=167).contains(&sid) || sid == 168 {
            if resist(spirit, self) {
                ok = false;
            }
        }
        ok
    }
}

impl CcRand for Rng {
    fn cc_rand(&mut self) -> i32 {
        (self.next_u64() >> 32) as u32 as i32
    }
}

/// Recorded draws, replayed in order (then zeros, counted as overrun).
#[derive(Clone, Debug, Default)]
pub struct Replay {
    pub draws: Vec<i32>,
    pub next: usize,
    pub overrun: usize,
    /// `ccCheckConditionSkillSuccess`'s recorded answers, in order (true once they run out).
    pub cond: Vec<bool>,
    pub cond_next: usize,
}

impl CcRand for Replay {
    fn cc_rand(&mut self) -> i32 {
        match self.draws.get(self.next) {
            Some(&d) => {
                self.next += 1;
                d
            }
            None => {
                self.overrun += 1;
                0
            }
        }
    }

    fn cond_success(&mut self, _sid: i32, _body: i32, _spirit: i32) -> bool {
        let ok = self.cond.get(self.cond_next).copied().unwrap_or(true);
        self.cond_next += 1;
        ok
    }
}

impl Draws for Rng {
    fn draw(&mut self) -> i32 {
        (self.next_u64() >> 33) as i32
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn draws_are_non_negative_and_spread() {
        let mut r = Rng::new(7);
        let mut buckets = [0; 10];
        for _ in 0..10000 {
            let d = r.draw();
            assert!(d >= 0);
            buckets[(d % 10) as usize] += 1;
        }
        assert!(buckets.iter().all(|&n| n > 800 && n < 1200), "{buckets:?}");
    }
}
