#pragma once
#include <array>
#include <atomic>
#include <limits>
#include <type_traits>

namespace starter::runtime {
// Adapted from HyperDSP's pinned-slot diagnostics snapshot. One serialized
// publisher; multiple concurrent readers. Deliberately sequentially consistent
// ownership and index operations; stale index observations cannot bypass pins.
// A publish may fail if both other slots are pinned. Readers retry at most four
// times. Never use this lossy policy as the sole delivery path for controls
// which must be applied. Visitors must not retain references or reenter the
// same lane. Stop all callers before destruction.
// visit/read are nonthrowing; visit_if also supports control-side predicates
// which reject a frame or throw, with RAII release on every exit.
template<class T> class RealtimeSnapshot {
	static_assert(std::is_trivially_copyable_v<T> && std::is_nothrow_copy_assignable_v<T>);
	static_assert(std::is_nothrow_default_constructible_v<T>);
	static_assert(std::atomic<unsigned>::is_always_lock_free);
	static constexpr unsigned count = 3;
	static constexpr unsigned writing = std::numeric_limits<unsigned>::max();
	struct alignas(64) Slot {
		std::atomic<unsigned> owners{0};
		T value{};
	};
	std::array<Slot, count> slots_{};
	std::atomic<unsigned> latest_{count};
	struct Pin {
		Slot &slot;
		~Pin() { slot.owners.fetch_sub(1); }
	};

public:
	bool publish(const T &value) noexcept
	{
		const auto current = latest_.load();
		for (unsigned i = 0; i < count; ++i) {
			if (i == current)
				continue;
			auto &slot = slots_[i];
			unsigned free = 0;
			if (!slot.owners.compare_exchange_strong(free, writing))
				continue;
			slot.value = value;
			latest_.store(i);
			slot.owners.store(0);
			return true;
		}
		return false;
	}

	template<class Visitor>
	bool visit_if(Visitor &&visitor) noexcept(std::is_nothrow_invocable_r_v<bool, Visitor &, const T &>)
	{
		static_assert(std::is_invocable_r_v<bool, Visitor &, const T &>, "Predicate must return bool");
		for (unsigned attempt = 0; attempt < 4; ++attempt) {
			const auto i = latest_.load();
			if (i == count)
				return false;
			auto &slot = slots_[i];
			auto owners = slot.owners.load();
			if (owners >= writing - 1 || !slot.owners.compare_exchange_strong(owners, owners + 1))
				continue;
			Pin pin{slot};
			if (latest_.load() != i)
				continue;
			return visitor(static_cast<const T &>(slot.value));
		}
		return false;
	}

	template<class Visitor> bool visit(Visitor &&visitor) noexcept
	{
		static_assert(std::is_nothrow_invocable_v<Visitor &, const T &>, "Visitor must not throw");
		return visit_if([&](const T &value) noexcept {
			visitor(value);
			return true;
		});
	}

	bool read(T &output) noexcept
	{
		return visit([&](const T &value) noexcept { output = value; });
	}
};
} // namespace starter::runtime
