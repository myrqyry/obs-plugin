#include "runtime/onnx-edge.hpp"
#include "runtime/rendered-rgba.hpp"
#include <cstdlib>
#include <cstdio>
#include <vector>
extern "C" bool starter_test_onnx_expected(uint8_t *out, uint32_t w, uint32_t h) noexcept
{
	try {
		const char *runtime = std::getenv("STARTER_ONNX_RUNTIME"),
			   *model = std::getenv("STARTER_TEST_ONNX_MODEL");
		const char *provider = std::getenv("STARTER_TEST_ONNX_PROVIDER");
		if (!runtime || !model || !provider)
			return false;
		starter::runtime::OnnxEdge session(runtime, model, std::string(provider) == "cuda");
		std::vector<uint8_t> input(size_t(w) * h * 4);
		for (size_t i = 0; i < input.size(); i += 4) {
			input[i] = 100;
			input[i + 1] = 50;
			input[i + 2] = 20;
			input[i + 3] = 255;
		}
		return session.process(input.data(), out, w, h);
	} catch (const std::exception &e) {
		std::fprintf(stderr, "Expected ONNX frame failed: %s\n", e.what());
		return false;
	}
}

// Real GPU sampling of nonuniform premultiplied bytes. The 2:1 ratio
// places each sample halfway between four source pixels; compare all
// four channels, including alpha, to an independent arithmetic reference.
extern "C" bool starter_test_gpu_reduce() noexcept
{
	using namespace starter::runtime;
	const GraphicsScope graphics;
	constexpr uint32_t w = 18, h = 14, dw = w / 2, dh = h / 2;
	uint8_t pixels[w * h * 4];
	for (uint32_t y = 0; y < h; ++y)
		for (uint32_t x = 0; x < w; ++x) {
			auto *p = pixels + (y * w + x) * 4;
			p[0] = uint8_t(x * 6 + y * 3);
			p[1] = uint8_t(y * 7);
			p[2] = uint8_t(x * 5);
			p[3] = uint8_t(128 + x * 3 + y * 2);
		}
	const uint8_t *initial = pixels;
	auto *input = gs_texture_create(w, h, GS_RGBA, 1, &initial, 0);
	auto *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	auto *stage = gs_stagesurface_create(dw, dh, GS_RGBA);
	auto *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	const bool previous = gs_framebuffer_srgb_enabled();
	bool ok = input && target && stage && effect;
	if (ok) {
		gs_enable_framebuffer_srgb(true);
		auto *reduced = reduce_sdr_rgba(input, target, effect, dw, dh);
		ok = reduced && gs_framebuffer_srgb_enabled() && gs_texture_get_width(reduced) == dw &&
		     gs_texture_get_height(reduced) == dh;
		gs_enable_framebuffer_srgb(previous);
		if (ok) {
			gs_stage_texture(stage, reduced);
			uint8_t *data = nullptr;
			uint32_t stride = 0;
			if (gs_stagesurface_map(stage, &data, &stride)) {
				ok = data && stride >= dw * 4;
				for (uint32_t y = 0; ok && y < dh; ++y)
					for (uint32_t x = 0; ok && x < dw; ++x)
						for (unsigned c = 0; c < 4; ++c) {
							const auto i = (2 * y * w + 2 * x) * 4 + c;
							const int expected =
								(pixels[i] + pixels[i + 4] + pixels[i + w * 4] +
								 pixels[i + w * 4 + 4] + 2) /
								4;
							if (std::abs(int(data[y * stride + x * 4 + c]) - expected) > 1)
								ok = false;
						}
				gs_stagesurface_unmap(stage);
			} else
				ok = false;
		}
	}
	if (stage)
		gs_stagesurface_destroy(stage);
	if (target)
		gs_texrender_destroy(target);
	if (input)
		gs_texture_destroy(input);
	std::fprintf(stderr, "GPU reduced RGBA sampling: %s (2:1 patterned input, alpha, sRGB state)\n",
		     ok ? "PASS" : "FAIL");
	return ok;
}
extern "C" bool starter_test_onnx_reduced_expected(uint8_t *out, uint32_t *width, uint32_t *height) noexcept
{
	try {
		const char *runtime = std::getenv("STARTER_ONNX_RUNTIME"),
			   *model = std::getenv("STARTER_TEST_ONNX_MODEL"),
			   *provider = std::getenv("STARTER_TEST_ONNX_PROVIDER");
		if (!runtime || !model || !provider)
			return false;
		starter::runtime::OnnxEdge session(runtime, model, std::string(provider) == "cuda");
		const uint32_t w = session.model_width(), h = session.model_height();
		*width = w;
		*height = h;
		std::vector<uint8_t> input(size_t(w) * h * 4), edges(input.size());
		for (size_t i = 0; i < input.size(); i += 4) {
			input[i] = 100;
			input[i + 1] = 50;
			input[i + 2] = 20;
			input[i + 3] = 255;
		}
		if (!session.process(input.data(), edges.data(), w, h))
			return false;
		// Reference for 2x linear presentation, top-left 16x16 region.
		for (uint32_t y = 0; y < 16; ++y)
			for (uint32_t x = 0; x < 16; ++x) {
				const float sx = std::max(0.f, (x + .5f) * .5f - .5f),
					    sy = std::max(0.f, (y + .5f) * .5f - .5f);
				const uint32_t a = uint32_t(sx), b = std::min(a + 1, w - 1), c = uint32_t(sy),
					       d = std::min(c + 1, h - 1);
				const float wx = sx - a, wy = sy - c;
				for (unsigned ch = 0; ch < 4; ++ch) {
					const auto at = [&](uint32_t px, uint32_t py) {
						return float(edges[(size_t(py) * w + px) * 4 + ch]);
					};
					out[(y * 16 + x) * 4 + ch] =
						uint8_t((at(a, c) * (1 - wx) + at(b, c) * wx) * (1 - wy) +
							(at(a, d) * (1 - wx) + at(b, d) * wx) * wy + .5f);
				}
			}
		return true;
	} catch (const std::exception &e) {
		std::fprintf(stderr, "Reduced model reference: %s\n", e.what());
		return false;
	}
}
