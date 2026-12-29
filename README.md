# bounded-message-queue

A header-only C++17 queue for passing work between threads. It has a fixed
capacity, so a slow consumer slows producers down instead of growing memory.

```cpp
#include "bmq/bounded_queue.hpp"

bmq::BoundedQueue<std::string> jobs(64);

// Producer: waits up to 10 ms for space. On failure, `job` is left untouched.
if (jobs.push_for(std::move(job), std::chrono::milliseconds(10)) != bmq::PushResult::ok) {
    // full or closed
}

// Consumer: the loop ends once the queue is closed and drained.
while (auto next = jobs.pop()) {
    handle(*next);
}
```

## Build and test

Needs CMake 3.16+, a C++17 compiler (GCC or Clang) and network access to fetch GoogleTest.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Add `-DBMQ_SANITIZE=thread` or `-DBMQ_SANITIZE=address,undefined` to run the
tests under sanitizers.

## Design choices

- **One mutex, two condition variables.** Producers and consumers wait on
  separate conditions, so a push wakes a consumer and not another producer.
- **Notify after unlocking**, so a woken thread does not immediately block on
  the mutex. The queue must therefore outlive all threads using it.
- **Closing drains.** `close()` refuses new items but keeps queued ones.
- **Rejected items are not lost.** Pushes take `T&&` and move only on success.

## Limits

- It is not lock-free. Under heavy contention a specialised queue will be faster.
- `pop_for` returns an empty result for both a timeout and a closed queue; use
  `closed()` to tell them apart.
- If `T`'s move constructor throws during `pop`, the item stays at the front in
  whatever state that constructor left it.

## Author

Created and maintained by [Pradumn Sanodiya](https://github.com/psanodiya94), with AI assistance.
