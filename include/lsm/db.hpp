#pragma once

#include "lsm/kv_store.hpp"
#include "lsm/memtable.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace lsm {

using namespace std;

class DB : public KVStore {
public:
    DB() = default;

    void put(string key, string value) override;
    [[nodiscard]] optional<string> get(string_view key) const override;
    void remove(string key) override;

    [[nodiscard]] const MemTable& memtable() const noexcept;
    [[nodiscard]] size_t memtable_bytes() const noexcept;

private:
    MemTable memtable_;
};

} // namespace lsm
