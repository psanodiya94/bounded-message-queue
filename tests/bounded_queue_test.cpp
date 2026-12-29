#include "bmq/bounded_queue.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

using bmq::BoundedQueue;
using bmq::PushResult;
using namespace std::chrono_literals;

TEST(BoundedQueue, RejectsZeroCapacity) {
    EXPECT_THROW(BoundedQueue<int>(0), std::invalid_argument);
}

TEST(BoundedQueue, IsFifo) {
    BoundedQueue<int> q(3);
    for (int i = 0; i < 3; ++i) ASSERT_EQ(q.push(int{i}), PushResult::ok);
    for (int i = 0; i < 3; ++i) EXPECT_EQ(q.pop(), i);
    EXPECT_EQ(q.try_pop(), std::nullopt);
}

TEST(BoundedQueue, RejectedMoveOnlyItemStaysWithCaller) {
    BoundedQueue<std::unique_ptr<int>> q(1);
    ASSERT_EQ(q.push(std::make_unique<int>(1)), PushResult::ok);

    auto item = std::make_unique<int>(2);
    EXPECT_EQ(q.try_push(std::move(item)), PushResult::full);
    ASSERT_NE(item, nullptr);
    EXPECT_EQ(q.push_for(std::move(item), 5ms), PushResult::full);
    ASSERT_NE(item, nullptr);

    q.close();
    EXPECT_EQ(q.push(std::move(item)), PushResult::closed);
    ASSERT_NE(item, nullptr);
    EXPECT_EQ(*item, 2);
}

TEST(BoundedQueue, PopForTimesOut) {
    BoundedQueue<int> q(1);
    const auto start = std::chrono::steady_clock::now();
    EXPECT_EQ(q.pop_for(20ms), std::nullopt);
    EXPECT_GE(std::chrono::steady_clock::now() - start, 20ms);
}

TEST(BoundedQueue, CloseDrainsQueuedItems) {
    BoundedQueue<int> q(2);
    ASSERT_EQ(q.push(1), PushResult::ok);
    ASSERT_EQ(q.push(2), PushResult::ok);
    q.close();
    q.close();
    EXPECT_TRUE(q.closed());
    EXPECT_EQ(q.pop(), 1);
    EXPECT_EQ(q.pop(), 2);
    EXPECT_EQ(q.pop(), std::nullopt);
}

TEST(BoundedQueue, FullQueueBlocksProducerUntilPop) {
    BoundedQueue<int> q(1);
    ASSERT_EQ(q.push(1), PushResult::ok);
    auto producer = std::async(std::launch::async, [&] { return q.push(2); });
    EXPECT_EQ(producer.wait_for(30ms), std::future_status::timeout);
    EXPECT_EQ(q.pop(), 1);
    EXPECT_EQ(producer.get(), PushResult::ok);
    EXPECT_EQ(q.pop(), 2);
}

TEST(BoundedQueue, CloseWakesWaitingProducerAndConsumer) {
    BoundedQueue<int> full(1);
    BoundedQueue<int> empty(1);
    ASSERT_EQ(full.push(1), PushResult::ok);
    auto producer = std::async(std::launch::async, [&] { return full.push(2); });
    auto consumer = std::async(std::launch::async, [&] { return empty.pop(); });
    EXPECT_EQ(producer.wait_for(20ms), std::future_status::timeout);
    EXPECT_EQ(consumer.wait_for(20ms), std::future_status::timeout);
    full.close();
    empty.close();
    EXPECT_EQ(producer.get(), PushResult::closed);
    EXPECT_EQ(consumer.get(), std::nullopt);
}

TEST(BoundedQueue, DeliversEachItemOnceUnderContention) {
    constexpr int kProducers = 4;
    constexpr int kConsumers = 4;
    constexpr int kPerProducer = 5000;
    BoundedQueue<int> q(16);
    std::vector<std::atomic<int>> seen(kProducers * kPerProducer);
    std::atomic<int> failed_pushes{0};

    std::vector<std::thread> producers;
    std::vector<std::thread> consumers;
    for (int c = 0; c < kConsumers; ++c) {
        consumers.emplace_back([&] {
            while (auto item = q.pop()) ++seen[static_cast<std::size_t>(*item)];
        });
    }
    for (int p = 0; p < kProducers; ++p) {
        producers.emplace_back([&, p] {
            for (int i = 0; i < kPerProducer; ++i) {
                if (q.push(p * kPerProducer + i) != PushResult::ok) ++failed_pushes;
            }
        });
    }
    for (auto& t : producers) t.join();
    q.close();
    for (auto& t : consumers) t.join();

    EXPECT_EQ(failed_pushes, 0);
    for (const auto& count : seen) ASSERT_EQ(count, 1);
}
