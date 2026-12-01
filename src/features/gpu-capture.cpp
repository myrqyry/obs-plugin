#include <obs-module.h>
#include <graphics/vec4.h>
#include "../runtime/captured-frame-meter.hpp"
#include "../runtime/graphics-scope.hpp"

#include <algorithm>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>

namespace {
using Meter = starter::runtime::CapturedFrameMeter<>;
using Clock = Meter::Clock;
using namespace std::chrono_literals;
constexpr auto id = STARTER_MODULE_ID ".gpu-capture";
constexpr uint32_t max_width = 1920, max_height = 1080;

struct Capture {
	obs_source_t *const source;
	Meter meter;
	std::atomic<uint32_t> rate{5};
	std::atomic<uint64_t> staged{0}, mapped{0}, failures{0};
	std::mutex mutex;
	std::condition_variable changed;
	bool stopping = false;
	std::thread worker;

	// Graphics-context lane only. Never transfer a mapped GPU address or
	// staging surface to the worker. One outstanding stage, one map attempt.
	gs_texrender_t *target = nullptr;
	gs_stagesurf_t *surface = nullptr;
	uint32_t width = 0, height = 0;
	uint64_t epoch = 0, pending_epoch = 0;
	bool pending = false, supported = false;
	Clock::time_point captured{}, next_stage{};

	Capture(obs_source_t *s, uint32_t fps) : source(s), rate(fps)
	{
		worker = std::thread([this] {
			std::unique_lock<std::mutex> lock(mutex);
			while (!stopping) {
				lock.unlock();
				meter.process_one();
				lock.lock();
				changed.wait_for(lock, 5ms, [this] { return stopping; });
			}
		});
	}
	~Capture()
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		changed.notify_one();
		worker.join();
		const starter::runtime::GraphicsScope graphics;
		if (surface)
			gs_stagesurface_destroy(surface);
		if (target)
			gs_texrender_destroy(target);
	}
	void reset_graphics() noexcept
	{
		pending = false;
		if (surface) {
			gs_stagesurface_destroy(surface);
			surface = nullptr;
		}
		if (target) {
			gs_texrender_destroy(target);
			target = nullptr;
		}
		width = height = 0;
		next_stage = {};
	}
	void fault(Clock::time_point now) noexcept
	{
		failures.fetch_add(1, std::memory_order_relaxed);
		if (auto next = meter.invalidate_if_current(epoch))
			epoch = *next;
		reset_graphics();
		next_stage = now + 1s;
	}
};

uint32_t get_rate(obs_data_t *settings)
{
	return static_cast<uint32_t>(std::clamp<long long>(obs_data_get_int(settings, "rate"), 0, 10));
}
void invalidate_signal(void *opaque, calldata_t *)
{
	static_cast<Capture *>(opaque)->meter.invalidate();
}
void removed(void *opaque, obs_source_t *)
{
	static_cast<Capture *>(opaque)->meter.invalidate();
}
long long counter(uint64_t value)
{
	return static_cast<long long>(std::min(value, static_cast<uint64_t>(std::numeric_limits<long long>::max())));
}
void status(void *opaque, calldata_t *args)
{
	auto &state = *static_cast<Capture *>(opaque);
	const auto rate = state.rate.load(std::memory_order_acquire);
	auto r = rate ? state.meter.read(Clock::now()) : Meter::Reading{};
	calldata_set_bool(args, "available", r.available);
	calldata_set_int(args, "sequence", counter(r.sequence));
	calldata_set_int(args, "width", r.width);
	calldata_set_int(args, "height", r.height);
	calldata_set_int(args, "age_ms", r.age_ms);
	calldata_set_float(args, "red", r.red);
	calldata_set_float(args, "green", r.green);
	calldata_set_float(args, "blue", r.blue);
	calldata_set_float(args, "alpha", r.alpha);
	calldata_set_int(args, "staged", counter(state.staged.load(std::memory_order_relaxed)));
	calldata_set_int(args, "mapped", counter(state.mapped.load(std::memory_order_relaxed)));
	calldata_set_int(args, "failures", counter(state.failures.load(std::memory_order_relaxed)));
	calldata_set_int(args, "superseded", counter(state.meter.superseded()));
	calldata_set_int(args, "rate", rate);
}
void *create(obs_data_t *settings, obs_source_t *source)
{
	try {
		auto state = std::make_unique<Capture>(source, get_rate(settings));
		signal_handler_connect(obs_source_get_signal_handler(source), "enable", invalidate_signal, state.get());
		proc_handler_add(obs_source_get_proc_handler(source),
				 "void starter_gpu_capture_v1(out bool available, out int sequence, out int width, "
				 "out int height, out int age_ms, out float red, out float green, out float blue, "
				 "out float alpha, out int staged, out int mapped, out int failures, out int superseded, out int rate)",
				 status, state.get());
		return state.release();
	} catch (...) {
		blog(LOG_ERROR, "[%s] Could not allocate/start GPU capture worker", STARTER_MODULE_ID);
		return nullptr;
	}
}
void destroy(void *opaque)
{
	auto *state = static_cast<Capture *>(opaque);
	signal_handler_disconnect(obs_source_get_signal_handler(state->source), "enable", invalidate_signal, state);
	delete state;
}
void update(void *opaque, obs_data_t *settings)
{
	auto &state = *static_cast<Capture *>(opaque);
	const auto rate = get_rate(settings);
	if (state.rate.exchange(rate, std::memory_order_acq_rel) != rate)
		state.meter.invalidate();
}
const char *name(void *) { return obs_module_text("GpuCapture.Name"); }
void defaults(obs_data_t *settings) { obs_data_set_default_int(settings, "rate", 5); }
obs_properties_t *properties(void *)
{
	auto *props = obs_properties_create();
	obs_properties_add_int_slider(props, "rate", obs_module_text("GpuCapture.Rate"), 0, 10, 1);
	obs_properties_add_text(props, "description", obs_module_text("GpuCapture.Info"), OBS_TEXT_INFO);
	return props;
}
enum gs_color_space color_space(void *opaque, size_t count, const enum gs_color_space *preferred)
{
	auto &state = *static_cast<Capture *>(opaque);
	auto *target = obs_filter_get_target(state.source);
	return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

void draw_texture(gs_texture_t *texture, gs_effect_t *effect, uint32_t width, uint32_t height)
{
	const bool linear = gs_get_linear_srgb();
	const starter::runtime::FramebufferSrgbScope srgb(linear);
	const starter::runtime::BlendScope blend;
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	auto *image = gs_effect_get_param_by_name(effect, "image");
	if (linear)
		gs_effect_set_texture_srgb(image, texture);
	else
		gs_effect_set_texture(image, texture);
	while (gs_effect_loop(effect, "Draw"))
		gs_draw_sprite(texture, 0, width, height);
}
void render(void *opaque, gs_effect_t *)
{
	auto &state = *static_cast<Capture *>(opaque);
	auto *target = obs_filter_get_target(state.source);
	if (!target || !obs_filter_get_parent(state.source))
		return;
	const uint32_t width = obs_source_get_base_width(target);
	const uint32_t height = obs_source_get_base_height(target);
	const enum gs_color_space spaces[] = {GS_CS_SRGB, GS_CS_SRGB_16F, GS_CS_709_EXTENDED, GS_CS_709_SCRGB};
	const auto space = color_space(opaque, 4, spaces);
	const auto epoch = state.meter.generation();
	const auto rate = state.rate.load(std::memory_order_acquire);
	const auto now = Clock::now();
	if (state.epoch != epoch) {
		state.reset_graphics();
		state.epoch = epoch;
		state.supported = false;
	}
	auto *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	if (!rate || !width || !height || width > max_width || height > max_height ||
	    space != GS_CS_SRGB || gs_get_color_space() != GS_CS_SRGB || !effect ||
	    !gs_effect_get_param_by_name(effect, "image") || !gs_effect_get_technique(effect, "Draw")) {
		if (state.supported) {
			if (auto next = state.meter.invalidate_if_current(state.epoch))
				state.epoch = *next;
			state.reset_graphics();
			state.supported = false;
		}
		obs_source_skip_video_filter(state.source);
		return;
	}
	if (!state.supported || state.width != width || state.height != height) {
		// Retire old staging and measurements on a geometry transition.
		const auto backoff = state.next_stage;
		state.reset_graphics();
		state.next_stage = backoff > now ? backoff : now;
		auto next = state.meter.invalidate_if_current(state.epoch);
		if (!next) {
			state.supported = false;
			obs_source_skip_video_filter(state.source);
			return;
		}
		state.epoch = *next;
		state.supported = true;
		state.width = width;
		state.height = height;
	}

	// Do not map in the staging invocation. Even a later map can block
	// on the driver; OBS exposes no portable readiness/fence query here.
	if (state.pending && now - state.captured >= 16ms) {
		state.pending = false;
		if (state.pending_epoch == state.meter.generation() &&
		    now - state.captured < Meter::freshness) {
			uint8_t *bytes = nullptr;
			uint32_t stride = 0;
			const bool mapped = gs_stagesurface_map(state.surface, &bytes, &stride);
			const bool copied = mapped && state.meter.offer(bytes, stride, width, height,
									 state.pending_epoch, state.captured);
			if (mapped)
				gs_stagesurface_unmap(state.surface);
			if (copied)
				state.mapped.fetch_add(1, std::memory_order_relaxed);
			else {
				state.fault(now);
				obs_source_skip_video_filter(state.source);
				return;
			}
		}
	}
	if (state.pending || now < state.next_stage) {
		obs_source_skip_video_filter(state.source);
		return;
	}
	if (!state.target)
		state.target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!state.surface)
		state.surface = gs_stagesurface_create(width, height, GS_RGBA);
	if (!state.target || !state.surface) {
		state.fault(now);
		obs_source_skip_video_filter(state.source);
		return;
	}
	gs_texrender_reset(state.target);
	if (!gs_texrender_begin(state.target, width, height)) {
		state.fault(now);
		obs_source_skip_video_filter(state.source);
		return;
	}
	{
		const starter::runtime::BlendScope blend;
		struct vec4 clear;
		vec4_zero(&clear);
		gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
		gs_ortho(0, static_cast<float>(width), 0, static_cast<float>(height), -100, 100);
		gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		// Let OBS pick the appropriate immediate upstream rendering path.
		obs_source_skip_video_filter(state.source);
	}
	gs_texrender_end(state.target);
	auto *texture = gs_texrender_get_texture(state.target);
	if (!texture) {
		state.fault(now);
		obs_source_skip_video_filter(state.source);
		return;
	}
	draw_texture(texture, effect, width, height);
	gs_stage_texture(state.surface, texture);
	state.pending = true;
	state.pending_epoch = state.epoch;
	state.captured = now;
	state.next_stage = now + std::chrono::milliseconds(1000 / rate);
	state.staged.fetch_add(1, std::memory_order_relaxed);
}
} // namespace

extern "C" void starter_register_gpu_capture(void)
{
	obs_source_info info{};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_SRGB;
	info.get_name = name;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_defaults = defaults;
	info.get_properties = properties;
	info.video_render = render;
	info.video_get_color_space = color_space;
	info.filter_remove = removed;
	obs_register_source(&info);
}
