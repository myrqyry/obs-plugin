#pragma once
#include <cstddef>
#include <cstdint>

#ifdef STARTER_RUST_PIXELS
#include "pixel-kernels.h"
#endif

namespace starter::runtime::pixels {
inline void reference_sums(const uint8_t *input, size_t count, uint64_t (&sums)[4]) noexcept
{
	for (auto &sum : sums)
		sum = 0;
	for (size_t i = 0; i < count; ++i)
		for (unsigned c = 0; c < 4; ++c)
			sums[c] += input[i * 4 + c];
}
inline void reference_gray(const uint8_t *input, uint8_t *output, size_t count, uint32_t strength, bool bgra) noexcept
{
	for (size_t i = 0; i < count * 4; i += 4) {
		const auto *p = input + i;
		auto *q = output + i;
		const unsigned gray = (77u * p[bgra ? 2 : 0] + 150u * p[1] +
				       29u * p[bgra ? 0 : 2] + 128u) / 256u;
		for (unsigned c = 0; c < 3; ++c)
			q[c] = static_cast<uint8_t>((p[c] * (100u - strength) + gray * strength + 50u) / 100u);
		q[3] = p[3];
	}
}
// Internal callers already own valid packed, disjoint buffers and have
// validated the frame geometry and strength. Rust sees only CPU bytes.
inline void sums(const uint8_t *input, size_t count, uint64_t (&result)[4]) noexcept
{
#ifdef STARTER_RUST_PIXELS
	if (starter_pixels_sums_v1(input, count * 4, result))
		return;
#endif
	reference_sums(input, count, result);
}
inline void gray(const uint8_t *input, uint8_t *output, size_t count, uint32_t strength, bool bgra) noexcept
{
#ifdef STARTER_RUST_PIXELS
	if (starter_pixels_gray_v1(input, count * 4, output, count * 4, strength, bgra))
		return;
#endif
	reference_gray(input, output, count, strength, bgra);
}
} // namespace starter::runtime::pixels
