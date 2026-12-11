#include "lsm/db.hpp"
#include "lsm/sstable.hpp"

#include <cassert>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

using namespace std;

namespace {

struct TempDir {
    filesystem::path path;

    explicit TempDir(const string& name)
        : path(filesystem::temp_directory_path() / name) {
        filesystem::remove_all(path);
        filesystem::create_directories(path);
    }

    ~TempDir() {
        error_code ec;
        filesystem::remove_all(path, ec);
    }
};

string make_key(int i) {
    ostringstream oss;
    oss << "key_" << setw(4) << setfill('0') << i;
    return oss.str();
}

void test_sstable_sparse_index_and_binary_search() {
    TempDir dir("lsm_test_sstable_index");
    const filesystem::path sst_path = dir.path / "test.sst";

    lsm::MemTable mem;
    for (int i = 0; i < 100; ++i) {
        if (i % 10 == 5) {
            mem.remove(make_key(i));
        } else {
            mem.put(make_key(i), "val_" + to_string(i));
        }
    }

    // Small block size (128B) forces multiple data blocks and sparse index entries.
    lsm::SSTable::create_from_memtable(sst_path, mem, 128);
    lsm::SSTable sst = lsm::SSTable::open(sst_path);

    assert(sst.index().size() > 5);

    // Keys before range and between keys
    assert(sst.get("aaa").status == lsm::LookupStatus::NotFound);
    assert(sst.get("key_0050_extra").status == lsm::LookupStatus::NotFound);
    assert(sst.get("zzz").status == lsm::LookupStatus::NotFound);

    for (int i = 0; i < 100; ++i) {
        const auto res = sst.get(make_key(i));
        if (i % 10 == 5) {
            assert(res.status == lsm::LookupStatus::Deleted);
        } else {
            assert(res.status == lsm::LookupStatus::Found);
            assert(res.value == "val_" + to_string(i));
        }
    }
}

void test_auto_flush_and_wal_reset() {
    TempDir dir("lsm_test_auto_flush");
    const filesystem::path wal_path = dir.path / "wal.log";

    {
        lsm::DB db(dir.path, lsm::DBOptions{.memtable_flush_bytes = 128});

        for (int i = 0; i < 30; ++i) {
            db.put(make_key(i), string(20, static_cast<char>('a' + (i % 26))));
        }

        assert(db.sstable_count() >= 2);
        assert(db.memtable_bytes() < 128);
        assert(filesystem::file_size(wal_path) < 256);

        for (int i = 0; i < 30; ++i) {
            assert(db.get(make_key(i)) == string(20, static_cast<char>('a' + (i % 26))));
        }
    }

    // Reopen from disk: all SSTables + remaining WAL entries should be intact.
    {
        lsm::DB db(dir.path, lsm::DBOptions{.memtable_flush_bytes = 128});
        assert(db.sstable_count() >= 2);
        for (int i = 0; i < 30; ++i) {
            assert(db.get(make_key(i)) == string(20, static_cast<char>('a' + (i % 26))));
        }
    }
}

void test_newest_to_oldest_and_tombstone_shadowing() {
    TempDir dir("lsm_test_shadowing");

    {
        lsm::DB db(dir.path);

        // SSTable 1 (oldest)
        db.put("k1", "old_val");
        db.put("k2", "keep_then_delete_in_mem");
        db.put("k3", "old_k3");
        db.flush();

        // SSTable 2 (newer)
        db.put("k1", "new_val");
        db.remove("k3"); // tombstone in SSTable 2
        db.flush();

        // Active MemTable (newest)
        db.remove("k2"); // tombstone in MemTable

        assert(db.sstable_count() == 2);
        assert(db.get("k1") == "new_val");
        assert(!db.get("k2").has_value());
        assert(!db.get("k3").has_value());
    }

    // Verify after restart
    {
        lsm::DB db(dir.path);
        assert(db.sstable_count() == 2);
        assert(db.get("k1") == "new_val");
        assert(!db.get("k2").has_value());
        assert(!db.get("k3").has_value());
    }
}

} // namespace

int main() {
    test_sstable_sparse_index_and_binary_search();
    cout << "[PASS] test_sstable_sparse_index_and_binary_search\n";

    test_auto_flush_and_wal_reset();
    cout << "[PASS] test_auto_flush_and_wal_reset\n";

    test_newest_to_oldest_and_tombstone_shadowing();
    cout << "[PASS] test_newest_to_oldest_and_tombstone_shadowing\n";

    cout << "All SSTable tests passed!\n";
    return 0;
}
