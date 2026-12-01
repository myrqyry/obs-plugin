/*
Plugin Name
Copyright (C) <Year> <Developer> <Email Address>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include <obs-module.h>
#include <plugin-support.h>
#ifdef STARTER_RUST_PIXELS
#include "runtime/pixel-kernels.h"
#endif

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

#ifdef STARTER_CUDA_GL_EDGE
void starter_register_cuda_gl_edge(void);
#endif
#ifdef STARTER_GPU_WORKER_FILTER
void starter_register_gpu_worker_filter(void);
#endif
#ifdef STARTER_GPU_CAPTURE
void starter_register_gpu_capture(void);
#endif
#ifdef STARTER_ASYNC_VIDEO_FILTER
void starter_register_async_video_filter(void);
#endif
#ifdef STARTER_ASYNC_VIDEO
void starter_register_async_video(void);
#endif
#ifdef STARTER_AUDIO_ANALYSIS
void starter_register_audio_analysis(void);
#endif
#ifdef STARTER_AUDIO_GAIN
void starter_register_audio_gain(void);
#endif
#ifdef STARTER_SOLID_SOURCE
void starter_register_solid_source(void);
#endif

#ifdef STARTER_VIDEO_DIM
void starter_register_video_dim(void);
#endif

#ifdef STARTER_NATIVE_DOCK
void starter_register_native_dock(void);
void starter_unregister_native_dock(void);
#endif

bool obs_module_load(void)
{
#ifdef STARTER_RUST_PIXELS
	obs_log(LOG_INFO, "Rust pixel kernels: %s", starter_pixels_backend_v1() == 2 ? "AVX2" : "scalar");
#endif
#ifdef STARTER_NATIVE_DOCK
	starter_register_native_dock();
#endif
#ifdef STARTER_VIDEO_DIM
	starter_register_video_dim();
#endif
#ifdef STARTER_CUDA_GL_EDGE
	starter_register_cuda_gl_edge();
#endif
#ifdef STARTER_GPU_WORKER_FILTER
	starter_register_gpu_worker_filter();
#endif
#ifdef STARTER_GPU_CAPTURE
	starter_register_gpu_capture();
#endif
#ifdef STARTER_ASYNC_VIDEO_FILTER
	starter_register_async_video_filter();
#endif
#ifdef STARTER_ASYNC_VIDEO
	starter_register_async_video();
#endif
#ifdef STARTER_AUDIO_ANALYSIS
	starter_register_audio_analysis();
#endif
#ifdef STARTER_AUDIO_GAIN
	starter_register_audio_gain();
#endif
#ifdef STARTER_SOLID_SOURCE
	starter_register_solid_source();
#endif
	obs_log(LOG_INFO, "plugin loaded successfully (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
#ifdef STARTER_NATIVE_DOCK
	starter_unregister_native_dock();
#endif
	obs_log(LOG_INFO, "plugin unloaded");
}

const char *obs_module_name(void)
{
	return obs_module_text("Plugin.Name");
}

const char *obs_module_description(void)
{
	return obs_module_text("Plugin.Description");
}
