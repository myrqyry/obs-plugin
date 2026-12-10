#include <obs-module.h>
#include "../runtime/cuda-gl-edge.cuh"
#include "../runtime/rendered-rgba.hpp"
#include "../runtime/realtime-snapshot.hpp"
#include "../runtime/worker-state.hpp"
#include <atomic>
#include <chrono>
#include "../runtime/worker-wake.hpp"
#include <cstdlib>
#include <mutex>
#include <thread>
#include <array>
#include <memory>
#include <limits>

namespace {
using namespace starter::runtime;
using namespace starter::runtime::cuda_gl;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
struct Tag {
	Tag() noexcept = default;
	Tag(uint64_t e, uint64_t s, uint32_t w, uint32_t h, Clock::time_point t) noexcept
		: epoch(e),
		  sequence(s),
		  width(w),
		  height(h),
		  captured(t)
	{
	}
	uint64_t epoch = 0, sequence = 0;
	uint32_t width = 0, height = 0;
	Clock::time_point captured{};
};
enum Job : unsigned { Idle, Queued, Complete, Failed, Rejected, Uncertain };
struct Textures {
	gs_texrender_t *capture = nullptr;
	gs_texture_t *capture_texture = nullptr;
	gs_texture_t *output[2]{};
	std::unique_ptr<Registered> input, registered[2];
	std::unique_ptr<InteropStream> interop;
	std::unique_ptr<Mapping> mapping;
	int work = 0, display = -1;
	uint32_t width = 0, height = 0;
	// Do not run CUDA/GL destructors when ownership is uncertain.
	// At most one resource set can be retained by a poisoned instance.
	void quarantine() noexcept
	{
		mapping.release();
		interop.release();
		input.release();
		for (auto &r : registered)
			r.release();
		capture = nullptr;
		capture_texture = nullptr;
		output[0] = output[1] = nullptr;
		width = height = 0;
		work = 0;
		display = -1;
	}
	// Only called after worker completion, with OBS graphics context held.
	// If the driver cannot unmap/unregister, quarantine the whole set.
	bool clear() noexcept
	{
		try {
			if (mapping && mapping->mapped)
				mapping->finish();
			mapping.reset();
			for (auto *r : {&input, &registered[0], &registered[1]}) {
				if (*r && (*r)->p) {
					checked(cudaGraphicsUnregisterResource((*r)->p));
					(*r)->p = nullptr;
				}
				r->reset();
			}
		} catch (...) {
			// Bounded leak on fatal driver failure; never touch a texture
			// that CUDA might still own. Filter stays poisoned until restart.
			quarantine();
			return false;
		}
		interop.reset();
		if (capture)
			gs_texrender_destroy(capture);
		for (auto &p : output)
			if (p)
				gs_texture_destroy(p);
		capture = nullptr;
		capture_texture = nullptr;
		output[0] = output[1] = nullptr;
		width = height = 0;
		work = 0;
		display = -1;
		return true;
	}
};
struct Filter {
	obs_source_t *source;
	GenerationToken generation;
	RealtimeSnapshot<Tag> visible;
	std::atomic<unsigned> job{Idle}, state{0}; // empty, loading, ready(3), error(4), poisoned(5)
	std::atomic<uint32_t> rate{5};
	std::atomic<uint64_t> revision{0}, submitted{0}, completed{0}, presented{0}, retired{0}, failures{0};
	std::mutex mutex;
	WorkerWake wake;
	std::array<char, 4096> path{};
	long long profile = 0;
	bool stopping = false;
	std::thread worker;
	// Graphics lane owns resources; Queued release/acquire leases mapping and tag.
	Textures textures;
	Tag pending{}, displayed{};
	uint64_t seen_epoch = 0, sequence = 0;
	uintptr_t target_id = 0;
	uint32_t geometry_w = 0, geometry_h = 0;
	bool supported = false;
	std::atomic<bool> poisoned{false};
	Clock::time_point next{};
	static std::array<char, 4096> model_path(obs_data_t *settings) noexcept
	{
		std::array<char, 4096> result{};
		const char *p = obs_data_get_string(settings, "model");
		const size_t n = strnlen(p, result.size());
		if (n == result.size())
			std::memcpy(result.data(), "invalid-overlong-path", 22);
		else
			std::memcpy(result.data(), p, n);
		return result;
	}
	static uint32_t get_rate(obs_data_t *settings) noexcept
	{
		return uint32_t(std::clamp<long long>(obs_data_get_int(settings, "rate"), 0, 10));
	}
	Filter(obs_source_t *s, obs_data_t *settings)
		: source(s),
		  rate(get_rate(settings)),
		  path(model_path(settings)),
		  profile(obs_data_get_int(settings, "model_profile"))
	{
		state.store(path[0] ? 1 : 0);
		worker = std::thread([this] { run(); });
	}
	void run() noexcept
	{
		std::unique_lock<std::mutex> lock(mutex);
		std::unique_ptr<OnnxEdge> model;
		std::unique_ptr<DeviceFlag> flag;
		uint64_t applied = ~uint64_t(0);
		while (!stopping) {
			const auto request = revision.load(std::memory_order_acquire);
			if (request != applied) {
				const auto wanted = path;
				const auto wanted_profile = profile;
				lock.unlock();
				model.reset();
				flag.reset();
				unsigned result = 0;
				if (wanted[0])
					try {
						const char *runtime = std::getenv("STARTER_ONNX_RUNTIME");
						if (!runtime)
							throw std::runtime_error("STARTER_ONNX_RUNTIME not configured");
						model = std::make_unique<OnnxEdge>(
							runtime, wanted.data(), true, nullptr, true,
							ModelContract::from_id(wanted_profile));
						checked(cudaSetDevice(0));
						flag = std::make_unique<DeviceFlag>();
						result = 3;
					} catch (const std::exception &e) {
						model.reset();
						flag.reset();
						result = 4;
						blog(LOG_WARNING, "[%s] CUDA GL model: %s", STARTER_MODULE_ID,
						     e.what());
					}
				lock.lock();
				applied = request;
				if (revision.load(std::memory_order_acquire) == request &&
				    !poisoned.load(std::memory_order_acquire)) {
					state.store(result, std::memory_order_release);
					if (result == 4)
						failures.fetch_add(1);
				}
			}
			if (stopping)
				break;
			if (job.load(std::memory_order_acquire) == Queued) {
				lock.unlock();
				bool ok = false, failed = false, uncertain = false;
				if (model && flag && generation.is_current(pending.epoch) &&
				    revision.load() == applied) {
					try {
						process(*model, *textures.mapping, *flag, pending.width,
							pending.height);
						ok = true;
					} catch (const UncertainCompletion &e) {
						uncertain = true;
						blog(LOG_ERROR, "[%s] CUDA GL lease quarantined: %s", STARTER_MODULE_ID,
						     e.what());
					} catch (const std::exception &e) {
						failed = true;
						blog(LOG_WARNING, "[%s] CUDA GL inference: %s", STARTER_MODULE_ID,
						     e.what());
					}
				}
				lock.lock();
				if (uncertain) {
					// Do not free worker resources while completion is
					// unknown. The graphics lane quarantines its lease.
					model.release();
					flag.release();
					poisoned.store(true, std::memory_order_release);
					state.store(5);
					generation.advance();
					failures.fetch_add(1);
					job.store(Uncertain, std::memory_order_release);
					break;
				}
				if (failed) {
					failures.fetch_add(1);
					if (revision.load() == applied && !poisoned.load(std::memory_order_acquire)) {
						state.store(4);
						generation.advance();
					}
				}
				if (ok)
					completed.fetch_add(1);
				job.store(failed ? Failed : (ok ? Complete : Rejected), std::memory_order_release);
				// Rejected work cannot authorize presentation.
			}
			lock.unlock();
			if (!wake.wait())
				break;
			lock.lock();
		}
	}
	bool fresh(const Tag &tag, uint32_t w, uint32_t h, Clock::time_point now) const noexcept
	{
		return tag.sequence && generation.is_current(tag.epoch) && tag.width == w && tag.height == h &&
		       now >= tag.captured && now - tag.captured < 350ms;
	}
	void poison() noexcept
	{
		poisoned.store(true, std::memory_order_release);
		state.store(5);
		generation.advance();
		visible.publish({});
		failures.fetch_add(1);
	}
	void retire_resources() noexcept
	{
		displayed = {};
		textures.display = -1;
		if (job.load(std::memory_order_acquire) == Idle) {
			pending = {};
			if (!textures.clear())
				poison();
		}
	}
	void poll(uint32_t w, uint32_t h, Clock::time_point now) noexcept
	{
		const auto j = job.load(std::memory_order_acquire);
		if (j == Uncertain) {
			textures.quarantine();
			displayed = {};
			pending = {};
			visible.publish({});
			job.store(Idle, std::memory_order_release);
			return;
		}
		if (j != Complete && j != Failed && j != Rejected)
			return;
		bool unmapped = false;
		try {
			textures.mapping->finish();
			textures.mapping.reset();
			unmapped = true;
		} catch (const std::exception &e) {
			blog(LOG_ERROR, "[%s] CUDA GL unmap: %s", STARTER_MODULE_ID, e.what());
		}
		job.store(Idle, std::memory_order_release);
		if (!unmapped) {
			poison();
			// Do not return an uncertain mapping to GL ownership.
			textures.quarantine();
			return;
		}
		if (j == Complete && state.load() == 3 && fresh(pending, w, h, now)) {
			textures.display = textures.work;
			displayed = pending;
		} else {
			retired.fetch_add(1);
		}
		if (j == Failed) {
			// A failed compute cannot authorize reuse of a mapped resource set.
			retire_resources();
		}
	}
	~Filter()
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		wake.stop();
		worker.join();
		GraphicsScope scope;
		if (job.load(std::memory_order_acquire) == Uncertain)
			textures.quarantine();
		else
			textures.clear();
	}
};
long long count(uint64_t n)
{
	return static_cast<long long>(std::min(n, uint64_t(std::numeric_limits<long long>::max())));
}
void status(void *opaque, calldata_t *args)
{
	auto &s = *static_cast<Filter *>(opaque);
	Tag t{};
	const bool available = s.rate.load() && !s.poisoned.load() && s.state.load() == 3 && s.visible.read(t) &&
			       s.fresh(t, t.width, t.height, Clock::now());
	calldata_set_bool(args, "available", available);
	calldata_set_bool(args, "busy", s.job.load() != Idle);
	calldata_set_int(args, "state", s.poisoned.load() ? 5 : s.state.load());
	calldata_set_int(args, "sequence", available ? count(t.sequence) : 0);
	calldata_set_int(args, "width", available ? t.width : 0);
	calldata_set_int(args, "height", available ? t.height : 0);
#define REPORT(x) calldata_set_int(args,#x,count(s.x.load()))
	REPORT(submitted);
	REPORT(completed);
	REPORT(presented);
	REPORT(retired);
	REPORT(failures);
#undef REPORT
}
void invalidate(void *opaque, calldata_t *)
{
	static_cast<Filter *>(opaque)->generation.advance();
}
void remove(void *opaque, obs_source_t *)
{
	static_cast<Filter *>(opaque)->generation.advance();
}
void *create(obs_data_t *settings, obs_source_t *source)
{
	try {
		auto s = std::make_unique<Filter>(source, settings);
		signal_handler_connect(obs_source_get_signal_handler(source), "enable", invalidate, s.get());
		proc_handler_add(
			obs_source_get_proc_handler(source),
			"void starter_cuda_gl_edge_v1(out bool available, out bool busy, out int state, out int submitted, out int completed, out int presented, out int retired, out int failures, out int sequence, out int width, out int height)",
			status, s.get());
		return s.release();
	} catch (...) {
		blog(LOG_ERROR, "[%s] Could not allocate/start CUDA GL filter", STARTER_MODULE_ID);
		return nullptr;
	}
}
void destroy(void *opaque)
{
	auto *s = static_cast<Filter *>(opaque);
	signal_handler_disconnect(obs_source_get_signal_handler(s->source), "enable", invalidate, s);
	delete s;
}
void update(void *opaque, obs_data_t *settings)
{
	auto &s = *static_cast<Filter *>(opaque);
	auto path = Filter::model_path(settings);
	const auto profile = obs_data_get_int(settings, "model_profile");
	{
		std::lock_guard<std::mutex> lock(s.mutex);
		if (s.path != path || s.profile != profile) {
			s.path = path;
			s.profile = profile;
			s.generation.advance();
			s.revision.fetch_add(1, std::memory_order_release);
			if (!s.poisoned.load(std::memory_order_acquire))
				s.state.store(path[0] ? 1 : 0);
			s.wake.notify();
		}
	}
	const auto rate = Filter::get_rate(settings);
	if (s.rate.exchange(rate) != rate)
		s.generation.advance();
}
void defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "rate", 5);
}
const char *name(void *)
{
	return obs_module_text("CudaGl.Name");
}
obs_properties_t *properties(void *)
{
	auto *p = obs_properties_create();
	obs_properties_add_path(p, "model", obs_module_text("GpuWorker.Model"), OBS_PATH_FILE, "ONNX (*.onnx)",
				nullptr);
	auto *profiles = obs_properties_add_list(p, "model_profile", obs_module_text("GpuWorker.Profile"),
						 OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(profiles, obs_module_text("GpuWorker.PiDiNet"), 0);
	obs_property_list_add_int(profiles, obs_module_text("GpuWorker.MODNet"), 1);
	obs_property_list_add_int(profiles, obs_module_text("GpuWorker.AnimeGAN"), 2);
	obs_property_list_add_int(profiles, obs_module_text("GpuWorker.IAT"), 3);
	obs_properties_add_int_slider(p, "rate", obs_module_text("GpuWorker.Rate"), 0, 10, 1);
	obs_properties_add_text(p, "info", obs_module_text("CudaGl.Info"), OBS_TEXT_INFO);
	return p;
}
gs_color_space color(void *opaque, size_t n, const gs_color_space *preferred)
{
	auto *target = obs_filter_get_target(static_cast<Filter *>(opaque)->source);
	return target ? obs_source_get_color_space(target, n, preferred) : GS_CS_SRGB;
}
void tick(void *opaque, float)
{
	auto &s = *static_cast<Filter *>(opaque);
	const auto before = s.job.load(std::memory_order_acquire);
	if (before != Complete && before != Failed && before != Rejected && before != Uncertain)
		return;
	GraphicsScope graphics;
	// The video lane may continue ticking a disabled/detached filter.
	// Never promote a result from tick, only reclaim retired leases.
	const auto current = s.job.load(std::memory_order_acquire);
	if ((current == Complete || current == Failed || current == Rejected || current == Uncertain) &&
	    (!s.generation.is_current(s.pending.epoch) || s.state.load() != 3 || s.poisoned.load())) {
		s.poll(0, 0, Clock::now());
		s.retire_resources();
	}
}
void render(void *opaque, gs_effect_t *)
{
	auto &s = *static_cast<Filter *>(opaque);
	auto *target = obs_filter_get_target(s.source);
	const auto now = Clock::now();
	const uint32_t w = target ? obs_source_get_base_width(target) : 0,
		       h = target ? obs_source_get_base_height(target) : 0;
	const gs_color_space spaces[] = {GS_CS_SRGB, GS_CS_SRGB_16F, GS_CS_709_EXTENDED, GS_CS_709_SCRGB};
	const auto rate = s.rate.load();
	auto *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	const bool supported = target && obs_filter_get_parent(s.source) && valid_frame_geometry(w, h) && rate &&
			       color(opaque, 4, spaces) == GS_CS_SRGB && gs_get_color_space() == GS_CS_SRGB && effect &&
			       gs_effect_get_param_by_name(effect, "image") &&
			       gs_effect_get_technique(effect, "Draw") && s.state.load() == 3;
	if (s.supported != supported || s.target_id != reinterpret_cast<uintptr_t>(target) ||
	    (s.geometry_w != w || s.geometry_h != h)) {
		s.generation.advance();
		s.supported = supported;
		s.target_id = reinterpret_cast<uintptr_t>(target);
		s.geometry_w = w;
		s.geometry_h = h;
	}
	const auto epoch = s.generation.capture();
	if (s.seen_epoch != epoch) {
		s.seen_epoch = epoch;
		s.retire_resources();
		s.next = {};
	}
	s.poll(w, h, now);
	// An old lease is never reused across geometry or control changes.
	if (s.job.load() == Idle && s.textures.width &&
	    (s.textures.width != w || s.textures.height != h ||
	     (s.pending.epoch && s.pending.epoch != s.generation.capture())))
		s.retire_resources();
	if (!supported || s.poisoned || s.state.load() != 3) {
		s.visible.publish({});
		if (target)
			obs_source_skip_video_filter(s.source);
		return;
	}
	const auto draw = [&](gs_texture_t *live) {
		if (s.textures.display >= 0 && s.fresh(s.displayed, w, h, Clock::now()) && s.state.load() == 3) {
			draw_sdr_rgba(s.textures.output[s.textures.display], effect, w, h);
			s.visible.publish(s.displayed);
			s.presented.fetch_add(1);
		} else {
			s.visible.publish({});
			if (live)
				draw_sdr_rgba(live, effect, w, h);
			else
				obs_source_skip_video_filter(s.source);
		}
	};
	if (s.job.load(std::memory_order_acquire) != Idle || now < s.next) {
		draw(nullptr);
		return;
	}
	bool drawn = false;
	try {
		require_matching_device();
		auto &t = s.textures;
		if (!t.capture)
			t.capture = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		if (!t.capture)
			throw std::runtime_error("Capture allocation failed");
		auto *live = capture_sdr_rgba(s.source, t.capture, w, h);
		if (!live)
			throw std::runtime_error("Capture failed");
		draw(live);
		drawn = true;
		if (!s.generation.is_current(epoch) || s.state.load() != 3)
			return;
		if (!t.input) {
			t.width = w;
			t.height = h;
			t.interop = std::make_unique<InteropStream>();
			t.input = std::make_unique<Registered>(live);
			t.capture_texture = live;
			for (unsigned i = 0; i < 2; ++i) {
				t.output[i] = gs_texture_create(w, h, GS_RGBA, 1, nullptr, 0);
				if (!t.output[i])
					throw std::runtime_error("Output allocation failed");
				t.registered[i] = std::make_unique<Registered>(t.output[i]);
			}
		}
		if (t.capture_texture != live)
			throw std::runtime_error("Capture texture identity changed");
		t.work = t.display == 0 ? 1 : 0;
		try {
			t.mapping = std::make_unique<Mapping>(*t.input, *t.registered[t.work], *t.interop);
		} catch (...) {
			// A map error can be a prior asynchronous CUDA failure.
			// Conservatively quarantine registration and GL objects.
			s.poison();
			t.quarantine();
			return;
		}
		s.pending = {epoch, ++s.sequence, w, h, now};
		s.next = now + std::chrono::milliseconds(1000 / rate);
		s.submitted.fetch_add(1);
		s.job.store(Queued, std::memory_order_release);
		s.wake.notify();
	} catch (const std::exception &e) {
		blog(LOG_WARNING, "[%s] CUDA GL capture: %s", STARTER_MODULE_ID, e.what());
		s.failures.fetch_add(1);
		if (s.generation.is_current(epoch)) {
			s.state.store(4);
			s.generation.advance();
		}
		s.retire_resources();
		s.visible.publish({});
		if (!drawn)
			obs_source_skip_video_filter(s.source);
	}
}
} // namespace
extern "C" void starter_register_cuda_gl_edge(void)
{
	obs_source_info info{};
	info.id = STARTER_MODULE_ID ".cuda-gl-edge";
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_SRGB;
	info.get_name = name;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_defaults = defaults;
	info.get_properties = properties;
	info.video_render = render;
	info.video_tick = tick;
	info.video_get_color_space = color;
	info.filter_remove = remove;
	obs_register_source(&info);
}
