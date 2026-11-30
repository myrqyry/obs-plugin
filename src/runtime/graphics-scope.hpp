#pragma once
#include <obs.h>

namespace starter::runtime {
// For explicit resource create/destroy paths, never for ordinary code in
// an already-owned video_render or display draw callback.
class GraphicsScope {
public:
	GraphicsScope() noexcept { obs_enter_graphics(); }
	~GraphicsScope() { obs_leave_graphics(); }
	GraphicsScope(const GraphicsScope &) = delete;
	GraphicsScope &operator=(const GraphicsScope &) = delete;
};

// Both guards below require an already active graphics context.
class BlendScope {
public:
	BlendScope() noexcept { gs_blend_state_push(); }
	~BlendScope() { gs_blend_state_pop(); }
	BlendScope(const BlendScope &) = delete;
	BlendScope &operator=(const BlendScope &) = delete;
};

class FramebufferSrgbScope {
	const bool previous_;
public:
	explicit FramebufferSrgbScope(bool enabled) noexcept
		: previous_(gs_framebuffer_srgb_enabled())
	{
		gs_enable_framebuffer_srgb(enabled);
	}
	~FramebufferSrgbScope() { gs_enable_framebuffer_srgb(previous_); }
	FramebufferSrgbScope(const FramebufferSrgbScope &) = delete;
	FramebufferSrgbScope &operator=(const FramebufferSrgbScope &) = delete;
};
} // namespace starter::runtime
