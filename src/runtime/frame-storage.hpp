#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>
#include <type_traits>

namespace starter::runtime {
struct FrameAllocate {
	std::unique_ptr<uint8_t[]> operator()(size_t bytes) const noexcept
	{
		return std::unique_ptr<uint8_t[]>(new (std::nothrow) uint8_t[bytes]);
	}
};

// Storage belongs exclusively to the current mailbox lane. Resize only
// its private slot, never a pending or leased slot. Allocate on first use
// or byte-size change, not on stable geometry. No hard-RT audio use.
// Release before reallocating to bound owned pixel payload even at resize.
// A failed allocation leaves an empty slot; callers must reject publication.
template<size_t Capacity, class Allocate = FrameAllocate> class FrameStorage {
	static_assert(std::is_nothrow_invocable_r_v<std::unique_ptr<uint8_t[]>, Allocate, size_t>);
	std::unique_ptr<uint8_t[]> data_;
	size_t size_ = 0;

public:
	FrameStorage() = default;
	FrameStorage(const FrameStorage &) = delete;
	FrameStorage &operator=(const FrameStorage &) = delete;
	bool fit(size_t bytes) noexcept
	{
		if (!bytes || bytes > Capacity)
			return false;
		if (bytes == size_)
			return true;
		data_.reset();
		size_ = 0;
		data_ = Allocate{}(bytes);
		if (!data_)
			return false;
		size_ = bytes;
		return true;
	}
	uint8_t *get() noexcept { return data_.get(); }
	const uint8_t *get() const noexcept { return data_.get(); }
	size_t size() const noexcept { return size_; }
};

// Validate row addressing arithmetic. The host still owns the obligation
// to supply a readable span with the declared stride and height.
inline bool valid_frame_stride(size_t row, size_t stride, uint32_t height) noexcept
{
	return row && height && stride >= row &&
	       (height == 1 || stride <= (std::numeric_limits<size_t>::max() - row) / (height - 1));
}
} // namespace starter::runtime
