// Serialized physical-GPU transfer/model comparison. Not a live-filter
// benchmark; capture and output drawing are excluded, upload is admission.
#include "runtime/onnx-edge.hpp"
#include "runtime/rendered-rgba.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

using namespace starter::runtime;
using Clock = std::chrono::steady_clock;
struct Resources {
	gs_texture_t *source = nullptr, *full_output = nullptr, *small_output = nullptr;
	gs_texrender_t *reduced = nullptr;
	gs_stagesurf_t *full_stage = nullptr, *small_stage = nullptr;
	~Resources()
	{
		const GraphicsScope graphics;
		if (small_stage)
			gs_stagesurface_destroy(small_stage);
		if (full_stage)
			gs_stagesurface_destroy(full_stage);
		if (reduced)
			gs_texrender_destroy(reduced);
		if (small_output)
			gs_texture_destroy(small_output);
		if (full_output)
			gs_texture_destroy(full_output);
		if (source)
			gs_texture_destroy(source);
	}
};
static double cycle(OnnxEdge &model, Resources &r, bool small, uint32_t w, uint32_t h, std::vector<uint8_t> &in,
		    std::vector<uint8_t> &out)
{
	const auto begin = Clock::now();
	{
		const GraphicsScope graphics;
		auto *sample = r.source;
		if (small)
			sample = reduce_sdr_rgba(sample, r.reduced, obs_get_base_effect(OBS_EFFECT_DEFAULT), w, h);
		if (!sample)
			throw std::runtime_error("sample failed");
		auto *stage = small ? r.small_stage : r.full_stage;
		gs_stage_texture(stage, sample);
		uint8_t *mapped = nullptr;
		uint32_t stride = 0;
		if (!gs_stagesurface_map(stage, &mapped, &stride))
			throw std::runtime_error("map failed");
		const bool valid = mapped && stride >= w * 4;
		if (valid)
			for (uint32_t y = 0; y < h; ++y)
				std::memcpy(in.data() + size_t(y) * w * 4, mapped + size_t(y) * stride, size_t(w) * 4);
		gs_stagesurface_unmap(stage);
		if (!valid)
			throw std::runtime_error("invalid mapped rows");
	}
	if (!model.process(in.data(), out.data(), w, h))
		throw std::runtime_error("model failed");
	{
		const GraphicsScope graphics;
		if (!upload_packed_rgba(small ? r.small_output : r.full_output, out.data(), out.size(), w, h))
			throw std::runtime_error("upload failed");
	}
	return std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
}
static void exercise(OnnxEdge &model, uint32_t w, uint32_t h)
{
	const auto mw = model.model_width(), mh = model.model_height();
	if (mw > w || mh > h)
		throw std::runtime_error("model larger than benchmark source");
	std::vector<uint8_t> input(size_t(w) * h * 4), output(input.size()), small_input(size_t(mw) * mh * 4),
		small_output(small_input.size());
	for (uint32_t y = 0; y < h; ++y)
		for (uint32_t x = 0; x < w; ++x) {
			auto *p = input.data() + (size_t(y) * w + x) * 4;
			p[0] = uint8_t((x * 7 + y * 3) % 192);
			p[1] = uint8_t((y * 9) % 192);
			p[2] = uint8_t((x + y) % 192);
			p[3] = uint8_t(192 + (x + y) % 64);
		}
	Resources r;
	{
		const GraphicsScope graphics;
		const uint8_t *p = input.data();
		r.source = gs_texture_create(w, h, GS_RGBA, 1, &p, 0);
		r.full_output = gs_texture_create(w, h, GS_RGBA, 1, nullptr, GS_DYNAMIC);
		r.small_output = gs_texture_create(mw, mh, GS_RGBA, 1, nullptr, GS_DYNAMIC);
		r.reduced = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		r.full_stage = gs_stagesurface_create(w, h, GS_RGBA);
		r.small_stage = gs_stagesurface_create(mw, mh, GS_RGBA);
		if (!r.source || !r.full_output || !r.small_output || !r.reduced || !r.full_stage || !r.small_stage)
			throw std::runtime_error("resource allocation failed");
	}
	std::vector<double> full, small;
	for (unsigned i = 0; i < 12; ++i) {
		double a, b;
		if (i % 2) {
			b = cycle(model, r, true, mw, mh, small_input, small_output);
			a = cycle(model, r, false, w, h, input, output);
		} else {
			a = cycle(model, r, false, w, h, input, output);
			b = cycle(model, r, true, mw, mh, small_input, small_output);
		}
		if (i >= 2) {
			full.push_back(a);
			small.push_back(b);
		}
	}
	std::sort(full.begin(), full.end());
	std::sort(small.begin(), small.end());
	const auto a = (full[4] + full[5]) / 2, b = (small[4] + small[5]) / 2;
	std::printf(
		"Reduced staging %ux%u -> %ux%u: full %.3f ms, reduced %.3f ms, %.2fx; nominal round-trip %zu -> %zu bytes\n",
		w, h, mw, mh, a, b, a / b, input.size() * 2, small_input.size() * 2);
}
int main(int argc, char **argv)
{
	if (argc != 3 || !obs_startup("en-US", nullptr, nullptr))
		return 2;
	int result = 0;
	try {
		obs_video_info video{};
		video.graphics_module = "libobs-opengl.so";
		video.fps_num = 30;
		video.fps_den = 1;
		video.base_width = video.output_width = 64;
		video.base_height = video.output_height = 64;
		video.output_format = VIDEO_FORMAT_BGRA;
		video.colorspace = VIDEO_CS_709;
		video.range = VIDEO_RANGE_FULL;
		video.scale_type = OBS_SCALE_DISABLE;
		if (obs_reset_video(&video) != OBS_VIDEO_SUCCESS)
			throw std::runtime_error("OBS video initialization failed");
		OnnxEdge model(argv[1], argv[2], true, nullptr, true);
		exercise(model, 640, 360);
		exercise(model, 1920, 1080);
	} catch (const std::exception &e) {
		std::fprintf(stderr, "Benchmark failed: %s\n", e.what());
		result = 1;
	}
	obs_shutdown();
	return result;
}
