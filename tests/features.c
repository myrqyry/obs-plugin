#include <obs.h>
#include <graphics/vec4.h>
#include <util/platform.h>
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

#ifdef STARTER_SOLID_SOURCE
static bool check_pixels(obs_source_t *source, uint32_t width, uint32_t height, const uint8_t expected[4])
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
					ok = memcmp(bytes + y * stride + x * 4, expected, 4) == 0;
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

int test_starter_features(void)
{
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
	return ok ? 0 : 6;
}
