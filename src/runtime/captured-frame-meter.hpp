#pragma once
#include "latest-mailbox.hpp"
#include "frame-storage.hpp"
#include "frame-geometry.hpp"
#include "pixel-kernels.hpp"
#include "realtime-snapshot.hpp"
#include "worker-state.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>

namespace starter::runtime {
struct CapturedFrameReading {
	CapturedFrameReading() noexcept = default;
	bool available{};
	uint64_t epoch{}, sequence{};
	uint32_t width{}, height{};
	double red{}, green{}, blue{}, alpha{};
	int64_t age_ms{-1};
	std::chrono::steady_clock::time_point captured{};
};

// One graphics-context producer, one worker, independent diagnostic readers.
// No graphics pointer escapes offer; no worker waits on the graphics lane.
template<uint32_t MaxWidth = frame_max_axis, uint32_t MaxHeight = frame_max_axis, class Allocate = FrameAllocate>
class CapturedFrameMeter {
public:
	using Clock = std::chrono::steady_clock;
	using Reading = CapturedFrameReading;
	static constexpr size_t capacity = frame_capacity<MaxWidth, MaxHeight>;
	static constexpr auto freshness = std::chrono::milliseconds(1500);

private:
	struct Frame {
		FrameStorage<capacity, Allocate> bytes;
		Reading info{};
	};
	LatestMailbox<Frame> input_;
	RealtimeSnapshot<Reading> result_;
	GenerationToken epoch_;
	uint64_t sequence_ = 0; // Producer owned
	std::atomic<uint64_t> superseded_{0}, rejected_{0};

public:
	// Observe only when neither producer nor consumer is executing.
	size_t allocated_bytes_stopped() const noexcept
	{
		const auto size = [](const Frame &f) noexcept {
			return f.bytes.size();
		};
		return input_.storage_bytes_stopped(size);
	}
	uint64_t generation() const noexcept { return epoch_.capture(); }
	void invalidate() noexcept { epoch_.advance(); }
	std::optional<uint64_t> invalidate_if_current(uint64_t expected) noexcept
	{
		return epoch_.advance_if_current(expected);
	}
	uint64_t superseded() const noexcept { return superseded_.load(std::memory_order_relaxed); }
	uint64_t rejected() const noexcept { return rejected_.load(std::memory_order_relaxed); }

	bool offer(const uint8_t *bytes, size_t stride, uint32_t width, uint32_t height, uint64_t epoch,
		   Clock::time_point captured) noexcept
	{
		const size_t row = size_t(width) * 4;
		if (!bytes || !valid_frame_geometry(width, height) || width > MaxWidth || height > MaxHeight ||
		    !valid_frame_stride(row, stride, height) || !epoch_.is_current(epoch)) {
			rejected_.fetch_add(1, std::memory_order_relaxed);
			return false;
		}
		const auto sequence = ++sequence_;
		bool superseded = false;
		if (!input_.try_publish(
			    [&](Frame &slot) noexcept {
				    if (!slot.bytes.fit(row * height))
					    return false;
				    slot.info = {};
				    slot.info.epoch = epoch;
				    slot.info.sequence = sequence;
				    slot.info.width = width;
				    slot.info.height = height;
				    slot.info.captured = captured;
				    for (uint32_t y = 0; y < height; ++y)
					    std::memcpy(slot.bytes.get() + y * row, bytes + y * stride, row);
				    return true;
			    },
			    superseded)) {
			rejected_.fetch_add(1, std::memory_order_relaxed);
			return false;
		}
		if (superseded)
			superseded_.fetch_add(1, std::memory_order_relaxed);
		return true;
	}
	bool process_one() noexcept
	{
		return input_.consume([&](const Frame &frame) noexcept {
			auto reading = frame.info;
			if (!epoch_.is_current(reading.epoch))
				return;
			const size_t count = size_t(reading.width) * reading.height;
			uint64_t sums[4]{};
			pixels::sums(frame.bytes.get(), count, sums);
			reading.red = double(sums[0]) / count;
			reading.green = double(sums[1]) / count;
			reading.blue = double(sums[2]) / count;
			reading.alpha = double(sums[3]) / count;
			reading.available = true;
			if (epoch_.is_current(reading.epoch))
				result_.publish(reading);
		});
	}
	Reading read(Clock::time_point now) noexcept
	{
		Reading r;
		if (!result_.read(r) || !epoch_.is_current(r.epoch) || now < r.captured)
			return {};
		r.age_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - r.captured).count();
		if (now - r.captured >= freshness) {
			r.available = false;
			r.red = r.green = r.blue = r.alpha = 0;
		}
		return r;
	}
};
} // namespace starter::runtime
