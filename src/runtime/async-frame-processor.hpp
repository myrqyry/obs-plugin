#pragma once
#include "latest-mailbox.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>

namespace starter::runtime {
// One callback lane (submit/reset), one independent worker (process_one).
// Preserve exact frame identity using a one-frame owned raw fallback.
// No host pointers cross callbacks; no allocation after construction.
template<uint32_t MaxWidth = 1920, uint32_t MaxHeight = 1080>
class AsyncFrameProcessor {
public:
	using Clock = std::chrono::steady_clock;
	enum class Kind { Bypass, Deferred, Raw, Processed };
	struct Result { Kind kind; uint64_t timestamp; };
	static constexpr size_t capacity = size_t(MaxWidth) * MaxHeight * 4;
	static constexpr auto freshness = std::chrono::milliseconds(250);
private:
	struct Ticket {
		uint64_t sequence{}, epoch{}, timestamp{};
		uint32_t width{}, height{}, strength{};
		bool bgra{};
		Clock::time_point captured{};
	};
	struct Frame {
		std::unique_ptr<uint8_t[]> bytes{new uint8_t[capacity]};
		Ticket ticket{};
	};
	LatestMailbox<Frame> input_, output_;
	Frame previous_;
	bool pending_ = false;
	uint64_t sequence_ = 0;
	static size_t row_bytes(uint32_t width) noexcept { return size_t(width) * 4; }
	static bool compatible(const Ticket &a, const Ticket &b) noexcept
	{
		return a.epoch == b.epoch && a.width == b.width && a.height == b.height &&
		       a.bgra == b.bgra && a.strength == b.strength &&
		       b.timestamp > a.timestamp && b.timestamp - a.timestamp <= 1000000000ULL &&
		       b.captured >= a.captured && b.captured - a.captured < freshness;
	}
public:
	void reset() noexcept { pending_ = false; }

	Result submit(uint8_t *bytes, size_t stride, uint32_t width, uint32_t height, bool bgra,
		      uint32_t strength, uint64_t epoch, uint64_t timestamp, Clock::time_point now) noexcept
	{
		if (!bytes || !width || !height || width > MaxWidth || height > MaxHeight ||
		    stride < row_bytes(width) || !strength || strength > 100) {
			reset();
			return {Kind::Bypass, timestamp};
		}
		const Ticket current{++sequence_, epoch, timestamp, width, height, strength, bgra, now};
		const size_t row = row_bytes(width);
		input_.publish([&](Frame &frame) noexcept {
			frame.ticket = current;
			for (uint32_t y = 0; y < height; ++y)
				std::memcpy(frame.bytes.get() + y * row, bytes + y * stride, row);
		});
		if (!pending_ || !compatible(previous_.ticket, current)) {
			for (uint32_t y = 0; y < height; ++y)
				std::memcpy(previous_.bytes.get() + y * row, bytes + y * stride, row);
			previous_.ticket = current;
			pending_ = true;
			return {Kind::Deferred, timestamp};
		}
		const auto old = previous_.ticket;
		bool processed = false;
		output_.consume([&](const Frame &frame) noexcept {
			if (frame.ticket.sequence != old.sequence || frame.ticket.epoch != old.epoch)
				return;
			for (uint32_t y = 0; y < height; ++y) {
				auto *dest = bytes + y * stride;
				std::memcpy(previous_.bytes.get() + y * row, dest, row);
				std::memcpy(dest, frame.bytes.get() + y * row, row);
			}
			processed = true;
		});
		if (!processed)
			for (uint32_t y = 0; y < height; ++y)
				std::swap_ranges(previous_.bytes.get() + y * row,
						 previous_.bytes.get() + (y + 1) * row, bytes + y * stride);
		previous_.ticket = current;
		return {processed ? Kind::Processed : Kind::Raw, old.timestamp};
	}

	bool process_one() noexcept
	{
		return input_.consume([&](const Frame &in) noexcept {
			output_.publish([&](Frame &out) noexcept {
				out.ticket = in.ticket;
				const auto &t = in.ticket;
				const size_t size = row_bytes(t.width) * t.height;
				for (size_t i = 0; i < size; i += 4) {
					const auto *p = in.bytes.get() + i;
					auto *q = out.bytes.get() + i;
					const unsigned gray = (77u * p[t.bgra ? 2 : 0] + 150u * p[1] +
							       29u * p[t.bgra ? 0 : 2] + 128u) / 256u;
					for (unsigned c = 0; c < 3; ++c)
						q[c] = static_cast<uint8_t>((p[c] * (100u - t.strength) +
									    gray * t.strength + 50u) / 100u);
					q[3] = p[3];
				}
			});
		});
	}
};
} // namespace starter::runtime
