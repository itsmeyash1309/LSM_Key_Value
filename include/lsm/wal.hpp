#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>

namespace lsm {

using namespace std;

enum class WalOp : uint8_t {
    Put = 1,
    Delete = 2,
};

// Binary record layout on disk:
//   [op_type: 1B][key_len: 4B][value_len: 4B][key][value]
class WAL {
public:
    explicit WAL(filesystem::path path);

    void append_put(string_view key, string_view value);
    void append_delete(string_view key);
    void clear();

    // Replays all complete records from the start of the file.
    // If an incomplete tail record is encountered, the file is truncated
    // back to the end of the last complete record.
    void replay(const function<void(WalOp, string, string)>& on_record);

    [[nodiscard]] const filesystem::path& path() const noexcept;

private:
    void append(WalOp op, string_view key, string_view value);
    void open_for_append();

    filesystem::path path_;
    ofstream out_;
};

} // namespace lsm
