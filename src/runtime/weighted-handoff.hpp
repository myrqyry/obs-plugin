// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <type_traits>
#include <utility>

namespace starter::runtime {
// Try-lock producer, single blocking consumer. Drop oldest queued items
// on count/weight overflow. In-flight consumer item is outside the budget.
// Prepare every slot AND the consumer scratch item before use. Fill and
// swap must not throw; payload ownership/lifetime is the caller's contract.
// Neither fill nor swap may reenter this queue. No sink runs under its lock.
template<class T, size_t Capacity, uint64_t Budget> class WeightedHandoff {
	static_assert(Capacity && Budget);
	static_assert(std::is_nothrow_swappable_v<T>);
	std::array<T, Capacity> slots_{};
	std::array<uint64_t, Capacity> weights_{};
	size_t head_ = 0, count_ = 0;
	uint64_t generation_ = 0;
	bool closed_ = false;
	std::mutex mutex_;
	std::condition_variable cv_;
	std::atomic<uint64_t> weight_{0}, drops_{0};

	void remove_front() noexcept
	{
		weight_.fetch_sub(weights_[head_], std::memory_order_relaxed);
		head_ = (head_ + 1) % Capacity;
		--count_;
	}

public:
	template<class Prepare> explicit WeightedHandoff(Prepare prepare)
	{
		for (auto &slot : slots_)
			prepare(slot);
	}
	struct Health {
		uint64_t weight, overflow_drops;
	};
	Health health() const noexcept
	{
		return {weight_.load(std::memory_order_relaxed), drops_.load(std::memory_order_relaxed)};
	}
	template<class Fill> bool try_push(uint64_t generation, uint64_t weight, Fill &&fill)
	{
		static_assert(std::is_nothrow_invocable_v<Fill &, T &>);
		if (!weight || weight > Budget)
			return false;
		std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
		if (!lock || closed_ || generation != generation_)
			return false;
		while (count_ && (count_ == Capacity || weight_.load(std::memory_order_relaxed) > Budget - weight)) {
			remove_front();
			drops_.fetch_add(1, std::memory_order_relaxed);
		}
		const auto index = (head_ + count_) % Capacity;
		fill(slots_[index]);
		weights_[index] = weight;
		++count_;
		weight_.fetch_add(weight, std::memory_order_relaxed);
		lock.unlock();
		cv_.notify_one();
		return true;
	}
	bool wait_take(T &scratch)
	{
		std::unique_lock<std::mutex> lock(mutex_);
		cv_.wait(lock, [&] { return closed_ || count_; });
		if (closed_)
			return false;
		using std::swap;
		swap(scratch, slots_[head_]);
		remove_front();
		return true;
	}
	void reset(uint64_t generation)
	{
		std::lock_guard<std::mutex> lock(mutex_);
		generation_ = generation;
		head_ = count_ = 0;
		weight_.store(0, std::memory_order_relaxed);
	}
	// Wakes the consumer; the owner must join before destruction.
	// Reset never reopens a closed queue.
	void close()
	{
		{
			std::lock_guard<std::mutex> lock(mutex_);
			closed_ = true;
			head_ = count_ = 0;
			weight_.store(0, std::memory_order_relaxed);
		}
		cv_.notify_all();
	}
};
} // namespace starter::runtime
