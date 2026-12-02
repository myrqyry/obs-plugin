#include <obs-module.h>
#include "../runtime/async-frame-processor.hpp"

#include <atomic>
#include "../runtime/worker-wake.hpp"
#include <limits>
#include <thread>

namespace {
using Pipe = starter::runtime::AsyncFrameProcessor<>;
using namespace std::chrono_literals;
constexpr auto id = STARTER_MODULE_ID ".async-video-filter";
constexpr uint64_t control_step = 256;
constexpr uint64_t strength_mask = 255;
struct Filter {
	obs_source_t *const source;
	Pipe pipe;
	// Packed revision/strength; one coherent control read per callback.
	std::atomic<uint64_t> control;
	std::atomic<uint64_t> queued{0}, processed{0}, fallback{0}, bypassed{0};
	starter::runtime::WorkerWake wake;
	std::thread worker;
	// Only the callback lane reads/writes format metadata.
	obs_source_frame signature{};
	bool signature_valid = false;

	Filter(obs_source_t *s, uint32_t strength) : source(s), control(control_step | strength)
	{
		worker = std::thread([this] {
			while (wake.wait())
				pipe.process_one();
		});
	}
	~Filter()
	{
		wake.stop();
		worker.join();
	}
	void invalidate() noexcept { control.fetch_add(control_step, std::memory_order_acq_rel); }
	void set_strength(uint32_t value) noexcept
	{
		auto old = control.load(std::memory_order_relaxed);
		do {
			if ((old & strength_mask) == value)
				return;
		} while (!control.compare_exchange_weak(old, ((old + control_step) & ~strength_mask) | value,
							std::memory_order_acq_rel, std::memory_order_relaxed));
	}
	void reset() noexcept
	{
		pipe.reset();
		signature_valid = false;
	}
	bool compatible(const obs_source_frame &f) const noexcept
	{
		const auto &s = signature;
		return signature_valid && f.format == s.format && f.width == s.width && f.height == s.height &&
		       f.full_range == s.full_range && f.flip == s.flip && f.trc == s.trc && f.flags == s.flags &&
		       f.max_luminance == s.max_luminance &&
		       !std::memcmp(f.color_matrix, s.color_matrix, sizeof(f.color_matrix)) &&
		       !std::memcmp(f.color_range_min, s.color_range_min, sizeof(f.color_range_min)) &&
		       !std::memcmp(f.color_range_max, s.color_range_max, sizeof(f.color_range_max));
	}
	void remember(const obs_source_frame &f) noexcept
	{
		// No host data pointer is copied into persistent state.
		signature.format = f.format;
		signature.width = f.width;
		signature.height = f.height;
		signature.full_range = f.full_range;
		signature.flip = f.flip;
		signature.trc = f.trc;
		signature.flags = f.flags;
		signature.max_luminance = f.max_luminance;
		std::memcpy(signature.color_matrix, f.color_matrix, sizeof(f.color_matrix));
		std::memcpy(signature.color_range_min, f.color_range_min, sizeof(f.color_range_min));
		std::memcpy(signature.color_range_max, f.color_range_max, sizeof(f.color_range_max));
		signature_valid = true;
	}
};
static_assert(std::atomic<uint64_t>::is_always_lock_free);

uint32_t strength(obs_data_t *settings)
{
	return static_cast<uint32_t>(std::clamp<long long>(obs_data_get_int(settings, "strength"), 0, 100));
}
void invalidate_signal(void *opaque, calldata_t *)
{
	static_cast<Filter *>(opaque)->invalidate();
}
void removed(void *opaque, obs_source_t *)
{
	static_cast<Filter *>(opaque)->invalidate();
}
long long counter(uint64_t n)
{
	return static_cast<long long>(std::min(n, static_cast<uint64_t>(std::numeric_limits<long long>::max())));
}
void status(void *opaque, calldata_t *args)
{
	auto &f = *static_cast<Filter *>(opaque);
	calldata_set_int(args, "queued", counter(f.queued.load(std::memory_order_relaxed)));
	calldata_set_int(args, "processed", counter(f.processed.load(std::memory_order_relaxed)));
	calldata_set_int(args, "fallback", counter(f.fallback.load(std::memory_order_relaxed)));
	calldata_set_int(args, "bypassed", counter(f.bypassed.load(std::memory_order_relaxed)));
	calldata_set_int(args, "strength",
			 static_cast<long long>(f.control.load(std::memory_order_acquire) & strength_mask));
}
void *create(obs_data_t *settings, obs_source_t *source)
{
	try {
		auto state = std::make_unique<Filter>(source, strength(settings));
		signal_handler_connect(obs_source_get_signal_handler(source), "enable", invalidate_signal, state.get());
		proc_handler_add(
			obs_source_get_proc_handler(source),
			"void starter_async_video_filter_v1(out int queued, out int processed, out int fallback, out int bypassed, out int strength)",
			status, state.get());
		return state.release();
	} catch (...) {
		blog(LOG_ERROR, "[%s] Could not allocate/start async video filter", STARTER_MODULE_ID);
		return nullptr;
	}
}
void destroy(void *opaque)
{
	auto *state = static_cast<Filter *>(opaque);
	signal_handler_disconnect(obs_source_get_signal_handler(state->source), "enable", invalidate_signal, state);
	delete state;
}
void update(void *opaque, obs_data_t *settings)
{
	static_cast<Filter *>(opaque)->set_strength(strength(settings));
}
bool native_format(enum video_format format, Pipe::Format &out) noexcept
{
	switch (format) {
	case VIDEO_FORMAT_RGBA:
		out = Pipe::Format::RGBA;
		return true;
	case VIDEO_FORMAT_BGRA:
		out = Pipe::Format::BGRA;
		return true;
	case VIDEO_FORMAT_I420:
		out = Pipe::Format::I420;
		return true;
	case VIDEO_FORMAT_NV12:
		out = Pipe::Format::NV12;
		return true;
	case VIDEO_FORMAT_I422:
		out = Pipe::Format::I422;
		return true;
	case VIDEO_FORMAT_I444:
		out = Pipe::Format::I444;
		return true;
	case VIDEO_FORMAT_YUY2:
		out = Pipe::Format::YUY2;
		return true;
	case VIDEO_FORMAT_YVYU:
		out = Pipe::Format::YVYU;
		return true;
	case VIDEO_FORMAT_UYVY:
		out = Pipe::Format::UYVY;
		return true;
	default:
		return false;
	}
}
obs_source_frame *filter(void *opaque, obs_source_frame *frame)
{
	auto &f = *static_cast<Filter *>(opaque);
	if (!frame)
		return frame;
	auto *parent = obs_filter_get_parent(f.source);
	const auto control = f.control.load(std::memory_order_acquire);
	Pipe::Format format{};
	if (!parent || obs_source_get_deinterlace_mode(parent) != OBS_DEINTERLACE_MODE_DISABLE ||
	    !native_format(frame->format, format) ||
	    ((format == Pipe::Format::RGBA || format == Pipe::Format::BGRA) && !frame->full_range) ||
	    (frame->trc != VIDEO_TRC_DEFAULT && frame->trc != VIDEO_TRC_SRGB)) {
		f.reset();
		f.bypassed.fetch_add(1, std::memory_order_relaxed);
		return frame;
	}
	if (!f.compatible(*frame))
		f.pipe.reset();
	f.remember(*frame);
	size_t strides[MAX_AV_PLANES];
	for (unsigned i = 0; i < MAX_AV_PLANES; ++i)
		strides[i] = frame->linesize[i];
	const auto result = f.pipe.submit_planes(frame->data, strides, frame->width, frame->height, format,
						 static_cast<uint32_t>(control & strength_mask), control,
						 frame->timestamp, Pipe::Clock::now());
	if (result.kind != Pipe::Kind::Bypass)
		f.wake.notify();
	switch (result.kind) {
	case Pipe::Kind::Bypass:
		f.bypassed.fetch_add(1, std::memory_order_relaxed);
		return frame;
	case Pipe::Kind::Deferred:
		f.queued.fetch_add(1, std::memory_order_relaxed);
		// libobs transferred one frame reference to this invocation.
		// We copied its data, so release that reference before returning
		// null; retaining a host pointer across ticks is unnecessary.
		obs_source_release_frame(parent, frame);
		return nullptr;
	case Pipe::Kind::Processed:
		f.processed.fetch_add(1, std::memory_order_relaxed);
		break;
	case Pipe::Kind::Raw:
		f.fallback.fetch_add(1, std::memory_order_relaxed);
		break;
	}
	f.queued.fetch_add(1, std::memory_order_relaxed);
	// These are the exact previous input pixels (processed or raw) with
	// compatible metadata, not a newer image labeled with an old time.
	frame->timestamp = result.timestamp;
	return frame;
}
const char *name(void *)
{
	return obs_module_text("AsyncVideoFilter.Name");
}
void defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "strength", 100);
}
obs_properties_t *properties(void *)
{
	auto *props = obs_properties_create();
	obs_properties_add_int_slider(props, "strength", obs_module_text("AsyncVideoFilter.Strength"), 0, 100, 1);
	obs_properties_add_text(props, "description", obs_module_text("AsyncVideoFilter.Info"), OBS_TEXT_INFO);
	return props;
}
} // namespace

extern "C" void starter_register_async_video_filter(void)
{
	obs_source_info info{};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_ASYNC_VIDEO;
	info.get_name = name;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_defaults = defaults;
	info.get_properties = properties;
	info.filter_video = filter;
	info.filter_remove = removed;
	obs_register_source(&info);
}
