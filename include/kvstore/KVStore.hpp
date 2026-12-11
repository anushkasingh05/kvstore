#pragma once

#include <cstddef>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace kvstore {

/**
 * Thread-safe in-memory key-value store backed by std::unordered_map.
 * Every operation acquires a std::lock_guard over a single mutex so
 * concurrent worker threads cannot corrupt the underlying hash table.
 */
class KVStore {
public:
    KVStore() = default;
    ~KVStore() = default;

    // Non-copyable and non-movable because std::mutex cannot be copied or moved.
    KVStore(const KVStore&) = delete;
    KVStore& operator=(const KVStore&) = delete;
    KVStore(KVStore&&) = delete;
    KVStore& operator=(KVStore&&) = delete;

    // Insert or overwrite the value associated with key.
    void set(const std::string& key, const std::string& value);

    // Retrieve the value for key, or std::nullopt if the key does not exist.
    std::optional<std::string> get(const std::string& key) const;

    // Remove key from the store. Returns true if the key existed, false otherwise.
    bool del(const std::string& key);

    // Return the current number of stored keys.
    std::size_t size() const;

private:
    std::unordered_map<std::string, std::string> data_;
    // mutable allows const methods (get, size) to acquire the lock.
    mutable std::mutex mutex_;
};

} // namespace kvstore
