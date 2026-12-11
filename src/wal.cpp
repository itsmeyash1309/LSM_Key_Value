#include "lsm/wal.hpp"

#include <array>
#include <stdexcept>

using namespace std;

namespace lsm {

namespace {

constexpr size_t kHeaderSize = sizeof(uint8_t) + sizeof(uint32_t) + sizeof(uint32_t);

void append_u32(string& buf, uint32_t v) {
    for (int i = 0; i < 4; ++i) {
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

} // namespace

WAL::WAL(filesystem::path path) : path_(move(path)) {
    if (path_.has_parent_path()) {
        filesystem::create_directories(path_.parent_path());
    }
}

void WAL::open_for_append() {
    if (out_.is_open()) {
        return;
    }
    out_.open(path_, ios::binary | ios::app);
    if (!out_) {
        throw runtime_error("failed to open WAL for append: " + path_.string());
    }
}

void WAL::append_put(string_view key, string_view value) {
    append(WalOp::Put, key, value);
}

void WAL::append_delete(string_view key) {
    append(WalOp::Delete, key, "");
}

void WAL::clear() {
    if (out_.is_open()) {
        out_.close();
    }
    if (filesystem::exists(path_)) {
        filesystem::resize_file(path_, 0);
    }
    open_for_append();
}

void WAL::append(WalOp op, string_view key, string_view value) {
    open_for_append();

    string record;
    record.reserve(kHeaderSize + key.size() + value.size());
    record.push_back(static_cast<char>(op));
    append_u32(record, static_cast<uint32_t>(key.size()));
    append_u32(record, static_cast<uint32_t>(value.size()));
    record.append(key);
    record.append(value);

    out_.write(record.data(), static_cast<streamsize>(record.size()));
    out_.flush();
    if (!out_) {
        throw runtime_error("failed to write WAL record");
    }
}

void WAL::replay(const function<void(WalOp, string, string)>& on_record) {
    if (out_.is_open()) {
        out_.close();
    }

    if (!filesystem::exists(path_)) {
        open_for_append();
        return;
    }

    const uintmax_t file_size = filesystem::file_size(path_);
    ifstream in(path_, ios::binary);
    if (!in) {
        throw runtime_error("failed to open WAL for replay: " + path_.string());
    }

    uintmax_t valid_offset = 0;

    while (valid_offset < file_size) {
        array<char, kHeaderSize> hdr{};
        in.read(hdr.data(), static_cast<streamsize>(hdr.size()));
        if (in.gcount() != static_cast<streamsize>(hdr.size())) {
            break; // partial header at tail
        }

        const uint8_t raw_op = static_cast<uint8_t>(hdr[0]);
        const uint32_t key_len = read_u32(hdr.data() + 1);
        const uint32_t val_len = read_u32(hdr.data() + 5);

        if (raw_op != static_cast<uint8_t>(WalOp::Put) &&
            raw_op != static_cast<uint8_t>(WalOp::Delete)) {
            break;
        }

        const uintmax_t body_len = static_cast<uintmax_t>(key_len) + static_cast<uintmax_t>(val_len);
        if (valid_offset + kHeaderSize + body_len > file_size) {
            break; // incomplete payload at tail
        }

        string key(key_len, '\0');
        if (key_len > 0) {
            in.read(key.data(), static_cast<streamsize>(key_len));
            if (in.gcount() != static_cast<streamsize>(key_len)) {
                break;
            }
        }

        string value(val_len, '\0');
        if (val_len > 0) {
            in.read(value.data(), static_cast<streamsize>(val_len));
            if (in.gcount() != static_cast<streamsize>(val_len)) {
                break;
            }
        }

        on_record(static_cast<WalOp>(raw_op), move(key), move(value));
        valid_offset += kHeaderSize + body_len;
    }

    in.close();

    if (valid_offset < file_size) {
        filesystem::resize_file(path_, valid_offset);
    }

    open_for_append();
}

const filesystem::path& WAL::path() const noexcept {
    return path_;
}

} // namespace lsm
