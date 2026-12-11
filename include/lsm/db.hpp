#pragma once

#include "lsm/kv_store.hpp"
#include "lsm/memtable.hpp"
#include "lsm/sstable.hpp"
#include "lsm/wal.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lsm {

using namespace std;

struct DBOptions {
    size_t memtable_flush_bytes{4 * 1024 * 1024}; // 4 MB
};

class DB : public KVStore {
public:
    DB() = default;
    explicit DB(const filesystem::path& db_dir, DBOptions options = {});

    void put(string key, string value) override;
    [[nodiscard]] optional<string> get(string_view key) const override;
    void remove(string key) override;

    // Flushes the active MemTable to a new SSTable and resets the WAL.
    void flush();

    [[nodiscard]] const MemTable& memtable() const noexcept;
    [[nodiscard]] size_t memtable_bytes() const noexcept;
    [[nodiscard]] size_t sstable_count() const noexcept;

private:
    void load_sstables();
    void maybe_flush();
    [[nodiscard]] filesystem::path next_sstable_path();

    filesystem::path db_dir_;
    DBOptions options_;
    MemTable memtable_;
    optional<WAL> wal_;
    vector<SSTable> sstables_; // ordered oldest -> newest
    uint64_t next_sst_id_{1};
};

} // namespace lsm
