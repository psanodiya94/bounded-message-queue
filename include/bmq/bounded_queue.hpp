#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace bmq {

enum class PushResult { ok, full, closed };

/// Thread-safe FIFO queue with a fixed capacity, for any number of producers
/// and consumers.
///
/// - A full queue makes producers wait, so a slow consumer applies backpressure
///   instead of letting memory grow.
/// - close() rejects new items but lets consumers drain what is already queued.
/// - An item is moved from only when it is accepted. After `full` or `closed`
///   the caller still owns it and can retry.
///
/// The queue must outlive every thread that uses it.
template <typename T>
class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity) : capacity_(capacity) {
        if (capacity == 0) {
            throw std::invalid_argument("BoundedQueue capacity must be positive");
        }
    }

    BoundedQueue(const BoundedQueue&) = delete;
    BoundedQueue& operator=(const BoundedQueue&) = delete;

    /// Waits for space. Returns ok or closed.
    [[nodiscard]] PushResult push(T&& item) {
        std::unique_lock lock(mutex_);
        not_full_.wait(lock, [this] { return can_push(); });
        return enqueue(lock, std::move(item));
    }

    /// Never waits for space.
    [[nodiscard]] PushResult try_push(T&& item) {
        std::unique_lock lock(mutex_);
        return enqueue(lock, std::move(item));
    }

    /// Waits up to `timeout` for space. Returns full on timeout.
    template <typename Rep, typename Period>
    [[nodiscard]] PushResult push_for(T&& item,
                                      std::chrono::duration<Rep, Period> timeout) {
        std::unique_lock lock(mutex_);
        not_full_.wait_for(lock, timeout, [this] { return can_push(); });
        return enqueue(lock, std::move(item));
    }

    /// Waits for an item. Empty result means closed and fully drained.
    [[nodiscard]] std::optional<T> pop() {
        std::unique_lock lock(mutex_);
        not_empty_.wait(lock, [this] { return can_pop(); });
        return dequeue(lock);
    }

    /// Never waits for an item. Empty result means nothing is queued.
    [[nodiscard]] std::optional<T> try_pop() {
        std::unique_lock lock(mutex_);
        return dequeue(lock);
    }

    /// Waits up to `timeout`. Empty result means timeout, or closed and drained.
    template <typename Rep, typename Period>
    [[nodiscard]] std::optional<T> pop_for(std::chrono::duration<Rep, Period> timeout) {
        std::unique_lock lock(mutex_);
        not_empty_.wait_for(lock, timeout, [this] { return can_pop(); });
        return dequeue(lock);
    }

    /// Rejects further pushes and wakes every waiting thread. Safe to repeat.
    void close() {
        {
            std::lock_guard lock(mutex_);
            closed_ = true;
        }
        not_full_.notify_all();
        not_empty_.notify_all();
    }

    [[nodiscard]] bool closed() const {
        std::lock_guard lock(mutex_);
        return closed_;
    }

    /// A snapshot: other threads may change it before the caller acts on it.
    [[nodiscard]] std::size_t size() const {
        std::lock_guard lock(mutex_);
        return items_.size();
    }

    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }

private:
    // The helpers below require mutex_ to be held.
    bool can_push() const { return closed_ || items_.size() < capacity_; }
    bool can_pop() const { return closed_ || !items_.empty(); }

    PushResult enqueue(std::unique_lock<std::mutex>& lock, T&& item) {
        if (closed_) {
            return PushResult::closed;
        }
        if (items_.size() >= capacity_) {
            return PushResult::full;
        }
        items_.push_back(std::move(item));
        lock.unlock();
        not_empty_.notify_one();
        return PushResult::ok;
    }

    std::optional<T> dequeue(std::unique_lock<std::mutex>& lock) {
        if (items_.empty()) {
            return std::nullopt;
        }
        std::optional<T> item(std::move(items_.front()));
        items_.pop_front();
        lock.unlock();
        not_full_.notify_one();
        return item;
    }

    const std::size_t capacity_;
    mutable std::mutex mutex_;
    std::condition_variable not_full_;
    std::condition_variable not_empty_;
    std::deque<T> items_;
    bool closed_ = false;
};

}  // namespace bmq
