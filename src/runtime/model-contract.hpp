#pragma once
#include "pixel-preprocess.hpp"
#include <array>
#include <string_view>

namespace starter::runtime {
// Versioned, explicitly selected scalar-image profiles. Shape alone
// cannot identify model semantics. No guessed normalization or provider.
enum class ModelProfile : uint8_t { PiDiNet = 0, MODNet = 1 };
struct ModelContract {
	using Shape = std::array<int64_t, 4>;
	ModelProfile profile;
	uint32_t width = 0, height = 0;

	static ModelContract pidinet() noexcept { return {ModelProfile::PiDiNet, 0, 0}; }
	static ModelContract modnet(uint32_t w = 256, uint32_t h = 256) noexcept
	{
		return {ModelProfile::MODNet, w, h};
	}
	bool valid() const noexcept
	{
		switch (profile) {
		case ModelProfile::PiDiNet:
			return !width && !height;
		case ModelProfile::MODNet:
			return width >= 32 && height >= 32 && width <= 512 && height <= 512 && width % 32 == 0 &&
			       height % 32 == 0;
		}
		return false;
	}
	bool accepts(std::string_view input, std::string_view output, const Shape &in, const Shape &out) const noexcept
	{
		if (!valid())
			return false;
		if (profile == ModelProfile::PiDiNet)
			return input == "image" && output == "edges" && in[0] == 1 && in[1] == 3 && in[2] >= 8 &&
			       in[2] <= 384 && in[3] >= 8 && in[3] <= 640 && in[2] % 8 == 0 && in[3] % 8 == 0 &&
			       out == Shape{1, 1, in[2], in[3]};
		return input == "input" && output == "output" && in == Shape{-1, 3, -1, -1} &&
		       out == Shape{-1, 1, -1, -1};
	}
	bool prepare(pixels::ImageView source, pixels::TensorView target) const noexcept
	{
		if (!valid())
			return false;
		const bool edge = profile == ModelProfile::PiDiNet;
		// Canonical RGB helper: PiDiNet wants BGR, MODNet wants RGB.
		if (edge)
			source.bgra = !source.bgra;
		const float scale = edge ? 1.f / 255.f : 2.f / 255.f, bias = edge ? 0.f : -1.f;
		return pixels::tensor(source, target, {{scale, scale, scale}, {bias, bias, bias}});
	}
	bool direct_gl_compatible() const noexcept { return valid() && profile == ModelProfile::PiDiNet; }
};
} // namespace starter::runtime
