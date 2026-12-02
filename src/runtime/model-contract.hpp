#pragma once
#include "pixel-preprocess.hpp"
#include <array>
#include <string_view>

namespace starter::runtime {
// Versioned, explicitly selected image profiles. Shape alone
// cannot identify model semantics. No guessed normalization or provider.
enum class ModelProfile : uint8_t { PiDiNet = 0, MODNet = 1, AnimeGAN = 2, IAT = 3 };
struct ModelContract {
	using Shape = std::array<int64_t, 4>;
	ModelProfile profile;
	uint32_t width = 0, height = 0;

	static ModelContract pidinet() noexcept { return {ModelProfile::PiDiNet, 0, 0}; }
	static ModelContract modnet(uint32_t w = 256, uint32_t h = 256) noexcept
	{
		return {ModelProfile::MODNet, w, h};
	}
	static ModelContract animegan(uint32_t w = 256, uint32_t h = 256) noexcept
	{
		return {ModelProfile::AnimeGAN, w, h};
	}
	static ModelContract iat(uint32_t w = 256, uint32_t h = 256) noexcept { return {ModelProfile::IAT, w, h}; }
	static ModelContract from_id(long long id) noexcept
	{
		switch (id) {
		case 0:
			return pidinet();
		case 1:
			return modnet();
		case 2:
			return animegan();
		case 3:
			return iat();
		default:
			return {static_cast<ModelProfile>(255), 0, 0};
		}
	}
	bool nhwc() const noexcept { return profile == ModelProfile::AnimeGAN; }
	bool color_output() const noexcept { return nhwc() || profile == ModelProfile::IAT; }
	unsigned output_count() const noexcept { return profile == ModelProfile::IAT ? 3 : 1; }
	// The three IAT maps have equal shapes. Names, not enumeration
	// order, identify them. Reject unknown names and shapes.
	int output_slot(std::string_view name, const Shape &shape) const noexcept
	{
		if (profile != ModelProfile::IAT || shape != Shape{-1, 3, -1, -1})
			return -1;
		return name == "mul" ? 0 : name == "add" ? 1 : name == "enhanced" ? 2 : -1;
	}
	bool compact_compatible() const noexcept { return valid() && !color_output(); }
	unsigned output_channels() const noexcept { return color_output() ? 3 : 1; }
	Shape input_shape(uint32_t w, uint32_t h) const noexcept
	{
		return nhwc() ? Shape{1, h, w, 3} : Shape{1, 3, h, w};
	}
	Shape output_shape(uint32_t w, uint32_t h) const noexcept
	{
		return nhwc() ? Shape{1, h, w, 3} : Shape{1, output_channels(), h, w};
	}
	bool valid() const noexcept
	{
		switch (profile) {
		case ModelProfile::PiDiNet:
			return !width && !height;
		case ModelProfile::IAT:
		case ModelProfile::AnimeGAN:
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
		if (profile == ModelProfile::IAT)
			return input == "input" && in == Shape{-1, 3, -1, -1} && output_slot(output, out) == 2;
		if (nhwc())
			return input == "generator_input:0" && output == "generator/G_MODEL/out_layer/Tanh:0" &&
			       in == Shape{1, -1, -1, 3} && out == Shape{1, -1, -1, 3};
		return input == "input" && output == "output" && in == Shape{-1, 3, -1, -1} &&
		       out == Shape{-1, 1, -1, -1};
	}
	bool prepare(pixels::ImageView source, pixels::TensorView target) const noexcept
	{
		if (!valid())
			return false;
		if (nhwc()) {
			// Direct NHWC write using the same validated byte-domain Q8
			// sampler. No intermediate CHW tensor or RGB image.
			const auto n = pixels::detail::span(source.width, source.height, source.stride, 4);
			if (!target.width || !target.height || target.width > 1920 || target.height > 1080)
				return false;
			const size_t count = size_t(target.width) * target.height * 3;
			if (n > source.bytes || count > target.elements ||
			    reinterpret_cast<uintptr_t>(target.data) % alignof(float) ||
			    !pixels::detail::separate(source.data, n, target.data, count * sizeof(float)))
				return false;
			pixels::detail::visit_rgb(source, target.width, target.height,
						  [&](uint32_t x, uint32_t y, unsigned c, uint8_t v) {
							  target.data[(size_t(y) * target.width + x) * 3 + c] =
								  (float(v) / 255.f) * 2.f - 1.f;
						  });
			return true;
		}
		const bool edge = profile == ModelProfile::PiDiNet;
		// Canonical RGB helper: PiDiNet wants BGR, MODNet wants RGB.
		if (edge)
			source.bgra = !source.bgra;
		const bool unit = edge || profile == ModelProfile::IAT;
		const float scale = unit ? 1.f / 255.f : 2.f / 255.f, bias = unit ? 0.f : -1.f;
		return pixels::tensor(source, target, {{scale, scale, scale}, {bias, bias, bias}});
	}
	// Shared output policy: finite scalar probabilities or RGB tanh.
	// Validate the entire tensor before writing any destination byte.
	bool present(const float *values, size_t count, const uint8_t *rgba, uint8_t *out, uint32_t mw, uint32_t mh,
		     uint32_t w, uint32_t h, uint8_t bpp) const noexcept
	{
		if (!valid() || !values || !rgba || !out || !mw || !mh || mw > 640 || mh > 512 || !w || !h ||
		    w > 1920 || h > 1080 || (bpp != 4 && (bpp != 2 || !compact_compatible())) ||
		    count != size_t(mw) * mh * output_channels())
			return false;
		for (size_t i = 0; i < count; ++i)
			if (!std::isfinite(values[i]))
				return false;
		for (uint32_t y = 0; y < h; ++y)
			for (uint32_t x = 0; x < w; ++x) {
				const auto i = (size_t(y) * w + x) * 4,
					   j = (size_t(y) * mh / h) * mw + size_t(x) * mw / w;
				const auto alpha = rgba[i + 3];
				if (color_output()) {
					for (unsigned c = 0; c < 3; ++c) {
						const float value = nhwc() ? (values[j * 3 + c] + 1.f) * .5f
									   : values[size_t(c) * mw * mh + j];
						out[i + c] = uint8_t(std::clamp(value, 0.f, 1.f) * alpha + .5f);
					}
					out[i + 3] = alpha;
				} else {
					const auto gray = uint8_t(std::clamp(values[j], 0.f, 1.f) * alpha + .5f);
					if (bpp == 2) {
						out[i / 2] = gray;
						out[i / 2 + 1] = alpha;
					} else {
						out[i] = out[i + 1] = out[i + 2] = gray;
						out[i + 3] = alpha;
					}
				}
			}
		return true;
	}
	bool direct_gl_compatible() const noexcept { return valid(); }
};
} // namespace starter::runtime
