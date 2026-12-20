//! The QR code of an authenticator app's set-up link (the panel's "Set up your login"). One kind is
//! enough: version 6 (41 modules a side), error correction L, bytes, up to MOST of them.

const SIDE: usize = 41;
/// Two blocks of DATA bytes, CHECK more for each.
const DATA: usize = 68;
const CHECK: usize = 18;
pub const MOST: usize = DATA * 2 - 2;

/// The product in GF(256) with QR's polynomial.
fn times(mut a: u8, mut b: u8) -> u8 {
    let mut r = 0;
    while b != 0 {
        if b & 1 != 0 {
            r ^= a;
        }
        a = a << 1 ^ if a & 0x80 != 0 { 0x1D } else { 0 };
        b >>= 1;
    }
    r
}

/// A block's `n` Reed-Solomon bytes.
fn check(data: &[u8], n: usize) -> Vec<u8> {
    let mut by = vec![0u8; n]; // the generator, without its leading 1
    by[n - 1] = 1;
    let mut root = 1;
    for _ in 0..n {
        for i in 0..n {
            by[i] = times(by[i], root) ^ by.get(i + 1).copied().unwrap_or(0);
        }
        root = times(root, 2);
    }
    let mut rest = vec![0u8; n];
    for d in data {
        let f = d ^ rest.remove(0);
        rest.push(0);
        for (r, b) in rest.iter_mut().zip(&by) {
            *r ^= times(*b, f);
        }
    }
    rest
}

/// The 15 format bits for error correction L and a mask.
fn format(mask: u32) -> u32 {
    let d = 1 << 3 | mask;
    let rest = (0..10).fold(d, |r, _| r << 1 ^ (r >> 9) * 0x537);
    (d << 10 | rest) ^ 0x5412
}

/// The code's rows, a '1' for each dark module, without the light margin of 4 it needs around it.
/// None: the text is too long.
pub fn rows(text: &str) -> Option<Vec<String>> {
    if text.len() > MOST {
        return None;
    }
    // bytes (4), how many, the text, an end and filling: all half a byte along
    let mut half = vec![4, text.len() as u8 >> 4, text.len() as u8 & 15];
    half.extend(text.bytes().flat_map(|b| [b >> 4, b & 15]));
    half.push(0);
    let mut data: Vec<u8> = half.chunks(2).map(|c| c[0] << 4 | c[1]).collect();
    let room = DATA * 2 - data.len();
    data.extend([0xEC, 0x11].iter().cycle().take(room));
    let (a, b) = data.split_at(DATA);
    let (ca, cb) = (check(a, CHECK), check(b, CHECK));
    let all: Vec<u8> = a.iter().zip(b).chain(ca.iter().zip(&cb)).flat_map(|(x, y)| [*x, *y]).collect();

    // dark or light, and whether it's one of the fixed patterns'
    let mut at = [[(false, false); SIDE]; SIDE]; // [y][x]
    for i in 0..SIDE {
        at[6][i] = (i % 2 == 0, true);
        at[i][6] = (i % 2 == 0, true);
    }
    let far = SIDE as i32 - 4;
    for (cx, cy, size) in [(3, 3, 4), (far, 3, 4), (3, far, 4), (34, 34, 2i32)] {
        for dy in -size..=size {
            for dx in -size..=size {
                let (x, y, ring) = (cx + dx, cy + dy, dx.abs().max(dy.abs()));
                if (0..SIDE as i32).contains(&x) && (0..SIDE as i32).contains(&y) {
                    at[y as usize][x as usize] = (if size == 4 { ring != 2 && ring != 4 } else { ring != 1 }, true);
                }
            }
        }
    }
    let mask = 0; // (x + y even: the text is mostly a random key, so no mask leaves it less even)
    let f = format(mask);
    for i in 0..15 {
        let dark = (f >> i & 1 != 0, true);
        let (x, y) = match i {
            0..=5 => (8, i),
            6 | 7 => (8, i + 1),
            8 => (7, 8),
            _ => (14 - i, 8),
        };
        at[y][x] = dark;
        if i < 8 {
            at[8][SIDE - 1 - i] = dark;
        } else {
            at[SIDE - 15 + i][8] = dark;
        }
    }
    at[SIDE - 8][8] = (true, true);

    // the bytes, in columns two wide from the right, up and down by turns
    let mut bits = all.iter().flat_map(|b| (0..8).rev().map(move |i| b >> i & 1 != 0));
    let (mut right, mut up) = (SIDE - 1, true);
    loop {
        for n in 0..SIDE {
            let y = if up { SIDE - 1 - n } else { n };
            for x in [right, right - 1] {
                if !at[y][x].1 {
                    at[y][x].0 = bits.next().unwrap_or(false) != ((x + y) % 2 == 0);
                }
            }
        }
        if right < 3 {
            break;
        }
        right -= if right == 8 { 3 } else { 2 }; // (past the timing column)
        up = !up;
    }
    Some(at.iter().map(|row| row.iter().map(|m| if m.0 { '1' } else { '0' }).collect()).collect())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn check_and_format_bits_are_the_standards() {
        let hello = [32, 91, 11, 120, 209, 114, 220, 77, 67, 64, 236, 17, 236, 17, 236, 17]; // (HELLO WORLD, 1-M)
        assert_eq!(check(&hello, 10), [196, 35, 39, 119, 235, 215, 231, 226, 93, 23]);
        assert_eq!((format(0), format(4)), (0b111011111000100, 0b110011000101111));
    }

    #[test]
    fn a_code_reads_back() {
        let link = format!("otpauth://totp/Aura%20server:{}?secret={}&issuer=Aura%20server", "N".repeat(24), "A7".repeat(16));
        let rows = rows(&link).unwrap();
        assert!(rows.len() == SIDE && rows.iter().all(|r| r.len() == SIDE) && super::rows(&"x".repeat(MOST + 1)).is_none() && super::rows(&"x".repeat(MOST)).is_some());
        let dark = |x: usize, y: usize| rows[y].as_bytes()[x] == b'1';
        // its fixed modules: 3 finders with a light edge, 2 timing lines, 1 alignment, 2 x 15 format and a dark one
        let fixed = |x: usize, y: usize| (x < 9 && y < 9) || (x > 32 && y < 9) || (x < 9 && y > 32) || x == 6 || y == 6 || (x.abs_diff(34) < 3 && y.abs_diff(34) < 3);
        let mut bits = Vec::new();
        for n in 0..20 {
            let right = if n < 17 { 40 - n * 2 } else { 39 - n * 2 };
            for i in 0..SIDE {
                let y = if n % 2 == 0 { 40 - i } else { i };
                bits.extend([right, right - 1].into_iter().filter(|&x| !fixed(x, y)).map(|x| dark(x, y) != ((x + y) % 2 == 0)));
            }
        }
        assert_eq!(bits.len(), 172 * 8 + 7);
        let bytes: Vec<u8> = bits.chunks_exact(8).map(|c| c.iter().fold(0, |n, &b| n << 1 | b as u8)).collect();
        let block = |k: usize| -> Vec<u8> { bytes.iter().skip(k).step_by(2).copied().collect() };
        for k in 0..2 {
            assert_eq!(block(k).len(), DATA + CHECK);
            assert_eq!(check(&block(k)[..DATA], CHECK), block(k)[DATA..]);
        }
        let data = [&block(0)[..DATA], &block(1)[..DATA]].concat();
        let half: Vec<u8> = data.iter().flat_map(|b| [b >> 4, b & 15]).collect();
        assert_eq!((half[0], (half[1] << 4 | half[2]) as usize), (4, link.len()));
        let text: Vec<u8> = half[3..3 + link.len() * 2].chunks(2).map(|c| c[0] << 4 | c[1]).collect();
        assert_eq!(text, link.as_bytes());
    }
}
