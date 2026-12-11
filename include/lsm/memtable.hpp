#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace lsm {

using namespace std;

// Distinguish a missing key from an explicit tombstone so future SSTable
// lookups know when to stop searching older layers.
enum class LookupStatus {
    Found,
    Deleted,
    NotFound,
};

struct LookupResult {
    LookupStatus status{LookupStatus::NotFound};
    optional<string> value;
};

// In-memory sorted write buffer. Uses less<> for string_view lookups
// and nullopt to represent a tombstone.
class MemTable {
public:
    MemTable() = default;

    void put(string key, string value);
    void remove(string key);
    void clear() noexcept;
    [[nodiscard]] LookupResult get(string_view key) const;

    [[nodiscard]] size_t entry_count() const noexcept;
    [[nodiscard]] size_t memory_usage_bytes() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

    using Table = map<string, optional<string>, less<>>;
    [[nodiscard]] const Table& entries() const noexcept;

private:
    Table table_;
    size_t memory_usage_bytes_{0};
};

} // namespace lsm
