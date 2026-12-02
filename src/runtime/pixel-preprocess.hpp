#pragma once
#include "frame-geometry.hpp"
#include "pixel-kernels.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace starter::runtime::pixels {
struct ImageView {
	const uint8_t *data;
	size_t bytes;
	uint32_t width, height;
	size_t stride;
	bool bgra;
};
struct RgbView {
	uint8_t *data;
	size_t bytes;
	uint32_t width, height;
	size_t stride;
};
struct TensorView {
	float *data;
	size_t elements;
	uint32_t width, height;
};
using Norm = starter_pixel_norm_v1;

namespace detail {
inline size_t span(uint32_t w, uint32_t h, size_t stride, size_t channels) noexcept
{
	if (!valid_frame_geometry(w, h) || stride < size_t(w) * channels || stride > 16384)
		return 0;
	return size_t(h - 1) * stride + size_t(w) * channels;
}
inline bool separate(const void *a, size_t n, const void *b, size_t m) noexcept
{
	const auto x = reinterpret_cast<uintptr_t>(a), y = reinterpret_cast<uintptr_t>(b);
	const auto max = std::numeric_limits<uintptr_t>::max();
	return x && y && n && m && n <= max - x && m <= max - y && (x + n <= y || y + m <= x);
}
struct Coord {
	uint32_t lo, hi, fraction;
};
inline Coord coordinate(uint32_t i, uint32_t source, uint32_t dest) noexcept
{
	const int64_t numerator = (2 * int64_t(i) + 1) * source - dest;
	const auto q = static_cast<uint32_t>(
		std::clamp<int64_t>((numerator * 256 + dest) / (2 * int64_t(dest)), 0, int64_t(source - 1) * 256));
	return {q / 256, std::min(q / 256 + 1, source - 1), q % 256};
}
template<class Emit> void visit_rgb(ImageView src, uint32_t w, uint32_t h, Emit emit) noexcept
{
	const unsigned order[3] = {src.bgra ? 2u : 0u, 1u, src.bgra ? 0u : 2u};
	if (src.width == w && src.height == h) {
		for (uint32_t y = 0; y < h; ++y)
			for (uint32_t x = 0; x < w; ++x) {
				const auto *p = src.data + y * src.stride + x * 4;
				for (unsigned c = 0; c < 3; ++c)
					emit(x, y, c, p[order[c]]);
			}
		return;
	}
	std::array<Coord, 1920> xs{};
	for (uint32_t x = 0; x < w; ++x)
		xs[x] = coordinate(x, src.width, w);
	for (uint32_t y = 0; y < h; ++y) {
		const auto yy = coordinate(y, src.height, h);
		const auto *top = src.data + yy.lo * src.stride;
		const auto *bottom = src.data + yy.hi * src.stride;
		for (uint32_t x = 0; x < w; ++x) {
			const auto xx = xs[x];
			for (unsigned c = 0; c < 3; ++c) {
				const auto l = xx.lo * 4 + order[c], r = xx.hi * 4 + order[c];
				const uint32_t upper = top[l] * (256 - xx.fraction) + top[r] * xx.fraction;
				const uint32_t lower = bottom[l] * (256 - xx.fraction) + bottom[r] * xx.fraction;
				const auto v = static_cast<uint8_t>(
					(upper * (256 - yy.fraction) + lower * yy.fraction + 32768) >> 16);
				emit(x, y, c, v);
			}
		}
	}
}
} // namespace detail

// Both reference entry points validate before touching caller output.
inline bool reference_resize_rgb(ImageView src, RgbView dst) noexcept
{
	const auto n = detail::span(src.width, src.height, src.stride, 4);
	const auto m = detail::span(dst.width, dst.height, dst.stride, 3);
	if (n > src.bytes || m > dst.bytes || !detail::separate(src.data, n, dst.data, m))
		return false;
	detail::visit_rgb(src, dst.width, dst.height, [&](uint32_t x, uint32_t y, unsigned c, uint8_t v) {
		dst.data[y * dst.stride + x * 3 + c] = v;
	});
	return true;
}
inline bool reference_tensor(ImageView src, TensorView dst, Norm norm) noexcept
{
	const auto n = detail::span(src.width, src.height, src.stride, 4);
	if (!valid_frame_geometry(dst.width, dst.height))
		return false;
	const size_t plane = size_t(dst.width) * dst.height, count = 3 * plane;
	if (n > src.bytes || count > dst.elements || reinterpret_cast<uintptr_t>(dst.data) % alignof(float) ||
	    !detail::separate(src.data, n, dst.data, count * sizeof(float)))
		return false;
	for (unsigned c = 0; c < 3; ++c)
		if (!std::isfinite(norm.scale[c]) || !std::isfinite(norm.bias[c]) || std::abs(norm.scale[c]) > 1.0e6f ||
		    std::abs(norm.bias[c]) > 1.0e6f)
			return false;
	detail::visit_rgb(src, dst.width, dst.height, [&](uint32_t x, uint32_t y, unsigned c, uint8_t v) {
		// Keep two operations even when caller builds with FMA contraction.
		// The volatile temporary is restricted to the reference oracle.
		const volatile float scaled = static_cast<float>(v) * norm.scale[c];
		dst.data[c * plane + y * dst.width + x] = scaled + norm.bias[c];
	});
	return true;
}
inline bool resize_rgb(ImageView src, RgbView dst) noexcept
{
#ifdef STARTER_RUST_PIXELS
	return starter_pixels_resize_rgb_v1(src.data, src.bytes, src.width, src.height, src.stride, dst.data, dst.bytes,
					    dst.width, dst.height, dst.stride, src.bgra) != 0;
#else
	return reference_resize_rgb(src, dst);
#endif
}
inline bool tensor(ImageView src, TensorView dst, Norm norm) noexcept
{
#ifdef STARTER_RUST_PIXELS
	return starter_pixels_tensor_v1(src.data, src.bytes, src.width, src.height, src.stride, dst.data, dst.elements,
					dst.width, dst.height, src.bgra, norm) != 0;
#else
	return reference_tensor(src, dst, norm);
#endif
}
} // namespace starter::runtime::pixels
