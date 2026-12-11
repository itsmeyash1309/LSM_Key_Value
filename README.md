# lsm

Simple embedded key-value store in C++20, modeled after LevelDB.

Currently implements the `KVStore` interface (`put`, `get`, `remove`) backed by an in-memory sorted `MemTable` with tombstone deletions.

## Build & Test

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/lsm_demo
```
