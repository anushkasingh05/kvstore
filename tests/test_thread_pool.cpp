#include "kvstore/ThreadPool.hpp"

#include <atomic>
#include <chrono>
#include <gtest/gtest.h>
#include <thread>

namespace {

TEST(ThreadPoolTest, RunsOneHundredTasks) {
    std::atomic<int> counter{0};
    {
        kvstore::ThreadPool pool(4);
        for (int i = 0; i < 100; ++i) {
            pool.enqueue([&counter]() {
                counter.fetch_add(1, std::memory_order_relaxed);
            });
        }
    }
    EXPECT_EQ(counter.load(), 100);
}

TEST(ThreadPoolTest, DestructorWaitsForQueuedTasksToFinish) {
    std::atomic<int> completed{0};
    {
        kvstore::ThreadPool pool(2);
        for (int i = 0; i < 10; ++i) {
            pool.enqueue([&completed]() {
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
                completed.fetch_add(1, std::memory_order_relaxed);
            });
        }
        // Destructor runs here and must drain all queued tasks before returning.
    }
    EXPECT_EQ(completed.load(), 10);
}

} // namespace
