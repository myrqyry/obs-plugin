#include <obs-module.h>
#include "../runtime/audio-block-analysis.hpp"

#include <condition_variable>
#include <cstdio>
#include <limits>
#include <memory>
#include <mutex>
#include <thread>

namespace {
using Meter = starter::runtime::AudioBlockAnalysis;
using namespace std::chrono_literals;
constexpr const char *id = STARTER_MODULE_ID ".audio-analysis";

struct AnalysisFilter {
	obs_source_t *const source; // Borrowed; OBS owns source and callback lifetime.
	Meter meter;
	std::mutex mutex;
	std::condition_variable changed;
	bool stopping = false, control_changed = false;
	std::thread worker;

	explicit AnalysisFilter(obs_source_t *context) : source(context)
	{
		// libobs sets source->enabled after create returns. Start enabled;
		// subsequent host enable signals retire the current generation.
		worker = std::thread([this] {
			std::unique_lock<std::mutex> lock(mutex);
			unsigned idle = 0;
			while (!stopping) {
				control_changed = false;
				lock.unlock();
				const bool processed = meter.process_one();
				lock.lock();
				idle = processed || control_changed ? 0 : std::min(idle + 1, 20u);
				// No OS wake or mutex acquisition from filter_audio.
				// Active streams keep the original 5 ms cadence;
				// after ~100 ms without a block, poll at 50 ms.
				const auto delay = meter.enabled() && idle < 20 ? 5ms : 50ms;
				changed.wait_for(lock, delay, [this] { return stopping || control_changed; });
			}
		});
	}

	~AnalysisFilter()
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		changed.notify_one();
		if (worker.joinable())
			worker.join();
	}
};

long long counter(uint64_t value) noexcept
{
	return static_cast<long long>(std::min(value, static_cast<uint64_t>(std::numeric_limits<long long>::max())));
}

void read_proc(void *opaque, calldata_t *args)
{
	auto &meter = static_cast<AnalysisFilter *>(opaque)->meter;
	const auto reading = meter.read(Meter::Clock::now());
	calldata_set_bool(args, "available", reading.available);
	calldata_set_int(args, "sequence", counter(reading.sequence));
	calldata_set_int(args, "frames", reading.frames);
	calldata_set_int(args, "channels", reading.channels);
	calldata_set_int(args, "age_ms", reading.age_ms);
	calldata_set_int(args, "invalid_samples", reading.invalid_samples);
	calldata_set_float(args, "rms", reading.rms);
	calldata_set_float(args, "peak", reading.peak);
	// These two independent lifetime counters are diagnostic, not part of
	// the coherent block snapshot. They can advance between reads.
	calldata_set_int(args, "superseded", counter(meter.superseded()));
	calldata_set_int(args, "rejected", counter(meter.rejected()));
}

void enabled_changed(void *opaque, calldata_t *args)
{
	auto &state = *static_cast<AnalysisFilter *>(opaque);
	state.meter.set_enabled(calldata_bool(args, "enabled"));
	{
		std::lock_guard<std::mutex> lock(state.mutex);
		state.control_changed = true;
	}
	state.changed.notify_one();
}
void removed(void *opaque, obs_source_t *)
{
	static_cast<AnalysisFilter *>(opaque)->meter.invalidate();
}

void *create(obs_data_t *, obs_source_t *source)
{
	try {
		auto state = std::make_unique<AnalysisFilter>(source);
		signal_handler_connect(obs_source_get_signal_handler(source), "enable", enabled_changed, state.get());
		proc_handler_add(
			obs_source_get_proc_handler(source),
			"void starter_audio_analysis_v1(out bool available, out int sequence, out int frames, "
			"out int channels, out int age_ms, out int invalid_samples, out float rms, out float peak, "
			"out int superseded, out int rejected)",
			read_proc, state.get());
		return state.release();
	} catch (...) {
		blog(LOG_ERROR, "[%s] Could not allocate/start audio analysis worker", STARTER_MODULE_ID);
		return nullptr;
	}
}
void destroy(void *opaque)
{
	auto *state = static_cast<AnalysisFilter *>(opaque);
	signal_handler_disconnect(obs_source_get_signal_handler(state->source), "enable", enabled_changed, state);
	// Consumers hold a source reference during proc calls; OBS removes the
	// filter from the parent before destroying this state.
	delete state;
}

const char *name(void *)
{
	return obs_module_text("AudioAnalysis.Name");
}

void summary(AnalysisFilter *state, char *out, size_t size)
{
	const auto reading = state ? state->meter.read(Meter::Clock::now()) : Meter::Reading{};
	if (!reading.available) {
		const char *message = state && !state->meter.enabled()             ? "AudioAnalysis.Disabled"
				      : reading.age_ms >= Meter::freshness.count() ? "AudioAnalysis.Stale"
				      : reading.invalid_samples                    ? "AudioAnalysis.Invalid"
										   : "AudioAnalysis.Waiting";
		std::snprintf(out, size, "%s", obs_module_text(message));
		return;
	}
	std::snprintf(out, size, "%s: %.6f  |  %s: %.6f\n%s: %u  |  %s: %u  |  %s: %lld ms",
		      obs_module_text("AudioAnalysis.RMS"), reading.rms, obs_module_text("AudioAnalysis.Peak"),
		      reading.peak, obs_module_text("AudioAnalysis.Channels"), reading.channels,
		      obs_module_text("AudioAnalysis.Frames"), reading.frames, obs_module_text("AudioAnalysis.Age"),
		      static_cast<long long>(reading.age_ms));
}
bool refresh(obs_properties_t *props, obs_property_t *, void *opaque)
{
	char label[512];
	summary(static_cast<AnalysisFilter *>(opaque), label, sizeof(label));
	obs_property_set_description(obs_properties_get(props, "analysis_summary"), label);
	return true;
}
obs_properties_t *properties(void *opaque)
{
	auto *props = obs_properties_create();
	char label[512];
	summary(static_cast<AnalysisFilter *>(opaque), label, sizeof(label));
	obs_properties_add_text(props, "analysis_summary", label, OBS_TEXT_INFO);
	obs_properties_add_text(props, "analysis_info", obs_module_text("AudioAnalysis.Info"), OBS_TEXT_INFO);
	obs_properties_add_button2(props, "analysis_refresh", obs_module_text("AudioAnalysis.Refresh"), refresh,
				   nullptr);
	return props;
}

obs_audio_data *filter(void *opaque, obs_audio_data *audio)
{
	if (!audio)
		return audio;
	auto &meter = static_cast<AnalysisFilter *>(opaque)->meter;
	const float *planes[Meter::max_channels]{};
	uint32_t channels = 0;
	// libobs supplies planar float samples in the output speaker layout.
	// Count the highest non-null plane, so a hole is rejected by offer.
	for (uint32_t c = 0; c < Meter::max_channels; ++c) {
		planes[c] = reinterpret_cast<const float *>(audio->data[c]);
		if (planes[c])
			channels = c + 1;
	}
	meter.offer(planes, channels, audio->frames, Meter::Clock::now());
	return audio;
}
} // namespace

extern "C" void starter_register_audio_analysis(void)
{
	obs_source_info info{};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = name;
	info.create = create;
	info.destroy = destroy;
	info.get_properties = properties;
	info.filter_audio = filter;
	info.filter_remove = removed;
	obs_register_source(&info);
}
