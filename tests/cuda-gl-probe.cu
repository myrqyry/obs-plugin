// Explicit physical-GPU qualification only. This synchronous experiment
// intentionally does NOT run on a production OBS render callback.
#include "runtime/cuda-gl-edge.cuh"
#include "runtime/rendered-rgba.hpp"
#include <thread>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <memory>
#include <exception>
#include <array>
#include <obs.h>
#include <graphics/vec4.h>
#include <cuda_runtime.h>
#include <cuda_gl_interop.h>
#include <cstdio>
#include <chrono>
#include <vector>
#include <stdexcept>

using starter::runtime::OnnxEdge;
using starter::runtime::ModelContract;
using namespace starter::runtime::cuda_gl;
struct Graphics {
	bool held = true;
	Graphics() { obs_enter_graphics(); }
	void leave()
	{
		obs_leave_graphics();
		held = false;
	}
	void enter()
	{
		obs_enter_graphics();
		held = true;
	}
	~Graphics()
	{
		if (held)
			obs_leave_graphics();
	}
};
struct Texture {
	gs_texture_t *p = nullptr;
	~Texture()
	{
		if (p)
			gs_texture_destroy(p);
	}
};
struct Stage {
	gs_stagesurf_t *p = nullptr;
	~Stage()
	{
		if (p)
			gs_stagesurface_destroy(p);
	}
};
struct Render {
	gs_texrender_t *p = nullptr;
	~Render()
	{
		if (p)
			gs_texrender_destroy(p);
	}
};
static void read_pixels_into(gs_texture_t *tex, gs_stagesurf_t *stage, unsigned w, unsigned h,
			     std::vector<uint8_t> &result)
{
	if (!stage || result.size() != size_t(w) * h * 4)
		throw std::runtime_error("invalid stage destination");
	gs_stage_texture(stage, tex);
	uint8_t *bytes = nullptr;
	uint32_t pitch = 0;
	if (!gs_stagesurface_map(stage, &bytes, &pitch))
		throw std::runtime_error("stage map failed");
	const bool valid = bytes && pitch >= w * 4;
	if (valid)
		for (unsigned y = 0; y < h; ++y)
			std::memcpy(result.data() + size_t(y) * w * 4, bytes + size_t(y) * pitch, w * 4);
	gs_stagesurface_unmap(stage);
	if (!valid)
		throw std::runtime_error("invalid stage rows");
}
static void render_pattern(gs_texrender_t *target, gs_texture_t *pattern, unsigned w, unsigned h)
{
	gs_texrender_reset(target);
	if (!gs_texrender_begin(target, w, h))
		throw std::runtime_error("render begin failed");
	gs_ortho(0, float(w), 0, float(h), -100, 100);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
	auto *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), pattern);
	while (gs_effect_loop(effect, "Draw"))
		gs_draw_sprite(pattern, 0, w, h);
	gs_blend_state_pop();
	gs_texrender_end(target);
}
// A persistent worker owns the session and CUDA state. The test waits
// outside the graphics context; a production scheduler must poll instead.
class Worker {
	std::mutex mutex;
	std::condition_variable changed;
	std::thread thread;
	bool ready = false, stopping = false, pending = false, done = false;
	std::exception_ptr error;
	const Mapping *job = nullptr;
	unsigned w = 0, h = 0;

public:
	Worker(const char *runtime, const char *model, ModelContract contract)
	{
		thread = std::thread([&, runtime, model, contract] {
			try {
				OnnxEdge bound(runtime, model, true, nullptr, true, contract);
				checked(cudaSetDevice(0));
				DeviceFlag flag;
				if (!bound.compute_stream())
					throw std::runtime_error("Private compute stream absent");
				std::unique_lock<std::mutex> lock(mutex);
				ready = true;
				changed.notify_all();
				while (!stopping) {
					changed.wait(lock, [&] { return pending || stopping; });
					if (stopping)
						break;
					auto *mapping = job;
					auto width = w, height = h;
					lock.unlock();
					std::exception_ptr failure;
					try {
						process(bound, *mapping, flag, width, height);
						if (bound.host_transfer_bytes())
							throw std::runtime_error(
								"Direct inference allocated host tensor buffers");
					} catch (...) {
						failure = std::current_exception();
					}
					lock.lock();
					error = failure;
					pending = false;
					done = true;
					changed.notify_all();
				}
			} catch (...) {
				std::lock_guard<std::mutex> lock(mutex);
				error = std::current_exception();
				ready = true;
				done = true;
				changed.notify_all();
			}
		});
		std::unique_lock<std::mutex> lock(mutex);
		changed.wait(lock, [&] { return ready; });
		if (error) {
			auto e = error;
			lock.unlock();
			thread.join();
			std::rethrow_exception(e);
		}
	}
	~Worker()
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		changed.notify_all();
		thread.join();
	}
	void run(const Mapping &mapping, unsigned width, unsigned height)
	{
		std::unique_lock<std::mutex> lock(mutex);
		job = &mapping;
		w = width;
		h = height;
		pending = true;
		done = false;
		error = nullptr;
		changed.notify_all();
		changed.wait(lock, [&] { return done; });
		if (error)
			std::rethrow_exception(error);
	}
};
// Test a warmed inference while a separate nonblocking stream has
// deliberately unfinished work. The callback never calls CUDA. A
// bounded watchdog releases it even if a regression waits globally.
template<class Run> static void check_stream_isolation(const char *label, Run run)
{
	struct Gate {
		std::atomic<bool> entered{false}, release{false}, timed_out{false};
	} gate;
	InteropStream unrelated;
	checked(cudaLaunchHostFunc(
		unrelated.p,
		[](void *opaque) {
			auto &g = *static_cast<Gate *>(opaque);
			g.entered.store(true, std::memory_order_release);
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
			while (!g.release.load(std::memory_order_acquire)) {
				if (std::chrono::steady_clock::now() >= deadline) {
					g.timed_out.store(true, std::memory_order_release);
					break;
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}
		},
		&gate));
	try {
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
		while (!gate.entered.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		if (!gate.entered.load(std::memory_order_acquire))
			throw std::runtime_error("Unrelated stream gate did not start");
		run();
		const auto status = cudaStreamQuery(unrelated.p);
		if (status != cudaErrorNotReady || gate.timed_out.load(std::memory_order_acquire))
			throw std::runtime_error("Inference did not finish independently of unrelated stream");
	} catch (...) {
		gate.release.store(true, std::memory_order_release);
		cudaStreamSynchronize(unrelated.p);
		throw;
	}
	gate.release.store(true, std::memory_order_release);
	checked(cudaStreamSynchronize(unrelated.p));
	std::printf("CUDA stream isolation: PASS (%s completed while unrelated stream was pending)\n", label);
}

static void check_bound_host(const char *runtime, const char *path)
{
	OnnxEdge bound(runtime, path, true, nullptr, true);
	const auto w = bound.model_width(), h = bound.model_height();
	std::vector<uint8_t> input(size_t(w) * h * 4, 127), first(input.size()), second(input.size());
	if (!bound.process(input.data(), first.data(), w, h))
		throw std::runtime_error("Bound host warmup failed");
	check_stream_isolation("bound host tensor transfers and inference", [&] {
		if (!bound.process(input.data(), second.data(), w, h) || first != second)
			throw std::runtime_error("Bound host result changed");
	});
}

static void exercise(Worker &worker, OnnxEdge &reference, unsigned w, unsigned h, bool isolate)
{
	std::vector<uint8_t> pattern(size_t(w) * h * 4), expected(pattern.size()), captured(pattern.size()),
		actual(pattern.size());
	Graphics graphics;
	require_matching_device();
	const uint8_t *initial = pattern.data();
	Texture seed{gs_texture_create(w, h, GS_RGBA, 1, &initial, GS_DYNAMIC)};
	Render input{gs_texrender_create(GS_RGBA, GS_ZS_NONE)};
	Texture output{gs_texture_create(w, h, GS_RGBA, 1, nullptr, 0)};
	Texture baseline{gs_texture_create(w, h, GS_RGBA, 1, nullptr, GS_DYNAMIC)};
	Render presentation{gs_texrender_create(GS_RGBA, GS_ZS_NONE)};
	Stage stage{gs_stagesurface_create(w, h, GS_RGBA)};
	if (!seed.p || !input.p || !output.p || !baseline.p || !presentation.p || !stage.p)
		throw std::runtime_error("texture allocation failed");
	// Force texrender allocation before registration. Resource identity
	// must remain stable while registered.
	render_pattern(input.p, seed.p, w, h);
	auto *source = gs_texrender_get_texture(input.p);
	Registered in(source), out(output.p);
	InteropStream interop;
	unsigned flags = 0;
	checked(cudaStreamGetFlags(interop.p, &flags));
	if (flags != cudaStreamNonBlocking)
		throw std::runtime_error("Interop stream is blocking");
	bool rejected = false;
	try {
		Mapping invalid(in, in, interop);
	} catch (const std::runtime_error &) {
		rejected = true;
	}
	if (!rejected)
		throw std::runtime_error("aliased graphics resources accepted");
	std::vector<double> direct_times, baseline_times;
	for (unsigned frame = 0; frame < 7; ++frame) {
		for (unsigned y = 0; y < h; ++y)
			for (unsigned x = 0; x < w; ++x) {
				auto i = (size_t(y) * w + x) * 4;
				auto alpha = uint8_t(128 + (x + y) % 128);
				pattern[i] = uint8_t(((x * 7 + frame * 49) % 256) * unsigned(alpha) / 255);
				pattern[i + 1] = uint8_t(((y * 11 + frame * 17) % 256) * unsigned(alpha) / 255);
				pattern[i + 2] = uint8_t(((x + y * 3) % 256) * unsigned(alpha) / 255);
				pattern[i + 3] = alpha;
			}
		gs_texture_set_image(seed.p, pattern.data(), w * 4, false);
		render_pattern(input.p, seed.p, w, h);
		if (gs_texrender_get_texture(input.p) != source)
			throw std::runtime_error("registered texture replaced");
		// Comparable serialized baseline: staged map/copy, host-backed
		// CUDA model, dynamic texture upload. No allocation per frame for
		// host pixel buffers, stage, or upload texture.
		auto begin = std::chrono::steady_clock::now();
		read_pixels_into(source, stage.p, w, h, captured);
		graphics.leave();
		try {
			if (!reference.process(captured.data(), expected.data(), w, h))
				throw std::runtime_error("reference failed");
		} catch (...) {
			graphics.enter();
			throw;
		}
		graphics.enter();
		if (!starter::runtime::upload_packed_rgba(baseline.p, expected.data(), expected.size(), w, h))
			throw std::runtime_error("baseline upload failed");
		auto baseline_ms =
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
		begin = std::chrono::steady_clock::now();
		{
			Mapping map(in, out, interop);
			graphics.leave();
			try {
				if (isolate && frame == 1 && w == 127)
					check_stream_isolation("actual mapped inference",
							       [&] { worker.run(map, w, h); });
				else
					worker.run(map, w, h);
			} catch (...) {
				graphics.enter();
				throw;
			}
			graphics.enter();
			map.finish();
		}
		auto direct_ms =
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
		if (frame > 0 && !(isolate && frame == 1 && w == 127)) {
			direct_times.push_back(direct_ms);
			baseline_times.push_back(baseline_ms);
		}
		// Actual OBS draw of the unregistered-for-access output texture;
		// the stage readback below is verification only.
		render_pattern(presentation.p, output.p, w, h);
		read_pixels_into(gs_texrender_get_texture(presentation.p), stage.p, w, h, actual);

		unsigned max_diff = 0;
		for (size_t i = 0; i < actual.size(); ++i)
			max_diff = std::max(max_diff, unsigned(std::abs(int(actual[i]) - int(expected[i]))));
		if (max_diff > (isolate ? 1u : 2u))
			throw std::runtime_error("GPU texture result differs from CPU reference: " +
						 std::to_string(max_diff));
		std::printf("CUDA GL frame %u %ux%u max_byte_diff=%u\n", frame, w, h, max_diff);
	}
	std::sort(direct_times.begin(), direct_times.end());
	std::sort(baseline_times.begin(), baseline_times.end());
	std::printf(
		"CUDA GL texture round trip: PASS (%ux%u, warm median baseline %.3f ms, direct %.3f ms; 5 or 6 samples, excludes capture and validation draw/readback)\n",
		w, h, (baseline_times[(baseline_times.size() - 1) / 2] + baseline_times[baseline_times.size() / 2]) / 2,
		(direct_times[(direct_times.size() - 1) / 2] + direct_times[direct_times.size() / 2]) / 2);
}
int main(int argc, char **argv)
{
	if (argc != 3 && argc != 4)
		return 2;
	if (!obs_startup("en-US", nullptr, nullptr))
		return 3;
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
			throw std::runtime_error("OBS video init failed");
		const auto contract = ModelContract::from_id(argc == 4 ? std::stoll(argv[3]) : 0);
		if (contract.profile == starter::runtime::ModelProfile::PiDiNet)
			check_bound_host(argv[1], argv[2]);
		OnnxEdge reference(argv[1], argv[2], true, nullptr, false, contract);
		Worker worker(argv[1], argv[2], contract);
		const bool isolate = contract.profile == starter::runtime::ModelProfile::PiDiNet;
		exercise(worker, reference, 127, 73, isolate);
		exercise(worker, reference, 160, 96, isolate);
		exercise(worker, reference, 1920, 1080, isolate);
		exercise(worker, reference, 1080, 1920, isolate);
	} catch (const std::exception &e) {
		std::fprintf(stderr, "CUDA GL probe: %s\n", e.what());
		result = 1;
	}
	obs_shutdown();
	return result;
}
