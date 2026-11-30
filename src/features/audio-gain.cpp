#include <obs-module.h>
#include <atomic>
#include <cmath>
#include <algorithm>
#include <new>

namespace {
constexpr const char *id = STARTER_MODULE_ID ".audio-gain";
struct Gain {
	std::atomic<float> multiplier{1.0f};
};
static_assert(std::atomic<float>::is_always_lock_free, "Audio control must be lock-free");

void update(void *data, obs_data_t *settings)
{
	double db = obs_data_get_double(settings, "gain_db");
	if (!std::isfinite(db))
		db = 0.0;
	db = std::clamp(db, -60.0, 24.0);
	static_cast<Gain *>(data)->multiplier.store(static_cast<float>(std::pow(10.0, db / 20.0)),
						    std::memory_order_relaxed);
}
void *create(obs_data_t *settings, obs_source_t *)
{
	auto *state = new (std::nothrow) Gain;
	if (state)
		update(state, settings);
	return state;
}
void destroy(void *data)
{
	delete static_cast<Gain *>(data);
}
const char *name(void *)
{
	return obs_module_text("AudioGain.Name");
}
void defaults(obs_data_t *settings)
{
	obs_data_set_default_double(settings, "gain_db", 0.0);
}
obs_properties_t *properties(void *)
{
	auto *props = obs_properties_create();
	obs_properties_add_float_slider(props, "gain_db", obs_module_text("AudioGain.Gain"), -60.0, 24.0, 0.1);
	return props;
}
obs_audio_data *filter(void *data, obs_audio_data *audio)
{
	const float gain = static_cast<Gain *>(data)->multiplier.load(std::memory_order_relaxed);
	if (!audio || gain == 1.0f)
		return audio;
	for (auto *plane : audio->data) {
		if (!plane)
			continue;
		auto *samples = reinterpret_cast<float *>(plane);
		for (uint32_t i = 0; i < audio->frames; ++i)
			samples[i] *= gain;
	}
	return audio;
}
} // namespace

extern "C" void starter_register_audio_gain(void)
{
	obs_source_info info{};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = name;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_defaults = defaults;
	info.get_properties = properties;
	info.filter_audio = filter;
	obs_register_source(&info);
}
