#pragma once
#include "frame-geometry.hpp"
#include "frame-storage.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace starter::runtime {
// CPU-only, packed active rows. No dependency on OBS enums or frame lifetime.
enum class NativeVideoFormat : uint8_t { RGBA, BGRA, I420, NV12, I422, I444, YUY2, YVYU, UYVY };
struct NativeVideoLayout {
	struct Plane {
		size_t row = 0, offset = 0;
		uint32_t rows = 0;
	};
	std::array<Plane, 3> planes{};
	unsigned count = 0;
	size_t bytes = 0;

	static NativeVideoLayout make(NativeVideoFormat format, uint32_t w, uint32_t h) noexcept
	{
		NativeVideoLayout l;
		// Fixed starter bound also makes all packed arithmetic bounded.
		if (!valid_frame_geometry(w, h))
			return l;
		const auto add = [&](size_t row, uint32_t rows) noexcept {
			l.planes[l.count++] = {row, l.bytes, rows};
			l.bytes += row * rows;
		};
		switch (format) {
		case NativeVideoFormat::RGBA:
		case NativeVideoFormat::BGRA:
			add(size_t(w) * 4, h);
			break;
		case NativeVideoFormat::I420:
		case NativeVideoFormat::NV12:
			if ((w | h) & 1)
				return {};
			add(w, h);
			if (format == NativeVideoFormat::NV12)
				add(w, h / 2);
			else {
				add(w / 2, h / 2);
				add(w / 2, h / 2);
			}
			break;
		case NativeVideoFormat::I422:
			if (w & 1)
				return {};
			add(w, h);
			add(w / 2, h);
			add(w / 2, h);
			break;
		case NativeVideoFormat::I444:
			add(w, h);
			add(w, h);
			add(w, h);
			break;
		case NativeVideoFormat::YUY2:
		case NativeVideoFormat::YVYU:
		case NativeVideoFormat::UYVY:
			if (w & 1)
				return {};
			add(size_t(w) * 2, h);
			break;
		}
		return l;
	}
	// Readability and disjointness of actual host allocations remain
	// caller obligations. Only active bytes are copied, not row padding.
	bool valid(uint8_t *const *data, const size_t *stride, size_t data_count, size_t stride_count) const noexcept
	{
		if (!count || !data || !stride || count > data_count || count > stride_count)
			return false;
		for (unsigned p = 0; p < count; ++p)
			if (!data[p] || stride[p] > 16384 ||
			    !valid_frame_stride(planes[p].row, stride[p], planes[p].rows))
				return false;
		return true;
	}
	template<class Visit> void visit_rows(uint8_t *const *data, const size_t *stride, Visit visit) const noexcept
	{
		for (unsigned p = 0; p < count; ++p) {
			const auto &plane = planes[p];
			for (uint32_t y = 0; y < plane.rows; ++y)
				visit(data[p] + size_t(y) * stride[p], plane.offset + size_t(y) * plane.row, plane.row);
		}
	}
	void copy_from(uint8_t *packed, uint8_t *const *data, const size_t *stride) const noexcept
	{
		visit_rows(data, stride, [&](const uint8_t *row, size_t offset, size_t n) noexcept {
			std::memcpy(packed + offset, row, n);
		});
	}
	// Native Y'CbCr desaturation: retain Y' and move encoded chroma
	// toward neutral 128, for both studio and full range. No RGB matrix,
	// gamma conversion, range clipping or chroma resampling.
	void desaturate_yuv(NativeVideoFormat format, const uint8_t *in, uint8_t *out, uint32_t strength) const noexcept
	{
		if (!strength) {
			std::memcpy(out, in, bytes);
			return;
		}
		const auto blend = [&](uint8_t c) noexcept {
			return uint8_t((unsigned(c) * (100 - strength) + 128u * strength + 50) / 100);
		};
		if (count > 1) {
			const size_t start = planes[1].offset;
			std::memcpy(out, in, start);
			if (strength == 100)
				std::memset(out + start, 128, bytes - start);
			else
				for (size_t i = start; i < bytes; ++i)
					out[i] = blend(in[i]);
		} else {
			std::memcpy(out, in, bytes);
			const size_t start = format == NativeVideoFormat::UYVY ? 0 : 1;
			for (size_t i = start; i < bytes; i += 2)
				out[i] = blend(in[i]);
		}
	}
};
} // namespace starter::runtime
