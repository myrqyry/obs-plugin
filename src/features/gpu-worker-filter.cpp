#include <obs-module.h>
#include <graphics/vec4.h>
#include <util/bmem.h>
#include "../runtime/rendered-frame-processor.hpp"
#include "../runtime/realtime-snapshot.hpp"
#include "../runtime/rendered-rgba.hpp"

#ifdef STARTER_ONNX_EDGE
#include "../runtime/onnx-edge.hpp"
#include <cstdlib>
#endif
#include <algorithm>
#include "../runtime/worker-wake.hpp"
#include <limits>
#include <mutex>
#include <thread>

namespace {
using Pipe = starter::runtime::RenderedFrameProcessor<>;
using Clock = Pipe::Clock;
using namespace std::chrono_literals;
constexpr auto id = STARTER_MODULE_ID ".gpu-worker-filter";

enum class RenderOutcome : uint64_t { waiting, presented, no_target, geometry, color_space, effect, fault, stale };
static_assert(std::atomic<uint64_t>::is_always_lock_free);

struct WorkerFilter {
	obs_source_t *const source;
	Pipe pipe;
	starter::runtime::RealtimeSnapshot<Pipe::Info> visible;
	std::atomic<uint64_t> uploads{0}, allocations{0}, draws{0};
	std::atomic<uint32_t> rate{5};
	std::atomic<uint64_t> staged{0}, mapped{0}, failures{0};
	// Last render observation is tagged with the existing pipeline generation.
	std::atomic<uint64_t> observation{0};
	void observe(RenderOutcome outcome, uint64_t generation) noexcept
	{
		observation.store((generation << 8) | uint64_t(outcome), std::memory_order_relaxed);
	}
	std::mutex mutex;
	starter::runtime::WorkerWake wake;
	bool stopping = false;
	std::thread worker;

#ifdef STARTER_ONNX_EDGE
	// Protected by the control mutex. Only the worker owns the session.
	std::array<char, 4096> requested_model{};
	bool requested_cuda = false, requested_binding = false;
	long long requested_profile = 0;
	std::atomic<bool> model_compact{false}, model_bound{false}, reduced{false}, compact{false};
	std::atomic<uint32_t> model_geometry{0};
	std::atomic<uint64_t> revision{0};
	std::atomic<unsigned> model_state{0}; // demo, loading, CPU, CUDA, error
	std::atomic<uint64_t> model_runs{0}, model_errors{0};
#endif

	// Graphics-context lane only. Never transfer a mapped GPU address or
	// staging surface to the worker. One outstanding stage, one map attempt.
	gs_texrender_t *target = nullptr, *reduction = nullptr;
	gs_stagesurf_t *surface = nullptr;
	gs_texture_t *uploaded = nullptr;
	gs_texrender_t *expanded = nullptr;
	gs_effect_t *unpack_effect = nullptr;
	uint8_t output_bpp = 4;
	Pipe::Info uploaded_info{};
	uintptr_t last_target = 0; // identity only; no borrowed pointer retained
	uint32_t width = 0, height = 0, sample_width = 0, sample_height = 0;
	uint64_t epoch = 0, pending_epoch = 0;
	bool pending = false, supported = false;
	Clock::time_point captured{}, next_stage{};

#ifdef STARTER_ONNX_EDGE
	// Overlong paths are a rejected model request, never empty/demo.
	static void set_model_path(std::array<char, 4096> &out, const char *path) noexcept
	{
		out.fill(0);
		if (!path)
			return;
		const size_t size = strnlen(path, out.size());
		if (size == out.size()) {
			std::memcpy(out.data(), "invalid-overlong-model-path", 27);
			return;
		}
		std::memcpy(out.data(), path, size);
	}
#endif
	WorkerFilter(obs_source_t *s, uint32_t fps, obs_data_t *settings) : source(s), rate(fps)
	{
#ifdef STARTER_ONNX_EDGE
		set_model_path(requested_model, obs_data_get_string(settings, "model"));
		requested_cuda = obs_data_get_bool(settings, "cuda");
		requested_binding = obs_data_get_bool(settings, "binding");
		requested_profile = obs_data_get_int(settings, "model_profile");
		reduced.store(obs_data_get_bool(settings, "reduced"));
		compact.store(obs_data_get_bool(settings, "compact"));
		model_state.store(requested_model[0] ? 1 : 0);
#else
		(void)settings;
#endif
		worker = std::thread([this] {
			std::unique_lock<std::mutex> lock(mutex);
#ifdef STARTER_ONNX_EDGE
			std::unique_ptr<starter::runtime::OnnxEdge> model;
			uint64_t applied = std::numeric_limits<uint64_t>::max();
			bool demo = true;
#endif
			while (!stopping) {
#ifdef STARTER_ONNX_EDGE
				const auto request = revision.load(std::memory_order_acquire);
				if (request != applied) {
					const auto path = requested_model;
					const bool cuda = requested_cuda, bound = requested_binding;
					const auto profile = requested_profile;
					lock.unlock();
					model.reset();
					demo = path[0] == 0;
					unsigned result = 0;
					if (!demo) {
						try {
							const char *runtime = std::getenv("STARTER_ONNX_RUNTIME");
							if (!runtime)
								throw std::runtime_error(
									"STARTER_ONNX_RUNTIME not configured");
							if (profile < 0 || profile > 3)
								throw std::runtime_error("Unknown model profile");
							using Contract = starter::runtime::ModelContract;
							const auto contract = profile == 0   ? Contract::pidinet()
									      : profile == 1 ? Contract::modnet()
									      : profile == 2 ? Contract::animegan()
											     : Contract::iat();
							model = std::make_unique<starter::runtime::OnnxEdge>(
								runtime, path.data(), cuda, nullptr, bound, contract);
							result = cuda ? 3 : 2;
						} catch (const std::exception &e) {
							result = 4;
							blog(LOG_WARNING, "[%s] ONNX edge setup failed: %s",
							     STARTER_MODULE_ID, e.what());
						}
					}
					lock.lock();
					if (stopping)
						break;
					applied = request;
					if (revision.load(std::memory_order_acquire) == request) {
						model_compact.store(model && model->compact_compatible(),
								    std::memory_order_release);
						model_bound.store(model && model->device_bound(),
								  std::memory_order_release);
						model_geometry.store(model ? (model->model_width() |
									      (model->model_height() << 16))
									   : 0,
								     std::memory_order_release);
						model_state.store(result, std::memory_order_release);
						if (result == 4)
							model_errors.fetch_add(1, std::memory_order_relaxed);
					}
				}
				lock.unlock();
				pipe.process_one([&](const Pipe::Info &info, const uint8_t *in, uint8_t *out) noexcept {
					if (revision.load(std::memory_order_acquire) != applied)
						return false;
					if (demo) {
						if (info.output_bpp != 4)
							return false;
						starter::runtime::pixels::gray(
							in, out, size_t(info.width) * info.height, 100, false);
						return revision.load(std::memory_order_acquire) == applied;
					}
					if (!model)
						return false;
					try {
						if (!model->process(in, out, info.width, info.height, info.output_bpp))
							throw std::runtime_error("Frame preprocessing rejected");
						model_runs.fetch_add(1, std::memory_order_relaxed);
						return revision.load(std::memory_order_acquire) == applied;
					} catch (const std::exception &e) {
						blog(LOG_WARNING, "[%s] ONNX edge run failed: %s", STARTER_MODULE_ID,
						     e.what());
						model.reset();
						std::lock_guard<std::mutex> guard(mutex);
						if (revision.load(std::memory_order_acquire) == applied) {
							model_bound.store(false, std::memory_order_release);
							model_geometry.store(0, std::memory_order_release);
							model_state.store(4, std::memory_order_release);
							model_errors.fetch_add(1, std::memory_order_relaxed);
							pipe.invalidate();
						}
						return false;
					}
				});
#else
				lock.unlock();
				pipe.process_one();
#endif
				if (!wake.wait())
					break;
				lock.lock();
			}
		});
	}
	~WorkerFilter()
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		wake.stop();
		worker.join();
		const starter::runtime::GraphicsScope graphics;
		reset_graphics();
		if (unpack_effect)
			gs_effect_destroy(unpack_effect);
	}
	void reset_graphics() noexcept
	{
		pending = false;
		uploaded_info = {};
		if (expanded) {
			gs_texrender_destroy(expanded);
			expanded = nullptr;
		}
		if (uploaded) {
			gs_texture_destroy(uploaded);
			uploaded = nullptr;
		}
		if (surface) {
			gs_stagesurface_destroy(surface);
			surface = nullptr;
		}
		if (target) {
			gs_texrender_destroy(target);
			target = nullptr;
		}
		if (reduction) {
			gs_texrender_destroy(reduction);
			reduction = nullptr;
		}
		width = height = sample_width = sample_height = 0;
		next_stage = {};
	}
	void fault(Clock::time_point now) noexcept
	{
		failures.fetch_add(1, std::memory_order_relaxed);
		if (auto next = pipe.invalidate_if_current(epoch))
			epoch = *next;
		reset_graphics();
		next_stage = now + 1s;
		observe(RenderOutcome::fault, epoch);
	}
};

uint32_t get_rate(obs_data_t *settings)
{
	return static_cast<uint32_t>(std::clamp<long long>(obs_data_get_int(settings, "rate"), 0, 10));
}
void invalidate_signal(void *opaque, calldata_t *)
{
	static_cast<WorkerFilter *>(opaque)->pipe.invalidate();
}
void removed(void *opaque, obs_source_t *)
{
	static_cast<WorkerFilter *>(opaque)->pipe.invalidate();
}
long long counter(uint64_t value)
{
	return static_cast<long long>(std::min(value, static_cast<uint64_t>(std::numeric_limits<long long>::max())));
}
void status(void *opaque, calldata_t *args)
{
	auto &state = *static_cast<WorkerFilter *>(opaque);
	const auto rate = state.rate.load(std::memory_order_acquire);
	Pipe::Info r{};
	const auto now = Clock::now();
	const bool available = rate && state.visible.read(r) && state.pipe.fresh(r, r.width, r.height, now);
	calldata_set_bool(args, "available", available);
	calldata_set_int(args, "sequence", available ? counter(r.sequence) : 0);
	calldata_set_int(args, "width", available ? r.source_width : 0);
	calldata_set_int(args, "height", available ? r.source_height : 0);
	calldata_set_int(args, "sample_width", available ? r.width : 0);
	calldata_set_int(args, "sample_height", available ? r.height : 0);
	calldata_set_int(args, "output_bpp", available ? r.output_bpp : 0);
	calldata_set_int(args, "age_ms",
			 available ? std::chrono::duration_cast<std::chrono::milliseconds>(now - r.captured).count()
				   : -1);
	calldata_set_int(args, "staged", counter(state.staged.load(std::memory_order_relaxed)));
	calldata_set_int(args, "mapped", counter(state.mapped.load(std::memory_order_relaxed)));
	calldata_set_int(args, "failures", counter(state.failures.load(std::memory_order_relaxed)));
	calldata_set_int(args, "uploads", counter(state.uploads.load(std::memory_order_relaxed)));
	calldata_set_int(args, "allocations", counter(state.allocations.load(std::memory_order_relaxed)));
	calldata_set_int(args, "draws", counter(state.draws.load(std::memory_order_relaxed)));
	calldata_set_int(args, "completed", counter(state.pipe.completed()));
	calldata_set_int(args, "superseded", counter(state.pipe.superseded()));
	calldata_set_int(args, "replaced", counter(state.pipe.replaced()));
	calldata_set_int(args, "rate", rate);
#ifdef STARTER_ONNX_EDGE
	calldata_set_int(args, "model_state", state.model_state.load(std::memory_order_acquire));
	calldata_set_bool(args, "model_bound", state.model_bound.load(std::memory_order_acquire));
	calldata_set_int(args, "model_runs", counter(state.model_runs.load(std::memory_order_relaxed)));
	calldata_set_int(args, "model_errors", counter(state.model_errors.load(std::memory_order_relaxed)));
#else
	calldata_set_int(args, "model_state", 0);
	calldata_set_bool(args, "model_bound", false);
	calldata_set_int(args, "model_runs", 0);
	calldata_set_int(args, "model_errors", 0);
#endif
}
struct RuntimeReading {
	const char *reason;
	const char *locale;
};
RuntimeReading runtime_reading(WorkerFilter &state)
{
	if (!obs_source_enabled(state.source))
		return {"disabled", "GpuWorker.StatusDisabled"};
	if (!state.rate.load(std::memory_order_acquire))
		return {"rate_zero", "GpuWorker.StatusRateZero"};
#ifdef STARTER_ONNX_EDGE
	const auto mode = state.model_state.load(std::memory_order_acquire);
	if (mode == 1)
		return {"model_loading", "GpuWorker.StatusLoading"};
	if (mode == 4)
		return {"model_error", "GpuWorker.StatusModelError"};
#endif
	const auto generation = state.pipe.generation();
	const auto observed = state.observation.load(std::memory_order_relaxed);
	if ((observed >> 8) != generation)
		return {"waiting", "GpuWorker.StatusWaiting"};
	switch (RenderOutcome(observed & 255)) {
	case RenderOutcome::presented: {
		Pipe::Info r{};
		if (state.visible.read(r) && state.pipe.fresh(r, r.width, r.height, Clock::now()))
			return {"presented", "GpuWorker.StatusPresented"};
		return {"stale", "GpuWorker.StatusStale"};
	}
	case RenderOutcome::stale:
		return {"stale", "GpuWorker.StatusStale"};
	case RenderOutcome::no_target:
		return {"no_target", "GpuWorker.StatusNoTarget"};
	case RenderOutcome::geometry:
		return {"geometry", "GpuWorker.StatusGeometry"};
	case RenderOutcome::color_space:
		return {"color_space", "GpuWorker.StatusColorSpace"};
	case RenderOutcome::effect:
		return {"effect", "GpuWorker.StatusEffect"};
	case RenderOutcome::fault:
		return {"graphics_fault", "GpuWorker.StatusFault"};
	default:
		return {"waiting", "GpuWorker.StatusWaiting"};
	}
}
void runtime_status(void *opaque, calldata_t *args)
{
	const auto r = runtime_reading(*static_cast<WorkerFilter *>(opaque));
	calldata_set_string(args, "reason", r.reason);
	calldata_set_string(args, "status", obs_module_text(r.locale));
}
bool refresh_runtime(obs_properties_t *props, obs_property_t *, void *opaque)
{
	auto *label = obs_properties_get(props, "runtime_status");
	if (!label || !opaque)
		return false;
	obs_property_set_description(label,
				     obs_module_text(runtime_reading(*static_cast<WorkerFilter *>(opaque)).locale));
	return true;
}
void *create(obs_data_t *settings, obs_source_t *source)
{
	try {
		auto state = std::make_unique<WorkerFilter>(source, get_rate(settings), settings);
		signal_handler_connect(obs_source_get_signal_handler(source), "enable", invalidate_signal, state.get());
		proc_handler_add(
			obs_source_get_proc_handler(source),
			"void starter_gpu_worker_v1(out bool available, out int sequence, out int width, "
			"out int height, out int age_ms, out int staged, out int mapped, out int failures, "
			"out int uploads, out int allocations, out int draws, out int completed, out int superseded, "
			"out int replaced, out int rate, out int model_state, out int model_runs, out int model_errors, out bool model_bound, out int sample_width, out int sample_height, out int output_bpp)",
			status, state.get());
		proc_handler_add(obs_source_get_proc_handler(source),
				 "void starter_gpu_worker_runtime_v1(out string reason, out string status)",
				 runtime_status, state.get());
		return state.release();
	} catch (...) {
		blog(LOG_ERROR, "[%s] Could not allocate/start GPU processing worker", STARTER_MODULE_ID);
		return nullptr;
	}
}
void destroy(void *opaque)
{
	auto *state = static_cast<WorkerFilter *>(opaque);
	signal_handler_disconnect(obs_source_get_signal_handler(state->source), "enable", invalidate_signal, state);
	delete state;
}
void update(void *opaque, obs_data_t *settings)
{
	auto &state = *static_cast<WorkerFilter *>(opaque);
#ifdef STARTER_ONNX_EDGE
	{
		std::lock_guard<std::mutex> guard(state.mutex);
		std::array<char, 4096> path{};
		WorkerFilter::set_model_path(path, obs_data_get_string(settings, "model"));
		const bool cuda = obs_data_get_bool(settings, "cuda");
		const bool bound = obs_data_get_bool(settings, "binding");
		const auto profile = obs_data_get_int(settings, "model_profile");
		if (state.requested_model != path || state.requested_cuda != cuda || state.requested_binding != bound ||
		    state.requested_profile != profile) {
			state.model_state.store(path[0] ? 1 : 0, std::memory_order_release);
			state.model_geometry.store(0, std::memory_order_release);
			state.requested_model = path;
			state.requested_cuda = cuda;
			state.requested_binding = bound;
			state.requested_profile = profile;
			state.model_bound.store(false, std::memory_order_release);
			state.revision.fetch_add(1, std::memory_order_acq_rel);
			state.pipe.invalidate();
			state.wake.notify();
		}
	}
	const bool compact = obs_data_get_bool(settings, "compact");
	if (state.compact.exchange(compact, std::memory_order_acq_rel) != compact)
		state.pipe.invalidate();
	const bool reduced = obs_data_get_bool(settings, "reduced");
	if (state.reduced.exchange(reduced, std::memory_order_acq_rel) != reduced)
		state.pipe.invalidate();
#endif
	const auto rate = get_rate(settings);
	if (state.rate.exchange(rate, std::memory_order_acq_rel) != rate)
		state.pipe.invalidate();
}
const char *name(void *)
{
	return obs_module_text("GpuWorker.Name");
}
void defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "rate", 5);
}
obs_properties_t *properties(void *opaque)
{
	auto *props = obs_properties_create();
	if (opaque) {
		auto *label = obs_properties_add_text(
			props, "runtime_status",
			obs_module_text(runtime_reading(*static_cast<WorkerFilter *>(opaque)).locale), OBS_TEXT_INFO);
		obs_property_text_set_info_word_wrap(label, true);
		obs_properties_add_button2(props, "runtime_refresh", obs_module_text("GpuWorker.Refresh"),
					   refresh_runtime, opaque);
	}
	obs_properties_add_int_slider(props, "rate", obs_module_text("GpuWorker.Rate"), 0, 10, 1);
#ifdef STARTER_ONNX_EDGE
	obs_properties_add_path(props, "model", obs_module_text("GpuWorker.Model"), OBS_PATH_FILE, "ONNX (*.onnx)",
				nullptr);
	auto *profile = obs_properties_add_list(props, "model_profile", obs_module_text("GpuWorker.Profile"),
						OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(profile, obs_module_text("GpuWorker.PiDiNet"), 0);
	obs_property_list_add_int(profile, obs_module_text("GpuWorker.MODNet"), 1);
	obs_property_list_add_int(profile, obs_module_text("GpuWorker.AnimeGAN"), 2);
	obs_property_list_add_int(profile, obs_module_text("GpuWorker.IAT"), 3);
	obs_properties_add_bool(props, "cuda", obs_module_text("GpuWorker.Cuda"));
	obs_properties_add_bool(props, "binding", obs_module_text("GpuWorker.Binding"));
	obs_properties_add_bool(props, "reduced", obs_module_text("GpuWorker.Reduced"));
	obs_properties_add_bool(props, "compact", obs_module_text("GpuWorker.Compact"));
	obs_properties_add_text(props, "model_info", obs_module_text("GpuWorker.ModelInfo"), OBS_TEXT_INFO);
#endif
	obs_properties_add_text(props, "description", obs_module_text("GpuWorker.Info"), OBS_TEXT_INFO);
	return props;
}
enum gs_color_space color_space(void *opaque, size_t count, const enum gs_color_space *preferred)
{
	auto &state = *static_cast<WorkerFilter *>(opaque);
	auto *target = obs_filter_get_target(state.source);
	return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}

void render(void *opaque, gs_effect_t *)
{
	auto &state = *static_cast<WorkerFilter *>(opaque);
	auto *target = obs_filter_get_target(state.source);
	if (!target || !obs_filter_get_parent(state.source)) {
		state.visible.publish({});
		state.observe(RenderOutcome::no_target, state.pipe.generation());
		return;
	}
	const uint32_t width = obs_source_get_base_width(target);
	const uint32_t height = obs_source_get_base_height(target);
	const enum gs_color_space spaces[] = {GS_CS_SRGB, GS_CS_SRGB_16F, GS_CS_709_EXTENDED, GS_CS_709_SCRGB};
	const auto space = color_space(opaque, 4, spaces);
	const auto epoch = state.pipe.generation();
	const auto rate = state.rate.load(std::memory_order_acquire);
	const auto now = Clock::now();
	if (state.epoch != epoch) {
		state.reset_graphics();
		state.epoch = epoch;
		state.supported = false;
	}
	auto *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
#ifdef STARTER_ONNX_EDGE
	const auto mode = state.model_state.load(std::memory_order_acquire);
	if (mode == 1 || mode == 4) {
		state.visible.publish({});
		obs_source_skip_video_filter(state.source);
		return;
	}
#endif
	const auto unsupported =
		!starter::runtime::valid_frame_geometry(width, height)      ? RenderOutcome::geometry
		: space != GS_CS_SRGB || gs_get_color_space() != GS_CS_SRGB ? RenderOutcome::color_space
		: !effect || !gs_effect_get_param_by_name(effect, "image") || !gs_effect_get_technique(effect, "Draw")
			? RenderOutcome::effect
			: RenderOutcome::waiting;
	if (!rate || unsupported != RenderOutcome::waiting) {
		if (state.supported) {
			if (auto next = state.pipe.invalidate_if_current(state.epoch))
				state.epoch = *next;
			state.reset_graphics();
			state.supported = false;
		}
		state.visible.publish({});
		state.observe(unsupported, state.epoch);
		obs_source_skip_video_filter(state.source);
		return;
	}
	uint32_t sw = width, sh = height;
	uint8_t bpp = 4;
#ifdef STARTER_ONNX_EDGE
	if ((mode == 2 || mode == 3) && state.model_compact.load(std::memory_order_acquire) &&
	    state.compact.load(std::memory_order_acquire))
		bpp = 2;
	if ((mode == 2 || mode == 3) && state.reduced.load(std::memory_order_acquire)) {
		const auto geometry = state.model_geometry.load(std::memory_order_acquire);
		const uint32_t mw = geometry & 65535, mh = geometry >> 16;
		if (mw && mh && mw <= width && mh <= height) {
			sw = mw;
			sh = mh;
		}
	}
#endif
	if (!state.supported || state.width != width || state.height != height || state.sample_width != sw ||
	    state.sample_height != sh || state.output_bpp != bpp ||
	    state.last_target != reinterpret_cast<uintptr_t>(target)) {
		// Retire old staging and uploaded results on a geometry transition.
		const auto backoff = state.next_stage;
		state.reset_graphics();
		state.next_stage = backoff > now ? backoff : now;
		auto next = state.pipe.invalidate_if_current(state.epoch);
		if (!next) {
			state.supported = false;
			obs_source_skip_video_filter(state.source);
			return;
		}
		state.epoch = *next;
		state.supported = true;
		state.width = width;
		state.height = height;
		state.sample_width = sw;
		state.sample_height = sh;
		state.output_bpp = bpp;
		state.last_target = reinterpret_cast<uintptr_t>(target);
	}

	// Do not map in the staging invocation. Even a later map can block
	// on the driver; OBS exposes no portable readiness/fence query here.
	if (state.pending && now - state.captured >= 16ms) {
		state.pending = false;
		if (state.pending_epoch == state.pipe.generation() && now - state.captured < Pipe::freshness) {
			uint8_t *bytes = nullptr;
			uint32_t stride = 0;
			const bool mapped = gs_stagesurface_map(state.surface, &bytes, &stride);
			const bool copied = mapped && state.pipe.offer(bytes, stride, sw, sh, state.pending_epoch,
								       state.captured, width, height, bpp);
			if (mapped)
				gs_stagesurface_unmap(state.surface);
			if (copied) {
				state.mapped.fetch_add(1, std::memory_order_relaxed);
				state.wake.notify();
			} else if (state.pending_epoch == state.pipe.generation()) {
				state.fault(now);
				state.visible.publish({});
				obs_source_skip_video_filter(state.source);
				return;
			}
		}
	}
	// Consume an independently owned worker result only on the graphics
	// lane. The texture mapping reports admission, not GPU completion.
	bool upload_failed = false;
	state.pipe.consume(sw, sh, Clock::now(), [&](const Pipe::Info &info, const uint8_t *bytes) noexcept {
		if (info.source_width != width || info.source_height != height || info.output_bpp != bpp)
			return;
		if (!state.uploaded) {
			state.uploaded =
				gs_texture_create(sw, sh, bpp == 2 ? GS_R8G8 : GS_RGBA, 1, nullptr, GS_DYNAMIC);
			if (state.uploaded)
				state.allocations.fetch_add(1, std::memory_order_relaxed);
		}
		bool valid = starter::runtime::upload_packed(state.uploaded, bytes, size_t(sw) * sh * bpp, sw, sh, bpp);
		if (valid && bpp == 2) {
			if (!state.unpack_effect) {
				char *path = obs_module_file("effects/starter-edge-unpack.effect");
				if (path)
					state.unpack_effect = gs_effect_create_from_file(path, nullptr);
				bfree(path);
			}
			if (!state.expanded)
				state.expanded = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
			valid = starter::runtime::unpack_edge_rg(state.uploaded, state.expanded, state.unpack_effect,
								 sw, sh) != nullptr;
		}
		if (valid) {
			state.uploaded_info = info;
			state.uploads.fetch_add(1, std::memory_order_relaxed);
		} else {
			upload_failed = true;
		}
	});
	if (upload_failed) {
		state.fault(now);
		state.visible.publish({});
		obs_source_skip_video_filter(state.source);
		return;
	}
	// Presentation is a latest-result policy. Never let an upload or
	// worker completion alone authorize presentation of retired work.
	const auto draw = [&](gs_texture_t *live) noexcept {
		if (state.rate.load(std::memory_order_acquire) && state.uploaded &&
		    state.uploaded_info.source_width == width && state.uploaded_info.source_height == height &&
		    state.uploaded_info.output_bpp == bpp &&
		    state.pipe.fresh(state.uploaded_info, sw, sh, Clock::now())) {
			starter::runtime::draw_sdr_rgba(bpp == 2 ? gs_texrender_get_texture(state.expanded)
								 : state.uploaded,
							effect, width, height);
			state.visible.publish(state.uploaded_info);
			state.observe(RenderOutcome::presented, state.epoch);
			state.draws.fetch_add(1, std::memory_order_relaxed);
		} else {
			state.visible.publish({});
			state.observe(now < state.next_stage && !state.target ? RenderOutcome::fault
				      : state.uploaded                        ? RenderOutcome::stale
									      : RenderOutcome::waiting,
				      state.epoch);
			if (live)
				starter::runtime::draw_sdr_rgba(live, effect, width, height);
			else
				obs_source_skip_video_filter(state.source);
		}
	};
	if (state.pending || now < state.next_stage) {
		draw(nullptr);
		return;
	}
	if (!state.target)
		state.target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!state.surface)
		state.surface = gs_stagesurface_create(sw, sh, GS_RGBA);
	if (!state.target || !state.surface) {
		state.fault(now);
		obs_source_skip_video_filter(state.source);
		return;
	}
	auto *texture = starter::runtime::capture_sdr_rgba(state.source, state.target, width, height);
	if (!texture) {
		state.fault(now);
		obs_source_skip_video_filter(state.source);
		return;
	}
	auto *sample = texture;
	if (sw != width || sh != height) {
		if (!state.reduction)
			state.reduction = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		sample = starter::runtime::reduce_sdr_rgba(texture, state.reduction, effect, sw, sh);
	}
	if (!sample) {
		starter::runtime::draw_sdr_rgba(texture, effect, width, height);
		state.fault(now);
		state.visible.publish({});
		return;
	}
	gs_stage_texture(state.surface, sample);
	state.pending = true;
	state.pending_epoch = state.epoch;
	state.captured = now;
	state.next_stage = now + std::chrono::milliseconds(1000 / rate);
	state.staged.fetch_add(1, std::memory_order_relaxed);
	draw(texture);
}
} // namespace

extern "C" void starter_register_gpu_worker_filter(void)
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
