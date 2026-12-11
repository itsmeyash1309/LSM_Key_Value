#include "lsm/db.hpp"

#include <iostream>
#include <string>

using namespace std;

int main() {
    lsm::DB db;

    db.put("user:1", "Alice");
    db.put("user:2", "Bob");
    db.put("user:3", "Charlie");

    if (auto val = db.get("user:2")) {
        cout << "user:2 -> " << *val << '\n';
    }

    // Overwrite an existing key
    db.put("user:2", "Bobby");
    if (auto val = db.get("user:2")) {
        cout << "user:2 (updated) -> " << *val << '\n';
    }

    // Delete a key (writes a tombstone marker)
    db.remove("user:1");
    if (!db.get("user:1").has_value()) {
        cout << "user:1 -> <deleted>\n";
    }

    // Inspect MemTable state to see sorted keys + tombstones
    cout << "\nMemTable entries (" << db.memtable().entry_count()
         << " total, " << db.memtable_bytes() << " bytes):\n";
    for (const auto& [key, value] : db.memtable().entries()) {
        cout << "  " << key << " => "
             << (value ? *value : "<TOMBSTONE>") << '\n';
    }

    return 0;
}
