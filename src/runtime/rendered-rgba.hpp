#pragma once
#include "frame-geometry.hpp"
#include "graphics-scope.hpp"
#include <graphics/vec4.h>

#include <cstring>

namespace starter::runtime {
// All functions require the graphics context. These helpers do not own
// or retain the caller's texture, target or OBS filter references.
inline gs_texture_t *capture_sdr_rgba(obs_source_t *filter, gs_texrender_t *target, uint32_t width,
				      uint32_t height) noexcept
{
	gs_texrender_reset(target);
	if (!gs_texrender_begin(target, width, height))
		return nullptr;
	{
		const BlendScope blend;
		struct vec4 clear;
		vec4_zero(&clear);
		gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
		gs_ortho(0, static_cast<float>(width), 0, static_cast<float>(height), -100, 100);
		gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		obs_source_skip_video_filter(filter);
	}
	gs_texrender_end(target);
	return gs_texrender_get_texture(target);
}

inline void draw_sdr_rgba(gs_texture_t *texture, gs_effect_t *effect, uint32_t width, uint32_t height) noexcept
{
	const bool linear = gs_get_linear_srgb();
	const FramebufferSrgbScope srgb(linear);
	const BlendScope blend;
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	auto *image = gs_effect_get_param_by_name(effect, "image");
	if (linear)
		gs_effect_set_texture_srgb(image, texture);
	else
		gs_effect_set_texture(image, texture);
	while (gs_effect_loop(effect, "Draw"))
		gs_draw_sprite(texture, 0, width, height);
}

// Sample captured premultiplied RGBA8 in byte space with OBS's linear
// clamp sampler. This is approximate relative to the Q8 CPU resize;
// no area filtering or original full-resolution alpha reconstruction.
// Render lane only; destination must be independent of source.
inline gs_texture_t *reduce_sdr_rgba(gs_texture_t *source, gs_texrender_t *target, gs_effect_t *effect, uint32_t width,
				     uint32_t height) noexcept
{
	if (!source || !target || !effect || !width || !height || gs_texture_get_color_format(source) != GS_RGBA ||
	    width > gs_texture_get_width(source) || height > gs_texture_get_height(source) ||
	    source == gs_texrender_get_texture(target))
		return nullptr;
	auto *image = gs_effect_get_param_by_name(effect, "image");
	if (!image || !gs_effect_get_technique(effect, "Draw"))
		return nullptr;
	gs_texrender_reset(target);
	if (!gs_texrender_begin(target, width, height))
		return nullptr;
	{
		const BlendScope blend;
		const FramebufferSrgbScope srgb(false);
		gs_matrix_push();
		gs_matrix_identity();
		gs_ortho(0, static_cast<float>(width), 0, static_cast<float>(height), -100, 100);
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		gs_effect_set_texture(image, source);
		while (gs_effect_loop(effect, "Draw"))
			gs_draw_sprite(source, 0, width, height);
		gs_matrix_pop();
	}
	gs_texrender_end(target);
	return gs_texrender_get_texture(target);
}

// Caller provides a matching dynamic RGBA texture and initialized,
// accessible packed bytes. Map/unmap and copy are synchronous with this
// call; true means the mapped rows were written, not GPU completion.
inline bool upload_packed(gs_texture_t *texture, const uint8_t *bytes, size_t length, uint32_t width, uint32_t height,
			  uint8_t bpp) noexcept
{
	if ((bpp != 2 && bpp != 4) || !texture || !bytes || !valid_frame_geometry(width, height) ||
	    gs_texture_get_width(texture) != width || gs_texture_get_height(texture) != height ||
	    gs_texture_get_color_format(texture) != (bpp == 2 ? GS_R8G8 : GS_RGBA) ||
	    length != size_t(width) * height * bpp)
		return false;
	uint8_t *mapped = nullptr;
	uint32_t stride = 0;
	if (!gs_texture_map(texture, &mapped, &stride))
		return false;
	const size_t row = size_t(width) * bpp;
	const bool valid = mapped && stride >= row;
	if (valid)
		for (uint32_t y = 0; y < height; ++y)
			std::memcpy(mapped + size_t(y) * stride, bytes + size_t(y) * row, row);
	gs_texture_unmap(texture);
	return valid;
}
inline bool upload_packed_rgba(gs_texture_t *texture, const uint8_t *bytes, size_t length, uint32_t w,
			       uint32_t h) noexcept
{
	return upload_packed(texture, bytes, length, w, h, 4);
}

// Expand RG8 to a normal RGBA8 texture before the original sRGB-aware
// presentation. Point sampling in byte space preserves every stored byte.
// The independent RGBA target costs GPU storage, not a host transfer.
inline gs_texture_t *unpack_edge_rg(gs_texture_t *source, gs_texrender_t *target, gs_effect_t *effect, uint32_t w,
				    uint32_t h) noexcept
{
	if (!source || !target || !effect || !w || !h || gs_texture_get_color_format(source) != GS_R8G8 ||
	    gs_texture_get_width(source) != w || gs_texture_get_height(source) != h)
		return nullptr;
	auto *image = gs_effect_get_param_by_name(effect, "image");
	if (!image || !gs_effect_get_technique(effect, "Draw"))
		return nullptr;
	gs_texrender_reset(target);
	if (!gs_texrender_begin(target, w, h))
		return nullptr;
	{
		const BlendScope blend;
		const FramebufferSrgbScope srgb(false);
		gs_matrix_push();
		gs_matrix_identity();
		gs_ortho(0, float(w), 0, float(h), -100, 100);
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		gs_effect_set_texture(image, source);
		while (gs_effect_loop(effect, "Draw"))
			gs_draw_sprite(source, 0, w, h);
		gs_matrix_pop();
	}
	gs_texrender_end(target);
	return gs_texrender_get_texture(target);
}
} // namespace starter::runtime
