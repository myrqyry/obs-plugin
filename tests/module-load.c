#include <obs.h>
#include <stdio.h>
#include <string.h>

static bool direct_registered(void)
{
	const char *id;
	for (size_t i = 0; obs_enum_filter_types(i, &id); ++i)
		if (!strcmp(id, STARTER_MODULE_ID ".cuda-gl-edge"))
			return true;
	return false;
}
#ifndef STARTER_GPU_WORKER_FILTER
static bool gpu_worker_registered(void)
{
	const char *id;
	for (size_t i = 0; obs_enum_filter_types(i, &id); ++i)
		if (!strcmp(id, STARTER_MODULE_ID ".gpu-worker-filter"))
			return true;
	return false;
}
#endif

#ifndef STARTER_GPU_CAPTURE
static bool capture_registered(void)
{
	const char *id;
	for (size_t i = 0; obs_enum_filter_types(i, &id); ++i)
		if (strcmp(id, STARTER_MODULE_ID ".gpu-capture") == 0)
			return true;
	return false;
}
#endif

#ifndef STARTER_ASYNC_VIDEO_FILTER
static bool async_filter_registered(void)
{
	const char *id;
	for (size_t i = 0; obs_enum_filter_types(i, &id); ++i)
		if (strcmp(id, STARTER_MODULE_ID ".async-video-filter") == 0)
			return true;
	return false;
}
#endif

#ifndef STARTER_ASYNC_VIDEO
static bool async_registered(void)
{
	const char *id;
	for (size_t i = 0; obs_enum_input_types(i, &id); ++i)
		if (strcmp(id, STARTER_MODULE_ID ".async-video") == 0)
			return true;
	return false;
}
#endif

#ifndef STARTER_AUDIO_GAIN
static int gain_registered(void)
{
	const char *id;
	for (size_t i = 0; obs_enum_filter_types(i, &id); ++i)
		if (strcmp(id, STARTER_MODULE_ID ".audio-gain") == 0)
			return 1;
	return 0;
}
#endif

#ifndef STARTER_AUDIO_ANALYSIS
static int analysis_registered(void)
{
	const char *id;
	for (size_t i = 0; obs_enum_filter_types(i, &id); ++i)
		if (strcmp(id, STARTER_MODULE_ID ".audio-analysis") == 0)
			return 1;
	return 0;
}
#endif

#ifndef STARTER_SOLID_SOURCE
static int solid_registered(void)
{
	const char *id;
	for (size_t i = 0; obs_enum_input_types(i, &id); ++i)
		if (strcmp(id, STARTER_MODULE_ID ".solid-source") == 0)
			return 1;
	return 0;
}
#endif

#ifndef STARTER_VIDEO_DIM
static int dim_registered(void)
{
	const char *id;
	for (size_t i = 0; obs_enum_filter_types(i, &id); ++i)
		if (strcmp(id, STARTER_MODULE_ID ".video-dim") == 0)
			return 1;
	return 0;
}
#endif

#ifdef STARTER_HAS_FEATURES
int test_starter_features(bool missing_effect);
#endif

int main(int argc, char **argv)
{
	bool missing_effect = false;
#ifdef STARTER_VIDEO_DIM
	missing_effect = argc == 4 && strcmp(argv[3], "--missing-video-dim-effect") == 0;
#endif
	if (argc != 3 && !missing_effect)
		return 1;
	if (!obs_startup("en-US", NULL, NULL))
		return 2;
	obs_module_t *module = NULL;
	int result = obs_open_module(&module, argv[1], argv[2]);
	if (result != MODULE_SUCCESS || !module) {
		fprintf(stderr, "obs_open_module failed: %d\n", result);
		obs_shutdown();
		return 3;
	}
	if (!obs_init_module(module)) {
		obs_shutdown();
		return 4;
	}
	const char *name = NULL;
	const char *description = NULL;
	if (!obs_module_get_locale_string(module, "Plugin.Name", &name) || !name ||
	    !obs_module_get_locale_string(module, "Plugin.Description", &description) || !description ||
	    !obs_get_module_name(module) || strcmp(obs_get_module_name(module), name) ||
	    !obs_get_module_description(module) || strcmp(obs_get_module_description(module), description)) {
		fprintf(stderr, "Missing or incorrect localized plugin metadata\n");
		obs_shutdown();
		return 5;
	}
#ifdef STARTER_CUDA_GL_EDGE
	if (!direct_registered()) {
#else
	if (direct_registered()) {
#endif
		fprintf(stderr, "Unexpected direct CUDA GL filter registration\n");
		obs_shutdown();
		return 6;
	}
#ifndef STARTER_GPU_WORKER_FILTER
	if (gpu_worker_registered()) {
		fprintf(stderr, "Unselected GPU worker filter registered\n");
		obs_shutdown();
		return 6;
	}
#endif
#ifndef STARTER_GPU_CAPTURE
	if (capture_registered()) {
		fprintf(stderr, "Unselected GPU capture filter registered\n");
		obs_shutdown();
		return 6;
	}
#endif
#ifndef STARTER_ASYNC_VIDEO_FILTER
	if (async_filter_registered()) {
		fprintf(stderr, "Unselected async video filter registered\n");
		obs_shutdown();
		return 6;
	}
#endif
#ifndef STARTER_ASYNC_VIDEO
	if (async_registered()) {
		fprintf(stderr, "Unselected async source registered\n");
		obs_shutdown();
		return 6;
	}
#endif
#ifndef STARTER_AUDIO_GAIN
	if (gain_registered()) {
		fprintf(stderr, "Unselected gain filter registered\n");
		obs_shutdown();
		return 6;
	}
#endif
#ifndef STARTER_AUDIO_ANALYSIS
	if (analysis_registered()) {
		fprintf(stderr, "Unselected analysis filter registered\n");
		obs_shutdown();
		return 6;
	}
#endif
#ifndef STARTER_SOLID_SOURCE
	if (solid_registered()) {
		fprintf(stderr, "Unselected solid source registered\n");
		obs_shutdown();
		return 6;
	}
#endif
#ifndef STARTER_VIDEO_DIM
	if (dim_registered()) {
		fprintf(stderr, "Unselected dim filter registered\n");
		obs_shutdown();
		return 6;
	}
#endif
#ifdef STARTER_HAS_FEATURES
	int features_result = test_starter_features(missing_effect);
	obs_shutdown();
	return features_result;
#else
	obs_shutdown();
	return 0;
#endif
}
