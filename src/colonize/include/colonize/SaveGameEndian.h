#pragma once

// Conversion of save structures between file (little-endian) and host byte order.
// The conversion is its own inverse and does nothing on little-endian targets.
// Every multi-byte field of a serialized struct must be listed here.

#include "colonize/SaveGame.h"
#include <bit>
#include <cstring>

namespace Colonize {

template <typename T>
constexpr T le(T value) {
    if constexpr (COLONIZE_BIG_ENDIAN && sizeof(T) > 1) {
        return std::byteswap(value);
    } else {
        return value;
    }
}

namespace detail {
// Swaps one bitfield storage unit located `offset` bytes into an object.
template <typename Unit, typename T>
void swapUnit(T& object, size_t offset = 0) {
    auto* at = reinterpret_cast<unsigned char*>(&object) + offset;
    Unit unit;
    std::memcpy(&unit, at, sizeof(Unit));
    unit = le(unit);
    std::memcpy(at, &unit, sizeof(Unit));
}
} // namespace detail

#define COLONIZE_LE(field) s.field = le(s.field)
#define COLONIZE_LE_ARRAY(field) \
    for (size_t i = 0; i < std::size(s.field); ++i) s.field[i] = le(s.field[i])

inline void fixEndian(SaveGameHeader& s) {
    COLONIZE_LE(saveVersion); COLONIZE_LE(mapSizeX); COLONIZE_LE(mapSizeY);
    detail::swapUnit<uint16_t>(s, offsetof(SaveGameHeader, gameOptions));
    detail::swapUnit<uint16_t>(s, offsetof(SaveGameHeader, colonyReportOptions));
    COLONIZE_LE(isRandomMap); COLONIZE_LE(year); COLONIZE_LE(autumn); COLONIZE_LE(turn);
    COLONIZE_LE(viewMode); COLONIZE_LE(activeUnit); COLONIZE_LE(currentNation);
    COLONIZE_LE(viewingNation); COLONIZE_LE(humanNation); COLONIZE_LE(tribeCount);
    COLONIZE_LE(unitCount); COLONIZE_LE(colonyCount); COLONIZE_LE(tradeRouteCount);
    COLONIZE_LE(cheatMapRevealed); COLONIZE_LE(cheatViewingNation); COLONIZE_LE(gameActive);
    COLONIZE_LE(endOfTurnPending); COLONIZE_LE(humanTurnFlag); COLONIZE_LE_ARRAY(nationRelation);
    COLONIZE_LE(rebelSentimentPercent); COLONIZE_LE(kingRefNation);
    COLONIZE_LE(interventionAllyNation); COLONIZE_LE(secondaryForeignNation);
    COLONIZE_LE(rebelTierNotified); COLONIZE_LE_ARRAY(expeditionaryForce);
    COLONIZE_LE_ARRAY(interventionForce); COLONIZE_LE_ARRAY(europeMarketVolume);
    detail::swapUnit<uint16_t>(s, offsetof(SaveGameHeader, events));
}

inline void fixEndian(OtherData& s) {
    for (auto& v : s.nationViewport) {
        v.viewportX = le(v.viewportX);
        v.viewportY = le(v.viewportY);
        v.zoomLevel = le(v.zoomLevel);
    }
}

// The templates below serve both the runtime structs and the packed DOS records,
// which share field names (narrower DOS fields are left untouched by le()).
template <typename Colony>
    requires requires(Colony c) { c.rebelDivisor; }
void fixEndian(Colony& s) {
    COLONIZE_LE(x); COLONIZE_LE(y);
    detail::swapUnit<uint32_t>(s, offsetof(Colony, buildings));
    detail::swapUnit<uint16_t>(s, offsetof(Colony, buildings) + 4);
    detail::swapUnit<uint16_t>(s, offsetof(Colony, customHouse));
    COLONIZE_LE(warehouseOverflowMask); COLONIZE_LE(hammers); COLONIZE_LE(rushedOrBonusHammers);
    COLONIZE_LE_ARRAY(stock); COLONIZE_LE(rebelDividend); COLONIZE_LE(rebelDivisor);
}

template <typename Unit>
    requires requires(Unit u) { u.transportChain; }
void fixEndian(Unit& s) {
    COLONIZE_LE(x); COLONIZE_LE(y); COLONIZE_LE(homeSettlementIdx);
    COLONIZE_LE(gotoX); COLONIZE_LE(gotoY);
    COLONIZE_LE(transportChain.nextUnitIdx); COLONIZE_LE(transportChain.prevUnitIdx);
}

template <typename Nation>
    requires requires(Nation n) { n.kingRefTaxPool; }
void fixEndian(Nation& s) {
    COLONIZE_LE(libertyBellsTotal); COLONIZE_LE(libertyBellsLastTurn);
    COLONIZE_LE(nextFoundingFather); COLONIZE_LE(foundingFatherCount); COLONIZE_LE(ffcReserved);
    COLONIZE_LE(artilleryCount); COLONIZE_LE(boycottBitmap); COLONIZE_LE(kingRefTaxPool);
    COLONIZE_LE(netTradeRevenue); COLONIZE_LE(gold); COLONIZE_LE(crosses);
    COLONIZE_LE(crossesNeeded); COLONIZE_LE(lastSeaLaneX); COLONIZE_LE(lastSeaLaneY);
    COLONIZE_LE(lastColonyActionTurn); COLONIZE_LE(aiEuropeHorsesReserve);
    COLONIZE_LE_ARRAY(trade.nr); COLONIZE_LE_ARRAY(trade.gold);
    COLONIZE_LE_ARRAY(trade.tons); COLONIZE_LE_ARRAY(trade.tons2);
}

template <typename Tribe>
    requires requires(Tribe t) { t.growthProgress; }
void fixEndian(Tribe& s) {
    COLONIZE_LE(x); COLONIZE_LE(y); COLONIZE_LE_ARRAY(alarm);
}

template <typename Relations>
    requires requires(Relations r) { r.tribalGoldTreasury; }
void fixEndian(Relations& s) {
    COLONIZE_LE(capitalX); COLONIZE_LE(capitalY); COLONIZE_LE(horsePool);
    COLONIZE_LE(tribalGoldTreasury); COLONIZE_LE_ARRAY(stock); COLONIZE_LE_ARRAY(turnContactState);
}

inline void fixEndian(StuffData& s) {
    COLONIZE_LE_ARRAY(nationDefensePower); COLONIZE_LE_ARRAY(nationTotalColonyPop16);
    COLONIZE_LE(x); COLONIZE_LE(y); COLONIZE_LE(zoomLevel);
    COLONIZE_LE(viewportX); COLONIZE_LE(viewportY);
}

inline void fixEndian(TailData& s) {
    COLONIZE_LE_ARRAY(continentTotalTiles); COLONIZE_LE(prngState);
    COLONIZE_LE(colonyLayoutSeed); COLONIZE_LE(mapFeatureSeed);
}

inline void fixEndian(TradeRouteData& s) {
    for (auto& stop : s.entry) {
        stop.destination = le(stop.destination);
    }
}

#undef COLONIZE_LE
#undef COLONIZE_LE_ARRAY

// Whole containers. Skipped entirely on little-endian.
template <typename Range>
    requires requires(Range r) { r.begin(); r.end(); }
void fixEndian(Range& range) {
    if constexpr (COLONIZE_BIG_ENDIAN) {
        for (auto& element : range) {
            fixEndian(element);
        }
    }
}

template <typename T>
T toFileOrder(const T& value) {
    T copy = value;
    fixEndian(copy);
    return copy;
}

} // namespace Colonize
