#include "lsm/db.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <utility>

using namespace std;

namespace lsm {

DB::DB(const filesystem::path& db_dir, DBOptions options)
    : db_dir_(db_dir), options_(options), wal_(db_dir / "wal.log") {
    load_sstables();

    wal_->replay([this](WalOp op, string key, string value) {
        if (op == WalOp::Put) {
            memtable_.put(move(key), move(value));
        } else if (op == WalOp::Delete) {
            memtable_.remove(move(key));
        }
    });
}

void DB::load_sstables() {
    if (!filesystem::exists(db_dir_)) {
        return;
    }

    vector<filesystem::path> sst_paths;
    for (const auto& entry : filesystem::directory_iterator(db_dir_)) {
        if (entry.is_regular_file() && entry.path().extension() == ".sst") {
            sst_paths.push_back(entry.path());
        }
    }

    // Filenames are zero-padded (sst_000001.sst), so lexicographical order = creation order.
    sort(sst_paths.begin(), sst_paths.end());

    for (const auto& path : sst_paths) {
        sstables_.push_back(SSTable::open(path));

        const string stem = path.stem().string(); // e.g. "sst_000001"
        if (stem.rfind("sst_", 0) == 0) {
            const uint64_t id = stoull(stem.substr(4));
            if (id >= next_sst_id_) {
                next_sst_id_ = id + 1;
            }
        }
    }
}

filesystem::path DB::next_sstable_path() {
    ostringstream oss;
    oss << "sst_" << setw(6) << setfill('0') << next_sst_id_++ << ".sst";
    return db_dir_ / oss.str();
}

void DB::maybe_flush() {
    if (wal_ && memtable_.memory_usage_bytes() >= options_.memtable_flush_bytes) {
        flush();
    }
}

void DB::flush() {
    if (!wal_ || memtable_.empty()) {
        return;
    }

    sstables_.push_back(SSTable::create_from_memtable(next_sstable_path(), memtable_));
    memtable_.clear();
    wal_->clear();
}

void DB::put(string key, string value) {
    if (wal_) {
        wal_->append_put(key, value);
    }
    memtable_.put(move(key), move(value));
    maybe_flush();
}

optional<string> DB::get(string_view key) const {
    const LookupResult mem_res = memtable_.get(key);
    if (mem_res.status == LookupStatus::Found) {
        return mem_res.value;
    }
    if (mem_res.status == LookupStatus::Deleted) {
        return nullopt;
    }

    // Search SSTables from newest to oldest.
    for (auto it = sstables_.rbegin(); it != sstables_.rend(); ++it) {
        const LookupResult sst_res = it->get(key);
        if (sst_res.status == LookupStatus::Found) {
            return sst_res.value;
        }
        if (sst_res.status == LookupStatus::Deleted) {
            return nullopt;
        }
    }

    return nullopt;
}

void DB::remove(string key) {
    if (wal_) {
        wal_->append_delete(key);
    }
    memtable_.remove(move(key));
    maybe_flush();
}

const MemTable& DB::memtable() const noexcept {
    return memtable_;
}

size_t DB::memtable_bytes() const noexcept {
    return memtable_.memory_usage_bytes();
}

size_t DB::sstable_count() const noexcept {
    return sstables_.size();
}

} // namespace lsm
