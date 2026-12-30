#include "game/RandomSeed.h"
#include "game/CombatSystem.h"
#include "game/FogOfWarSystem.h"
#include "game/NativeSystem.h"
#include "game/MovementSystem.h"
#include "game/UnitActionSystem.h"
#include "game/ai/ClassicDiplomacyStrategy.h"
#include "models/Colony.h"
#include "colonize/SaveGame.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <random>

namespace Viceroy {

static bool isMilitaryLandUnit(uint8_t type) {
    const auto t = static_cast<Colonize::UnitType>(type);
    return t == Colonize::UnitType::Soldier ||
           t == Colonize::UnitType::Dragoon ||
           t == Colonize::UnitType::Artillery ||
           t == Colonize::UnitType::ToryRegular ||
           t == Colonize::UnitType::ToryCavalry ||
           t == Colonize::UnitType::ContinentalArmy ||
           t == Colonize::UnitType::ContinentalCavalry ||
           t == Colonize::UnitType::Brave ||
           t == Colonize::UnitType::ArmedBrave ||
           t == Colonize::UnitType::MountedBrave ||
           t == Colonize::UnitType::MountedWarrior;
}

static bool isToryUnit(const GameState& state, const Colonize::UnitData& u) {
    return UnitActionSystem::isREFUnit(state, u);
}

static const Colonize::TerrainType* getTerrainAtTile(
    int tileX, int tileY,
    const GameState& gameState,
    const Colonize::GameData* gameData
) {
    if (!gameData) {
        gameData = gameState.getGameData();
    }
    if (!gameData) {
        return nullptr;
    }
    if (tileX < 0 || tileX >= gameState.getMapWidth() || tileY < 0 || tileY >= gameState.getMapHeight()) {
        return nullptr;
    }
    const uint8_t l0 = gameState.getTile(0, tileX, tileY).full;
    if (tileY == 0 || tileY == gameState.getMapHeight() - 1 || Colonize::isArcticTile(l0)) {
        if (!gameData->getOtherTerrain().empty()) {
            return &gameData->getOtherTerrain()[0]; // Arctic
        }
        return nullptr;
    }

    const uint8_t forestBits = l0 & 0x18;
    const bool isWater = Colonize::isWaterTile(l0);
    if (isWater) {
        const int seaType = (l0 & 0x07);
        if (seaType == 2 && gameData->getOtherTerrain().size() > 2) {
            return &gameData->getOtherTerrain()[2]; // Sea Lane
        }
        if (gameData->getOtherTerrain().size() > 1) {
            return &gameData->getOtherTerrain()[1]; // Ocean
        }
        return nullptr;
    }

    const bool isMountain = (l0 & 0xA0) == 0xA0;
    if (isMountain && gameData->getOtherTerrain().size() > 3) {
        return &gameData->getOtherTerrain()[3]; // Mountains
    }

    const bool isForest = (forestBits == 0x08 || forestBits == 0x10);
    const bool isHill = !isForest && (l0 & 0x20) != 0 && (l0 & 0x80) == 0;
    if (isHill && gameData->getOtherTerrain().size() > 4) {
        return &gameData->getOtherTerrain()[4]; // Hills
    }

    const int baseType = (l0 & 0x07);
    if (isForest) {
        if (baseType < static_cast<int>(gameData->getForestedTerrain().size())) {
            return &gameData->getForestedTerrain()[baseType];
        }
    } else {
        if (baseType < static_cast<int>(gameData->getUnforestedTerrain().size())) {
            return &gameData->getUnforestedTerrain()[baseType];
        }
    }
    return nullptr;
}

static int selectBestDefenderOnTile(
    const GameState& state,
    const Colonize::GameData& gameData,
    int toX, int toY,
    int attackingUnitIndex
) {
    int bestDefenderIdx = -1;
    bool bestIsMilitary = false;
    float bestDefenseValue = -1.0f;

    const auto* col = state.getColonyAt(toX, toY);
    const auto* attacker = (attackingUnitIndex >= 0) ? state.getUnit(attackingUnitIndex) : nullptr;
    const bool hasExplicitAttacker = (attacker != nullptr && attacker->type != 0xFF);
    const bool attackerIsNaval = hasExplicitAttacker && MovementSystem::isNavalUnit(gameData, attacker->type);
    const bool isWaterNoColony = (col == nullptr && MovementSystem::isWaterTile(state, toX, toY));

    const auto& units = state.getUnits();
    for (size_t i = 0; i < units.size(); ++i) {
        if (static_cast<int>(i) == attackingUnitIndex) {
            continue;
        }
        const auto& u = units[i];
        if (u.type == 0xFF || u.isInEuropeOrTransit() || u.x != toX || u.y != toY) {
            continue;
        }
        const bool uIsNaval = MovementSystem::isNavalUnit(gameData, u.type);
        if (hasExplicitAttacker) {
            if (uIsNaval != attackerIsNaval) {
                continue;
            }
        } else if (col != nullptr && uIsNaval) {
            continue;
        }

        // Land units carried aboard ships (or on water without a colony) cannot defend in land combat
        if (!uIsNaval &&
            ((!attackerIsNaval && isWaterNoColony) ||
             MovementSystem::getCarrierUnitIndex(state, gameData, static_cast<int>(i)) >= 0)) {
            continue;
        }

        if (col) {
            const bool colIsRef = UnitActionSystem::isRefOccupiedColony(state, *col);
            const bool unitIsRef = isToryUnit(state, u);
            const bool attackerFriendlyToCol =
                hasExplicitAttacker &&
                (col->nation == attacker->owner) &&
                (!state.isRevolution() || (isToryUnit(state, *attacker) == colIsRef));
            if (attackerFriendlyToCol) {
                const bool hostileToAttacker =
                    (u.owner != attacker->owner) ||
                    (state.isRevolution() && (isToryUnit(state, *attacker) != unitIsRef));
                if (!hostileToAttacker) {
                    continue;
                }
            } else if (u.owner != col->nation) {
                if (!(state.isRevolution() && colIsRef && unitIsRef)) {
                    continue;
                }
            } else if (state.isRevolution() && unitIsRef != colIsRef) {
                continue;
            }
        } else if (hasExplicitAttacker && u.owner == attacker->owner) {
            const bool revHostile = state.isRevolution() &&
                                    (isToryUnit(state, *attacker) != isToryUnit(state, u));
            if (!revHostile) {
                continue;
            }
        }

        // Armed/military units (attack > 0) always defend before non-military units (Treasure, Wagon, Colonist, etc.)
        const bool isMilitary = (CombatSystem::getBaseAttack(gameData, u.type) > 0.0f);
        float defScore = CombatSystem::getBaseDefense(gameData, u.type);
        if (u.type == static_cast<uint8_t>(Colonize::UnitType::Artillery) && u.isDamaged()) {
            defScore = std::max(1.0f, defScore - 2.0f);
        }
        if (CombatSystem::isVeteran(u)) {
            defScore *= 1.5f;
        }
        if (u.order == UnitActionSystem::kOrderFortified &&
            !MovementSystem::isNavalUnit(gameData, u.type)) {
            defScore *= 1.5f;
        }
        if (u.type == static_cast<uint8_t>(Colonize::UnitType::Privateer) &&
            state.hasFoundingFather(u.owner, Colonize::FoundingFatherId::FrancisDrake)) {
            defScore *= 1.5f;
        }
        if (MovementSystem::isNavalUnit(gameData, u.type) && u.holdsOccupied > 0) {
            defScore *= std::max(0.1f, 1.0f - 0.125f * static_cast<float>(u.holdsOccupied));
        }
        if (u.type == static_cast<uint8_t>(Colonize::UnitType::Artillery)) {
            const bool isArtFortified =
                (u.order == UnitActionSystem::kOrderFortify ||
                 u.order == UnitActionSystem::kOrderFortified);
            if (col != nullptr) {
                defScore *= 2.0f;
            } else if (!isArtFortified) {
                defScore *= 0.25f;
            }
        }

        const bool betterTier = (isMilitary && !bestIsMilitary);
        const bool sameTierBetterScore = (isMilitary == bestIsMilitary) && (defScore > bestDefenseValue);
        if (bestDefenderIdx < 0 || betterTier || sameTierBetterScore) {
            bestDefenderIdx = static_cast<int>(i);
            bestIsMilitary = isMilitary;
            bestDefenseValue = defScore;
        }
    }

    return bestDefenderIdx;
}

// =============================================================================
// 1. Diplomatic Stance & Hostility Detection
// =============================================================================

bool CombatSystem::isAtWar(const GameState& state, uint8_t nationA, uint8_t nationB) {
    if (nationA == nationB) {
        return false;
    }

    const bool isAIndian = (nationA >= 4);
    const bool isBIndian = (nationB >= 4);

    if (isAIndian && isBIndian) {
        return false;
    }

    if (isAIndian || isBIndian) {
        const uint8_t indNation = isAIndian ? nationA : nationB;
        const uint8_t euroNation = isAIndian ? nationB : nationA;
        return NativeSystem::getAttitude(state, indNation, euroNation) == TribalAttitude::War;
    }

    if (nationA < Colonize::NUM_NATIONS && nationB < Colonize::NUM_NATIONS) {
        const auto& natA = state.getNation(nationA);
        const auto& natB = state.getNation(nationB);
        const uint8_t relAB = natA.euroRelation[nationB];
        const uint8_t relBA = natB.euroRelation[nationA];

        // Active mutual peace treaty (0x40 on both) means not at war
        if ((relAB & Colonize::kEuroRelPeaceTreaty) != 0 &&
            (relBA & Colonize::kEuroRelPeaceTreaty) != 0) {
            return false;
        }

        // Explicit MS-DOS war/hostility bits (0x02 hostile, 0x08 war intent, 0x10 King's war).
        // Note: 0x80 is Privateer piracy suspicion (kEuroRelPiracy), NOT war.
        constexpr uint8_t kWarBits =
            Colonize::kEuroRelHostile | Colonize::kEuroRelWarIntent | Colonize::kEuroRelKingsWar;
        if ((relAB & kWarBits) != 0 || (relBA & kWarBits) != 0) {
            return true;
        }

        // Met on both sides (0x20) with neither active peace (0x40) nor broken-treaty flag (0x01)
        if ((relAB & Colonize::kEuroRelMet) != 0 &&
            (relBA & Colonize::kEuroRelMet) != 0 &&
            (relAB & Colonize::kEuroRelPeaceTreaty) == 0 &&
            (relBA & Colonize::kEuroRelPeaceTreaty) == 0 &&
            (relAB & Colonize::kEuroRelBrokenTreaty) == 0 &&
            (relBA & Colonize::kEuroRelBrokenTreaty) == 0) {
            return true;
        }

        if ((state.getPlayer(nationA).diplomacy & (1 << nationB)) != 0 ||
            (state.getPlayer(nationB).diplomacy & (1 << nationA)) != 0) {
            return true;
        }
    }

    return false;
}

void CombatSystem::setWar(GameState& state, uint8_t nationA, uint8_t nationB, bool atWar) {
    if (nationA == nationB) {
        return;
    }

    const bool isAIndian = (nationA >= 4);
    const bool isBIndian = (nationB >= 4);

    if (isAIndian || isBIndian) {
        const uint8_t indNation = isAIndian ? nationA : nationB;
        const uint8_t euroNation = isAIndian ? nationB : nationA;
        NativeSystem::setAttitude(state, indNation, euroNation,
                                  atWar ? TribalAttitude::War : TribalAttitude::Content);
        return;
    }

    if (nationA < Colonize::NUM_NATIONS && nationB < Colonize::NUM_NATIONS) {
        auto& natA = state.getNation(nationA);
        auto& natB = state.getNation(nationB);
        constexpr uint8_t kClearWarBits =
            Colonize::kEuroRelHostile | Colonize::kEuroRelWarIntent | Colonize::kEuroRelKingsWar;
        if (atWar) {
            constexpr uint8_t kClearNonWarBits =
                Colonize::kEuroRelPeaceTreaty | Colonize::kEuroRelBrokenTreaty;
            natA.euroRelation[nationB] = static_cast<uint8_t>(
                (natA.euroRelation[nationB] & ~kClearNonWarBits) |
                Colonize::kEuroRelHostile | Colonize::kEuroRelMet);
            natB.euroRelation[nationA] = static_cast<uint8_t>(
                (natB.euroRelation[nationA] & ~kClearNonWarBits) |
                Colonize::kEuroRelHostile | Colonize::kEuroRelMet);
            state.getPlayer(nationA).diplomacy |= static_cast<uint8_t>(1 << nationB);
            state.getPlayer(nationB).diplomacy |= static_cast<uint8_t>(1 << nationA);
        } else {
            natA.euroRelation[nationB] = static_cast<uint8_t>(
                (natA.euroRelation[nationB] & ~kClearWarBits) | Colonize::kEuroRelMet);
            natB.euroRelation[nationA] = static_cast<uint8_t>(
                (natB.euroRelation[nationA] & ~kClearWarBits) | Colonize::kEuroRelMet);
            if ((natA.euroRelation[nationB] & Colonize::kEuroRelPeaceTreaty) == 0) {
                natA.euroRelation[nationB] |= Colonize::kEuroRelBrokenTreaty;
            }
            if ((natB.euroRelation[nationA] & Colonize::kEuroRelPeaceTreaty) == 0) {
                natB.euroRelation[nationA] |= Colonize::kEuroRelBrokenTreaty;
            }
            state.getPlayer(nationA).diplomacy &= static_cast<uint8_t>(~(1 << nationB));
            state.getPlayer(nationB).diplomacy &= static_cast<uint8_t>(~(1 << nationA));
        }

        const int humanIdx = state.getHumanPlayerIndex();
        if (humanIdx >= 0) {
            const auto humanNat = static_cast<uint8_t>(humanIdx);
            const int16_t rel = atWar ? 0 : static_cast<int16_t>(std::max<int>(1, state.getTurn()));
            if (nationA == humanNat) {
                state.setNationRelation(nationB, rel);
            } else if (nationB == humanNat) {
                state.setNationRelation(nationA, rel);
            }
        }
    }
}

bool CombatSystem::hasPeaceTreaty(const GameState& state, uint8_t nationA, uint8_t nationB) {
    if (nationA == nationB) {
        return true;
    }
    if (nationA >= Colonize::NUM_NATIONS || nationB >= Colonize::NUM_NATIONS) {
        return !isAtWar(state, nationA, nationB);
    }
    if (isAtWar(state, nationA, nationB)) {
        return false;
    }
    return (state.getNation(nationA).euroRelation[nationB] & Colonize::kEuroRelPeaceTreaty) != 0 &&
           (state.getNation(nationB).euroRelation[nationA] & Colonize::kEuroRelPeaceTreaty) != 0;
}

void CombatSystem::setPeaceTreaty(GameState& state, uint8_t nationA, uint8_t nationB, bool hasTreaty) {
    if (nationA == nationB) {
        return;
    }
    if (nationA >= Colonize::NUM_NATIONS || nationB >= Colonize::NUM_NATIONS) {
        setWar(state, nationA, nationB, !hasTreaty);
        return;
    }
    if (hasTreaty) {
        setWar(state, nationA, nationB, false);
        state.getNation(nationA).euroRelation[nationB] = static_cast<uint8_t>(
            (state.getNation(nationA).euroRelation[nationB] & ~Colonize::kEuroRelBrokenTreaty) |
            Colonize::kEuroRelPeaceTreaty | Colonize::kEuroRelMet);
        state.getNation(nationB).euroRelation[nationA] = static_cast<uint8_t>(
            (state.getNation(nationB).euroRelation[nationA] & ~Colonize::kEuroRelBrokenTreaty) |
            Colonize::kEuroRelPeaceTreaty | Colonize::kEuroRelMet);
        const int humanIdx = state.getHumanPlayerIndex();
        if (humanIdx >= 0) {
            const auto humanNat = static_cast<uint8_t>(humanIdx);
            const int16_t treatyRef = static_cast<int16_t>(state.getTurn() + 16);
            if (nationA == humanNat) {
                state.setNationRelation(nationB, treatyRef);
            } else if (nationB == humanNat) {
                state.setNationRelation(nationA, treatyRef);
            }
        }
    } else {
        state.getNation(nationA).euroRelation[nationB] = static_cast<uint8_t>(
            (state.getNation(nationA).euroRelation[nationB] & ~Colonize::kEuroRelPeaceTreaty) |
            Colonize::kEuroRelBrokenTreaty | Colonize::kEuroRelMet);
        state.getNation(nationB).euroRelation[nationA] = static_cast<uint8_t>(
            (state.getNation(nationB).euroRelation[nationA] & ~Colonize::kEuroRelPeaceTreaty) |
            Colonize::kEuroRelBrokenTreaty | Colonize::kEuroRelMet);
    }
}

CombatIntent CombatSystem::checkCombatIntent(
    const GameState& state,
    const Colonize::GameData& gameData,
    int attackingUnitIndex,
    int toX, int toY
) {
    CombatIntent intent;
    const auto* attacker = state.getUnit(attackingUnitIndex);
    if (!attacker || attacker->type == 0xFF) {
        return intent;
    }

    const bool isNavalAttacker = MovementSystem::isNavalUnit(gameData, attacker->type);
    const auto* attInfo = gameData.getUnitByIndex(attacker->type);
    const bool canLandAttack = (attInfo != nullptr && attInfo->attack > 0);

    // 1. Check Indian Village
    const int vIdx = state.getTribeIndexAt(toX, toY);
    if (vIdx >= 0) {
        const auto& village = state.getTribes()[vIdx];
        intent.targetVillageIndex = vIdx;
        intent.targetNation = village.nation;

        const bool isMissionary =
            (attacker->type == static_cast<uint8_t>(Colonize::UnitType::Missionary));
        if (isAtWar(state, attacker->owner, village.nation)) {
            if (isMissionary) {
                intent.status = CombatIntentStatus::IndianAttackPrompt;
            } else if (isNavalAttacker || !canLandAttack) {
                intent.status = CombatIntentStatus::CannotAttack;
            } else {
                intent.status = CombatIntentStatus::AttackHostileVillage;
            }
        } else {
            intent.status = CombatIntentStatus::IndianAttackPrompt;
        }
        return intent;
    }

    // 2. Check Foreign Colony (or REF vs Rebel colony during Revolution)
    const auto* col = state.getColonyAt(toX, toY);
    if (col) {
        const bool unitIsRef = state.isRevolution() && isToryUnit(state, *attacker);
        const bool colIsRef = state.isRevolution() && UnitActionSystem::isRefOccupiedColony(state, *col);
        const bool sameRefFaction = (unitIsRef && colIsRef);
        const bool revMismatch = state.isRevolution() &&
                                 (unitIsRef != colIsRef) &&
                                 (col->nation == attacker->owner ||
                                  (colIsRef && static_cast<int>(attacker->owner) == state.getHumanPlayerIndex()));
        if (!sameRefFaction && (col->nation != attacker->owner || revMismatch)) {
            const int colIdx = state.getColonyIndexAt(toX, toY);
            intent.targetColonyIndex = colIdx;
            intent.targetNation = col->nation;

            if (revMismatch || isAtWar(state, attacker->owner, col->nation)) {
                if (isNavalAttacker || !canLandAttack) {
                    intent.status = CombatIntentStatus::CannotAttack;
                } else {
                    intent.status = CombatIntentStatus::AttackHostileColony;
                }
            } else {
                const auto attType = static_cast<Colonize::UnitType>(attacker->type);
                const bool isPeacefulColonyVisitor =
                    attType == Colonize::UnitType::Scout ||
                    attType == Colonize::UnitType::WagonTrain ||
                    attType == Colonize::UnitType::Caravel ||
                    attType == Colonize::UnitType::Merchantman ||
                    attType == Colonize::UnitType::Galleon;
                if (isPeacefulColonyVisitor) {
                    intent.status = CombatIntentStatus::PeaceTreatyPrompt;
                } else if (isNavalAttacker || !canLandAttack) {
                    intent.status = CombatIntentStatus::CannotAttack;
                } else {
                    intent.status = CombatIntentStatus::PeaceTreatyPrompt;
                }
            }
            return intent;
        }
    }

    // 3. Check Units on Tile (select strongest defender so military escorts always defend first)
    const int bestDefIdx = selectBestDefenderOnTile(state, gameData, toX, toY, attackingUnitIndex);
    if (bestDefIdx >= 0) {
        const auto& target = state.getUnits()[bestDefIdx];
        const bool isNavalTarget = MovementSystem::isNavalUnit(gameData, target.type);

        // Revolutionary War: Rebel and Tory forces are hostile even if sharing European nation ID
        if (state.isRevolution() && target.owner == attacker->owner) {
            const bool isAttackerTory = isToryUnit(state, *attacker);
            const bool isTargetTory = isToryUnit(state, target);
            if (isAttackerTory != isTargetTory) {
                intent.targetUnitIndex = bestDefIdx;
                intent.targetNation = target.owner;
                if (isNavalAttacker) {
                    const bool isAttackerWarship = (attInfo != nullptr && attInfo->attack > 0);
                    intent.status = isAttackerWarship
                        ? CombatIntentStatus::AttackHostileUnit
                        : CombatIntentStatus::InvalidPrivateer;
                } else if (!canLandAttack) {
                    intent.status = CombatIntentStatus::CannotAttack;
                } else {
                    intent.status = CombatIntentStatus::AttackHostileUnit;
                }
                return intent;
            }
        }

        // Naval attacker vs Naval target
        if (isNavalAttacker && isNavalTarget) {
            intent.targetUnitIndex = bestDefIdx;
            intent.targetNation = target.owner;

            const bool isAttackerWarship = (attInfo != nullptr && attInfo->attack > 0);
            if (!isAttackerWarship) {
                intent.status = CombatIntentStatus::InvalidPrivateer;
                return intent;
            }

            const bool isPrivateerAction = (attacker->type == static_cast<uint8_t>(Colonize::UnitType::Privateer) ||
                                            target.type == static_cast<uint8_t>(Colonize::UnitType::Privateer));
            if (isPrivateerAction) {
                intent.status = CombatIntentStatus::AttackHostileUnit;
                return intent;
            }

            if (isAtWar(state, attacker->owner, target.owner)) {
                intent.status = CombatIntentStatus::AttackHostileUnit;
            } else {
                intent.status = CombatIntentStatus::PeaceTreatyPrompt;
            }
            return intent;
        }

        // Land attacker vs Land target
        if (!isNavalAttacker && !isNavalTarget) {
            intent.targetUnitIndex = bestDefIdx;
            intent.targetNation = target.owner;

            if (!canLandAttack) {
                intent.status = CombatIntentStatus::CannotAttack;
                return intent;
            }

            if (target.owner >= 4) {
                if (isAtWar(state, attacker->owner, target.owner)) {
                    intent.status = CombatIntentStatus::AttackHostileUnit;
                } else {
                    intent.status = CombatIntentStatus::IndianAttackPrompt;
                }
            } else {
                if (isAtWar(state, attacker->owner, target.owner)) {
                    intent.status = CombatIntentStatus::AttackHostileUnit;
                } else {
                    intent.status = CombatIntentStatus::PeaceTreatyPrompt;
                }
            }
            return intent;
        }
    }

    return intent;
}

// =============================================================================
// 2. Strongest Defender Selection (Story 6.3 & Paul Revere)
// =============================================================================

int CombatSystem::findStrongestDefender(
    GameState& state,
    const Colonize::GameData& gameData,
    int toX, int toY,
    int attackingUnitIndex,
    bool allowPaulRevereMuster
) {
    const auto* col = state.getColonyAt(toX, toY);
    const int colIdx = col ? state.getColonyIndexAt(toX, toY) : -1;
    int bestDefenderIdx = selectBestDefenderOnTile(state, gameData, toX, toY, attackingUnitIndex);

    // Paul Revere Founding Father Trait:
    // If a colony with no military defenders is attacked, and warehouse has >= 50 muskets,
    // an unarmed colonist inside the settlement equips 50 muskets to defend as a Soldier (minuteman)!
    if (allowPaulRevereMuster && col && colIdx >= 0) {
        bool hasMilitaryGarrison = false;
        if (bestDefenderIdx >= 0) {
            const auto* bestU = state.getUnit(bestDefenderIdx);
            if (bestU) {
                const auto uType = static_cast<Colonize::UnitType>(bestU->type);
                if (uType == Colonize::UnitType::Soldier ||
                    uType == Colonize::UnitType::Dragoon ||
                    uType == Colonize::UnitType::Artillery ||
                    uType == Colonize::UnitType::ToryRegular ||
                    uType == Colonize::UnitType::ToryCavalry ||
                    uType == Colonize::UnitType::ContinentalArmy ||
                    uType == Colonize::UnitType::ContinentalCavalry) {
                    hasMilitaryGarrison = true;
                }
            }
        }

        if (!hasMilitaryGarrison &&
            state.hasFoundingFather(col->nation, Colonize::FoundingFatherId::PaulRevere)) {
            auto& mutableCol = state.getColonies()[colIdx];
            const size_t kMusketsCargoIndex = static_cast<size_t>(Colonize::CargoType::Muskets);
            if (kMusketsCargoIndex < 16 && mutableCol.stock[kMusketsCargoIndex] >= 50) {
                if (bestDefenderIdx >= 0) {
                    auto* bestU = state.getUnit(bestDefenderIdx);
                    if (bestU && bestU->type == static_cast<uint8_t>(Colonize::UnitType::Colonist)) {
                        mutableCol.stock[kMusketsCargoIndex] -= 50;
                        bestU->type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
                    }
                } else if (mutableCol.population > 0) {
                    mutableCol.stock[kMusketsCargoIndex] -= 50;

                    Colonize::UnitData minuteman{};
                    minuteman.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
                    minuteman.owner = col->nation;
                    minuteman.x = static_cast<uint16_t>(toX);
                    minuteman.y = static_cast<uint16_t>(toY);
                    minuteman.profession = 19; // Free Colonist base
                    minuteman.order = UnitActionSystem::kOrderFortified;

                    bestDefenderIdx = state.addUnit(minuteman);
                }
            }
        }
    }

    return bestDefenderIdx;
}

// =============================================================================
// 3. Combat Strength & Odds Calculation (Story 6.1)
// =============================================================================

float CombatSystem::getBaseAttack(const Colonize::GameData& gameData, uint8_t unitType) {
    const auto* info = gameData.getUnitByIndex(unitType);
    if (info) {
        return static_cast<float>(info->attack);
    }
    return 1.0f;
}

float CombatSystem::getBaseDefense(const Colonize::GameData& gameData, uint8_t unitType) {
    const auto* info = gameData.getUnitByIndex(unitType);
    if (info) {
        return static_cast<float>(info->combat);
    }
    return 1.0f;
}

bool CombatSystem::isVeteran(const Colonize::UnitData& unit) {
    const auto uType = static_cast<Colonize::UnitType>(unit.type);
    if (uType == Colonize::UnitType::ToryRegular ||
        uType == Colonize::UnitType::ToryCavalry ||
        uType == Colonize::UnitType::ContinentalArmy ||
        uType == Colonize::UnitType::ContinentalCavalry) {
        return true;
    }
    if (uType == Colonize::UnitType::Soldier ||
        uType == Colonize::UnitType::Dragoon) {
        return unit.profession == static_cast<uint8_t>(Colonize::Profession::VeteranSoldier) ||
               unit.profession == static_cast<uint8_t>(Colonize::Profession::VeteranDragoon);
    }
    return false;
}

CombatOdds CombatSystem::calculateCombatOdds(
    const GameState& state,
    const Colonize::GameData& gameData,
    int attackerUnitIndex,
    int defenderUnitIndex,
    int defenderColonyIndex,
    int defenderVillageIndex
) {
    CombatOdds odds;
    odds.attackerUnitIndex = attackerUnitIndex;
    odds.defenderUnitIndex = defenderUnitIndex;
    odds.defenderColonyIndex = defenderColonyIndex;
    odds.defenderVillageIndex = defenderVillageIndex;

    const auto* attacker = state.getUnit(attackerUnitIndex);
    const auto* defender = (defenderUnitIndex >= 0) ? state.getUnit(defenderUnitIndex) : nullptr;

    if (!attacker) {
        return odds;
    }

    odds.attackerType = attacker->type;
    odds.attackerOwner = attacker->owner;
    const auto* attInfo = gameData.getUnitByIndex(attacker->type);
    odds.attackerName = attInfo ? attInfo->name : "Attacker";

    int targetX = attacker->x;
    int targetY = attacker->y;

    if (defender) {
        odds.defenderType = defender->type;
        odds.defenderOwner = defender->owner;
        const auto* defInfo = gameData.getUnitByIndex(defender->type);
        odds.defenderName = defInfo ? defInfo->name : "Defender";
        targetX = defender->x;
        targetY = defender->y;
    } else if (defenderColonyIndex >= 0 && defenderColonyIndex < static_cast<int>(state.getColonies().size())) {
        const auto& col = state.getColonies()[defenderColonyIndex];
        odds.defenderOwner = col.nation;
        odds.defenderName = col.name;
        targetX = col.x;
        targetY = col.y;
    } else if (defenderVillageIndex >= 0 && defenderVillageIndex < static_cast<int>(state.getTribes().size())) {
        const auto& tr = state.getTribes()[defenderVillageIndex];
        odds.defenderOwner = tr.nation;
        const uint8_t indNorm = NativeSystem::getNormalizedNation(tr.nation);
        const auto* rel = state.getIndianRelations(indNorm);
        const int techLevel = rel ? static_cast<int>(rel->level) : 0;

        // Intrinsic village defender unit type (VICEROY.EXE:0x5c9d0..0x5c9f1):
        // Brave (19) by default, ArmedBrave (20) if armedBraves > 0, +2 (Mounted) if horsePool >= 25.
        uint8_t intrinsicDefType = static_cast<uint8_t>(Colonize::UnitType::Brave);
        if (rel) {
            if (rel->armedBraves > 0) {
                intrinsicDefType = static_cast<uint8_t>(Colonize::UnitType::ArmedBrave);
            }
            if (rel->horsePool >= 25) {
                intrinsicDefType = static_cast<uint8_t>(intrinsicDefType + 2);
            }
        }
        odds.defenderType = intrinsicDefType;

        std::string settlementNoun = "Village";
        const auto& civLevels = gameData.getCivLevels();
        if (tr.state.capital != 0 && civLevels.size() > 4 && !civLevels[4].settlementName.empty()) {
            settlementNoun = civLevels[4].settlementName;
        } else if (techLevel >= 0 && techLevel < static_cast<int>(civLevels.size()) &&
                   !civLevels[techLevel].settlementName.empty()) {
            settlementNoun = civLevels[techLevel].settlementName;
        }
        if (indNorm < gameData.getTribes().size()) {
            odds.defenderName = gameData.getTribes()[indNorm].singularName + " " + settlementNoun;
        } else {
            odds.defenderName = "Indian " + settlementNoun;
        }
        targetX = tr.x;
        targetY = tr.y;
    }

    const auto& miscLabels = gameData.getLabelSectionLines("MISC");
    auto getCombatLabel = [&miscLabels](size_t idx, const char* fallback) -> std::string {
        if (idx < miscLabels.size() && !miscLabels[idx].empty()) {
            return miscLabels[idx];
        }
        return fallback;
    };

    // 1. Base Strengths (Damaged Artillery is -2 attack/defense per VICEROY.EXE:0x7b73..0x7b81 & manual p. 132)
    odds.baseAttack = getBaseAttack(gameData, attacker->type);
    if (attacker->type == static_cast<uint8_t>(Colonize::UnitType::Artillery) && attacker->isDamaged()) {
        odds.baseAttack = std::max(1.0f, odds.baseAttack - 2.0f);
    }
    if (defender) {
        odds.baseDefense = getBaseDefense(gameData, defender->type);
        if (defender->type == static_cast<uint8_t>(Colonize::UnitType::Artillery) && defender->isDamaged()) {
            odds.baseDefense = std::max(1.0f, odds.baseDefense - 2.0f);
        }
    } else if (defenderVillageIndex >= 0 && defenderVillageIndex < static_cast<int>(state.getTribes().size())) {
        odds.baseDefense = getBaseDefense(gameData, odds.defenderType);
    } else {
        odds.baseDefense = 1.0f;
    }

    // Francis Drake Founding Father Trait (+50% on Privateer)
    if (attacker->type == static_cast<uint8_t>(Colonize::UnitType::Privateer) &&
        state.hasFoundingFather(attacker->owner, Colonize::FoundingFatherId::FrancisDrake)) {
        odds.attackModifiers.push_back({ getCombatLabel(90, "Drake"), 50 });
    }
    if (defender && defender->type == static_cast<uint8_t>(Colonize::UnitType::Privateer) &&
        state.hasFoundingFather(defender->owner, Colonize::FoundingFatherId::FrancisDrake)) {
        odds.defenseModifiers.push_back({ getCombatLabel(90, "Drake"), 50 });
    }

    // Naval Cargo Overload Malus (VICEROY.EXE:0x7bf6..0x7c21: -12.5% per occupied cargo hold)
    const bool isNavalAttacker = MovementSystem::isNavalUnit(gameData, attacker->type);
    const bool isNavalDefender = (defender && MovementSystem::isNavalUnit(gameData, defender->type));
    if (isNavalAttacker && attacker->holdsOccupied > 0) {
        const int cargoPenalty = static_cast<int>(std::lround(-12.5f * static_cast<float>(attacker->holdsOccupied)));
        if (cargoPenalty < 0) {
            odds.attackModifiers.push_back({ getCombatLabel(62, "Cargo"), cargoPenalty });
        }
    }
    if (isNavalDefender && defender->holdsOccupied > 0) {
        const int cargoPenalty = static_cast<int>(std::lround(-12.5f * static_cast<float>(defender->holdsOccupied)));
        if (cargoPenalty < 0) {
            odds.defenseModifiers.push_back({ getCombatLabel(62, "Cargo"), cargoPenalty });
        }
    }

    // 2. Attacker Modifiers
    if (isVeteran(*attacker)) {
        odds.attackModifiers.push_back({ getCombatLabel(65, "Veteran"), 50 });
    }

    const auto attType = static_cast<Colonize::UnitType>(attacker->type);
    const auto t0 = state.getTile(0, targetX, targetY);
    const auto* terrain = getTerrainAtTile(targetX, targetY, state, &gameData);
    const bool isOpenLand = (!Colonize::isWaterTile(t0.full) && terrain && !terrain->forested &&
                             terrain->name != "Mountains" && terrain->name != "Hills" &&
                             defenderColonyIndex < 0 && defenderVillageIndex < 0);
    const bool isLandAttacker = !isNavalAttacker;

    const bool isMountedAttacker = (attType == Colonize::UnitType::Dragoon ||
                                    attType == Colonize::UnitType::ContinentalCavalry ||
                                    attType == Colonize::UnitType::ToryCavalry ||
                                    attType == Colonize::UnitType::MountedBrave ||
                                    attType == Colonize::UnitType::MountedWarrior);

    if (isLandAttacker) {
        // MicroProse Colonization manual & VICEROY.EXE:0x5cade: land attackers always receive +50%
        odds.attackModifiers.push_back({ getCombatLabel(77, "Attack Bonus"), 50 });
        if (attType == Colonize::UnitType::Artillery) {
            // VICEROY.EXE:0x5cb83..0x5cbb3: Artillery suffers -75% "Artillery In Open" unless
            // attacking a settlement (Colony or Native Village) or a fortified European unit.
            const bool isFortifiedEuroDefender =
                (defender && defender->owner < Colonize::NUM_NATIONS &&
                 (defender->order == UnitActionSystem::kOrderFortify ||
                  defender->order == UnitActionSystem::kOrderFortified));
            if (defenderColonyIndex < 0 && defenderVillageIndex < 0 && !isFortifiedEuroDefender) {
                odds.attackModifiers.push_back({ getCombatLabel(84, "Artillery In Open"), -75 });
            }
        } else if (isMountedAttacker && isOpenLand) {
            odds.attackModifiers.push_back({ "Mounted Charge", 50 });
        }
    }

    const bool isRoughTerrain = (terrain && (terrain->forested || terrain->name == "Mountains" || terrain->name == "Hills"));
    const int terrainDefPercent = terrain ? (terrain->defensiveBonus * 25) : 0;

    // Ambush (VICEROY.EXE:0x7d45..0x7de5): transfers terrain defense bonus to attacker in rough terrain
    // outside settlements; negated if the defender is Fortified (order 6) or is a Scout (vs Natives).
    bool ambushTriggered = false;
    const bool defenderIsFortified = (defender && defender->order == UnitActionSystem::kOrderFortified);
    if (defenderColonyIndex < 0 && defenderVillageIndex < 0 &&
        isRoughTerrain && terrainDefPercent > 0 && !defenderIsFortified) {
        if (attacker->owner >= 4 && defender && defender->owner < 4) {
            const bool isScout = (defender->type == static_cast<uint8_t>(Colonize::UnitType::Scout));
            if (!isScout) {
                odds.attackModifiers.push_back({ getCombatLabel(78, "Ambush"), terrainDefPercent });
                ambushTriggered = true;
            }
        } else if (defender && (defender->type == static_cast<uint8_t>(Colonize::UnitType::ToryRegular) ||
                                defender->type == static_cast<uint8_t>(Colonize::UnitType::ToryCavalry))) {
            odds.attackModifiers.push_back({ getCombatLabel(78, "Ambush"), terrainDefPercent });
            ambushTriggered = true;
        }
    }

    if (attacker->owner == static_cast<uint8_t>(Colonize::Nation::Spanish) &&
        (defenderVillageIndex >= 0 || (defender && defender->owner >= 4))) {
        odds.attackModifiers.push_back({ getCombatLabel(82, "Spain Bonus"), 50 });
    }

    const int remSubPoints = MovementSystem::getRemainingSubPoints(gameData, *attacker, state);
    if (remSubPoints < MovementSystem::kSubPointsPerMove) {
        const int fatiguePenalty = static_cast<int>(std::round((1.0f - static_cast<float>(remSubPoints) / static_cast<float>(MovementSystem::kSubPointsPerMove)) * -100.0f));
        if (fatiguePenalty < 0) {
            odds.attackModifiers.push_back({ getCombatLabel(76, "Fatigue"), fatiguePenalty });
        }
    }

    // 3. Defender Modifiers
    int settlementOrTerrainDefPct = 0;

    if (defender) {
        if (isVeteran(*defender)) {
            odds.defenseModifiers.push_back({ getCombatLabel(65, "Veteran"), 50 });
        }

        if (defender->type == static_cast<uint8_t>(Colonize::UnitType::Artillery)) {
            const bool isDefArtFortified =
                (defender->order == UnitActionSystem::kOrderFortify ||
                 defender->order == UnitActionSystem::kOrderFortified);
            if (defenderColonyIndex < 0) {
                if (!isDefArtFortified) {
                    odds.defenseModifiers.push_back({ getCombatLabel(84, "Artillery In Open"), -75 });
                }
            } else {
                odds.defenseModifiers.push_back({ "Artillery Defense", 100 });
            }
        }
    }

    // Armed land attacker (>1) vs unarmed/weak land defender (<2) halves defender strength (VICEROY.EXE:0x5cb51..0x5cb82)
    if (isLandAttacker && !isNavalDefender &&
        (defender != nullptr || defenderVillageIndex >= 0) &&
        odds.baseAttack > 1.0f && odds.baseDefense < 2.0f) {
        odds.defenseModifiers.push_back({ getCombatLabel(224, "Unarmed"), -50 });
    }

    if (defenderColonyIndex >= 0 && defenderColonyIndex < static_cast<int>(state.getColonies().size())) {
        const auto& col = state.getColonies()[defenderColonyIndex];
        const int stockadeTier = Colony::getBuildingTier(col.buildings.stockade);
        // VICEROY.EXE:0x7cf6..0x7d05: (stockadeTier + 1) * 50% -> 50% / 100% / 150% / 200%
        settlementOrTerrainDefPct = (std::min(stockadeTier, 3) + 1) * 50;
        odds.defenseModifiers.push_back({ getCombatLabel(80, "Colony"), settlementOrTerrainDefPct });

        // Note that artillery defending in a fortified colony receives a 75% bonus against Indian raids
        if (defender && defender->type == static_cast<uint8_t>(Colonize::UnitType::Artillery) &&
            stockadeTier >= 1 && attacker && attacker->owner >= 4) {
            odds.defenseModifiers.push_back({ getCombatLabel(129, "Artillery Vs. Raid"), 75 });
        }

        // Revolutionary War colony modifiers (Story 7.3)
        if (state.isRevolution()) {
            const int solPct = Colony::getSonsOfLibertyPercent(col, state);
            const bool isAttackerTory = (attacker && isToryUnit(state, *attacker));
            const bool isDefenderTory = (defender && isToryUnit(state, *defender));

            // Popular Support combat bonus: Rebel forces get SoL %, Tory forces get Tory % (100 - SoL %)
            if (isAttackerTory) {
                if (100 - solPct > 0) {
                    odds.attackModifiers.push_back({ "Tory Support", 100 - solPct });
                }
            } else {
                if (solPct > 0) {
                    odds.attackModifiers.push_back({ "Popular Support", solPct });
                }
            }

            if (isDefenderTory) {
                if (100 - solPct > 0) {
                    odds.defenseModifiers.push_back({ "Tory Support", 100 - solPct });
                }
            } else {
                if (solPct > 0) {
                    odds.defenseModifiers.push_back({ "Popular Support", solPct });
                }
            }

            // REF Bombardment bonus (+50% for King's troops attacking colony)
            if (isAttackerTory) {
                odds.attackModifiers.push_back({ "REF Bombardment", 50 });
            }

            // Allied Bombardment bonus (+50% for Rebel troops attacking Tory-held colonies if foreign intervention occurred)
            if (!isAttackerTory && isDefenderTory && state.isForeignInterventionOccurred()) {
                odds.attackModifiers.push_back({ "Allied Bombardment", 50 });
            }
        }
    } else if (defenderVillageIndex >= 0 && defenderVillageIndex < static_cast<int>(state.getTribes().size())) {
        // Native Settlement Defense (VICEROY.EXE:0x7c75..0x7cc6): replaces terrain defense.
        // Camp/Village (level < 2): +50% (Capital +100%); City (level >= 2): +100% (Capital +200%).
        const auto& tr = state.getTribes()[defenderVillageIndex];
        const uint8_t indNorm = NativeSystem::getNormalizedNation(tr.nation);
        const auto* rel = state.getIndianRelations(indNorm);
        const int techLevel = rel ? static_cast<int>(rel->level) : ((indNorm < 2) ? 2 : 1);
        settlementOrTerrainDefPct = (techLevel >= 2) ? 100 : 50;
        if (tr.state.capital != 0) {
            settlementOrTerrainDefPct *= 2;
        }
        std::string settlementLabel = (techLevel >= 2) ? "City" : "Village";
        const auto& civLevels = gameData.getCivLevels();
        if (tr.state.capital != 0 && civLevels.size() > 4 && !civLevels[4].settlementName.empty()) {
            settlementLabel = civLevels[4].settlementName;
        } else if (techLevel >= 0 && techLevel < static_cast<int>(civLevels.size()) &&
                   !civLevels[techLevel].settlementName.empty()) {
            settlementLabel = civLevels[techLevel].settlementName;
        }
        odds.defenseModifiers.push_back({ settlementLabel, settlementOrTerrainDefPct });
    } else if (!ambushTriggered && terrainDefPercent > 0) {
        settlementOrTerrainDefPct = terrainDefPercent;
        odds.defenseModifiers.push_back({ getCombatLabel(79, "Terrain"), terrainDefPercent });
    }

    // Fortified unit bonus (VICEROY.EXE:0x7dea..0x7e0e): +50% for non-naval fortified units
    // only when existing settlement/terrain defense bonus is < 125% (doesn't stack on Fort/Fortress/Mountains/City Capital).
    if (defenderIsFortified && !isNavalDefender && settlementOrTerrainDefPct < 125) {
        odds.defenseModifiers.push_back({ getCombatLabel(81, "Fortified"), 50 });
    }

    // 4. Effective Values Computation (multiplicative, matching VICEROY.EXE & game-formulas.md)
    float attMult = 1.0f;
    for (const auto& m : odds.attackModifiers) {
        attMult *= std::max(0.05f, 1.0f + (static_cast<float>(m.percent) / 100.0f));
    }
    attMult = std::max(0.1f, attMult);
    odds.effectiveAttack = odds.baseAttack * attMult;

    float defMult = 1.0f;
    for (const auto& m : odds.defenseModifiers) {
        defMult *= std::max(0.05f, 1.0f + (static_cast<float>(m.percent) / 100.0f));
    }
    defMult = std::max(0.1f, defMult);
    odds.effectiveDefense = odds.baseDefense * defMult;

    const float totalStr = odds.effectiveAttack + odds.effectiveDefense;
    if (totalStr > 0.001f) {
        odds.attackerWinProbability = odds.effectiveAttack / totalStr;
    } else {
        odds.attackerWinProbability = 0.5f;
    }
    odds.attackerWinPercent = static_cast<int>(std::round(odds.attackerWinProbability * 100.0f));
    odds.attackerWinPercent = std::clamp(odds.attackerWinPercent, 1, 99);

    return odds;
}

// =============================================================================
// 4. Battle Resolution & Loss Cascade Hierarchy (Story 6.2)
// =============================================================================

CombatResult CombatSystem::resolveCombat(
    GameState& state,
    const Colonize::GameData& gameData,
    const CombatOdds& odds,
    std::optional<bool> forceAttackerWin
) {
    CombatResult result;
    result.odds = odds;

    if (forceAttackerWin.has_value()) {
        result.attackerWon = forceAttackerWin.value();
    } else {
                static std::mt19937 gen(Viceroy::randomSeed());
        std::uniform_real_distribution<float> dis(0.0f, 1.0f);
        result.attackerWon = (dis(gen) < odds.attackerWinProbability);
    }

    int curAttackerIdx = odds.attackerUnitIndex;
    auto* attacker = state.getUnit(curAttackerIdx);
    const auto attackerTypeSaved = attacker ? static_cast<Colonize::UnitType>(attacker->type) : Colonize::UnitType::Colonist;
    if (attacker) {
        const int maxMoves = MovementSystem::getMaxSubPoints(gameData, *attacker, state);
        attacker->moves = static_cast<uint8_t>(maxMoves);
    }

    int losingUnitIdx = result.attackerWon ? odds.defenderUnitIndex : odds.attackerUnitIndex;
    auto* loser = state.getUnit(losingUnitIdx);
    const int winningUnitIdx = result.attackerWon ? odds.attackerUnitIndex : odds.defenderUnitIndex;
    auto* winner = state.getUnit(winningUnitIdx);
    bool shouldRemoveLoser = false;
    std::vector<int> lostShipPassengers;

    if (loser) {
        const auto loserType = static_cast<Colonize::UnitType>(loser->type);
        const uint8_t preDemoteType = loser->type;
        CombatLossType lossType = CombatLossType::None;

        auto getUnitDisplayName = [&gameData](uint8_t unitTypeIdx) -> std::string {
            const auto* uInfo = gameData.getUnitByIndex(unitTypeIdx);
            return uInfo ? uInfo->name : "";
        };
        auto getOwnerLabel = [&gameData](uint8_t owner) -> std::string {
            if (owner < gameData.getCountries().size()) {
                return gameData.getCountries()[owner].nationality;
            }
            if (owner >= 4) {
                const uint8_t indNorm = NativeSystem::getNormalizedNation(owner);
                if (indNorm < gameData.getTribes().size()) {
                    return gameData.getTribes()[indNorm].singularName;
                }
            }
            return "";
        };

        if (loserType == Colonize::UnitType::Dragoon ||
            loserType == Colonize::UnitType::ToryCavalry ||
            loserType == Colonize::UnitType::ContinentalCavalry) {
            if (loserType == Colonize::UnitType::Dragoon) {
                loser->type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
                if (loser->profession == static_cast<uint8_t>(Colonize::Profession::VeteranDragoon)) {
                    loser->profession = static_cast<uint8_t>(Colonize::Profession::VeteranSoldier);
                }
            } else if (loserType == Colonize::UnitType::ToryCavalry) {
                loser->type = static_cast<uint8_t>(Colonize::UnitType::ToryRegular);
            } else {
                loser->type = static_cast<uint8_t>(Colonize::UnitType::ContinentalArmy);
            }
            lossType = CombatLossType::Demoted;

            if (winner && winner->owner >= 4) {
                // Indian winner seizes horses from cavalry (manual p. 85)
                result.dialogName = "INDIANWIN2";
                if (winner->type == static_cast<uint8_t>(Colonize::UnitType::Brave)) {
                    winner->type = static_cast<uint8_t>(Colonize::UnitType::MountedBrave);
                } else if (winner->type == static_cast<uint8_t>(Colonize::UnitType::ArmedBrave)) {
                    winner->type = static_cast<uint8_t>(Colonize::UnitType::MountedWarrior);
                }
            } else {
                result.dialogName = "DEMOTE";
                result.stringTokens = {
                    getOwnerLabel(loser->owner),
                    getUnitDisplayName(preDemoteType),
                    getUnitDisplayName(loser->type)
                };
            }
        } else if (loserType == Colonize::UnitType::MountedWarrior) {
            loser->type = static_cast<uint8_t>(Colonize::UnitType::ArmedBrave);
            lossType = CombatLossType::Demoted;
            result.dialogName = "DEMOTE";
            result.stringTokens = {
                getOwnerLabel(loser->owner),
                getUnitDisplayName(preDemoteType),
                getUnitDisplayName(loser->type)
            };
        } else if (loserType == Colonize::UnitType::MountedBrave) {
            loser->type = static_cast<uint8_t>(Colonize::UnitType::Brave);
            lossType = CombatLossType::Demoted;
            result.dialogName = "DEMOTE";
            result.stringTokens = {
                getOwnerLabel(loser->owner),
                getUnitDisplayName(preDemoteType),
                getUnitDisplayName(loser->type)
            };
        } else if (UnitActionSystem::isREFUnit(state, *loser)) {
            // Royal units are eliminated when defeated in battle
            lossType = CombatLossType::Captured;
            shouldRemoveLoser = true;
            result.dialogName = "DEMOTE";
            result.stringTokens = {
                getOwnerLabel(loser->owner),
                getUnitDisplayName(preDemoteType),
                getUnitDisplayName(static_cast<uint8_t>(Colonize::UnitType::Colonist))
            };
        } else if (loserType == Colonize::UnitType::Soldier ||
                   loserType == Colonize::UnitType::ContinentalArmy) {
            if (loser->profession == static_cast<uint8_t>(Colonize::Profession::JesuitMissionary)) {
                loser->type = static_cast<uint8_t>(Colonize::UnitType::Missionary);
            } else {
                loser->type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
                if (loser->profession == static_cast<uint8_t>(Colonize::Profession::VeteranDragoon)) {
                    loser->profession = static_cast<uint8_t>(Colonize::Profession::VeteranSoldier);
                }
            }
            lossType = CombatLossType::Demoted;

            if (winner && winner->owner >= 4) {
                // Indian winner seizes muskets from infantry (manual p. 85)
                result.dialogName = "INDIANWIN1";
                if (winner->type == static_cast<uint8_t>(Colonize::UnitType::Brave)) {
                    winner->type = static_cast<uint8_t>(Colonize::UnitType::ArmedBrave);
                } else if (winner->type == static_cast<uint8_t>(Colonize::UnitType::MountedBrave)) {
                    winner->type = static_cast<uint8_t>(Colonize::UnitType::MountedWarrior);
                }
            } else {
                result.dialogName = "DEMOTE";
                result.stringTokens = {
                    getOwnerLabel(loser->owner),
                    getUnitDisplayName(preDemoteType),
                    getUnitDisplayName(loser->type)
                };
            }
        } else if (loserType == Colonize::UnitType::ArmedBrave) {
            loser->type = static_cast<uint8_t>(Colonize::UnitType::Brave);
            lossType = CombatLossType::Demoted;
            result.dialogName = "DEMOTE";
            result.stringTokens = {
                getOwnerLabel(loser->owner),
                getUnitDisplayName(preDemoteType),
                getUnitDisplayName(loser->type)
            };
        } else if (loserType == Colonize::UnitType::Colonist ||
                   loserType == Colonize::UnitType::Pioneer ||
                   loserType == Colonize::UnitType::Scout ||
                   loserType == Colonize::UnitType::Missionary ||
                   loserType == Colonize::UnitType::Brave) {
            lossType = CombatLossType::Captured;
            if (winner && winner->owner >= 4) {
                result.dialogName = "INDIANWIN0";
            } else {
                result.dialogName = "COLONISTCAPTURE";
                std::string loserNat = (loser->owner < gameData.getCountries().size())
                    ? gameData.getCountries()[loser->owner].nationality : "European";
                std::string winnerNat = (winner && winner->owner < gameData.getCountries().size())
                    ? gameData.getCountries()[winner->owner].nationality : "Foreign";
                result.stringTokens = { loserNat, winnerNat };
            }
            shouldRemoveLoser = true;
        } else if (loserType == Colonize::UnitType::Artillery) {
            if (!loser->isDamaged()) {
                loser->setDamaged(true);
                lossType = CombatLossType::DamagedArtillery;
                result.dialogName = "ARTILLERY";
                result.stringTokens = {
                    getOwnerLabel(loser->owner),
                    getUnitDisplayName(preDemoteType)
                };
            } else {
                lossType = CombatLossType::DestroyedArtillery;
                result.dialogName = "ARTILLERY2";
                result.stringTokens = {
                    getOwnerLabel(loser->owner),
                    getUnitDisplayName(preDemoteType)
                };
                shouldRemoveLoser = true;
            }
        } else if (loserType == Colonize::UnitType::Privateer) {
            lossType = CombatLossType::SunkPrivateer;
            result.dialogName = "SHIPSUNK";
            result.soundName = "ShipSinking";
            shouldRemoveLoser = true;
            lostShipPassengers = MovementSystem::getContainedUnits(state, gameData, losingUnitIdx);

            std::string loserNation = ""; // Privateer nationality is never disclosed
            std::string loserShipName = "Privateer";
            std::string winnerNation = "";
            std::string winnerShipName = "Warship";
            if (winner) {
                if (winner->type == static_cast<uint8_t>(Colonize::UnitType::Privateer)) {
                    winnerNation = "";
                    winnerShipName = "Privateer";
                } else {
                    if (winner->owner < gameData.getCountries().size()) {
                        winnerNation = gameData.getCountries()[winner->owner].nationality;
                    }
                    const auto* wInfo = gameData.getUnitByIndex(winner->type);
                    if (wInfo) winnerShipName = wInfo->name;
                }
            }
            result.stringTokens = { loserNation, loserShipName, winnerNation, winnerShipName };
        } else if (MovementSystem::isNavalUnit(gameData, loser->type)) {
            lossType = CombatLossType::DamagedShip;
            result.dialogName = "SHIPDAMAGE";
            result.soundName = "ShipDamaged";
            lostShipPassengers = MovementSystem::getContainedUnits(state, gameData, losingUnitIdx);
            loser->setDamaged(true);

            std::string damagedNation = "";
            if (loser->type != static_cast<uint8_t>(Colonize::UnitType::Privateer)) {
                if (loser->owner < gameData.getCountries().size()) {
                    damagedNation = gameData.getCountries()[loser->owner].nationality;
                }
            }
            const auto* lInfo = gameData.getUnitByIndex(loser->type);
            std::string damagedShipName = lInfo ? lInfo->name : "Ship";
            std::string repairPort = "home port";

            // Find nearest friendly colony with a drydock or shipyard (Story 6.2 & manual p. 86)
            const bool loserIsRef = state.isRevolution() && isToryUnit(state, *loser);
            int nearestDrydockColIdx = -1;
            int bestDist = 9999;
            for (size_t ci = 0; ci < state.getColonies().size(); ++ci) {
                const auto& col = state.getColonies()[ci];
                const bool colIsRef = state.isRevolution() && UnitActionSystem::isRefOccupiedColony(state, col);
                const bool sameFaction = loserIsRef ? colIsRef : (col.nation == loser->owner && !colIsRef);
                if (sameFaction && col.buildings.docks >= 2) {
                    int d = std::max(std::abs(col.x - loser->x), std::abs(col.y - loser->y));
                    if (d < bestDist) {
                        bestDist = d;
                        nearestDrydockColIdx = static_cast<int>(ci);
                    }
                }
            }

            const int oldShipX = static_cast<int>(loser->x);
            const int oldShipY = static_cast<int>(loser->y);
            const bool shipWasOnMap = !loser->isInEuropeOrTransit();
            if (nearestDrydockColIdx >= 0) {
                const auto& col = state.getColonies()[nearestDrydockColIdx];
                repairPort = col.name;
                loser->setMapPosition(col.x, col.y);
                loser->order = UnitActionSystem::kOrderSentry;
            } else {
                if (loser->type != static_cast<uint8_t>(Colonize::UnitType::Privateer)) {
                    if (loser->owner < gameData.getCountries().size()) {
                        repairPort = gameData.getCountries()[loser->owner].homePort;
                    }
                }
                loser->setEuropeTransitState(Colonize::EuropeTransitState::Docks, loser->owner);
                loser->order = UnitActionSystem::kOrderSentry;
            }
            if (shipWasOnMap) {
                state.updateUnitLayer1Bit(oldShipX, oldShipY);
            }
            if (!loser->isInEuropeOrTransit()) {
                state.updateUnitLayer1Bit(loser->x, loser->y);
            }
            result.stringTokens = { damagedNation, damagedShipName, repairPort };

            if (winner && MovementSystem::isNavalUnit(gameData, winner->type)) {
                const int emptyHolds = getAvailableCargoHolds(state, gameData, winningUnitIdx);
                const auto seizable = getSeizableCargoes(state, gameData, losingUnitIdx);

                const int humanIdx = state.getHumanPlayerIndex();
                const bool isHumanWinner = (humanIdx >= 0 && winner->owner == static_cast<uint8_t>(humanIdx));

                if (emptyHolds > 0 && !seizable.empty()) {
                    if (isHumanWinner && seizable.size() > static_cast<size_t>(emptyHolds)) {
                        // Human player has fewer empty holds than available cargo on defeated ship: prompt @PICKACARGO
                        result.requiresCargoChoice = true;
                        result.victorShipIndex = winningUnitIdx;
                        result.defeatedShipIndex = losingUnitIdx;
                        result.victorEmptyHolds = emptyHolds;
                        result.seizableCargoes = seizable;
                    } else {
                        // Auto-transfer up to emptyHolds (descending holdIndex to avoid compaction shifts)
                        std::vector<SeizableCargo> toTransfer(
                            seizable.begin(),
                            seizable.begin() + std::min<size_t>(seizable.size(), static_cast<size_t>(emptyHolds)));
                        std::sort(toTransfer.begin(), toTransfer.end(),
                                  [](const SeizableCargo& a, const SeizableCargo& b) {
                                      return a.holdIndex > b.holdIndex;
                                  });
                        for (const auto& item : toTransfer) {
                            int cType = -1, cAmt = 0;
                            if (transferSeizedCargo(state, winningUnitIdx, losingUnitIdx, item.holdIndex, cType, cAmt)) {
                                result.plunderedCargoType = cType;
                                result.plunderedCargoAmount = cAmt;
                            }
                        }

                        if (result.plunderedCargoAmount > 0) {
                            result.dialogName = "CARGOCAPTURE";
                            std::string loserNation = "";
                            if (loser->type != static_cast<uint8_t>(Colonize::UnitType::Privateer)) {
                                if (loser->owner < gameData.getCountries().size()) {
                                    loserNation = gameData.getCountries()[loser->owner].nationality;
                                } else {
                                    loserNation = "Foreign";
                                }
                            }
                            std::string winnerNation = "";
                            if (winner->type != static_cast<uint8_t>(Colonize::UnitType::Privateer)) {
                                if (winner->owner < gameData.getCountries().size()) {
                                    winnerNation = gameData.getCountries()[winner->owner].nationality;
                                } else {
                                    winnerNation = "Friendly";
                                }
                            }
                            const auto* wInfo = gameData.getUnitByIndex(winner->type);
                            std::string winnerShipName = wInfo ? wInfo->name : "Warship";
                            std::string cName = (result.plunderedCargoType >= 0 &&
                                                 result.plunderedCargoType < static_cast<int>(gameData.getCargos().size()))
                                ? gameData.getCargos()[result.plunderedCargoType].name : "Cargo";

                            result.stringTokens = { loserNation, cName, winnerNation, winnerShipName };
                            result.numberTokens = { result.plunderedCargoAmount };
                        }
                    }
                }
            }
        } else if (loserType == Colonize::UnitType::WagonTrain) {
            lossType = CombatLossType::CapturedWagon;
            std::string loserNat = (loser->owner < gameData.getCountries().size())
                ? gameData.getCountries()[loser->owner].nationality : "European";
            if (winner && winner->owner >= 4) {
                result.dialogName = "LOOTWAGONS";
                const uint8_t indNorm = NativeSystem::getNormalizedNation(winner->owner);
                std::string tribePlural = (indNorm < gameData.getTribes().size())
                    ? gameData.getTribes()[indNorm].pluralName : "Indians";
                std::string locName = "the wilderness";
                int bestDist = 999;
                for (const auto& c : state.getColonies()) {
                    int d = std::max(std::abs(c.x - loser->x), std::abs(c.y - loser->y));
                    if (d < bestDist && d <= 6) {
                        bestDist = d;
                        locName = c.name;
                    }
                }
                result.stringTokens = { tribePlural, "", "", locName };
                shouldRemoveLoser = true;
            } else {
                result.dialogName = "WAGONCAPTURE";
                std::string winnerNat = (winner && winner->owner < gameData.getCountries().size())
                    ? gameData.getCountries()[winner->owner].nationality : "Foreign";
                result.stringTokens = { loserNat, winnerNat };
                if (winner) {
                    loser->owner = winner->owner;
                }
            }
        } else if (loserType == Colonize::UnitType::Treasure) {
            lossType = CombatLossType::CapturedTreasure;
            result.dialogName = "LOOTCAPTURE";
            result.plunderedGold = static_cast<int>(loser->profession) * 100;
            std::string loserNat = (loser->owner < gameData.getCountries().size())
                ? gameData.getCountries()[loser->owner].nationality : "European";
            std::string winnerNat = (winner && winner->owner < gameData.getCountries().size())
                ? gameData.getCountries()[winner->owner].nationality : "Foreign";
            result.stringTokens = { loserNat, winnerNat };
            result.numberTokens = { result.plunderedGold };
            if (winner && winner->owner < Colonize::NUM_NATIONS) {
                const auto nat = static_cast<Colonize::Nation>(winner->owner);
                state.setGold(nat, state.getGold(nat) + result.plunderedGold);
            }
            shouldRemoveLoser = true;
        }

        const int loserNewType = shouldRemoveLoser ? -1 : loser->type;
        if (result.attackerWon) {
            result.defenderLoss = lossType;
            result.defenderNewType = loserNewType;
        } else {
            result.attackerLoss = lossType;
            result.attackerNewType = loserNewType;
        }
    }

    if (winner) {
        const auto winType = static_cast<Colonize::UnitType>(winner->type);
        if (winType == Colonize::UnitType::Soldier || winType == Colonize::UnitType::Dragoon) {
            const auto* winInfo = gameData.getUnitByIndex(static_cast<uint8_t>(winType));
            const std::string winUnitName = winInfo ? winInfo->name : "";
            if (isVeteran(*winner)) {
                // During revolution, Veteran troops harden into the Continental Army / Cavalry upon victory
                if (state.isRevolution() && winner->owner < 4) {
                    if (winType == Colonize::UnitType::Dragoon ||
                        winner->profession == static_cast<uint8_t>(Colonize::Profession::VeteranDragoon)) {
                        winner->type = static_cast<uint8_t>(Colonize::UnitType::ContinentalCavalry);
                        result.dialogName = "CONTINENTAL";
                        result.stringTokens = { winUnitName };
                        result.numberTokens.clear();
                    } else if (winType == Colonize::UnitType::Soldier ||
                               winner->profession == static_cast<uint8_t>(Colonize::Profession::VeteranSoldier)) {
                        winner->type = static_cast<uint8_t>(Colonize::UnitType::ContinentalArmy);
                        result.dialogName = "CONTINENTAL";
                        result.stringTokens = { winUnitName };
                        result.numberTokens.clear();
                    }
                }
            } else {
                const bool hasWashington = state.hasFoundingFather(winner->owner, Colonize::FoundingFatherId::GeorgeWashington);
                if (hasWashington) {
                    winner->profession = (winType == Colonize::UnitType::Dragoon)
                        ? static_cast<uint8_t>(Colonize::Profession::VeteranDragoon)
                        : static_cast<uint8_t>(Colonize::Profession::VeteranSoldier);
                    if (result.attackerWon) {
                        result.attackerPromotedToVeteran = true;
                    } else {
                        result.defenderPromotedToVeteran = true;
                    }
                    result.dialogName = "VETERAN";
                    result.stringTokens = { winUnitName };
                    result.numberTokens.clear();
                }
            }
        }
    }

    if (winner && winner->owner >= 4 && loser && loser->owner < 4 &&
        (result.dialogName == "INDIANWIN0" || result.dialogName == "INDIANWIN1" || result.dialogName == "INDIANWIN2")) {
        std::string tribePlural = "Indians";
        std::string tribeSingular = "Indian";
        const uint8_t indNorm = NativeSystem::getNormalizedNation(winner->owner);
        if (indNorm < gameData.getTribes().size()) {
            tribePlural = gameData.getTribes()[indNorm].pluralName;
            tribeSingular = gameData.getTribes()[indNorm].singularName;
        }

        std::string loserNation = "European";
        if (loser->owner < gameData.getCountries().size()) {
            loserNation = gameData.getCountries()[loser->owner].nationality;
        }
        const auto* lInfo = gameData.getUnitByIndex(odds.defenderUnitIndex == losingUnitIdx ? odds.defenderType : odds.attackerType);
        std::string loserUnitName = lInfo ? lInfo->name : "Unit";

        std::string locationName = "the wilderness";
        int bestDist = 999;
        for (const auto& c : state.getColonies()) {
            int d = std::max(std::abs(c.x - loser->x), std::abs(c.y - loser->y));
            if (d < bestDist && d <= 6) {
                bestDist = d;
                locationName = c.name;
            }
        }

        result.stringTokens = { tribePlural, loserNation, loserUnitName, locationName, tribeSingular };
    }

    int trackedRefIdx = odds.attackerUnitIndex;
    auto recordRemoval = [&](int remIdx) {
        if (trackedRefIdx >= 0 && remIdx <= trackedRefIdx) {
            ++result.removedAtOrBeforeAttacker;
            --trackedRefIdx;
        }
    };

    // Remove any passengers lost aboard a sunk or damaged ship (manual p. 86) so they are
    // never left stranded on open water.
    if (!lostShipPassengers.empty()) {
        std::sort(lostShipPassengers.rbegin(), lostShipPassengers.rend());
        lostShipPassengers.erase(
            std::unique(lostShipPassengers.begin(), lostShipPassengers.end()),
            lostShipPassengers.end());
        for (int pIdx : lostShipPassengers) {
            if (pIdx < 0 || pIdx >= static_cast<int>(state.getUnits().size()) || pIdx == losingUnitIdx) {
                continue;
            }
            state.removeUnit(pIdx);
            recordRemoval(pIdx);
            if (pIdx < losingUnitIdx) {
                --losingUnitIdx;
            }
            if (pIdx == curAttackerIdx) {
                curAttackerIdx = -1;
            } else if (pIdx < curAttackerIdx) {
                --curAttackerIdx;
            }
            if (result.victorShipIndex >= 0 && pIdx < result.victorShipIndex) {
                --result.victorShipIndex;
            }
            if (result.defeatedShipIndex >= 0 && pIdx < result.defeatedShipIndex) {
                --result.defeatedShipIndex;
            }
        }
    }

    // Safely remove the loser after winner promotion processing
    if (shouldRemoveLoser && losingUnitIdx >= 0) {
        state.removeUnit(losingUnitIdx);
        recordRemoval(losingUnitIdx);
        if (losingUnitIdx == curAttackerIdx) {
            curAttackerIdx = -1;
        } else if (losingUnitIdx < curAttackerIdx) {
            --curAttackerIdx;
        }
    }
    attacker = (curAttackerIdx >= 0) ? state.getUnit(curAttackerIdx) : nullptr;

    // Colony Siege & Conquest
    if (result.attackerWon && odds.defenderColonyIndex >= 0 &&
        odds.defenderColonyIndex < static_cast<int>(state.getColonies().size())) {
        const int colIdx = odds.defenderColonyIndex;
        bool defendersRemain = false;
        for (const auto& u : state.getUnits()) {
            if (u.type != 0xFF && !u.isInEuropeOrTransit() &&
                u.owner == odds.defenderOwner &&
                u.x == state.getColonies()[colIdx].x &&
                u.y == state.getColonies()[colIdx].y) {
                if (isMilitaryLandUnit(u.type) ||
                    u.type == static_cast<uint8_t>(Colonize::UnitType::Colonist) ||
                    u.type == static_cast<uint8_t>(Colonize::UnitType::Pioneer) ||
                    u.type == static_cast<uint8_t>(Colonize::UnitType::Scout) ||
                    u.type == static_cast<uint8_t>(Colonize::UnitType::Missionary)) {
                    defendersRemain = true;
                    break;
                }
            }
        }

        if (!defendersRemain && attacker) {
            if (attacker->owner >= 4) {
                // Attacker is a Native American Tribe (Story 6.3 & Native System)
                auto& col = state.getColonies()[colIdx];
                const std::string colonyName = col.name;
                const int colonyX = col.x;
                const int colonyY = col.y;

                std::string tribePlural = "Indians";
                std::string tribeSingular = "Indian";
                const uint8_t indNorm = NativeSystem::getNormalizedNation(attacker->owner);
                if (indNorm < gameData.getTribes().size()) {
                    tribePlural = gameData.getTribes()[indNorm].pluralName;
                    tribeSingular = gameData.getTribes()[indNorm].singularName;
                }

                std::string victimNation = "European";
                if (odds.defenderOwner < gameData.getCountries().size()) {
                    victimNation = gameData.getCountries()[odds.defenderOwner].nationality;
                }

                if (col.population <= 1) {
                    // Colony burned to the ground!
                    result.burnedColony = true;
                    result.dialogName = "INDIANBURNCOLONY";
                    result.soundName = "ColonyBurning";
                    result.stringTokens = { tribePlural, victimNation, "", colonyName };

                    // Clear surrounding layer 2 territory ownership
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            const int cx = colonyX + dx;
                            const int cy = colonyY + dy;
                            if (cx >= 0 && cx < state.getMapWidth() && cy >= 0 && cy < state.getMapHeight()) {
                                auto t2 = state.getTile(2, cx, cy);
                                if (((t2.full >> 4) & 0x0F) == odds.defenderOwner) {
                                    t2.full = static_cast<uint8_t>(0xF0u | (t2.full & 0x0Fu));
                                    state.setTile(2, cx, cy, t2);
                                }
                            }
                        }
                    }

                    // Remove colony from state
                    state.removeColony(colIdx);
                } else {
                    // Colony raided!
                    result.raidedColony = true;
                    result.dialogName = "INDIANSURPRISE";
                    result.soundName = "ColonyBurning";
                    result.stringTokens = { tribePlural, colonyName, tribeSingular };

                    // Check if colony warehouse has muskets or horses that can be seized (manual p. 85)
                    const size_t kMusketsIdx = static_cast<size_t>(Colonize::CargoType::Muskets);
                    const size_t kHorsesIdx = static_cast<size_t>(Colonize::CargoType::Horses);

                    if (attacker->type == static_cast<uint8_t>(Colonize::UnitType::Brave) ||
                        attacker->type == static_cast<uint8_t>(Colonize::UnitType::MountedBrave)) {
                        if (kMusketsIdx < 16 && col.stock[kMusketsIdx] >= 25) {
                            col.stock[kMusketsIdx] -= 25;
                            if (attacker->type == static_cast<uint8_t>(Colonize::UnitType::Brave)) {
                                attacker->type = static_cast<uint8_t>(Colonize::UnitType::ArmedBrave);
                            } else {
                                attacker->type = static_cast<uint8_t>(Colonize::UnitType::MountedWarrior);
                            }
                        }
                    }
                    if (attacker->type == static_cast<uint8_t>(Colonize::UnitType::Brave) ||
                        attacker->type == static_cast<uint8_t>(Colonize::UnitType::ArmedBrave)) {
                        if (kHorsesIdx < 16 && col.stock[kHorsesIdx] >= 25) {
                            col.stock[kHorsesIdx] -= 25;
                            if (attacker->type == static_cast<uint8_t>(Colonize::UnitType::Brave)) {
                                attacker->type = static_cast<uint8_t>(Colonize::UnitType::MountedBrave);
                            } else {
                                attacker->type = static_cast<uint8_t>(Colonize::UnitType::MountedWarrior);
                            }
                        }
                    }

                    // Reduce colony population by 1 and clear vacated tile/school slots
                    const int removedIdx = static_cast<int>(col.population) - 1;
                    if (col.population > 1) {
                        --col.population;
                        col.rebelDivisor = (col.rebelDivisor > 100) ? (col.rebelDivisor - 100) : 1;
                    }
                    if (removedIdx >= 1 && removedIdx < 32) {
                        col.occupation[removedIdx] = 0xFF;
                        col.profession[removedIdx] = 0xFF;
                        for (int t = 0; t < 8; ++t) {
                            if (col.tiles[t] == removedIdx) {
                                col.tiles[t] = -1;
                            }
                        }
                        for (int s = 0; s < 3; ++s) {
                            if (col.schoolSlots[s].teacherIdx == removedIdx) {
                                col.schoolSlots[s].teacherIdx = 255;
                                col.schoolSlots[s].studentIdx = 255;
                                col.schoolSlots[s].turnsWorked = 0;
                                col.schoolSlots[s].turnsRequired = 0;
                            }
                            if (col.schoolSlots[s].studentIdx == removedIdx) {
                                col.schoolSlots[s].studentIdx = 255;
                                col.schoolSlots[s].turnsWorked = 0;
                                col.schoolSlots[s].turnsRequired = 0;
                            }
                        }
                    }
                }
            } else {
                // European or REF conquest
                const bool attackerIsRef = isToryUnit(state, *attacker);
                uint8_t conquerorNation = attacker->owner;
                if (attackerIsRef) {
                    AI::ClassicDiplomacyStrategy::ensureKingRefNationSlot(
                        state, gameData, nullptr, /*requireThresholds=*/false);
                    if (state.getHeader().kingRefNation >= 0) {
                        conquerorNation = static_cast<uint8_t>(state.getHeader().kingRefNation);
                    }
                }
                resolveColonyCapture(state, gameData, colIdx, conquerorNation, result.plunderedGold);
                result.capturedColony = true;
                result.dialogName = "CAPTURED";

                const int oldAttX = static_cast<int>(attacker->x);
                const int oldAttY = static_cast<int>(attacker->y);
                attacker->setMapPosition(state.getColonies()[colIdx].x, state.getColonies()[colIdx].y);
                state.updateUnitLayer1Bit(oldAttX, oldAttY);
                state.updateUnitLayer1Bit(attacker->x, attacker->y);

                std::string conquerorNationName = "Foreign Power";
                if (attacker->owner < gameData.getCountries().size()) {
                    conquerorNationName = gameData.getCountries()[attacker->owner].nationality;
                }
                std::string colonyName = state.getColonies()[colIdx].name;
                result.stringTokens = { conquerorNationName, "", colonyName };
                result.numberTokens = { result.plunderedGold };
            }
        }
    }

    // Indian Village Siege, Population Decrement & Destruction (VICEROY.EXE:0x5d320..0x5d37e)
    // Only attacks against the village's intrinsic garrison (no defending unit on the tile)
    // reduce village population or burn down the settlement.
    if (result.attackerWon && odds.defenderUnitIndex < 0 && odds.defenderVillageIndex >= 0 &&
        odds.defenderVillageIndex < static_cast<int>(state.getTribes().size()) && attacker) {
        auto& tr = state.getTribes()[odds.defenderVillageIndex];
        if (tr.population > 1) {
            --tr.population;
            result.damagedVillage = true;
        } else {
            result.destroyedVillage = true;
            const bool wasCapital = (tr.state.capital != 0);
            const uint8_t attOwner = attacker->owner;
            const uint8_t indNorm = NativeSystem::getNormalizedNation(tr.nation);
            const uint16_t villageX = tr.x;
            const uint16_t villageY = tr.y;

            if (attOwner < Colonize::NUM_NATIONS) {
                state.getNation(attOwner).villagesBurned++;
                if (state.getPlayer(attOwner).control ==
                    static_cast<uint8_t>(Colonize::PlayerControl::Human)) {
                    if (auto* rel = state.getIndianRelations(indNorm)) {
                        rel->aiFlags |= Colonize::kIndianAiFlagGrudge;
                    }
                }
            }

            const auto* rel = state.getIndianRelations(indNorm);
            const int techLevel = rel ? static_cast<int>(rel->level) : ((indNorm < 2) ? 2 : 1);
            int baseGold = (indNorm < 2) ? 5000 : 800;
            if (state.hasFoundingFather(attOwner, Colonize::FoundingFatherId::HernanCortes)) {
                baseGold = (baseGold * 150) / 100;
            }
            result.treasureSpawnGold = baseGold;

            Colonize::UnitData treasure{};
            treasure.type = static_cast<uint8_t>(Colonize::UnitType::Treasure);
            treasure.owner = attOwner;
            treasure.x = villageX;
            treasure.y = villageY;
            treasure.profession = static_cast<uint8_t>(std::clamp(baseGold / 100, 1, 255));
            state.addUnit(treasure);
            attacker = (curAttackerIdx >= 0) ? state.getUnit(curAttackerIdx) : nullptr;

            state.removeTribe(odds.defenderVillageIndex);

            // Destroying a tribal capital with surviving villages calms that tribe (@INDIANBOW, VICEROY.EXE:0x5e1f0..0x5e2bc)
            if (wasCapital && attOwner < Colonize::NUM_NATIONS &&
                indNorm < Colonize::NUM_INDIAN_NATIONS) {
                bool hasSurvivingVillage = false;
                for (auto& remaining : state.getTribes()) {
                    if (remaining.population > 0 &&
                        NativeSystem::getNormalizedNation(remaining.nation) == indNorm) {
                        hasSurvivingVillage = true;
                        remaining.setAlarm(attOwner, 0);
                    }
                }
                if (hasSurvivingVillage) {
                    if (auto* bowRel = state.getIndianRelations(indNorm)) {
                        if (bowRel->aggr[attOwner].aggr > 15) {
                            bowRel->aggr[attOwner].aggr = 15;
                        }
                    }
                    result.destroyedTribalCapital = true;
                    result.bowedTribeIndex = static_cast<int>(indNorm);
                }
            }

            result.dialogName = "LOOT";
            result.soundName = "ColonyBurning";
            std::string attNat = (attOwner < gameData.getCountries().size())
                ? gameData.getCountries()[attOwner].nationality : "Spanish";
            std::string tribeName = (indNorm < gameData.getTribes().size())
                ? gameData.getTribes()[indNorm].singularName : "Indian";
            std::string villageNoun = (indNorm < 2) ? "city" : "village";
            const auto& civLevels = gameData.getCivLevels();
            if (wasCapital && civLevels.size() > 4 && !civLevels[4].settlementName.empty()) {
                villageNoun = civLevels[4].settlementName;
                std::transform(villageNoun.begin(), villageNoun.end(), villageNoun.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            } else if (techLevel >= 0 && techLevel < static_cast<int>(civLevels.size()) &&
                       !civLevels[techLevel].settlementName.empty()) {
                villageNoun = civLevels[techLevel].settlementName;
                std::transform(villageNoun.begin(), villageNoun.end(), villageNoun.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            }
            result.stringTokens = { attNat, tribeName, villageNoun };
            result.numberTokens = { baseGold };
        }
    }

    // Land Combat Sound Effects (Story 6.2 & Story 6.3)
    if (result.soundName.empty()) {
        const auto attType = attackerTypeSaved;

        if (attType == Colonize::UnitType::Dragoon ||
            attType == Colonize::UnitType::ContinentalCavalry ||
            attType == Colonize::UnitType::ToryCavalry ||
            attType == Colonize::UnitType::MountedBrave ||
            attType == Colonize::UnitType::MountedWarrior) {
            result.soundName = "DragoonAttackGunfire";
        } else if (attType == Colonize::UnitType::Artillery) {
            result.soundName = "SmallCannonClose";
        } else if (attType == Colonize::UnitType::Soldier ||
                   attType == Colonize::UnitType::ContinentalArmy ||
                   attType == Colonize::UnitType::ToryRegular ||
                   attType == Colonize::UnitType::ArmedBrave) {
            result.soundName = "MusketVolley";
        } else if (shouldRemoveLoser) {
            result.soundName = "UnitPerishing";
        }
    }

    return result;
}

// =============================================================================
// 5. Colony Sieges, Capture & Coastal Fort Bombardment (Story 6.3)
// =============================================================================

bool CombatSystem::resolveColonyCapture(
    GameState& state,
    const Colonize::GameData& gameData,
    int colonyIndex,
    uint8_t conquerorNation,
    int& outPlunderedGold
) {
    (void)gameData;
    if (colonyIndex < 0 || colonyIndex >= static_cast<int>(state.getColonies().size())) {
        return false;
    }

    auto& col = state.getColonies()[colonyIndex];
    const uint8_t oldOwner = col.nation;

    // Calculate total national population across all colonies belonging to the victim nation
    // BEFORE transferring colony ownership (ground truth from VICEROY.EXE 0x5da20-0x5dab0)
    int victimTotalPop = 0;
    for (const auto& c : state.getColonies()) {
        if (c.nation == oldOwner) {
            victimTotalPop += std::max(1, static_cast<int>(c.population));
        }
    }
    const int capturedColPop = std::max(1, static_cast<int>(col.population));
    victimTotalPop = std::max(capturedColPop, victimTotalPop);

    outPlunderedGold = 0;
    if (oldOwner != conquerorNation &&
        oldOwner < Colonize::NUM_NATIONS && conquerorNation < Colonize::NUM_NATIONS) {
        const auto oldNat = static_cast<Colonize::Nation>(oldOwner);
        const auto newNat = static_cast<Colonize::Nation>(conquerorNation);
        const uint32_t currentGold = state.getGold(oldNat);

        // Ground truth formula from VICEROY.EXE 0x5da20-0x5dab0:
        // Plundered Gold = floor((Victim Treasury * Captured Colony Population) / Total National Population)
        if (victimTotalPop > 0 && currentGold > 0) {
            const uint64_t calc = (static_cast<uint64_t>(currentGold) * static_cast<uint64_t>(capturedColPop)) / static_cast<uint64_t>(victimTotalPop);
            outPlunderedGold = static_cast<int>(std::min(calc, static_cast<uint64_t>(currentGold)));
        }

        state.setGold(oldNat, currentGold >= static_cast<uint32_t>(outPlunderedGold) ? currentGold - outPlunderedGold : 0);
        state.setGold(newNat, state.getGold(newNat) + outPlunderedGold);
    }

    // Transfer colony allegiance (warehouse cargo stock and colonist occupations/professions remain intact)
    col.nation = conquerorNation;

    // Any remaining non-naval units stationed at the colony (e.g. Wagon Trains)
    // belonging to the old owner transfer allegiance to the conqueror.
    for (size_t i = 0; i < state.getUnits().size(); ++i) {
        auto* u = state.getUnit(static_cast<int>(i));
        if (u && u->type != 0xFF && !u->isInEuropeOrTransit() &&
            u->owner == oldOwner && u->x == col.x && u->y == col.y &&
            !MovementSystem::isNavalUnit(gameData, u->type)) {
            u->owner = conquerorNation;
        }
    }

    // Update surrounding territory control (layer 2)
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int cx = col.x + dx;
            const int cy = col.y + dy;
            if (cx >= 0 && cx < state.getMapWidth() && cy >= 0 && cy < state.getMapHeight()) {
                auto t2 = state.getTile(2, cx, cy);
                const int currentOwner = (t2.full >> 4) & 0x0F;
                if (currentOwner == oldOwner) {
                    t2.full = (conquerorNation << 4) | (t2.full & 0x0F);
                    state.setTile(2, cx, cy, t2);
                }
            }
        }
    }

    return true;
}

bool CombatSystem::checkCoastalFortBombardment(
    GameState& state,
    const Colonize::GameData& gameData,
    int shipUnitIndex,
    int shipX, int shipY,
    CombatResult* outResult
) {
    auto* ship = state.getUnit(shipUnitIndex);
    if (!ship || ship->type == 0xFF || !MovementSystem::isNavalUnit(gameData, ship->type)) {
        return false;
    }

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const int cx = shipX + dx;
            const int cy = shipY + dy;
            if (cx < 0 || cx >= state.getMapWidth() || cy < 0 || cy >= state.getMapHeight()) {
                continue;
            }

            const auto* col = state.getColonyAt(cx, cy);
            const int stockadeTier = col ? Colony::getBuildingTier(col->buildings.stockade) : 0;
            if (!col || stockadeTier < 2) {
                continue;
            }

            bool hostileToShip = isAtWar(state, col->nation, ship->owner);
            const bool colIsRef = state.isRevolution() && UnitActionSystem::isRefOccupiedColony(state, *col);
            if (state.isRevolution()) {
                const bool shipIsRef = isToryUnit(state, *ship);
                const int humanIdx = state.getHumanPlayerIndex();
                if (colIsRef && !shipIsRef && static_cast<int>(ship->owner) == humanIdx) {
                    hostileToShip = true;
                } else if (!colIsRef && static_cast<int>(col->nation) == humanIdx && shipIsRef) {
                    hostileToShip = true;
                } else if (colIsRef && shipIsRef) {
                    hostileToShip = false;
                }
            }
            if (!hostileToShip) {
                continue;
            }

            // Count garrisoned Artillery inside the colony (MicroProse Colonization manual p. 87)
            int garrisonArtilleryCount = 0;
            for (const auto& u : state.getUnits()) {
                const bool unitIsRef = state.isRevolution() && isToryUnit(state, u);
                const bool sameColFaction = colIsRef ? unitIsRef : (u.owner == col->nation && !unitIsRef);
                if (u.type == static_cast<uint8_t>(Colonize::UnitType::Artillery) &&
                    !u.isInEuropeOrTransit() &&
                    sameColFaction && u.x == col->x && u.y == col->y && !u.isDamaged()) {
                    garrisonArtilleryCount++;
                }
            }
            const float artBonusPerUnit = (stockadeTier >= 3) ? 6.0f : 4.0f;
            const float artilleryBonus = artBonusPerUnit * garrisonArtilleryCount;

            CombatOdds odds;
            odds.attackerUnitIndex = -1;
            odds.defenderUnitIndex = shipUnitIndex;
            odds.attackerName = (stockadeTier >= 3) ? "Coastal Fortress" : "Coastal Fort";
            const auto* shipInfo = gameData.getUnitByIndex(ship->type);
            const std::string shipName = shipInfo ? shipInfo->name : "Ship";
            odds.defenderName = shipName;
            odds.baseAttack = (stockadeTier >= 3 ? 12.0f : 8.0f) + artilleryBonus;
            odds.baseDefense = getBaseDefense(gameData, ship->type);
            if (garrisonArtilleryCount > 0) {
                odds.attackModifiers.push_back({ "Artillery", garrisonArtilleryCount * 50 });
            }
            odds.effectiveAttack = odds.baseAttack;
            odds.effectiveDefense = odds.baseDefense;
            odds.attackerWinProbability = odds.effectiveAttack / (odds.effectiveAttack + odds.effectiveDefense);
            odds.attackerWinPercent = static_cast<int>(std::round(odds.attackerWinProbability * 100.0f));

            // Ship enters the fort's zone of patrol - slows progress / expends all remaining moves (manual p. 87)
            const int maxSub = MovementSystem::getMaxSubPoints(gameData, *ship, state);
            ship->moves = static_cast<uint8_t>(maxSub);

            const std::string fortName = (stockadeTier >= 3) ? "Fortress" : "Fort";
            std::string shipNation = "";
            std::string shipHomePort = "home port";
            if (ship->type != static_cast<uint8_t>(Colonize::UnitType::Privateer)) {
                if (ship->owner < gameData.getCountries().size()) {
                    shipNation = gameData.getCountries()[ship->owner].nationality;
                    shipHomePort = gameData.getCountries()[ship->owner].homePort;
                } else {
                    shipNation = "Foreign";
                }
            }

            auto res = resolveCombat(state, gameData, odds);
            res.soundName = "NavalCannonBlast";

            if (res.attackerWon) {
                // Battery damaged or sank the vessel
                if (res.defenderLoss == CombatLossType::SunkPrivateer) {
                    res.dialogName = "SHIPSUNK";
                    res.soundName = "ShipSinking";
                    res.stringTokens = { shipNation, shipName, "Coastal", fortName };
                } else {
                    res.dialogName = "SHIPDAMAGE";
                    res.soundName = "ShipDamaged";
                    res.stringTokens = { shipNation, shipName, shipHomePort };
                }
            } else {
                // Battery fired upon passing vessel
                res.dialogName = "FORTFIRE";
                res.soundName = "NavalCannonBlast";
                res.stringTokens = { fortName, col->name, shipNation, shipName };
            }

            if (outResult) {
                *outResult = res;
            }
            return true;
        }
    }

    return false;
}

// =============================================================================
// 6. Naval Warfare & Privateer Commerce Raiding (Story 6.4)
// =============================================================================

int CombatSystem::getAvailableCargoHolds(
    const GameState& state,
    const Colonize::GameData& gameData,
    int shipIndex
) {
    const auto* ship = state.getUnit(shipIndex);
    if (!ship || ship->type == 0xFF) {
        return 0;
    }

    int maxHolds = 2;
    const auto* info = gameData.getUnitByIndex(ship->type);
    if (info && info->cargo > 0) {
        maxHolds = std::min(6, info->cargo);
    } else {
        const auto vType = static_cast<Colonize::UnitType>(ship->type);
        if (vType == Colonize::UnitType::Caravel || vType == Colonize::UnitType::Privateer) {
            maxHolds = 2;
        } else if (vType == Colonize::UnitType::Merchantman || vType == Colonize::UnitType::Frigate) {
            maxHolds = 4;
        } else if (vType == Colonize::UnitType::Galleon || vType == Colonize::UnitType::ManOWar) {
            maxHolds = 6;
        }
    }

    const int occupied = MovementSystem::getTotalUsedHolds(state, gameData, shipIndex);

    return std::max(0, maxHolds - occupied);
}

std::vector<SeizableCargo> CombatSystem::getSeizableCargoes(
    const GameState& state,
    const Colonize::GameData& gameData,
    int defeatedShipIndex
) {
    std::vector<SeizableCargo> list;
    const auto* ship = state.getUnit(defeatedShipIndex);
    if (!ship || ship->type == 0xFF) {
        return list;
    }

    const int activeHolds = ship->getActiveCommodityHoldCount();
    for (int h = 0; h < activeHolds; ++h) {
        if (ship->cargoHold[h] > 0) {
            const int cType = ship->getCargoItem(h);
            const int amt = ship->cargoHold[h];
            std::string cName = (cType >= 0 && cType < static_cast<int>(gameData.getCargos().size()))
                ? gameData.getCargos()[cType].name : "Cargo";
            list.push_back({ h, cType, amt, cName });
        }
    }
    return list;
}

bool CombatSystem::transferSeizedCargo(
    GameState& state,
    int victorShipIndex,
    int defeatedShipIndex,
    int defeatedHoldIndex,
    int& outCargoType,
    int& outCargoAmount
) {
    outCargoType = -1;
    outCargoAmount = 0;

    auto* victor = state.getUnit(victorShipIndex);
    auto* defeated = state.getUnit(defeatedShipIndex);
    if (!victor || !defeated || defeatedHoldIndex < 0 ||
        defeatedHoldIndex >= defeated->getActiveCommodityHoldCount()) {
        return false;
    }

    if (defeated->cargoHold[defeatedHoldIndex] == 0) {
        return false;
    }

    int maxVictorHolds = 2;
    if (state.getGameData()) {
        const auto* vInfo = state.getGameData()->getUnitByIndex(victor->type);
        if (vInfo && vInfo->cargo > 0) {
            maxVictorHolds = std::min(6, vInfo->cargo);
        }
    } else {
        const auto vType = static_cast<Colonize::UnitType>(victor->type);
        if (vType == Colonize::UnitType::Caravel || vType == Colonize::UnitType::Privateer) {
            maxVictorHolds = 2;
        } else if (vType == Colonize::UnitType::Merchantman || vType == Colonize::UnitType::Frigate) {
            maxVictorHolds = 4;
        } else if (vType == Colonize::UnitType::Galleon || vType == Colonize::UnitType::ManOWar) {
            maxVictorHolds = 6;
        }
    }

    const int victorActive = victor->getActiveCommodityHoldCount();
    int victorTotalUsed = victorActive;
    for (int pidx : MovementSystem::getContainedUnits(state, victorShipIndex)) {
        const auto* pu = state.getUnit(pidx);
        if (pu && pu->type != 0xFF) {
            victorTotalUsed += (pu->type == static_cast<uint8_t>(Colonize::UnitType::Treasure)) ? 6 : 1;
        }
    }
    int targetVh = -1;
    for (int vh = 0; vh < victorActive; ++vh) {
        if (victor->cargoHold[vh] == 0) {
            targetVh = vh;
            break;
        }
    }
    const bool appending = (targetVh < 0);
    if (appending && victorActive < maxVictorHolds && victorTotalUsed < maxVictorHolds) {
        targetVh = victorActive;
    }

    if (targetVh >= 0) {
        const int cargo = defeated->getCargoItem(defeatedHoldIndex);
        const int amount = defeated->cargoHold[defeatedHoldIndex];

        victor->setCargoItem(targetVh, static_cast<uint8_t>(cargo));
        victor->cargoHold[targetVh] = static_cast<uint8_t>(amount);
        if (appending) {
            victor->holdsOccupied = static_cast<uint8_t>(targetVh + 1);
        }
        defeated->removeCommodityHoldSlot(defeatedHoldIndex);

        outCargoType = cargo;
        outCargoAmount = amount;
        return true;
    }

    return false;
}

void CombatSystem::plunderShipCargo(
    GameState& state,
    int victorShipIndex,
    int defeatedShipIndex,
    int& outCargoType,
    int& outCargoAmount
) {
    outCargoType = -1;
    outCargoAmount = 0;

    auto* defeated = state.getUnit(defeatedShipIndex);
    if (!defeated) {
        return;
    }

    const int activeHolds = defeated->getActiveCommodityHoldCount();
    for (int h = 0; h < activeHolds; ++h) {
        if (defeated->cargoHold[h] > 0) {
            if (transferSeizedCargo(state, victorShipIndex, defeatedShipIndex, h, outCargoType, outCargoAmount)) {
                return;
            }
        }
    }
}

bool CombatSystem::isBlockedByPatrolZone(
    const GameState& state,
    const Colonize::GameData& gameData,
    int movingShipIndex,
    int targetX, int targetY
) {
    const auto* mover = state.getUnit(movingShipIndex);
    if (!mover || !MovementSystem::isNavalUnit(gameData, mover->type)) {
        return false;
    }

    for (const auto& u : state.getUnits()) {
        if (u.type == 0xFF || u.isInEuropeOrTransit()) {
            continue;
        }
        const bool revHostile = state.isRevolution() && (u.owner == mover->owner) &&
                                (isToryUnit(state, u) != isToryUnit(state, *mover));
        if (u.owner == mover->owner && !revHostile) {
            continue;
        }
        if (!MovementSystem::isNavalUnit(gameData, u.type)) {
            continue;
        }

        const auto uType = static_cast<Colonize::UnitType>(u.type);
        const bool isArmedWarship = (uType == Colonize::UnitType::Privateer ||
                                     uType == Colonize::UnitType::Frigate ||
                                     uType == Colonize::UnitType::ManOWar);
        if (!isArmedWarship) {
            continue;
        }

        if (std::abs(u.x - targetX) <= 1 && std::abs(u.y - targetY) <= 1) {
            if (revHostile || uType == Colonize::UnitType::Privateer || isAtWar(state, mover->owner, u.owner)) {
                return true;
            }
        }
    }

    return false;
}

// =============================================================================
// 7. Mercenary Forces System (Story 6.5, MS-DOS VICEROY.EXE:0x3D30E..0x3E611)
// =============================================================================

std::optional<MercenaryDeliveryTarget> CombatSystem::findMercenaryDeliveryTarget(
    const GameState& state,
    uint8_t nation,
    std::optional<uint32_t> rngSeed
) {
    if (nation >= Colonize::NUM_NATIONS) {
        return std::nullopt;
    }

    static constexpr int kDx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    static constexpr int kDy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

    const int mapW = state.getMapWidth();
    const int mapH = state.getMapHeight();
    const int16_t kingRefNation = state.getHeader().kingRefNation;

    struct Candidate {
        int colonyIndex = -1;
        int colonyX = -1;
        int colonyY = -1;
        int shipX = -1;
        int shipY = -1;
        int weight = 1;
        std::string colonyName;
    };

    std::vector<Candidate> candidates;
    candidates.reserve(10);

    const auto& colonies = state.getColonies();
    for (size_t ci = 0; ci < colonies.size() && candidates.size() < 10; ++ci) {
        const auto& col = colonies[ci];
        // Strict ownership check: ONLY player's own non-REF-occupied colonies
        if (col.nation != nation || UnitActionSystem::isRefOccupiedColony(state, col)) {
            continue;
        }
        const bool isCoastal = ((col.statusFlags & Colony::kColonyFlagCoastalPort) != 0) ||
                               Colony::isCoastal(col, state);
        if (!isCoastal) {
            continue;
        }

        const uint8_t colContinent = state.getTile(2, col.x, col.y).full & 0x0F;
        int bestScore = 0;
        int bestShipX = -1;
        int bestShipY = -1;

        for (int dir = 0; dir < 8; ++dir) {
            const int nx = static_cast<int>(col.x) + kDx[dir];
            const int ny = static_cast<int>(col.y) + kDy[dir];
            if (nx < 0 || nx >= mapW || ny < 0 || ny >= mapH) {
                continue;
            }
            if (!MovementSystem::isWaterTile(state, nx, ny)) {
                continue;
            }

            // Check if any foreign unit or REF Man-O'-War blocks this water tile
            bool blocked = false;
            for (const auto& u : state.getUnits()) {
                if (u.type == 0xFF || u.isInEuropeOrTransit()) {
                    continue;
                }
                if (u.x != nx || u.y != ny) {
                    continue;
                }
                if (kingRefNation >= 0 && u.owner == static_cast<uint8_t>(kingRefNation) &&
                    u.type == static_cast<uint8_t>(Colonize::UnitType::ManOWar)) {
                    blocked = true;
                    break;
                }
                if (u.owner != nation) {
                    blocked = true;
                    break;
                }
            }
            if (blocked) {
                continue;
            }

            // DOS scoring (0x3D4AA..0x3D505): 1 + adjacent same-continent land tiles without enemy units
            int score = 1;
            for (int d2 = 0; d2 < 8; ++d2) {
                const int lx = nx + kDx[d2];
                const int ly = ny + kDy[d2];
                if (lx < 0 || lx >= mapW || ly < 0 || ly >= mapH) {
                    continue;
                }
                if (MovementSystem::isWaterTile(state, lx, ly)) {
                    continue;
                }
                const uint8_t landContinent = state.getTile(2, lx, ly).full & 0x0F;
                if (colContinent != 0 && landContinent != 0 && landContinent != colContinent) {
                    continue;
                }
                bool hasEnemy = false;
                for (const auto& u : state.getUnits()) {
                    if (u.type == 0xFF || u.isInEuropeOrTransit()) {
                        continue;
                    }
                    if (u.x == lx && u.y == ly && u.owner != nation) {
                        hasEnemy = true;
                        break;
                    }
                }
                if (!hasEnemy) {
                    ++score;
                }
            }

            if (score > bestScore) {
                bestScore = score;
                bestShipX = nx;
                bestShipY = ny;
            }
        }

        if (bestScore > 0 && bestShipX >= 0) {
            Candidate cand;
            cand.colonyIndex = static_cast<int>(ci);
            cand.colonyX = static_cast<int>(col.x);
            cand.colonyY = static_cast<int>(col.y);
            cand.shipX = bestShipX;
            cand.shipY = bestShipY;
            cand.weight = std::max(1, static_cast<int>(col.population));
            cand.colonyName = col.name;
            candidates.push_back(std::move(cand));
        }
    }

    if (candidates.empty()) {
        return std::nullopt;
    }

    // Weighted random selection by colony population (DOS 0x3D37A..0x3D3C3)
    int totalWeight = 0;
    for (const auto& c : candidates) {
        totalWeight += c.weight;
    }

    const uint32_t seed = rngSeed.value_or(
        static_cast<uint32_t>(state.getTurn()) * 2654435761u ^
        static_cast<uint32_t>(state.getYear()) * 40503u ^
        static_cast<uint32_t>(colonies.size()) * 131u ^
        static_cast<uint32_t>(nation)
    );
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> dist(1, totalWeight);
    int roll = dist(rng);

    const Candidate* chosen = &candidates.front();
    for (const auto& c : candidates) {
        roll -= c.weight;
        if (roll <= 0) {
            chosen = &c;
            break;
        }
    }

    MercenaryDeliveryTarget target;
    target.colonyIndex = chosen->colonyIndex;
    target.colonyX = chosen->colonyX;
    target.colonyY = chosen->colonyY;
    target.shipX = chosen->shipX;
    target.shipY = chosen->shipY;
    target.colonyName = chosen->colonyName;

    // Pick an adjacent water tile away from the colony for the ship's departure slide
    int bestDepartDistSq = -1;
    for (int dir = 0; dir < 8; ++dir) {
        const int dx = target.shipX + kDx[dir];
        const int dy = target.shipY + kDy[dir];
        if (dx < 0 || dx >= mapW || dy < 0 || dy >= mapH) {
            continue;
        }
        if (!MovementSystem::isWaterTile(state, dx, dy)) {
            continue;
        }
        bool hasForeign = false;
        for (const auto& u : state.getUnits()) {
            if (u.type == 0xFF || u.isInEuropeOrTransit()) {
                continue;
            }
            if (u.x == dx && u.y == dy && u.owner != nation) {
                hasForeign = true;
                break;
            }
        }
        if (hasForeign) {
            continue;
        }
        const int ddx = dx - target.colonyX;
        const int ddy = dy - target.colonyY;
        const int distSq = ddx * ddx + ddy * ddy;
        if (distSq > bestDepartDistSq) {
            bestDepartDistSq = distSq;
            target.departX = dx;
            target.departY = dy;
        }
    }

    return target;
}

bool CombatSystem::isEligibleForMercenaries(const GameState& state, uint8_t nation) {
    if (nation >= Colonize::NUM_NATIONS) {
        return false;
    }
    const auto nat = static_cast<Colonize::Nation>(nation);
    if (state.getGold(nat) < 5000) {
        return false;
    }
    return findMercenaryDeliveryTarget(state, nation).has_value();
}

MercenaryPackage CombatSystem::getMercenaryOffer(
    const GameState& state,
    uint8_t nation,
    const Colonize::GameData* gameData
) {
    MercenaryPackage pkg;
    pkg.goldCost = 3500;
    pkg.veteranDragoons = 1;
    pkg.veteranSoldiers = 1;
    pkg.artillery = 1;
    pkg.offeringNation = nation < Colonize::NUM_NATIONS ? nation : 0;

    // Authentic MS-DOS offering nation selection (VICEROY.EXE:0x3E48B..0x3E4B0):
    // Pre-revolution: own King or any active foreign European nation with a Peace Treaty.
    // During revolution: secondaryForeignNation or another active non-REF foreign European power.
    if (nation < Colonize::NUM_NATIONS) {
        const int16_t kingRef = state.getHeader().kingRefNation;
        auto isActiveForeign = [&](int n) -> bool {
            return n >= 0 && n < Colonize::NUM_NATIONS &&
                   static_cast<uint8_t>(n) != nation &&
                   n != kingRef &&
                   state.getPlayerControl(n) != Colonize::PlayerControl::Withdrawn;
        };

        if (state.isRevolution()) {
            const int16_t sec = state.getHeader().secondaryForeignNation;
            if (isActiveForeign(sec)) {
                pkg.offeringNation = static_cast<uint8_t>(sec);
            } else {
                int picked = -1;
                for (int offset = 1; offset < Colonize::NUM_NATIONS; ++offset) {
                    const int cand = (static_cast<int>(nation) + offset) % Colonize::NUM_NATIONS;
                    if (isActiveForeign(cand)) {
                        picked = cand;
                        break;
                    }
                }
                pkg.offeringNation = (picked >= 0)
                    ? static_cast<uint8_t>(picked)
                    : static_cast<uint8_t>((nation + 1) % Colonize::NUM_NATIONS);
            }
        } else {
            std::vector<uint8_t> foreignAllies;
            for (uint8_t n = 0; n < Colonize::NUM_NATIONS; ++n) {
                if (!isActiveForeign(static_cast<int>(n))) continue;
                const uint8_t rel =
                    state.getNation(static_cast<int>(n)).euroRelation[nation];
                if ((rel & Colonize::kEuroRelPeaceTreaty) != 0 ||
                    hasPeaceTreaty(state, n, nation)) {
                    foreignAllies.push_back(n);
                }
            }
            if (!foreignAllies.empty()) {
                const size_t idx = static_cast<size_t>(state.getTurn()) % foreignAllies.size();
                pkg.offeringNation = foreignAllies[idx];
            } else {
                pkg.offeringNation = nation;
            }
        }
    }

    // Build data-driven description from GameData unit names when available
    auto unitName = [gameData](Colonize::UnitType type, const char* fallback) -> std::string {
        if (gameData) {
            if (const auto* info = gameData->getUnitByIndex(static_cast<size_t>(type))) {
                if (!info->name.empty()) {
                    return info->name;
                }
            }
        }
        return fallback;
    };

    const bool rev = state.isRevolution();
    const std::string soldierName = unitName(
        rev ? Colonize::UnitType::ContinentalArmy : Colonize::UnitType::Soldier,
        rev ? "Continental Army" : "Soldier");
    const std::string dragoonName = unitName(
        rev ? Colonize::UnitType::ContinentalCavalry : Colonize::UnitType::Dragoon,
        rev ? "Continental Cavalry" : "Dragoon");
    const std::string artilleryName = unitName(Colonize::UnitType::Artillery, "Artillery");

    std::vector<std::string> parts;
    if (pkg.veteranDragoons > 0) {
        parts.push_back(std::to_string(pkg.veteranDragoons) + " " + dragoonName);
    }
    if (pkg.veteranSoldiers > 0) {
        parts.push_back(std::to_string(pkg.veteranSoldiers) + " " + soldierName);
    }
    if (pkg.artillery > 0) {
        parts.push_back(std::to_string(pkg.artillery) + " " + artilleryName);
    }
    pkg.description.clear();
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) pkg.description += ", ";
        pkg.description += parts[i];
    }

    return pkg;
}

bool CombatSystem::executeMercenaryPurchase(
    GameState& state,
    const Colonize::GameData& gameData,
    uint8_t nation,
    const MercenaryPackage& pkg,
    MercenaryDeliveryResult* outResult
) {
    if (nation >= Colonize::NUM_NATIONS) {
        return false;
    }
    const auto nat = static_cast<Colonize::Nation>(nation);
    if (state.getGold(nat) < static_cast<uint32_t>(pkg.goldCost)) {
        return false;
    }
    const int neededUnits = pkg.totalUnitCount();
    if (neededUnits <= 0 || !state.canCreateUnit(neededUnits)) {
        return false;
    }

    // Must have an eligible player-owned coastal colony with an open adjacent sea tile
    auto targetOpt = findMercenaryDeliveryTarget(state, nation);
    if (!targetOpt.has_value()) {
        return false;
    }
    const MercenaryDeliveryTarget& target = *targetOpt;

    state.setGold(nat, state.getGold(nat) - static_cast<uint32_t>(pkg.goldCost));
    if (pkg.offeringNation < Colonize::NUM_NATIONS) {
        state.getHeader().secondaryForeignNation = static_cast<int16_t>(pkg.offeringNation);
    }

    const bool rev = state.isRevolution();
    std::vector<int> spawnedIndices;
    spawnedIndices.reserve(static_cast<size_t>(neededUnits));

    auto spawnMercUnit = [&](Colonize::UnitType type, Colonize::Profession prof) {
        Colonize::UnitData u{};
        u.type = static_cast<uint8_t>(type);
        u.owner = nation; // Always assigned to the purchasing player's nation
        u.profession = static_cast<uint8_t>(prof);
        u.x = static_cast<uint16_t>(target.colonyX);
        u.y = static_cast<uint16_t>(target.colonyY);
        u.order = UnitActionSystem::kOrderNone;
        u.moves = 0;
        const int idx = state.addUnit(u);
        if (idx >= 0) {
            spawnedIndices.push_back(idx);
        }
    };

    for (int i = 0; i < pkg.veteranSoldiers; ++i) {
        spawnMercUnit(
            rev ? Colonize::UnitType::ContinentalArmy : Colonize::UnitType::Soldier,
            Colonize::Profession::VeteranSoldier
        );
    }
    for (int i = 0; i < pkg.veteranDragoons; ++i) {
        spawnMercUnit(
            rev ? Colonize::UnitType::ContinentalCavalry : Colonize::UnitType::Dragoon,
            Colonize::Profession::VeteranSoldier
        );
    }
    for (int i = 0; i < pkg.artillery; ++i) {
        spawnMercUnit(
            Colonize::UnitType::Artillery,
            Colonize::Profession::VeteranSoldier
        );
    }

    if (!spawnedIndices.empty()) {
        FogOfWarSystem::revealTilesAround(state, gameData, spawnedIndices.front());
    }
    FogOfWarSystem::revealTile(state, target.shipX, target.shipY, nation);

    if (outResult) {
        outResult->target = target;
        outResult->spawnedUnitIndices = std::move(spawnedIndices);
    }

    return true;
}

} // namespace Viceroy
