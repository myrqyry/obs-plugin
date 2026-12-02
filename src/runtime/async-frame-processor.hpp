#pragma once
#include "latest-mailbox.hpp"
#include "frame-storage.hpp"
#include "frame-geometry.hpp"
#include "native-video-layout.hpp"
#include "pixel-kernels.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>

namespace starter::runtime {
// One callback lane (submit/reset), one independent worker (process_one).
// Preserve exact frame identity using a one-frame owned raw fallback.
// No host pointers cross callbacks. Private slots allocate on first use
// or geometry change; stable geometry reuses each slot.
template<uint32_t MaxWidth = frame_max_axis, uint32_t MaxHeight = frame_max_axis, class Allocate = FrameAllocate>
class AsyncFrameProcessor {
public:
	using Format = NativeVideoFormat;
	using Clock = std::chrono::steady_clock;
	enum class Kind { Bypass, Deferred, Raw, Processed };
	struct Result {
		Kind kind;
		uint64_t timestamp;
	};
	static constexpr size_t capacity = frame_capacity<MaxWidth, MaxHeight>;
	static constexpr auto freshness = std::chrono::milliseconds(250);

private:
	struct Ticket {
		uint64_t sequence{}, epoch{}, timestamp{};
		uint32_t width{}, height{}, strength{};
		Format format{};
		Clock::time_point captured{};
	};
	struct Frame {
		FrameStorage<capacity, Allocate> bytes;
		Ticket ticket{};
	};
	LatestMailbox<Frame> input_, output_;
	Frame previous_;
	bool pending_ = false;
	uint64_t sequence_ = 0;
	static bool compatible(const Ticket &a, const Ticket &b) noexcept
	{
		return a.epoch == b.epoch && a.width == b.width && a.height == b.height && a.format == b.format &&
		       a.strength == b.strength && b.timestamp > a.timestamp &&
		       b.timestamp - a.timestamp <= 1000000000ULL && b.captured >= a.captured &&
		       b.captured - a.captured < freshness;
	}

public:
	// Observe only when neither producer nor consumer is executing.
	size_t allocated_bytes_stopped() const noexcept
	{
		const auto size = [](const Frame &f) noexcept {
			return f.bytes.size();
		};
		return input_.storage_bytes_stopped(size) + output_.storage_bytes_stopped(size) +
		       previous_.bytes.size();
	}
	void reset() noexcept { pending_ = false; }

	Result submit(uint8_t *bytes, size_t stride, uint32_t width, uint32_t height, bool bgra, uint32_t strength,
		      uint64_t epoch, uint64_t timestamp, Clock::time_point now) noexcept
	{
		uint8_t *planes[] = {bytes};
		const size_t strides[] = {stride};
		return submit_planes(planes, strides, width, height, bgra ? Format::BGRA : Format::RGBA, strength,
				     epoch, timestamp, now);
	}
	template<size_t N, size_t M>
	Result submit_planes(uint8_t *const (&planes)[N], const size_t (&strides)[M], uint32_t width, uint32_t height,
			     Format format, uint32_t strength, uint64_t epoch, uint64_t timestamp,
			     Clock::time_point now) noexcept
	{
		const auto layout = NativeVideoLayout::make(format, width, height);
		if (width > MaxWidth || height > MaxHeight || !layout.valid(planes, strides, N, M) || !strength ||
		    strength > 100) {
			reset();
			return {Kind::Bypass, timestamp};
		}
		const Ticket current{++sequence_, epoch, timestamp, width, height, strength, format, now};
		const size_t size = layout.bytes;
		if (!previous_.bytes.fit(size)) {
			reset();
			return {Kind::Bypass, timestamp};
		}
		bool superseded = false;
		if (!input_.try_publish(
			    [&](Frame &frame) noexcept {
				    if (!frame.bytes.fit(size))
					    return false;
				    frame.ticket = current;
				    layout.copy_from(frame.bytes.get(), planes, strides);
				    return true;
			    },
			    superseded)) {
			reset();
			return {Kind::Bypass, timestamp};
		}
		if (!pending_ || !compatible(previous_.ticket, current)) {
			layout.copy_from(previous_.bytes.get(), planes, strides);
			previous_.ticket = current;
			pending_ = true;
			return {Kind::Deferred, timestamp};
		}
		const auto old = previous_.ticket;
		bool processed = false;
		output_.consume([&](const Frame &frame) noexcept {
			if (frame.ticket.sequence != old.sequence || frame.ticket.epoch != old.epoch)
				return;
			layout.visit_rows(planes, strides, [&](uint8_t *dest, size_t offset, size_t n) noexcept {
				std::memcpy(previous_.bytes.get() + offset, dest, n);
				std::memcpy(dest, frame.bytes.get() + offset, n);
			});
			processed = true;
		});
		if (!processed)
			layout.visit_rows(planes, strides, [&](uint8_t *dest, size_t offset, size_t n) noexcept {
				std::swap_ranges(previous_.bytes.get() + offset, previous_.bytes.get() + offset + n,
						 dest);
			});
		previous_.ticket = current;
		return {processed ? Kind::Processed : Kind::Raw, old.timestamp};
	}

	bool process_one() noexcept
	{
		return input_.consume([&](const Frame &in) noexcept {
			output_.publish([&](Frame &out) noexcept {
				out.ticket = {};
				const auto &t = in.ticket;
				const auto layout = NativeVideoLayout::make(t.format, t.width, t.height);
				if (!out.bytes.fit(layout.bytes))
					return;
				out.ticket = t;
				if (t.format == Format::RGBA || t.format == Format::BGRA)
					pixels::gray(in.bytes.get(), out.bytes.get(), size_t(t.width) * t.height,
						     t.strength, t.format == Format::BGRA);
				else
					layout.desaturate_yuv(t.format, in.bytes.get(), out.bytes.get(), t.strength);
			});
		});
	}
};
} // namespace starter::runtime
