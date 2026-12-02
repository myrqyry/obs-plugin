#include <obs-module.h>
#include "../runtime/frame-geometry.hpp"
#include <util/platform.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <array>
#include <limits>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
constexpr const char *id = STARTER_MODULE_ID ".async-video";
struct Config {
	uint32_t width, height, fps, rgb;
	bool operator==(const Config &other) const noexcept
	{
		return width == other.width && height == other.height && fps == other.fps && rgb == other.rgb;
	}
};
Config config(obs_data_t *settings)
{
	using namespace starter::runtime;
	const auto width =
		static_cast<uint32_t>(std::clamp<long long>(obs_data_get_int(settings, "width"), 16, frame_max_axis));
	const auto height = static_cast<uint32_t>(
		std::clamp<long long>(obs_data_get_int(settings, "height"), 16,
				      std::min<uint64_t>(frame_max_axis, frame_max_pixels / width)));
	return {width, height, static_cast<uint32_t>(std::clamp<long long>(obs_data_get_int(settings, "fps"), 1, 60)),
		static_cast<uint32_t>(obs_data_get_int(settings, "color")) & 0x00ffffffU};
}

// One worker owns the CPU buffer, all submissions, and the OBS cache flush.
// Never hold our control mutex across OBS calls: async_tick can invoke
// other plugins under OBS locks. A control change may race one in-flight
// submission; the worker clears the cache before applying the next epoch.
struct Video {
	obs_source_t *const source;
	std::mutex mutex;
	std::condition_variable changed;
	Config desired;
	bool showing = false, enabled = true, stopping = false;
	uint64_t revision = 1, cleared = 0, applied = 0, submissions = 0, last_timestamp = 0;
	bool failed = false;
	std::thread worker;

	Video(obs_source_t *context, Config initial) : source(context), desired(initial)
	{
		// libobs finalizes enabled after create. Avoid buffering old frames
		// for a generated source with no corresponding audio stream.
		obs_source_set_async_unbuffered(source, true);
		worker = std::thread([this] { run(); });
	}
	~Video()
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		changed.notify_one();
		worker.join();
	}

	void set_config(Config value)
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (desired == value)
			return;
		desired = value;
		++revision;
		changed.notify_one();
	}
	void set_visibility(bool value)
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (showing == value)
			return;
		showing = value;
		++revision;
		changed.notify_one();
	}
	void set_enabled(bool value)
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (enabled == value)
			return;
		enabled = value;
		++revision;
		changed.notify_one();
	}

	// Deterministic animated test pattern: fixed-color first row, complement
	// last row, moving vertical stripe in between. Explicit bytes, not host
	// endianness-dependent packed RGBA integers.
	static void paint(std::vector<uint8_t> &pixels, Config cfg, uint64_t sequence)
	{
		const auto stripe = static_cast<uint32_t>(sequence % cfg.width);
		const auto span = std::max(1U, cfg.width / 8);
		using Pixel = std::array<uint8_t, 4>;
		const Pixel base{static_cast<uint8_t>(cfg.rgb), static_cast<uint8_t>(cfg.rgb >> 8),
				 static_cast<uint8_t>(cfg.rgb >> 16), 255};
		const Pixel inverse{static_cast<uint8_t>(255 - base[0]), static_cast<uint8_t>(255 - base[1]),
				    static_cast<uint8_t>(255 - base[2]), 255};
		const size_t stride = static_cast<size_t>(cfg.width) * 4;
		auto *first = pixels.data();
		auto *middle = first + stride;
		auto *last = first + (cfg.height - 1) * stride;
		// Paint three scanlines, then copy the identical interior rows.
		for (uint32_t x = 0; x < cfg.width; ++x) {
			const auto &color = (x + cfg.width - stripe) % cfg.width < span ? inverse : base;
			std::memcpy(first + x * 4, base.data(), 4);
			std::memcpy(middle + x * 4, color.data(), 4);
			std::memcpy(last + x * 4, inverse.data(), 4);
		}
		for (uint32_t y = 2; y < cfg.height - 1; ++y)
			std::memcpy(first + y * stride, middle, stride);
	}

	void run()
	{
		std::vector<uint8_t> pixels;
		uint64_t sequence = 0, timestamp = 0;
		std::unique_lock<std::mutex> lock(mutex);
		// No frame exists before the first show. Do not call the host
		// from this worker while source creation is still in progress.
		uint64_t epoch = revision;
		cleared = epoch;
		while (!stopping) {
			if (epoch != revision) {
				epoch = revision;
				applied = 0;
				failed = false;
				lock.unlock();
				obs_source_output_video(source, nullptr);
				lock.lock();
				cleared = epoch;
				continue;
			}
			if (!showing || !enabled || failed) {
				changed.wait(lock, [&] { return stopping || revision != epoch; });
				continue;
			}
			const auto cfg = desired;
			const auto started = Clock::now();
			lock.unlock();
			try {
				pixels.resize(static_cast<size_t>(cfg.width) * cfg.height * 4);
				paint(pixels, cfg, sequence);
			} catch (...) {
				lock.lock();
				if (revision == epoch)
					failed = true;
				continue;
			}
			lock.lock();
			if (stopping || revision != epoch)
				continue;
			lock.unlock();
			obs_source_frame frame{};
			frame.data[0] = pixels.data();
			frame.linesize[0] = cfg.width * 4;
			frame.width = cfg.width;
			frame.height = cfg.height;
			frame.format = VIDEO_FORMAT_RGBA;
			frame.full_range = true;
			timestamp = std::max(os_gettime_ns(), timestamp + 1);
			frame.timestamp = timestamp;
			// obs_source_output_video copies the frame before returning.
			obs_source_output_video(source, &frame);
			++sequence;
			lock.lock();
			++submissions; // Submission attempts, not proof of presentation.
			if (revision == epoch) {
				applied = epoch;
				last_timestamp = timestamp;
			}
			const auto period = std::chrono::nanoseconds(1000000000ULL / cfg.fps);
			// Never catch up by bursting late frames.
			const auto now = Clock::now();
			const auto next = started + period > now ? started + period : now + period;
			changed.wait_until(lock, next, [&] { return stopping || revision != epoch; });
		}
	}
};

void enabled_changed(void *data, calldata_t *args)
{
	static_cast<Video *>(data)->set_enabled(calldata_bool(args, "enabled"));
}
long long bounded(uint64_t value)
{
	return static_cast<long long>(std::min(value, static_cast<uint64_t>(std::numeric_limits<long long>::max())));
}
void status(void *data, calldata_t *args)
{
	auto &state = *static_cast<Video *>(data);
	bool running, idle, failed;
	uint64_t count, timestamp;
	{
		std::lock_guard<std::mutex> lock(state.mutex);
		running = state.showing && state.enabled && !state.failed && state.applied == state.revision;
		idle = (!state.showing || !state.enabled) && state.cleared == state.revision;
		failed = state.failed;
		count = state.submissions;
		timestamp = state.last_timestamp;
	}
	const auto now = os_gettime_ns();
	calldata_set_bool(args, "running", running);
	calldata_set_bool(args, "idle", idle);
	calldata_set_bool(args, "failed", failed);
	calldata_set_int(args, "submissions", bounded(count));
	calldata_set_int(args, "age_ms", running && now >= timestamp ? bounded((now - timestamp) / 1000000) : -1);
}
void *create(obs_data_t *settings, obs_source_t *source)
{
	try {
		auto state = std::make_unique<Video>(source, config(settings));
		signal_handler_connect(obs_source_get_signal_handler(source), "enable", enabled_changed, state.get());
		proc_handler_add(
			obs_source_get_proc_handler(source),
			"void starter_async_video_status_v1(out bool running, out bool idle, out bool failed, out int submissions, out int age_ms)",
			status, state.get());
		return state.release();
	} catch (...) {
		blog(LOG_ERROR, "[%s] Could not start asynchronous video worker", STARTER_MODULE_ID);
		return nullptr;
	}
}
void destroy(void *data)
{
	auto *state = static_cast<Video *>(data);
	signal_handler_disconnect(obs_source_get_signal_handler(state->source), "enable", enabled_changed, state);
	delete state;
}
void update(void *data, obs_data_t *settings)
{
	static_cast<Video *>(data)->set_config(config(settings));
}
void show(void *data)
{
	static_cast<Video *>(data)->set_visibility(true);
}
void hide(void *data)
{
	static_cast<Video *>(data)->set_visibility(false);
}
const char *name(void *)
{
	return obs_module_text("AsyncVideo.Name");
}
void defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "width", 640);
	obs_data_set_default_int(settings, "height", 360);
	obs_data_set_default_int(settings, "fps", 30);
	obs_data_set_default_int(settings, "color", 0x00c06020);
}
obs_properties_t *properties(void *)
{
	auto *props = obs_properties_create();
	obs_properties_add_int(props, "width", obs_module_text("AsyncVideo.Width"), 16, 1920, 1);
	obs_properties_add_int(props, "height", obs_module_text("AsyncVideo.Height"), 16,
			       starter::runtime::frame_max_axis, 1);
	obs_properties_add_int(props, "fps", obs_module_text("AsyncVideo.FPS"), 1, 60, 1);
	obs_properties_add_color(props, "color", obs_module_text("AsyncVideo.Color"));
	return props;
}
} // namespace

extern "C" void starter_register_async_video(void)
{
	obs_source_info info{};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_ASYNC_VIDEO;
	info.get_name = name;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_defaults = defaults;
	info.get_properties = properties;
	info.show = show;
	info.hide = hide;
	info.icon_type = OBS_ICON_TYPE_COLOR;
	obs_register_source(&info);
}
