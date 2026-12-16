#include <obs-module.h>
#include "../runtime/graphics-scope.hpp"
#include <graphics/vec4.h>
#include <atomic>
#include <algorithm>
#include <new>

namespace {
constexpr const char *id = STARTER_MODULE_ID ".solid-source";
struct Solid {
	// A single snapshot keeps color and render dimensions coherent.
	std::atomic<uint64_t> state{0};
};
uint32_t width(uint64_t state)
{
	return static_cast<uint32_t>((state >> 32) & 0xffff);
}
uint32_t height(uint64_t state)
{
	return static_cast<uint32_t>(state >> 48);
}
void update(void *data, obs_data_t *settings)
{
	const auto w = std::clamp<long long>(obs_data_get_int(settings, "width"), 1, 4096);
	const auto h = std::clamp<long long>(obs_data_get_int(settings, "height"), 1, 4096);
	const uint32_t color = static_cast<uint32_t>(obs_data_get_int(settings, "color")) | 0xff000000U;
	static_cast<Solid *>(data)->state.store((static_cast<uint64_t>(h) << 48) | (static_cast<uint64_t>(w) << 32) |
						color);
}
void *create(obs_data_t *settings, obs_source_t *)
{
	auto *state = new (std::nothrow) Solid;
	if (state)
		update(state, settings);
	return state;
}
void destroy(void *data)
{
	delete static_cast<Solid *>(data);
}
const char *name(void *)
{
	return obs_module_text("SolidSource.Name");
}
void defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "width", 640);
	obs_data_set_default_int(settings, "height", 360);
	obs_data_set_default_int(settings, "color", 0xff808080);
}
obs_properties_t *properties(void *)
{
	auto *props = obs_properties_create();
	obs_properties_add_color(props, "color", obs_module_text("SolidSource.Color"));
	obs_properties_add_int(props, "width", obs_module_text("SolidSource.Width"), 1, 4096, 1);
	obs_properties_add_int(props, "height", obs_module_text("SolidSource.Height"), 1, 4096, 1);
	return props;
}
uint32_t get_width(void *data)
{
	return width(static_cast<Solid *>(data)->state.load());
}
uint32_t get_height(void *data)
{
	return height(static_cast<Solid *>(data)->state.load());
}
void render(void *data, gs_effect_t *)
{
	const auto state = static_cast<Solid *>(data)->state.load();
	gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_SOLID);
	if (!effect)
		return;
	struct vec4 color;
	const bool linear = gs_get_linear_srgb();
	if (linear)
		vec4_from_rgba_srgb(&color, static_cast<uint32_t>(state));
	else
		vec4_from_rgba(&color, static_cast<uint32_t>(state));
	const starter::runtime::FramebufferSrgbScope framebuffer(linear);
	gs_effect_set_vec4(gs_effect_get_param_by_name(effect, "color"), &color);
	while (gs_effect_loop(effect, "Solid"))
		gs_draw_sprite(nullptr, 0, width(state), height(state));
}
} // namespace

extern "C" void starter_register_solid_source(void)
{
	obs_source_info info{};
	info.id = id;
	info.type = OBS_SOURCE_TYPE_INPUT;
	// CUSTOM_DRAW belongs to sources that own their draw path (this one
	// draws a solid sprite itself). Do not copy it onto effect filters:
	// bundled filters use VIDEO|SRGB with the default process-filter path.
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB;
	info.get_name = name;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_defaults = defaults;
	info.get_properties = properties;
	info.get_width = get_width;
	info.get_height = get_height;
	info.video_render = render;
	info.icon_type = OBS_ICON_TYPE_COLOR;
	obs_register_source(&info);
}
