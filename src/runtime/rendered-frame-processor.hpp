#pragma once
#include "latest-mailbox.hpp"
#include "frame-storage.hpp"
#include "frame-geometry.hpp"
#include "pixel-kernels.hpp"
#include "worker-state.hpp"

#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>

namespace starter::runtime {
// One serialized graphics lane offers/consumes, one worker processes.
// CPU-only payloads. No host resources or borrowed bytes cross lanes.
template<uint32_t MaxWidth = frame_max_axis, uint32_t MaxHeight = frame_max_axis, class Allocate = FrameAllocate>
class RenderedFrameProcessor {
public:
	using Clock = std::chrono::steady_clock;
	static constexpr auto freshness = std::chrono::milliseconds(350);
	static constexpr size_t capacity = frame_capacity<MaxWidth, MaxHeight>;
	struct Info {
		Info() noexcept = default;
		Info(uint64_t e, uint64_t s, uint32_t w, uint32_t h, Clock::time_point t, uint32_t sw = 0,
		     uint32_t sh = 0, uint8_t bpp = 4) noexcept
			: epoch(e),
			  sequence(s),
			  width(w),
			  height(h),
			  source_width(sw ? sw : w),
			  source_height(sh ? sh : h),
			  output_bpp(bpp),
			  captured(t)
		{
		}
		uint64_t epoch{}, sequence{};
		uint32_t width{}, height{}, source_width{}, source_height{};
		uint8_t output_bpp = 4;
		Clock::time_point captured{};
	};

private:
	struct Frame {
		FrameStorage<capacity, Allocate> bytes;
		Info info{};
	};
	LatestMailbox<Frame> input_, output_;
	GenerationToken epoch_;
	uint64_t sequence_ = 0;
	std::atomic<uint64_t> superseded_{0}, completed_{0}, replaced_{0};

public:
	// Observe only when neither producer nor consumer is executing.
	size_t allocated_bytes_stopped() const noexcept
	{
		const auto size = [](const Frame &f) noexcept {
			return f.bytes.size();
		};
		return input_.storage_bytes_stopped(size) + output_.storage_bytes_stopped(size);
	}
	uint64_t generation() const noexcept { return epoch_.capture(); }
	void invalidate() noexcept { epoch_.advance(); }
	std::optional<uint64_t> invalidate_if_current(uint64_t expected) noexcept
	{
		return epoch_.advance_if_current(expected);
	}
	uint64_t superseded() const noexcept { return superseded_.load(std::memory_order_relaxed); }
	uint64_t completed() const noexcept { return completed_.load(std::memory_order_relaxed); }
	uint64_t replaced() const noexcept { return replaced_.load(std::memory_order_relaxed); }
	bool fresh(const Info &i, uint32_t w, uint32_t h, Clock::time_point now) const noexcept
	{
		return i.sequence && epoch_.is_current(i.epoch) && i.width == w && i.height == h && now >= i.captured &&
		       now - i.captured < freshness;
	}
	bool offer(const uint8_t *bytes, size_t stride, uint32_t w, uint32_t h, uint64_t epoch,
		   Clock::time_point captured, uint32_t sw = 0, uint32_t sh = 0, uint8_t bpp = 4) noexcept
	{
		if ((bpp != 2 && bpp != 4) || !bytes || !valid_frame_geometry(w, h) || w > MaxWidth || h > MaxHeight ||
		    !valid_frame_stride(size_t(w) * 4, stride, h) || stride > 16384 || !epoch_.is_current(epoch))
			return false;
		if (((sw == 0) != (sh == 0)) ||
		    (sw && (!valid_frame_geometry(sw, sh) || sw < w || sh < h || sw > MaxWidth || sh > MaxHeight)))
			return false;
		const Info info{epoch, ++sequence_, w, h, captured, sw, sh, bpp};
		const size_t row = size_t(w) * 4;
		bool superseded = false;
		if (!input_.try_publish(
			    [&](Frame &f) noexcept {
				    if (!f.bytes.fit(row * h))
					    return false;
				    f.info = info;
				    for (uint32_t y = 0; y < h; ++y)
					    std::memcpy(f.bytes.get() + y * row, bytes + y * stride, row);
				    return true;
			    },
			    superseded))
			return false;
		if (superseded)
			superseded_.fetch_add(1, std::memory_order_relaxed);
		return true;
	}
	// A processor returns true only for a complete valid output. Failed
	// work replaces any pending result with an invalid tag, never pixels.
	template<class Process> bool process_one(Process process) noexcept
	{
		static_assert(std::is_nothrow_invocable_r_v<bool, Process &, const Info &, const uint8_t *, uint8_t *>);
		return input_.consume([&](const Frame &f) noexcept {
			if (!epoch_.is_current(f.info.epoch))
				return;
			bool ok = false;
			if (output_.publish([&](Frame &out) noexcept {
				    out.info = {};
				    ok = out.bytes.fit(size_t(f.info.width) * f.info.height * f.info.output_bpp) &&
					 process(f.info, f.bytes.get(), out.bytes.get());
				    if (ok && epoch_.is_current(f.info.epoch))
					    out.info = f.info;
			    }))
				replaced_.fetch_add(1, std::memory_order_relaxed);
			if (ok)
				completed_.fetch_add(1, std::memory_order_relaxed);
		});
	}
	bool process_one() noexcept
	{
		return process_one([](const Info &info, const uint8_t *in, uint8_t *out) noexcept {
			if (info.output_bpp != 4)
				return false;
			pixels::gray(in, out, size_t(info.width) * info.height, 100, false);
			return true;
		});
	}

	// The visitor's borrowed CPU pointer is valid only for this call.
	// Tag is revalidated at the graphics draw boundary after upload.
	template<class Visit> bool consume(uint32_t w, uint32_t h, Clock::time_point now, Visit visit) noexcept
	{
		static_assert(std::is_nothrow_invocable_v<Visit &, const Info &, const uint8_t *>);
		bool accepted = false;
		output_.consume([&](const Frame &f) noexcept {
			if (fresh(f.info, w, h, now)) {
				visit(f.info, static_cast<const uint8_t *>(f.bytes.get()));
				accepted = true;
			}
		});
		return accepted;
	}
};
} // namespace starter::runtime
