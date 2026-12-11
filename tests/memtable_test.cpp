#include "lsm/db.hpp"
#include "lsm/kv_store.hpp"
#include "lsm/memtable.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using namespace std;

namespace {

void test_basic_crud() {
    lsm::DB db;
    lsm::KVStore& store = db; // Verify polymorphic KVStore interface

    // Missing key returns nullopt
    assert(!store.get("missing").has_value());

    // Insert and read
    store.put("alpha", "1");
    store.put("beta", "2");
    assert(store.get("alpha") == "1");
    assert(store.get("beta") == "2");

    // Overwrite existing key
    store.put("alpha", "100");
    assert(store.get("alpha") == "100");

    // Empty string value is valid and distinct from a tombstone
    store.put("empty_val", "");
    assert(store.get("empty_val").has_value());
    assert(store.get("empty_val") == "");
}

void test_tombstone_behavior() {
    lsm::DB db;

    db.put("k1", "v1");
    assert(db.get("k1") == "v1");

    // Remove writes a tombstone instead of erasing the entry from MemTable
    db.remove("k1");
    assert(!db.get("k1").has_value());

    // MemTable must still contain "k1" with LookupStatus::Deleted
    const lsm::LookupResult deleted_lookup = db.memtable().get("k1");
    assert(deleted_lookup.status == lsm::LookupStatus::Deleted);
    assert(!deleted_lookup.value.has_value());
    assert(db.memtable().entry_count() == 1);

    // Removing a key that was never inserted also records a tombstone
    // (crucial in LSM-trees so older SSTables don't resurface the key)
    db.remove("never_seen");
    assert(!db.get("never_seen").has_value());
    assert(db.memtable().get("never_seen").status == lsm::LookupStatus::Deleted);
    assert(db.memtable().entry_count() == 2);

    // A key not in the MemTable at all reports NotFound
    assert(db.memtable().get("truly_absent").status == lsm::LookupStatus::NotFound);

    // Re-inserting a deleted key revives it
    db.put("k1", "v1_revived");
    assert(db.get("k1") == "v1_revived");
    assert(db.memtable().get("k1").status == lsm::LookupStatus::Found);
}

void test_sorted_order() {
    lsm::MemTable mem;
    mem.put("zebra", "z");
    mem.put("apple", "a");
    mem.put("mango", "m");
    mem.remove("banana"); // Tombstones stay in sorted order too

    vector<string> keys;
    for (const auto& [k, _] : mem.entries()) {
        keys.push_back(k);
    }

    const vector<string> expected{"apple", "banana", "mango", "zebra"};
    assert(keys == expected);
}

void test_memory_accounting() {
    lsm::MemTable mem;
    assert(mem.empty());
    assert(mem.memory_usage_bytes() == 0);

    mem.put("abc", "12345"); // 3 + 5 = 8 bytes
    assert(mem.memory_usage_bytes() == 8);

    mem.put("abc", "12"); // value shrinks: 3 + 2 = 5 bytes
    assert(mem.memory_usage_bytes() == 5);

    mem.remove("abc"); // value removed, key remains as tombstone: 3 bytes
    assert(mem.memory_usage_bytes() == 3);
    assert(mem.entry_count() == 1);
}

} // namespace

int main() {
    test_basic_crud();
    cout << "[PASS] test_basic_crud\n";

    test_tombstone_behavior();
    cout << "[PASS] test_tombstone_behavior\n";

    test_sorted_order();
    cout << "[PASS] test_sorted_order\n";

    test_memory_accounting();
    cout << "[PASS] test_memory_accounting\n";

    cout << "All tests passed!\n";
    return 0;
}
