//! Allocation-free RGBA/BGRA kernels. Only the C ABI and SIMD loads are unsafe.
use std::{
    mem::{MaybeUninit, align_of},
    slice,
};
mod preprocess;

fn scalar_sums(input: &[u8]) -> [u64; 4] {
    let mut sums = [0; 4];
    for pixel in input.chunks_exact(4) {
        for c in 0..4 {
            sums[c] += u64::from(pixel[c]);
        }
    }
    sums
}

fn scalar_gray(input: &[u8], output: &mut [MaybeUninit<u8>], strength: u32, bgra: bool) {
    let (r, b) = if bgra { (2, 0) } else { (0, 2) };
    for (p, q) in input.chunks_exact(4).zip(output.chunks_exact_mut(4)) {
        let gray =
            (77 * u32::from(p[r]) + 150 * u32::from(p[1]) + 29 * u32::from(p[b]) + 128) / 256;
        for c in 0..3 {
            q[c].write(((u32::from(p[c]) * (100 - strength) + gray * strength + 50) / 100) as u8);
        }
        q[3].write(p[3]);
    }
}

#[cfg(target_arch = "x86_64")]
mod avx2 {
    use super::*;
    use std::arch::x86_64::*;

    // SAFETY: caller checks AVX2 availability; complete 32-byte chunks
    // are loaded unaligned, tails use the scalar reference.
    #[target_feature(enable = "avx2")]
    pub unsafe fn sums(input: &[u8]) -> [u64; 4] {
        let zero = _mm256_setzero_si256();
        let mask = _mm256_set1_epi32(255);
        let mut acc = [zero; 4];
        let mut chunks = input.chunks_exact(32);
        for bytes in &mut chunks {
            let p = unsafe { _mm256_loadu_si256(bytes.as_ptr().cast()) };
            let channels = [
                p,
                _mm256_srli_epi32::<8>(p),
                _mm256_srli_epi32::<16>(p),
                _mm256_srli_epi32::<24>(p),
            ];
            for c in 0..4 {
                let v = _mm256_and_si256(channels[c], mask);
                acc[c] = _mm256_add_epi64(acc[c], _mm256_sad_epu8(v, zero));
            }
        }
        let mut result = scalar_sums(chunks.remainder());
        for c in 0..4 {
            let mut lanes = [0u64; 4];
            unsafe { _mm256_storeu_si256(lanes.as_mut_ptr().cast(), acc[c]) };
            result[c] += lanes.into_iter().sum::<u64>();
        }
        result
    }

    // For 0..=25550, floor(x/100) == (x*5243)>>19.
    // All weighted byte mixtures fit in unsigned 16-bit lanes.
    #[target_feature(enable = "avx2")]
    fn blend(p: __m256i, g: __m256i, s: __m256i, inv: __m256i) -> __m256i {
        let x = _mm256_add_epi16(
            _mm256_add_epi16(_mm256_mullo_epi16(p, inv), _mm256_mullo_epi16(g, s)),
            _mm256_set1_epi16(50),
        );
        _mm256_srli_epi16::<3>(_mm256_mulhi_epu16(x, _mm256_set1_epi16(5243)))
    }

    #[target_feature(enable = "avx2")]
    pub unsafe fn gray(input: &[u8], output: &mut [MaybeUninit<u8>], strength: u32, bgra: bool) {
        let zero = _mm256_setzero_si256();
        let mask = _mm256_set1_epi32(255);
        let alpha = _mm256_set1_epi32(0xff000000u32 as i32);
        let s = _mm256_set1_epi16(strength as i16);
        let inv = _mm256_set1_epi16((100 - strength) as i16);
        let count = input.len() / 32 * 32;
        for (src, dst) in input[..count]
            .chunks_exact(32)
            .zip(output[..count].chunks_exact_mut(32))
        {
            let p = unsafe { _mm256_loadu_si256(src.as_ptr().cast()) };
            let lo = _mm256_and_si256(p, mask);
            let mid = _mm256_and_si256(_mm256_srli_epi32::<8>(p), mask);
            let hi = _mm256_and_si256(_mm256_srli_epi32::<16>(p), mask);
            let (r, b) = if bgra { (hi, lo) } else { (lo, hi) };
            let sum = _mm256_add_epi32(
                _mm256_add_epi32(
                    _mm256_mullo_epi32(r, _mm256_set1_epi32(77)),
                    _mm256_mullo_epi32(mid, _mm256_set1_epi32(150)),
                ),
                _mm256_add_epi32(
                    _mm256_mullo_epi32(b, _mm256_set1_epi32(29)),
                    _mm256_set1_epi32(128),
                ),
            );
            let gray = _mm256_mullo_epi32(_mm256_srli_epi32::<8>(sum), _mm256_set1_epi32(0x010101));
            let rgb = if strength == 100 {
                gray
            } else {
                let low = blend(
                    _mm256_unpacklo_epi8(p, zero),
                    _mm256_unpacklo_epi8(gray, zero),
                    s,
                    inv,
                );
                let high = blend(
                    _mm256_unpackhi_epi8(p, zero),
                    _mm256_unpackhi_epi8(gray, zero),
                    s,
                    inv,
                );
                _mm256_packus_epi16(low, high)
            };
            let value =
                _mm256_or_si256(_mm256_andnot_si256(alpha, rgb), _mm256_and_si256(alpha, p));
            unsafe { _mm256_storeu_si256(dst.as_mut_ptr().cast(), value) };
        }
        scalar_gray(&input[count..], &mut output[count..], strength, bgra);
    }
}

fn has_avx2() -> bool {
    #[cfg(target_arch = "x86_64")]
    {
        std::is_x86_feature_detected!("avx2")
    }
    #[cfg(not(target_arch = "x86_64"))]
    {
        false
    }
}
fn channel_sums(input: &[u8]) -> [u64; 4] {
    #[cfg(target_arch = "x86_64")]
    if has_avx2() {
        return unsafe { avx2::sums(input) };
    }
    scalar_sums(input)
}
fn desaturate(input: &[u8], output: &mut [MaybeUninit<u8>], strength: u32, bgra: bool) {
    if strength == 0 {
        for (d, &s) in output.iter_mut().zip(input) {
            d.write(s);
        }
        return;
    }
    #[cfg(target_arch = "x86_64")]
    if has_avx2() {
        unsafe { avx2::gray(input, output, strength, bgra) };
        return;
    }
    scalar_gray(input, output, strength, bgra);
}

fn range(address: usize, length: usize) -> Option<std::ops::Range<usize>> {
    // Existing starter bounds: 1920x1080 RGBA. Prevent integer overflow
    // and unbounded work at the ABI boundary.
    if address == 0 || length == 0 || length > 1920 * 1080 * 4 {
        return None;
    }
    Some(address..address.checked_add(length)?)
}
fn disjoint(a: &std::ops::Range<usize>, b: &std::ops::Range<usize>) -> bool {
    a.end <= b.start || b.end <= a.start
}

#[unsafe(no_mangle)]
pub extern "C" fn starter_pixels_backend_v1() -> u32 {
    if has_avx2() { 2 } else { 1 }
}

/// # Safety
/// Caller supplies initialized readable bytes and a writable aligned
/// four-u64 output, valid for the duration of this synchronous call.
/// The range checks do not establish allocation provenance.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn starter_pixels_sums_v1(
    input: *const u8,
    len: usize,
    output: *mut u64,
) -> u32 {
    let (Some(src), Some(dst)) = (range(input.addr(), len), range(output.addr(), 32)) else {
        return 0;
    };
    if len % 4 != 0 || output.addr() % align_of::<u64>() != 0 || !disjoint(&src, &dst) {
        return 0;
    }
    let result = channel_sums(unsafe { slice::from_raw_parts(input, len) });
    unsafe { output.copy_from_nonoverlapping(result.as_ptr(), 4) };
    1
}

/// # Safety
/// Caller supplies valid, nonoverlapping source/destination allocations.
/// Both lengths are exact accessible packed byte lengths. No pointer is retained.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn starter_pixels_gray_v1(
    input: *const u8,
    len: usize,
    output: *mut u8,
    out_len: usize,
    strength: u32,
    bgra: u32,
) -> u32 {
    let (Some(src), Some(dst)) = (range(input.addr(), len), range(output.addr(), out_len)) else {
        return 0;
    };
    if len != out_len || len % 4 != 0 || strength > 100 || bgra > 1 || !disjoint(&src, &dst) {
        return 0;
    }
    desaturate(
        unsafe { slice::from_raw_parts(input, len) },
        unsafe { slice::from_raw_parts_mut(output.cast::<MaybeUninit<u8>>(), out_len) },
        strength,
        bgra != 0,
    );
    1
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn kernels_match_scalar_for_every_strength_order_and_tail() {
        let mut seed = 19u32;
        let mut source = vec![0; 1028 + 1];
        for value in &mut source {
            seed = seed.wrapping_mul(1664525).wrapping_add(1013904223);
            *value = (seed >> 24) as u8;
        }
        for n in [1, 7, 8, 9, 15, 16, 31, 32, 257] {
            let input = &source[1..1 + n * 4];
            let mut expected = vec![MaybeUninit::new(0u8); input.len()];
            let mut actual = vec![MaybeUninit::new(0u8); input.len() + 2];
            assert_eq!(channel_sums(input), scalar_sums(input));
            for bgra in [false, true] {
                for strength in 0..=100 {
                    scalar_gray(input, &mut expected, strength, bgra);
                    desaturate(input, &mut actual[1..1 + input.len()], strength, bgra);
                    for (a, b) in actual[1..1 + input.len()].iter().zip(&expected) {
                        assert_eq!(unsafe { a.assume_init() }, unsafe { b.assume_init() });
                    }
                    assert_eq!(unsafe { actual[0].assume_init() }, 0);
                    assert_eq!(unsafe { actual[input.len() + 1].assume_init() }, 0);
                }
            }
        }
    }

    #[test]
    fn ffi_initializes_uninitialized_destination() {
        let src = [127u8; 36];
        let mut dst = [MaybeUninit::<u8>::uninit(); 36];
        unsafe {
            assert_eq!(
                starter_pixels_gray_v1(
                    src.as_ptr(),
                    src.len(),
                    dst.as_mut_ptr().cast(),
                    dst.len(),
                    100,
                    0
                ),
                1
            );
            assert!(dst.iter().all(|p| p.assume_init() == 127));
        }
    }

    #[test]
    fn reciprocal_division_is_exact_for_all_weighted_bytes() {
        for x in 0u32..=25550 {
            assert_eq!((x * 5243) >> 19, x / 100);
        }
    }

    #[test]
    fn ffi_rejects_invalid_ranges_and_preserves_output() {
        let mut source = [17u8; 32];
        let mut dest = [99u8; 32];
        let mut sums = [77u64; 4];
        unsafe {
            assert_eq!(
                starter_pixels_sums_v1(source.as_ptr(), 31, sums.as_mut_ptr()),
                0
            );
            assert_eq!(sums, [77; 4]);
            assert_eq!(
                starter_pixels_sums_v1(std::ptr::null(), 32, sums.as_mut_ptr()),
                0
            );
            assert_eq!(
                starter_pixels_gray_v1(source.as_ptr(), 32, dest.as_mut_ptr(), 31, 50, 0),
                0
            );
            assert_eq!(
                starter_pixels_gray_v1(source.as_ptr(), 32, dest.as_mut_ptr(), 32, 101, 0),
                0
            );
            assert_eq!(
                starter_pixels_gray_v1(source.as_ptr(), 32, dest.as_mut_ptr(), 32, 50, 2),
                0
            );
            assert_eq!(dest, [99; 32]);
            assert_eq!(
                starter_pixels_gray_v1(source.as_ptr(), 32, source.as_mut_ptr(), 32, 50, 0),
                0
            );
            assert_eq!(source, [17; 32]);
            assert_eq!(
                starter_pixels_gray_v1(source.as_ptr(), 32, dest.as_mut_ptr(), 32, 50, 0),
                1
            );
            assert_eq!(dest, source);
            assert_eq!(
                starter_pixels_sums_v1(source.as_ptr(), 32, sums.as_mut_ptr()),
                1
            );
            assert_eq!(sums, [136; 4]);
        }
    }
}
