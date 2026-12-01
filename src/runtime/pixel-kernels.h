#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Synchronous packed RGBA/BGRA kernels. No ownership transfer, retained
 * pointers, allocation, host calls, or unwind across the C ABI.
 * Caller provides valid accessible, initialized input bytes and writable
 * nonoverlapping output storage. The functions validate numeric bounds,
 * alignment and overlap, not whether an arbitrary address is allocated.
 * len is a nonzero multiple of four, at most 1920*1080*4 bytes.
 * Sums are four uint64_t in byte order, not a linear-light measure.
 * Desaturation preserves alpha; strength 0..100, bgra 0 or 1.
 * Returns 1 on success, 0 for rejected arguments (output unchanged).
 */
uint32_t starter_pixels_backend_v1(void); /* 1 = scalar, 2 = AVX2 */
uint32_t starter_pixels_sums_v1(const uint8_t *input, size_t len, uint64_t *output);
uint32_t starter_pixels_gray_v1(const uint8_t *input, size_t len, uint8_t *output,
				size_t out_len, uint32_t strength, uint32_t bgra);

#ifdef __cplusplus
}
#endif
