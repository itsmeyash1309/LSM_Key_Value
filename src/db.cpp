#include "lsm/db.hpp"

#include <utility>

using namespace std;

namespace lsm {

void DB::put(string key, string value) {
    memtable_.put(move(key), move(value));
}

optional<string> DB::get(string_view key) const {
    const LookupResult result = memtable_.get(key);
    if (result.status == LookupStatus::Found) {
        return result.value;
    }
    return nullopt;
}

void DB::remove(string key) {
    memtable_.remove(move(key));
}

const MemTable& DB::memtable() const noexcept {
    return memtable_;
}

size_t DB::memtable_bytes() const noexcept {
    return memtable_.memory_usage_bytes();
}

} // namespace lsm
