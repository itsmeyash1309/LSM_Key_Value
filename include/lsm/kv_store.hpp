#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace lsm {

using namespace std;

class KVStore {
public:
    virtual ~KVStore() = default;

    virtual void put(string key, string value) = 0;
    [[nodiscard]] virtual optional<string> get(string_view key) const = 0;
    virtual void remove(string key) = 0;
};

} // namespace lsm
