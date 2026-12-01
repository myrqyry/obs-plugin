#pragma once
#include "latest-mailbox.hpp"
#include "realtime-snapshot.hpp"
#include "worker-state.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace starter::runtime {
struct AudioBlockReading {
	AudioBlockReading() noexcept = default;
	bool available{};
	uint64_t generation{}, sequence{};
	uint32_t frames{}, channels{}, invalid_samples{};
	double rms{}, peak{};
	int64_t age_ms{-1};
	std::chrono::steady_clock::time_point captured{};
};

// A meter, not a recorder: it measures the newest accepted complete block,
// and never creates an audio-output dependency on worker progress.
class AudioBlockAnalysis {
public:
	using Clock = std::chrono::steady_clock;
	static constexpr uint32_t max_frames = 4096;
	static constexpr uint32_t max_channels = 8;
	static constexpr auto freshness = std::chrono::milliseconds(500);
	using Reading = AudioBlockReading;

private:
	struct Block {
		uint64_t generation{}, sequence{};
		uint32_t frames{}, channels{};
		Clock::time_point captured{};
		std::array<std::array<float, max_frames>, max_channels> samples{};
	};
	LatestMailbox<Block> pending_;
	RealtimeSnapshot<Reading> latest_;
	GenerationToken epoch_;
	std::atomic<bool> enabled_{true};
	std::atomic<uint64_t> superseded_{0}, rejected_{0};
	uint64_t sequence_ = 0; // Producer owned.
	static_assert(std::atomic<bool>::is_always_lock_free);
	static_assert(std::atomic<uint64_t>::is_always_lock_free);

public:
	// Control lane serialized by the host. Never reset mailbox storage
	// while a producer or consumer is active.
	void set_enabled(bool enabled) noexcept
	{
		enabled_.store(false, std::memory_order_release);
		epoch_.advance();
		enabled_.store(enabled, std::memory_order_release);
	}
	void invalidate() noexcept { epoch_.advance(); }
	bool enabled() const noexcept { return enabled_.load(std::memory_order_acquire); }
	uint64_t superseded() const noexcept { return superseded_.load(std::memory_order_relaxed); }
	uint64_t rejected() const noexcept { return rejected_.load(std::memory_order_relaxed); }

	// Only the serialized audio producer calls offer. All copied samples are
	// owned by the mailbox. No allocation, wait, logging or worker wake here.
	bool offer(const float *const *planes, uint32_t channels, uint32_t frames,
		   Clock::time_point captured) noexcept
	{
		const auto generation = epoch_.capture();
		if (!enabled())
			return false;
		if (!planes || !channels || channels > max_channels || !frames || frames > max_frames) {
			rejected_.fetch_add(1, std::memory_order_relaxed);
			return false;
		}
		for (uint32_t c = 0; c < channels; ++c)
			if (!planes[c]) {
				rejected_.fetch_add(1, std::memory_order_relaxed);
				return false;
			}
		const auto sequence = ++sequence_;
		if (pending_.publish([&](Block &block) noexcept {
			    block.generation = generation;
			    block.sequence = sequence;
			    block.captured = captured;
			    block.frames = frames;
			    block.channels = channels;
			    for (uint32_t c = 0; c < channels; ++c)
				    std::memcpy(block.samples[c].data(), planes[c], frames * sizeof(float));
		    }))
			superseded_.fetch_add(1, std::memory_order_relaxed);
		return true;
	}

	// Exactly one independent worker. Linear block RMS over finite samples;
	// no loudness weighting, true-peak oversampling or channel downmix.
	bool process_one() noexcept
	{
		return pending_.consume([&](const Block &block) noexcept {
			if (!epoch_.is_current(block.generation) || !enabled())
				return;
			Reading value;
			value.generation = block.generation;
			value.sequence = block.sequence;
			value.captured = block.captured;
			value.frames = block.frames;
			value.channels = block.channels;
			double squares = 0.0;
			uint32_t count = 0;
			for (uint32_t c = 0; c < block.channels; ++c)
				for (uint32_t i = 0; i < block.frames; ++i) {
					const double sample = block.samples[c][i];
					if (!std::isfinite(sample)) {
						++value.invalid_samples;
						continue;
					}
					value.peak = std::max(value.peak, std::abs(sample));
					squares += sample * sample;
					++count;
				}
			value.available = count != 0;
			value.rms = count ? std::sqrt(squares / count) : 0.0;
			// Final reader validates the epoch too. A concurrent invalidation
			// cannot turn this older publication into a fresh reading.
			if (epoch_.is_current(block.generation) && enabled())
				latest_.publish(value);
		});
	}

	// Multiple independent non-real-time readers. Missing/stale measurements
	// are never advertised as valid silence. Keep age/invalid count for
	// diagnostics, clear obsolete generation/disabled data entirely.
	Reading read(Clock::time_point now) noexcept
	{
		Reading result;
		if (!enabled() || !latest_.read(result) || !epoch_.is_current(result.generation) || !enabled())
			return {};
		if (now < result.captured)
			return {};
		result.age_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - result.captured).count();
		if (now - result.captured >= freshness)
			result.available = false;
		if (!result.available) {
			result.rms = 0.0;
			result.peak = 0.0;
		}
		return result;
	}
};
} // namespace starter::runtime
