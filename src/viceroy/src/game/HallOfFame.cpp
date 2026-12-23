#include "game/HallOfFame.h"
#include "colonize/SaveGameEndian.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace Viceroy {

HallOfFame::HallOfFame() {
    clear();
}

void HallOfFame::clear() {
    _entries.fill(HallOfFameEntry{});
}

std::string HallOfFame::resolveFilePath(const std::string& assetsPath) {
    namespace fs = std::filesystem;
    fs::path dir = assetsPath.empty() ? fs::path("assets") : fs::path(assetsPath);
    fs::path upper = dir / "HALLFAME.DAT";
    if (fs::exists(upper)) {
        return upper.string();
    }
    fs::path lower = dir / "hallfame.dat";
    if (fs::exists(lower)) {
        return lower.string();
    }
    return upper.string();
}

namespace {
// File <-> host byte order (no-op on little-endian).
void swapEntry(HallOfFameEntry& e) {
    using Colonize::le;
    e.nation = le(e.nation);
    e.inRevolution = le(e.inRevolution);
    e.wonIndependence = le(e.wonIndependence);
    e.year = le(e.year);
    e.season = le(e.season);
    e.difficulty = le(e.difficulty);
    e.score = le(e.score);
    e.ratingPercent = le(e.ratingPercent);
    e.rankIndex = le(e.rankIndex);
}
} // namespace

bool HallOfFame::loadFromFile(const std::string& filepath) {
    std::ifstream in(filepath, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    std::array<HallOfFameEntry, kMaxEntries> buf{};
    buf.fill(HallOfFameEntry{});
    in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(kFileSize));
    const std::streamsize bytesRead = in.gcount();
    if (bytesRead < static_cast<std::streamsize>(sizeof(HallOfFameEntry)) ||
        (bytesRead % static_cast<std::streamsize>(sizeof(HallOfFameEntry))) != 0) {
        return false;
    }
    for (auto& entry : buf) {
        swapEntry(entry);
    }
    _entries = buf;
    return true;
}

bool HallOfFame::saveToFile(const std::string& filepath) const {
    std::ofstream out(filepath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    auto wire = _entries;
    for (auto& entry : wire) {
        swapEntry(entry);
    }
    out.write(reinterpret_cast<const char*>(wire.data()),
              static_cast<std::streamsize>(kFileSize));
    return out.good();
}

bool HallOfFame::loadFromAssetsDir(const std::string& assetsPath) {
    return loadFromFile(resolveFilePath(assetsPath));
}

bool HallOfFame::saveToAssetsDir(const std::string& assetsPath) const {
    return saveToFile(resolveFilePath(assetsPath));
}

bool HallOfFame::recordEntry(const HallOfFameEntry& entry) {
    int idx = recordEntryWithIndex(entry);
    return idx >= 0 && idx < static_cast<int>(kMaxEntries);
}

int HallOfFame::recordEntryWithIndex(const HallOfFameEntry& entry) {
    if (!entry.isValid()) {
        return -1;
    }

    struct Candidate {
        HallOfFameEntry entry;
        bool isNew;
    };

    std::vector<Candidate> candidates;
    for (const auto& existing : getValidEntries()) {
        candidates.push_back({existing, false});
    }
    candidates.push_back({entry, true});

    // DOS 0x3AD18: sort descending by ratingPercent; existing entries stay ahead on tie.
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& a, const Candidate& b) {
                         if (a.entry.ratingPercent != b.entry.ratingPercent) {
                             return a.entry.ratingPercent > b.entry.ratingPercent;
                         }
                         return false;
                     });

    int insertedIdx = -1;
    for (size_t i = 0; i < candidates.size(); ++i) {
        if (candidates[i].isNew) {
            insertedIdx = static_cast<int>(i);
            break;
        }
    }

    clear();
    for (size_t i = 0; i < kMaxEntries && i < candidates.size(); ++i) {
        _entries[i] = candidates[i].entry;
    }
    return insertedIdx;
}

std::vector<HallOfFameEntry> HallOfFame::getValidEntries() const {
    std::vector<HallOfFameEntry> valid;
    for (const auto& e : _entries) {
        if (e.isValid()) {
            valid.push_back(e);
        }
    }
    return valid;
}

} // namespace Viceroy
