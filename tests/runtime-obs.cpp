// Real OBS source callback -> owned queue -> worker -> latest result and
// coherent telemetry. Test-only source; no registered production feature.
#include <obs.h>
#include <util/platform.h>
#include "runtime/spsc-ring.hpp"
#include "runtime/realtime-snapshot.hpp"
#include "runtime/latest-mailbox.hpp"
#include "runtime/worker-state.hpp"
#include "runtime/worker-wake.hpp"
#include "runtime/weak-audio-tap.hpp"
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

using namespace starter::runtime;
using namespace std::chrono_literals;

namespace {
struct Block {
	uint64_t sequence{}, generation{};
	std::array<float, 8> left{}, right{};
};
struct Observation {
	uint64_t accepted{}, stale{}, last{}, errors{}, successful{};
};
struct Result {
	uint64_t generation{}, sequence{};
	float first_left{}, first_right{};
};

class Handoff {
	SpscRing<Block, 4> queue_;
	GenerationToken generation_;
	RealtimeSnapshot<Observation> telemetry_;
	LatestMailbox<Result> result_;
	// Only the capture lane accesses these; the test drives it synchronously.
	uint64_t offered_ = 0, dropped_ = 0, bad_ = 0;
	std::mutex mutex_;
	std::condition_variable changed_;
	bool requested_ = false, finished_ = false, stop_ = false;
	std::thread thread_;

	void work()
	{
		Observation observation;
		WorkerHealth health;
		for (;;) {
			{
				std::unique_lock<std::mutex> lock(mutex_);
				changed_.wait(lock, [&] { return requested_ || stop_; });
				if (stop_)
					return;
				requested_ = false;
			}
			Block block;
			while (queue_.read(&block, 1)) {
				++observation.accepted;
				const float expected = static_cast<float>(block.sequence) / 16.0f;
				for (size_t i = 0; i < block.left.size(); ++i)
					if (block.left[i] != expected || block.right[i] != -expected)
						++observation.errors;
				if (!generation_.is_current(block.generation)) {
					++observation.stale;
					continue;
				}
				observation.last = block.sequence;
				health.record(true, WorkerHealth::Clock::now(), 0ms);
				observation.successful = health.successes();
				result_.publish([&](Result &r) noexcept {
					r = {block.generation, block.sequence, block.left[0], block.right[0]};
				});
			}
			if (!telemetry_.publish(observation))
				std::abort(); // No concurrent reader during this gated fixture.
			{
				std::lock_guard<std::mutex> lock(mutex_);
				finished_ = true;
			}
			changed_.notify_one();
		}
	}

public:
	Handoff() : thread_([this] { work(); }) {}
	~Handoff()
	{
		{
			std::lock_guard<std::mutex> lock(mutex_);
			stop_ = true;
		}
		changed_.notify_one();
		thread_.join();
	}

	static void capture(void *opaque, obs_source_t *, const struct audio_data *audio, bool) noexcept
	{
		auto &self = *static_cast<Handoff *>(opaque);
		Block block;
		block.sequence = ++self.offered_;
		block.generation = self.generation_.capture();
		if (!audio || audio->frames != block.left.size() || !audio->data[0] || !audio->data[1]) {
			++self.bad_;
			return;
		}
		std::memcpy(block.left.data(), audio->data[0], sizeof(block.left));
		std::memcpy(block.right.data(), audio->data[1], sizeof(block.right));
		if (!self.queue_.write_exact(&block, 1))
			++self.dropped_;
	}

	void invalidate() noexcept { generation_.advance(); }
	bool drain()
	{
		std::unique_lock<std::mutex> lock(mutex_);
		finished_ = false;
		requested_ = true;
		changed_.notify_one();
		return changed_.wait_for(lock, 5s, [&] { return finished_; });
	}
	bool check(uint64_t offered, uint64_t dropped, uint64_t accepted, uint64_t stale, uint64_t last,
		   uint64_t successes)
	{
		Observation observation;
		Result result;
		const bool read = telemetry_.read(observation);
		const bool got = result_.consume([&](const Result &value) noexcept { result = value; });
		const float expected = static_cast<float>(last) / 16.0f;
		return read && got && generation_.is_current(result.generation) && result.sequence == last &&
		       result.first_left == expected && result.first_right == -expected && offered_ == offered &&
		       dropped_ == dropped && bad_ == 0 && observation.accepted == accepted &&
		       observation.stale == stale && observation.last == last && observation.errors == 0 &&
		       observation.successful == successes && !result_.consume([](const Result &) noexcept {});
	}
};

const char *name(void *)
{
	return "Starter handoff fixture";
}
void *create(obs_data_t *, obs_source_t *source)
{
	return source;
}
void destroy(void *) {}

void send(obs_source_t *source, uint64_t sequence, uint64_t start)
{
	std::array<float, 8> left, right;
	left.fill(static_cast<float>(sequence) / 16.0f);
	right.fill(-left[0]);
	obs_source_audio audio{};
	audio.data[0] = reinterpret_cast<const uint8_t *>(left.data());
	audio.data[1] = reinterpret_cast<const uint8_t *>(right.data());
	audio.frames = static_cast<uint32_t>(left.size());
	audio.speakers = SPEAKERS_STEREO;
	audio.format = AUDIO_FORMAT_FLOAT_PLANAR;
	audio.samples_per_sec = 48000;
	audio.timestamp = start + (sequence - 1) * 166667;
	obs_source_output_audio(source, &audio);
	// Input memory expires at callback return; the worker must own its copy.
	left.fill(-99.0f);
	right.fill(99.0f);
}

bool exercise_wake()
{
	WorkerWake wake;
	// No worker yet: these publications must produce exactly one token.
	if (!wake.notify() || wake.notify())
		return false;
	std::atomic<unsigned> offered{0}, received{0}, wakes{0};
	std::thread worker([&] {
		while (wake.wait()) {
			const auto latest = offered.load(std::memory_order_acquire);
			wakes.fetch_add(1);
			received.store(latest, std::memory_order_release);
		}
	});
	auto deadline = std::chrono::steady_clock::now() + 2s;
	while (wakes.load() == 0 && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(1ms);
	std::this_thread::sleep_for(50ms);
	const bool idle = wakes.load() == 1;
	for (unsigned i = 1; i <= 20000; ++i) {
		offered.store(i, std::memory_order_release);
		wake.notify();
	}
	deadline = std::chrono::steady_clock::now() + 2s;
	while (received.load() != 20000 && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(1ms);
	const bool ok = idle && received.load() == 20000;
	wake.stop();
	worker.join();
	std::fprintf(stderr, "Worker wake: %s (coalescing, burst, idle, stop)\n", ok ? "PASS" : "FAIL");
	return ok;
}

bool weak_tap()
{
	auto *input = obs_source_create("starter-runtime-audio-fixture", "Weak tap fixture", nullptr, nullptr);
	if (!input)
		return false;
	std::atomic<unsigned> captures{0};
	WeakAudioTap tap;
	auto receive = [](void *p, obs_source_t *, const audio_data *, bool) {
		static_cast<std::atomic<unsigned> *>(p)->fetch_add(1);
	};
	bool ok = tap.attach(input, receive, &captures);
	ok = !tap.attach(input, receive, &captures) && ok;
	send(input, 1, os_gettime_ns());
	ok = captures.load() == 1 && !tap.removed() && ok;
	ok = tap.detach() && ok;
	send(input, 2, os_gettime_ns());
	ok = captures.load() == 1 && ok;
	ok = tap.attach(input, receive, &captures) && ok;
	obs_source_remove(input);
	std::fprintf(stderr, "remove observed=%d captures=%u\n", tap.removed(), captures.load());
	ok = tap.removed() && ok;
	ok = tap.detach() && ok;
	obs_source_release(input);
	obs_wait_for_destroy_queue();

	input = obs_source_create("starter-runtime-audio-fixture", "Weak destroy fixture", nullptr, nullptr);
	if (!input)
		return false;
	auto *weak = obs_source_get_weak_source(input);
	ok = tap.attach(input, receive, &captures) && ok;
	obs_source_release(input);
	obs_wait_for_destroy_queue();
	auto *strong = obs_weak_source_get_source(weak);
	ok = !strong && ok;
	if (strong)
		obs_source_release(strong);
	obs_weak_source_release(weak);
	const auto deadline = std::chrono::steady_clock::now() + 2s;
	while (!tap.detach() && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(1ms);
	ok = !tap.attached() && tap.removed() && ok;
	std::fprintf(stderr, "destroy observed=%d attached=%d captures=%u\n", tap.removed(), tap.attached(),
		     captures.load());
	std::fprintf(stderr, "Weak audio tap: %s (capture, detach, remove, non-owning destroy)\n",
		     ok ? "PASS" : "FAIL");
	return ok;
}

bool exercise()
{
	obs_audio_info audio{};
	audio.samples_per_sec = 48000;
	audio.speakers = SPEAKERS_STEREO;
	if (!obs_reset_audio(&audio))
		return false;
	obs_source_info info{};
	info.id = "starter-runtime-audio-fixture";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = name;
	info.create = create;
	info.destroy = destroy;
	obs_register_source(&info);
	auto *input = obs_source_create_private(info.id, "Starter runtime audio", nullptr);
	if (!input)
		return false;
	bool ok = false;
	{
		Handoff handoff;
		obs_source_add_audio_capture_callback(input, Handoff::capture, &handoff);
		const auto start = os_gettime_ns();
		// Worker is intentionally not draining; the fifth block must be dropped.
		for (uint64_t i = 1; i <= 5; ++i)
			send(input, i, start);
		ok = handoff.drain() && handoff.check(5, 1, 4, 0, 4, 4);
		// One queued block belongs to the retired generation; new work must win.
		send(input, 6, start);
		handoff.invalidate();
		send(input, 7, start);
		send(input, 8, start);
		ok = handoff.drain() && handoff.check(8, 1, 7, 1, 8, 6) && ok;
		obs_source_remove_audio_capture_callback(input, Handoff::capture, &handoff);
		// Handoff destructor wakes/stops/joins before OBS releases the source.
	}
	obs_source_release(input);
	return ok;
}
} // namespace

int main()
{
	if (!obs_startup("en-US", nullptr, nullptr))
		return 1;
	const bool ok = exercise_wake() && exercise() && weak_tap();
	obs_shutdown();
	std::fprintf(stderr, "Runtime OBS audio: %s (callback copy, overflow, stale epoch, latest result, shutdown)\n",
		     ok ? "PASS" : "FAIL");
	return ok ? 0 : 1;
}
