#include <obs.h>
#include <graphics/vec4.h>
#include <util/platform.h>
#include <util/bmem.h>
#include <stdlib.h>
#include <util/threading.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>

#if defined(STARTER_AUDIO_GAIN) || defined(STARTER_AUDIO_ANALYSIS)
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
					fprintf(stderr, "Channel %u sample %u: %.6f expected %.6f\n", c, i, samples[i],
						expected);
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
		.frames = 8,
		.speakers = SPEAKERS_STEREO,
		.format = AUDIO_FORMAT_FLOAT_PLANAR,
		.samples_per_sec = 48000,
		.timestamp = timestamp,
	};
	result->ok = true;
	result->calls = 0;
	result->expected = gain;
	obs_source_output_audio(source, &audio);
	if (result->calls != 1 || !result->ok)
		fprintf(stderr, "Audio gain %.6f: calls=%u values=%s\n", gain, result->calls,
			result->ok ? "ok" : "wrong");
	return result->calls == 1 && result->ok;
}

#endif
#ifdef STARTER_AUDIO_GAIN
static bool test_audio_gain(void)
{
	struct obs_audio_info audio = {.samples_per_sec = 48000, .speakers = SPEAKERS_STEREO};
	if (!obs_reset_audio(&audio))
		return false;
	struct obs_source_info info = {
		.id = "starter-test-audio-input",
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_AUDIO,
		.get_name = test_audio_name,
		.create = test_audio_create,
		.destroy = test_audio_destroy,
	};
	obs_register_source(&info);
	obs_source_t *input = obs_source_create_private(info.id, "Test audio", NULL);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".audio-gain", "Test gain", NULL);
	obs_data_t *settings = obs_data_create();
	bool ok = input && filter && obs_source_get_type(filter) == OBS_SOURCE_TYPE_FILTER &&
		  (obs_source_get_output_flags(filter) & OBS_SOURCE_AUDIO);
	if (!ok)
		fprintf(stderr, "Gain registration: input=%p filter=%p type=%d flags=%u\n", (void *)input,
			(void *)filter, filter ? (int)obs_source_get_type(filter) : -1,
			filter ? obs_source_get_output_flags(filter) : 0);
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

#ifdef STARTER_AUDIO_ANALYSIS
struct analysis_reading {
	bool available;
	long long sequence, frames, channels, age_ms, invalid_samples, superseded, rejected;
	double rms, peak;
};
static bool read_analysis(obs_source_t *filter, struct analysis_reading *result)
{
	calldata_t args = {0};
	bool called = proc_handler_call(obs_source_get_proc_handler(filter), "starter_audio_analysis_v1", &args);
	bool ok = called && calldata_get_bool(&args, "available", &result->available) &&
		  calldata_get_int(&args, "sequence", &result->sequence) &&
		  calldata_get_int(&args, "frames", &result->frames) &&
		  calldata_get_int(&args, "channels", &result->channels) &&
		  calldata_get_int(&args, "age_ms", &result->age_ms) &&
		  calldata_get_int(&args, "invalid_samples", &result->invalid_samples) &&
		  calldata_get_int(&args, "superseded", &result->superseded) &&
		  calldata_get_int(&args, "rejected", &result->rejected) &&
		  calldata_get_float(&args, "rms", &result->rms) && calldata_get_float(&args, "peak", &result->peak);
	calldata_free(&args);
	return ok;
}
static bool wait_analysis(obs_source_t *filter, long long after, struct analysis_reading *result)
{
	for (unsigned i = 0; i < 100; ++i) {
		if (read_analysis(filter, result) && result->available && result->sequence > after)
			return true;
		os_sleep_ms(5);
	}
	return false;
}
static bool test_audio_analysis(void)
{
	struct obs_audio_info audio = {.samples_per_sec = 48000, .speakers = SPEAKERS_STEREO};
	struct obs_audio_info existing;
	if (!obs_get_audio_info(&existing) && !obs_reset_audio(&audio))
		return false;
	struct obs_source_info info = {
		.id = "starter-test-analysis-input",
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_AUDIO,
		.get_name = test_audio_name,
		.create = test_audio_create,
		.destroy = test_audio_destroy,
	};
	obs_register_source(&info);
	obs_source_t *input = obs_source_create_private(info.id, "Test analysis input", NULL);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".audio-analysis", "Test analysis", NULL);
	struct analysis_reading reading = {0};
	bool ok = input && filter && obs_source_get_type(filter) == OBS_SOURCE_TYPE_FILTER;
	if (ok) {
		struct captured_audio result = {0};
		uint64_t ts = os_gettime_ns();
		ok = read_analysis(filter, &reading) && !reading.available;
		obs_source_filter_add(input, filter);
		obs_source_add_audio_capture_callback(input, capture, &result);
		ok = send_audio(input, &result, 1.0f, ts) && ok;
		ok = wait_analysis(filter, 0, &reading) && ok;
		ok = reading.frames == 8 && reading.channels == 2 && reading.invalid_samples == 0 &&
		     fabs(reading.peak - 0.25) < 1e-7 &&
		     fabs(reading.rms - sqrt((0.125 * 0.125 + 0.25 * 0.25) / 2)) < 1e-7 && ok;
		obs_properties_t *props = obs_source_properties(filter);
		obs_property_t *summary = props ? obs_properties_get(props, "analysis_summary") : NULL;
		obs_property_t *refresh = props ? obs_properties_get(props, "analysis_refresh") : NULL;
		ok = summary && refresh && strstr(obs_property_description(summary), "0.250000") && ok;
		long long sequence = reading.sequence;
		obs_source_set_enabled(filter, false);
		ok = summary && refresh && obs_property_button_clicked(refresh, filter) &&
		     strstr(obs_property_description(summary), "disabled") && ok;
		obs_properties_destroy(props);
		ok = read_analysis(filter, &reading) && !reading.available && ok;
		ok = send_audio(input, &result, 1.0f, ts + 166667) && ok;
		obs_source_set_enabled(filter, true);
		ok = read_analysis(filter, &reading) && !reading.available && ok;
		ok = send_audio(input, &result, 1.0f, ts + 333333) && ok;
		ok = wait_analysis(filter, sequence, &reading) && ok;
		sequence = reading.sequence;
		obs_source_filter_remove(input, filter);
		ok = read_analysis(filter, &reading) && !reading.available && ok;
		ok = send_audio(input, &result, 1.0f, ts + 500000) && ok;
		obs_source_filter_add(input, filter);
		ok = read_analysis(filter, &reading) && !reading.available && ok;
		ok = send_audio(input, &result, 1.0f, ts + 666667) && ok;
		ok = wait_analysis(filter, sequence, &reading) && ok;
		sequence = reading.sequence;
		// Burst arrival can supersede pending analysis but must never drop
		// or modify the audio delivered to the capture callback.
		for (unsigned i = 0; i < 128; ++i)
			ok = send_audio(input, &result, 1.0f, ts + (5 + i) * 166667ULL) && ok;
		ok = wait_analysis(filter, sequence + 127, &reading) && ok;
		ok = reading.sequence == sequence + 128 && fabs(reading.peak - 0.25) < 1e-7 && ok;
		// Observe real elapsed capture age, not a worker timestamp.
		os_sleep_ms(550);
		ok = read_analysis(filter, &reading) && !reading.available && reading.age_ms >= 500 && ok;
		obs_source_remove_audio_capture_callback(input, capture, &result);
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	fprintf(stderr,
		"Starter audio analysis: %s (real filter, unchanged stereo, RMS/peak, enable, detach, freshness)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
#endif

#ifdef STARTER_ASYNC_VIDEO_FILTER
static const char *filter_input_name(void *unused)
{
	(void)unused;
	return "Async filter test input";
}
static void *filter_input_create(obs_data_t *settings, obs_source_t *source)
{
	(void)settings;
	return source;
}
static void filter_input_destroy(void *unused)
{
	(void)unused;
}
static void output_filter_frame_format(obs_source_t *source, uint64_t timestamp, uint8_t red, uint8_t green,
				       uint8_t blue, uint8_t alpha, enum video_format format)
{
	const bool bgra = format != VIDEO_FORMAT_RGBA;
	uint8_t pixels[16 * 16 * 4];
	for (unsigned i = 0; i < sizeof(pixels); i += 4) {
		pixels[i] = bgra ? blue : red;
		pixels[i + 1] = green;
		pixels[i + 2] = bgra ? red : blue;
		pixels[i + 3] = alpha;
	}
	struct obs_source_frame frame = {0};
	frame.data[0] = pixels;
	frame.linesize[0] = 16 * 4;
	frame.width = frame.height = 16;
	frame.timestamp = timestamp;
	frame.format = format;
	frame.full_range = true;
	obs_source_output_video(source, &frame);
}
static void output_filter_frame(obs_source_t *source, uint64_t timestamp, uint8_t red, uint8_t green, uint8_t blue,
				uint8_t alpha, bool bgra)
{
	output_filter_frame_format(source, timestamp, red, green, blue, alpha,
				   bgra ? VIDEO_FORMAT_BGRA : VIDEO_FORMAT_RGBA);
}
static bool wait_filter_strength(obs_source_t *filter, long long target)
{
	for (unsigned i = 0; i < 200; ++i) {
		calldata_t args = {0};
		long long value = -1;
		bool ok = proc_handler_call(obs_source_get_proc_handler(filter), "starter_async_video_filter_v1",
					    &args) &&
			  calldata_get_int(&args, "strength", &value) && value == target;
		calldata_free(&args);
		if (ok)
			return true;
		os_sleep_ms(5);
	}
	return false;
}
static bool filter_counters(obs_source_t *filter, long long *queued, long long *processed, long long *fallback)
{
	calldata_t args = {0};
	bool ok = proc_handler_call(obs_source_get_proc_handler(filter), "starter_async_video_filter_v1", &args) &&
		  calldata_get_int(&args, "queued", queued) && calldata_get_int(&args, "processed", processed) &&
		  calldata_get_int(&args, "fallback", fallback);
	calldata_free(&args);
	return ok;
}
static bool wait_filter_queue(obs_source_t *filter, long long target)
{
	for (unsigned i = 0; i < 200; ++i) {
		long long q = 0, p = 0, f = 0;
		if (filter_counters(filter, &q, &p, &f) && q >= target)
			return true;
		os_sleep_ms(5);
	}
	return false;
}
static bool receive_filter_frame(obs_source_t *source, uint64_t timestamp, enum video_format format, uint8_t r,
				 uint8_t g, uint8_t b, uint8_t a)
{
	for (unsigned i = 0; i < 200; ++i) {
		struct obs_source_frame *frame = obs_source_get_frame(source);
		if (frame) {
			bool ok = frame->timestamp == timestamp && frame->format == format && frame->width == 16 &&
				  frame->height == 16 && frame->linesize[0] >= 64;
			const uint8_t expected[4] = {format != VIDEO_FORMAT_RGBA ? b : r, g,
						     format != VIDEO_FORMAT_RGBA ? r : b, a};
			for (unsigned y = 0; ok && y < 16; ++y)
				for (unsigned x = 0; ok && x < 16; ++x)
					ok = memcmp(frame->data[0] + y * frame->linesize[0] + x * 4, expected, 4) == 0;
			if (!ok)
				fprintf(stderr,
					"Filter output mismatch: timestamp %llu expected %llu format %d pixel %u %u %u %u\n",
					(unsigned long long)frame->timestamp, (unsigned long long)timestamp,
					frame->format, frame->data[0][0], frame->data[0][1], frame->data[0][2],
					frame->data[0][3]);
			obs_source_release_frame(source, frame);
			return ok;
		}
		os_sleep_ms(5);
	}
	fprintf(stderr, "No filter output for timestamp %llu\n", (unsigned long long)timestamp);
	return false;
}
// Independent fixture dimensions and layout, not the production helper.
struct yuv_case {
	enum video_format format;
	const char *name;
	unsigned planes, row[3], rows[3];
};
static const struct yuv_case yuv_cases[] = {
	{VIDEO_FORMAT_I420, "I420", 3, {16, 8, 8}, {16, 8, 8}},
	{VIDEO_FORMAT_NV12, "NV12", 2, {16, 16, 0}, {16, 8, 0}},
	{VIDEO_FORMAT_I422, "I422", 3, {16, 8, 8}, {16, 16, 16}},
	{VIDEO_FORMAT_I444, "I444", 3, {16, 16, 16}, {16, 16, 16}},
	{VIDEO_FORMAT_YUY2, "YUY2", 1, {32, 0, 0}, {16, 0, 0}},
	{VIDEO_FORMAT_YVYU, "YVYU", 1, {32, 0, 0}, {16, 0, 0}},
	{VIDEO_FORMAT_UYVY, "UYVY", 1, {32, 0, 0}, {16, 0, 0}},
};
static bool yuv_chroma(const struct yuv_case *c, unsigned plane, unsigned x)
{
	return c->planes > 1 ? plane > 0 : (x % 2 == (c->format == VIDEO_FORMAT_UYVY ? 0 : 1));
}
static uint8_t yuv_value(const struct yuv_case *c, unsigned p, unsigned x, unsigned y, unsigned variant, bool uniform)
{
	if (uniform)
		return yuv_chroma(c, p, x) ? (x % 2 ? 200 : 48) : 126;
	return (uint8_t)(16 + (p * 41 + x * 7 + y * 3 + variant * 53) % 224);
}
static bool output_yuv_frame(obs_source_t *input, const struct yuv_case *c, uint64_t ts, bool full, unsigned variant,
			     bool uniform)
{
	uint8_t storage[3][40 * 16];
	struct obs_source_frame frame = {0};
	frame.width = frame.height = 16;
	frame.timestamp = ts;
	frame.format = c->format;
	frame.full_range = full;
	if (!video_format_get_parameters_for_format(VIDEO_CS_709, full ? VIDEO_RANGE_FULL : VIDEO_RANGE_PARTIAL,
						    c->format, frame.color_matrix, frame.color_range_min,
						    frame.color_range_max))
		return false;
	memset(storage, 99, sizeof(storage));
	for (unsigned p = 0; p < c->planes; ++p) {
		frame.data[p] = storage[p];
		frame.linesize[p] = 40 - p;
		for (unsigned y = 0; y < c->rows[p]; ++y)
			for (unsigned x = 0; x < c->row[p]; ++x)
				storage[p][y * frame.linesize[p] + x] = yuv_value(c, p, x, y, variant, uniform);
	}
	obs_source_output_video(input, &frame);
	return true;
}
static bool receive_yuv_frame(obs_source_t *input, const struct yuv_case *c, uint64_t ts, bool full, unsigned variant,
			      unsigned strength)
{
	for (unsigned i = 0; i < 200; ++i) {
		struct obs_source_frame *f = obs_source_get_frame(input);
		if (!f) {
			os_sleep_ms(5);
			continue;
		}
		float matrix[16], lo[3], hi[3];
		bool ok = video_format_get_parameters_for_format(
			VIDEO_CS_709, full ? VIDEO_RANGE_FULL : VIDEO_RANGE_PARTIAL, c->format, matrix, lo, hi);
		ok = ok && f->timestamp == ts && f->format == c->format && f->width == 16 && f->height == 16 &&
		     f->full_range == full && f->trc == VIDEO_TRC_DEFAULT &&
		     !memcmp(f->color_matrix, matrix, sizeof(matrix)) &&
		     (full ||
		      (!memcmp(f->color_range_min, lo, sizeof(lo)) && !memcmp(f->color_range_max, hi, sizeof(hi))));
		for (unsigned p = 0; ok && p < c->planes; ++p) {
			ok = f->data[p] && f->linesize[p] >= c->row[p];
			for (unsigned y = 0; ok && y < c->rows[p]; ++y)
				for (unsigned x = 0; ok && x < c->row[p]; ++x) {
					unsigned v = yuv_value(c, p, x, y, variant, false);
					if (yuv_chroma(c, p, x))
						v = (v * (100 - strength) + 128 * strength + 50) / 100;
					ok = f->data[p][y * f->linesize[p] + x] == v;
				}
		}
		if (!ok)
			fprintf(stderr, "YUV native mismatch %s full=%d ts=%llu expected=%llu first=%u\n", c->name,
				full, (unsigned long long)f->timestamp, (unsigned long long)ts, f->data[0][0]);
		obs_source_release_frame(input, f);
		return ok;
	}
	fprintf(stderr, "YUV frame missing %s\n", c->name);
	return false;
}
static bool test_native_yuv(void)
{
	bool ok = true;
	for (unsigned i = 0; i < sizeof(yuv_cases) / sizeof(yuv_cases[0]); ++i) {
		const struct yuv_case *c = &yuv_cases[i];
		for (unsigned full = 0; full < 2; ++full) {
			obs_source_t *input =
				obs_source_create_private("starter-test-async-filter-input", "YUV fixture", NULL);
			obs_data_t *settings = obs_data_create();
			obs_data_set_int(settings, "strength", 50);
			obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".async-video-filter",
									 "YUV filter", settings);
			bool pass = input && filter;
			if (pass) {
				obs_source_set_async_unbuffered(input, true);
				obs_source_filter_add(input, filter);
				uint64_t ts = os_gettime_ns();
				pass = output_yuv_frame(input, c, ts, full, 0, false) && wait_filter_queue(filter, 1);
				os_sleep_ms(30);
				pass = output_yuv_frame(input, c, ts + 33333333, full, 1, false) &&
				       receive_yuv_frame(input, c, ts, full, 0, 50) && pass;
				os_sleep_ms(30);
				pass = output_yuv_frame(input, c, ts + 66666666, full, 2, false) &&
				       receive_yuv_frame(input, c, ts + 33333333, full, 1, 50) && pass;
				// Change range without changing format: retire pending pixels.
				pass = output_yuv_frame(input, c, ts + 100000000, !full, 3, false) &&
				       wait_filter_queue(filter, 4) && pass;
				os_sleep_ms(30);
				pass = output_yuv_frame(input, c, ts + 133333333, !full, 4, false) &&
				       receive_yuv_frame(input, c, ts + 100000000, !full, 3, 50) && pass;
				obs_source_set_enabled(filter, false);
				pass = output_yuv_frame(input, c, ts + 166666666, !full, 5, false) &&
				       receive_yuv_frame(input, c, ts + 166666666, !full, 5, 0) && pass;
				obs_source_filter_remove(input, filter);
			}
			obs_source_release(filter);
			obs_source_release(input);
			obs_data_release(settings);
			fprintf(stderr, "Native YUV %s %s: %s\n", c->name, full ? "full" : "limited",
				pass ? "PASS" : "FAIL");
			ok = pass && ok;
		}
	}
	return ok;
}
static bool test_async_video_filter(void)
{
	struct obs_source_info info = {
		.id = "starter-test-async-filter-input",
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_ASYNC_VIDEO,
		.get_name = filter_input_name,
		.create = filter_input_create,
		.destroy = filter_input_destroy,
	};
	obs_register_source(&info);
	obs_source_t *input = obs_source_create_private(info.id, "Async filter input", NULL);
	obs_data_t *settings = obs_data_create();
	obs_data_set_int(settings, "strength", 100);
	obs_source_t *filter =
		obs_source_create_private(STARTER_MODULE_ID ".async-video-filter", "Async filter", settings);
	bool ok = input && filter && obs_source_get_type(filter) == OBS_SOURCE_TYPE_FILTER;
	if (ok) {
		obs_source_set_async_unbuffered(input, true);
		obs_source_filter_add(input, filter);
		uint64_t ts = os_gettime_ns();
		output_filter_frame(input, ts, 100, 50, 20, 128, false);
		ok = wait_filter_queue(filter, 1) && ok;
		os_sleep_ms(30);
		output_filter_frame(input, ts + 33333333, 20, 40, 60, 255, false);
		ok = receive_filter_frame(input, ts, VIDEO_FORMAT_RGBA, 62, 62, 62, 128) && ok;
		ok = wait_filter_queue(filter, 2) && ok;
		os_sleep_ms(30);
		output_filter_frame(input, ts + 66666666, 255, 0, 0, 255, false);
		ok = receive_filter_frame(input, ts + 33333333, VIDEO_FORMAT_RGBA, 36, 36, 36, 255) && ok;
		// Disable and re-enable: no previous-generation result survives.
		obs_source_set_enabled(filter, false);
		output_filter_frame(input, ts + 100000000, 20, 40, 60, 255, false);
		ok = receive_filter_frame(input, ts + 100000000, VIDEO_FORMAT_RGBA, 20, 40, 60, 255) && ok;
		obs_source_set_enabled(filter, true);
		output_filter_frame(input, ts + 133333333, 0, 100, 200, 128, true);
		ok = wait_filter_queue(filter, 4) && ok;
		os_sleep_ms(30);
		output_filter_frame(input, ts + 166666666, 255, 0, 0, 255, true);
		ok = receive_filter_frame(input, ts + 133333333, VIDEO_FORMAT_BGRA, 81, 81, 81, 128) && ok;
		obs_source_filter_remove(input, filter);
		output_filter_frame(input, ts + 200000000, 2, 4, 6, 255, true);
		ok = receive_filter_frame(input, ts + 200000000, VIDEO_FORMAT_BGRA, 2, 4, 6, 255) && ok;
		obs_source_filter_add(input, filter);
		output_filter_frame(input, ts + 233333333, 100, 50, 20, 255, true);
		ok = wait_filter_queue(filter, 6) && ok;
		os_sleep_ms(30);
		output_filter_frame(input, ts + 266666666, 0, 0, 0, 255, true);
		ok = receive_filter_frame(input, ts + 233333333, VIDEO_FORMAT_BGRA, 62, 62, 62, 255) && ok;
		long long q = 0, p = 0, f = 0;
		ok = filter_counters(filter, &q, &p, &f) && p >= 4 && ok;
		// Format change bypasses immediately and invalidates pending work.
		output_filter_frame_format(input, ts + 300000000, 7, 13, 19, 255, VIDEO_FORMAT_BGRX);
		ok = receive_filter_frame(input, ts + 300000000, VIDEO_FORMAT_BGRX, 7, 13, 19, 255) && ok;
		obs_data_set_int(settings, "strength", 0);
		obs_source_update(filter, settings);
		ok = wait_filter_strength(filter, 0) && ok;
		output_filter_frame(input, ts + 333333333, 3, 9, 27, 128, false);
		ok = receive_filter_frame(input, ts + 333333333, VIDEO_FORMAT_RGBA, 3, 9, 27, 128) && ok;
		obs_data_set_int(settings, "strength", 100);
		obs_source_update(filter, settings);
		ok = wait_filter_strength(filter, 100) && ok;
		output_filter_frame(input, ts + 366666666, 100, 50, 20, 255, false);
		ok = wait_filter_queue(filter, 8) && ok;
		os_sleep_ms(30);
		// Same-format host cache clear + timestamp discontinuity must not
		// deliver a stale result or require a retained host pointer.
		obs_source_output_video(input, NULL);
		output_filter_frame(input, ts + 2000000000ULL, 20, 40, 60, 255, false);
		ok = wait_filter_queue(filter, 9) && ok;
		os_sleep_ms(30);
		output_filter_frame(input, ts + 2033333333ULL, 0, 0, 0, 255, false);
		ok = receive_filter_frame(input, ts + 2000000000ULL, VIDEO_FORMAT_RGBA, 36, 36, 36, 255) && ok;
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	obs_data_release(settings);
	fprintf(stderr,
		"Starter async video filter: %s (real OBS frames, exact timestamp, alpha, enable, detach, shutdown)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
#endif

#ifdef STARTER_ASYNC_VIDEO
static bool async_frame(obs_source_t *source, uint32_t width, uint32_t height, uint32_t rgb, uint64_t *timestamp,
			uint32_t *stripe, struct obs_source_frame **lease)
{
	for (unsigned i = 0; i < 150; ++i) {
		struct obs_source_frame *frame = obs_source_get_frame(source);
		if (frame) {
			bool matched = frame->width == width && frame->height == height &&
				       frame->format == VIDEO_FORMAT_RGBA && frame->linesize[0] >= width * 4 &&
				       frame->data[0] && frame->timestamp > *timestamp;
			if (matched) {
				const uint8_t *first = frame->data[0];
				const uint8_t *last = first + (height - 1) * frame->linesize[0];
				for (unsigned c = 0; c < 3; ++c) {
					uint8_t expected = (uint8_t)(rgb >> (8 * c));
					matched = matched && first[c] == expected &&
						  last[c] == (uint8_t)(255 - expected);
				}
				matched = matched && first[3] == 255 && last[3] == 255;
				const uint8_t *middle = first + (height / 2) * frame->linesize[0];
				uint32_t inverted = 0, start = width;
				for (uint32_t x = 0; x < width; ++x) {
					const uint8_t *pixel = middle + x * 4;
					bool base = memcmp(pixel, first, 4) == 0;
					bool inverse = memcmp(pixel, last, 4) == 0;
					matched = matched && (base || inverse);
					if (inverse)
						++inverted;
					if (inverse && memcmp(middle + ((x + width - 1) % width) * 4, first, 4) == 0)
						start = x;
				}
				matched = matched && inverted == width / 8 && start < width;
				if (matched && stripe)
					*stripe = start;
			}
			if (matched)
				*timestamp = frame->timestamp;
			if (matched && lease) {
				*lease = frame;
				return true;
			}
			obs_source_release_frame(source, frame);
			if (matched)
				return true;
		}
		os_sleep_ms(10);
	}
	fprintf(stderr, "Timed out receiving async frame %ux%u color %06x\n", width, height, rgb);
	return false;
}
static bool async_status(obs_source_t *source, bool expected_running)
{
	for (unsigned i = 0; i < 100; ++i) {
		calldata_t args = {0};
		bool running = !expected_running, idle = false;
		bool called =
			proc_handler_call(obs_source_get_proc_handler(source), "starter_async_video_status_v1", &args);
		bool ok = called && calldata_get_bool(&args, "running", &running) &&
			  calldata_get_bool(&args, "idle", &idle) && running == expected_running &&
			  (expected_running || idle);
		calldata_free(&args);
		if (ok)
			return true;
		os_sleep_ms(10);
	}
	return false;
}
static bool test_async_video(void)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_int(settings, "width", 64);
	obs_data_set_int(settings, "height", 32);
	obs_data_set_int(settings, "fps", 30);
	obs_data_set_int(settings, "color", 0x00204080);
	obs_source_t *source = obs_source_create_private(STARTER_MODULE_ID ".async-video", "Async test", settings);
	bool ok = source && (obs_source_get_output_flags(source) & OBS_SOURCE_ASYNC_VIDEO) == OBS_SOURCE_ASYNC_VIDEO;
	if (ok) {
		uint64_t timestamp = 0;
		uint32_t first_stripe = 0, second_stripe = 0;
		struct obs_source_frame *held = NULL;
		ok = async_status(source, false);
		obs_source_inc_showing(source);
		ok = async_frame(source, 64, 32, 0x204080, &timestamp, &first_stripe, NULL) && ok;
		ok = async_frame(source, 64, 32, 0x204080, &timestamp, &second_stripe, &held) && ok;
		ok = first_stripe != second_stripe && async_status(source, true) && ok;
		const uint64_t held_timestamp = timestamp;
		obs_data_set_int(settings, "width", 80);
		obs_data_set_int(settings, "height", 48);
		obs_data_set_int(settings, "color", 0x0000ff00);
		obs_source_update(source, settings);
		ok = async_frame(source, 80, 48, 0x00ff00, &timestamp, NULL, NULL) && ok;
		const uint8_t old_pixel[4] = {0x80, 0x40, 0x20, 255};
		ok = held && held->width == 64 && held->height == 32 && held->timestamp == held_timestamp &&
		     memcmp(held->data[0], old_pixel, 4) == 0 && ok;
		obs_source_release_frame(source, held);
		obs_source_dec_showing(source);
		ok = async_status(source, false) && ok;
		os_sleep_ms(100);
		struct obs_source_frame *hidden = obs_source_get_frame(source);
		ok = !hidden && ok;
		obs_source_release_frame(source, hidden);
		obs_source_inc_showing(source);
		ok = async_frame(source, 80, 48, 0x00ff00, &timestamp, NULL, NULL) && ok;
		obs_source_set_enabled(source, false);
		ok = async_status(source, false) && ok;
		obs_source_set_enabled(source, true);
		ok = async_frame(source, 80, 48, 0x00ff00, &timestamp, NULL, NULL) && ok;
		obs_data_set_int(settings, "width", -1);
		obs_data_set_int(settings, "height", 20);
		obs_source_update(source, settings);
		ok = async_frame(source, 16, 20, 0x00ff00, &timestamp, NULL, NULL) && ok;
		obs_data_set_int(settings, "width", 1080);
		obs_data_set_int(settings, "height", 1920);
		obs_source_update(source, settings);
		ok = async_frame(source, 1080, 1920, 0x00ff00, &timestamp, NULL, NULL) && ok;
		// Oversized square is clamped to the original area budget.
		obs_data_set_int(settings, "width", 1920);
		obs_source_update(source, settings);
		ok = async_frame(source, 1920, 1080, 0x00ff00, &timestamp, NULL, NULL) && ok;

		// Release while active: destruction must stop and join the worker.
		// Balance showing refs immediately before releasing the source.
		obs_source_dec_showing(source);
	}
	obs_source_release(source);
	obs_data_release(settings);
	fprintf(stderr,
		"Starter async video: %s (real OBS frames, pixels, timestamps, retained frame through resize, visibility, enable, shutdown)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
#endif

#if defined(STARTER_ASYNC_VIDEO) && defined(STARTER_ASYNC_VIDEO_FILTER)
static bool test_async_pipeline(void)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_int(settings, "width", 64);
	obs_data_set_int(settings, "height", 32);
	obs_data_set_int(settings, "fps", 30);
	obs_data_set_int(settings, "color", 0x204080);
	obs_source_t *source = obs_source_create_private(STARTER_MODULE_ID ".async-video", "Pipeline source", settings);
	obs_source_t *filter =
		obs_source_create_private(STARTER_MODULE_ID ".async-video-filter", "Pipeline filter", NULL);
	bool ok = source && filter;
	if (ok) {
		uint64_t ts = 0;
		obs_source_filter_add(source, filter);
		obs_source_inc_showing(source);
		ok = async_frame(source, 64, 32, 0x505050, &ts, NULL, NULL);
		obs_source_set_enabled(filter, false);
		ok = async_frame(source, 64, 32, 0x204080, &ts, NULL, NULL) && ok;
		obs_source_filter_remove(source, filter);
		obs_source_dec_showing(source);
	}
	obs_source_release(filter);
	obs_source_release(source);
	obs_data_release(settings);
	fprintf(stderr, "Starter async pipeline: %s (actual worker source to worker filter)\n", ok ? "PASS" : "FAIL");
	return ok;
}
#endif

#if defined(STARTER_SOLID_SOURCE) || defined(STARTER_VIDEO_DIM) || defined(STARTER_GPU_CAPTURE) || \
	defined(STARTER_GPU_WORKER_FILTER)
#ifdef STARTER_GPU_CAPTURE
extern bool starter_test_readback_tensor(const uint8_t *, size_t, uint32_t, uint32_t, size_t, const uint8_t *);
#endif
static bool check_pixels_impl(obs_source_t *source, uint32_t width, uint32_t height, const uint8_t expected[4],
			      int tolerance, bool preprocess)
{
	bool ok = false;
#ifdef STARTER_GPU_CAPTURE
	uint8_t *owned = NULL;
	const size_t owned_stride = (size_t)width * 4 + 5;
	const size_t owned_size = owned_stride * height;
#else
	(void)preprocess;
#endif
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
				fprintf(stderr, "Unexpected pixel RGBA %u %u %u %u\n", bytes[0], bytes[1], bytes[2],
					bytes[3]);
#ifdef STARTER_GPU_CAPTURE
			if (ok && preprocess) {
				owned = malloc(owned_size);
				ok = owned != NULL;
				if (owned) {
					memset(owned, 0xcc, owned_size);
					for (uint32_t y = 0; y < height; ++y)
						memcpy(owned + y * owned_stride, bytes + y * stride, (size_t)width * 4);
				}
			}
#endif
			gs_stagesurface_unmap(stage);
		}
	}
	if (stage)
		gs_stagesurface_destroy(stage);
	if (target)
		gs_texrender_destroy(target);
	obs_leave_graphics();
#ifdef STARTER_GPU_CAPTURE
	// The test worker sees only an owned copy, after unmap and graphics release.
	if (preprocess)
		ok = ok && owned &&
		     starter_test_readback_tensor(owned, owned_size, width, height, owned_stride, expected);
	free(owned);
#endif
	return ok;
}

static bool check_pixels_with_tolerance(obs_source_t *source, uint32_t width, uint32_t height,
					const uint8_t expected[4], int tolerance)
{
	return check_pixels_impl(source, width, height, expected, tolerance, false);
}

static bool check_pixels(obs_source_t *source, uint32_t width, uint32_t height, const uint8_t expected[4])
{
	return check_pixels_with_tolerance(source, width, height, expected, 0);
}
#endif

#if defined(STARTER_GPU_CAPTURE) || defined(STARTER_GPU_WORKER_FILTER)
struct capture_fixture {
	_Atomic uint64_t state;
};
static uint64_t capture_pack(uint32_t w, uint32_t h, uint32_t color)
{
	return ((uint64_t)h << 48) | ((uint64_t)w << 32) | color;
}
static const char *capture_fixture_name(void *unused)
{
	(void)unused;
	return "GPU capture test input";
}
static void *capture_fixture_create(obs_data_t *settings, obs_source_t *source)
{
	(void)settings;
	(void)source;
	struct capture_fixture *f = bzalloc(sizeof(*f));
	atomic_init(&f->state, capture_pack(16, 16, 0xff143264));
	return f;
}
static void capture_fixture_destroy(void *data)
{
	bfree(data);
}
static uint32_t capture_width(void *data)
{
	return (atomic_load(&((struct capture_fixture *)data)->state) >> 32) & 65535;
}
static uint32_t capture_height(void *data)
{
	return atomic_load(&((struct capture_fixture *)data)->state) >> 48;
}
static void capture_fixture_update(void *data, obs_data_t *settings)
{
	struct capture_fixture *f = data;
	atomic_store(&f->state, capture_pack((uint32_t)obs_data_get_int(settings, "width"),
					     (uint32_t)obs_data_get_int(settings, "height"),
					     (uint32_t)obs_data_get_int(settings, "color")));
}
static void capture_fixture_render(void *data, gs_effect_t *unused)
{
	(void)unused;
	const struct capture_fixture *f = data;
	const uint64_t state = atomic_load(&f->state);
	gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_SOLID);
	struct vec4 color;
	bool linear = gs_get_linear_srgb();
	bool previous = gs_framebuffer_srgb_enabled();
	if (linear)
		vec4_from_rgba_srgb(&color, (uint32_t)state);
	else
		vec4_from_rgba(&color, (uint32_t)state);
	gs_enable_framebuffer_srgb(linear);
	gs_effect_set_vec4(gs_effect_get_param_by_name(effect, "color"), &color);
	while (gs_effect_loop(effect, "Solid"))
		gs_draw_sprite(NULL, 0, (uint32_t)(state >> 32) & 65535, (uint32_t)(state >> 48));
	gs_enable_framebuffer_srgb(previous);
}
struct gpu_update_request {
	obs_source_t *source;
	obs_data_t *settings;
};
static void gpu_apply_update(void *opaque)
{
	struct gpu_update_request *request = opaque;
	obs_source_update(request->source, request->settings);
}
static void gpu_update_on_video_lane(obs_source_t *source, obs_data_t *settings)
{
	// The fixture deliberately issues several consecutive updates. Serialize
	// settings application with the host deferred video update, rather
	// than merging into its settings object concurrently with that read.
	struct gpu_update_request request = {source, settings};
	obs_queue_task(OBS_TASK_GRAPHICS, gpu_apply_update, &request, true);
}
static enum gs_color_space capture_fixture_hdr(void *data, size_t count, const enum gs_color_space *preferred)
{
	(void)data;
	(void)count;
	(void)preferred;
	return GS_CS_709_EXTENDED;
}
static void register_capture_fixture(void)
{
	const struct obs_source_info info = {
		.id = "starter-test-gpu-input",
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB,
		.get_name = capture_fixture_name,
		.create = capture_fixture_create,
		.destroy = capture_fixture_destroy,
		.get_width = capture_width,
		.get_height = capture_height,
		.update = capture_fixture_update,
		.video_render = capture_fixture_render,
	};
	obs_register_source(&info);
	struct obs_source_info hdr = info;
	hdr.id = "starter-test-gpu-hdr";
	hdr.video_get_color_space = capture_fixture_hdr;
	obs_register_source(&hdr);
}
#endif
#ifdef STARTER_GPU_CAPTURE
struct gpu_reading {
	bool available;
	long long sequence, width, height, staged, mapped, failures, rate;
	double red, green, blue, alpha;
};
static bool gpu_read(obs_source_t *filter, struct gpu_reading *r)
{
	calldata_t args = {0};
	bool ok = proc_handler_call(obs_source_get_proc_handler(filter), "starter_gpu_capture_v1", &args) &&
		  calldata_get_bool(&args, "available", &r->available) &&
		  calldata_get_int(&args, "sequence", &r->sequence) && calldata_get_int(&args, "width", &r->width) &&
		  calldata_get_int(&args, "height", &r->height) && calldata_get_int(&args, "staged", &r->staged) &&
		  calldata_get_int(&args, "mapped", &r->mapped) && calldata_get_int(&args, "failures", &r->failures) &&
		  calldata_get_int(&args, "rate", &r->rate) && calldata_get_float(&args, "red", &r->red) &&
		  calldata_get_float(&args, "green", &r->green) && calldata_get_float(&args, "blue", &r->blue) &&
		  calldata_get_float(&args, "alpha", &r->alpha);
	calldata_free(&args);
	return ok;
}
static bool gpu_sample(obs_source_t *input, obs_source_t *filter, uint32_t w, uint32_t h, const uint8_t color[4],
		       long long after, struct gpu_reading *r)
{
	for (unsigned i = 0; i < 100; ++i) {
		if (!check_pixels_with_tolerance(input, w, h, color, 1))
			return false;
		if (gpu_read(filter, r) && r->available && r->sequence > after && r->width == w && r->height == h) {
			bool ok = fabs(r->red - color[0]) <= 1 && fabs(r->green - color[1]) <= 1 &&
				  fabs(r->blue - color[2]) <= 1 && fabs(r->alpha - color[3]) <= 1 &&
				  r->staged >= r->mapped && r->failures == 0;
			if (!ok)
				fprintf(stderr, "GPU meter wrong channels: %.2f %.2f %.2f %.2f\n", r->red, r->green,
					r->blue, r->alpha);
			return ok;
		}
		os_sleep_ms(20);
	}
	fprintf(stderr, "GPU meter never received fresh sample for %ux%u\n", w, h);
	return false;
}
static bool test_gpu_capture(void)
{
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "Capture input", NULL);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".gpu-capture", "Capture filter", NULL);
	struct gpu_reading r = {0};
	const uint8_t initial[4] = {100, 50, 20, 255}, resized[4] = {10, 80, 160, 255};
	bool ok = input && filter;
	if (ok) {
		ok = gpu_read(filter, &r) && !r.available && ok;
		obs_source_filter_add(input, filter);
		// First draw stages but cannot immediately publish mapped pixels.
		ok = check_pixels_impl(input, 16, 16, initial, 1, true) && ok;
		ok = gpu_read(filter, &r) && !r.available && r.staged == 1 && r.mapped == 0 && ok;
		ok = gpu_sample(input, filter, 16, 16, initial, 0, &r) && ok;
		const long long seq = r.sequence;
		obs_source_set_enabled(filter, false);
		ok = gpu_read(filter, &r) && !r.available && ok;
		ok = check_pixels_with_tolerance(input, 16, 16, initial, 1) && ok;
		obs_source_set_enabled(filter, true);
		ok = gpu_sample(input, filter, 16, 16, initial, seq, &r) && ok;
		obs_source_filter_remove(input, filter);
		ok = gpu_read(filter, &r) && !r.available && ok;
		obs_source_filter_add(input, filter);
		obs_data_t *settings = obs_data_create();
		obs_data_set_int(settings, "width", 24);
		obs_data_set_int(settings, "height", 12);
		obs_data_set_int(settings, "color", 0xffa0500a);
		gpu_update_on_video_lane(input, settings);
		for (unsigned i = 0; i < 100 && obs_source_get_width(input) != 24; ++i)
			os_sleep_ms(10);
		ok = gpu_sample(input, filter, 24, 12, resized, seq, &r) && ok;
		// Verify a zero capture rate does not change upstream presentation.
		obs_data_t *filter_settings = obs_data_create();
		obs_data_set_int(filter_settings, "rate", 0);
		gpu_update_on_video_lane(filter, filter_settings);
		for (unsigned i = 0; i < 100; ++i) {
			if (gpu_read(filter, &r) && r.rate == 0)
				break;
			os_sleep_ms(10);
		}
		ok = r.rate == 0 && !r.available && check_pixels_with_tolerance(input, 24, 12, resized, 1) && ok;
		const uint8_t transparent[4] = {128, 0, 0, 128};
		obs_data_set_int(settings, "width", 20);
		obs_data_set_int(settings, "height", 10);
		obs_data_set_int(settings, "color", 0x800000ff);
		gpu_update_on_video_lane(input, settings);
		for (unsigned i = 0; i < 100 && obs_source_get_width(input) != 20; ++i)
			os_sleep_ms(10);
		ok = check_pixels_with_tolerance(input, 20, 10, transparent, 1) && ok;
		obs_data_set_int(filter_settings, "rate", 10);
		gpu_update_on_video_lane(filter, filter_settings);
		for (unsigned i = 0; i < 100; ++i) {
			if (gpu_read(filter, &r) && r.rate == 10)
				break;
			os_sleep_ms(10);
		}
		ok = gpu_sample(input, filter, 20, 10, transparent, seq, &r) && ok;
		obs_data_set_int(settings, "width", 1080);
		obs_data_set_int(settings, "height", 1920);
		gpu_update_on_video_lane(input, settings);
		for (unsigned i = 0; i < 100 && obs_source_get_height(input) != 1920; ++i)
			os_sleep_ms(10);
		ok = gpu_sample(input, filter, 1080, 1920, transparent, r.sequence, &r) && ok;
		const long long before_oversize = r.staged;
		obs_data_set_int(settings, "width", 1921);
		obs_data_set_int(settings, "height", 1);
		obs_data_set_int(settings, "color", 0xff143264);
		gpu_update_on_video_lane(input, settings);
		for (unsigned i = 0; i < 100 && obs_source_get_width(input) != 1921; ++i)
			os_sleep_ms(10);
		ok = check_pixels_with_tolerance(input, 1921, 1, initial, 1) && ok;
		ok = gpu_read(filter, &r) && !r.available && r.staged == before_oversize && ok;
		obs_data_release(filter_settings);
		obs_data_release(settings);
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	fprintf(stderr,
		"Starter GPU capture: %s (real staged readback, unchanged rendered pixels, resize, disable, detach)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
struct gpu_output_probe {
	atomic_bool matched;
	uint8_t expected[3];
};
static void capture_gpu_output(void *opaque, struct video_data *frame)
{
	struct gpu_output_probe *probe = opaque;
	if (!frame->data[0] || frame->linesize[0] < 64 * 4)
		return;
	const uint8_t *pixel = frame->data[0];
	for (unsigned c = 0; c < 3; ++c)
		if (abs((int)pixel[2 - c] - probe->expected[c]) > 1)
			return;
	atomic_store_explicit(&probe->matched, true, memory_order_release);
}
static bool gpu_output_sample(obs_source_t *input, obs_source_t *filter, uint32_t w, uint32_t h,
			      const uint8_t first_pixel[3], const double expected[3])
{
	struct gpu_output_probe probe;
	atomic_init(&probe.matched, false);
	memcpy(probe.expected, first_pixel, 3);
	const struct video_scale_info conversion = {
		.format = VIDEO_FORMAT_BGRA,
		.width = 64,
		.height = 64,
		.range = VIDEO_RANGE_FULL,
		.colorspace = VIDEO_CS_709,
	};
	obs_set_output_source(0, input);
	obs_add_raw_video_callback(&conversion, capture_gpu_output, &probe);
	struct gpu_reading r = {0};
	bool ok = false;
	for (unsigned i = 0; i < 120; ++i) {
		if (gpu_read(filter, &r) && r.available && r.width == w && r.height == h &&
		    atomic_load_explicit(&probe.matched, memory_order_acquire)) {
			ok = fabs(r.red - expected[0]) <= 1 && fabs(r.green - expected[1]) <= 1 &&
			     fabs(r.blue - expected[2]) <= 1 && fabs(r.alpha - 255) <= 1;
			break;
		}
		os_sleep_ms(20);
	}
	obs_remove_raw_video_callback(capture_gpu_output, &probe);
	obs_set_output_source(0, NULL);
	if (!ok)
		fprintf(stderr, "GPU normal output mismatch: available %d, %lldx%lld, %.2f %.2f %.2f %.2f\n",
			r.available, r.width, r.height, r.red, r.green, r.blue, r.alpha);
	return ok;
}
static bool test_gpu_normal_output(void)
{
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "GPU output input", NULL);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".gpu-capture", "GPU output capture", NULL);
	bool ok = input && filter;
	if (ok) {
		const uint8_t first[3] = {100, 50, 20};
		const double expected[3] = {100, 50, 20};
		obs_source_filter_add(input, filter);
		ok = gpu_output_sample(input, filter, 16, 16, first, expected);
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	fprintf(stderr, "Starter GPU normal output: %s\n", ok ? "PASS" : "FAIL");
	return ok;
}
#ifdef STARTER_ASYNC_VIDEO
static bool test_gpu_async_chain(void)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_int(settings, "width", 64);
	obs_data_set_int(settings, "height", 32);
	obs_data_set_int(settings, "fps", 30);
	obs_data_set_int(settings, "color", 0x204080);
	obs_source_t *input = obs_source_create_private(STARTER_MODULE_ID ".async-video", "GPU async input", settings);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".gpu-capture", "GPU async capture", NULL);
	bool ok = input && filter;
	if (ok) {
		const uint8_t first[3] = {128, 64, 32};
		double expected[3];
		// One full complement row plus an eighth of each interior row.
		for (unsigned c = 0; c < 3; ++c)
			expected[c] = (1744.0 * first[c] + 304.0 * (255 - first[c])) / 2048.0;
		obs_source_filter_add(input, filter);
		ok = gpu_output_sample(input, filter, 64, 32, first, expected);
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	obs_data_release(settings);
	fprintf(stderr, "Starter GPU async chain: %s\n", ok ? "PASS" : "FAIL");
	return ok;
}
#endif
#ifdef STARTER_SOLID_SOURCE
static bool test_gpu_solid_chain(void)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_int(settings, "width", 16);
	obs_data_set_int(settings, "height", 16);
	obs_data_set_int(settings, "color", 0xff143264);
	obs_source_t *input = obs_source_create_private(STARTER_MODULE_ID ".solid-source", "GPU solid chain", settings);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".gpu-capture", "GPU solid capture", NULL);
	bool ok = input && filter;
	struct gpu_reading r = {0};
	const uint8_t expected[4] = {100, 50, 20, 255};
	if (ok) {
		obs_source_filter_add(input, filter);
		ok = gpu_sample(input, filter, 16, 16, expected, 0, &r);
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	obs_data_release(settings);
	fprintf(stderr, "Starter GPU solid chain: %s\n", ok ? "PASS" : "FAIL");
	return ok;
}
#endif
#ifdef STARTER_VIDEO_DIM
static bool test_gpu_dim_chain(void)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_double(settings, "multiplier", 0);
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "GPU dim chain", NULL);
	obs_source_t *dim = obs_source_create_private(STARTER_MODULE_ID ".video-dim", "GPU dim", settings);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".gpu-capture", "GPU dim capture", NULL);
	bool ok = input && dim && filter;
	struct gpu_reading r = {0};
	const uint8_t black[4] = {0, 0, 0, 255};
	if (ok) {
		obs_source_filter_add(input, dim);
		obs_source_filter_add(input, filter);
		ok = gpu_sample(input, filter, 16, 16, black, 0, &r);
		obs_source_filter_remove(input, filter);
		obs_source_filter_remove(input, dim);
	}
	obs_source_release(filter);
	obs_source_release(dim);
	obs_source_release(input);
	obs_data_release(settings);
	fprintf(stderr, "Starter GPU dim chain: %s\n", ok ? "PASS" : "FAIL");
	return ok;
}
#endif
#endif

#ifdef STARTER_GPU_WORKER_FILTER
struct worker_reading {
	bool available, model_bound;
	long long sequence, uploads, allocations, draws, failures, rate, staged, mapped;
	long long model_state, model_runs, model_errors;
	long long width, height, sample_width, sample_height, output_bpp;
};
static bool worker_read(obs_source_t *filter, struct worker_reading *r)
{
	calldata_t args = {0};
	bool ok =
		proc_handler_call(obs_source_get_proc_handler(filter), "starter_gpu_worker_v1", &args) &&
		calldata_get_bool(&args, "available", &r->available) &&
		calldata_get_int(&args, "sequence", &r->sequence) && calldata_get_int(&args, "uploads", &r->uploads) &&
		calldata_get_int(&args, "allocations", &r->allocations) &&
		calldata_get_int(&args, "draws", &r->draws) && calldata_get_int(&args, "failures", &r->failures) &&
		calldata_get_int(&args, "staged", &r->staged) && calldata_get_int(&args, "mapped", &r->mapped) &&
		calldata_get_int(&args, "rate", &r->rate) && calldata_get_int(&args, "model_state", &r->model_state) &&
		calldata_get_int(&args, "model_runs", &r->model_runs) &&
		calldata_get_int(&args, "model_errors", &r->model_errors) &&
		calldata_get_bool(&args, "model_bound", &r->model_bound) &&
		calldata_get_int(&args, "width", &r->width) && calldata_get_int(&args, "height", &r->height) &&
		calldata_get_int(&args, "sample_width", &r->sample_width) &&
		calldata_get_int(&args, "sample_height", &r->sample_height) &&
		calldata_get_int(&args, "output_bpp", &r->output_bpp);
	calldata_free(&args);
	return ok;
}
static bool wait_worker_pixels(obs_source_t *input, obs_source_t *filter, uint32_t w, uint32_t h,
			       const uint8_t expected[4], long long after, struct worker_reading *r)
{
	for (unsigned i = 0; i < 100; ++i) {
		bool pixel = check_pixels_with_tolerance(input, w, h, expected, 1);
		if (worker_read(filter, r) && r->available && r->sequence > after && pixel)
			return r->failures == 0 && r->uploads > 0 && r->draws > 0;
		os_sleep_ms(20);
	}
	fprintf(stderr, "GPU worker never presented expected result\n");
	return false;
}
static bool worker_reason(obs_source_t *filter, const char *expected)
{
	calldata_t args = {0};
	bool ok = proc_handler_call(obs_source_get_proc_handler(filter), "starter_gpu_worker_runtime_v1", &args);
	const char *reason = calldata_string(&args, "reason");
	ok = ok && reason && strcmp(reason, expected) == 0;
	if (!ok)
		fprintf(stderr, "Worker reason expected %s, got %s\n", expected, reason ? reason : "(missing)");
	calldata_free(&args);
	return ok;
}
static bool test_gpu_worker_filter(void)
{
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "Worker input", NULL);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".gpu-worker-filter", "Worker filter", NULL);
	obs_data_t *settings = obs_data_create(), *control = obs_data_create();
	struct worker_reading r = {0};
	const uint8_t raw[4] = {100, 50, 20, 255}, gray[4] = {62, 62, 62, 255};
	const uint8_t transparent[4] = {128, 0, 0, 128}, gray_alpha[4] = {39, 39, 39, 128};
	bool ok = input && filter;
	if (ok) {
		obs_source_filter_add(input, filter);
		ok = worker_read(filter, &r) && !r.available && ok;
		ok = check_pixels_with_tolerance(input, 16, 16, raw, 1) && ok;
		ok = worker_read(filter, &r) && !r.available && r.staged == 1 && r.uploads == 0 && ok;
		ok = worker_reason(filter, "waiting") && ok;
		obs_properties_t *props = obs_source_properties(filter);
		obs_property_t *status = props ? obs_properties_get(props, "runtime_status") : NULL;
		obs_property_t *refresh = props ? obs_properties_get(props, "runtime_refresh") : NULL;
		ok = status && refresh && ok;
		ok = wait_worker_pixels(input, filter, 16, 16, gray, 0, &r) && ok;
		ok = worker_reason(filter, "presented") && ok;
		ok = status && refresh && obs_property_button_clicked(refresh, NULL) &&
		     strstr(obs_property_description(status), "Fresh") && ok;
		if (props)
			obs_properties_destroy(props);
		const long long first = r.sequence, allocations = r.allocations;
		ok = wait_worker_pixels(input, filter, 16, 16, gray, first, &r) && ok;
		ok = r.uploads >= 2 && r.allocations == allocations && allocations == 1 && ok;
		// With no render calls, the uploaded result expires. Next draw is live.
		os_sleep_ms(400);
		ok = worker_read(filter, &r) && !r.available && ok;
		ok = worker_reason(filter, "stale") && ok;
		ok = check_pixels_with_tolerance(input, 16, 16, raw, 1) && ok;
		ok = wait_worker_pixels(input, filter, 16, 16, gray, first, &r) && ok;
		obs_source_set_enabled(filter, false);
		ok = worker_read(filter, &r) && !r.available && ok;
		ok = worker_reason(filter, "disabled") && ok;
		ok = check_pixels_with_tolerance(input, 16, 16, raw, 1) && ok;
		obs_source_set_enabled(filter, true);
		ok = check_pixels_with_tolerance(input, 16, 16, raw, 1) && ok;
		ok = wait_worker_pixels(input, filter, 16, 16, gray, first, &r) && ok;
		// Resize while the old texture is still fresh and attached.
		obs_data_set_int(settings, "width", 24);
		obs_data_set_int(settings, "height", 12);
		obs_data_set_int(settings, "color", 0x800000ff);
		gpu_update_on_video_lane(input, settings);
		for (unsigned i = 0; i < 100 && obs_source_get_width(input) != 24; ++i)
			os_sleep_ms(10);
		ok = check_pixels_with_tolerance(input, 24, 12, transparent, 1) && ok;
		ok = wait_worker_pixels(input, filter, 24, 12, gray_alpha, first, &r) && ok;
		const long long resized_seq = r.sequence;
		obs_source_filter_remove(input, filter);
		ok = worker_read(filter, &r) && !r.available && ok;
		obs_source_filter_add(input, filter);
		ok = check_pixels_with_tolerance(input, 24, 12, transparent, 1) && ok;
		ok = wait_worker_pixels(input, filter, 24, 12, gray_alpha, resized_seq, &r) && ok;
		obs_data_set_int(control, "rate", 0);
		gpu_update_on_video_lane(filter, control);
		for (unsigned i = 0; i < 100; ++i) {
			if (worker_read(filter, &r) && r.rate == 0)
				break;
			os_sleep_ms(10);
		}
		ok = r.rate == 0 && !r.available && check_pixels_with_tolerance(input, 24, 12, transparent, 1) && ok;
		ok = worker_reason(filter, "rate_zero") && ok;
		obs_data_set_int(control, "rate", 10);
		gpu_update_on_video_lane(filter, control);
		for (unsigned i = 0; i < 100; ++i) {
			if (worker_read(filter, &r) && r.rate == 10)
				break;
			os_sleep_ms(10);
		}
		ok = wait_worker_pixels(input, filter, 24, 12, gray_alpha, resized_seq, &r) && ok;
		obs_data_set_int(settings, "width", 1080);
		obs_data_set_int(settings, "height", 1920);
		gpu_update_on_video_lane(input, settings);
		for (unsigned i = 0; i < 100 && obs_source_get_height(input) != 1920; ++i)
			os_sleep_ms(10);
		ok = wait_worker_pixels(input, filter, 1080, 1920, gray_alpha, r.sequence, &r) && ok;
		const long long staged = r.staged;
		obs_data_set_int(settings, "width", 1921);
		obs_data_set_int(settings, "height", 1);
		obs_data_set_int(settings, "color", 0xff143264);
		gpu_update_on_video_lane(input, settings);
		for (unsigned i = 0; i < 100 && obs_source_get_width(input) != 1921; ++i)
			os_sleep_ms(10);
		ok = check_pixels_with_tolerance(input, 1921, 1, raw, 1) && ok;
		ok = worker_read(filter, &r) && !r.available && r.staged == staged && ok;
		ok = worker_reason(filter, "geometry") && ok;
		obs_source_filter_remove(input, filter);
		obs_source_t *hdr = obs_source_create_private("starter-test-gpu-hdr", "HDR contract input", NULL);
		if (hdr) {
			obs_source_filter_add(hdr, filter);
			(void)check_pixels_with_tolerance(hdr, 16, 16, raw, 1);
			ok = worker_reason(filter, "color_space") && worker_read(filter, &r) && !r.available &&
			     r.staged == staged && ok;
			obs_source_filter_remove(hdr, filter);
			obs_source_release(hdr);
		} else
			ok = false;
	}
	obs_data_release(control);
	obs_data_release(settings);
	obs_source_release(filter);
	obs_source_release(input);
	fprintf(stderr,
		"Starter GPU worker filter: %s (readback, owned worker, reusable upload, rendered pixels, fallback)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
#ifdef STARTER_TEST_ONNX_EDGE
extern bool starter_test_onnx_expected(uint8_t *, uint32_t, uint32_t);
struct model_output_probe {
	atomic_bool matched;
	uint32_t width, height;
	int output_bpp;
	uint8_t expected[16 * 16 * 4];
};
static void capture_model_output(void *opaque, struct video_data *frame)
{
	struct model_output_probe *p = opaque;
	if (!frame->data[0] || frame->linesize[0] < 64 * 4)
		return;
	for (unsigned y = 0; y < p->height; ++y)
		for (unsigned x = 0; x < p->width; ++x)
			for (unsigned c = 0; c < 3; ++c)
				if (abs((int)frame->data[0][y * frame->linesize[0] + x * 4 + 2 - c] -
					(int)p->expected[(y * p->width + x) * 4 + c]) > 2)
					return;
	atomic_store_explicit(&p->matched, true, memory_order_release);
}
static bool wait_model_output(obs_source_t *input, obs_source_t *filter, struct model_output_probe *probe, bool cuda,
			      long long previous, struct worker_reading *r)
{
	atomic_store_explicit(&probe->matched, false, memory_order_release);
	obs_set_output_source(0, input);
	const struct video_scale_info conversion = {
		.format = VIDEO_FORMAT_BGRA,
		.width = 64,
		.height = 64,
		.range = VIDEO_RANGE_FULL,
		.colorspace = VIDEO_CS_709,
	};
	obs_add_raw_video_callback(&conversion, capture_model_output, probe);
	bool ok = false;
	for (unsigned i = 0; i < 500; ++i) {
		if (worker_read(filter, r) && r->model_state == (cuda ? 3 : 2) && r->model_runs > previous &&
		    r->available && (!probe->output_bpp || r->output_bpp == probe->output_bpp) &&
		    atomic_load_explicit(&probe->matched, memory_order_acquire)) {
			ok = true;
			break;
		}
		// A reload request may not have reached the deferred video update yet.
		if (r->model_state == 4 && previous == 0)
			break;
		os_sleep_ms(20);
	}
	obs_remove_raw_video_callback(capture_model_output, probe);
	obs_set_output_source(0, NULL);
	fprintf(stderr, "ONNX program pixels matched=%d state=%lld runs=%lld uploads=%lld\n",
		atomic_load(&probe->matched), r->model_state, r->model_runs, r->uploads);
	return ok;
}
#ifdef STARTER_CUDA_GL_EDGE
struct direct_reading {
	bool available, busy;
	long long state, submitted, completed, presented, retired, failures, sequence, width, height;
};
static bool direct_read(obs_source_t *filter, struct direct_reading *r)
{
	calldata_t a = {0};
	bool ok = proc_handler_call(obs_source_get_proc_handler(filter), "starter_cuda_gl_edge_v1", &a) &&
		  calldata_get_bool(&a, "available", &r->available) && calldata_get_bool(&a, "busy", &r->busy);
#define READ_FIELD(x) ok=calldata_get_int(&a,#x,&r->x)&&ok
	READ_FIELD(state);
	READ_FIELD(submitted);
	READ_FIELD(completed);
	READ_FIELD(presented);
	READ_FIELD(retired);
	READ_FIELD(failures);
	READ_FIELD(sequence);
	READ_FIELD(width);
	READ_FIELD(height);
#undef READ_FIELD
	calldata_free(&a);
	return ok;
}
static bool direct_wait(obs_source_t *input, obs_source_t *filter, struct model_output_probe *probe, long long after)
{
	atomic_store(&probe->matched, false);
	obs_set_output_source(0, input);
	const struct video_scale_info conversion = {.format = VIDEO_FORMAT_BGRA,
						    .width = 64,
						    .height = 64,
						    .range = VIDEO_RANGE_FULL,
						    .colorspace = VIDEO_CS_709};
	obs_add_raw_video_callback(&conversion, capture_model_output, probe);
	struct direct_reading r = {0};
	bool ok = false;
	for (unsigned i = 0; i < 500; ++i) {
		if (direct_read(filter, &r) && r.available && r.sequence > after && atomic_load(&probe->matched)) {
			ok = true;
			break;
		}
		if (r.state == 5)
			break;
		os_sleep_ms(20);
	}
	obs_remove_raw_video_callback(capture_model_output, probe);
	obs_set_output_source(0, NULL);
	fprintf(stderr,
		"Direct program matched=%d state=%lld submitted=%lld completed=%lld presented=%lld retired=%lld failures=%lld\n",
		atomic_load(&probe->matched), r.state, r.submitted, r.completed, r.presented, r.retired, r.failures);
	return ok;
}
extern bool starter_test_modnet_expected(uint8_t *);
extern bool starter_test_animegan_expected(uint8_t *);
extern bool starter_test_iat_expected(uint8_t *, const char *);
static bool test_direct_profiles(void)
{
	const char *pidinet = getenv("STARTER_TEST_ONNX_MODEL");
	const char *models[] = {getenv("STARTER_TEST_MODNET_MODEL"), getenv("STARTER_TEST_ANIMEGAN_MODEL"),
				getenv("STARTER_TEST_IAT_MODEL"), getenv("STARTER_TEST_IAT_EXPOSURE_MODEL")};
	const int profiles[] = {1, 2, 3, 3};
	const uint8_t raw[] = {100, 50, 20, 255};
	bool ok = true;
	for (unsigned i = 0; i < 4; ++i) {
		if (!models[i])
			continue;
		struct model_output_probe probe;
		probe.width = probe.height = 16;
		probe.output_bpp = 0;
		atomic_init(&probe.matched, false);
		bool expected = i == 0   ? starter_test_modnet_expected(probe.expected)
				: i == 1 ? starter_test_animegan_expected(probe.expected)
					 : starter_test_iat_expected(probe.expected, models[i]);
		obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "Direct profile input", NULL);
		obs_data_t *settings = obs_data_create();
		obs_data_set_string(settings, "model", models[i]);
		obs_data_set_int(settings, "model_profile", profiles[i]);
		obs_data_set_int(settings, "rate", 10);
		obs_source_t *filter =
			obs_source_create_private(STARTER_MODULE_ID ".cuda-gl-edge", "Direct profile", settings);
		bool pass = expected && input && filter && pidinet;
		struct direct_reading r = {0};
		if (pass) {
			obs_source_filter_add(input, filter);
			pass = direct_wait(input, filter, &probe, 0) && direct_read(filter, &r) && r.available &&
			       r.failures == 0;
			// Change only profile with the same model path. A stale
			// result from the former profile must not remain available.
			obs_data_set_int(settings, "model_profile", 99);
			gpu_update_on_video_lane(filter, settings);
			for (unsigned n = 0; n < 250; ++n) {
				if (direct_read(filter, &r) && r.state == 4)
					break;
				os_sleep_ms(20);
			}
			pass = r.state == 4 && !r.available && check_pixels_with_tolerance(input, 16, 16, raw, 1) &&
			       pass;
			obs_data_set_int(settings, "model_profile", 0);
			obs_data_set_string(settings, "model", pidinet);
			gpu_update_on_video_lane(filter, settings);
			pass = starter_test_onnx_expected(probe.expected, 16, 16) &&
			       direct_wait(input, filter, &probe, 0) && pass;
			obs_source_filter_remove(input, filter);
		}
		obs_source_release(filter);
		obs_source_release(input);
		obs_data_release(settings);
		fprintf(stderr, "Direct CUDA GL profile %u: %s (program pixels, profile retirement, PiDiNet restore)\n",
			i, pass ? "PASS" : "FAIL");
		ok = pass && ok;
	}
	return ok;
}
static bool test_direct_model(void)
{
	const char *model = getenv("STARTER_TEST_ONNX_MODEL");
	struct model_output_probe probe;
	probe.width = probe.height = 16;
	probe.output_bpp = 0;
	atomic_init(&probe.matched, false);
	if (!model || !starter_test_onnx_expected(probe.expected, 16, 16))
		return false;
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "Direct input", NULL);
	obs_data_t *settings = obs_data_create(), *geometry = obs_data_create();
	obs_data_set_string(settings, "model", model);
	obs_data_set_int(settings, "rate", 10);
	obs_source_t *filter = obs_source_create_private(STARTER_MODULE_ID ".cuda-gl-edge", "Direct model", settings);
	bool ok = input && filter;
	struct direct_reading r = {0};
	const uint8_t raw[4] = {100, 50, 20, 255};
	if (ok) {
		obs_source_filter_add(input, filter);
		ok = direct_wait(input, filter, &probe, 0) && ok;
		ok = direct_read(filter, &r) && r.presented > 0 && r.failures == 0 && ok;
		long long first = r.sequence;
		obs_source_set_enabled(filter, false);
		ok = direct_read(filter, &r) && !r.available && check_pixels_with_tolerance(input, 16, 16, raw, 1) &&
		     ok;
		obs_source_set_enabled(filter, true);
		ok = direct_wait(input, filter, &probe, first) && ok;
		// Render until a job is leased, then retire it via detach.
		bool busy = false;
		for (unsigned i = 0; i < 100; ++i) {
			(void)check_pixels_with_tolerance(input, 16, 16, raw, 1);
			if (direct_read(filter, &r) && r.busy) {
				busy = true;
				break;
			}
			os_sleep_ms(10);
		}
		ok = busy && ok;
		const long long retired = r.retired;
		obs_source_filter_remove(input, filter);
		ok = direct_read(filter, &r) && !r.available && ok;
		obs_source_filter_add(input, filter);
		ok = direct_wait(input, filter, &probe, first) && ok;
		ok = direct_read(filter, &r) && r.retired > retired && ok;
		// Retire a fresh result on geometry change; validate next dimensions.
		obs_data_set_int(geometry, "width", 24);
		obs_data_set_int(geometry, "height", 12);
		obs_data_set_int(geometry, "color", 0xff143264);
		gpu_update_on_video_lane(input, geometry);
		for (unsigned i = 0; i < 100 && obs_source_get_width(input) != 24; ++i)
			os_sleep_ms(10);
		(void)check_pixels_with_tolerance(input, 24, 12, raw, 1);
		bool resized = false;
		for (unsigned i = 0; i < 150; ++i) {
			(void)check_pixels_with_tolerance(input, 24, 12, raw, 1);
			if (direct_read(filter, &r) && r.available && r.width == 24 && r.height == 12) {
				resized = true;
				break;
			}
			os_sleep_ms(10);
		}
		ok = resized && ok;
		obs_data_set_string(settings, "model", "/nonexistent/starter-edge.onnx");
		gpu_update_on_video_lane(filter, settings);
		for (unsigned i = 0; i < 200; ++i) {
			if (direct_read(filter, &r) && r.state == 4)
				break;
			os_sleep_ms(20);
		}
		ok = r.state == 4 && !r.available && check_pixels_with_tolerance(input, 24, 12, raw, 1) && ok;
		obs_data_set_int(geometry, "width", 16);
		obs_data_set_int(geometry, "height", 16);
		gpu_update_on_video_lane(input, geometry);
		obs_data_set_string(settings, "model", model);
		gpu_update_on_video_lane(filter, settings);
		for (unsigned i = 0; i < 100 && obs_source_get_width(input) != 16; ++i)
			os_sleep_ms(10);
		ok = direct_wait(input, filter, &probe, 0) && ok;
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	obs_data_release(settings);
	obs_data_release(geometry);
	fprintf(stderr,
		"Starter direct CUDA GL filter: %s (program pixels, retirement, resize, invalid model, reload)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
#endif
extern bool starter_test_gpu_reduce(void);
extern bool starter_test_gpu_compact(void);
extern bool starter_test_onnx_reduced_expected(uint8_t *, uint32_t *, uint32_t *);
static bool test_reduced_model(void)
{
	const char *model = getenv("STARTER_TEST_ONNX_MODEL"), *provider = getenv("STARTER_TEST_ONNX_PROVIDER");
	struct model_output_probe probe;
	probe.width = probe.height = 16;
	probe.output_bpp = 0;
	atomic_init(&probe.matched, false);
	uint32_t mw = 0, mh = 0;
	if (!model || !provider || !starter_test_onnx_reduced_expected(probe.expected, &mw, &mh))
		return false;
	const bool cuda = !strcmp(provider, "cuda");
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "Reduced model input", NULL);
	obs_data_t *settings = obs_data_create(), *geometry = obs_data_create();
	obs_data_set_string(settings, "model", model);
	obs_data_set_bool(settings, "cuda", cuda);
	obs_data_set_bool(settings, "binding", cuda && getenv("STARTER_TEST_CUDA_BINDING"));
	obs_data_set_bool(settings, "reduced", true);
	obs_data_set_int(settings, "rate", 10);
	obs_data_set_int(geometry, "width", mw * 2);
	obs_data_set_int(geometry, "height", mh * 2);
	obs_data_set_int(geometry, "color", 0xff143264);
	obs_source_t *filter =
		obs_source_create_private(STARTER_MODULE_ID ".gpu-worker-filter", "Reduced model worker", settings);
	bool ok = input && filter && starter_test_gpu_reduce() && starter_test_gpu_compact();
	struct worker_reading r = {0};
	if (ok) {
		gpu_update_on_video_lane(input, geometry);
		for (unsigned i = 0; i < 100 && obs_source_get_width(input) != mw * 2; ++i)
			os_sleep_ms(10);
		obs_source_filter_add(input, filter);
		ok = wait_model_output(input, filter, &probe, cuda, 0, &r) && ok;
		ok = r.width == mw * 2 && r.height == mh * 2 && r.sample_width == mw && r.sample_height == mh && ok;
		fprintf(stderr, "Reduced model geometry: source=%lldx%lld sample=%lldx%lld\n", r.width, r.height,
			r.sample_width, r.sample_height);
		// Same reduced reference, half output payload. The previous
		// RGBA result may not authorize the new transport.
		obs_data_set_bool(settings, "compact", true);
		gpu_update_on_video_lane(filter, settings);
		probe.output_bpp = 2;
		ok = wait_model_output(input, filter, &probe, cuda, r.model_runs, &r) && r.output_bpp == 2 && ok;
		fprintf(stderr, "Reduced compact transport: %s (%lld bytes/pixel)\n", ok ? "PASS" : "FAIL",
			r.output_bpp);
		// On switch off, full-resolution processing is restored.
		obs_data_set_bool(settings, "reduced", false);
		gpu_update_on_video_lane(filter, settings);
		bool restored = false;
		const uint8_t raw[4] = {100, 50, 20, 255};
		for (unsigned i = 0; i < 150; ++i) {
			(void)check_pixels_with_tolerance(input, mw * 2, mh * 2, raw, 1);
			if (worker_read(filter, &r) && r.available && r.sample_width == mw * 2 &&
			    r.sample_height == mh * 2 && r.output_bpp == 2) {
				restored = true;
				break;
			}
			os_sleep_ms(20);
		}
		ok = restored && ok;
		// No downsample when source is smaller than the model.
		obs_data_set_bool(settings, "reduced", true);
		gpu_update_on_video_lane(filter, settings);
		probe.width = mw > 16 ? 16 : mw - 1;
		probe.height = mh > 16 ? 16 : mh - 1;
		obs_data_set_int(geometry, "width", probe.width);
		obs_data_set_int(geometry, "height", probe.height);
		gpu_update_on_video_lane(input, geometry);
		for (unsigned i = 0; i < 100 && (obs_source_get_width(input) != probe.width ||
						 obs_source_get_height(input) != probe.height);
		     ++i)
			os_sleep_ms(10);
		ok = starter_test_onnx_expected(probe.expected, probe.width, probe.height) && ok;
		ok = wait_model_output(input, filter, &probe, cuda, r.model_runs, &r) &&
		     r.sample_width == probe.width && r.sample_height == probe.height && ok;
		obs_data_set_bool(settings, "compact", false);
		gpu_update_on_video_lane(filter, settings);
		probe.output_bpp = 4;
		ok = wait_model_output(input, filter, &probe, cuda, r.model_runs, &r) && r.output_bpp == 4 && ok;
		fprintf(stderr, "Compact format transition: %s (reduced, full, small, RGBA restore)\n",
			ok ? "PASS" : "FAIL");

		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	obs_data_release(settings);
	obs_data_release(geometry);
	fprintf(stderr,
		"Starter reduced ONNX staging: %s (program pixels, reduced geometry, full restore, small source)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}

extern bool starter_test_modnet_expected(uint8_t *);
static bool test_model_profiles(void)
{
	const char *modnet = getenv("STARTER_TEST_MODNET_MODEL"), *pidinet = getenv("STARTER_TEST_ONNX_MODEL"),
		   *provider = getenv("STARTER_TEST_ONNX_PROVIDER");
	if (!modnet)
		return true; // explicit optional local fixture
	if (!pidinet || !provider)
		return false;
	const bool cuda = !strcmp(provider, "cuda"), bound = cuda && getenv("STARTER_TEST_CUDA_BINDING");
	struct model_output_probe probe;
	probe.width = probe.height = 16;
	probe.output_bpp = 2;
	atomic_init(&probe.matched, false);
	if (!starter_test_modnet_expected(probe.expected))
		return false;
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "Profile input", NULL);
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "model", modnet);
	obs_data_set_int(settings, "model_profile", 1);
	obs_data_set_bool(settings, "cuda", cuda);
	obs_data_set_bool(settings, "binding", bound);
	obs_data_set_bool(settings, "compact", true);
	obs_data_set_int(settings, "rate", 10);
	obs_source_t *filter =
		obs_source_create_private(STARTER_MODULE_ID ".gpu-worker-filter", "Profile filter", settings);
	bool ok = input && filter;
	struct worker_reading r = {0};
	if (ok) {
		obs_source_filter_add(input, filter);
		ok = wait_model_output(input, filter, &probe, cuda, 0, &r) && r.model_bound == bound && ok;
		obs_data_set_int(settings, "model_profile", 0); // same path, wrong contract
		gpu_update_on_video_lane(filter, settings);
		for (unsigned i = 0; i < 250; ++i) {
			if (worker_read(filter, &r) && r.model_state == 4)
				break;
			os_sleep_ms(20);
		}
		const uint8_t raw[] = {100, 50, 20, 255};
		ok = r.model_state == 4 && !r.available && check_pixels_with_tolerance(input, 16, 16, raw, 1) && ok;
		obs_data_set_int(settings, "model_profile", 99);
		const long long errors = r.model_errors;
		gpu_update_on_video_lane(filter, settings);
		for (unsigned i = 0; i < 250; ++i) {
			if (worker_read(filter, &r) && r.model_state == 4 && r.model_errors > errors)
				break;
			os_sleep_ms(20);
		}
		ok = r.model_state == 4 && r.model_errors > errors && !r.available && ok;
		obs_data_set_int(settings, "model_profile", 0);
		obs_data_set_string(settings, "model", pidinet);
		gpu_update_on_video_lane(filter, settings);
		ok = starter_test_onnx_expected(probe.expected, 16, 16) && ok;
		ok = wait_model_output(input, filter, &probe, cuda, r.model_runs, &r) && ok;
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	obs_data_release(settings);
	fprintf(stderr,
		"Starter model profile switching: %s (MODNet program pixels, wrong/unknown profile bypass, PiDiNet restore)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
extern bool starter_test_animegan_expected(uint8_t *);
static bool test_animegan_profile(void)
{
	const char *animegan = getenv("STARTER_TEST_ANIMEGAN_MODEL"), *pidinet = getenv("STARTER_TEST_ONNX_MODEL"),
		   *provider = getenv("STARTER_TEST_ONNX_PROVIDER");
	if (!animegan)
		return true;
	if (!pidinet || !provider)
		return false;
	const bool cuda = !strcmp(provider, "cuda"), bound = cuda && getenv("STARTER_TEST_CUDA_BINDING");
	struct model_output_probe probe;
	probe.width = probe.height = 16;
	probe.output_bpp = 4;
	atomic_init(&probe.matched, false);
	if (!starter_test_animegan_expected(probe.expected))
		return false;
	bool colored = false;
	for (unsigned i = 0; i < sizeof(probe.expected); i += 4)
		colored |= probe.expected[i] != probe.expected[i + 1] || probe.expected[i + 1] != probe.expected[i + 2];
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "AnimeGAN input", NULL);
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "model", animegan);
	obs_data_set_int(settings, "model_profile", 2);
	obs_data_set_bool(settings, "cuda", cuda);
	obs_data_set_bool(settings, "binding", bound);
	// Stored scalar-only compact preference must not affect color output.
	obs_data_set_bool(settings, "compact", true);
	obs_data_set_int(settings, "rate", 10);
	obs_source_t *filter =
		obs_source_create_private(STARTER_MODULE_ID ".gpu-worker-filter", "AnimeGAN worker", settings);
	bool ok = colored && input && filter;
	struct worker_reading r = {0};
	if (input && filter) {
		obs_source_filter_add(input, filter);
		ok = wait_model_output(input, filter, &probe, cuda, 0, &r) && r.model_bound == bound &&
		     r.output_bpp == 4 && ok;
		obs_data_set_int(settings, "model_profile", 1);
		gpu_update_on_video_lane(filter, settings);
		for (unsigned i = 0; i < 250; ++i) {
			if (worker_read(filter, &r) && r.model_state == 4)
				break;
			os_sleep_ms(20);
		}
		const uint8_t raw[] = {100, 50, 20, 255};
		ok = r.model_state == 4 && !r.available && check_pixels_with_tolerance(input, 16, 16, raw, 1) && ok;
		obs_data_set_int(settings, "model_profile", 0);
		obs_data_set_string(settings, "model", pidinet);
		gpu_update_on_video_lane(filter, settings);
		probe.output_bpp = 2;
		ok = starter_test_onnx_expected(probe.expected, 16, 16) && ok;
		ok = wait_model_output(input, filter, &probe, cuda, r.model_runs, &r) && ok;
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	obs_data_release(settings);
	fprintf(stderr,
		"Starter AnimeGAN profile: %s (RGB program pixels, compact suppressed, wrong profile bypass, scalar restore)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
extern bool starter_test_iat_expected(uint8_t *, const char *);
static bool test_iat_profile(const char *iat)
{
	const char *pidinet = getenv("STARTER_TEST_ONNX_MODEL"), *provider = getenv("STARTER_TEST_ONNX_PROVIDER");
	if (!iat)
		return true;
	if (!pidinet || !provider)
		return false;
	const bool cuda = !strcmp(provider, "cuda"), bound = cuda && getenv("STARTER_TEST_CUDA_BINDING");
	struct model_output_probe probe;
	probe.width = probe.height = 16;
	probe.output_bpp = 4;
	atomic_init(&probe.matched, false);
	if (!starter_test_iat_expected(probe.expected, iat))
		return false;
	bool colored = false;
	for (unsigned i = 0; i < sizeof(probe.expected); i += 4)
		colored |= probe.expected[i] != probe.expected[i + 1] || probe.expected[i + 1] != probe.expected[i + 2];
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "IAT input", NULL);
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "model", iat);
	obs_data_set_int(settings, "model_profile", 3);
	obs_data_set_bool(settings, "cuda", cuda);
	obs_data_set_bool(settings, "binding", bound);
	// Stored scalar-only compact preference must not affect color output.
	obs_data_set_bool(settings, "compact", true);
	obs_data_set_int(settings, "rate", 10);
	obs_source_t *filter =
		obs_source_create_private(STARTER_MODULE_ID ".gpu-worker-filter", "IAT worker", settings);
	bool ok = colored && input && filter;
	struct worker_reading r = {0};
	if (input && filter) {
		obs_source_filter_add(input, filter);
		ok = wait_model_output(input, filter, &probe, cuda, 0, &r) && r.model_bound == bound &&
		     r.output_bpp == 4 && ok;
		obs_data_set_int(settings, "model_profile", 1);
		gpu_update_on_video_lane(filter, settings);
		for (unsigned i = 0; i < 250; ++i) {
			if (worker_read(filter, &r) && r.model_state == 4)
				break;
			os_sleep_ms(20);
		}
		const uint8_t raw[] = {100, 50, 20, 255};
		ok = r.model_state == 4 && !r.available && check_pixels_with_tolerance(input, 16, 16, raw, 1) && ok;
		obs_data_set_int(settings, "model_profile", 0);
		obs_data_set_string(settings, "model", pidinet);
		gpu_update_on_video_lane(filter, settings);
		probe.output_bpp = 2;
		ok = starter_test_onnx_expected(probe.expected, 16, 16) && ok;
		ok = wait_model_output(input, filter, &probe, cuda, r.model_runs, &r) && ok;
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	obs_data_release(settings);
	fprintf(stderr,
		"Starter IAT profile: %s (RGB program pixels, compact suppressed, wrong profile bypass, scalar restore)\n",
		ok ? "PASS" : "FAIL");
	return ok;
}
static bool test_worker_model(void)
{
	const char *model = getenv("STARTER_TEST_ONNX_MODEL");
	const char *provider = getenv("STARTER_TEST_ONNX_PROVIDER");
	if (!model || !provider)
		return false;
	const bool cuda = !strcmp(provider, "cuda");
	const bool bound = cuda && getenv("STARTER_TEST_CUDA_BINDING");
	struct model_output_probe probe;
	probe.width = probe.height = 16;
	probe.output_bpp = 0;
	atomic_init(&probe.matched, false);
	if (!starter_test_onnx_expected(probe.expected, 16, 16))
		return false;
	bool distinct = false;
	for (size_t i = 0; i < sizeof(probe.expected); i += 4)
		if (abs((int)probe.expected[i] - 62) > 3)
			distinct = true;
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "Model input", NULL);
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "model", model);
	obs_data_set_bool(settings, "cuda", cuda);
	obs_data_set_bool(settings, "binding", bound);
	obs_data_set_int(settings, "rate", 10);
	obs_source_t *filter =
		obs_source_create_private(STARTER_MODULE_ID ".gpu-worker-filter", "Model worker", settings);
	bool ok = distinct && input && filter;
	struct worker_reading r = {0};
	if (ok) {
		obs_source_filter_add(input, filter);
		ok = wait_model_output(input, filter, &probe, cuda, 0, &r) && r.model_bound == bound && ok;
		obs_data_set_string(settings, "model", "/nonexistent/starter-edge.onnx");
		gpu_update_on_video_lane(filter, settings);
		for (unsigned i = 0; i < 200; ++i) {
			if (worker_read(filter, &r) && r.model_state == 4)
				break;
			os_sleep_ms(20);
		}
		const uint8_t raw[4] = {100, 50, 20, 255};
		ok = r.model_state == 4 && r.model_errors > 0 && !r.available &&
		     check_pixels_with_tolerance(input, 16, 16, raw, 1) && ok;
		const long long previous = r.model_runs;
		obs_data_set_string(settings, "model", model);
		gpu_update_on_video_lane(filter, settings);
		ok = wait_model_output(input, filter, &probe, cuda, previous, &r) && r.model_bound == bound && ok;
		obs_data_set_string(settings, "model", "");
		gpu_update_on_video_lane(filter, settings);
		const uint8_t gray[4] = {62, 62, 62, 255};
		ok = wait_worker_pixels(input, filter, 16, 16, gray, 0, &r) && r.model_state == 0 && ok;
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	obs_data_release(settings);
	fprintf(stderr,
		"Starter ONNX model output: %s (%s, exact model pixel reference, invalid-model live bypass, actual reload, demo recovery)\n",
		ok ? "PASS" : "FAIL", provider);
	return ok;
}
#endif
struct worker_output_probe {
	atomic_bool matched;
	uint8_t expected;
};
static void capture_worker_output(void *opaque, struct video_data *frame)
{
	struct worker_output_probe *probe = opaque;
	if (!frame->data[0] || frame->linesize[0] < 64 * 4)
		return;
	// First row of both the solid fixture and animated source is uniform.
	for (unsigned x = 2; x < 14; ++x)
		for (unsigned c = 0; c < 3; ++c)
			if (abs((int)frame->data[0][x * 4 + c] - probe->expected) > 1)
				return;
	atomic_store_explicit(&probe->matched, true, memory_order_release);
}
static bool worker_normal_output(obs_source_t *input, uint8_t gray)
{
	obs_source_t *filter =
		obs_source_create_private(STARTER_MODULE_ID ".gpu-worker-filter", "Program worker", NULL);
	bool ok = input && filter;
	if (ok) {
		struct worker_output_probe probe;
		atomic_init(&probe.matched, false);
		probe.expected = gray;
		obs_source_filter_add(input, filter);
		obs_set_output_source(0, input);
		const struct video_scale_info conversion = {
			.format = VIDEO_FORMAT_BGRA,
			.width = 64,
			.height = 64,
			.range = VIDEO_RANGE_FULL,
			.colorspace = VIDEO_CS_709,
		};
		obs_add_raw_video_callback(&conversion, capture_worker_output, &probe);
		struct worker_reading r = {0};
		ok = false;
		for (unsigned i = 0; i < 120; ++i) {
			if (worker_read(filter, &r) && r.available && r.uploads > 0 &&
			    atomic_load_explicit(&probe.matched, memory_order_acquire)) {
				ok = true;
				break;
			}
			os_sleep_ms(20);
		}
		obs_remove_raw_video_callback(capture_worker_output, &probe);
		obs_set_output_source(0, NULL);
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	return ok;
}
static bool test_worker_normal_output(void)
{
	obs_source_t *input = obs_source_create_private("starter-test-gpu-input", "Worker program input", NULL);
	bool ok = worker_normal_output(input, 62);
	obs_source_release(input);
	fprintf(stderr, "Starter GPU worker output: %s (OBS program output)\n", ok ? "PASS" : "FAIL");
	return ok;
}
#ifdef STARTER_ASYNC_VIDEO
static bool test_worker_async_chain(void)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_int(settings, "width", 64);
	obs_data_set_int(settings, "height", 32);
	obs_data_set_int(settings, "fps", 30);
	obs_data_set_int(settings, "color", 0x204080);
	obs_source_t *input =
		obs_source_create_private(STARTER_MODULE_ID ".async-video", "Worker async input", settings);
	bool ok = worker_normal_output(input, 80);
	obs_source_release(input);
	obs_data_release(settings);
	fprintf(stderr, "Starter GPU worker async chain: %s\n", ok ? "PASS" : "FAIL");
	return ok;
}
#endif
#endif

#ifdef STARTER_ASYNC_VIDEO_FILTER
static void capture_rendered_filter(void *opaque, struct video_data *frame)
{
	atomic_bool *matched = opaque;
	if (!frame->data[0] || frame->linesize[0] < 64 * 4)
		return;
	// The source occupies the upper-left 16x16 of the 64x64 output.
	for (unsigned y = 2; y < 14; ++y)
		for (unsigned x = 2; x < 14; ++x) {
			const uint8_t *pixel = frame->data[0] + y * frame->linesize[0] + x * 4;
			for (unsigned c = 0; c < 3; ++c)
				if (abs((int)pixel[c] - 62) > 1)
					return;
		}
	atomic_store_explicit(matched, true, memory_order_release);
}
static void capture_yuv_render(void *opaque, struct video_data *frame)
{
	atomic_bool *matched = opaque;
	if (!frame->data[0] || frame->linesize[0] < 64 * 4)
		return;
	for (unsigned y = 2; y < 14; ++y)
		for (unsigned x = 2; x < 14; ++x) {
			const uint8_t *p = frame->data[0] + y * frame->linesize[0] + x * 4;
			for (unsigned c = 0; c < 3; ++c)
				if (abs((int)p[c] - 128) > 3)
					return;
		}
	atomic_store_explicit(matched, true, memory_order_release);
}
static bool test_yuv_render(void)
{
	bool ok = true;
	for (unsigned i = 0; i < sizeof(yuv_cases) / sizeof(yuv_cases[0]); ++i) {
		obs_source_t *input =
			obs_source_create_private("starter-test-async-filter-input", "YUV render input", NULL);
		obs_source_t *filter =
			obs_source_create_private(STARTER_MODULE_ID ".async-video-filter", "YUV render filter", NULL);
		bool pass = input && filter;
		if (pass) {
			atomic_bool matched;
			atomic_init(&matched, false);
			obs_source_set_async_unbuffered(input, true);
			obs_source_filter_add(input, filter);
			obs_set_output_source(0, input);
			const struct video_scale_info conversion = {.format = VIDEO_FORMAT_RGBA,
								    .width = 64,
								    .height = 64,
								    .range = VIDEO_RANGE_FULL,
								    .colorspace = VIDEO_CS_709};
			obs_add_raw_video_callback(&conversion, capture_yuv_render, &matched);
			for (unsigned n = 0; n < 60 && !atomic_load(&matched); ++n) {
				if (!output_yuv_frame(input, &yuv_cases[i], os_gettime_ns(), false, 0, true))
					break;
				os_sleep_ms(50);
			}
			obs_remove_raw_video_callback(capture_yuv_render, &matched);
			pass = atomic_load(&matched);
			obs_set_output_source(0, NULL);
			obs_source_filter_remove(input, filter);
		}
		obs_source_release(filter);
		obs_source_release(input);
		fprintf(stderr, "Native YUV program %s: %s\n", yuv_cases[i].name, pass ? "PASS" : "FAIL");
		ok = pass && ok;
	}
	return ok;
}
static bool test_async_filter_render(void)
{
	obs_source_t *input = obs_source_create_private("starter-test-async-filter-input", "Render filter input", NULL);
	obs_source_t *filter =
		obs_source_create_private(STARTER_MODULE_ID ".async-video-filter", "Render filter", NULL);
	bool ok = input && filter;
	if (ok) {
		atomic_bool matched;
		atomic_init(&matched, false);
		obs_source_set_async_unbuffered(input, true);
		obs_source_filter_add(input, filter);
		// Use OBS's own render/output threads rather than entering graphics
		// on the test thread and contending with the async video tick.
		obs_set_output_source(0, input);
		struct video_scale_info conversion = {
			.format = VIDEO_FORMAT_RGBA,
			.width = 64,
			.height = 64,
			.range = VIDEO_RANGE_FULL,
			.colorspace = VIDEO_CS_709,
		};
		obs_add_raw_video_callback(&conversion, capture_rendered_filter, &matched);
		for (unsigned i = 0; i < 40 && !atomic_load_explicit(&matched, memory_order_acquire); ++i) {
			output_filter_frame(input, os_gettime_ns(), 100, 50, 20, 255, false);
			os_sleep_ms(50);
		}
		obs_remove_raw_video_callback(capture_rendered_filter, &matched);
		ok = atomic_load_explicit(&matched, memory_order_acquire);
		obs_set_output_source(0, NULL);
		obs_source_filter_remove(input, filter);
	}
	obs_source_release(filter);
	obs_source_release(input);
	fprintf(stderr, "Starter async filter render: %s (normal OBS output and RGBA readback)\n",
		ok ? "PASS" : "FAIL");
	return ok;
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
	fprintf(stderr,
		"Starter solid source: %s (real libobs OpenGL draw, red/green RGBA readback after update, dimensions/clamp/defaults)\n",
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
		.id = "starter-test-red-input",
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB,
		.get_name = fixture_name,
		.create = fixture_create,
		.destroy = fixture_destroy,
		.get_width = fixture_size,
		.get_height = fixture_size,
		.video_render = fixture_render,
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
		missing_effect ? "missing effect passthrough"
			       : "real attached filter, settings, linear midpoint/black/red pixels, bypass and detach");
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
		fprintf(stderr, "Wrong SDK graphics asset: %s (expected %s)\n", actual ? actual : "(missing)",
			STARTER_TEST_LIBOBS_DATA);
	free(actual);
	free(expected);
	bfree(asset);
	if (!matched)
		return 6;
#endif
#if defined(STARTER_SOLID_SOURCE) || defined(STARTER_VIDEO_DIM) || defined(STARTER_ASYNC_VIDEO) || \
	defined(STARTER_ASYNC_VIDEO_FILTER) || defined(STARTER_GPU_CAPTURE) || defined(STARTER_GPU_WORKER_FILTER)
	struct obs_video_info video = {
		.graphics_module = "libobs-opengl.so",
		.fps_num = 30,
		.fps_den = 1,
		.base_width = 64,
		.base_height = 64,
		.output_width = 64,
		.output_height = 64,
		.output_format = VIDEO_FORMAT_BGRA,
		.colorspace = VIDEO_CS_709,
		.range = VIDEO_RANGE_FULL,
		.scale_type = OBS_SCALE_DISABLE,
	};
	if (obs_reset_video(&video) != OBS_VIDEO_SUCCESS)
		return 6;
#endif
	bool ok = true;
#if defined(STARTER_ASYNC_VIDEO) && defined(STARTER_ASYNC_VIDEO_FILTER)
	ok = test_async_pipeline() && ok;
#endif
#ifdef STARTER_ASYNC_VIDEO_FILTER
	ok = test_async_video_filter() && ok;
	ok = test_native_yuv() && ok;
	ok = test_yuv_render() && ok;
	ok = test_async_filter_render() && ok;
#endif
#ifdef STARTER_ASYNC_VIDEO
	ok = test_async_video() && ok;
#endif
#ifdef STARTER_AUDIO_GAIN
	ok = test_audio_gain() && ok;
#endif
#ifdef STARTER_AUDIO_ANALYSIS
	ok = test_audio_analysis() && ok;
#endif
#if defined(STARTER_GPU_CAPTURE) || defined(STARTER_GPU_WORKER_FILTER)
	register_capture_fixture();
#endif
#ifdef STARTER_GPU_WORKER_FILTER
	ok = test_gpu_worker_filter() && ok;
#ifdef STARTER_TEST_ONNX_EDGE
	ok = test_worker_model() && ok;
	ok = test_model_profiles() && ok;
	ok = test_animegan_profile() && ok;
	ok = test_iat_profile(getenv("STARTER_TEST_IAT_MODEL")) && ok;
	ok = test_iat_profile(getenv("STARTER_TEST_IAT_EXPOSURE_MODEL")) && ok;
	ok = test_reduced_model() && ok;
#ifdef STARTER_CUDA_GL_EDGE
	if (getenv("STARTER_TEST_DIRECT_GL"))
		ok = test_direct_model() && ok;
	if (getenv("STARTER_TEST_DIRECT_GL"))
		ok = test_direct_profiles() && ok;
#endif
#endif
	ok = test_worker_normal_output() && ok;
#ifdef STARTER_ASYNC_VIDEO
	ok = test_worker_async_chain() && ok;
#endif
#endif
#ifdef STARTER_GPU_CAPTURE
	ok = test_gpu_capture() && ok;
	ok = test_gpu_normal_output() && ok;
#ifdef STARTER_ASYNC_VIDEO
	ok = test_gpu_async_chain() && ok;
#endif
#ifdef STARTER_SOLID_SOURCE
	ok = test_gpu_solid_chain() && ok;
#endif
#ifdef STARTER_VIDEO_DIM
	if (!missing_effect)
		ok = test_gpu_dim_chain() && ok;
#endif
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
