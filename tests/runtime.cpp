#include "runtime/spsc-ring.hpp"
#include "runtime/planar-spsc.hpp"
#include "runtime/audio-epoch.hpp"
#include "runtime/audio-block-analysis.hpp"
#include "runtime/async-frame-processor.hpp"
#include "runtime/captured-frame-meter.hpp"
#include "runtime/pixel-preprocess.hpp"
#include "runtime/rendered-frame-processor.hpp"
#include "runtime/realtime-snapshot.hpp"
#include "runtime/realtime-handoff.hpp"
#include "runtime/latest-mailbox.hpp"
#include "runtime/leased-mailbox.hpp"
#include "runtime/weighted-handoff.hpp"
#include "runtime/worker-state.hpp"
#include "runtime/asset-worker.hpp"
#include "runtime/model-contract.hpp"
#include "runtime/perceptual-color.hpp"
#include <condition_variable>
#include <mutex>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <limits>
#include <memory>
#include <thread>
#include <stdexcept>
#include <vector>

using namespace starter::runtime;
using namespace std::chrono_literals;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #expr); return false; } } while (false)

static bool perceptual_color()
{
	namespace c = starter::runtime::color;
	const auto red = c::to_lab({1, 0, 0});
	CHECK(std::abs(red.l - .62795536) < 1e-6);
	CHECK(std::abs(red.a - .22486306) < 1e-6);
	for (int r : {0, 17, 64, 128, 192, 255})
		for (int g : {0, 17, 64, 128, 192, 255})
			for (int b : {0, 17, 64, 128, 192, 255}) {
				const c::Rgb rgb{r / 255., g / 255., b / 255.};
				auto fit = c::fit(c::to_lch(c::to_lab(rgb)));
				CHECK(fit);
				CHECK(c::byte(fit->r) == r && c::byte(fit->g) == g && c::byte(fit->b) == b);
			}
	for (double hue : {15., 60., 130., 195., 260., 320.}) {
		auto fitted = c::fit({.72, .4, hue});
		CHECK(fitted && c::valid(*fitted));
		const auto lch = c::to_lch(c::to_lab(*fitted));
		CHECK(std::abs(lch.l - .72) < 1e-6);
		CHECK(std::abs(std::remainder(lch.h - hue, 360.)) < .001);
		CHECK(lch.c > 0 && lch.c < .4);
	}
	CHECK(!c::fit({.5, std::numeric_limits<double>::infinity(), 0}));
	CHECK(!c::mix({0, 0, 0}, {1, 1, 1}, std::numeric_limits<double>::quiet_NaN()));
	for (const auto space : {c::Space::srgb, c::Space::linear, c::Space::oklab}) {
		const auto middle = c::mix({0, 0, 0}, {1, 1, 1}, .5, space);
		CHECK(middle);
		const int expected = space == c::Space::srgb ? 128 : space == c::Space::linear ? 188 : 99;
		CHECK(c::byte(middle->r) == expected && c::byte(middle->g) == expected &&
		      c::byte(middle->b) == expected);
	}
	const auto clear = c::over({{1, 0, 0}, 0}, {{0, 1, 0}, 0});
	CHECK(clear && clear->a == 0 && clear->rgb.r == 0 && clear->rgb.g == 0);
	const auto blended = c::over({{1, 0, 0}, 128 / 255.}, {{0, 0, 1}, 1}, c::Space::srgb);
	CHECK(blended && c::byte(blended->rgb.r) == 128 && c::byte(blended->rgb.b) == 127 && blended->a == 1);
	CHECK(!c::over({{1, 0, 0}, -1}, {{0, 0, 1}, 1}));
	CHECK(!c::over({{1, 0, 0}, .5}, {{0, 0, 1}, 1}, c::Space::oklab));
	CHECK(std::abs(c::contrast({0, 0, 0}, {1, 1, 1}) - 21) < 1e-10);
	std::puts("Perceptual color: PASS (216 roundtrips, gamut, interpolation, straight alpha)");
	return true;
}

static bool model_contract()
{
	using namespace starter::runtime;
	const auto edge = ModelContract::pidinet();
	const auto matte = ModelContract::modnet(256, 256);
	CHECK(edge.valid() && matte.valid());
	CHECK(edge.accepts("image", "edges", {1, 3, 96, 160}, {1, 1, 96, 160}));
	CHECK(!edge.accepts("input", "output", {-1, 3, -1, -1}, {-1, 1, -1, -1}));
	CHECK(matte.accepts("input", "output", {-1, 3, -1, -1}, {-1, 1, -1, -1}));
	CHECK(!matte.accepts("input", "output", {1, 3, 256, 128}, {1, 1, 256, 128}));
	CHECK(!matte.accepts("input", "output", {-1, 3, -1, -1}, {-1, 3, -1, -1}));
	CHECK(!ModelContract::modnet(255, 256).valid());
	CHECK(!ModelContract::modnet(4096, 256).valid());
	CHECK(!edge.accepts("image", "edges", {1, 3, 97, 160}, {1, 1, 97, 160}));
	uint8_t rgba[] = {0, 128, 255, 170};
	float tensor[3]{};
	CHECK(matte.prepare({rgba, 4, 1, 1, 4, false}, {tensor, 3, 1, 1}));
	CHECK(std::abs(tensor[0] + 1.f) < 1e-6f && std::abs(tensor[2] - 1.f) < 1e-6f);
	CHECK(edge.prepare({rgba, 4, 1, 1, 4, false}, {tensor, 3, 1, 1}));
	CHECK(tensor[0] == 1.f && tensor[2] == 0.f);
	const auto rgb = ModelContract::animegan();
	CHECK(rgb.valid() && !rgb.compact_compatible() && rgb.direct_gl_compatible());
	CHECK(rgb.accepts("generator_input:0", "generator/G_MODEL/out_layer/Tanh:0", {1, -1, -1, 3}, {1, -1, -1, 3}));
	CHECK(!rgb.accepts("generator_input:0", "generator/G_MODEL/out_layer/Tanh:0", {1, 3, -1, -1}, {1, 3, -1, -1}));
	CHECK((rgb.input_shape(256, 128) == ModelContract::Shape{1, 128, 256, 3}));
	CHECK((rgb.output_shape(256, 128) == ModelContract::Shape{1, 128, 256, 3}));
	CHECK(rgb.output_channels() == 3 && matte.output_channels() == 1);
	CHECK(!ModelContract::animegan(255, 256).valid());
	uint8_t two[] = {0, 128, 255, 170, 255, 0, 64, 50};
	float nhwc[6]{};
	CHECK(rgb.prepare({two, 8, 2, 1, 8, false}, {nhwc, 6, 2, 1}));
	CHECK(nhwc[0] == -1.f && nhwc[2] == 1.f && nhwc[3] == 1.f && nhwc[4] == -1.f);
	CHECK(!rgb.prepare({two, 7, 2, 1, 8, false}, {nhwc, 6, 2, 1}));
	CHECK(!rgb.prepare({two, 8, 2, 1, 8, false}, {nhwc, 5, 2, 1}));
	float colors[] = {-1.f, 0.f, 1.f, 1.f, -1.f, 0.f};
	uint8_t result[8]{};
	CHECK(rgb.present(colors, 6, two, result, 2, 1, 2, 1, 4));
	CHECK(result[0] == 0 && result[1] == 85 && result[2] == 170 && result[3] == 170);
	CHECK(result[4] == 50 && result[5] == 0 && result[6] == 25 && result[7] == 50);
	CHECK(!rgb.present(colors, 6, two, result, 2, 1, 2, 1, 2));
	colors[5] = std::numeric_limits<float>::quiet_NaN();
	std::memset(result, 77, sizeof(result));
	CHECK(!rgb.present(colors, 6, two, result, 2, 1, 2, 1, 4));
	CHECK(result[0] == 77 && result[7] == 77);
	const auto iat = ModelContract::iat();
	CHECK(iat.valid() && iat.color_output() && !iat.compact_compatible() && iat.direct_gl_compatible());
	CHECK(iat.output_count() == 3 && iat.output_channels() == 3);
	CHECK(iat.accepts("input", "enhanced", {-1, 3, -1, -1}, {-1, 3, -1, -1}));
	CHECK(!iat.accepts("input", "mul", {-1, 3, -1, -1}, {-1, 3, -1, -1}));
	CHECK(iat.output_slot("mul", {-1, 3, -1, -1}) == 0);
	CHECK(iat.output_slot("add", {-1, 3, -1, -1}) == 1);
	CHECK(iat.output_slot("enhanced", {-1, 3, -1, -1}) == 2);
	CHECK(iat.output_slot("enhanced", {-1, 1, -1, -1}) == -1);
	CHECK(iat.output_slot("unknown", {-1, 3, -1, -1}) == -1);
	CHECK((iat.output_shape(256, 128) == ModelContract::Shape{1, 3, 128, 256}));
	CHECK(iat.prepare({two, 8, 2, 1, 8, false}, {nhwc, 6, 2, 1}));
	CHECK(nhwc[0] == 0.f && nhwc[1] == 1.f && nhwc[4] == 1.f);
	const float chw[] = {0.f, 1.f, .5f, 0.f, 1.f, .5f};
	CHECK(iat.present(chw, 6, two, result, 2, 1, 2, 1, 4));
	CHECK(result[0] == 0 && result[1] == 85 && result[2] == 170 && result[3] == 170);
	CHECK(result[4] == 50 && result[5] == 0 && result[6] == 25 && result[7] == 50);
	CHECK(!iat.present(chw, 6, two, result, 2, 1, 2, 1, 2));
	CHECK(matte.direct_gl_compatible());
	CHECK(!ModelContract::modnet(255, 256).direct_gl_compatible());
	CHECK(!ModelContract::from_id(99).valid());
	std::puts("Model contracts: PASS");
	return true;
}

static bool ring()
{
	SpscRing<int, 4> queue;
	int in[] = {1, 2, 3, 4, 5, 6}, out[6]{};
	CHECK(queue.capacity() == 4 && queue.read(out, 1) == 0);
	CHECK(queue.write(in, 6) == 4);
	CHECK(!queue.write_exact(in, 1));
	CHECK(queue.read(out, 2) == 2 && out[0] == 1 && out[1] == 2);
	CHECK(!queue.write_exact(in, 3));
	CHECK(queue.write_exact(in + 4, 2));
	CHECK(queue.read(out, 6) == 4 && out[0] == 3 && out[1] == 4 && out[2] == 5 && out[3] == 6);
	CHECK(queue.write(in, 3) == 3 && queue.discard_available() == 3);
	queue.reset_stopped();
	CHECK(queue.read(out, 6) == 0 && queue.write(nullptr, 1) == 0 && !queue.write_exact(in, 0));

	// Runtime-sized audio queues retain the legacy reserved-slot capacity.
	DynamicSpscRing<int> dynamic(4);
	CHECK(dynamic.capacity() == 7);
	CHECK(dynamic.available() == 0);
	CHECK(dynamic.write(in, 6) == 6);
	CHECK(!dynamic.write_exact(in, 2));
	CHECK(dynamic.read(out, 3) == 3 && out[0] == 1 && out[2] == 3);
	CHECK(dynamic.write_exact(in, 4));
	CHECK(dynamic.available() == 7);
	CHECK(dynamic.read(out, 6) == 6 && out[0] == 4 && out[3] == 1 && out[5] == 3);
	CHECK(dynamic.discard_available() == 1);
	dynamic.reset_stopped();
	CHECK(dynamic.available() == 0);
	for (size_t requested : {size_t(0), size_t(1), size_t(2), size_t(3), size_t(4), size_t(8)}) {
		DynamicSpscRing<int> sized(requested);
		CHECK(sized.capacity() >= std::max(requested, size_t(1)));
		CHECK(((sized.capacity() + 1) & sized.capacity()) == 0);
	}
	for (auto requested : {std::numeric_limits<size_t>::max(), std::numeric_limits<size_t>::max() / 2 + 1}) {
		bool rejected = false;
		try {
			DynamicSpscRing<int> impossible(requested);
		} catch (const std::length_error &) {
			rejected = true;
		}
		CHECK(rejected);
	}

	SpscRing<uint32_t, 64> concurrent;
	constexpr uint32_t total = 200000;
	std::atomic<bool> failed{false};
	std::thread producer([&] {
		for (uint32_t i = 1; i <= total;) {
			uint32_t batch[13];
			const auto n = std::min<uint32_t>(13, total - i + 1);
			for (uint32_t j = 0; j < n; ++j)
				batch[j] = i + j;
			i += static_cast<uint32_t>(concurrent.write(batch, n));
			if (failed.load())
				return;
			std::this_thread::yield();
		}
	});
	uint32_t next = 1;
	while (next <= total && !failed.load()) {
		uint32_t batch[17];
		const auto n = concurrent.read(batch, 17);
		for (size_t i = 0; i < n; ++i)
			if (batch[i] != next++)
				failed = true;
		if (!n)
			std::this_thread::yield();
	}
	producer.join();
	CHECK(!failed && next == total + 1);
	return true;
}

static bool audio_epoch()
{
	AudioEpoch gate(2, 0, 0);
	CHECK(!gate.current(2) && gate.restart() == 3);
	CHECK(gate.current(3) && !gate.audio_acknowledged(3) && !gate.worker_acknowledged(3));
	gate.ack_audio(3);
	CHECK(gate.audio_acknowledged(3) && !gate.worker_acknowledged(3));
	gate.ack_worker(3);
	CHECK(gate.worker_acknowledged(3));
	gate.fault(3);
	CHECK(gate.epoch() == 4 && !gate.current(3));
	CHECK(gate.restart() == 5 && !gate.audio_acknowledged(5) && !gate.worker_acknowledged(5));
	gate.fault(3); // stale worker cannot retire a fresh generation
	CHECK(gate.current(5) && gate.restart() == 0);
	gate.ack_audio(5);
	gate.ack_worker(5);
	CHECK(gate.current(5) && gate.worker_acknowledged(5));
	AudioEpoch disabled(0, 3, 3);
	CHECK(!disabled.restart() && !disabled.current(0));
	AudioEpoch active(3, 3, 3);
	CHECK(active.current(3) && active.audio_acknowledged(3) && active.worker_acknowledged(3));
	return true;
}

static bool planar_ring()
{
	PlanarSpsc<float> q(7, 4);
	CHECK(q.capacity() == 7 && q.channels() == 4);
	float input[4][7]{}, output[4][7]{};
	const float *src[4] = {input[0], input[1], input[2], input[3]};
	float *dst[4] = {output[0], output[1], output[2], output[3]};
	for (unsigned ch = 0; ch < 4; ++ch)
		for (unsigned i = 0; i < 7; ++i)
			input[ch][i] = float(ch * 100 + i);
	for (int round = 0; round < 1000; ++round) {
		CHECK(q.push(src, 7) && q.available() == 7);
		CHECK(!q.push(src, 1));
		CHECK(q.pop(dst, 3));
		CHECK(!q.pop(dst, 5));
		CHECK(q.push(src, 3));
		CHECK(q.pop(dst, 7));
		for (unsigned ch = 0; ch < 4; ++ch)
			for (unsigned i = 0; i < 7; ++i)
				CHECK(output[ch][i] == input[ch][(i + 3) % 7]);
	}
	CHECK(q.push(src, 5) && q.discard_available() == 5);
	src[2] = nullptr;
	CHECK(!q.push(src, 1) && q.available() == 0);
	PlanarSpsc<float> disabled(0, 2);
	CHECK(!disabled.push(src, 1));
	bool rejected = false;
	try {
		PlanarSpsc<float> impossible(std::numeric_limits<size_t>::max(), 4);
	} catch (const std::length_error &) {
		rejected = true;
	}
	CHECK(rejected);
	PlanarSpsc<uint32_t> threaded(31, 2);
	constexpr uint32_t total = 100000;
	std::atomic<bool> failed{false};
	std::thread producer([&] {
		for (uint32_t i = 1; i <= total && !failed.load();) {
			uint32_t other = i ^ 0x55555555u;
			const uint32_t *planes[] = {&i, &other};
			if (threaded.push(planes, 1))
				++i;
			else
				std::this_thread::yield();
		}
	});
	uint32_t next = 1;
	while (next <= total && !failed.load()) {
		uint32_t a, b;
		uint32_t *planes[] = {&a, &b};
		if (!threaded.pop(planes, 1)) {
			std::this_thread::yield();
			continue;
		}
		if (a != next || b != (next ^ 0x55555555u))
			failed = true;
		++next;
	}
	producer.join();
	CHECK(!failed && next == total + 1);
	return true;
}

struct Frame {
	uint64_t sequence{};
	std::array<uint64_t, 64> payload{};
};
static Frame frame(uint64_t n)
{
	Frame f;
	f.sequence = n;
	for (size_t i = 0; i < f.payload.size(); ++i)
		f.payload[i] = n * 7919 + i;
	return f;
}
static bool coherent(const Frame &f)
{
	for (size_t i = 0; i < f.payload.size(); ++i)
		if (f.payload[i] != f.sequence * 7919 + i)
			return false;
	return true;
}

static bool snapshots()
{
	RealtimeSnapshot<Frame> snapshot;
	Frame out;
	CHECK(!snapshot.read(out));
	CHECK(snapshot.publish(frame(1)));
	// Strict visit reports lease acquisition; predicate visit reports the
	// visitor's decision without changing pin ownership.
	CHECK(snapshot.visit([](const Frame &) noexcept { return false; }));
	CHECK(!snapshot.visit_if([](const Frame &) noexcept { return false; }));
	CHECK(snapshot.visit_if([](const Frame &f) noexcept { return f.sequence == 1; }));
	auto accept = [](const Frame &) noexcept {
		return true;
	};
	static_assert(noexcept(snapshot.visit_if(accept)));
	auto fail = [](const Frame &) -> bool {
		throw std::runtime_error("visitor");
	};
	static_assert(!noexcept(snapshot.visit_if(fail)));
	RealtimeSnapshot<Frame> exceptional;
	// Leaking a pin on either exception or rejection would eventually
	// exhaust the three slots while cycling through generations.
	for (uint64_t i = 1; i <= 12; ++i) {
		CHECK(exceptional.publish(frame(i)));
		CHECK(!exceptional.visit_if([](const Frame &) noexcept { return false; }));
		bool caught = false;
		try {
			exceptional.visit_if(fail);
		} catch (const std::runtime_error &) {
			caught = true;
		}
		CHECK(caught);
	}
	CHECK(exceptional.read(out) && out.sequence == 12);
	std::atomic<bool> release{false}, one{false}, two{false}, ok{true};
	auto hold = [&](uint64_t sequence, std::atomic<bool> &pinned) {
		bool got = snapshot.visit([&](const Frame &f) noexcept {
			pinned = true;
			while (!release.load())
				std::this_thread::yield();
			if (f.sequence != sequence || !coherent(f))
				ok = false;
		});
		if (!got) {
			ok = false;
			pinned = true;
		}
	};
	std::thread a(hold, 1, std::ref(one));
	while (!one.load())
		std::this_thread::yield();
	const bool second = snapshot.publish(frame(2));
	std::thread b(hold, 2, std::ref(two));
	while (!two.load())
		std::this_thread::yield();
	const bool third = snapshot.publish(frame(3));
	const bool refused = !snapshot.publish(frame(4));
	const bool latest = snapshot.read(out) && out.sequence == 3 && coherent(out);
	release = true;
	a.join();
	b.join();
	CHECK(ok && second && third && refused && latest);
	CHECK(snapshot.publish(frame(4)));

	std::atomic<bool> done{false};
	std::atomic<unsigned> reads{0}, ready{0};
	std::array<std::thread, 4> readers;
	for (auto &reader : readers)
		reader = std::thread([&] {
			uint64_t previous = 0;
			++ready;
			do {
				Frame f;
				if (snapshot.read(f)) {
					if (!coherent(f) || f.sequence < previous)
						ok = false;
					previous = f.sequence;
					++reads;
				}
			} while (!done.load());
		});
	while (ready.load() != readers.size() || reads.load() < readers.size())
		std::this_thread::yield();
	unsigned published = 0, dropped = 0;
	for (uint64_t i = 5; i < 50005; ++i)
		(snapshot.publish(frame(i)) ? published : dropped)++;
	done = true;
	for (auto &reader : readers)
		reader.join();
	CHECK(ok && published > 0 && published + dropped == 50000);
	CHECK(snapshot.publish(frame(50005)) && snapshot.read(out) && out.sequence == 50005);
	std::printf("snapshot: %u published, %u skipped, %u coherent reads\n", published, dropped, reads.load());
	return true;
}

static bool shared_handoffs()
{
	LeasedMailbox<int, 2> frames;
	auto put = [&](int n) {
		return frames.try_publish([&](std::shared_ptr<int> &slot) {
			if (!slot)
				slot = std::make_shared<int>(0);
			*slot = n;
			return true;
		});
	};
	CHECK(put(1));
	auto a = frames.latest(), second = frames.latest();
	CHECK(a && a == second && *a == 1);
	CHECK(put(2));
	auto b = frames.latest();
	CHECK(b && *b == 2 && *a == 1);
	CHECK(!put(3));
	a.reset();
	CHECK(!put(3));
	second.reset();
	CHECK(put(3));
	CHECK(!frames.try_publish([](auto &) { return false; }));
	CHECK(*frames.latest() == 3);
	frames.clear();
	CHECK(!frames.latest() && *b == 2);
	CHECK(put(4));
	CHECK(*frames.latest() == 4 && *b == 2);

	WeightedHandoff<int, 3, 10> queue([](int &v) { v = 0; });
	queue.reset(1);
	auto push = [&](int n, uint64_t weight, uint64_t generation = 1) {
		return queue.try_push(generation, weight, [&](int &slot) noexcept { slot = n; });
	};
	CHECK(!push(0, 11) && !push(0, 0) && !push(0, 1, 2));
	CHECK(push(1, 4) && push(2, 4) && push(3, 4));
	auto health = queue.health();
	CHECK(health.weight == 8 && health.overflow_drops == 1);
	int item = 0;
	CHECK(queue.wait_take(item) && item == 2);
	CHECK(push(4, 1) && push(5, 1) && push(6, 1));
	CHECK(queue.health().overflow_drops == 2);
	CHECK(queue.wait_take(item) && item == 4);
	queue.reset(2);
	CHECK(queue.health().weight == 0 && queue.health().overflow_drops == 2);
	CHECK(!push(7, 1) && push(8, 1, 2));
	CHECK(queue.wait_take(item) && item == 8);
	std::atomic<bool> closed{false};
	std::thread waiter([&] { closed = !queue.wait_take(item); });
	queue.close();
	waiter.join();
	CHECK(closed && !push(9, 1, 2));
	queue.reset(3);
	CHECK(!push(10, 1, 3));
	return true;
}

static bool mailbox()
{
	LatestMailbox<Frame> box;
	CHECK(!box.consume([](const Frame &) noexcept {}));
	CHECK(!box.publish([](Frame &f) noexcept { f = frame(1); }));
	std::atomic<bool> leased{false}, release{false}, ok{true};
	std::thread consumer([&] {
		const bool got = box.consume([&](const Frame &f) noexcept {
			leased = true;
			while (!release.load())
				std::this_thread::yield();
			if (f.sequence != 1 || !coherent(f))
				ok = false;
		});
		if (!got) {
			ok = false;
			leased = true;
		}
	});
	while (!leased.load())
		std::this_thread::yield();
	const bool first = !box.publish([](Frame &f) noexcept { f = frame(2); });
	const bool replaced = box.publish([](Frame &f) noexcept { f = frame(3); });
	release = true;
	consumer.join();
	uint64_t observed = 0;
	CHECK(first && replaced && ok);
	CHECK(box.consume([&](const Frame &f) noexcept { observed = f.sequence; }));
	CHECK(observed == 3 && !box.consume([](const Frame &) noexcept {}));

	constexpr uint64_t total = 100000;
	std::atomic<bool> done{false};
	uint64_t received = 0, last = 3, overwritten = 0;
	std::thread reader([&] {
		for (;;) {
			const bool finished = done.load();
			const bool got = box.consume([&](const Frame &f) noexcept {
				if (!coherent(f) || f.sequence <= last)
					ok = false;
				last = f.sequence;
				++received;
			});
			if (!got && finished)
				return;
			if (!got)
				std::this_thread::yield();
		}
	});
	for (uint64_t i = 4; i < total + 4; ++i)
		if (box.publish([i](Frame &f) noexcept { f = frame(i); }))
			++overwritten;
	done = true;
	reader.join();
	CHECK(ok && last == total + 3 && received + overwritten == total);
	std::printf("mailbox: %llu consumed, %llu superseded\n", static_cast<unsigned long long>(received),
		    static_cast<unsigned long long>(overwritten));

	// Allocate large payload slots once, then mutate in-place.
	struct Payload {
		std::vector<unsigned char> bytes;
	};
	LatestMailbox<Payload> buffers([] { return Payload{std::vector<unsigned char>(1024, 0)}; });
	CHECK(!buffers.publish([](Payload &p) noexcept { p.bytes[17] = 42; }));
	bool value = false;
	CHECK(buffers.consume([&](const Payload &p) noexcept { value = p.bytes.size() == 1024 && p.bytes[17] == 42; }));
	CHECK(value);
	return true;
}

static bool geometry_storage()
{
	using Meter = CapturedFrameMeter<>;
	using Render = RenderedFrameProcessor<>;
	using Async = AsyncFrameProcessor<>;
	Meter meter;
	Render render;
	Async async;
	CHECK(meter.allocated_bytes_stopped() == 0);
	CHECK(render.allocated_bytes_stopped() == 0);
	CHECK(async.allocated_bytes_stopped() == 0);
	static_assert(Meter::capacity == 1920 * 1080 * 4 && Render::capacity == Meter::capacity &&
		      Async::capacity == Meter::capacity);
	CHECK(valid_frame_geometry(1080, 1920) && valid_frame_geometry(1440, 1440));
	CHECK(!valid_frame_geometry(1920, 1081) && !valid_frame_geometry(1081, 1920) &&
	      !valid_frame_geometry(1920, 1920) && !valid_frame_geometry(UINT32_MAX, UINT32_MAX));
	CHECK(NativeVideoLayout::make(NativeVideoFormat::NV12, 1080, 1920).bytes == 1080u * 1920 * 3 / 2);
	CHECK(!NativeVideoLayout::make(NativeVideoFormat::RGBA, 1920, 1081).count);
	uint8_t tiny[4]{};
	CHECK(!meter.offer(tiny, 1920 * 4, 1920, 1081, meter.generation(), {}));
	CHECK(!render.offer(tiny, 1920 * 4, 1920, 1081, render.generation(), {}));
	CHECK(!render.offer(tiny, 4, 1, 1, render.generation(), {}, 1920, 1081));
	CHECK(async.submit(tiny, 1920 * 4, 1920, 1081, false, 100, 1, 1, {}).kind == Async::Kind::Bypass);
	const auto t = Meter::Clock::time_point{};
	for (const auto shape : {std::array<uint32_t, 2>{640, 360}, {1920, 1080}, {1080, 1920}, {320, 180}}) {
		const auto width = shape[0], height = shape[1];
		const size_t bytes = size_t(width) * height * 4;
		std::vector<uint8_t> frame(bytes, 73);
		meter.invalidate();
		render.invalidate();
		async.reset();
		for (unsigned i = 0; i < 8; ++i) {
			const auto now = t + std::chrono::milliseconds(i);
			CHECK(meter.offer(frame.data(), width * 4, width, height, meter.generation(), now));
			CHECK(meter.process_one());
			CHECK(meter.read(now).available && meter.read(now).red == 73);
			CHECK(render.offer(frame.data(), width * 4, width, height, render.generation(), now));
			CHECK(render.process_one());
			CHECK(render.consume(width, height, now, [](const auto &, const uint8_t *) noexcept {}));
			CHECK(async.submit(frame.data(), width * 4, width, height, false, 100, width, i + 1, now).kind !=
			      Async::Kind::Bypass);
			CHECK(async.process_one());
		}
		CHECK(meter.allocated_bytes_stopped() <= 3 * bytes);
		CHECK(render.allocated_bytes_stopped() <= 6 * bytes);
		CHECK(async.allocated_bytes_stopped() <= 7 * bytes);
		std::printf("Geometry storage %ux%u: %zu / %zu / %zu bytes\n", width, height,
			    meter.allocated_bytes_stopped(), render.allocated_bytes_stopped(),
			    async.allocated_bytes_stopped());
	}
	LatestMailbox<int> box;
	bool overwritten = false;
	CHECK(box.try_publish(
		      [](int &v) noexcept {
			      v = 42;
			      return true;
		      },
		      overwritten) &&
	      !overwritten);
	CHECK(!box.try_publish(
		[](int &v) noexcept {
			v = 99;
			return false;
		},
		overwritten));
	int result = 0;
	CHECK(box.consume([&](int v) noexcept { result = v; }) && result == 42);
	CHECK(!box.consume([](int) noexcept {}));
	return true;
}

// Deterministic allocator failure, no dependence on machine memory pressure.
struct TestFrameAllocate {
	static inline bool fail = false;
	std::unique_ptr<uint8_t[]> operator()(size_t bytes) const noexcept
	{
		if (std::exchange(fail, false))
			return {};
		return FrameAllocate{}(bytes);
	}
};

static bool geometry_failure()
{
	using Meter = CapturedFrameMeter<8, 8, TestFrameAllocate>;
	using Render = RenderedFrameProcessor<8, 8, TestFrameAllocate>;
	using Async = AsyncFrameProcessor<8, 8, TestFrameAllocate>;
	const auto t = Meter::Clock::time_point{};
	uint8_t small[4] = {10, 20, 30, 255}, large[16] = {};
	Meter meter;
	CHECK(meter.offer(small, 4, 1, 1, meter.generation(), t));
	TestFrameAllocate::fail = true;
	CHECK(!meter.offer(large, 8, 2, 2, meter.generation(), t));
	CHECK(!meter.offer(large, SIZE_MAX, 2, 2, meter.generation(), t));
	CHECK(meter.process_one() && meter.read(t).red == 10);
	Render render;
	CHECK(render.offer(small, 4, 1, 1, render.generation(), t));
	TestFrameAllocate::fail = true;
	CHECK(render.process_one());
	CHECK(!render.consume(1, 1, t, [](const auto &, const uint8_t *) noexcept {}));
	CHECK(render.completed() == 0);
	CHECK(render.offer(small, 4, 1, 1, render.generation(), t));
	CHECK(render.process_one());
	CHECK(render.consume(1, 1, t, [](const auto &, const uint8_t *) noexcept {}));
	Async async;
	CHECK(async.submit(small, 4, 1, 1, false, 100, 1, 1, t).kind == Async::Kind::Deferred);
	TestFrameAllocate::fail = true;
	CHECK(async.process_one()); // failed output: exact prior raw remains valid
	uint8_t next[4] = {50, 60, 70, 255};
	const auto raw = async.submit(next, 4, 1, 1, false, 100, 1, 2, t + 1ms);
	CHECK(raw.kind == Async::Kind::Raw && raw.timestamp == 1 && next[0] == 10);
	TestFrameAllocate::fail = true;
	CHECK(async.submit(large, 8, 2, 2, false, 100, 1, 3, t + 2ms).kind == Async::Kind::Bypass);
	CHECK(async.submit(large, SIZE_MAX, 2, 2, false, 100, 1, 4, t + 3ms).kind == Async::Kind::Bypass);
	CHECK(async.submit(large, 8, 2, 2, false, 100, 1, 5, t + 4ms).kind == Async::Kind::Deferred);
	CHECK(async.process_one());
	std::puts(
		"Geometry allocation failure: PASS (pending preserved, no invalid output, exact raw fallback, recovery)");
	return true;
}

static bool geometry_leased_resize()
{
	using Pipe = RenderedFrameProcessor<64, 64>;
	Pipe pipe;
	const auto t = Pipe::Clock::now();
	uint8_t small[4] = {10, 20, 30, 255};
	CHECK(pipe.offer(small, 4, 1, 1, pipe.generation(), t));
	std::atomic<bool> entered{false}, release{false}, intact{false};
	std::thread worker([&] {
		pipe.process_one([&](const auto &info, const uint8_t *in, uint8_t *out) noexcept {
			entered.store(true, std::memory_order_release);
			while (!release.load(std::memory_order_acquire))
				std::this_thread::yield();
			intact = info.width == 1 && info.height == 1 && in[0] == 10 && in[3] == 255;
			std::memcpy(out, in, 4);
			return true;
		});
	});
	const auto deadline = Pipe::Clock::now() + 2s;
	while (!entered.load(std::memory_order_acquire) && Pipe::Clock::now() < deadline)
		std::this_thread::yield();
	bool ok = entered.load();
	pipe.invalidate();
	for (uint32_t w = 2; w <= 64 && ok; ++w) {
		std::vector<uint8_t> bytes(size_t(w) * w * 4, static_cast<uint8_t>(w));
		ok = pipe.offer(bytes.data(), w * 4, w, w, pipe.generation(), t);
	}
	release.store(true, std::memory_order_release);
	worker.join();
	CHECK(ok && intact.load());
	CHECK(!pipe.consume(1, 1, t, [](const auto &, const uint8_t *) noexcept {}));
	CHECK(pipe.process_one());
	CHECK(pipe.consume(64, 64, t, [](const auto &, const uint8_t *) noexcept {}));
	std::puts("Geometry resize during lease: PASS");
	return true;
}

static bool worker_state()
{
	GenerationToken epoch;
	const auto old = epoch.capture();
	CHECK(epoch.is_current(old));
	const auto next = epoch.advance();
	CHECK(next != old && !epoch.is_current(old) && epoch.is_current(next));
	CHECK(!epoch.advance_if_current(old));
	CHECK(epoch.is_current(next));
	CHECK(epoch.advance_if_current(next) == next + 1);
	CHECK(epoch.is_current(next + 1));
	RetryBudget retry(2);
	CHECK(retry.take_retry() == 250ms);
	retry.on_fault();
	CHECK(retry.take_retry() == 500ms);
	retry.on_success();
	retry.on_fault();
	CHECK(retry.take_retry() == 1000ms && !retry.take_retry());
	retry.on_success();
	CHECK(!retry.take_retry());
	retry.on_success();
	CHECK(retry.take_retry() == 250ms);
	WorkerHealth health;
	using State = WorkerHealth::State;
	const auto start = WorkerHealth::Clock::time_point{};
	CHECK(health.state(start, 100ms) == State::Waiting && !health.age(start));
	CHECK(health.record(true, start, 4ms));
	CHECK(health.state(start + 99ms, 100ms) == State::Recent);
	CHECK(health.state(start + 100ms, 100ms) == State::Stale);
	CHECK(health.age(start + 100ms) == 100ms);
	CHECK(health.record(false, start + 101ms, 2ms) && health.state(start + 102ms, 100ms) == State::Error);
	CHECK(!health.record(true, start + 50ms, 1ms));
	CHECK(health.successes() == 1 && health.failures() == 1);
	CHECK(health.record(true, start + 103ms, 3ms));
	CHECK(health.state(start + 104ms, 100ms) == State::Recent && health.successes() == 2);
	return true;
}

static bool audio_analysis()
{
	using Meter = AudioBlockAnalysis;
	auto meter = std::make_unique<Meter>();
	const auto start = Meter::Clock::time_point{};
	float left[4] = {0.5f, -0.5f, 0.5f, -0.5f}, right[4] = {0.25f, -0.25f, 0.25f, -0.25f};
	const float *planes[] = {left, right};
	CHECK(!meter->read(start).available);
	CHECK(meter->offer(planes, 2, 4, start));
	CHECK(meter->offer(planes, 2, 4, start + 1ms));
	CHECK(meter->superseded() == 1);
	CHECK(meter->process_one());
	auto result = meter->read(start + 2ms);
	CHECK(result.available && result.sequence == 2 && result.frames == 4 && result.channels == 2);
	CHECK(std::abs(result.rms - std::sqrt(0.15625)) < 1e-9 && result.peak == 0.5);
	CHECK(!meter->process_one());
	CHECK(!meter->read(start + 501ms).available);
	CHECK(meter->offer(planes, 2, 4, start + 600ms));
	meter->invalidate();
	CHECK(meter->process_one() && !meter->read(start + 601ms).available);
	meter->set_enabled(false);
	CHECK(!meter->offer(planes, 2, 4, start + 602ms));
	meter->set_enabled(true);
	CHECK(!meter->offer(planes, 2, Meter::max_frames + 1, start + 603ms));
	CHECK(!meter->offer(planes, 0, 4, start + 604ms));
	CHECK(meter->rejected() == 2);
	left[0] = std::numeric_limits<float>::quiet_NaN();
	left[1] = std::numeric_limits<float>::infinity();
	CHECK(meter->offer(planes, 2, 4, start + 605ms));
	CHECK(meter->process_one());
	result = meter->read(start + 606ms);
	CHECK(result.available && result.invalid_samples == 2 && result.peak == 0.5);
	CHECK(std::abs(result.rms - std::sqrt(0.75 / 6.0)) < 1e-9);
	std::fill_n(left, 4, std::numeric_limits<float>::quiet_NaN());
	std::fill_n(right, 4, std::numeric_limits<float>::infinity());
	CHECK(meter->offer(planes, 2, 4, start + 607ms) && meter->process_one());
	result = meter->read(start + 608ms);
	CHECK(!result.available && result.invalid_samples == 8);
	std::puts("Audio block analysis: PASS (owned latest block, epoch, finite metrics, overflow and age)");
	return true;
}

static bool async_frame_processing()
{
	using Pipe = AsyncFrameProcessor<8, 8>;
	Pipe pipe;
	uint8_t first[12] = {100, 50, 20, 128, 0, 100, 200, 255, 77, 77, 77, 77};
	uint8_t second[12] = {20, 40, 60, 255, 80, 100, 120, 255, 88, 88, 88, 88};
	const auto t = Pipe::Clock::time_point{};
	auto result = pipe.submit(first, 12, 2, 1, false, 100, 1, 10, t);
	CHECK(result.kind == Pipe::Kind::Deferred);
	CHECK(first[0] == 100 && first[8] == 77);
	CHECK(pipe.process_one());
	result = pipe.submit(second, 12, 2, 1, false, 100, 1, 20, t + 10ms);
	CHECK(result.kind == Pipe::Kind::Processed && result.timestamp == 10);
	CHECK(second[0] == 62 && second[1] == 62 && second[2] == 62 && second[3] == 128);
	CHECK(second[4] == 81 && second[5] == 81 && second[6] == 81 && second[7] == 255 && second[8] == 88);
	uint8_t third[12] = {9, 8, 7, 6, 5, 4, 3, 2, 99, 99, 99, 99};
	// Forced missed worker deadline: output exact prior raw frame.
	result = pipe.submit(third, 12, 2, 1, false, 100, 1, 30, t + 20ms);
	CHECK(result.kind == Pipe::Kind::Raw && result.timestamp == 20);
	CHECK(third[0] == 20 && third[1] == 40 && third[2] == 60 && third[8] == 99);
	CHECK(pipe.process_one()); // newest only
	uint8_t next[8] = {255, 0, 0, 255, 0, 0, 255, 255};
	result = pipe.submit(next, 8, 2, 1, false, 100, 2, 40, t + 30ms);
	CHECK(result.kind == Pipe::Kind::Deferred); // new epoch, no old pixels
	CHECK(pipe.process_one());
	uint8_t bgra[8] = {200, 100, 0, 128, 10, 20, 30, 255};
	result = pipe.submit(bgra, 8, 2, 1, true, 100, 3, 50, t + 40ms);
	CHECK(result.kind == Pipe::Kind::Deferred);
	CHECK(pipe.process_one());
	uint8_t dest[8] = {};
	result = pipe.submit(dest, 8, 2, 1, true, 100, 3, 60, t + 50ms);
	CHECK(result.kind == Pipe::Kind::Processed && result.timestamp == 50);
	CHECK(dest[0] == 81 && dest[1] == 81 && dest[2] == 81 && dest[3] == 128);
	CHECK(pipe.submit(dest, 4, 2, 1, true, 100, 3, 70, t + 60ms).kind == Pipe::Kind::Bypass);
	CHECK(pipe.submit(dest, 8, 2, 1, true, 0, 3, 80, t + 70ms).kind == Pipe::Kind::Bypass);
	CHECK(pipe.submit(dest, 8, 2, 1, true, 100, 3, 90, t + 80ms).kind == Pipe::Kind::Deferred);
	CHECK(pipe.process_one());
	CHECK(pipe.submit(dest, 8, 2, 1, true, 100, 3, 100, t + 600ms).kind == Pipe::Kind::Deferred);
	std::puts("Async frame processing: PASS (exact timestamp, stride, alpha, miss fallback, epoch, stale)");
	return true;
}

static bool native_yuv()
{
	using Pipe = AsyncFrameProcessor<8, 8>;
	using Format = Pipe::Format;
	struct Case {
		Format format;
		unsigned planes;
		unsigned row[3], rows[3];
	};
	const Case cases[] = {
		{Format::I420, 3, {4, 2, 2}, {4, 2, 2}}, {Format::NV12, 2, {4, 4, 0}, {4, 2, 0}},
		{Format::I422, 3, {4, 2, 2}, {4, 4, 4}}, {Format::I444, 3, {4, 4, 4}, {4, 4, 4}},
		{Format::YUY2, 1, {8, 0, 0}, {4, 0, 0}}, {Format::YVYU, 1, {8, 0, 0}, {4, 0, 0}},
		{Format::UYVY, 1, {8, 0, 0}, {4, 0, 0}},
	};
	const auto t = Pipe::Clock::time_point{};
	for (const auto &c : cases) {
		Pipe pipe;
		uint8_t first[3][48], second[3][48], third[3][48];
		uint8_t *a[] = {first[0], first[1], first[2]}, *b[] = {second[0], second[1], second[2]},
			*d[] = {third[0], third[1], third[2]};
		size_t pitch[] = {12, 11, 10};
		memset(first, 77, sizeof(first));
		memset(second, 88, sizeof(second));
		memset(third, 99, sizeof(third));
		size_t payload = 0;
		for (unsigned p = 0; p < c.planes; ++p) {
			payload += c.row[p] * c.rows[p];
			for (unsigned y = 0; y < c.rows[p]; ++y)
				for (unsigned x = 0; x < c.row[p]; ++x) {
					first[p][y * pitch[p] + x] = uint8_t(16 + 19 * p + 11 * y + 7 * x);
					second[p][y * pitch[p] + x] = uint8_t(230 - 13 * p - 5 * y - 9 * x);
				}
		}
		const auto submit = [&](uint8_t *(&planes)[3], uint32_t strength, uint64_t ts) {
			return pipe.submit_planes(planes, pitch, 4, 4, c.format, strength, 1, ts,
						  t + std::chrono::milliseconds(ts));
		};
		CHECK(submit(a, 50, 1).kind == Pipe::Kind::Deferred);
		CHECK(pipe.process_one());
		const auto r = submit(b, 50, 2);
		CHECK(r.kind == Pipe::Kind::Processed && r.timestamp == 1);
		for (unsigned p = 0; p < c.planes; ++p)
			for (unsigned y = 0; y < c.rows[p]; ++y) {
				for (unsigned x = 0; x < c.row[p]; ++x) {
					const bool chroma =
						c.planes > 1 ? p > 0 : ((x % 2) == (c.format == Format::UYVY ? 0 : 1));
					const unsigned original = first[p][y * pitch[p] + x];
					CHECK(second[p][y * pitch[p] + x] ==
					      (chroma ? (original + 129) / 2 : original));
				}
				for (unsigned x = c.row[p]; x < pitch[p]; ++x)
					CHECK(second[p][y * pitch[p] + x] == 88);
			}
		const auto miss = submit(d, 50, 3);
		CHECK(miss.kind == Pipe::Kind::Raw && miss.timestamp == 2);
		for (unsigned p = 0; p < c.planes; ++p)
			for (unsigned y = 0; y < c.rows[p]; ++y) {
				for (unsigned x = 0; x < c.row[p]; ++x)
					CHECK(third[p][y * pitch[p] + x] == 230 - 13 * p - 5 * y - 9 * x);
				for (unsigned x = c.row[p]; x < pitch[p]; ++x)
					CHECK(third[p][y * pitch[p] + x] == 99);
			}
		// Warm all slots. Native payload is not inflated to RGBA.
		for (unsigned i = 4; i < 16; ++i) {
			CHECK(submit(a, 100, i).kind != Pipe::Kind::Bypass);
			CHECK(pipe.process_one());
		}
		CHECK(pipe.allocated_bytes_stopped() == 7 * payload);
		if (c.planes > 1) {
			auto *saved = a[1];
			a[1] = nullptr;
			CHECK(submit(a, 100, 16).kind == Pipe::Kind::Bypass);
			a[1] = saved;
		}
		pitch[0] = 1;
		CHECK(submit(a, 100, 17).kind == Pipe::Kind::Bypass);
		pitch[0] = 12;
		CHECK(pipe.submit_planes(a, pitch, 4, 4, c.format, 0, 1, 18, t).kind == Pipe::Kind::Bypass);
	}
	Pipe pipe;
	uint8_t pixels[64]{}, chroma[32]{};
	uint8_t *planes[] = {pixels, chroma, chroma};
	size_t stride[] = {8, 8, 8};
	CHECK(pipe.submit_planes(planes, stride, 3, 4, Format::NV12, 100, 1, 1, t).kind == Pipe::Kind::Bypass);
	CHECK(pipe.submit_planes(planes, stride, 4, 3, Format::I420, 100, 1, 1, t).kind == Pipe::Kind::Bypass);
	CHECK(pipe.submit_planes(planes, stride, 3, 4, Format::YUY2, 100, 1, 1, t).kind == Pipe::Kind::Bypass);
	CHECK(pipe.submit_planes(planes, stride, 4, 4, static_cast<Format>(255), 100, 1, 1, t).kind ==
	      Pipe::Kind::Bypass);
	uint8_t *short_planes[] = {pixels};
	const size_t short_stride[] = {8};
	CHECK(pipe.submit_planes(short_planes, stride, 4, 4, Format::I420, 100, 1, 1, t).kind == Pipe::Kind::Bypass);
	CHECK(pipe.submit_planes(planes, short_stride, 4, 4, Format::NV12, 100, 1, 1, t).kind == Pipe::Kind::Bypass);
	// Format change despite identical packed size: old planar output
	// must not be interpreted as semiplanar chroma.
	uint8_t u[8] = {}, v[8] = {};
	uint8_t *separate[] = {pixels, u, v};
	CHECK(pipe.submit_planes(separate, stride, 4, 2, Format::I420, 100, 1, 1, t).kind == Pipe::Kind::Deferred);
	CHECK(pipe.process_one());
	CHECK(pipe.submit_planes(separate, stride, 4, 2, Format::NV12, 100, 1, 2, t + 1ms).kind ==
	      Pipe::Kind::Deferred);
	CHECK(pipe.process_one());
	CHECK(pipe.submit_planes(separate, stride, 4, 2, Format::NV12, 100, 1, 3, t + 2ms).kind ==
	      Pipe::Kind::Processed);
	CHECK(u[0] == 128 && u[1] == 128 && u[2] == 128 && u[3] == 128);
	std::puts("Native YUV: PASS (7 layouts, chroma, luma, padding, exact fallback, bounds, fitted slots)");
	return true;
}

static bool async_frame_concurrent()
{
	using Pipe = AsyncFrameProcessor<8, 8>;
	Pipe pipe;
	std::atomic<bool> stop{false};
	std::atomic<unsigned> completed{0};
	std::thread worker([&] {
		while (!stop.load(std::memory_order_acquire)) {
			if (pipe.process_one())
				completed.fetch_add(1, std::memory_order_relaxed);
			else
				std::this_thread::yield();
		}
	});
	bool ok = true;
	auto t = Pipe::Clock::now();
	uint8_t old[4]{};
	constexpr uint64_t count = 10000;
	unsigned processed = 0, raw = 0;
	for (uint64_t i = 1; i <= count && ok; ++i) {
		uint8_t pixel[8] = {static_cast<uint8_t>(i),
				    static_cast<uint8_t>(i >> 2),
				    static_cast<uint8_t>(i >> 4),
				    static_cast<uint8_t>(i >> 1),
				    77,
				    77,
				    77,
				    77};
		uint8_t original[4];
		std::memcpy(original, pixel, 4);
		const uint64_t epoch = i / 97;
		const auto result = pipe.submit(pixel, 8, 1, 1, false, 100, epoch, i, t);
		if (i == 1 || i % 97 == 0) {
			ok = result.kind == Pipe::Kind::Deferred;
		} else {
			ok = result.timestamp == i - 1 && pixel[3] == old[3];
			if (result.kind == Pipe::Kind::Processed) {
				const unsigned gray = (77u * old[0] + 150u * old[1] + 29u * old[2] + 128u) / 256u;
				ok = ok && pixel[0] == gray && pixel[1] == gray && pixel[2] == gray;
				++processed;
			} else if (result.kind == Pipe::Kind::Raw) {
				ok = ok && std::memcmp(pixel, old, 4) == 0;
				++raw;
			} else {
				ok = false;
			}
		}
		ok = ok && pixel[4] == 77 && pixel[7] == 77;
		std::memcpy(old, original, 4);
		if (i % 16 == 0)
			std::this_thread::yield();
	}
	stop.store(true, std::memory_order_release);
	worker.join();
	CHECK(ok && processed + raw > 9000);
	std::printf("Async concurrent frames: PASS (%u processed, %u fallback, %u worker completions)\n", processed,
		    raw, completed.load());
	return true;
}

static bool captured_frame_meter()
{
	using Meter = CapturedFrameMeter<8, 8>;
	auto meter = std::make_unique<Meter>();
	const auto t = Meter::Clock::time_point{};
	const auto epoch = meter->generation();
	uint8_t pixels[24] = {100, 50, 20, 255, 50, 100, 200, 128, 99, 99, 99, 99,
			      0,   10, 20, 255, 10, 20,  30,  0,   88, 88, 88, 88};
	CHECK(!meter->read(t).available);
	CHECK(!meter->offer(pixels, 7, 2, 2, epoch, t));
	CHECK(!meter->offer(pixels, 12, 9, 2, epoch, t));
	CHECK(meter->offer(pixels, 12, 2, 2, epoch, t));
	CHECK(meter->offer(pixels, 12, 2, 2, epoch, t + 1ms));
	CHECK(meter->superseded() == 1 && meter->rejected() == 2);
	std::memset(pixels, 0, sizeof(pixels)); // mapped bytes may no longer exist
	CHECK(meter->process_one());
	auto r = meter->read(t + 10ms);
	CHECK(r.available && r.width == 2 && r.height == 2 && r.sequence == 2 && r.age_ms == 9);
	CHECK(std::abs(r.red - 40.0) < 1e-9 && std::abs(r.green - 45.0) < 1e-9);
	CHECK(std::abs(r.blue - 67.5) < 1e-9 && std::abs(r.alpha - 159.5) < 1e-9);
	CHECK(!meter->read(t + 1501ms).available);
	CHECK(meter->offer(pixels, 12, 2, 2, epoch, t + 1502ms));
	meter->invalidate();
	CHECK(meter->process_one() && !meter->read(t + 1503ms).available);
	CHECK(!meter->offer(pixels, 12, 2, 2, epoch, t + 1504ms));
	CHECK(meter->offer(pixels, 12, 2, 2, meter->generation(), t + 1505ms));
	CHECK(meter->process_one() && meter->read(t + 1506ms).available);
	std::puts("Captured frame meter: PASS (owned stride-aware bytes, supersession, retired epoch, age)");
	return true;
}

static bool compact_output()
{
	using Pipe = RenderedFrameProcessor<8, 8>;
	Pipe pipe;
	const auto t = Pipe::Clock::now();
	uint8_t input[] = {100, 50, 20, 128, 0, 0, 0, 0};
	CHECK(!pipe.offer(input, 8, 2, 1, pipe.generation(), t, 0, 0, 3));
	for (unsigned i = 0; i < 8; ++i) {
		CHECK(pipe.offer(input, 8, 2, 1, pipe.generation(), t, 0, 0, 2));
		CHECK(pipe.process_one([](const auto &info, const uint8_t *in, uint8_t *out) noexcept {
			if (info.output_bpp != 2)
				return false;
			out[0] = 40;
			out[1] = in[3];
			out[2] = 0;
			out[3] = in[7];
			return true;
		}));
		bool ok = false;
		CHECK(pipe.consume(2, 1, t, [&](const auto &info, const uint8_t *out) noexcept {
			ok = info.output_bpp == 2 && out[0] == 40 && out[1] == 128 && out[2] == 0 && out[3] == 0;
		}));
		CHECK(ok);
	}
	CHECK(pipe.allocated_bytes_stopped() == 36);
	CHECK(pipe.offer(input, 8, 2, 1, pipe.generation(), t, 0, 0, 2));
	CHECK(pipe.process_one()); // default grayscale requires RGBA
	CHECK(!pipe.consume(2, 1, t, [](const auto &, const uint8_t *) noexcept {}));
	CHECK(pipe.offer(input, 8, 2, 1, pipe.generation(), t, 0, 0, 2));
	CHECK(pipe.process_one([](const auto &, const uint8_t *, uint8_t *out) noexcept {
		out[0] = 1;
		return true;
	}));
	pipe.invalidate();
	CHECK(!pipe.consume(2, 1, t, [](const auto &, const uint8_t *) noexcept {}));
	CHECK(pipe.offer(input, 8, 2, 1, pipe.generation(), t));
	CHECK(pipe.process_one());
	CHECK(pipe.consume(2, 1, t, [](const auto &, const uint8_t *) noexcept {}));
	std::puts("Compact output mailbox: PASS");
	return true;
}

static bool rendered_frame_processor()
{
	using Pipe = RenderedFrameProcessor<8, 8>;
	Pipe pipe;
	const auto t = Pipe::Clock::time_point{};
	const auto epoch = pipe.generation();
	uint8_t a[12] = {100, 50, 20, 128, 0, 100, 200, 255, 99, 99, 99, 99};
	uint8_t b[12] = {20, 40, 60, 255, 255, 0, 0, 128, 88, 88, 88, 88};
	CHECK(!pipe.offer(a, 7, 2, 1, epoch, t));
	CHECK(!pipe.offer(a, 12, 9, 1, epoch, t));
	CHECK(pipe.offer(a, 12, 2, 1, epoch, t));
	CHECK(pipe.offer(b, 12, 2, 1, epoch, t + 10ms));
	CHECK(pipe.superseded() == 1);
	std::memset(b, 0, sizeof(b));
	CHECK(pipe.process_one());
	bool valid = false;
	CHECK(pipe.consume(2, 1, t + 20ms, [&](const auto &info, const uint8_t *p) noexcept {
		valid = info.sequence == 2 && info.captured == t + 10ms && p[0] == 36 && p[1] == 36 && p[2] == 36 &&
			p[3] == 255 && p[4] == 77 && p[5] == 77 && p[6] == 77 && p[7] == 128;
	}));
	CHECK(valid);
	CHECK(!pipe.consume(2, 1, t + 20ms, [](const auto &, const uint8_t *) noexcept {}));
	CHECK(pipe.offer(a, 12, 2, 1, epoch, t + 30ms));
	CHECK(pipe.process_one());
	CHECK(!pipe.consume(2, 1, t + 400ms, [](const auto &, const uint8_t *) noexcept {}));
	CHECK(pipe.offer(a, 12, 2, 1, epoch, t + 410ms));
	CHECK(pipe.process_one());
	pipe.invalidate();
	CHECK(!pipe.consume(2, 1, t + 420ms, [](const auto &, const uint8_t *) noexcept {}));
	CHECK(!pipe.offer(a, 12, 2, 1, epoch, t + 430ms));
	CHECK(pipe.offer(a, 12, 2, 1, pipe.generation(), t + 430ms));
	CHECK(pipe.process_one());
	CHECK(!pipe.consume(1, 2, t + 440ms, [](const auto &, const uint8_t *) noexcept {}));
	CHECK(pipe.offer(a, 12, 2, 1, pipe.generation(), t + 450ms));
	CHECK(pipe.process_one());
	CHECK(pipe.consume(2, 1, t + 460ms, [](const auto &, const uint8_t *) noexcept {}));
	// An unread output can be replaced. The graphics consumer must check
	// the returned tag again after a control transition during upload.
	CHECK(pipe.offer(a, 12, 2, 1, pipe.generation(), t + 470ms));
	CHECK(pipe.process_one());
	CHECK(pipe.offer(a, 12, 2, 1, pipe.generation(), t + 480ms));
	CHECK(pipe.process_one() && pipe.replaced() == 1);
	bool retired = false;
	CHECK(pipe.consume(2, 1, t + 490ms, [&](const auto &info, const uint8_t *) noexcept {
		pipe.invalidate();
		retired = !pipe.fresh(info, 2, 1, t + 490ms);
	}));
	CHECK(retired);
	CHECK(pipe.offer(a, 12, 2, 1, pipe.generation(), t + 500ms));
	CHECK(pipe.process_one([](const auto &, const uint8_t *, uint8_t *out) noexcept {
		out[0] = 42; // partial failure must never publish pixels
		return false;
	}));
	CHECK(!pipe.consume(2, 1, t + 510ms, [](const auto &, const uint8_t *) noexcept {}));
	// Sample and source geometry travel together through the worker.
	CHECK(!pipe.offer(a, 12, 2, 1, pipe.generation(), t, 1, 1));
	CHECK(!pipe.offer(a, 12, 2, 1, pipe.generation(), t, 4, 0));
	CHECK(!pipe.offer(a, 12, 2, 1, pipe.generation(), t, 9, 8));
	CHECK(pipe.offer(a, 12, 2, 1, pipe.generation(), t, 8, 4));
	CHECK(pipe.process_one());
	bool geometry = false;
	CHECK(pipe.consume(2, 1, t, [&](const auto &info, const uint8_t *) noexcept {
		geometry = info.width == 2 && info.height == 1 && info.source_width == 8 && info.source_height == 4;
	}));
	CHECK(geometry);
	std::puts("Rendered frame processor: PASS (owned pixels, supersession, stale/epoch/geometry rejection)");
	return true;
}

static bool pixel_preprocessing()
{
	using namespace pixels;
	const uint8_t grid[] = {255, 0, 0, 7, 0, 255, 0, 8, 99, 99, 99, 99, 0, 0, 255, 9, 255, 255, 255, 10};
	uint8_t rgb[8] = {99, 99, 99, 99, 99, 99, 99, 99};
	CHECK(resize_rgb({grid, sizeof(grid), 2, 2, 12, false}, {rgb, 8, 1, 1, 8}));
	CHECK(rgb[0] == 128 && rgb[1] == 128 && rgb[2] == 128 && rgb[3] == 99 && rgb[7] == 99);
	const Norm norm{{1.0f / 255, 0.017f, -0.005f}, {-1, 0.2f, 1}};
	for (auto shape : {std::array<uint32_t, 4>{1, 1, 19, 13},
			   {19, 13, 19, 13},
			   {31, 17, 9, 8},
			   {17, 19, 35, 21},
			   {1920, 1080, 224, 224},
			   {1920, 1080, 640, 360},
			   {1080, 1920, 224, 224},
			   {17, 19, 1080, 1920}}) {
		const auto sw = shape[0], sh = shape[1], dw = shape[2], dh = shape[3];
		const size_t stride = sw * 4 + 5, count = size_t(dw) * dh * 3, out_stride = dw * 3 + 7;
		std::vector<uint8_t> input((sh - 1) * stride + sw * 4 + 1), a((dh - 1) * out_stride + dw * 3 + 1, 99),
			b(a);
		std::vector<float> ref(count + 1, 77), result(ref);
		uint32_t seed = 17;
		for (auto &byte : input) {
			seed = seed * 1664525u + 1013904223u;
			byte = static_cast<uint8_t>(seed >> 24);
		}
		for (bool bgra : {false, true}) {
			const ImageView src{input.data() + 1, input.size() - 1, sw, sh, stride, bgra};
			CHECK(reference_resize_rgb(src, {a.data(), a.size(), dw, dh, out_stride}));
			CHECK(resize_rgb(src, {b.data(), b.size(), dw, dh, out_stride}));
			CHECK(a == b && a.back() == 99);
			CHECK(reference_tensor(src, {ref.data(), ref.size(), dw, dh}, norm));
			CHECK(tensor(src, {result.data(), result.size(), dw, dh}, norm));
			CHECK(ref == result && result.back() == 77);
			CHECK(!tensor(src, {result.data(), count - 1, dw, dh}, norm));
			CHECK(ref == result);
			CHECK(!resize_rgb(src, {b.data(), b.size(), dw, dh, 1}));
			CHECK(a == b);
		}
	}
	std::puts("Pixel preprocessing: PASS (strided RGB, half-pixel Q8, CHW normalization, bounds)");
	return true;
}

#ifdef STARTER_RUST_PIXELS
static bool rust_pixels()
{
	const auto backend = starter_pixels_backend_v1();
	CHECK(backend == 1 || backend == 2);
	// Direct C ABI verification, not the wrapper that can fall back.
	std::vector<uint8_t> input(1920 * 1080 * 4 + 1), expected(input.size()), actual(input.size());
	uint32_t seed = 121;
	for (auto &byte : input) {
		seed = seed * 1664525u + 1013904223u;
		byte = static_cast<uint8_t>(seed >> 24);
	}
	for (size_t count : {size_t(1), size_t(7), size_t(8), size_t(9), size_t(257), size_t(1920 * 1080)}) {
		const auto *src = input.data() + 1;
		uint64_t ref[4], result[4];
		pixels::reference_sums(src, count, ref);
		CHECK(starter_pixels_sums_v1(src, count * 4, result) == 1);
		CHECK(std::equal(ref, ref + 4, result));
		for (bool bgra : {false, true})
			for (uint32_t strength : {0u, 1u, 17u, 63u, 99u, 100u}) {
				pixels::reference_gray(src, expected.data() + 1, count, strength, bgra);
				CHECK(starter_pixels_gray_v1(src, count * 4, actual.data() + 1, count * 4, strength,
							     bgra) == 1);
				CHECK(std::equal(expected.data() + 1, expected.data() + 1 + count * 4,
						 actual.data() + 1));
			}
	}
	std::printf("Rust pixel ABI: PASS (%s, exact C++ parity)\n", backend == 2 ? "AVX2" : "scalar");
	return true;
}
#endif

static bool realtime_handoff()
{
	struct Packet {
		unsigned value;
		std::atomic<unsigned> &destroyed;
		std::atomic<bool> &wrong_lane;
		std::thread::id owner;
		~Packet()
		{
			if (std::this_thread::get_id() != owner)
				wrong_lane.store(true);
			++destroyed;
		}
	};
	std::atomic<unsigned> destroyed{0};
	std::atomic<bool> wrong_lane{false}, ok{true}, entered{false}, proceed{false}, done{false};
	const auto owner = std::this_thread::get_id();
	auto packet = [&](unsigned value) {
		return std::unique_ptr<Packet>(new Packet{value, destroyed, wrong_lane, owner});
	};
	constexpr unsigned total = 20000;
	{
		RealtimeHandoff<Packet> handoff;
		CHECK(!handoff.consume());
		handoff.publish(packet(1));
		std::thread reader([&] {
			auto *active = handoff.consume();
			if (!active || active->value != 1)
				ok = false;
			entered = true;
			while (!proceed.load())
				std::this_thread::yield();
			if (!active || active->value != 1)
				ok = false;
			unsigned last = 0;
			do {
				auto *value = handoff.consume();
				if (!value || value->value < last) {
					ok = false;
					break;
				}
				last = value->value;
			} while (!done.load() || last != total);
		});
		while (!entered.load())
			std::this_thread::yield();
		handoff.publish(packet(2));
		handoff.publish(packet(3));
		handoff.publish(nullptr); // HyperDSP-compatible: keep pending.
		if (destroyed != 1)
			ok = false;
		proceed = true;
		for (unsigned i = 4; i <= total; ++i)
			handoff.publish(packet(i));
		done = true;
		reader.join();
	}
	CHECK(ok && !wrong_lane && destroyed == total);
	{
		RealtimeHandoff<Packet, NullPublication::clear> handoff;
		handoff.publish(packet(1));
		CHECK(handoff.consume()->value == 1);
		handoff.publish(nullptr);
		CHECK(!handoff.consume());
		CHECK(destroyed == total); // callback must not retire by destruction.
		handoff.publish(packet(2));
		CHECK(destroyed == total + 1);
		CHECK(handoff.consume()->value == 2);
		handoff.publish(packet(3));
		handoff.publish(nullptr); // superseded pending packet is reclaimed.
		CHECK(!handoff.consume());
	}
	CHECK(!wrong_lane && destroyed == total + 3);
	std::puts("Realtime handoff: PASS (latest wins, null policies, lifetime and destruction lane)");
	return true;
}

static bool asset_worker()
{
	std::mutex gate;
	std::condition_variable cv;
	bool entered = false, release = false;
	std::atomic<int> decoded{0}, failures{0};
	AssetWorker<int, int, 2> worker([&](const int &request) -> std::optional<int> {
		++decoded;
		if (request == 1) {
			std::unique_lock<std::mutex> l(gate);
			entered = true;
			cv.notify_all();
			cv.wait(l, [&] { return release; });
		}
		if (request < 0) {
			++failures;
			return std::nullopt;
		}
		return request * 10;
	});
	worker.request(0, 1);
	{
		std::unique_lock<std::mutex> l(gate);
		if (!cv.wait_for(l, 2s, [&] { return entered; })) {
			release = true;
			cv.notify_all();
			return false;
		}
	}
	worker.request(0, 2);
	worker.request(0, 3);
	worker.request(1, 4);
	{
		std::lock_guard<std::mutex> l(gate);
		release = true;
	}
	cv.notify_all();
	auto await = [&](size_t slot, int expected) {
		const auto deadline = std::chrono::steady_clock::now() + 3s;
		while (std::chrono::steady_clock::now() < deadline) {
			if (auto result = worker.take(slot))
				return *result == expected;
			std::this_thread::sleep_for(1ms);
		}
		return false;
	};
	CHECK(await(0, 30));
	CHECK(await(1, 40));
	CHECK(decoded == 3);
	worker.request(0, -1);
	const auto deadline = std::chrono::steady_clock::now() + 3s;
	while (failures < 3 && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(1ms);
	CHECK(failures == 3);
	CHECK(!worker.take(0));
	worker.request(0, 5);
	CHECK(await(0, 50));
	worker.request(1, 6);
	worker.cancel(1);
	CHECK(!worker.take(1));
	worker.stop();
	CHECK(!worker.request(0, 7));
	CHECK(!worker.take(0));
	std::puts("Asset worker: PASS (latest wins, fair slots, bounded retries, cancellation, shutdown)");
	return true;
}

static bool property_models()
{
	auto next = [](uint32_t &seed) {
		seed = seed * 1664525u + 1013904223u;
		return seed;
	};

	const auto ring_model = [&](auto &queue) {
		const size_t capacity = queue.capacity();
		std::deque<uint32_t> model;
		std::vector<uint32_t> input(capacity), output(capacity + 1);
		uint32_t value = 1, seed = 0x51a7u;
		for (int step = 0; step < 4000; ++step) {
			const uint32_t roll = next(seed);
			const uint32_t op = (roll >> 24) % 4;
			const size_t want = (roll >> 16) % (capacity + 1);
			if (op == 0) {
				for (size_t i = 0; i < want; ++i)
					input[i] = value++;
				const size_t accepted = queue.write(input.data(), want);
				const size_t expected = std::min(want, capacity - model.size());
				CHECK(accepted == expected);
				for (size_t i = 0; i < accepted; ++i)
					model.push_back(input[i]);
			} else if (op == 1) {
				for (size_t i = 0; i < want; ++i)
					input[i] = value++;
				const bool accepted = queue.write_exact(input.data(), want);
				const bool expected = want && want <= capacity && model.size() + want <= capacity;
				CHECK(accepted == expected);
				if (accepted)
					for (size_t i = 0; i < want; ++i)
						model.push_back(input[i]);
			} else if (op == 2) {
				const size_t got = queue.read(output.data(), want);
				CHECK(got == std::min(want, model.size()));
				for (size_t i = 0; i < got; ++i) {
					CHECK(output[i] == model.front());
					model.pop_front();
				}
			} else if (model.empty() && (roll & 1)) {
				queue.reset_stopped();
			} else {
				CHECK(queue.discard_available() == model.size());
				model.clear();
			}
			CHECK(queue.available() == model.size());
		}
		const size_t remaining = queue.read(output.data(), capacity);
		CHECK(remaining == model.size());
		for (size_t i = 0; i < remaining; ++i) {
			CHECK(output[i] == model.front());
			model.pop_front();
		}
		CHECK(queue.available() == 0);
		return true;
	};
	SpscRing<uint32_t, 8> fixed_ring;
	DynamicSpscRing<uint32_t> dynamic_ring(5);
	CHECK(ring_model(fixed_ring));
	CHECK(ring_model(dynamic_ring));

	const auto planar_model = [&](PlanarSpsc<uint32_t> &queue) {
		const size_t capacity = queue.capacity(), channels = queue.channels();
		std::deque<std::vector<uint32_t>> model;
		std::vector<uint32_t> input(capacity * channels), output(capacity * channels);
		std::vector<const uint32_t *> src(channels);
		std::vector<uint32_t *> dst(channels);
		uint32_t value = 1, seed = 0x9e37u;
		for (int step = 0; step < 1500; ++step) {
			const uint32_t roll = next(seed);
			const uint32_t op = (roll >> 24) % 3;
			const size_t want = (roll >> 16) % (capacity + 1);
			if (op == 0) {
				for (size_t f = 0; f < want; ++f)
					for (size_t c = 0; c < channels; ++c)
						input[c * capacity + f] = value++;
				for (size_t c = 0; c < channels; ++c)
					src[c] = input.data() + c * capacity;
				const bool pushed = queue.push(src.data(), want);
				CHECK(pushed == (want && want <= capacity && model.size() + want <= capacity));
				if (pushed)
					for (size_t f = 0; f < want; ++f) {
						std::vector<uint32_t> frame(channels);
						for (size_t c = 0; c < channels; ++c)
							frame[c] = input[c * capacity + f];
						model.push_back(std::move(frame));
					}
			} else if (op == 1) {
				for (size_t c = 0; c < channels; ++c)
					dst[c] = output.data() + c * capacity;
				const bool popped = queue.pop(dst.data(), want);
				CHECK(popped == (want && want <= capacity && model.size() >= want));
				if (popped)
					for (size_t f = 0; f < want; ++f) {
						for (size_t c = 0; c < channels; ++c)
							CHECK(output[c * capacity + f] == model.front()[c]);
						model.pop_front();
					}
			} else {
				CHECK(queue.discard_available() == model.size());
				model.clear();
			}
			CHECK(queue.available() == model.size());
		}
		CHECK(queue.discard_available() == model.size() && queue.available() == 0);
		return true;
	};
	PlanarSpsc<uint32_t> planar_queue(5, 3);
	CHECK(planar_model(planar_queue));

	LatestMailbox<uint32_t> mailbox;
	bool pending = false;
	uint32_t latest = 0, counter = 1, seed = 0x73a1u;
	for (int step = 0; step < 2000; ++step) {
		const uint32_t roll = next(seed);
		const uint32_t op = (roll >> 24) % 4;
		if (op == 0) {
			const uint32_t candidate = counter++;
			bool superseded = false;
			CHECK(mailbox.try_publish(
				[candidate](uint32_t &v) noexcept {
					v = candidate;
					return true;
				},
				superseded));
			CHECK(superseded == pending);
			pending = true;
			latest = candidate;
		} else if (op == 1) {
			bool superseded = true;
			CHECK(!mailbox.try_publish(
				[](uint32_t &v) noexcept {
					v = 0xdeadbeefu;
					return false;
				},
				superseded));
			CHECK(!superseded);
		} else if (op == 2) {
			uint32_t seen = 0;
			const bool got = mailbox.consume([&seen](const uint32_t &v) noexcept { seen = v; });
			CHECK(got == pending);
			if (got) {
				CHECK(seen == latest);
				pending = false;
			}
		} else {
			const uint32_t candidate = counter++;
			const bool superseded = mailbox.publish([candidate](uint32_t &v) noexcept { v = candidate; });
			CHECK(superseded == pending);
			pending = true;
			latest = candidate;
		}
	}
	{
		uint32_t seen = 0;
		const bool got = mailbox.consume([&seen](const uint32_t &v) noexcept { seen = v; });
		CHECK(got == pending);
		if (got)
			CHECK(seen == latest);
	}

	constexpr size_t handoff_capacity = 4;
	constexpr uint64_t handoff_budget = 12;
	WeightedHandoff<uint32_t, handoff_capacity, handoff_budget> handoff([](uint32_t &v) { v = 0; });
	handoff.reset(7);
	struct Queued {
		uint32_t value;
		uint64_t weight;
	};
	std::deque<Queued> model_queue;
	uint64_t generation = 7, expected_weight = 0, expected_drops = 0;
	counter = 1;
	seed = 0x1f3du;
	for (int step = 0; step < 1500; ++step) {
		const uint32_t roll = next(seed);
		const uint32_t op = (roll >> 24) % 6;
		if (op < 3) {
			const uint64_t weight = (roll >> 8) % (handoff_budget + 2);
			const uint32_t candidate = counter++;
			const bool expected = weight != 0 && weight <= handoff_budget;
			if (expected) {
				while (!model_queue.empty() && (model_queue.size() == handoff_capacity ||
								expected_weight > handoff_budget - weight)) {
					expected_weight -= model_queue.front().weight;
					model_queue.pop_front();
					++expected_drops;
				}
				model_queue.push_back({candidate, weight});
				expected_weight += weight;
			}
			const bool pushed = handoff.try_push(generation, weight,
							     [candidate](uint32_t &v) noexcept { v = candidate; });
			CHECK(pushed == expected);
		} else if (op == 3 && !model_queue.empty()) {
			uint32_t item = 0;
			CHECK(handoff.wait_take(item));
			CHECK(item == model_queue.front().value);
			expected_weight -= model_queue.front().weight;
			model_queue.pop_front();
		} else if (op == 4) {
			handoff.reset(++generation);
			model_queue.clear();
			expected_weight = 0;
		} else if (op == 5) {
			CHECK(!handoff.try_push(generation + 1, 1, [](uint32_t &v) noexcept { v = 0; }));
		}
		const auto health = handoff.health();
		CHECK(health.weight == expected_weight && health.overflow_drops == expected_drops);
	}
	while (!model_queue.empty()) {
		uint32_t item = 0;
		CHECK(handoff.wait_take(item));
		CHECK(item == model_queue.front().value);
		expected_weight -= model_queue.front().weight;
		model_queue.pop_front();
	}
	CHECK(handoff.health().weight == 0 && handoff.health().overflow_drops == expected_drops);

	RealtimeSnapshot<uint32_t> snapshot;
	bool has = false;
	latest = 0;
	counter = 1;
	seed = 0x2c4bu;
	for (int step = 0; step < 1200; ++step) {
		const uint32_t roll = next(seed);
		const uint32_t op = (roll >> 24) % 4;
		if (op == 0) {
			const uint32_t candidate = counter++;
			CHECK(snapshot.publish(candidate));
			has = true;
			latest = candidate;
		} else if (op == 1) {
			const bool accepted =
				snapshot.visit_if([&latest](const uint32_t &v) noexcept { return v == latest; });
			CHECK(accepted == has);
		} else if (op == 2) {
			CHECK(!snapshot.visit_if([](const uint32_t &) noexcept { return false; }));
		} else {
			uint32_t seen = 0;
			const bool got = snapshot.read(seen);
			CHECK(got == has);
			if (got)
				CHECK(seen == latest);
		}
		uint32_t observed = 0;
		const bool got = snapshot.read(observed);
		CHECK(got == has);
		if (got)
			CHECK(observed == latest);
	}
	std::puts("Runtime property models: PASS (ring, planar, mailbox, weighted handoff, snapshot)");
	return true;
}

int main()
{
#ifdef STARTER_RUST_PIXELS
	if (!rust_pixels())
		return 1;
#endif
	if (!perceptual_color() || !geometry_storage() || !geometry_failure() || !geometry_leased_resize() ||
	    !realtime_handoff() || !asset_worker() || !model_contract() || !ring() || !planar_ring() ||
	    !audio_epoch() || !snapshots() || !mailbox() || !shared_handoffs() || !worker_state() ||
	    !audio_analysis() || !async_frame_processing() || !native_yuv() || !async_frame_concurrent() ||
	    !captured_frame_meter() || !pixel_preprocessing() || !compact_output() || !rendered_frame_processor() ||
	    !property_models())
		return 1;
	std::puts(
		"Runtime primitives: PASS (FIFO, pinned snapshots, latest-frame lease, epoch, retry, monotonic health)");
	return 0;
}
