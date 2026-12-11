#pragma once

#include "lsm/memtable.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace lsm {

using namespace std;

// Sparse index entry pointing to the start of a data block.
struct IndexEntry {
    string first_key;
    uint64_t offset{0};
    uint32_t size{0};
};

// Immutable sorted table on disk.
// Layout: [Data Block 0]...[Data Block N][Sparse Index Block][Footer (20B)]
class SSTable {
public:
    static constexpr size_t kTargetBlockBytes = 4096;
    static constexpr uint64_t kMagic = 0x4C534D5353543031ULL; // "LSMSST01"
    static constexpr size_t kFooterSize = sizeof(uint64_t) + sizeof(uint32_t) + sizeof(uint64_t);

    // Writes a sorted MemTable to a new SSTable file and returns an opened handle.
    static SSTable create_from_memtable(const filesystem::path& path,
                                        const MemTable& memtable,
                                        size_t block_size = kTargetBlockBytes);

    // Opens an existing SSTable file and loads its sparse index into memory.
    static SSTable open(const filesystem::path& path);

    [[nodiscard]] LookupResult get(string_view key) const;
    [[nodiscard]] const filesystem::path& path() const noexcept;
    [[nodiscard]] const vector<IndexEntry>& index() const noexcept;

private:
    SSTable(filesystem::path path, vector<IndexEntry> index);

    filesystem::path path_;
    vector<IndexEntry> index_;
};

} // namespace lsm
