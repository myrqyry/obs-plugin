#pragma once
#include <array>
#include <cstddef>
#include <atomic>
#include <type_traits>

namespace starter::runtime {
// SPSC latest-value triple buffer. Each lane owns a private slot; one atomic
// middle slot carries the pending/dirty flag. The producer never writes the
// consumer's leased slot. Each exchange both publishes and acquires ownership.
// Exactly one producer and one consumer, no concurrent/reentrant calls per lane.
// Callbacks are synchronous, must not throw or retain pointers/references.
// Construct/preallocate on a control thread, stop and join both lanes before
// whole-mailbox resize/destruction. Private slots may resize on their owning lane.
// CPU payloads only: no implied GPU fence/completion.
template<class T> class LatestMailbox {
	static_assert(std::atomic<unsigned>::is_always_lock_free);
	static constexpr unsigned dirty = 4;
	static constexpr unsigned index_mask = 3;
	std::array<T, 3> slots_{};
	alignas(64) unsigned writer_ = 0;
	alignas(64) unsigned reader_ = 2;
	alignas(64) std::atomic<unsigned> middle_{1};

public:
	LatestMailbox() = default;

	// For frames or buffers, allocate each slot independently at construction.
	template<class Factory> explicit LatestMailbox(Factory factory) : slots_{factory(), factory(), factory()} {}

	// Producer only. Return true if an unread value was superseded, NOT failure.
	template<class Fill> bool publish(Fill &&fill) noexcept
	{
		static_assert(std::is_nothrow_invocable_v<Fill &, T &>, "Fill must not throw");
		fill(slots_[writer_]);
		const unsigned previous = middle_.exchange(writer_ | dirty, std::memory_order_acq_rel);
		writer_ = previous & index_mask;
		return (previous & dirty) != 0;
	}

	// Producer only. A failed fill may modify its private slot, but must
	// not publish it or change the previously pending value.
	template<class Fill> bool try_publish(Fill &&fill, bool &superseded) noexcept
	{
		static_assert(std::is_nothrow_invocable_r_v<bool, Fill &, T &>);
		superseded = false;
		if (!fill(slots_[writer_]))
			return false;
		const unsigned previous = middle_.exchange(writer_ | dirty, std::memory_order_acq_rel);
		writer_ = previous & index_mask;
		superseded = (previous & dirty) != 0;
		return true;
	}

	// Diagnostics only while both lanes are quiescent.
	template<class Measure> size_t storage_bytes_stopped(Measure measure) const noexcept
	{
		static_assert(std::is_nothrow_invocable_r_v<size_t, Measure &, const T &>);
		size_t total = 0;
		for (const auto &slot : slots_)
			total += measure(slot);
		return total;
	}

	// Consumer only. An unchanged mailbox returns false; in-flight work cannot
	// be superseded, so tag/check generation at the final commit boundary.
	template<class Visit> bool consume(Visit &&visit) noexcept
	{
		static_assert(std::is_nothrow_invocable_v<Visit &, const T &>, "Visitor must not throw");
		if (!(middle_.load(std::memory_order_acquire) & dirty))
			return false;
		const unsigned previous = middle_.exchange(reader_, std::memory_order_acq_rel);
		reader_ = previous & index_mask;
		visit(static_cast<const T &>(slots_[reader_]));
		return true;
	}
};
} // namespace starter::runtime
