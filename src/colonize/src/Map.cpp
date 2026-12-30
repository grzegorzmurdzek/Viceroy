#include "colonize/Map.h"
#include "colonize/utils.h"
#include <fstream>
#include <stdexcept>
#include <cstring>
#include <sstream>

namespace Colonize {

// ============================================================================
// Terrain Name Helpers
// ============================================================================

static const char* kLandTerrainNames[] = {
    "Tundra", "Desert", "Plains", "Prairie",
    "Grassland", "Savannah", "Marsh", "Swamp"
};

static const char* kLandTerrainNamesForested[] = {
    "Boreal Forest", "Scrub Forest", "Mixed Forest", "Broadleaf Forest",
    "Conifer Forest", "Tropical Forest", "Wetland Forest", "Rain Forest"
};

static const char* kWaterTerrainNames[] = {
    "Arctic", "Sea", "Sea Lane", "Ocean", "Ocean", "Ocean", "Ocean", "Ocean"
};

const char* getLandTerrainName(LandTerrain terrain, bool forested) {
    int index = static_cast<int>(terrain);
    if (index < 0 || index > 7) return "Unknown";
    return forested ? kLandTerrainNamesForested[index] : kLandTerrainNames[index];
}

const char* getWaterTerrainName(WaterTerrain terrain) {
    int index = static_cast<int>(terrain);
    if (index < 0 || index > 2) return "Unknown";
    return kWaterTerrainNames[index];
}

const char* Map::getTerrainName(int tileType, bool forested, bool water) {
    if (water) {
        return kWaterTerrainNames[tileType & 0x07];
    }
    return forested ? kLandTerrainNamesForested[tileType & 0x07] : kLandTerrainNames[tileType & 0x07];
}

// ============================================================================
// Map Implementation
// ============================================================================

void Map::create(int width, int height) {
    width_ = std::clamp(width, 1, MAX_MAP_WIDTH);
    height_ = std::clamp(height, 1, MAX_MAP_HEIGHT);
    valid_ = true;
    flags_ = 0;

    int mapSize = width_ * height_;
    tiles_.resize(mapSize);
    contiguousBody_.resize(mapSize);

    // Fill with ocean by default (Sea flag 0x18 + Sea type 0x01)
    std::fill(tiles_.begin(), tiles_.end(), static_cast<uint8_t>(TerrainFeature::Sea | 0x01));
    std::fill(contiguousBody_.begin(), contiguousBody_.end(), uint8_t{0});
}

bool Map::load(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return false;
    }
    
    std::streamsize fileSize = file.tellg();
    file.seekg(0, std::ios::beg);
    if (fileSize < static_cast<std::streamsize>(sizeof(CompactMapHeader))) {
        return false;
    }

    // Read header (6 bytes) using explicit little-endian decoding
    uint8_t headerBytes[6]{};
    file.read(reinterpret_cast<char*>(headerBytes), sizeof(headerBytes));
    if (!file || file.gcount() != static_cast<std::streamsize>(sizeof(headerBytes))) {
        return false;
    }
    const uint16_t newWidth = ReadLE<uint16_t>(headerBytes + 0);
    const uint16_t newHeight = ReadLE<uint16_t>(headerBytes + 2);
    const uint16_t newFlags = ReadLE<uint16_t>(headerBytes + 4);

    // Validate dimensions
    if (newWidth == 0 || newHeight == 0 ||
        newWidth > MAX_MAP_WIDTH || newHeight > MAX_MAP_HEIGHT) {
        return false;
    }

    const int mapSize = static_cast<int>(newWidth) * static_cast<int>(newHeight);

    // Expected file size: header (6) + tiles (W*H) + skip layer (W*H) + contiguousBody (W*H)
    // = 6 + 3 * W * H
    const std::streamsize expectedSize =
        static_cast<std::streamsize>(sizeof(CompactMapHeader)) + static_cast<std::streamsize>(mapSize) * 3;
    if (fileSize < expectedSize) {
        return false;
    }

    // Read into temporaries before committing so failed loads leave prior state intact
    std::vector<uint8_t> tmpTiles(mapSize);
    file.read(reinterpret_cast<char*>(tmpTiles.data()), mapSize);
    if (!file || file.gcount() != mapSize) return false;

    std::vector<uint8_t> skipLayer(mapSize);
    file.read(reinterpret_cast<char*>(skipLayer.data()), mapSize);
    if (!file || file.gcount() != mapSize) return false;

    std::vector<uint8_t> tmpBody(mapSize);
    file.read(reinterpret_cast<char*>(tmpBody.data()), mapSize);
    if (!file || file.gcount() != mapSize) return false;

    width_ = newWidth;
    height_ = newHeight;
    flags_ = newFlags;
    tiles_ = std::move(tmpTiles);
    contiguousBody_ = std::move(tmpBody);
    valid_ = true;
    return true;
}

bool Map::save(const std::string& path) const {
    if (!valid_) return false;
    
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    
    // Write header explicitly in little-endian byte order
    const uint16_t w = static_cast<uint16_t>(width_);
    const uint16_t h = static_cast<uint16_t>(height_);
    const uint16_t f = flags_;
    const uint8_t headerBytes[6] = {
        static_cast<uint8_t>(w & 0xFF), static_cast<uint8_t>((w >> 8) & 0xFF),
        static_cast<uint8_t>(h & 0xFF), static_cast<uint8_t>((h >> 8) & 0xFF),
        static_cast<uint8_t>(f & 0xFF), static_cast<uint8_t>((f >> 8) & 0xFF)
    };
    file.write(reinterpret_cast<const char*>(headerBytes), sizeof(headerBytes));
    
    int mapSize = width_ * height_;
    
    // Write tiles
    file.write(reinterpret_cast<const char*>(tiles_.data()), mapSize);
    
    // Write skip layer (zeros)
    std::vector<uint8_t> skipLayer(mapSize, 0);
    file.write(reinterpret_cast<const char*>(skipLayer.data()), mapSize);
    
    // Write contiguousBody
    file.write(reinterpret_cast<const char*>(contiguousBody_.data()), mapSize);
    
    return file.good();
}

uint8_t Map::getTile(int x, int y) const {
    if (!isValidCoord(x, y)) {
        return 0;
    }
    int index = y * width_ + x;
    return tiles_[index];
}

void Map::setTile(int x, int y, uint8_t value) {
    if (!isValidCoord(x, y)) {
        return;
    }
    int index = y * width_ + x;
    tiles_[index] = value;
}

uint8_t Map::getContiguousBody(int x, int y) const {
    if (!isValidCoord(x, y)) {
        return 0;
    }
    int index = y * width_ + x;
    return contiguousBody_[index];
}

void Map::setContiguousBody(int x, int y, uint8_t value) {
    if (!isValidCoord(x, y)) {
        return;
    }
    int index = y * width_ + x;
    contiguousBody_[index] = value;
}

TerrainInfo Map::getTerrain(int x, int y) const {
    TerrainInfo info;
    
    if (!isValidCoord(x, y)) {
        return info;
    }
    
    uint8_t tile = getTile(x, y);
    
    // Decode terrain byte based on C# format:
    // Lower 3 bits: Terrain type (0-7)
    // Bit 3: Light forest part of forest mask
    // Bit 4: Heavy forest part of forest mask (or Sea flag when 0x18)
    // Bit 5: Hills
    // Bit 6: River  
    // Bit 7: Mountain
    
    info.tileType = tile & TerrainFeature::TerrainTypeMask;
    
    // Check if water (Sea flag = 0x18)
    uint8_t forestBits = tile & TerrainFeature::ForestMask;
    info.isWater = (forestBits == TerrainFeature::Sea);
    
    if (!info.isWater) {
        info.hasLightForest = (forestBits == TerrainFeature::LightForest);
        info.hasHeavyForest = (forestBits == TerrainFeature::HeavyForest);
    }
    
    // Physical features
    info.hasHills = (tile & TerrainFeature::Hills) != 0;
    info.hasRiver = (tile & TerrainFeature::River) != 0;
    info.hasMountain = (tile & TerrainFeature::Mountain) != 0;
    
    // Major river is both River and Mountain flags set (0xC0)
    info.hasMajorRiver = (tile & TerrainFeature::MajorRiver) == TerrainFeature::MajorRiver;
    
    return info;
}

std::string Map::generatePreview() const {
    std::ostringstream ss;
    
    // Character representation for terrain
    static const char landChars[] = "TdPpGsSm";  // Tundra, desert, Plains, prairie, Grassland, savannah, marsh, swamp
    
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            TerrainInfo terrain = getTerrain(x, y);
            
            char c;
            if (terrain.isWater) {
                if (terrain.isArctic()) {
                    c = '#';
                } else if (terrain.isSeaLane()) {
                    c = '.';
                } else {
                    c = '~';
                }
            } else {
                c = landChars[terrain.tileType & 0x07];
                if (terrain.hasForest()) {
                    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));  // Capitalize for forested
                }
                if (terrain.hasMountain && !terrain.hasMajorRiver) {
                    c = '^';
                } else if (terrain.hasHills) {
                    c = 'n';
                } else if (terrain.hasMajorRiver) {
                    c = '=';
                } else if (terrain.hasRiver) {
                    c = '-';
                }
            }
            
            ss << c;
        }
        ss << '\n';
    }
    
    return ss.str();
}

MapData Map::toSaveGameMapData() const {
    const int w = std::clamp(width_, 1, MAX_MAP_WIDTH);
    const int h = std::clamp(height_, 1, MAX_MAP_HEIGHT);
    MapData mapData(w, h);

    // The savegame format has 4 layers, map files have 3
    // Copy compact layer 0 tiles into savegame layer 0
    const size_t copyCount = std::min(tiles_.size(), mapData.layer[0].size());
    if (copyCount > 0) {
        std::memcpy(mapData.layer[0].data(), tiles_.data(), copyCount);
    }

    // Normalize Layer 0 terrain features to match MS-DOS VICEROY.EXE scenario loading
    // (e.g., AMER2.MP -> COLONY01.SAV): polar Arctic borders, east/west Sea Lanes,
    // stripping forest bits from Hills/Mountains, and normalizing HeavyForest -> LightForest.
    constexpr uint8_t kArctic = TerrainFeature::Sea | 0x00;  // 0x18
    constexpr uint8_t kSeaLane = TerrainFeature::Sea | 0x02; // 0x1A
    if (h >= 3 && w >= 4) {
        for (int y = 1; y <= h - 2; ++y) {
            const size_t rowBase = static_cast<size_t>(y) * static_cast<size_t>(w);
            mapData.layer[0][rowBase + 0].full = kSeaLane;
            mapData.layer[0][rowBase + 1].full = kSeaLane;
            mapData.layer[0][rowBase + static_cast<size_t>(w - 2)].full = kSeaLane;
            mapData.layer[0][rowBase + static_cast<size_t>(w - 1)].full = kSeaLane;
        }
    }
    for (int x = 0; x < w; ++x) {
        mapData.layer[0][static_cast<size_t>(x)].full = kArctic;
        mapData.layer[0][static_cast<size_t>(h - 1) * static_cast<size_t>(w) + static_cast<size_t>(x)].full = kArctic;
    }
    for (auto& tile : mapData.layer[0]) {
        uint8_t& t = tile.full;
        if ((t & TerrainFeature::Sea) == TerrainFeature::Sea) {
            continue;
        }
        if ((t & TerrainFeature::Hills) != 0) {
            t = static_cast<uint8_t>((t & 0xE0u) | (t & 0x07u));
        } else if ((t & TerrainFeature::ForestMask) == TerrainFeature::HeavyForest) {
            t = static_cast<uint8_t>((t & 0xE7u) | TerrainFeature::LightForest);
        }
    }

    // Populate Layer 1 flags matching MS-DOS scenario initialization:
    // Pacific Ocean (0x20) on western water tiles and open-ocean fishery suppression (0x04).
    if (w >= 3 && h >= 3) {
        const int pacificMaxX = std::max(1, w - 4);
        for (int y = 1; y <= h - 2; ++y) {
            bool rowHasLand = false;
            for (int x = 0; x < w; ++x) {
                if (!isWaterTile(mapData.layer[0][static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)].full)) {
                    rowHasLand = true;
                    break;
                }
            }
            const int rowLimit = rowHasLand ? pacificMaxX : (w / 2);
            for (int x = 0; x < rowLimit; ++x) {
                const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                const uint8_t t = mapData.layer[0][idx].full;
                if (!isWaterTile(t) || (x >= w / 2 && (t & 0x1Fu) == kSeaLane)) {
                    break;
                }
                mapData.layer[1][idx].full |= 0x20u;
            }
        }
    }

    static constexpr int kDx20[20] = {
        0, 1, 0, -1, -1, 1, 1, -1, 0, 2, 0, -2, -1, 1, -1, 1, -2, -2, 2, 2
    };
    static constexpr int kDy20[20] = {
        -1, 0, 1, 0, -1, -1, 1, 1, -2, 0, 2, 0, -2, -2, 2, 2, -1, 1, -1, 1
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!isWaterTile(mapData.layer[0][idx].full)) {
                continue;
            }
            bool nearLand = false;
            for (int k = 0; k < 20; ++k) {
                const int nx = x + kDx20[k];
                const int ny = y + kDy20[k];
                if (nx >= 0 && nx < w && ny >= 0 && ny < h) {
                    const uint8_t nt = mapData.layer[0][static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx)].full;
                    if ((nt & TerrainFeature::Sea) != TerrainFeature::Sea) {
                        nearLand = true;
                        break;
                    }
                }
            }
            if (!nearLand) {
                mapData.layer[1][idx].full |= 0x04u;
            }
        }
    }

    // Preserve contiguous continent/ocean body IDs in Layer 2 low nibble
    // while keeping high nibble = 0xF (unowned) rather than 0x0 (England).
    const size_t bodyCount = std::min(contiguousBody_.size(), mapData.layer[2].size());
    for (size_t i = 0; i < bodyCount; ++i) {
        mapData.layer[2][i].full = static_cast<uint8_t>(0xF0u | (contiguousBody_[i] & 0x0Fu));
    }

    return mapData;
}

// ============================================================================
// Utility Functions
// ============================================================================

int calculateMovementCost(const TerrainInfo& terrain) {
    // Matches NAMES.TXT @UNFORESTED / @FORESTED / @OTHER movement costs
    if (terrain.isWater) {
        return terrain.isArctic() ? 2 : 1;
    }

    if (terrain.hasMountain && !terrain.hasMajorRiver) {
        return 3;
    }
    if (terrain.hasHills) {
        return 2;
    }

    if (terrain.hasForest()) {
        // Scrub Forest (Desert+Forest) = 1; Wetland/Rain (Marsh/Swamp+Forest) = 3; others = 2
        if (terrain.tileType == 1) return 1;
        if (terrain.tileType == 6 || terrain.tileType == 7) return 3;
        return 2;
    }

    if (terrain.tileType == 6 || terrain.tileType == 7) {
        return 2; // Marsh / Swamp
    }
    return 1;
}

bool canBuildColony(const TerrainInfo& terrain) {
    if (terrain.isWater) return false;
    if (terrain.hasMountain && !terrain.hasMajorRiver) return false;
    return true;
}

bool canImprove(const TerrainInfo& terrain) {
    if (terrain.isWater) return false;
    if (terrain.hasMountain && !terrain.hasMajorRiver) return false;
    return true;
}

} // namespace Colonize
