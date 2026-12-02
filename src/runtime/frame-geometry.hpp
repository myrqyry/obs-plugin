#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace starter::runtime {
// Orientation-independent full-HD pixel budget, not a 1920-square budget.
inline constexpr uint32_t frame_max_axis = 1920;
inline constexpr uint64_t frame_max_pixels = uint64_t(1920) * 1080;
inline constexpr bool valid_frame_geometry(uint32_t w, uint32_t h) noexcept
{
	return w && h && w <= frame_max_axis && h <= frame_max_axis && uint64_t(w) * h <= frame_max_pixels;
}
template<uint32_t MaxWidth, uint32_t MaxHeight>
inline constexpr size_t frame_capacity = size_t(std::min(uint64_t(MaxWidth) * MaxHeight, frame_max_pixels)) * 4;
} // namespace starter::runtime
