#pragma once

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace kvstore {

/**
 * Fixed-size thread pool using RAII for clean worker shutdown.
 * Workers wait on a condition variable until tasks are enqueued or the pool
 * is destroyed, draining remaining queued tasks before exiting.
 */
class ThreadPool {
public:
    explicit ThreadPool(std::size_t num_threads = 4);
    ~ThreadPool();

    // Non-copyable and non-movable: owns active worker threads and synchronization primitives.
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;

    // Add a task to the queue and wake one waiting worker thread.
    void enqueue(std::function<void()> task);

private:
    void worker_loop();

    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tasks_;
    std::mutex queue_mutex_;
    std::condition_variable condition_;
    bool stop_ = false;
};

} // namespace kvstore
