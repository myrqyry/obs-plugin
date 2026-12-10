#include <obs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef STARTER_TEST_CUDA_CREATE_FAILURE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <util/base.h>

// Test executable only: fail one thread creation on the calling lane.
// No production fault-injection setting or process-wide resource exhaustion.
static _Thread_local bool reject_thread;
static _Thread_local unsigned rejected_threads;
static _Thread_local unsigned create_diagnostics;
__attribute__((visibility("default"))) int pthread_create(pthread_t *thread, const pthread_attr_t *attr,
							  void *(*entry)(void *), void *arg)
{
	if (reject_thread) {
		reject_thread = false;
		++rejected_threads;
		return EAGAIN;
	}
	typedef int (*create_fn)(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
	create_fn real_create = NULL;
	void *symbol = dlsym(RTLD_NEXT, "pthread_create");
	if (!symbol)
		return EAGAIN;
	memcpy(&real_create, &symbol, sizeof(real_create));
	return real_create(thread, attr, entry, arg);
}

static void capture_create_error(int level, const char *format, va_list args, void *param)
{
	(void)param;
	char message[1024];
	vsnprintf(message, sizeof message, format, args);
	if (level == LOG_ERROR && strstr(message, "[" STARTER_MODULE_ID "] Could not allocate/start CUDA GL filter"))
		++create_diagnostics;
}

static bool test_cuda_create_failure(void)
{
	log_handler_t previous;
	void *param;
	base_get_log_handler(&previous, &param);
	base_set_log_handler(capture_create_error, NULL);
	reject_thread = true;
	obs_source_t *failed = obs_source_create_private(STARTER_MODULE_ID ".cuda-gl-edge", "Failure probe", NULL);
	reject_thread = false;
	calldata_t args = {0};
	// libobs may return an instance with null plugin data on create failure.
	bool failed_has_proc = failed &&
			       proc_handler_call(obs_source_get_proc_handler(failed), "starter_cuda_gl_edge_v1", &args);
	calldata_free(&args);
	obs_source_release(failed);
	base_set_log_handler(previous, param);
	obs_source_t *recovered = obs_source_create_private(STARTER_MODULE_ID ".cuda-gl-edge", "Recovery probe", NULL);
	calldata_t status = {0};
	bool recovered_has_proc = recovered && proc_handler_call(obs_source_get_proc_handler(recovered),
								 "starter_cuda_gl_edge_v1", &status);
	calldata_free(&status);
	obs_source_release(recovered);
	bool ok = rejected_threads == 1 && create_diagnostics == 1 && !failed_has_proc && recovered_has_proc;
	fprintf(stderr, "CUDA GL create failure: %s (rejected=%u diagnostic=%u failed_proc=%d recovered=%d)\n",
		ok ? "PASS" : "FAIL", rejected_threads, create_diagnostics, failed_has_proc, recovered_has_proc);
	return ok;
}
#endif

static bool registered_type(const char *suffix, bool filter)
{
	const char *id;
	char expected[192];
	snprintf(expected, sizeof expected, "%s.%s", STARTER_MODULE_ID, suffix);
	for (size_t i = 0; filter ? obs_enum_filter_types(i, &id) : obs_enum_input_types(i, &id); ++i)
		if (strcmp(id, expected) == 0)
			return true;
	return false;
}

static bool check_type(const char *suffix, bool filter, bool expected)
{
	if (registered_type(suffix, filter) == expected)
		return true;
	fprintf(stderr, "Unexpected registration for %s (expected %d)\n", suffix, (int)expected);
	return false;
}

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
	const char *binary = argv[1], *data = argv[2];
#ifdef STARTER_HEADLESS_PROBE
	const char *staged_binary = getenv("STARTER_TEST_MODULE_BINARY");
	const char *staged_data = getenv("STARTER_TEST_MODULE_DATA");
	if (!!staged_binary != !!staged_data || (staged_binary && (!*staged_binary || !*staged_data))) {
		obs_shutdown();
		return 1;
	}
	if (staged_binary) {
		binary = staged_binary;
		data = staged_data;
	}
#endif
	int result = obs_open_module(&module, binary, data);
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
	bool valid = true;
#ifdef STARTER_CUDA_GL_EDGE
	valid = check_type("cuda-gl-edge", true, true) && valid;
#else
	valid = check_type("cuda-gl-edge", true, false) && valid;
#endif
#ifdef STARTER_GPU_WORKER_FILTER
	valid = check_type("gpu-worker-filter", true, true) && valid;
#else
	valid = check_type("gpu-worker-filter", true, false) && valid;
#endif
#ifdef STARTER_GPU_CAPTURE
	valid = check_type("gpu-capture", true, true) && valid;
#else
	valid = check_type("gpu-capture", true, false) && valid;
#endif
#ifdef STARTER_ASYNC_VIDEO_FILTER
	valid = check_type("async-video-filter", true, true) && valid;
#else
	valid = check_type("async-video-filter", true, false) && valid;
#endif
#ifdef STARTER_ASYNC_VIDEO
	valid = check_type("async-video", false, true) && valid;
#else
	valid = check_type("async-video", false, false) && valid;
#endif
#ifdef STARTER_AUDIO_GAIN
	valid = check_type("audio-gain", true, true) && valid;
#else
	valid = check_type("audio-gain", true, false) && valid;
#endif
#ifdef STARTER_AUDIO_ANALYSIS
	valid = check_type("audio-analysis", true, true) && valid;
#else
	valid = check_type("audio-analysis", true, false) && valid;
#endif
#ifdef STARTER_SOLID_SOURCE
	valid = check_type("solid-source", false, true) && valid;
#else
	valid = check_type("solid-source", false, false) && valid;
#endif
#ifdef STARTER_VIDEO_DIM
	valid = check_type("video-dim", true, true) && valid;
#else
	valid = check_type("video-dim", true, false) && valid;
#endif
	if (!valid) {
		obs_shutdown();
		return 6;
	}
	fprintf(stderr, "Module registration and locale: PASS\n");
#ifdef STARTER_HAS_FEATURES
	int features_result = test_starter_features(missing_effect);
#ifdef STARTER_TEST_CUDA_CREATE_FAILURE
	if (!features_result && !test_cuda_create_failure())
		features_result = 7;
#endif
	obs_shutdown();
	return features_result;
#else
	obs_shutdown();
	return 0;
#endif
}
