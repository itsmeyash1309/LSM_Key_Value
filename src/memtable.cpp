#include "lsm/memtable.hpp"

#include <utility>

using namespace std;

namespace lsm {

void MemTable::put(string key, string value) {
    auto it = table_.find(key);
    if (it != table_.end()) {
        const size_t old_value_size = it->second ? it->second->size() : 0;
        memory_usage_bytes_ -= old_value_size;
        memory_usage_bytes_ += value.size();
        it->second = move(value);
        return;
    }

    memory_usage_bytes_ += key.size() + value.size();
    table_.emplace(move(key), move(value));
}

void MemTable::remove(string key) {
    auto it = table_.find(key);
    if (it != table_.end()) {
        const size_t old_value_size = it->second ? it->second->size() : 0;
        memory_usage_bytes_ -= old_value_size;
        it->second.reset(); // mark tombstone
        return;
    }

    // Key isn't here yet, but we still need a tombstone so older layers don't return it.
    memory_usage_bytes_ += key.size();
    table_.emplace(move(key), nullopt);
}

void MemTable::clear() noexcept {
    table_.clear();
    memory_usage_bytes_ = 0;
}

LookupResult MemTable::get(string_view key) const {
    const auto it = table_.find(key);
    if (it == table_.end()) {
        return LookupResult{LookupStatus::NotFound, nullopt};
    }

    if (!it->second.has_value()) {
        return LookupResult{LookupStatus::Deleted, nullopt};
    }

    return LookupResult{LookupStatus::Found, it->second};
}

size_t MemTable::entry_count() const noexcept {
    return table_.size();
}

size_t MemTable::memory_usage_bytes() const noexcept {
    return memory_usage_bytes_;
}

bool MemTable::empty() const noexcept {
    return table_.empty();
}

const MemTable::Table& MemTable::entries() const noexcept {
    return table_;
}

} // namespace lsm
