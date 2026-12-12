// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <memory>
#include <mutex>
#include <cstddef>

namespace starter::runtime {
// Multi-reader latest-value mailbox. Never overwrite a published slot or
// any slot with outstanding reader leases. All producer/reader operations
// try-lock; control clear may block. Allocation/resize is caller policy,
// so this is not a hard realtime primitive. Returned leases may outlive
// the mailbox. Fill must not retain a mutable reference to the slot.
template<class T, size_t Slots> class LeasedMailbox {
	static_assert(Slots >= 2);
	std::mutex mutex_;
	std::array<std::shared_ptr<T>, Slots> slots_{};
	std::shared_ptr<const T> latest_;

public:
	template<class Fill> bool try_publish(Fill &&fill)
	{
		std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
		if (!lock)
			return false;
		for (auto &slot : slots_) {
			if (slot && (slot == latest_ || slot.use_count() != 1))
				continue;
			if (!fill(slot) || !slot)
				return false;
			latest_ = slot;
			return true;
		}
		return false;
	}
	std::shared_ptr<const T> latest()
	{
		std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
		return lock ? latest_ : nullptr;
	}
	void clear()
	{
		std::lock_guard<std::mutex> lock(mutex_);
		latest_.reset();
	}
};
} // namespace starter::runtime
