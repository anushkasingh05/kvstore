#include "kvstore/KVStore.hpp"

namespace kvstore {

void KVStore::set(const std::string& key, const std::string& value) {
    // Lock guards the map for the duration of this scope, automatically
    // unlocking on return (RAII) even if an exception were thrown.
    std::lock_guard<std::mutex> lock(mutex_);
    data_[key] = value;
}

std::optional<std::string> KVStore::get(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = data_.find(key);
    if (it == data_.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool KVStore::del(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.erase(key) > 0;
}

std::size_t KVStore::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.size();
}

} // namespace kvstore
