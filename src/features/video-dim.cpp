#include <obs-module.h>
#include "../runtime/graphics-scope.hpp"
#include <plugin-support.h>
#include <util/bmem.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <new>

namespace {
constexpr const char *id = STARTER_MODULE_ID ".video-dim";
struct Dim {
	obs_source_t *context;
	gs_effect_t *effect = nullptr;
	gs_eparam_t *multiplier_param = nullptr;
	// One coherent value even when another OBS graphics caller renders.
	std::atomic<float> multiplier{1.0f};
};

void update(void *data, obs_data_t *settings)
{
	double value = obs_data_get_double(settings, "multiplier");
	if (!std::isfinite(value))
		value = 1.0;
	static_cast<Dim *>(data)->multiplier.store(static_cast<float>(std::clamp(value, 0.0, 1.0)),
						   std::memory_order_relaxed);
}
void destroy(void *data)
{
	auto *state = static_cast<Dim *>(data);
	if (state->effect) {
		const starter::runtime::GraphicsScope graphics;
		gs_effect_destroy(state->effect);
	}
	delete state;
}
void *create(obs_data_t *settings, obs_source_t *context)
{
	auto *state = new (std::nothrow) Dim{context};
	if (!state)
		return nullptr;
	char *path = obs_module_file("effects/starter-video-dim.effect");
	{
		const starter::runtime::GraphicsScope graphics;
		if (path)
			state->effect = gs_effect_create_from_file(path, nullptr);
		if (state->effect)
			state->multiplier_param = gs_effect_get_param_by_name(state->effect, "multiplier");
		if (state->effect && (!state->multiplier_param || !gs_effect_get_technique(state->effect, "Draw"))) {
			gs_effect_destroy(state->effect);
			state->effect = nullptr;
			state->multiplier_param = nullptr;
		}
	}
	bfree(path);
	if (!state->effect)
		obs_log(LOG_WARNING, "Video dim effect unavailable; passing input through");
	update(state, settings);
	return state;
}
const char *name(void *)
{
	return obs_module_text("VideoDim.Name");
}
void defaults(obs_data_t *settings)
{
	obs_data_set_default_double(settings, "multiplier", 1.0);
}
obs_properties_t *properties(void *)
{
	auto *props = obs_properties_create();
	obs_properties_add_text(props, "sdr_info", obs_module_text("VideoDim.Info"), OBS_TEXT_INFO);
	obs_properties_add_float_slider(props, "multiplier", obs_module_text("VideoDim.Amount"), 0.0, 1.0, 0.01);
	return props;
}
enum gs_color_space color_space(void *data, size_t count, const enum gs_color_space *preferred)
{
	auto *state = static_cast<Dim *>(data);
	auto *target = obs_filter_get_target(state->context);
	return target ? obs_source_get_color_space(target, count, preferred) : GS_CS_SRGB;
}
void render(void *data, gs_effect_t *)
{
	auto *state = static_cast<Dim *>(data);
	const enum gs_color_space spaces[] = {GS_CS_SRGB, GS_CS_SRGB_16F, GS_CS_709_EXTENDED, GS_CS_709_SCRGB};
	const auto space = color_space(data, sizeof(spaces) / sizeof(spaces[0]), spaces);
	const float multiplier = state->multiplier.load(std::memory_order_relaxed);
	if (!state->effect || multiplier == 1.0f || (space != GS_CS_SRGB && space != GS_CS_SRGB_16F)) {
		obs_source_skip_video_filter(state->context);
		return;
	}
	if (!obs_source_process_filter_begin_with_color_space(state->context, gs_get_format_from_space(space), space,
							      OBS_ALLOW_DIRECT_RENDERING))
		return;
	gs_effect_set_float(state->multiplier_param, multiplier);
	const starter::runtime::BlendScope blend;
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_process_filter_end(state->context, state->effect, 0, 0);
}
} // namespace

extern "C" void starter_register_video_dim(void)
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
	obs_register_source(&info);
}
