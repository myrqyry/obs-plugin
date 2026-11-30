#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <limits>
#include <type_traits>

namespace starter::runtime {
// Exactly Capacity usable elements; power-of-two indexing survives unsigned
// cursor wrap. Producer owns head, consumer owns tail. No producer eviction.
// T must be an owned value (not a borrowed OBS buffer). Both lanes must stop
// before reset/destruction. Construct large queues outside real-time paths.
template<class T, std::size_t Capacity> class SpscRing {
	static_assert(Capacity && !(Capacity & (Capacity - 1)), "Capacity must be a power of two");
	static_assert(Capacity <= std::numeric_limits<std::size_t>::max() / 2);
	static_assert(std::is_trivially_copyable_v<T> && std::is_nothrow_default_constructible_v<T>);
	static_assert(std::atomic<std::size_t>::is_always_lock_free);
	std::array<T, Capacity> storage_{};
	alignas(64) std::atomic<std::size_t> head_{0};
	alignas(64) std::atomic<std::size_t> tail_{0};

	void copy_in(std::size_t head, const T *input, std::size_t n) noexcept
	{
		const auto offset = head & (Capacity - 1);
		const auto first = std::min(n, Capacity - offset);
		std::memcpy(storage_.data() + offset, input, first * sizeof(T));
		if (first < n)
			std::memcpy(storage_.data(), input + first, (n - first) * sizeof(T));
		head_.store(head + n, std::memory_order_release);
	}

public:
	static constexpr std::size_t capacity() noexcept { return Capacity; }

	// Producer only. Partial writes retain accepted prefix; caller sees loss.
	std::size_t write(const T *input, std::size_t n) noexcept
	{
		if (!input || !n)
			return 0;
		const auto head = head_.load(std::memory_order_relaxed);
		const auto tail = tail_.load(std::memory_order_acquire);
		const auto count = std::min(n, Capacity - (head - tail));
		if (count)
			copy_in(head, input, count);
		return count;
	}

	// Producer only. Use for whole audio blocks or indivisible packets.
	bool write_exact(const T *input, std::size_t n) noexcept
	{
		if (!input || !n || n > Capacity)
			return false;
		const auto head = head_.load(std::memory_order_relaxed);
		const auto tail = tail_.load(std::memory_order_acquire);
		if (head - tail > Capacity - n)
			return false;
		copy_in(head, input, n);
		return true;
	}

	// Consumer only. Copies before releasing slots back to the producer.
	std::size_t read(T *output, std::size_t n) noexcept
	{
		if (!output || !n)
			return 0;
		const auto tail = tail_.load(std::memory_order_relaxed);
		const auto head = head_.load(std::memory_order_acquire);
		const auto count = std::min(n, head - tail);
		if (!count)
			return 0;
		const auto offset = tail & (Capacity - 1);
		const auto first = std::min(count, Capacity - offset);
		std::memcpy(output, storage_.data() + offset, first * sizeof(T));
		if (first < count)
			std::memcpy(output + first, storage_.data(), (count - first) * sizeof(T));
		tail_.store(tail + count, std::memory_order_release);
		return count;
	}

	// Consumer-only explicit discard of the observed unread prefix.
	std::size_t discard_available() noexcept
	{
		const auto tail = tail_.load(std::memory_order_relaxed);
		const auto head = head_.load(std::memory_order_acquire);
		tail_.store(head, std::memory_order_release);
		return head - tail;
	}

	void reset_stopped() noexcept
	{
		head_.store(0, std::memory_order_relaxed);
		tail_.store(0, std::memory_order_relaxed);
	}
};
} // namespace starter::runtime
