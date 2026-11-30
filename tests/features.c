#include <obs.h>
#include <graphics/vec4.h>
#include <util/platform.h>
#include <util/bmem.h>
#include <stdlib.h>
#include <util/threading.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef STARTER_AUDIO_GAIN
struct captured_audio {
	unsigned calls;
	bool ok;
	float expected;
};

static const char *test_audio_name(void *unused)
{
	(void)unused;
	return "Test audio input";
}

static void *test_audio_create(obs_data_t *settings, obs_source_t *source)
{
	(void)settings;
	return source;
}

static void test_audio_destroy(void *data)
{
	(void)data;
}

static void capture(void *param, obs_source_t *source, const struct audio_data *audio, bool muted)
{
	(void)source;
	(void)muted;
	struct captured_audio *result = param;
	result->calls++;
	if (audio->frames != 8 || !audio->data[0] || !audio->data[1]) {
		result->ok = false;
		return;
	}
	for (unsigned c = 0; c < 2; ++c) {
		const float *samples = (const float *)audio->data[c];
		for (unsigned i = 0; i < audio->frames; ++i) {
			float expected = (c == 0 ? 0.125f : -0.25f) * result->expected;
			if (!isfinite(samples[i]) || fabsf(samples[i] - expected) > 0.00001f) {
				if (result->ok)
					fprintf(stderr, "Channel %u sample %u: %.6f expected %.6f\n", c, i, samples[i], expected);
				result->ok = false;
			}
		}
	}
}

static bool send_audio(obs_source_t *source, struct captured_audio *result, float gain, uint64_t timestamp)
{
	float left[8], right[8];
	for (unsigned i = 0; i < 8; ++i) {
		left[i] = 0.125f;
		right[i] = -0.25f;
	}
	struct obs_source_audio audio = {
		.data = {(const uint8_t *)left, (const uint8_t *)right},
		.frames = 8, .speakers = SPEAKERS_STEREO, .format = AUDIO_FORMAT_FLOAT_PLANAR,
		.samples_per_sec = 48000, .timestamp = timestamp,
	};
	result->ok = true;
	result->calls = 0;
	result->expected = gain;
	obs_source_output_audio(source, &audio);
	if (result->calls != 1 || !result->ok)
		fprintf(stderr, "Audio gain %.6f: calls=%u values=%s\n", gain, result->calls, result->ok ? "ok" : "wrong");
	return result->calls == 1 && result->ok;
}

static bool test_audio_gain(void)
{
	struct obs_audio_info audio = {.samples_per_sec = 48000, .speakers = SPEAKERS_STEREO};
	if (!obs_reset_audio(&audio))
		return false;
	struct obs_source_info info = {
		.id = "starter-test-audio-input",
		.type = OBS_SOURCE_TYPE_INPUT, .output_flags = OBS_SOURCE_AUDIO,
		.get_name = test_audio_name, .create = test_audio_create, .destroy = test_audio_destroy,
	};
	obs_register_source(&info);
	obs_source_t *input = obs_source_create_private(info.id, "Test audio", NULL);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".audio-gain", "Test gain", NULL);
	obs_data_t *settings = obs_data_create();
	bool ok = input && filter && obs_source_get_type(filter) == OBS_SOURCE_TYPE_FILTER &&
		  (obs_source_get_output_flags(filter) & OBS_SOURCE_AUDIO);
	if (!ok)
		fprintf(stderr, "Gain registration: input=%p filter=%p type=%d flags=%u\n", (void *)input, (void *)filter, filter ? (int)obs_source_get_type(filter) : -1, filter ? obs_source_get_output_flags(filter) : 0);
	if (ok) {
		struct captured_audio result = {0};
		uint64_t ts = os_gettime_ns();
		obs_source_filter_add(input, filter);
		obs_source_add_audio_capture_callback(input, capture, &result);
		ok = send_audio(input, &result, 1.0f, ts);
		obs_data_set_double(settings, "gain_db", 6.020599913279624);
		obs_source_update(filter, settings);
		ok = send_audio(input, &result, 2.0f, ts + 166667) && ok;
		obs_data_set_double(settings, "gain_db", -6.020599913279624);
		obs_source_update(filter, settings);
		ok = send_audio(input, &result, 0.5f, ts + 333333) && ok;
		obs_source_set_enabled(filter, false);
		ok = send_audio(input, &result, 1.0f, ts + 500000) && ok;
		obs_source_set_enabled(filter, true);
		obs_data_set_double(settings, "gain_db", 999.0);
		obs_source_update(filter, settings);
		ok = send_audio(input, &result, 15.848932f, ts + 666667) && ok;
		obs_source_filter_remove(input, filter);
		ok = send_audio(input, &result, 1.0f, ts + 833333) && ok;
		obs_source_remove_audio_capture_callback(input, capture, &result);
	}
	obs_data_release(settings);
	obs_source_release(filter);
	obs_source_release(input);
	fprintf(stderr, "Starter gain: %s (real libobs filter, stereo, default, boost, cut, disabled, clamp, detach)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
#endif

#if defined(STARTER_SOLID_SOURCE) || defined(STARTER_VIDEO_DIM)
static bool check_pixels_with_tolerance(obs_source_t *source, uint32_t width, uint32_t height,
					const uint8_t expected[4], int tolerance)
{
	bool ok = false;
	obs_enter_graphics();
	gs_texrender_t *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	gs_stagesurf_t *stage = gs_stagesurface_create(width, height, GS_RGBA);
	if (target && stage && gs_texrender_begin(target, width, height)) {
		struct vec4 clear;
		vec4_zero(&clear);
		gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
		gs_matrix_push();
		gs_matrix_identity();
		gs_ortho(0.0f, (float)width, 0.0f, (float)height, -100.0f, 100.0f);
		gs_blend_state_push();
		gs_reset_blend_state();
		gs_enable_depth_test(false);
		gs_set_cull_mode(GS_NEITHER);
		obs_source_video_render(source);
		gs_blend_state_pop();
		gs_matrix_pop();
		gs_texrender_end(target);
		gs_stage_texture(stage, gs_texrender_get_texture(target));
		uint8_t *bytes = NULL;
		uint32_t stride = 0;
		if (gs_stagesurface_map(stage, &bytes, &stride)) {
			ok = stride >= width * 4;
			for (uint32_t y = 0; ok && y < height; ++y)
				for (uint32_t x = 0; ok && x < width; ++x)
					for (unsigned c = 0; ok && c < 4; ++c) {
						const int diff = (int)bytes[y * stride + x * 4 + c] - (int)expected[c];
						ok = diff >= -tolerance && diff <= tolerance;
					}
			if (!ok)
				fprintf(stderr, "Unexpected pixel RGBA %u %u %u %u\n", bytes[0], bytes[1], bytes[2], bytes[3]);
			gs_stagesurface_unmap(stage);
		}
	}
	if (stage)
		gs_stagesurface_destroy(stage);
	if (target)
		gs_texrender_destroy(target);
	obs_leave_graphics();
	return ok;
}

static bool check_pixels(obs_source_t *source, uint32_t width, uint32_t height, const uint8_t expected[4])
{
	return check_pixels_with_tolerance(source, width, height, expected, 0);
}
#endif

#ifdef STARTER_SOLID_SOURCE
static bool test_solid_source(void)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_int(settings, "width", 16);
	obs_data_set_int(settings, "height", 8);
	obs_data_set_int(settings, "color", 0x000000ff);
	obs_source_t *source = obs_source_create_private(STARTER_MODULE_ID ".solid-source", "Test solid", settings);
	const uint8_t red[4] = {255, 0, 0, 255};
	const uint8_t green[4] = {0, 255, 0, 255};
	bool ok = source && obs_source_get_width(source) == 16 && obs_source_get_height(source) == 8;
	if (ok)
		ok = check_pixels(source, 16, 8, red);
	obs_data_set_int(settings, "color", 0x0000ff00);
	obs_data_set_int(settings, "width", -1);
	obs_data_set_int(settings, "height", 12);
	if (source) {
		obs_source_update(source, settings);
		// OBS applies video updates on the video thread.
		for (unsigned i = 0; i < 100 && obs_source_get_height(source) != 12; ++i)
			os_sleep_ms(10);
		ok = obs_source_get_width(source) == 1 && obs_source_get_height(source) == 12 && ok;
		ok = check_pixels(source, 1, 12, green) && ok;
		obs_source_release(source);
	}
	source = obs_source_create_private(STARTER_MODULE_ID ".solid-source", "Default solid", NULL);
	ok = source && obs_source_get_width(source) == 640 && obs_source_get_height(source) == 360 && ok;
	obs_source_release(source);
	obs_data_release(settings);
	fprintf(stderr, "Starter solid source: %s (real libobs OpenGL draw, red/green RGBA readback after update, dimensions/clamp/defaults)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
#endif

#ifdef STARTER_VIDEO_DIM
static const char *fixture_name(void *unused)
{
	(void)unused;
	return "Fixture red source";
}
static void *fixture_create(obs_data_t *settings, obs_source_t *source)
{
	(void)settings;
	return source;
}
static void fixture_destroy(void *data)
{
	(void)data;
}
static uint32_t fixture_size(void *data)
{
	(void)data;
	return 16;
}
static void fixture_render(void *data, gs_effect_t *unused)
{
	(void)data;
	(void)unused;
	gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_SOLID);
	struct vec4 color;
	vec4_set(&color, 1.0f, 0.0f, 0.0f, 1.0f);
	gs_effect_set_vec4(gs_effect_get_param_by_name(effect, "color"), &color);
	while (gs_effect_loop(effect, "Solid"))
		gs_draw_sprite(NULL, 0, 16, 16);
}
static void updated(void *param, calldata_t *calldata)
{
	(void)calldata;
	os_event_signal(param);
}
static bool update_dim(obs_source_t *filter, obs_data_t *settings, double value)
{
	os_event_t *event = NULL;
	if (os_event_init(&event, OS_EVENT_TYPE_AUTO) != 0)
		return false;
	signal_handler_t *signals = obs_source_get_signal_handler(filter);
	signal_handler_connect(signals, "update", updated, event);
	obs_data_set_double(settings, "multiplier", value);
	obs_source_update(filter, settings);
	bool ok = os_event_timedwait(event, 2000) == 0;
	signal_handler_disconnect(signals, "update", updated, event);
	os_event_destroy(event);
	return ok;
}
static bool test_video_dim(bool missing_effect)
{
	const struct obs_source_info info = {
		.id = "starter-test-red-input", .type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB,
		.get_name = fixture_name, .create = fixture_create, .destroy = fixture_destroy,
		.get_width = fixture_size, .get_height = fixture_size, .video_render = fixture_render,
	};
	obs_register_source(&info);
	obs_source_t *source = obs_source_create_private(info.id, "Test dim input", NULL);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".video-dim", "Test dim", NULL);
	obs_data_t *settings = obs_data_create();
	const uint8_t red[4] = {255, 0, 0, 255}, black[4] = {0, 0, 0, 255};
	const uint8_t half_red[4] = {188, 0, 0, 255};
	bool ok = source && filter && obs_source_get_type(filter) == OBS_SOURCE_TYPE_FILTER;
	if (ok) {
		ok = check_pixels(source, 16, 16, red);
		obs_source_filter_add(source, filter);
		ok = check_pixels(source, 16, 16, red) && ok;
		ok = update_dim(filter, settings, 0.5) && ok;
		// Linear 0.5 encoded as sRGB is 187.5/255; allow one code value for GPU rounding.
		ok = check_pixels_with_tolerance(source, 16, 16, missing_effect ? red : half_red, 1) && ok;
		ok = update_dim(filter, settings, 0.0) && ok;
		ok = check_pixels(source, 16, 16, missing_effect ? red : black) && ok;
		obs_source_set_enabled(filter, false);
		ok = check_pixels(source, 16, 16, red) && ok;
		obs_source_set_enabled(filter, true);
		ok = update_dim(filter, settings, 2.0) && ok;
		ok = check_pixels(source, 16, 16, red) && ok;
		obs_source_filter_remove(source, filter);
		ok = check_pixels(source, 16, 16, red) && ok;
	}
	obs_data_release(settings);
	obs_source_release(filter);
	obs_source_release(source);
	fprintf(stderr, "Starter video dim: %s (%s)\n", ok ? "PASS" : "FAIL",
		missing_effect ? "missing effect passthrough" : "real attached filter, settings, linear midpoint/black/red pixels, bypass and detach");
	return ok;
}
#endif

int test_starter_features(bool missing_effect)
{
#ifdef STARTER_TEST_LIBOBS_DATA
	// Ensure the exact selected SDK supplies the effects, not the system OBS.
	char *asset = obs_find_data_file("default.effect");
	char *actual = asset ? realpath(asset, NULL) : NULL;
	char *expected = realpath(STARTER_TEST_LIBOBS_DATA, NULL);
	bool matched = actual && expected && strcmp(actual, expected) == 0;
	if (!matched)
		fprintf(stderr, "Wrong SDK graphics asset: %s (expected %s)\n",
			actual ? actual : "(missing)", STARTER_TEST_LIBOBS_DATA);
	free(actual);
	free(expected);
	bfree(asset);
	if (!matched)
		return 6;
#endif
	struct obs_video_info video = {
		.graphics_module = "libobs-opengl.so",
		.fps_num = 30, .fps_den = 1, .base_width = 64, .base_height = 64,
		.output_width = 64, .output_height = 64, .output_format = VIDEO_FORMAT_RGBA,
		.colorspace = VIDEO_CS_709, .range = VIDEO_RANGE_FULL, .scale_type = OBS_SCALE_DISABLE,
	};
	if (obs_reset_video(&video) != OBS_VIDEO_SUCCESS)
		return 6;
	bool ok = true;
#ifdef STARTER_AUDIO_GAIN
	ok = test_audio_gain() && ok;
#endif
#ifdef STARTER_SOLID_SOURCE
	ok = test_solid_source() && ok;
#endif
#ifdef STARTER_VIDEO_DIM
	ok = test_video_dim(missing_effect) && ok;
#else
	(void)missing_effect;
#endif
	return ok ? 0 : 6;
}
