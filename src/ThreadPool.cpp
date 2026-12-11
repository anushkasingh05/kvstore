#include "kvstore/ThreadPool.hpp"

#include <stdexcept>
#include <utility>

namespace kvstore {

ThreadPool::ThreadPool(std::size_t num_threads) {
    if (num_threads == 0) {
        num_threads = 1;
    }
    workers_.reserve(num_threads);
    for (std::size_t i = 0; i < num_threads; ++i) {
        workers_.emplace_back([this] { worker_loop(); });
    }
}

ThreadPool::~ThreadPool() {
    // Hold the mutex while setting stop_ so no worker misses the state change
    // between checking the predicate and going to sleep on condition_.wait().
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        stop_ = true;
    }
    // Wake all sleeping workers so they drain remaining tasks and exit.
    condition_.notify_all();

    for (std::thread& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void ThreadPool::enqueue(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        if (stop_) {
            throw std::runtime_error("Cannot enqueue task on a stopped ThreadPool");
        }
        tasks_.push(std::move(task));
    }
    // Wake a single idle worker to pick up the newly queued task.
    condition_.notify_one();
}

void ThreadPool::worker_loop() {
    while (true) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(queue_mutex_);
            // Wait atomically releases queue_mutex_ and re-acquires it when woken.
            // The predicate guards against spurious wakeups.
            condition_.wait(lock, [this] { return stop_ || !tasks_.empty(); });

            // Exit only after all queued tasks have been drained.
            if (stop_ && tasks_.empty()) {
                return;
            }

            task = std::move(tasks_.front());
            tasks_.pop();
        }
        // Run the task outside the lock so other workers can dequeue concurrently.
        task();
    }
}

} // namespace kvstore
