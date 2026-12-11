#include "kvstore/KVStore.hpp"

#include <gtest/gtest.h>
#include <string>
#include <thread>
#include <vector>

namespace {

TEST(KVStoreTest, SetAndGet) {
    kvstore::KVStore store;
    store.set("name", "alice");

    const auto result = store.get("name");
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, "alice");
    EXPECT_EQ(store.size(), 1U);
}

TEST(KVStoreTest, OverwriteExistingKey) {
    kvstore::KVStore store;
    store.set("color", "blue");
    store.set("color", "green");

    const auto result = store.get("color");
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(*result, "green");
    EXPECT_EQ(store.size(), 1U);
}

TEST(KVStoreTest, GetMissingKeyReturnsNullopt) {
    kvstore::KVStore store;
    EXPECT_FALSE(store.get("does_not_exist").has_value());
}

TEST(KVStoreTest, DeleteExistingAndMissingKeys) {
    kvstore::KVStore store;
    store.set("k1", "v1");

    EXPECT_TRUE(store.del("k1"));
    EXPECT_FALSE(store.get("k1").has_value());
    EXPECT_EQ(store.size(), 0U);

    // Deleting a missing key should return false.
    EXPECT_FALSE(store.del("k1"));
    EXPECT_FALSE(store.del("never_existed"));
}

TEST(KVStoreTest, ConcurrentWritesFromEightThreads) {
    kvstore::KVStore store;
    constexpr int kNumThreads = 8;
    constexpr int kKeysPerThread = 1000;

    std::vector<std::thread> threads;
    threads.reserve(kNumThreads);

    for (int t = 0; t < kNumThreads; ++t) {
        threads.emplace_back([&store, t]() {
            for (int i = 0; i < kKeysPerThread; ++i) {
                const std::string key = "t" + std::to_string(t) + "_k" + std::to_string(i);
                const std::string val = "val_" + std::to_string(i);
                store.set(key, val);
            }
        });
    }

    for (auto& th : threads) {
        th.join();
    }

    EXPECT_EQ(store.size(), static_cast<std::size_t>(kNumThreads * kKeysPerThread));
}

} // namespace
