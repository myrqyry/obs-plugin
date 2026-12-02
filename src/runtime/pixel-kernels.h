#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Synchronous packed RGBA/BGRA kernels. No ownership transfer, retained
 * pointers, allocation, host calls, or unwind across the C ABI.
 * Caller provides valid accessible, initialized input bytes and writable
 * nonoverlapping output storage (may be uninitialized). The functions validate numeric bounds,
 * alignment and overlap, not whether an arbitrary address is allocated.
 * len is a nonzero multiple of four, at most 1920*1080*4 bytes.
 * Sums are four uint64_t in byte order, not a linear-light measure.
 * Desaturation preserves alpha; strength 0..100, bgra 0 or 1.
 * Returns 1 on success, 0 for rejected arguments (output unchanged).
 */
uint32_t starter_pixels_backend_v1(void); /* 1 = scalar, 2 = AVX2 */
uint32_t starter_pixels_sums_v1(const uint8_t *input, size_t len, uint64_t *output);
uint32_t starter_pixels_gray_v1(const uint8_t *input, size_t len, uint8_t *output, size_t out_len, uint32_t strength,
				uint32_t bgra);

/* Strided SDR byte-domain preprocessing, not YUV/color-management.
 * Geometry: each axis 1..1920, area <=1920*1080, stride <=16384; lengths cover through
 * the last active pixel, not necessarily final row padding. Input padding
 * inside that span must be initialized. Destinations may be uninitialized;
 * output row padding and any trailing capacity are untouched.
 * Half-pixel centers, edge clamp, Q8 coordinate rounding, nearest integer
 * byte result (ties up). RGB order is canonical; alpha is discarded without
 * unpremultiplication. Downsampling uses bilinear, not antialias filtering.
 * Tensor output is packed float32 CHW, output_elements measured in floats.
 * Each channel is resized_byte * scale[c] + bias[c]; finite coefficients
 * with magnitude <=1e6. Source/destination accessed spans must not overlap.
 */
typedef struct starter_pixel_norm_v1 {
	float scale[3];
	float bias[3];
} starter_pixel_norm_v1;
uint32_t starter_pixels_resize_rgb_v1(const uint8_t *input, size_t len, uint32_t sw, uint32_t sh, size_t stride,
				      uint8_t *output, size_t out_len, uint32_t dw, uint32_t dh, size_t out_stride,
				      uint32_t bgra);
uint32_t starter_pixels_tensor_v1(const uint8_t *input, size_t len, uint32_t sw, uint32_t sh, size_t stride,
				  float *output, size_t output_elements, uint32_t dw, uint32_t dh, uint32_t bgra,
				  starter_pixel_norm_v1 norm);

#ifdef __cplusplus
}
#endif
