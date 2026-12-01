#pragma once
#include <util/threading.h>
#include <util/base.h>
#include <atomic>
#include <cerrno>
#include <stdexcept>

namespace starter::runtime {
// One waiting worker; multiple serialized or concurrent publishers.
// Publish mailbox/control data BEFORE notify. A semaphore retains a
// notification that occurs before wait, including across the sleep boundary.
// At most one queued token; not a count of frames. No application mutex
// on the producer path, but posting may enter the OS. NOT an RT audio API.
// Stop and join the worker before destroying the wake object.
class WorkerWake {
	os_sem_t *sem_ = nullptr;
	std::atomic<bool> pending_{false}, stopped_{false};
	static_assert(std::atomic<bool>::is_always_lock_free);

public:
	WorkerWake()
	{
		if (os_sem_init(&sem_, 0) != 0)
			throw std::runtime_error("Could not create worker wake semaphore");
	}
	~WorkerWake() { os_sem_destroy(sem_); }
	WorkerWake(const WorkerWake &) = delete;
	WorkerWake &operator=(const WorkerWake &) = delete;

	// True only when a new wake token was posted. False may simply mean
	// an earlier notification is already pending; not an admission error.
	bool notify() noexcept
	{
		if (pending_.exchange(true, std::memory_order_acq_rel))
			return false;
		if (os_sem_post(sem_) != 0) {
			pending_.store(false, std::memory_order_release);
			blog(LOG_ERROR, "Worker wake semaphore post failed");
			return false;
		}
		return true;
	}
	void stop() noexcept
	{
		stopped_.store(true, std::memory_order_release);
		notify();
	}
	bool wait() noexcept
	{
		if (stopped_.load(std::memory_order_acquire))
			return false;
		int result;
		do {
			errno = 0;
			result = os_sem_wait(sem_);
		} while (result != 0 && errno == EINTR);
		if (result != 0) {
			blog(LOG_ERROR, "Worker wake semaphore wait failed");
			return false;
		}
		// Publications before this exchange are visible to this worker.
		// Publications after it create the next persistent wake token.
		pending_.exchange(false, std::memory_order_acq_rel);
		return !stopped_.load(std::memory_order_acquire);
	}
};
} // namespace starter::runtime
