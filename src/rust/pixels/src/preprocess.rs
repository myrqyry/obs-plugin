//! Half-pixel bilinear RGB preprocessing with a bounded, allocation-free C ABI.
use std::{
    mem::{MaybeUninit, align_of},
    slice,
};

const MAX_W: usize = 1920;
const MAX_H: usize = 1920;
const MAX_PIXELS: usize = 1920 * 1080;
const MAX_STRIDE: usize = 16384;

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Norm {
    pub scale: [f32; 3],
    pub bias: [f32; 3],
}
impl Norm {
    fn valid(self) -> bool {
        self.scale
            .into_iter()
            .chain(self.bias)
            .all(|v| v.is_finite() && v.abs() <= 1.0e6)
    }
}

#[derive(Clone, Copy)]
struct Image {
    w: usize,
    h: usize,
    stride: usize,
    span: usize,
}
impl Image {
    fn new(w: u32, h: u32, stride: usize, channels: usize, len: usize) -> Option<Self> {
        let (w, h) = (w as usize, h as usize);
        if w == 0
            || h == 0
            || w > MAX_W
            || h > MAX_H
            || w * h > MAX_PIXELS
            || stride < w * channels
            || stride > MAX_STRIDE
        {
            return None;
        }
        let span = (h - 1) * stride + w * channels;
        (len >= span).then_some(Self { w, h, stride, span })
    }
}
fn region(address: usize, span: usize) -> Option<std::ops::Range<usize>> {
    if address == 0 || span == 0 {
        return None;
    }
    Some(address..address.checked_add(span)?)
}
fn separate(src: usize, n: usize, dst: usize, m: usize) -> bool {
    match (region(src, n), region(dst, m)) {
        (Some(a), Some(b)) => super::disjoint(&a, &b),
        _ => false,
    }
}

// Center-aligned sampling with edge clamp and Q8 fractional weights.
// Round fractional coordinates to nearest 1/256, then round once at output.
fn axis(i: usize, src: usize, dst: usize) -> (usize, usize, u32) {
    let n = (2 * i + 1) as i64 * src as i64 - dst as i64;
    let fixed =
        ((n * 256 + dst as i64).max(0) / (2 * dst as i64)).min(((src - 1) * 256) as i64) as usize;
    let a = fixed / 256;
    (a, (a + 1).min(src - 1), (fixed % 256) as u32)
}
struct Axis {
    lo: [i32; MAX_W],
    hi: [i32; MAX_W],
    weight: [i32; MAX_W],
}
impl Axis {
    fn horizontal(src: usize, dst: usize) -> Self {
        let mut axis = Self {
            lo: [0; MAX_W],
            hi: [0; MAX_W],
            weight: [0; MAX_W],
        };
        for x in 0..dst {
            let (a, b, w) = self::axis(x, src, dst);
            axis.lo[x] = (a * 4) as i32;
            axis.hi[x] = (b * 4) as i32;
            axis.weight[x] = w as i32;
        }
        axis
    }
}
#[inline]
fn sample(top: &[u8], bottom: &[u8], xs: &Axis, x: usize, wy: u32, c: usize) -> u8 {
    let a = xs.lo[x] as usize + c;
    let b = xs.hi[x] as usize + c;
    let wx = xs.weight[x] as u32;
    let upper = u32::from(top[a]) * (256 - wx) + u32::from(top[b]) * wx;
    let lower = u32::from(bottom[a]) * (256 - wx) + u32::from(bottom[b]) * wx;
    ((upper * (256 - wy) + lower * wy + 32768) >> 16) as u8
}
fn rows(input: &[u8], image: Image, y: usize, dst_h: usize) -> (&[u8], &[u8], u32) {
    let (a, b, w) = axis(y, image.h, dst_h);
    (
        &input[a * image.stride..a * image.stride + image.w * 4],
        &input[b * image.stride..b * image.stride + image.w * 4],
        w,
    )
}
fn rgb_resize(
    input: &[u8],
    src: Image,
    output: &mut [MaybeUninit<u8>],
    dst: Image,
    bgra: bool,
    simd: bool,
) {
    let channels = if bgra { [2, 1, 0] } else { [0, 1, 2] };
    let identity = src.w == dst.w && src.h == dst.h;
    let xs = Axis::horizontal(src.w, dst.w);
    for y in 0..dst.h {
        let (top, bottom, wy) = rows(input, src, y, dst.h);
        let row = &mut output[y * dst.stride..y * dst.stride + dst.w * 3];
        let mut first = 0;
        #[cfg(target_arch = "x86_64")]
        if simd && super::has_avx2() {
            first = unsafe { avx2_rgb_row(top, bottom, &xs, wy, row, channels, identity) };
        }
        #[cfg(not(target_arch = "x86_64"))]
        let _ = simd;
        if identity {
            for (p, q) in top[first * 4..]
                .chunks_exact(4)
                .zip(row[first * 3..].chunks_exact_mut(3))
            {
                for c in 0..3 {
                    q[c].write(p[channels[c]]);
                }
            }
        } else {
            for (x, p) in row.chunks_exact_mut(3).enumerate().skip(first) {
                for c in 0..3 {
                    p[c].write(sample(top, bottom, &xs, x, wy, channels[c]));
                }
            }
        }
    }
}

fn tensor(
    input: &[u8],
    src: Image,
    output: &mut [MaybeUninit<f32>],
    w: usize,
    h: usize,
    bgra: bool,
    norm: Norm,
    simd: bool,
) {
    let channels = if bgra { [2, 1, 0] } else { [0, 1, 2] };
    let plane = w * h;
    let (red, rest) = output.split_at_mut(plane);
    let (green, blue) = rest.split_at_mut(plane);
    let xs = Axis::horizontal(src.w, w);
    for y in 0..h {
        let (top, bottom, wy) = rows(input, src, y, h);
        let mut planes = [
            &mut red[y * w..(y + 1) * w],
            &mut green[y * w..(y + 1) * w],
            &mut blue[y * w..(y + 1) * w],
        ];
        let mut first = 0;
        #[cfg(target_arch = "x86_64")]
        if simd && super::has_avx2() {
            // Every gather points to a complete validated source pixel.
            first = unsafe {
                avx2_tensor_row(
                    top,
                    bottom,
                    &xs,
                    wy,
                    &mut planes,
                    channels,
                    norm,
                    src.w == w && src.h == h,
                )
            };
        }
        #[cfg(not(target_arch = "x86_64"))]
        let _ = simd;
        for x in first..w {
            for c in 0..3 {
                let value = sample(top, bottom, &xs, x, wy, channels[c]);
                planes[c][x].write(f32::from(value) * norm.scale[c] + norm.bias[c]);
            }
        }
    }
}

#[cfg(target_arch = "x86_64")]
#[target_feature(enable = "avx2")]
#[inline]
unsafe fn avx2_sample8(
    top: &[u8],
    bottom: &[u8],
    xs: &Axis,
    x: usize,
    wy: u32,
    channels: [usize; 3],
    identity: bool,
) -> [std::arch::x86_64::__m256i; 3] {
    use std::arch::x86_64::*;
    let mask = _mm256_set1_epi32(255);
    if identity {
        let p = unsafe { _mm256_loadu_si256(top.as_ptr().add(x * 4).cast()) };
        return channels.map(|c| {
            _mm256_and_si256(
                _mm256_srlv_epi32(p, _mm256_set1_epi32((c * 8) as i32)),
                mask,
            )
        });
    }
    let one = _mm256_set1_epi32(256);
    let vertical = _mm256_set1_epi32(wy as i32);
    let inv_y = _mm256_sub_epi32(one, vertical);
    let lo = unsafe { _mm256_loadu_si256(xs.lo.as_ptr().add(x).cast()) };
    let hi = unsafe { _mm256_loadu_si256(xs.hi.as_ptr().add(x).cast()) };
    let wx = unsafe { _mm256_loadu_si256(xs.weight.as_ptr().add(x).cast()) };
    let (a, b, c, d) = unsafe {
        (
            _mm256_i32gather_epi32::<1>(top.as_ptr().cast(), lo),
            _mm256_i32gather_epi32::<1>(top.as_ptr().cast(), hi),
            _mm256_i32gather_epi32::<1>(bottom.as_ptr().cast(), lo),
            _mm256_i32gather_epi32::<1>(bottom.as_ptr().cast(), hi),
        )
    };
    let inv_x = _mm256_sub_epi32(one, wx);
    channels.map(|channel| {
        let shift = _mm256_set1_epi32((channel * 8) as i32);
        let extract = |p| _mm256_and_si256(_mm256_srlv_epi32(p, shift), mask);
        let upper = _mm256_add_epi32(
            _mm256_mullo_epi32(extract(a), inv_x),
            _mm256_mullo_epi32(extract(b), wx),
        );
        let lower = _mm256_add_epi32(
            _mm256_mullo_epi32(extract(c), inv_x),
            _mm256_mullo_epi32(extract(d), wx),
        );
        _mm256_srli_epi32::<16>(_mm256_add_epi32(
            _mm256_add_epi32(
                _mm256_mullo_epi32(upper, inv_y),
                _mm256_mullo_epi32(lower, vertical),
            ),
            _mm256_set1_epi32(32768),
        ))
    })
}

#[cfg(target_arch = "x86_64")]
#[target_feature(enable = "avx2")]
unsafe fn avx2_tensor_row(
    top: &[u8],
    bottom: &[u8],
    xs: &Axis,
    wy: u32,
    planes: &mut [&mut [MaybeUninit<f32>]; 3],
    channels: [usize; 3],
    norm: Norm,
    identity: bool,
) -> usize {
    use std::arch::x86_64::*;
    let end = planes[0].len() / 8 * 8;
    for x in (0..end).step_by(8) {
        let values = unsafe { avx2_sample8(top, bottom, xs, x, wy, channels, identity) };
        for c in 0..3 {
            let result = _mm256_add_ps(
                _mm256_mul_ps(_mm256_cvtepi32_ps(values[c]), _mm256_set1_ps(norm.scale[c])),
                _mm256_set1_ps(norm.bias[c]),
            );
            unsafe { _mm256_storeu_ps(planes[c].as_mut_ptr().add(x).cast(), result) };
        }
    }
    end
}

#[cfg(target_arch = "x86_64")]
#[target_feature(enable = "avx2")]
unsafe fn avx2_rgb_row(
    top: &[u8],
    bottom: &[u8],
    xs: &Axis,
    wy: u32,
    row: &mut [MaybeUninit<u8>],
    channels: [usize; 3],
    identity: bool,
) -> usize {
    use std::arch::x86_64::*;
    let end = (row.len() / 3) / 8 * 8;
    // Each 128-bit lane packs four RGB pixels into its first 12 bytes.
    let shuffle = _mm256_setr_epi8(
        0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14, -1, -1, -1, -1, 0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13,
        14, -1, -1, -1, -1,
    );
    for x in (0..end).step_by(8) {
        let packed = if identity {
            let p = unsafe { _mm256_loadu_si256(top.as_ptr().add(x * 4).cast()) };
            if channels[0] == 0 {
                p
            } else {
                let swap = _mm256_setr_epi8(
                    2, 1, 0, 3, 6, 5, 4, 7, 10, 9, 8, 11, 14, 13, 12, 15, 2, 1, 0, 3, 6, 5, 4, 7,
                    10, 9, 8, 11, 14, 13, 12, 15,
                );
                _mm256_shuffle_epi8(p, swap)
            }
        } else {
            let [r, g, b] = unsafe { avx2_sample8(top, bottom, xs, x, wy, channels, false) };
            _mm256_or_si256(
                r,
                _mm256_or_si256(_mm256_slli_epi32::<8>(g), _mm256_slli_epi32::<16>(b)),
            )
        };
        let compact = _mm256_shuffle_epi8(packed, shuffle);
        // Exact 12-byte stores: no vector overstore into row padding or tail.
        let dest = unsafe { row.as_mut_ptr().add(x * 3).cast::<u8>() };
        for (offset, lane) in [
            (0, _mm256_castsi256_si128(compact)),
            (12, _mm256_extracti128_si256::<1>(compact)),
        ] {
            unsafe {
                std::ptr::write_unaligned(
                    dest.add(offset).cast::<u64>(),
                    _mm_cvtsi128_si64(lane) as u64,
                );
                std::ptr::write_unaligned(
                    dest.add(offset + 8).cast::<u32>(),
                    _mm_extract_epi32::<2>(lane) as u32,
                );
            }
        }
    }
    end
}

/// # Safety
/// Source span is readable and initialized, destination span writable and
/// nonoverlapping. Padding after the final row is not required or accessed.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn starter_pixels_resize_rgb_v1(
    input: *const u8,
    len: usize,
    sw: u32,
    sh: u32,
    stride: usize,
    output: *mut u8,
    out_len: usize,
    dw: u32,
    dh: u32,
    out_stride: usize,
    bgra: u32,
) -> u32 {
    let (Some(src), Some(dst)) = (
        Image::new(sw, sh, stride, 4, len),
        Image::new(dw, dh, out_stride, 3, out_len),
    ) else {
        return 0;
    };
    if bgra > 1 || !separate(input.addr(), src.span, output.addr(), dst.span) {
        return 0;
    }
    rgb_resize(
        unsafe { slice::from_raw_parts(input, src.span) },
        src,
        unsafe { slice::from_raw_parts_mut(output.cast::<MaybeUninit<u8>>(), dst.span) },
        dst,
        bgra != 0,
        true,
    );
    1
}

/// # Safety
/// Source span valid and initialized; output has at least 3*dw*dh writable
/// f32 elements (aligned, nonoverlapping). Norm is passed by value.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn starter_pixels_tensor_v1(
    input: *const u8,
    len: usize,
    sw: u32,
    sh: u32,
    stride: usize,
    output: *mut f32,
    out_elements: usize,
    dw: u32,
    dh: u32,
    bgra: u32,
    norm: Norm,
) -> u32 {
    let Some(src) = Image::new(sw, sh, stride, 4, len) else {
        return 0;
    };
    let (w, h) = (dw as usize, dh as usize);
    if w == 0 || h == 0 || w > MAX_W || h > MAX_H || w * h > MAX_PIXELS || bgra > 1 || !norm.valid() {
        return 0;
    }
    let count = w * h * 3;
    if out_elements < count
        || output.addr() % align_of::<f32>() != 0
        || !separate(input.addr(), src.span, output.addr(), count * 4)
    {
        return 0;
    }
    tensor(
        unsafe { slice::from_raw_parts(input, src.span) },
        src,
        unsafe { slice::from_raw_parts_mut(output.cast::<MaybeUninit<f32>>(), count) },
        w,
        h,
        bgra != 0,
        norm,
        true,
    );
    1
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn padded_bgra_and_half_pixel_resize() {
        // 2x2 RGB: red, green / blue, white; padding must be ignored.
        let source = [
            0u8, 0, 255, 17, 0, 255, 0, 29, 99, 99, 99, 99, 255, 0, 0, 41, 255, 255, 255, 53,
        ];
        let mut rgb = [99u8; 8];
        unsafe {
            assert_eq!(
                starter_pixels_resize_rgb_v1(
                    source.as_ptr(),
                    source.len(),
                    2,
                    2,
                    12,
                    rgb.as_mut_ptr(),
                    rgb.len(),
                    1,
                    1,
                    8,
                    1
                ),
                1
            );
        }
        assert_eq!(rgb, [128, 128, 128, 99, 99, 99, 99, 99]);
        let mut tensor = [99.0f32; 3];
        unsafe {
            assert_eq!(
                starter_pixels_tensor_v1(
                    source.as_ptr(),
                    source.len(),
                    2,
                    2,
                    12,
                    tensor.as_mut_ptr(),
                    3,
                    1,
                    1,
                    1,
                    Norm {
                        scale: [1.0 / 255.0; 3],
                        bias: [-1., 0., 1.]
                    }
                ),
                1
            );
        }
        for c in 0..3 {
            assert!((tensor[c] - (128.0 / 255.0 + c as f32 - 1.0)).abs() < 1e-6);
        }
    }
    #[test]
    fn fused_matches_scalar_and_separate_rgb_for_shapes_orders_and_tails() {
        let norm = Norm {
            scale: [1.0 / 255.0, 0.017, -0.005],
            bias: [-1., 0.2, 1.],
        };
        for (sw, sh, dw, dh) in [
            (1, 1, 19, 13),
            (2, 9, 1, 7),
            (19, 13, 19, 13),
            (31, 17, 9, 8),
            (17, 19, 35, 21),
            (1920, 1080, 224, 224),
            (1920, 1080, 640, 360),
            (1080, 1920, 224, 224),
            (17, 19, 1080, 1920),
        ] {
            let stride = sw * 4 + 5;
            let mut src = vec![0u8; (sh - 1) * stride + sw * 4 + 1];
            let mut seed = 123u32;
            for b in &mut src {
                seed = seed.wrapping_mul(1664525).wrapping_add(1013904223);
                *b = (seed >> 24) as u8;
            }
            let input = &src[1..];
            let image = Image::new(sw as u32, sh as u32, stride, 4, input.len()).unwrap();
            for bgra in [false, true] {
                let mut scalar = vec![MaybeUninit::new(0.0); dw * dh * 3];
                let mut simd = scalar.clone();
                tensor(input, image, &mut scalar, dw, dh, bgra, norm, false);
                tensor(input, image, &mut simd, dw, dh, bgra, norm, true);
                let mut rgb = vec![MaybeUninit::new(99u8); dw * dh * 3];
                let dst = Image::new(dw as u32, dh as u32, dw * 3, 3, rgb.len()).unwrap();
                let mut rgb_scalar = rgb.clone();
                rgb_resize(input, image, &mut rgb_scalar, dst, bgra, false);
                rgb_resize(input, image, &mut rgb, dst, bgra, true);
                for (a, b) in rgb.iter().zip(&rgb_scalar) {
                    assert_eq!(unsafe { a.assume_init() }, unsafe { b.assume_init() });
                }
                for c in 0..3 {
                    for i in 0..dw * dh {
                        let a = unsafe { scalar[c * dw * dh + i].assume_init() };
                        let b = unsafe { simd[c * dw * dh + i].assume_init() };
                        let r = unsafe { rgb[i * 3 + c].assume_init() } as f32 * norm.scale[c]
                            + norm.bias[c];
                        assert_eq!(a, b);
                        assert_eq!(a, r);
                    }
                }
            }
        }
    }

    #[test]
    fn ffi_initializes_only_active_output_storage() {
        let src = [10u8, 20, 30, 40, 50, 60, 70, 80];
        let mut rgb = [MaybeUninit::<u8>::uninit(); 6];
        let mut out = [MaybeUninit::<f32>::uninit(); 6];
        unsafe {
            assert_eq!(
                starter_pixels_resize_rgb_v1(
                    src.as_ptr(),
                    8,
                    2,
                    1,
                    8,
                    rgb.as_mut_ptr().cast(),
                    6,
                    2,
                    1,
                    6,
                    0
                ),
                1
            );
            assert_eq!(rgb.map(|v| v.assume_init()), [10, 20, 30, 50, 60, 70]);
            assert_eq!(
                starter_pixels_tensor_v1(
                    src.as_ptr(),
                    8,
                    2,
                    1,
                    8,
                    out.as_mut_ptr().cast(),
                    6,
                    2,
                    1,
                    0,
                    Norm {
                        scale: [1.; 3],
                        bias: [0.; 3]
                    }
                ),
                1
            );
            assert_eq!(out.map(|v| v.assume_init()), [10., 50., 20., 60., 30., 70.]);
        }
    }

    #[test]
    fn invalid_parameters_do_not_write() {
        let source = [7u8; 32];
        let mut dest = [99u8; 32];
        let mut tensor = [77.0f32; 12];
        unsafe {
            for (len, w, h, stride, order) in [
                (15, 2, 2, 8, 0),
                (32, 0, 2, 8, 0),
                (32, 2, 2, 7, 0),
                (32, 2, 2, 8, 2),
                (32, 1921, 1, 8192, 0),
                (32, 2, 2, usize::MAX, 0),
            ] {
                assert_eq!(
                    starter_pixels_resize_rgb_v1(
                        source.as_ptr(),
                        len,
                        w,
                        h,
                        stride,
                        dest.as_mut_ptr(),
                        32,
                        2,
                        2,
                        8,
                        order
                    ),
                    0
                );
            }
            assert_eq!(
                starter_pixels_resize_rgb_v1(
                    source.as_ptr(),
                    32,
                    2,
                    2,
                    8,
                    dest.as_mut_ptr(),
                    13,
                    2,
                    2,
                    8,
                    0
                ),
                0
            );
            assert_eq!(
                starter_pixels_resize_rgb_v1(
                    source.as_ptr(),
                    32,
                    2,
                    2,
                    8,
                    source.as_ptr().cast_mut(),
                    32,
                    2,
                    2,
                    8,
                    0
                ),
                0
            );
            assert_eq!(
                starter_pixels_tensor_v1(
                    source.as_ptr(),
                    32,
                    2,
                    2,
                    8,
                    tensor.as_mut_ptr(),
                    11,
                    2,
                    2,
                    0,
                    Norm {
                        scale: [1.; 3],
                        bias: [0.; 3]
                    }
                ),
                0
            );
            assert_eq!(
                starter_pixels_tensor_v1(
                    source.as_ptr(),
                    32,
                    2,
                    2,
                    8,
                    tensor.as_mut_ptr(),
                    12,
                    2,
                    2,
                    0,
                    Norm {
                        scale: [f32::NAN, 1., 1.],
                        bias: [0.; 3]
                    }
                ),
                0
            );
        }
        assert_eq!(dest, [99; 32]);
        assert_eq!(tensor, [77.; 12]);
    }
}
