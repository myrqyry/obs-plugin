#pragma once
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace starter::runtime {
// A generation equality check is not a commit lock. The final publication
// must validate against the current generation at a serialized commit point,
// or carry the token so the consumer can discard obsolete results.
class GenerationToken {
	static_assert(std::atomic<uint64_t>::is_always_lock_free);
	std::atomic<uint64_t> generation_{0};

public:
	uint64_t capture() const noexcept { return generation_.load(std::memory_order_acquire); }
	uint64_t advance() noexcept { return generation_.fetch_add(1, std::memory_order_acq_rel) + 1; }
	bool is_current(uint64_t token) const noexcept { return capture() == token; }
	// Retire only the epoch observed by this lane; do not adopt a newer
	// control transition that raced with local resource reconfiguration.
	std::optional<uint64_t> advance_if_current(uint64_t expected) noexcept
	{
		const auto next = expected + 1;
		if (generation_.compare_exchange_strong(expected, next, std::memory_order_acq_rel,
							std::memory_order_acquire))
			return next;
		return std::nullopt;
	}
};

// Worker-owned policy, not a scheduler: caller performs interruptible waits
// and attempts. Healthy work (not initialization) replenishes the budget.
class RetryBudget {
	const std::size_t stable_work_;
	unsigned attempts_ = 0;
	std::size_t healthy_ = 0;

public:
	explicit RetryBudget(std::size_t stable_work) noexcept : stable_work_(stable_work ? stable_work : 1) {}
	std::optional<std::chrono::milliseconds> take_retry() noexcept
	{
		if (attempts_ == 3)
			return std::nullopt;
		const auto delay = std::chrono::milliseconds(250u << attempts_++);
		healthy_ = 0;
		return delay;
	}
	void on_fault() noexcept { healthy_ = 0; }
	void on_success() noexcept
	{
		if (attempts_ && ++healthy_ >= stable_work_)
			reset_stopped();
	}
	void reset_stopped() noexcept
	{
		attempts_ = 0;
		healthy_ = 0;
	}
};

// Worker-owned observation state. Publish a copy under the caller's ownership
// protocol; do not read this struct concurrently. Caller supplies monotonic
// time to permit deterministic tests and avoid implicit clock/device queries.
class WorkerHealth {
public:
	using Clock = std::chrono::steady_clock;
	enum class State { Waiting, Recent, Stale, Error };
	using Duration = Clock::duration;

private:
	uint64_t successes_ = 0, failures_ = 0;
	bool observed_ = false, failed_ = false, succeeded_ = false;
	Clock::time_point last_observation_{}, last_success_{};
	Duration last_work_{};

public:
	bool record(bool ok, Clock::time_point now, Duration work) noexcept
	{
		if ((observed_ && now < last_observation_) || work < Duration::zero())
			return false;
		observed_ = true;
		last_observation_ = now;
		last_work_ = work;
		failed_ = !ok;
		if (ok) {
			last_success_ = now;
			succeeded_ = true;
			++successes_;
		} else {
			++failures_;
		}
		return true;
	}
	State state(Clock::time_point now, Duration stale_after) const noexcept
	{
		if (failed_)
			return State::Error;
		if (!succeeded_)
			return State::Waiting;
		if (now < last_success_)
			return State::Stale;
		return now - last_success_ >= stale_after ? State::Stale : State::Recent;
	}
	std::optional<Duration> age(Clock::time_point now) const noexcept
	{
		if (!succeeded_ || now < last_success_)
			return std::nullopt;
		return now - last_success_;
	}
	uint64_t successes() const noexcept { return successes_; }
	uint64_t failures() const noexcept { return failures_; }
	Duration last_work() const noexcept { return last_work_; }
};
} // namespace starter::runtime
