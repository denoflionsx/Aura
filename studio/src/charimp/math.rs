//! Small vector and matrix helpers for the character importer: 4x4 matrices row-major with
//! column vectors (`v' = M v`), as glTF's are once transposed from its column-major arrays.

pub type V3 = [f64; 3];
pub type M4 = [f64; 16];

pub fn add(a: V3, b: V3) -> V3 {
    [a[0] + b[0], a[1] + b[1], a[2] + b[2]]
}
pub fn sub(a: V3, b: V3) -> V3 {
    [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
}
pub fn scale(a: V3, s: f64) -> V3 {
    [a[0] * s, a[1] * s, a[2] * s]
}
pub fn dot(a: V3, b: V3) -> f64 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}
pub fn cross(a: V3, b: V3) -> V3 {
    [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
}
pub fn len(a: V3) -> f64 {
    dot(a, a).sqrt()
}
pub fn norm(a: V3) -> V3 {
    let l = len(a);
    if l > 1e-12 {
        scale(a, 1.0 / l)
    } else {
        [0.0, 0.0, 0.0]
    }
}

pub fn ident() -> M4 {
    [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]
}

pub fn mul(a: &M4, b: &M4) -> M4 {
    let mut o = [0.0; 16];
    for r in 0..4 {
        for c in 0..4 {
            o[r * 4 + c] = (0..4).map(|k| a[r * 4 + k] * b[k * 4 + c]).sum();
        }
    }
    o
}

pub fn point(m: &M4, v: V3) -> V3 {
    [
        m[0] * v[0] + m[1] * v[1] + m[2] * v[2] + m[3],
        m[4] * v[0] + m[5] * v[1] + m[6] * v[2] + m[7],
        m[8] * v[0] + m[9] * v[1] + m[10] * v[2] + m[11],
    ]
}

pub fn dir(m: &M4, v: V3) -> V3 {
    [m[0] * v[0] + m[1] * v[1] + m[2] * v[2], m[4] * v[0] + m[5] * v[1] + m[6] * v[2], m[8] * v[0] + m[9] * v[1] + m[10] * v[2]]
}

pub fn origin(m: &M4) -> V3 {
    [m[3], m[7], m[11]]
}

pub fn trans(t: V3) -> M4 {
    let mut m = ident();
    m[3] = t[0];
    m[7] = t[1];
    m[11] = t[2];
    m
}

/// A 3x3 rotation (rows) as a 4x4 matrix.
pub fn from3(r: [[f64; 3]; 3]) -> M4 {
    [r[0][0], r[0][1], r[0][2], 0.0, r[1][0], r[1][1], r[1][2], 0.0, r[2][0], r[2][1], r[2][2], 0.0, 0.0, 0.0, 0.0, 1.0]
}

pub fn rot_x(a: f64) -> M4 {
    let (s, c) = a.sin_cos();
    from3([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]])
}
pub fn rot_y(a: f64) -> M4 {
    let (s, c) = a.sin_cos();
    from3([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]])
}
pub fn rot_z(a: f64) -> M4 {
    let (s, c) = a.sin_cos();
    from3([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]])
}

/// The rotation about axis `k` (unit) by angle `a`.
pub fn axis_angle(k: V3, a: f64) -> M4 {
    let (s, c) = a.sin_cos();
    let t = 1.0 - c;
    let [x, y, z] = k;
    from3([
        [t * x * x + c, t * x * y - s * z, t * x * z + s * y],
        [t * x * y + s * z, t * y * y + c, t * y * z - s * x],
        [t * x * z - s * y, t * y * z + s * x, t * z * z + c],
    ])
}

/// The smallest rotation turning direction `a` onto direction `b`.
pub fn swing(a: V3, b: V3) -> M4 {
    let (a, b) = (norm(a), norm(b));
    let c = dot(a, b).clamp(-1.0, 1.0);
    let k = cross(a, b);
    if len(k) < 1e-9 {
        if c > 0.0 {
            return ident();
        }
        // Opposite: half a turn about any axis square to a.
        let p = if a[0].abs() < 0.9 { [1.0, 0.0, 0.0] } else { [0.0, 1.0, 0.0] };
        return axis_angle(norm(cross(a, p)), std::f64::consts::PI);
    }
    axis_angle(norm(k), c.acos())
}

/// The rotation taking the frame (x1 along `d1`, `u1` as near "up" as square to it) onto
/// (`d2`, `u2`): both directions matched, not only the first.
pub fn frame_to_frame(d1: V3, u1: V3, d2: V3, u2: V3) -> M4 {
    let basis = |d: V3, u: V3| {
        let x = norm(d);
        let z = norm(cross(x, u));
        let y = cross(z, x);
        [x, y, z]
    };
    let a = basis(d1, u1);
    let b = basis(d2, u2);
    // R = B * A^T (columns of A are the source axes).
    let mut r = [[0.0; 3]; 3];
    for i in 0..3 {
        for j in 0..3 {
            r[i][j] = (0..3).map(|k| b[k][i] * a[k][j]).sum();
        }
    }
    from3(r)
}

/// A general 4x4 inverse (glTF's inverse bind matrices are affine but may scale).
pub fn invert(m: &M4) -> M4 {
    let mut inv = [0.0; 16];
    let a = m;
    inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
    inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
    inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
    inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
    inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
    inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
    inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
    inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
    inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
    inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
    inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
    inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
    inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
    inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
    inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
    inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
    let det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
    if det.abs() < 1e-30 {
        return ident();
    }
    for v in inv.iter_mut() {
        *v /= det;
    }
    inv
}

/// glTF's column-major 16 numbers as a row-major matrix.
pub fn from_gltf(c: &[f64]) -> M4 {
    let mut m = [0.0; 16];
    for r in 0..4 {
        for k in 0..4 {
            m[r * 4 + k] = c[k * 4 + r];
        }
    }
    m
}

/// A node's translation, rotation (quaternion x y z w) and scale as a matrix.
pub fn trs(t: V3, q: [f64; 4], s: V3) -> M4 {
    let [x, y, z, w] = q;
    let r = [
        [1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y - z * w), 2.0 * (x * z + y * w)],
        [2.0 * (x * y + z * w), 1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z - x * w)],
        [2.0 * (x * z - y * w), 2.0 * (y * z + x * w), 1.0 - 2.0 * (x * x + y * y)],
    ];
    [
        r[0][0] * s[0], r[0][1] * s[1], r[0][2] * s[2], t[0],
        r[1][0] * s[0], r[1][1] * s[1], r[1][2] * s[2], t[1],
        r[2][0] * s[0], r[2][1] * s[1], r[2][2] * s[2], t[2],
        0.0, 0.0, 0.0, 1.0,
    ]
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn swing_and_inverse() {
        let r = swing([1.0, 0.0, 0.0], [0.0, 1.0, 0.0]);
        let v = dir(&r, [1.0, 0.0, 0.0]);
        assert!((v[1] - 1.0).abs() < 1e-9);
        let m = mul(&trans([1.0, 2.0, 3.0]), &rot_z(0.7));
        let p = point(&mul(&invert(&m), &m), [4.0, 5.0, 6.0]);
        assert!((p[0] - 4.0).abs() < 1e-9 && (p[2] - 6.0).abs() < 1e-9);
        let f = frame_to_frame([1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0], [1.0, 0.0, 0.0]);
        let x = dir(&f, [1.0, 0.0, 0.0]);
        let y = dir(&f, [0.0, 1.0, 0.0]);
        assert!((x[2] - 1.0).abs() < 1e-9 && (y[0] - 1.0).abs() < 1e-9);
    }
}
