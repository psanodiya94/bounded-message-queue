// Word lengths computed by two workers behind a small bounded queue.
#include "bmq/bounded_queue.hpp"

#include <atomic>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

int main() {
    // Only two items fit, so the producer has to wait for the workers.
    bmq::BoundedQueue<std::string> jobs(2);
    std::atomic<std::size_t> total{0};

    std::vector<std::thread> workers;
    for (int i = 0; i < 2; ++i) {
        workers.emplace_back([&] {
            // pop() returns nothing once the queue is closed and empty.
            while (auto word = jobs.pop()) total += word->size();
        });
    }

    for (const char* word : {"bounded", "queues", "apply", "backpressure"}) {
        if (jobs.push(word) != bmq::PushResult::ok) break;
    }
    // Refuse new items; the workers still finish what is queued.
    jobs.close();
    for (auto& worker : workers) worker.join();

    std::cout << "total characters: " << total << '\n';
}
