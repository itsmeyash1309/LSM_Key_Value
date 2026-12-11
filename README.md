# LSM-KV (LevelDB-Style Key-Value Store)

A clean, modern C++20 embedded Key-Value storage engine modeled after LevelDB, designed for learning LSM-tree internals step by step.

## Project Structure

```text
.
├── CMakeLists.txt
├── include/lsm/
│   ├── kv_store.hpp   # Abstract KVStore interface (put, get, remove)
│   ├── memtable.hpp   # In-memory sorted MemTable with tombstone markers
│   └── db.hpp         # DB implementation backed by MemTable
├── src/
│   ├── memtable.cpp
│   └── db.cpp
├── examples/
│   └── main.cpp       # Small demo showing CRUD + tombstones
└── tests/
    └── memtable_test.cpp
```

## Key Concepts Implemented

- **Sorted `MemTable` (`std::map` + `std::less<>`)**: Keeps keys sorted lexicographically (ready for future SSTable flushes) and supports zero-allocation `std::string_view` lookups.
- **Tombstone Deletions**: `remove(key)` writes `std::nullopt` instead of erasing the entry from the map. `MemTable::get()` distinguishes between `Found`, `Deleted` (tombstone), and `NotFound` so future on-disk SSTable layers will not resurface deleted keys.
- **Memory Accounting**: Tracks approximate byte usage in `MemTable::memory_usage_bytes()` to know when a MemTable is ready to flush.

## Build & Run

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/lsm_demo
```
