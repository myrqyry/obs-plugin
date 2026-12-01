// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace starter::runtime {
// One joined CPU worker, one pending request and result per fixed slot.
// Request/cancel/take and the final GPU publication must be serialized by
// the caller (e.g. the graphics lane). The worker never enters graphics,
// calls the OBS source, or owns a GPU resource. No audio-thread use.
template<class Request, class Asset, std::size_t Slots>
class AssetWorker {
    static_assert(Slots > 0);
    using Clock = std::chrono::steady_clock;
    struct Slot {
        uint64_t generation = 0;
        unsigned attempts = 0;
        Clock::time_point due{};
        std::optional<Request> pending;
        std::optional<Asset> ready;
    };
    std::array<Slot, Slots> slots_{};
    std::function<std::optional<Asset>(const Request &)> decode_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stopped_ = false;
    std::size_t cursor_ = 0;
    std::thread thread_;

    void run()
    {
        using namespace std::chrono_literals;
        std::unique_lock<std::mutex> lock(mutex_);
        while (!stopped_) {
            const auto now = Clock::now();
            auto wake = Clock::time_point::max();
            std::size_t selected = Slots;
            for (std::size_t n = 0; n < Slots; ++n) {
                const auto i = (cursor_ + n) % Slots;
                auto &slot = slots_[i];
                if (!slot.pending) continue;
                if (slot.due <= now) {
                    selected = i;
                    break;
                }
                if (slot.due < wake) wake = slot.due;
            }
            if (selected == Slots) {
                if (wake == Clock::time_point::max()) cv_.wait(lock);
                else cv_.wait_until(lock, wake);
                continue;
            }
            cursor_ = (selected + 1) % Slots;
            auto &slot = slots_[selected];
            const auto generation = slot.generation;
            const auto attempt = ++slot.attempts;
            auto request = std::move(*slot.pending);
            slot.pending.reset();
            lock.unlock();
            std::optional<Asset> result;
            try {
                result = decode_(request);
            } catch (...) {
                // Treat decode exceptions like an unreadable asset.
            }
            lock.lock();
            if (!stopped_ && slot.generation == generation) {
                if (result) {
                    slot.ready = std::move(result);
                } else if (attempt < 3) {
                    slot.pending.emplace(std::move(request));
                    slot.due = Clock::now() + (attempt == 1 ? 100ms : 250ms);
                }
            }
            // Stale decoded CPU assets can be expensive to free. Do not
            // hold the mailbox lock while destroying them.
            lock.unlock();
            result.reset();
            lock.lock();
        }
    }

public:
    explicit AssetWorker(std::function<std::optional<Asset>(const Request &)> decode)
        : decode_(std::move(decode)), thread_([this] { run(); }) {}
    AssetWorker(const AssetWorker &) = delete;
    AssetWorker &operator=(const AssetWorker &) = delete;
    ~AssetWorker() { stop(); }

    bool request(std::size_t i, Request request)
    {
        if (i >= Slots) return false;
        std::optional<Asset> retired;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopped_) return false;
            auto &slot = slots_[i];
            ++slot.generation;
            slot.attempts = 0;
            retired = std::move(slot.ready);
            slot.ready.reset();
            slot.pending.emplace(std::move(request));
            slot.due = Clock::now();
        }
        cv_.notify_one();
        return true;
    }

    void cancel(std::size_t i)
    {
        if (i >= Slots) return;
        std::optional<Asset> retired;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto &slot = slots_[i];
            ++slot.generation;
            slot.pending.reset();
            retired = std::move(slot.ready);
            slot.ready.reset();
        }
        cv_.notify_one();
    }

    std::optional<Asset> take(std::size_t i)
    {
        if (i >= Slots) return {};
        std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
        if (!lock || stopped_) return {};
        auto &ready = slots_[i].ready;
        return std::exchange(ready, std::nullopt);
    }

    // Stop before releasing the caller's resources, outside graphics and
    // callbacks. In-flight decoding is joined, never forcibly cancelled.
    void stop()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopped_ = true;
        }
        cv_.notify_one();
        if (thread_.joinable()) thread_.join();
        for (std::size_t i = 0; i < Slots; ++i) cancel(i);
    }
};
} // namespace starter::runtime
