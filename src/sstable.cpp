#include "lsm/sstable.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>

using namespace std;

namespace lsm {

namespace {

constexpr uint8_t kOpPut = 1;
constexpr uint8_t kOpDelete = 2;

void append_u32(string& buf, uint32_t v) {
    for (int i = 0; i < 4; ++i) {
        buf.push_back(static_cast<char>((v >> (i * 8)) & 0xFF));
    }
}

void append_u64(string& buf, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        buf.push_back(static_cast<char>((v >> (i * 8)) & 0xFF));
    }
}

uint32_t read_u32(const char* p) noexcept {
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        v |= static_cast<uint32_t>(static_cast<uint8_t>(p[i])) << (i * 8);
    }
    return v;
}

uint64_t read_u64(const char* p) noexcept {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= static_cast<uint64_t>(static_cast<uint8_t>(p[i])) << (i * 8);
    }
    return v;
}

} // namespace

SSTable::SSTable(filesystem::path path, vector<IndexEntry> index)
    : path_(move(path)), index_(move(index)) {}

SSTable SSTable::create_from_memtable(const filesystem::path& path,
                                      const MemTable& memtable,
                                      size_t block_size) {
    if (path.has_parent_path()) {
        filesystem::create_directories(path.parent_path());
    }

    ofstream out(path, ios::binary | ios::trunc);
    if (!out) {
        throw runtime_error("failed to create SSTable: " + path.string());
    }

    vector<IndexEntry> index;
    string block_buf;
    string block_first_key;
    uint64_t current_offset = 0;

    auto flush_block = [&]() {
        if (block_buf.empty()) {
            return;
        }
        out.write(block_buf.data(), static_cast<streamsize>(block_buf.size()));
        index.push_back(IndexEntry{
            move(block_first_key),
            current_offset,
            static_cast<uint32_t>(block_buf.size()),
        });
        current_offset += block_buf.size();
        block_buf.clear();
        block_first_key.clear();
    };

    for (const auto& [key, val_opt] : memtable.entries()) {
        if (block_buf.empty()) {
            block_first_key = key;
        }

        const uint8_t op = val_opt.has_value() ? kOpPut : kOpDelete;
        const string_view val = val_opt ? string_view(*val_opt) : string_view{};

        block_buf.push_back(static_cast<char>(op));
        append_u32(block_buf, static_cast<uint32_t>(key.size()));
        append_u32(block_buf, static_cast<uint32_t>(val.size()));
        block_buf.append(key);
        block_buf.append(val);

        if (block_buf.size() >= block_size) {
            flush_block();
        }
    }
    flush_block();

    // Write sparse index block
    const uint64_t index_offset = current_offset;
    string index_buf;
    append_u32(index_buf, static_cast<uint32_t>(index.size()));
    for (const auto& entry : index) {
        append_u32(index_buf, static_cast<uint32_t>(entry.first_key.size()));
        index_buf.append(entry.first_key);
        append_u64(index_buf, entry.offset);
        append_u32(index_buf, entry.size);
    }
    out.write(index_buf.data(), static_cast<streamsize>(index_buf.size()));

    // Write fixed-size footer
    string footer;
    footer.reserve(kFooterSize);
    append_u64(footer, index_offset);
    append_u32(footer, static_cast<uint32_t>(index_buf.size()));
    append_u64(footer, kMagic);
    out.write(footer.data(), static_cast<streamsize>(footer.size()));
    out.flush();

    if (!out) {
        throw runtime_error("failed while writing SSTable: " + path.string());
    }

    return SSTable(path, move(index));
}

SSTable SSTable::open(const filesystem::path& path) {
    const uintmax_t file_size = filesystem::file_size(path);
    if (file_size < kFooterSize) {
        throw runtime_error("corrupt SSTable (too small): " + path.string());
    }

    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("failed to open SSTable: " + path.string());
    }

    in.seekg(static_cast<streamoff>(file_size - kFooterSize));
    array<char, kFooterSize> footer{};
    in.read(footer.data(), static_cast<streamsize>(footer.size()));
    if (!in) {
        throw runtime_error("failed to read SSTable footer: " + path.string());
    }

    const uint64_t index_offset = read_u64(footer.data());
    const uint32_t index_size = read_u32(footer.data() + 8);
    const uint64_t magic = read_u64(footer.data() + 12);

    if (magic != kMagic) {
        throw runtime_error("invalid SSTable magic number: " + path.string());
    }
    if (index_offset + index_size + kFooterSize != file_size) {
        throw runtime_error("corrupt SSTable index bounds: " + path.string());
    }

    string index_buf(index_size, '\0');
    in.seekg(static_cast<streamoff>(index_offset));
    in.read(index_buf.data(), static_cast<streamsize>(index_size));
    if (!in) {
        throw runtime_error("failed to read SSTable index: " + path.string());
    }

    size_t pos = 0;
    auto need = [&](size_t n) {
        if (pos + n > index_buf.size()) {
            throw runtime_error("corrupt SSTable index entry: " + path.string());
        }
    };

    need(4);
    const uint32_t count = read_u32(index_buf.data() + pos);
    pos += 4;

    vector<IndexEntry> index;
    index.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        need(4);
        const uint32_t klen = read_u32(index_buf.data() + pos);
        pos += 4;

        need(klen + 8 + 4);
        IndexEntry entry;
        entry.first_key.assign(index_buf.data() + pos, klen);
        pos += klen;
        entry.offset = read_u64(index_buf.data() + pos);
        pos += 8;
        entry.size = read_u32(index_buf.data() + pos);
        pos += 4;
        index.push_back(move(entry));
    }

    return SSTable(path, move(index));
}

LookupResult SSTable::get(string_view key) const {
    if (index_.empty() || key < index_.front().first_key) {
        return LookupResult{LookupStatus::NotFound, nullopt};
    }

    // Find the first block whose first_key > key, then step back one block.
    auto it = upper_bound(index_.begin(), index_.end(), key,
                          [](string_view k, const IndexEntry& e) {
                              return k < e.first_key;
                          });
    const IndexEntry& block = *(--it);

    ifstream in(path_, ios::binary);
    if (!in) {
        throw runtime_error("failed to open SSTable for read: " + path_.string());
    }

    string buf(block.size, '\0');
    in.seekg(static_cast<streamoff>(block.offset));
    in.read(buf.data(), static_cast<streamsize>(block.size));
    if (!in) {
        throw runtime_error("failed to read SSTable data block: " + path_.string());
    }

    size_t pos = 0;
    while (pos + 9 <= buf.size()) {
        const uint8_t op = static_cast<uint8_t>(buf[pos]);
        const uint32_t klen = read_u32(buf.data() + pos + 1);
        const uint32_t vlen = read_u32(buf.data() + pos + 5);
        pos += 9;

        if (pos + klen + vlen > buf.size()) {
            break;
        }

        const string_view entry_key(buf.data() + pos, klen);
        const string_view entry_val(buf.data() + pos + klen, vlen);
        pos += klen + vlen;

        if (entry_key == key) {
            if (op == kOpDelete) {
                return LookupResult{LookupStatus::Deleted, nullopt};
            }
            return LookupResult{LookupStatus::Found, string(entry_val)};
        }

        // Entries in a block are sorted, so we can stop early once past key.
        if (entry_key > key) {
            break;
        }
    }

    return LookupResult{LookupStatus::NotFound, nullopt};
}

const filesystem::path& SSTable::path() const noexcept {
    return path_;
}

const vector<IndexEntry>& SSTable::index() const noexcept {
    return index_;
}

} // namespace lsm
