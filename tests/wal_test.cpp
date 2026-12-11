#include "lsm/db.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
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

void test_wal_persistence_and_replay() {
    TempDir dir("lsm_test_wal_replay");

    {
        lsm::DB db(dir.path);
        db.put("a", "1");
        db.put("b", "2");
        db.put("a", "10");
        db.remove("b");
    }

    {
        lsm::DB db(dir.path);
        assert(db.get("a") == "10");
        assert(!db.get("b").has_value());
        assert(db.memtable().get("b").status == lsm::LookupStatus::Deleted);
    }
}

void test_crash_recovery_partial_header() {
    TempDir dir("lsm_test_wal_partial_header");
    const filesystem::path wal_path = dir.path / "wal.log";

    {
        lsm::DB db(dir.path);
        db.put("k1", "v1");
        db.put("k2", "v2");
        db.remove("k1");
    }

    const uintmax_t clean_size = filesystem::file_size(wal_path);

    // Simulate a crash mid-header (only 4 of 9 header bytes written)
    {
        ofstream out(wal_path, ios::binary | ios::app);
        const char partial_hdr[] = {'\x01', '\x05', '\x00', '\x00'};
        out.write(partial_hdr, sizeof(partial_hdr));
    }
    assert(filesystem::file_size(wal_path) > clean_size);

    {
        lsm::DB db(dir.path);
        assert(!db.get("k1").has_value());
        assert(db.memtable().get("k1").status == lsm::LookupStatus::Deleted);
        assert(db.get("k2") == "v2");
        assert(filesystem::file_size(wal_path) == clean_size);

        db.put("k3", "v3");
    }

    {
        lsm::DB db(dir.path);
        assert(db.get("k2") == "v2");
        assert(db.get("k3") == "v3");
        assert(!db.get("k1").has_value());
    }
}

void test_crash_recovery_partial_payload() {
    TempDir dir("lsm_test_wal_partial_payload");
    const filesystem::path wal_path = dir.path / "wal.log";

    uintmax_t size_after_first = 0;
    {
        lsm::DB db(dir.path);
        db.put("good", "value");
        size_after_first = filesystem::file_size(wal_path);
        db.put("incomplete_key", "incomplete_value");
    }

    // Truncate the second record mid-payload so key_len + val_len exceeds EOF
    const uintmax_t full_size = filesystem::file_size(wal_path);
    filesystem::resize_file(wal_path, full_size - 5);

    {
        lsm::DB db(dir.path);
        assert(db.get("good") == "value");
        assert(!db.get("incomplete_key").has_value());
        assert(filesystem::file_size(wal_path) == size_after_first);
    }
}

} // namespace

int main() {
    test_wal_persistence_and_replay();
    cout << "[PASS] test_wal_persistence_and_replay\n";

    test_crash_recovery_partial_header();
    cout << "[PASS] test_crash_recovery_partial_header\n";

    test_crash_recovery_partial_payload();
    cout << "[PASS] test_crash_recovery_partial_payload\n";

    cout << "All WAL tests passed!\n";
    return 0;
}
