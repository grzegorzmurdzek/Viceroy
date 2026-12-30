#include "colonize/GameData.h"
#include "game/CombatSystem.h"
#include "models/Colony.h"
#include "game/GameState.h"
#include "game/MovementSystem.h"
#include "game/TurnSystem.h"
#include "game/UnitActionSystem.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include "TestFixturePaths.h"

using namespace Viceroy;

static Colonize::GameData loadTestData() {
  Colonize::GameData gameData;
  std::filesystem::path assets = ViceroyTest::getAssetsDir();
  bool ok = gameData.load(assets.string());
  assert(ok && "Failed to load game data");
  return gameData;
}

static void setupNations(GameState &state) {
  for (int i = 0; i < 4; ++i) {
    state.setPlayerControl(i, Colonize::PlayerControl::AI);
    state.setGold(static_cast<Colonize::Nation>(i), 1000);
  }
  state.setPlayerControl(0, Colonize::PlayerControl::Human);
}

// ============================================================================
// Story 6.1: Combat Odds & Modifiers Evaluation
// ============================================================================
void testCombatBaseStrengthAndModifiers() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // 1. Veteran Soldier (profession VeteranSoldier) vs Free Colonist
  Colonize::UnitData vetSoldier{};
  vetSoldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  vetSoldier.profession =
      static_cast<uint8_t>(Colonize::Profession::VeteranSoldier);
  vetSoldier.owner = 0; // English
  vetSoldier.x = 10;
  vetSoldier.y = 10;
  vetSoldier.moves = 0;
  state.getUnits().push_back(vetSoldier);
  const int vetSoldierIdx = 0;

  Colonize::UnitData colonist{};
  colonist.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  colonist.owner = 1; // French
  colonist.x = 11;
  colonist.y = 10;
  state.getUnits().push_back(colonist);
  const int colonistIdx = 1;

  CombatOdds odds = CombatSystem::calculateCombatOdds(
      state, gameData, vetSoldierIdx, colonistIdx);
  // Base attack of soldier from NAMES.TXT is 2, +50% for veteran = 3.0
  assert(odds.baseAttack >= 2.0f);
  assert(odds.effectiveAttack >= 3.0f);
  assert(odds.attackerWinProbability > 0.6f);

  // 2. Dragoon mounted charge bonus vs infantry in open
  Colonize::UnitData vetDragoon{};
  vetDragoon.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  vetDragoon.profession =
      static_cast<uint8_t>(Colonize::Profession::VeteranDragoon);
  vetDragoon.owner = 0;
  vetDragoon.x = 10;
  vetDragoon.y = 10;
  vetDragoon.moves = 0;
  state.getUnits().push_back(vetDragoon);
  const int dragoonIdx = 2;

  CombatOdds dragoonOdds = CombatSystem::calculateCombatOdds(
      state, gameData, dragoonIdx, colonistIdx);
  bool hasAttackBonus = false;
  bool hasMountedCharge = false;
  for (const auto &mod : dragoonOdds.attackModifiers) {
    if (mod.label == "Attack Bonus") {
      hasAttackBonus = true;
      assert(mod.percent == 50);
    }
    if (mod.label == "Mounted Charge") {
      hasMountedCharge = true;
      assert(mod.percent == 50);
    }
  }
  assert(hasAttackBonus);
  assert(hasMountedCharge);

  // 3. Artillery attacking a settlement / fortified defense
  Colonize::UnitData artillery{};
  artillery.type = static_cast<uint8_t>(Colonize::UnitType::Artillery);
  artillery.owner = 0;
  artillery.x = 10;
  artillery.y = 10;
  artillery.moves = 0;
  state.getUnits().push_back(artillery);
  const int artIdx = 3;

  // Put defender in a colony with Stockade
  Colonize::ColonyData col{};
  col.x = 11;
  col.y = 10;
  col.nation = 1;
  col.buildings.stockade = 1; // Stockade
  std::snprintf(col.name, sizeof(col.name), "%s", "Fortified Town");
  state.getColonies().push_back(col);
  const int colonyIdx = 0;

  CombatOdds siegeOdds = CombatSystem::calculateCombatOdds(
      state, gameData, artIdx, colonistIdx, colonyIdx);
  bool hasStockadeBonus = false;
  for (const auto &mod : siegeOdds.defenseModifiers) {
    if (mod.label.find("Colony") != std::string::npos ||
        mod.label.find("Stockade") != std::string::npos) {
      hasStockadeBonus = true;
      assert(mod.percent >= 100);
    }
  }
  assert(hasStockadeBonus);

  // 4. Francis Drake Privateer bonus (+50%)
  Colonize::UnitData privateer{};
  privateer.type = static_cast<uint8_t>(Colonize::UnitType::Privateer);
  privateer.owner = 0; // English
  privateer.x = 5;
  privateer.y = 5;
  state.getUnits().push_back(privateer);
  const int privIdx = 4;

  Colonize::UnitData enemyShip{};
  enemyShip.type = static_cast<uint8_t>(Colonize::UnitType::Merchantman);
  enemyShip.owner = 1;
  enemyShip.x = 6;
  enemyShip.y = 5;
  state.getUnits().push_back(enemyShip);
  const int enemyShipIdx = 5;

  // Give England Francis Drake in Congress
  state.setFoundingFatherOwner(Colonize::FoundingFatherId::FrancisDrake, 0);
  CombatOdds drakeOdds =
      CombatSystem::calculateCombatOdds(state, gameData, privIdx, enemyShipIdx);
  bool hasDrakeBonus = false;
  for (const auto &mod : drakeOdds.attackModifiers) {
    if (mod.label.find("Drake") != std::string::npos) {
      hasDrakeBonus = true;
      assert(mod.percent == 50);
    }
  }
  assert(hasDrakeBonus);

  std::cout << "[PASS] testCombatBaseStrengthAndModifiers\n";
}

// ============================================================================
// Story 6.2: Probabilistic Resolution & Loss Cascade Hierarchy
// ============================================================================
void testUnitLossCascadeHierarchy() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // 1. Dragoon defeated -> loses horses, becomes Soldier
  Colonize::UnitData dragoon{};
  dragoon.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  dragoon.profession = static_cast<uint8_t>(Colonize::Profession::FreeColonist);
  dragoon.owner = 0;
  dragoon.x = 10;
  dragoon.y = 10;
  const int dragoonIdx = state.addUnit(dragoon);

  Colonize::UnitData enemy{};
  enemy.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  enemy.owner = 1;
  enemy.x = 11;
  enemy.y = 10;
  const int enemyIdx = state.addUnit(enemy);

  CombatOdds oddsDragoon =
      CombatSystem::calculateCombatOdds(state, gameData, dragoonIdx, enemyIdx);
  // Force attacker loss
  CombatResult resultDragoon =
      CombatSystem::resolveCombat(state, gameData, oddsDragoon, false);
  assert(resultDragoon.attackerLoss == CombatLossType::Demoted);
  assert(state.getUnit(dragoonIdx)->type ==
         static_cast<uint8_t>(Colonize::UnitType::Soldier));

  // 2. Veteran Dragoon defeated -> loses horses, becomes Veteran Soldier
  Colonize::UnitData vetDragoon{};
  vetDragoon.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  vetDragoon.profession =
      static_cast<uint8_t>(Colonize::Profession::VeteranDragoon);
  vetDragoon.owner = 0;
  vetDragoon.x = 10;
  vetDragoon.y = 10;
  const int vetDragoonIdx = state.addUnit(vetDragoon);

  CombatOdds oddsVetDragoon = CombatSystem::calculateCombatOdds(
      state, gameData, vetDragoonIdx, enemyIdx);
  CombatResult resultVetDragoon =
      CombatSystem::resolveCombat(state, gameData, oddsVetDragoon, false);
  assert(resultVetDragoon.attackerLoss == CombatLossType::Demoted);
  assert(state.getUnit(vetDragoonIdx)->type ==
         static_cast<uint8_t>(Colonize::UnitType::Soldier));
  assert(state.getUnit(vetDragoonIdx)->profession ==
         static_cast<uint8_t>(Colonize::Profession::VeteranSoldier));
  assert(CombatSystem::isVeteran(*state.getUnit(vetDragoonIdx)));

  // 2b. Veteran Soldier defeated -> loses muskets, becomes unarmed Veteran Soldier
  //     (UnitType::Colonist retaining Profession::VeteranSoldier, no +50% combat bonus while unarmed)
  CombatOdds oddsVetSoldier = CombatSystem::calculateCombatOdds(
      state, gameData, vetDragoonIdx, enemyIdx);
  CombatResult resultVetSoldier =
      CombatSystem::resolveCombat(state, gameData, oddsVetSoldier, false);
  assert(resultVetSoldier.attackerLoss == CombatLossType::Demoted);
  assert(state.getUnit(vetDragoonIdx)->type ==
         static_cast<uint8_t>(Colonize::UnitType::Colonist));
  assert(state.getUnit(vetDragoonIdx)->profession ==
         static_cast<uint8_t>(Colonize::Profession::VeteranSoldier));
  assert(!CombatSystem::isVeteran(*state.getUnit(vetDragoonIdx)));
  CombatOdds oddsUnarmedVet = CombatSystem::calculateCombatOdds(
      state, gameData, enemyIdx, vetDragoonIdx);
  for (const auto &mod : oddsUnarmedVet.defenseModifiers) {
    assert(mod.label != "Veteran");
  }
  // 2c. Unarmed Veteran Soldier defeated again -> Captured
  CombatResult resultUnarmedVet =
      CombatSystem::resolveCombat(state, gameData, oddsUnarmedVet, true);
  assert(resultUnarmedVet.defenderLoss == CombatLossType::Captured);

  // 2d. Continental Cavalry -> Continental Army -> Unarmed Veteran Soldier (VICEROY.EXE:0x5b2cd..0x5b38d)
  Colonize::UnitData contCav{};
  contCav.type = static_cast<uint8_t>(Colonize::UnitType::ContinentalCavalry);
  contCav.profession =
      static_cast<uint8_t>(Colonize::Profession::VeteranDragoon);
  contCav.owner = 0;
  contCav.x = 10;
  contCav.y = 10;
  const int contCavIdx = state.addUnit(contCav);
  CombatOdds oddsContCav = CombatSystem::calculateCombatOdds(
      state, gameData, contCavIdx, enemyIdx);
  CombatResult resContCav =
      CombatSystem::resolveCombat(state, gameData, oddsContCav, false);
  assert(resContCav.attackerLoss == CombatLossType::Demoted);
  assert(state.getUnit(contCavIdx)->type ==
         static_cast<uint8_t>(Colonize::UnitType::ContinentalArmy));

  CombatOdds oddsContArmy = CombatSystem::calculateCombatOdds(
      state, gameData, contCavIdx, enemyIdx);
  CombatResult resContArmy =
      CombatSystem::resolveCombat(state, gameData, oddsContArmy, false);
  assert(resContArmy.attackerLoss == CombatLossType::Demoted);
  assert(state.getUnit(contCavIdx)->type ==
         static_cast<uint8_t>(Colonize::UnitType::Colonist));
  assert(state.getUnit(contCavIdx)->profession ==
         static_cast<uint8_t>(Colonize::Profession::VeteranSoldier));
  assert(!CombatSystem::isVeteran(*state.getUnit(contCavIdx)));

  // 2e. Armed Jesuit Missionary defeated -> reverts to Missionary (VICEROY.EXE:0x5b306..0x5b318)
  Colonize::UnitData jesuitSoldier{};
  jesuitSoldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  jesuitSoldier.profession =
      static_cast<uint8_t>(Colonize::Profession::JesuitMissionary);
  jesuitSoldier.owner = 0;
  jesuitSoldier.x = 10;
  jesuitSoldier.y = 10;
  const int jesuitSoldierIdx = state.addUnit(jesuitSoldier);
  CombatOdds oddsJesuit = CombatSystem::calculateCombatOdds(
      state, gameData, jesuitSoldierIdx, enemyIdx);
  CombatResult resJesuit =
      CombatSystem::resolveCombat(state, gameData, oddsJesuit, false);
  assert(resJesuit.attackerLoss == CombatLossType::Demoted);
  assert(state.getUnit(jesuitSoldierIdx)->type ==
         static_cast<uint8_t>(Colonize::UnitType::Missionary));
  assert(state.getUnit(jesuitSoldierIdx)->profession ==
         static_cast<uint8_t>(Colonize::Profession::JesuitMissionary));

  // 3. Soldier defeated -> loses muskets, becomes unarmed colonist
  Colonize::UnitData soldier{};
  soldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  soldier.profession = static_cast<uint8_t>(Colonize::Profession::FreeColonist);
  soldier.owner = 0;
  soldier.x = 10;
  soldier.y = 10;
  const int soldierIdx = state.addUnit(soldier);

  CombatOdds oddsSoldier =
      CombatSystem::calculateCombatOdds(state, gameData, soldierIdx, enemyIdx);
  CombatResult resultSoldier =
      CombatSystem::resolveCombat(state, gameData, oddsSoldier, false);
  assert(resultSoldier.attackerLoss == CombatLossType::Demoted);
  assert(state.getUnit(soldierIdx)->type ==
         static_cast<uint8_t>(Colonize::UnitType::Colonist));

  // 4. Colonist defeated -> Captured
  Colonize::UnitData colonist{};
  colonist.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  colonist.owner = 0;
  colonist.x = 10;
  colonist.y = 10;
  const int colIdx = state.addUnit(colonist);

  CombatOdds oddsColonist =
      CombatSystem::calculateCombatOdds(state, gameData, colIdx, enemyIdx);
  CombatResult resultColonist =
      CombatSystem::resolveCombat(state, gameData, oddsColonist, false);
  assert(resultColonist.attackerLoss == CombatLossType::Captured);

  // 5. Wagon Train defeated -> Captured
  Colonize::UnitData wagon{};
  wagon.type = static_cast<uint8_t>(Colonize::UnitType::WagonTrain);
  wagon.owner = 0;
  wagon.x = 10;
  wagon.y = 10;
  const int wagonIdx = state.addUnit(wagon);

  CombatOdds oddsWagon =
      CombatSystem::calculateCombatOdds(state, gameData, wagonIdx, enemyIdx);
  CombatResult resultWagon =
      CombatSystem::resolveCombat(state, gameData, oddsWagon, false);
  assert(resultWagon.attackerLoss == CombatLossType::CapturedWagon);

  // 6. Artillery defeated -> Damaged, then Destroyed
  Colonize::UnitData artillery{};
  artillery.type = static_cast<uint8_t>(Colonize::UnitType::Artillery);
  artillery.owner = 0;
  artillery.x = 10;
  artillery.y = 10;
  const int artIdx = state.addUnit(artillery);

  CombatOdds oddsArt1 =
      CombatSystem::calculateCombatOdds(state, gameData, artIdx, enemyIdx);
  CombatResult resultArt1 =
      CombatSystem::resolveCombat(state, gameData, oddsArt1, false);
  assert(resultArt1.attackerLoss == CombatLossType::DamagedArtillery);
  assert(state.getUnit(artIdx)->isDamaged());

  CombatOdds oddsArt2 =
      CombatSystem::calculateCombatOdds(state, gameData, artIdx, enemyIdx);
  CombatResult resultArt2 =
      CombatSystem::resolveCombat(state, gameData, oddsArt2, false);
  assert(resultArt2.attackerLoss == CombatLossType::DestroyedArtillery);

  // 7. Naval Ship defeated -> Damaged to port
  Colonize::UnitData galleon{};
  galleon.type = static_cast<uint8_t>(Colonize::UnitType::Galleon);
  galleon.owner = 0;
  galleon.x = 10;
  galleon.y = 10;
  const int shipIdx = state.addUnit(galleon);

  Colonize::UnitData enemyShip{};
  enemyShip.type = static_cast<uint8_t>(Colonize::UnitType::Frigate);
  enemyShip.owner = 1;
  enemyShip.x = 11;
  enemyShip.y = 10;
  const int enemyShipIdx = state.addUnit(enemyShip);

  CombatOdds oddsShip =
      CombatSystem::calculateCombatOdds(state, gameData, shipIdx, enemyShipIdx);
  CombatResult resultShip =
      CombatSystem::resolveCombat(state, gameData, oddsShip, false);
  assert(resultShip.attackerLoss == CombatLossType::DamagedShip);
  assert(state.getUnit(shipIdx)->isDamaged());

  // 8. Privateer defeated -> Sunk
  Colonize::UnitData priv{};
  priv.type = static_cast<uint8_t>(Colonize::UnitType::Privateer);
  priv.owner = 0;
  priv.x = 10;
  priv.y = 10;
  const int privIdx = state.addUnit(priv);

  CombatOdds oddsPriv =
      CombatSystem::calculateCombatOdds(state, gameData, privIdx, enemyShipIdx);
  CombatResult resultPriv =
      CombatSystem::resolveCombat(state, gameData, oddsPriv, false);
  assert(resultPriv.attackerLoss == CombatLossType::SunkPrivateer);

  std::cout << "[PASS] testUnitLossCascadeHierarchy\n";
}

void testGeorgeWashingtonPromotion() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Regular soldier wins battle with George Washington
  Colonize::UnitData soldier{};
  soldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  soldier.profession = static_cast<uint8_t>(Colonize::Profession::FreeColonist);
  soldier.owner = 0;
  soldier.x = 10;
  soldier.y = 10;
  state.getUnits().push_back(soldier);
  const int soldierIdx = 0;

  Colonize::UnitData enemy{};
  enemy.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  enemy.owner = 1;
  enemy.x = 11;
  enemy.y = 10;
  state.getUnits().push_back(enemy);
  const int enemyIdx = 1;

  // Grant George Washington
  state.setFoundingFatherOwner(Colonize::FoundingFatherId::GeorgeWashington, 0);

  CombatOdds odds =
      CombatSystem::calculateCombatOdds(state, gameData, soldierIdx, enemyIdx);
  // Force attacker win
  CombatResult result =
      CombatSystem::resolveCombat(state, gameData, odds, true);
  assert(result.attackerWon);
  assert(result.attackerPromotedToVeteran);
  assert(state.getUnit(soldierIdx)->profession ==
         static_cast<uint8_t>(Colonize::Profession::VeteranSoldier));

  std::cout << "[PASS] testGeorgeWashingtonPromotion\n";
}

// ============================================================================
// Story 6.3: Colony Sieges & Capturing Settlements & Paul Revere
// ============================================================================
void testPaulRevereMinutemanResponse() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Setup colony with an unarmed colonist and 100 muskets in warehouse
  Colonize::ColonyData col{};
  col.x = 15;
  col.y = 15;
  col.nation = 0; // English
  std::snprintf(col.name, sizeof(col.name), "%s", "Boston");
  constexpr size_t musketsIdx =
      static_cast<size_t>(Colonize::CargoType::Muskets);
  col.stock[musketsIdx] = 100; // 100 Muskets in warehouse
  state.getColonies().push_back(col);

  Colonize::UnitData unarmedColonist{};
  unarmedColonist.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  unarmedColonist.profession =
      static_cast<uint8_t>(Colonize::Profession::FreeColonist);
  unarmedColonist.owner = 0;
  unarmedColonist.x = 15;
  unarmedColonist.y = 15;
  state.getUnits().push_back(unarmedColonist);
  const int colonistIdx = 0;

  Colonize::UnitData attacker{};
  attacker.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  attacker.owner = 1; // French
  attacker.x = 16;
  attacker.y = 15;
  state.getUnits().push_back(attacker);
  const int attackerIdx = 1;

  // Without Paul Revere, unarmed colonist defends as colonist
  int defenderIdx =
      CombatSystem::findStrongestDefender(state, gameData, 15, 15, attackerIdx);
  assert(defenderIdx == colonistIdx);
  assert(state.getUnit(defenderIdx)->type ==
         static_cast<uint8_t>(Colonize::UnitType::Colonist));

  // With Paul Revere in Congress
  state.setFoundingFatherOwner(Colonize::FoundingFatherId::PaulRevere, 0);
  defenderIdx =
      CombatSystem::findStrongestDefender(state, gameData, 15, 15, attackerIdx);
  assert(defenderIdx == colonistIdx);
  // Colonist should now be armed as Soldier and warehouse muskets reduced by 50
  assert(state.getUnit(defenderIdx)->type ==
         static_cast<uint8_t>(Colonize::UnitType::Soldier));
  assert(state.getColonies()[0].stock[musketsIdx] == 50);

  std::cout << "[PASS] testPaulRevereMinutemanResponse\n";
}

void testColonyCaptureAndPlunder() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Test 1: Single colony captures 100% of the victim's treasury
  state.setGold(Colonize::Nation::French, 2000);
  state.setGold(Colonize::Nation::English, 500);

  Colonize::ColonyData col{};
  col.x = 20;
  col.y = 20;
  col.nation = 1; // French
  std::snprintf(col.name, sizeof(col.name), "%s", "New Orleans");
  col.population = 3;
  col.stock[0] = 100; // 100 food in warehouse
  col.stock[4] = 75;  // 75 tobacco
  state.getColonies().push_back(col);

  // Station a French Wagon Train in the colony
  Colonize::UnitData wagon{};
  wagon.type = static_cast<uint8_t>(Colonize::UnitType::WagonTrain);
  wagon.owner = 1; // French
  wagon.x = 20;
  wagon.y = 20;
  state.addUnit(wagon);

  // Capture the single colony
  int plunderedGold = 0;
  bool captured =
      CombatSystem::resolveColonyCapture(state, gameData, 0, 0, plunderedGold);
  assert(captured);
  assert(state.getColonies()[0].nation == 0); // Transferred to England
  assert(plunderedGold == 2000);              // 100% of treasury plundered
  assert(state.getGold(Colonize::Nation::English) == 2500);
  assert(state.getGold(Colonize::Nation::French) == 0);
  // Warehouse stock preserved
  assert(state.getColonies()[0].stock[0] == 100);
  assert(state.getColonies()[0].stock[4] == 75);
  // Colony population preserved
  assert(state.getColonies()[0].population == 3);
  // Stationed wagon train captured
  assert(state.getUnits()[0].owner == 0); // Transferred to England

  // Test 2: Proportional plunder with multiple colonies
  // Spanish empire has 1000 gold and two colonies:
  // Colony A: pop 4
  // Colony B: pop 6
  // Total pop = 10. Capturing Colony A plunders 1000 * 4 / 10 = 400 gold!
  state.getColonies().clear();
  state.getUnits().clear();
  state.setGold(Colonize::Nation::Spanish, 1000);
  state.setGold(Colonize::Nation::English, 100);

  Colonize::ColonyData colA{};
  colA.x = 30;
  colA.y = 30;
  colA.nation = 2; // Spanish
  std::snprintf(colA.name, sizeof(colA.name), "%s", "Isabella");
  colA.population = 4;
  colA.stock[1] = 50; // 50 sugar
  state.getColonies().push_back(colA);

  Colonize::ColonyData colB{};
  colB.x = 35;
  colB.y = 35;
  colB.nation = 2; // Spanish
  std::snprintf(colB.name, sizeof(colB.name), "%s", "Santo Domingo");
  colB.population = 6;
  state.getColonies().push_back(colB);

  int plunderedA = 0;
  bool capturedA =
      CombatSystem::resolveColonyCapture(state, gameData, 0, 0, plunderedA);
  assert(capturedA);
  assert(plunderedA == 400); // 1000 * 4 / 10 = 400
  assert(state.getGold(Colonize::Nation::Spanish) == 600);
  assert(state.getGold(Colonize::Nation::English) == 500);
  assert(state.getColonies()[0].stock[1] == 50);

  // Capturing remaining Colony B plunders 600 * 6 / 6 = 600 gold!
  int plunderedB = 0;
  bool capturedB =
      CombatSystem::resolveColonyCapture(state, gameData, 1, 0, plunderedB);
  assert(capturedB);
  assert(plunderedB == 600);
  assert(state.getGold(Colonize::Nation::Spanish) == 0);
  assert(state.getGold(Colonize::Nation::English) == 1100);

  // Test 3: Combat conquest with resolveCombat and @CAPTURED dialog tokens
  state.getColonies().clear();
  state.getUnits().clear();
  state.setGold(Colonize::Nation::Dutch, 800);
  state.setGold(Colonize::Nation::English, 200);

  Colonize::ColonyData dutchCol{};
  dutchCol.x = 10;
  dutchCol.y = 10;
  dutchCol.nation = 3; // Dutch
  std::snprintf(dutchCol.name, sizeof(dutchCol.name), "%s", "New Amsterdam");
  dutchCol.population = 2;
  state.getColonies().push_back(dutchCol);

  // English veteran dragoon at (9, 10)
  Colonize::UnitData attackerUnit{};
  attackerUnit.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  attackerUnit.owner = 0; // English
  attackerUnit.x = 9;
  attackerUnit.y = 10;
  state.addUnit(attackerUnit);

  // Dutch colonist defending at (10, 10)
  Colonize::UnitData defenderUnit{};
  defenderUnit.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  defenderUnit.owner = 3; // Dutch
  defenderUnit.x = 10;
  defenderUnit.y = 10;
  state.addUnit(defenderUnit);

  CombatOdds odds =
      CombatSystem::calculateCombatOdds(state, gameData, 0, 1, 0, -1);
  CombatResult res =
      CombatSystem::resolveCombat(state, gameData, odds, true); // force win
  assert(res.attackerWon);
  assert(res.capturedColony);
  assert(res.dialogName == "CAPTURED");
  assert(res.plunderedGold == 800);
  assert(res.stringTokens.size() >= 3);
  assert(res.stringTokens[0] == "English");
  assert(res.stringTokens[2] == "New Amsterdam");
  assert(res.numberTokens.size() >= 1);
  assert(res.numberTokens[0] == 800);
  // Attacker marched into the colony
  assert(state.getUnit(0)->x == 10 && state.getUnit(0)->y == 10);
  assert(state.getColonies()[0].nation == 0); // Now English

  std::cout << "[PASS] testColonyCaptureAndPlunder\n";
}

void testIndianVillageConquestAndCortes() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Setup an Indian village
  Colonize::TribeData village{};
  village.x = 25;
  village.y = 25;
  village.nation = static_cast<uint8_t>(Colonize::IndianNation::Aztec);
  village.alarm[0] = 0;
  state.getTribes().push_back(village);

  // Attacker without Cortes
  Colonize::UnitData attacker{};
  attacker.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  attacker.profession =
      static_cast<uint8_t>(Colonize::Profession::VeteranDragoon);
  attacker.owner = 0;
  attacker.x = 24;
  attacker.y = 25;
  state.getUnits().push_back(attacker);
  const int attackerIdx = 0;

  CombatOdds odds = CombatSystem::calculateCombatOdds(state, gameData,
                                                      attackerIdx, -1, -1, 0);
  CombatResult result =
      CombatSystem::resolveCombat(state, gameData, odds, true);
  assert(result.attackerWon);
  assert(result.destroyedVillage);
  assert(result.treasureSpawnGold >= 1000); // Aztec gives substantial plunder

  // With Hernan Cortes in Congress
  state.setFoundingFatherOwner(Colonize::FoundingFatherId::HernanCortes, 0);
  Colonize::TribeData incaVillage{};
  incaVillage.x = 30;
  incaVillage.y = 30;
  incaVillage.nation = static_cast<uint8_t>(Colonize::IndianNation::Inca);
  incaVillage.alarm[0] = 0;
  state.getTribes().push_back(incaVillage);

  const int incaIdx = static_cast<int>(state.getTribes().size()) - 1;
  CombatOdds oddsCortes = CombatSystem::calculateCombatOdds(
      state, gameData, attackerIdx, -1, -1, incaIdx);
  CombatResult resultCortes =
      CombatSystem::resolveCombat(state, gameData, oddsCortes, true);
  assert(resultCortes.attackerWon);
  assert(resultCortes.destroyedVillage);
  // Cortes should give 50% bonus gold
  assert(resultCortes.treasureSpawnGold > result.treasureSpawnGold);

  std::cout << "[PASS] testIndianVillageConquestAndCortes\n";
}

// ============================================================================
// Story 6.4: Naval Warfare, Bombardment & Privateer Commerce Raiding
// ============================================================================
void testCoastalFortBombardment() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Colony at (10, 10) with Fort (stockade = 2)
  Colonize::ColonyData col{};
  col.x = 10;
  col.y = 10;
  col.nation = 0; // English
  std::snprintf(col.name, sizeof(col.name), "%s", "Portsmouth");
  col.buildings.stockade = 2; // Fort
  state.getColonies().push_back(col);

  // Enemy ship adjacent at (11, 10)
  Colonize::UnitData frenchShip{};
  frenchShip.type = static_cast<uint8_t>(Colonize::UnitType::Merchantman);
  frenchShip.owner = 1; // French
  frenchShip.x = 11;
  frenchShip.y = 10;
  frenchShip.moves = 0;
  state.getUnits().push_back(frenchShip);
  const int shipIdx = 0;

  // Set war between English and French
  CombatSystem::setWar(state, 0, 1, true);

  CombatResult result;
  bool bombarded = CombatSystem::checkCoastalFortBombardment(
      state, gameData, shipIdx, 11, 10, &result);
  assert(bombarded);
  assert(result.odds.baseAttack == 8.0f); // Fort intrinsic battery strength
  const int maxSub = MovementSystem::getMaxSubPoints(gameData, frenchShip.type);
  assert(state.getUnit(shipIdx)->moves ==
         maxSub); // Moves consumed by coastal fort patrol zone

  if (result.attackerWon) {
    assert(result.dialogName == "SHIPDAMAGE");
    assert(result.soundName == "ShipDamaged");
    assert(result.stringTokens.size() == 3);
    assert(result.stringTokens[0] == "French");
    assert(result.stringTokens[1] == "Merchantman");
  } else {
    assert(result.dialogName == "FORTFIRE");
    assert(result.soundName == "NavalCannonBlast");
    assert(result.stringTokens.size() == 4);
    assert(result.stringTokens[0] == "Fort");
    assert(result.stringTokens[1] == "Portsmouth");
    assert(result.stringTokens[2] == "French");
    assert(result.stringTokens[3] == "Merchantman");
  }

  // Fortress upgrade (stockade = 7 cumulative bitmask) with garrisoned Artillery bonus (+6 per
  // artillery)
  state.getColonies()[0].buildings.stockade = 7;
  Colonize::UnitData art{};
  art.type = static_cast<uint8_t>(Colonize::UnitType::Artillery);
  art.owner = 0; // English
  art.x = 10;
  art.y = 10;
  state.getUnits().push_back(art);

  auto *ship = state.getUnit(shipIdx);
  ship->x = 11;
  ship->y = 10;
  ship->setDamaged(false);
  ship->moves = 0;

  bombarded = CombatSystem::checkCoastalFortBombardment(
      state, gameData, shipIdx, 11, 10, &result);
  assert(bombarded);
  // Fortress base (12.0) + garrisoned artillery (6.0) = 18.0
  assert(result.odds.baseAttack == 18.0f);
  assert(state.getUnit(shipIdx)->moves == maxSub);

  // Non-adjacent ship at (15, 15) should not be bombarded
  ship = state.getUnit(shipIdx);
  ship->x = 15;
  ship->y = 15;
  bombarded = CombatSystem::checkCoastalFortBombardment(
      state, gameData, shipIdx, 15, 15, &result);
  assert(!bombarded);

  std::cout << "[PASS] testCoastalFortBombardment\n";
}

void testPrivateerCommerceRaiding() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Privateer can attack without war declaration
  Colonize::UnitData priv{};
  priv.type = static_cast<uint8_t>(Colonize::UnitType::Privateer);
  priv.owner = 0; // English (human player 0)
  priv.x = 10;
  priv.y = 10;
  state.getUnits().push_back(priv);
  const int privIdx = 0;

  // Available holds check
  assert(CombatSystem::getAvailableCargoHolds(state, gameData, privIdx) == 2);

  Colonize::UnitData merchant{};
  merchant.type = static_cast<uint8_t>(Colonize::UnitType::Merchantman);
  merchant.owner = 1; // French
  merchant.x = 11;
  merchant.y = 10;
  // Load 100 Rum in hold 0, 100 Silver in hold 1, 50 Cigars in hold 2
  merchant.setCargoItem(0, 9); // Rum
  merchant.cargoHold[0] = 100;
  merchant.setCargoItem(1, 7); // Silver
  merchant.cargoHold[1] = 100;
  merchant.setCargoItem(2, 10); // Cigars
  merchant.cargoHold[2] = 50;
  merchant.holdsOccupied = 3;
  state.getUnits().push_back(merchant);
  const int merchantIdx = 1;

  // Verify seizable cargo enumeration
  auto seizable =
      CombatSystem::getSeizableCargoes(state, gameData, merchantIdx);
  assert(seizable.size() == 3);
  assert(seizable[0].holdIndex == 0 && seizable[0].cargoType == 9 &&
         seizable[0].amount == 100);
  assert(seizable[1].holdIndex == 1 && seizable[1].cargoType == 7 &&
         seizable[1].amount == 100);
  assert(seizable[2].holdIndex == 2 && seizable[2].cargoType == 10 &&
         seizable[2].amount == 50);

  // Privateer has 1 hold pre-filled with 100 Food -> only 1 hold remaining!
  state.getUnit(privIdx)->setCargoItem(0, 0); // Food
  state.getUnit(privIdx)->cargoHold[0] = 100;
  state.getUnit(privIdx)->holdsOccupied = 1;
  assert(CombatSystem::getAvailableCargoHolds(state, gameData, privIdx) == 1);

  // Resolve combat with forced victory: 1 hold vs 3 cargoes -> requires player
  // cargo choice (@PICKACARGO)!
  CombatOdds odds =
      CombatSystem::calculateCombatOdds(state, gameData, privIdx, merchantIdx);
  CombatResult result =
      CombatSystem::resolveCombat(state, gameData, odds, true);
  assert(result.attackerWon);
  assert(result.requiresCargoChoice);
  assert(result.victorShipIndex == privIdx);
  assert(result.defeatedShipIndex == merchantIdx);
  assert(result.victorEmptyHolds == 1);
  assert(result.seizableCargoes.size() == 3);

  // Simulate player picking Silver (hold 1) -> compacts merchant's Cigars into hold 1
  int plunderedType = -1;
  int plunderedAmount = 0;
  bool transferred = CombatSystem::transferSeizedCargo(
      state, privIdx, merchantIdx, 1, plunderedType, plunderedAmount);
  assert(transferred);
  assert(plunderedType == 7);
  assert(plunderedAmount == 100);
  assert(state.getUnit(privIdx)->cargoHold[1] == 100);
  assert(state.getUnit(privIdx)->getCargoItem(1) == 7);
  assert(state.getUnit(privIdx)->holdsOccupied == 2);
  assert(state.getUnit(merchantIdx)->holdsOccupied == 2);
  assert(state.getUnit(merchantIdx)->cargoHold[0] == 100); // Rum still present
  assert(state.getUnit(merchantIdx)->cargoHold[1] == 50);  // Cigars compacted to slot 1
  assert(state.getUnit(merchantIdx)->getCargoItem(1) == 10);

  // Now privateer is completely full (2/2 holds occupied)
  assert(CombatSystem::getAvailableCargoHolds(state, gameData, privIdx) == 0);

  // Case: Empty privateer attacking ship with single cargo -> auto-transferred
  // without modal prompt
  state.getUnit(privIdx)->cargoHold[0] = 0;
  state.getUnit(privIdx)->cargoHold[1] = 0;
  state.getUnit(privIdx)->holdsOccupied = 0;
  state.getUnit(merchantIdx)->cargoHold[0] = 100;
  state.getUnit(merchantIdx)->cargoHold[1] = 0;
  state.getUnit(merchantIdx)->cargoHold[2] = 0; // Only Rum left
  state.getUnit(merchantIdx)->holdsOccupied = 1;

  result = CombatSystem::resolveCombat(state, gameData, odds, true);
  assert(result.attackerWon);
  assert(!result.requiresCargoChoice);
  assert(result.dialogName == "CARGOCAPTURE");
  assert(result.stringTokens.size() == 4);
  assert(result.stringTokens[0] == "French");
  assert(result.stringTokens[2]
             .empty()); // Privateer nationality is never disclosed!
  assert(result.stringTokens[3] == "Privateer");
  assert(result.numberTokens.size() == 1);
  assert(result.numberTokens[0] == 100);
  assert(state.getUnit(privIdx)->cargoHold[0] == 100);
  assert(state.getUnit(privIdx)->getCargoItem(0) == 9);

  // Case: Player attacked by enemy Privateer -> enemy nation is NOT mentioned
  Colonize::UnitData enemyPriv{};
  enemyPriv.type = static_cast<uint8_t>(Colonize::UnitType::Privateer);
  enemyPriv.owner = 1; // French Privateer
  enemyPriv.x = 20;
  enemyPriv.y = 20;
  state.getUnits().push_back(enemyPriv);
  const int enemyPrivIdx = static_cast<int>(state.getUnits().size() - 1);

  Colonize::UnitData playerShip{};
  playerShip.type = static_cast<uint8_t>(Colonize::UnitType::Merchantman);
  playerShip.owner = 0; // English player
  playerShip.x = 21;
  playerShip.y = 20;
  playerShip.setCargoItem(0, 7); // Silver
  playerShip.cargoHold[0] = 100;
  playerShip.holdsOccupied = 1;
  state.getUnits().push_back(playerShip);
  const int playerShipIdx = static_cast<int>(state.getUnits().size() - 1);

  CombatOdds enemyAtkOdds = CombatSystem::calculateCombatOdds(
      state, gameData, enemyPrivIdx, playerShipIdx);
  CombatResult enemyAtkRes =
      CombatSystem::resolveCombat(state, gameData, enemyAtkOdds, true);
  assert(enemyAtkRes.attackerWon);
  assert(enemyAtkRes.dialogName == "CARGOCAPTURE");
  assert(enemyAtkRes.stringTokens[0] == "English");
  assert(enemyAtkRes.stringTokens[1] == "Silver");
  assert(enemyAtkRes.stringTokens[2]
             .empty()); // Enemy Privateer country is NOT revealed!
  assert(enemyAtkRes.stringTokens[3] == "Privateer");

  // Case: Privateer sunk -> Privateer country is NOT mentioned
  CombatOdds sinkOdds = CombatSystem::calculateCombatOdds(
      state, gameData, playerShipIdx, enemyPrivIdx);
  CombatResult sinkRes =
      CombatSystem::resolveCombat(state, gameData, sinkOdds, true);
  assert(sinkRes.attackerWon);
  assert(sinkRes.dialogName == "SHIPSUNK");
  assert(sinkRes.stringTokens[0]
             .empty()); // Sunk Privateer country is NOT revealed!
  assert(sinkRes.stringTokens[1] == "Privateer");

  std::cout << "[PASS] testPrivateerCommerceRaiding\n";
}

// ============================================================================
// Story 6.5: Mercenary Combined Arms Packages (MS-DOS Coastal Colony Delivery)
// ============================================================================
void testMercenaryOffers() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Helper to configure ocean on the right side of x=20 and land on x<=20
  auto setupCoast = [&](int landX, int landY) {
    for (int y = landY - 2; y <= landY + 2; ++y) {
      for (int x = landX - 2; x <= landX + 3; ++x) {
        Colonize::MapTile tile{};
        tile.full = (x > landX) ? 25 : 2; // Ocean vs Plains
        state.setTile(0, x, y, tile);
      }
    }
  };
  setupCoast(20, 20);
  setupCoast(20, 30);

  // Player with 6000 gold but NO coastal colony -> NOT eligible, gold untouched
  state.setGold(Colonize::Nation::English, 6000);
  assert(!CombatSystem::isEligibleForMercenaries(state, 0));

  // Add a large FOREIGN (French) coastal colony at (20, 30) -> still NOT eligible for English!
  Colonize::ColonyData frenchCol{};
  std::strncpy(frenchCol.name, "Quebec", sizeof(frenchCol.name) - 1);
  frenchCol.x = 20;
  frenchCol.y = 30;
  frenchCol.nation = 1; // French
  frenchCol.population = 12;
  frenchCol.statusFlags = Colony::kColonyFlagCoastalPort;
  state.addColony(frenchCol);

  assert(!CombatSystem::isEligibleForMercenaries(state, 0));
  MercenaryPackage noColonyPkg = CombatSystem::getMercenaryOffer(state, 0, &gameData);
  assert(!CombatSystem::executeMercenaryPurchase(state, gameData, 0, noColonyPkg));
  assert(state.getGold(Colonize::Nation::English) == 6000); // Treasury NOT debited!

  // Add a player-owned (English) coastal colony at (20, 20)
  Colonize::ColonyData engCol{};
  std::strncpy(engCol.name, "Jamestown", sizeof(engCol.name) - 1);
  engCol.x = 20;
  engCol.y = 20;
  engCol.nation = 0; // English
  engCol.population = 4;
  engCol.statusFlags = Colony::kColonyFlagCoastalPort;
  state.addColony(engCol);

  // Player with 1000 gold -> Not eligible (< 5000)
  state.setGold(Colonize::Nation::English, 1000);
  assert(!CombatSystem::isEligibleForMercenaries(state, 0));

  // Player with 6000 gold + Peace Treaty with France -> France offers mercenaries
  state.setGold(Colonize::Nation::English, 6000);
  CombatSystem::setPeaceTreaty(state, 1, 0, true);
  assert(CombatSystem::isEligibleForMercenaries(state, 0));

  // Generate package
  MercenaryPackage pkg = CombatSystem::getMercenaryOffer(state, 0, &gameData);
  assert(pkg.goldCost > 0 && pkg.goldCost <= 6000);
  assert(pkg.offeringNation == 1); // French King offers
  assert(pkg.veteranSoldiers > 0 || pkg.veteranDragoons > 0 ||
         pkg.artillery > 0);

  // Accept package -> must deliver to English colony Jamestown (20, 20), NOT French Quebec (20, 30)
  const int preUnitsCount = static_cast<int>(state.getUnits().size());
  MercenaryDeliveryResult delivery;
  bool accepted = CombatSystem::executeMercenaryPurchase(
      state, gameData, 0, pkg, &delivery);
  assert(accepted);
  assert(state.getGold(Colonize::Nation::English) ==
         6000 - static_cast<uint32_t>(pkg.goldCost));
  assert(delivery.target.colonyName == "Jamestown");
  assert(delivery.target.colonyX == 20 && delivery.target.colonyY == 20);
  assert(MovementSystem::isWaterTile(state, delivery.target.shipX, delivery.target.shipY));
  assert(delivery.target.departX >= 0 && delivery.target.departY >= 0);
  assert(MovementSystem::isWaterTile(state, delivery.target.departX, delivery.target.departY));
  assert(static_cast<int>(delivery.spawnedUnitIndices.size()) == pkg.totalUnitCount());
  assert(static_cast<int>(state.getUnits().size()) == preUnitsCount + pkg.totalUnitCount());

  // Every delivered mercenary must belong to the player (English=0) and stand on Jamestown (20, 20)
  for (int uIdx : delivery.spawnedUnitIndices) {
    const auto* u = state.getUnit(uIdx);
    assert(u != nullptr);
    assert(u->owner == 0); // Player's nation, NOT offering French nation (1)!
    assert(!u->isInEuropeOrTransit());
    assert(u->x == 20 && u->y == 20);
    assert(u->order == UnitActionSystem::kOrderNone);
    assert(u->moves == 0);
    assert(u->profession == static_cast<uint8_t>(Colonize::Profession::VeteranSoldier));
  }

  // Withdrawn / kingRefNation slots must never be picked as the offering nation
  // (neither pre-revolution nor during Revolution).
  state.setPlayerControl(1, Colonize::PlayerControl::Withdrawn);
  state.getHeader().kingRefNation = 1;
  state.getNation(1).euroRelation[0] |= Colonize::kEuroRelPeaceTreaty;
  MercenaryPackage preRevSkipWithdrawn = CombatSystem::getMercenaryOffer(state, 0, &gameData);
  assert(preRevSkipWithdrawn.offeringNation != 1);

  state.setRevolution(true);
  state.getHeader().secondaryForeignNation = 1; // Points at withdrawn REF slot
  MercenaryPackage revSkipWithdrawn = CombatSystem::getMercenaryOffer(state, 0, &gameData);
  assert(revSkipWithdrawn.offeringNation != 0);
  assert(revSkipWithdrawn.offeringNation != 1);

  std::cout << "[PASS] testMercenaryOffers\n";
}

// ============================================================================
// Story 6.1 Polish: Combat Analysis Layout & Multiple Bonuses Geometry
// ============================================================================
void testCombatAnalysisLayoutAndMultipleBonuses() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Attacker: Soldiers at (10, 10)
  Colonize::UnitData soldier{};
  soldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  soldier.owner = 0; // English
  soldier.x = 10;
  soldier.y = 10;
  soldier.moves = 0;
  state.getUnits().push_back(soldier);
  const int atkIdx = 0;

  // Defender: Braves on Mountain tile (11, 10)
  Colonize::UnitData brave{};
  brave.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  brave.owner = 4; // Native
  brave.x = 11;
  brave.y = 10;
  brave.moves = 0;
  state.getUnits().push_back(brave);
  const int defIdx = 1;

  // Set tile (11, 10) to Mountains (0x80)
  Colonize::MapTile t0{};
  t0.full = 0x80; // Mountain
  state.setTile(0, 11, 10, t0);

  // 1. Single Modifier on each side (Ground Truth Screenshot match)
  CombatOdds odds1 =
      CombatSystem::calculateCombatOdds(state, gameData, atkIdx, defIdx);
  assert(odds1.baseAttack == 2.0f);
  assert(odds1.baseDefense == 1.0f);
  assert(odds1.attackModifiers.size() == 1);
  assert(odds1.attackModifiers[0].label == "Attack Bonus");
  assert(odds1.attackModifiers[0].percent == 50);

  // Check dialog dimensions for 1 modifier
  const int maxMods1 =
      std::max(1, static_cast<int>(std::max(odds1.attackModifiers.size(),
                                            odds1.defenseModifiers.size())));
  assert(maxMods1 == 1);
  const int width1 = 214;
  const int height1 = 22 + 18 + (maxMods1 * 16) + 10;
  assert(height1 == 66); // Exactly 66 pixels in 320x200 space!
  const int x1 = (320 - width1) / 2;
  const int y1 = (200 - height1) / 2;
  assert(x1 == 53); // Exactly x=53 from ground truth!
  assert(y1 == 67); // Exactly y=67 from ground truth!

  // 2. Multiple Modifiers on Defender: Colony + Stockade + Fortified
  Colonize::ColonyData col{};
  std::strncpy(col.name, "Fort Orange", sizeof(col.name));
  col.nation = 1; // French
  col.x = 11;
  col.y = 10;
  col.population = 4;
  col.buildings.stockade = 1; // Stockade (+100%)
  state.getColonies().push_back(col);
  const int colIdx = 0;

  // Fortify defending brave
  state.getUnits()[defIdx].order = UnitActionSystem::kOrderFortified;

  CombatOdds oddsMulti = CombatSystem::calculateCombatOdds(
      state, gameData, atkIdx, defIdx, colIdx);
  assert(oddsMulti.defenseModifiers.size() >=
         2); // Fortified and Colony/Stockade
  const int maxModsMulti = std::max(
      1, static_cast<int>(std::max(oddsMulti.attackModifiers.size(),
                                   oddsMulti.defenseModifiers.size())));
  assert(maxModsMulti >= 2);

  const int heightMulti = 22 + 18 + (maxModsMulti * 16) + 10;
  assert(heightMulti >= 82);
  const int yMulti = (200 - heightMulti) / 2;
  assert(yMulti <= 59);

  std::cout << "[PASS] testCombatAnalysisLayoutAndMultipleBonuses\n";
}

void testNativeColonyRaidsAndBurning() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Test 1: Native Brave defeats last defender of size 1 colony -> Burned to
  // the ground!
  Colonize::ColonyData smallCol{};
  smallCol.x = 15;
  smallCol.y = 15;
  smallCol.nation = 0; // English
  std::snprintf(smallCol.name, sizeof(smallCol.name), "%s", "Plymouth");
  smallCol.population = 1;
  state.getColonies().push_back(smallCol);

  // Set layer 2 ownership around Plymouth
  for (int dy = -1; dy <= 1; ++dy) {
    for (int dx = -1; dx <= 1; ++dx) {
      Colonize::MapTile t2{};
      t2.full = 0x00; // English (owner 0)
      state.setTile(2, 15 + dx, 15 + dy, t2);
    }
  }

  // Native Brave attacker (Iroquois = nation 4)
  Colonize::UnitData brave{};
  brave.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  brave.owner = 4; // Native (Iroquois)
  brave.x = 14;
  brave.y = 15;
  state.addUnit(brave);

  // Unarmed colonist defender
  Colonize::UnitData colonist{};
  colonist.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  colonist.owner = 0; // English
  colonist.x = 15;
  colonist.y = 15;
  state.addUnit(colonist);

  CombatOdds odds1 =
      CombatSystem::calculateCombatOdds(state, gameData, 0, 1, 0, -1);
  CombatResult res1 = CombatSystem::resolveCombat(state, gameData, odds1,
                                                  true); // force brave win
  assert(res1.attackerWon);
  assert(res1.burnedColony);
  assert(res1.dialogName == "INDIANBURNCOLONY");
  assert(res1.soundName == "ColonyBurning");
  assert(state.getColonies().empty()); // Colony erased from state!

  // Test 2: Native Brave defeats defender of size 3 colony -> Raided!
  state.getColonies().clear();
  state.getUnits().clear();

  Colonize::ColonyData bigCol{};
  bigCol.x = 25;
  bigCol.y = 25;
  bigCol.nation = 0; // English
  std::snprintf(bigCol.name, sizeof(bigCol.name), "%s", "Jamestown");
  bigCol.population = 3;
  state.getColonies().push_back(bigCol);

  Colonize::UnitData brave2{};
  brave2.type = static_cast<uint8_t>(Colonize::UnitType::ArmedBrave);
  brave2.owner = 4;
  brave2.x = 24;
  brave2.y = 25;
  state.addUnit(brave2);

  Colonize::UnitData colonist2{};
  colonist2.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  colonist2.owner = 0;
  colonist2.x = 25;
  colonist2.y = 25;
  state.addUnit(colonist2);

  CombatOdds odds2 =
      CombatSystem::calculateCombatOdds(state, gameData, 0, 1, 0, -1);
  CombatResult res2 = CombatSystem::resolveCombat(state, gameData, odds2, true);
  assert(res2.attackerWon);
  assert(res2.raidedColony);
  assert(res2.dialogName == "INDIANSURPRISE");
  assert(res2.soundName == "ColonyBurning");
  assert(!state.getColonies().empty());
  assert(state.getColonies()[0].population ==
         2); // Population reduced from 3 to 2
  assert(state.getColonies()[0].nation ==
         0); // Remains English! Not converted to Indian nation

  std::cout << "[PASS] testNativeColonyRaidsAndBurning\n";
}

void testNativeWeaponAndHorseCapture() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // 1. Indian Brave defeats Soldier -> Captures Muskets -> Becomes Armed Brave (@INDIANWIN1)
  Colonize::UnitData brave{};
  brave.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  brave.owner = 7; // Native (Iroquois: 7 - 4 = 3)
  brave.x = 10;
  brave.y = 10;
  state.addUnit(brave);

  Colonize::UnitData soldier{};
  soldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  soldier.owner = 0; // English
  soldier.x = 11;
  soldier.y = 10;
  state.addUnit(soldier);

  CombatOdds odds1 = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult res1 = CombatSystem::resolveCombat(state, gameData, odds1, true); // force brave win
  assert(res1.attackerWon);
  assert(res1.dialogName == "INDIANWIN1");
  assert(state.getUnit(0)->type == static_cast<uint8_t>(Colonize::UnitType::ArmedBrave));
  assert(res1.stringTokens.size() >= 5);
  assert(res1.stringTokens[0] == "Iroquois");
  assert(res1.stringTokens[1] == "English");
  assert(res1.stringTokens[2] == "Soldiers");

  // 2. Indian Brave defeats Dragoon -> Captures Horses -> Becomes Mounted Brave (@INDIANWIN2)
  state.getUnits().clear();
  Colonize::UnitData brave2{};
  brave2.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  brave2.owner = 7;
  brave2.x = 10;
  brave2.y = 10;
  state.addUnit(brave2);

  Colonize::UnitData dragoon{};
  dragoon.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  dragoon.owner = 0;
  dragoon.x = 11;
  dragoon.y = 10;
  state.addUnit(dragoon);

  CombatOdds odds2 = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult res2 = CombatSystem::resolveCombat(state, gameData, odds2, true); // force brave win
  assert(res2.attackerWon);
  assert(res2.dialogName == "INDIANWIN2");
  assert(state.getUnit(0)->type == static_cast<uint8_t>(Colonize::UnitType::MountedBrave));

  // 3. Indian Armed Brave defeats Dragoon -> Captures Horses -> Becomes Mounted Warrior (@INDIANWIN2)
  state.getUnits().clear();
  Colonize::UnitData armedBrave{};
  armedBrave.type = static_cast<uint8_t>(Colonize::UnitType::ArmedBrave);
  armedBrave.owner = 7;
  armedBrave.x = 10;
  armedBrave.y = 10;
  state.addUnit(armedBrave);

  Colonize::UnitData dragoon2{};
  dragoon2.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  dragoon2.owner = 0;
  dragoon2.x = 11;
  dragoon2.y = 10;
  state.addUnit(dragoon2);

  CombatOdds odds3 = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult res3 = CombatSystem::resolveCombat(state, gameData, odds3, true);
  assert(res3.attackerWon);
  assert(res3.dialogName == "INDIANWIN2");
  assert(state.getUnit(0)->type == static_cast<uint8_t>(Colonize::UnitType::MountedWarrior));

  // 4. Colony raid plunders warehouse muskets & horses
  state.getColonies().clear();
  state.getUnits().clear();
  Colonize::ColonyData col{};
  col.x = 20;
  col.y = 20;
  col.nation = 0;
  col.population = 3;
  std::snprintf(col.name, sizeof(col.name), "%s", "New Haven");
  col.stock[static_cast<size_t>(Colonize::CargoType::Muskets)] = 50;
  col.stock[static_cast<size_t>(Colonize::CargoType::Horses)] = 50;
  state.getColonies().push_back(col);

  Colonize::UnitData raidingBrave{};
  raidingBrave.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  raidingBrave.owner = 7;
  raidingBrave.x = 19;
  raidingBrave.y = 20;
  state.addUnit(raidingBrave);

  Colonize::UnitData colonist{};
  colonist.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  colonist.owner = 0;
  colonist.x = 20;
  colonist.y = 20;
  state.addUnit(colonist);

  CombatOdds oddsRaid = CombatSystem::calculateCombatOdds(state, gameData, 0, 1, 0, -1);
  CombatResult resRaid = CombatSystem::resolveCombat(state, gameData, oddsRaid, true);
  assert(resRaid.attackerWon);
  assert(resRaid.raidedColony);
  assert(state.getColonies()[0].stock[static_cast<size_t>(Colonize::CargoType::Muskets)] == 25);
  assert(state.getColonies()[0].stock[static_cast<size_t>(Colonize::CargoType::Horses)] == 25);
  // Brave equipped both and became Mounted Warrior!
  assert(state.getUnit(0)->type == static_cast<uint8_t>(Colonize::UnitType::MountedWarrior));

  std::cout << "[PASS] testNativeWeaponAndHorseCapture\n";
}

void testCombatSoundEffects() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // 1. Dragoon attack -> DragoonAttackGunfire
  Colonize::UnitData dragoon{};
  dragoon.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  dragoon.owner = 0;
  dragoon.x = 10;
  dragoon.y = 10;
  state.addUnit(dragoon);

  Colonize::UnitData enemy{};
  enemy.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  enemy.owner = 1;
  enemy.x = 11;
  enemy.y = 10;
  state.addUnit(enemy);

  CombatOdds odds1 = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult res1 = CombatSystem::resolveCombat(state, gameData, odds1, true);
  assert(res1.soundName == "DragoonAttackGunfire");

  // 2. Infantry Soldier attack -> MusketVolley
  state.getUnits().clear();
  Colonize::UnitData soldier{};
  soldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  soldier.owner = 0;
  soldier.x = 10;
  soldier.y = 10;
  state.addUnit(soldier);

  Colonize::UnitData enemy2{};
  enemy2.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  enemy2.owner = 1;
  enemy2.x = 11;
  enemy2.y = 10;
  state.addUnit(enemy2);

  CombatOdds odds2 = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult res2 = CombatSystem::resolveCombat(state, gameData, odds2, true);
  assert(res2.soundName == "MusketVolley");

  // 3. Artillery attack -> SmallCannonClose
  state.getUnits().clear();
  Colonize::UnitData art{};
  art.type = static_cast<uint8_t>(Colonize::UnitType::Artillery);
  art.owner = 0;
  art.x = 10;
  art.y = 10;
  state.addUnit(art);

  Colonize::UnitData enemy3{};
  enemy3.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  enemy3.owner = 1;
  enemy3.x = 11;
  enemy3.y = 10;
  state.addUnit(enemy3);

  CombatOdds odds3 = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult res3 = CombatSystem::resolveCombat(state, gameData, odds3, true);
  assert(res3.soundName == "SmallCannonClose");

  std::cout << "[PASS] testCombatSoundEffects\n";
}

void testTurnSystemMercenaryOffer() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Provide an eligible English coastal colony at (20, 20) adjacent to ocean at (21, 20)
  Colonize::MapTile landTile{};
  landTile.full = 2; // Plains
  state.setTile(0, 20, 20, landTile);
  Colonize::MapTile oceanTile{};
  oceanTile.full = 25; // Ocean
  state.setTile(0, 21, 20, oceanTile);
  Colonize::ColonyData engCol{};
  std::strncpy(engCol.name, "Jamestown", sizeof(engCol.name) - 1);
  engCol.x = 20;
  engCol.y = 20;
  engCol.nation = 0;
  engCol.population = 3;
  engCol.statusFlags = Colony::kColonyFlagCoastalPort;
  state.addColony(engCol);

  state.setGold(Colonize::Nation::English, 6000);
  CombatSystem::setPeaceTreaty(state, 1, 0, true);
  state.getHeader().turn = 9; // will advance to turn 10 (10 % 20 == 10)
  TurnExecutionResult res = TurnSystem::advanceTurn(state, gameData);

  bool foundMercAlert = false;
  for (const auto &a : res.alerts) {
    if (a.kind == TurnAlertKind::MercenaryOffer) {
      foundMercAlert = true;
      assert(a.dialogName == "MERCENARIES");
      assert(a.placeholderNumber0 == 3500);
      assert(a.placeholderString0 == "France");
      assert(!a.placeholderString1.empty());
      assert(a.placeholderString2 == "French");
      assert(a.mercenaryPackage.offeringNation == 1);
      break;
    }
  }
  assert(foundMercAlert);
  std::cout << "[PASS] testTurnSystemMercenaryOffer\n";
}

void testCombatTokensAndDrydockRouting() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // 1. Artillery in fortified colony vs Native raid receives +75% bonus (Manual p. 132)
  Colonize::ColonyData col{};
  col.x = 10;
  col.y = 10;
  col.nation = 0; // English
  col.population = 3;
  col.buildings.stockade = 1; // Stockade
  std::snprintf(col.name, sizeof(col.name), "%s", "Jamestown");
  state.getColonies().push_back(col);

  Colonize::UnitData brave{};
  brave.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  brave.owner = 7; // Iroquois
  brave.x = 9;
  brave.y = 10;
  state.addUnit(brave);

  Colonize::UnitData art{};
  art.type = static_cast<uint8_t>(Colonize::UnitType::Artillery);
  art.owner = 0;
  art.x = 10;
  art.y = 10;
  state.addUnit(art);

  CombatOdds oddsArt = CombatSystem::calculateCombatOdds(state, gameData, 0, 1, 0, -1);
  bool foundArtVsNatives = false;
  for (const auto& m : oddsArt.defenseModifiers) {
    if (m.label == "Artillery Vs. Raid" && m.percent == 75) {
      foundArtVsNatives = true;
    }
  }
  assert(foundArtVsNatives);

  // 2. Damaged ship returns to nearest friendly colony with drydock
  state.getColonies().clear();
  state.getUnits().clear();

  Colonize::ColonyData drydockCol{};
  drydockCol.x = 15;
  drydockCol.y = 15;
  drydockCol.nation = 3; // Dutch
  drydockCol.population = 4;
  drydockCol.buildings.docks = 2; // Drydock
  std::snprintf(drydockCol.name, sizeof(drydockCol.name), "%s", "New Amsterdam");
  state.getColonies().push_back(drydockCol);

  Colonize::UnitData englishWarship{};
  englishWarship.type = static_cast<uint8_t>(Colonize::UnitType::ManOWar);
  englishWarship.owner = 0;
  englishWarship.x = 16;
  englishWarship.y = 15;
  state.addUnit(englishWarship);

  Colonize::UnitData dutchFrigate{};
  dutchFrigate.type = static_cast<uint8_t>(Colonize::UnitType::Frigate);
  dutchFrigate.owner = 3;
  dutchFrigate.x = 17;
  dutchFrigate.y = 15;
  state.addUnit(dutchFrigate);

  CombatOdds oddsNaval = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult resNaval = CombatSystem::resolveCombat(state, gameData, oddsNaval, true); // English win
  assert(resNaval.attackerWon);
  assert(resNaval.dialogName == "SHIPDAMAGE");
  assert(resNaval.stringTokens.size() >= 3);
  assert(resNaval.stringTokens[2] == "New Amsterdam");
  // Frigate moved to New Amsterdam drydock
  assert(state.getUnit(1)->x == 15);
  assert(state.getUnit(1)->y == 15);

  // 3. Wagon train captured by European vs looted by Indian
  state.getUnits().clear();
  Colonize::UnitData frenchSoldier{};
  frenchSoldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  frenchSoldier.owner = 1; // French
  frenchSoldier.x = 20;
  frenchSoldier.y = 20;
  state.addUnit(frenchSoldier);

  Colonize::UnitData engWagon{};
  engWagon.type = static_cast<uint8_t>(Colonize::UnitType::WagonTrain);
  engWagon.owner = 0; // English
  engWagon.x = 21;
  engWagon.y = 20;
  state.addUnit(engWagon);

  CombatOdds oddsWagonEuro = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult resWagonEuro = CombatSystem::resolveCombat(state, gameData, oddsWagonEuro, true);
  assert(resWagonEuro.attackerWon);
  assert(resWagonEuro.dialogName == "WAGONCAPTURE");
  assert(resWagonEuro.stringTokens.size() >= 2);
  assert(resWagonEuro.stringTokens[0] == "English");
  assert(resWagonEuro.stringTokens[1] == "French");
  assert(state.getUnit(1)->owner == 1); // Switched to French

  // Indian looting wagon
  state.getUnits().clear();
  Colonize::UnitData braveWagon{};
  braveWagon.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  braveWagon.owner = 7; // Iroquois
  braveWagon.x = 20;
  braveWagon.y = 20;
  state.addUnit(braveWagon);

  Colonize::UnitData engWagon2{};
  engWagon2.type = static_cast<uint8_t>(Colonize::UnitType::WagonTrain);
  engWagon2.owner = 0;
  engWagon2.x = 21;
  engWagon2.y = 20;
  state.addUnit(engWagon2);

  CombatOdds oddsWagonInd = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult resWagonInd = CombatSystem::resolveCombat(state, gameData, oddsWagonInd, true);
  assert(resWagonInd.attackerWon);
  assert(resWagonInd.dialogName == "LOOTWAGONS");
  assert(resWagonInd.stringTokens.size() >= 4);
  assert(resWagonInd.stringTokens[0] == "Iroquois");
  assert(state.getUnits().size() == 1); // Wagon removed

  // 4. Treasure capture
  state.getUnits().clear();
  Colonize::UnitData frenchSoldier2{};
  frenchSoldier2.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  frenchSoldier2.owner = 1;
  frenchSoldier2.x = 20;
  frenchSoldier2.y = 20;
  state.addUnit(frenchSoldier2);

  Colonize::UnitData treasure{};
  treasure.type = static_cast<uint8_t>(Colonize::UnitType::Treasure);
  treasure.owner = 0;
  treasure.profession = 15; // 1500 gold
  treasure.x = 21;
  treasure.y = 20;
  state.addUnit(treasure);

  const uint32_t frenchGoldBefore = state.getGold(Colonize::Nation::French);
  CombatOdds oddsTreasure = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult resTreasure = CombatSystem::resolveCombat(state, gameData, oddsTreasure, true);
  assert(resTreasure.attackerWon);
  assert(resTreasure.dialogName == "LOOTCAPTURE");
  assert(resTreasure.plunderedGold == 1500);
  assert(resTreasure.numberTokens.size() >= 1 && resTreasure.numberTokens[0] == 1500);
  assert(resTreasure.stringTokens.size() >= 2 && resTreasure.stringTokens[0] == "English" && resTreasure.stringTokens[1] == "French");
  assert(state.getGold(Colonize::Nation::French) == frenchGoldBefore + 1500u);

  std::cout << "[PASS] testCombatTokensAndDrydockRouting\n";
}

void testMultiHoldSeizureAndFatigueThreshold() {
  GameState state;
  setupNations(state);
  Colonize::GameData gameData = loadTestData();

  // Paint ocean for naval combat and land for Dragoon fatigue check
  for (int y = 8; y <= 14; ++y) {
    for (int x = 8; x <= 14; ++x) {
      Colonize::MapTile sea{};
      sea.full = Colonize::TerrainFeature::Sea | 1;
      state.setTile(0, x, y, sea);
    }
  }
  Colonize::MapTile plains{};
  plains.full = 2;
  state.setTile(0, 20, 20, plains);
  state.setTile(0, 21, 20, plains);

  // 1. Frigate defeats loaded Merchantman with 2 holds (Sugar + Tobacco) -> both seized
  Colonize::UnitData frigate{};
  frigate.type = static_cast<uint8_t>(Colonize::UnitType::Frigate);
  frigate.owner = 0;
  frigate.x = 10;
  frigate.y = 10;
  state.addUnit(frigate);

  Colonize::UnitData merchant{};
  merchant.type = static_cast<uint8_t>(Colonize::UnitType::Merchantman);
  merchant.owner = 1;
  merchant.x = 11;
  merchant.y = 10;
  merchant.setCargoItem(0, static_cast<uint8_t>(Colonize::CargoType::Sugar));
  merchant.cargoHold[0] = 40;
  merchant.setCargoItem(1, static_cast<uint8_t>(Colonize::CargoType::Tobacco));
  merchant.cargoHold[1] = 60;
  merchant.holdsOccupied = 2;
  state.addUnit(merchant);

  CombatOdds navalOdds = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  CombatResult navalRes = CombatSystem::resolveCombat(state, gameData, navalOdds, true);
  assert(navalRes.attackerWon);
  assert(state.getUnit(0)->holdsOccupied == 2);
  int seizedSugar = 0, seizedTobacco = 0;
  for (int h = 0; h < 2; ++h) {
    if (state.getUnit(0)->getCargoItem(h) == static_cast<uint8_t>(Colonize::CargoType::Sugar)) {
      seizedSugar += state.getUnit(0)->cargoHold[h];
    } else if (state.getUnit(0)->getCargoItem(h) == static_cast<uint8_t>(Colonize::CargoType::Tobacco)) {
      seizedTobacco += state.getUnit(0)->cargoHold[h];
    }
  }
  assert(seizedSugar == 40 && seizedTobacco == 60);

  // 2. Fatigue modifier: only when remaining sub-points < 3 (< 1 MP)
  state.getUnits().clear();
  Colonize::UnitData dragoon{};
  dragoon.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon); // 4 MP = 12 sub-points
  dragoon.owner = 0;
  dragoon.x = 20;
  dragoon.y = 20;
  dragoon.moves = 3; // 9 sub-points left (>= 3): NO fatigue
  state.addUnit(dragoon);

  Colonize::UnitData def{};
  def.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  def.owner = 1;
  def.x = 21;
  def.y = 20;
  state.addUnit(def);

  auto hasFatigueMod = [](const CombatOdds& odds) {
    for (const auto& m : odds.attackModifiers) {
      if (m.label.find("Fatigue") != std::string::npos ||
          m.label.find("Movement") != std::string::npos) {
        return m.percent < 0;
      }
    }
    return false;
  };
  CombatOdds oddsRested = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  assert(!hasFatigueMod(oddsRested));

  state.getUnits()[0].moves = 10; // 2 sub-points left (< 3): fatigued
  CombatOdds oddsTired = CombatSystem::calculateCombatOdds(state, gameData, 0, 1);
  assert(hasFatigueMod(oddsTired));
  assert(oddsTired.effectiveAttack < oddsRested.effectiveAttack);

  std::cout << "[PASS] testMultiHoldSeizureAndFatigueThreshold\n";
}

void testCombatIntentMixedNavalUnarmedAndRevolution() {
  Colonize::GameData gd;
  assert(gd.load(ViceroyTest::getAssetsDirString()));

  GameState state;
  state.setPlayerControl(0, Colonize::PlayerControl::Human);
  state.setPlayerControl(1, Colonize::PlayerControl::AI);

  // Peaceful French colony at (15, 15)
  Colonize::ColonyData col{};
  col.nation = 1;
  col.x = 15;
  col.y = 15;
  col.population = 2;
  state.addColony(col);

  // Peaceful Arawak village at (20, 20)
  Colonize::TribeData v{};
  v.nation = 4 + 2;
  v.x = 20;
  v.y = 20;
  v.population = 3;
  state.getTribes().push_back(v);

  auto addU = [&](uint8_t owner, Colonize::UnitType t, int x, int y,
                  uint8_t royal = 0) {
    Colonize::UnitData u{};
    u.owner = owner;
    u.type = static_cast<uint8_t>(t);
    u.x = static_cast<uint8_t>(x);
    u.y = static_cast<uint8_t>(y);
    u.royalFlags = royal;
    return state.addUnit(u);
  };

  int colonistIdx = addU(0, Colonize::UnitType::Colonist, 14, 15);
  int wagonIdx = addU(0, Colonize::UnitType::WagonTrain, 14, 15);
  int caravelIdx = addU(0, Colonize::UnitType::Caravel, 19, 20);
  int toryMowIdx = addU(0, Colonize::UnitType::ManOWar, 25, 25, 0xF);
  int rebelArmyIdx = addU(0, Colonize::UnitType::ContinentalArmy, 24, 25, 0);
  int rebelCaravelIdx = addU(0, Colonize::UnitType::Caravel, 24, 25, 0);

  // Unarmed Colonist onto peaceful foreign colony -> CannotAttack; WagonTrain -> PeaceTreatyPrompt
  assert(CombatSystem::checkCombatIntent(state, gd, colonistIdx, 15, 15).status ==
         CombatIntentStatus::CannotAttack);
  assert(CombatSystem::checkCombatIntent(state, gd, wagonIdx, 15, 15).status ==
         CombatIntentStatus::PeaceTreatyPrompt);

  // At-war Caravel onto village/colony -> CannotAttack
  CombatSystem::setWar(state, 0, 1, true);
  CombatSystem::setWar(state, 0, 4 + 2, true);
  assert(CombatSystem::checkCombatIntent(state, gd, caravelIdx, 20, 20).status ==
         CombatIntentStatus::CannotAttack);
  assert(CombatSystem::checkCombatIntent(state, gd, caravelIdx, 15, 15).status ==
         CombatIntentStatus::CannotAttack);

  // Revolution: land unit skips Tory warship, unarmed ship gets InvalidPrivateer
  state.setRevolution(true);
  assert(CombatSystem::checkCombatIntent(state, gd, rebelArmyIdx, 25, 25).status ==
         CombatIntentStatus::None);
  assert(CombatSystem::checkCombatIntent(state, gd, rebelCaravelIdx, 25, 25).status ==
         CombatIntentStatus::InvalidPrivateer);
  (void)toryMowIdx;

  // Pass-2 #15: Missionary targeting an at-war village is allowed (IndianAttackPrompt)
  int missionaryIdx = addU(0, Colonize::UnitType::Missionary, 19, 20);
  assert(CombatSystem::checkCombatIntent(state, gd, missionaryIdx, 20, 20).status ==
         CombatIntentStatus::IndianAttackPrompt);

  // Pass-2 #4 & #5: REF unit enters REF-occupied colony without combat and does not treat
  // peaceful third-party Europeans or natives as automatically hostile
  state.getHeader().kingRefNation = 2;
  Colonize::ColonyData refCol{};
  std::snprintf(refCol.name, sizeof(refCol.name), "ToryPort");
  refCol.nation = 2;
  refCol.x = 30;
  refCol.y = 30;
  refCol.population = 2;
  state.addColony(refCol);

  int toryRegIdx = addU(0, Colonize::UnitType::ToryRegular, 30, 29, 0xF);
  int portSolIdx = addU(3, Colonize::UnitType::Soldier, 31, 29, 0);
  int incaBraveIdx = addU(4, Colonize::UnitType::Brave, 29, 29, 0);
  (void)portSolIdx;
  (void)incaBraveIdx;

  assert(MovementSystem::canTraverse(state, gd, *state.getUnit(toryRegIdx), 30, 30));
  assert(CombatSystem::checkCombatIntent(state, gd, toryRegIdx, 30, 30).status ==
         CombatIntentStatus::None);
  assert(CombatSystem::checkCombatIntent(state, gd, toryRegIdx, 31, 29).status ==
         CombatIntentStatus::PeaceTreatyPrompt);
  assert(CombatSystem::checkCombatIntent(state, gd, toryRegIdx, 29, 29).status ==
         CombatIntentStatus::IndianAttackPrompt);

  // Pass-3 #3: Peaceful Portuguese Soldier approaching REF-occupied colony gets PeaceTreatyPrompt
  assert(CombatSystem::checkCombatIntent(state, gd, portSolIdx, 30, 30).status ==
         CombatIntentStatus::PeaceTreatyPrompt);

  // Pass-3 #15a: Unarmed Caravel targeting enemy Privateer gets InvalidPrivateer (not AttackHostileUnit)
  int frPrivIdx = addU(1, Colonize::UnitType::Privateer, 35, 35, 0);
  int engCaravelSea = addU(0, Colonize::UnitType::Caravel, 34, 35, 0);
  assert(CombatSystem::checkCombatIntent(state, gd, engCaravelSea, 35, 35).status ==
         CombatIntentStatus::InvalidPrivateer);
  (void)frPrivIdx;

  // Pass-3 #4 & #15b: Land attacker skips embarked passenger on sea tile; Rebel land cannot board REF ship
  int refMowIdx = addU(0, Colonize::UnitType::ManOWar, 36, 36, 0xF);
  int embarkedToryIdx = addU(0, Colonize::UnitType::ToryRegular, 36, 36, 0xF);
  state.getUnit(embarkedToryIdx)->order = UnitActionSystem::kOrderSentry;
  assert(MovementSystem::boardUnitOntoShip(state, gd, embarkedToryIdx, refMowIdx));
  int rebArmyShore = addU(0, Colonize::UnitType::ContinentalArmy, 36, 35, 0);
  assert(CombatSystem::checkCombatIntent(state, gd, rebArmyShore, 36, 36).status ==
         CombatIntentStatus::None);
  assert(!MovementSystem::canBoardTransport(state, gd, *state.getUnit(rebArmyShore), 36, 36));

  // Pass-3: findStrongestDefender ignores docked ships when land unit attacks coastal colony
  {
    Colonize::ColonyData coastCol{};
    std::snprintf(coastCol.name, sizeof(coastCol.name), "Plymouth");
    coastCol.nation = 3;
    coastCol.x = 40;
    coastCol.y = 40;
    coastCol.population = 1;
    state.addColony(coastCol);
    int dockedFrig = addU(3, Colonize::UnitType::Frigate, 40, 40, 0);
    int engAtt = addU(0, Colonize::UnitType::Soldier, 40, 41, 0);
    assert(CombatSystem::findStrongestDefender(state, gd, 40, 40, engAtt) != dockedFrig);
  }

  // Pass-3 #16: REF colony capture with kingRefNation == -1 assigns valid kingRefNation
  {
    state.getHeader().kingRefNation = -1;
    state.setPlayerControl(1, Colonize::PlayerControl::Withdrawn);
    Colonize::ColonyData rebCol{};
    std::snprintf(rebCol.name, sizeof(rebCol.name), "Lexington");
    rebCol.nation = 0;
    rebCol.x = 45;
    rebCol.y = 45;
    rebCol.population = 2;
    state.addColony(rebCol);
    int toryCapIdx = addU(0, Colonize::UnitType::ToryRegular, 45, 44, 0xF);
    CombatOdds capOdds = CombatSystem::calculateCombatOdds(state, gd, toryCapIdx, -1,
                                                           state.getColonyIndexAt(45, 45), -1);
    CombatResult capRes = CombatSystem::resolveCombat(state, gd, capOdds, true);
    assert(capRes.capturedColony);
    assert(state.getHeader().kingRefNation >= 0);
    assert(UnitActionSystem::isRefOccupiedColony(state, *state.getColonyAt(45, 45)));
  }

  std::cout << "[PASS] testCombatIntentMixedNavalUnarmedAndRevolution\n";
}

void testNavalLossRemovesEmbarkedPassengers() {
  Colonize::GameData gd = loadTestData();
  auto paintOcean = [](GameState& st) {
    Colonize::MapTile ocean{};
    ocean.full = 0x19;
    for (int y = 0; y < st.getMapHeight(); ++y) {
      for (int x = 0; x < st.getMapWidth(); ++x) {
        st.setTile(0, x, y, ocean);
      }
    }
  };

  GameState state;
  setupNations(state);
  state.setGameData(&gd);
  paintOcean(state);

  // 1. Damaged Caravel carrying an embarked Soldier: passenger is lost instead of stranded on water
  {
    Colonize::UnitData frigate{};
    frigate.type = static_cast<uint8_t>(Colonize::UnitType::Frigate);
    frigate.owner = 0;
    frigate.x = 20;
    frigate.y = 20;
    const int frigateIdx = state.addUnit(frigate);

    Colonize::UnitData caravel{};
    caravel.type = static_cast<uint8_t>(Colonize::UnitType::Caravel);
    caravel.owner = 1;
    caravel.x = 21;
    caravel.y = 20;
    const int caravelIdx = state.addUnit(caravel);

    Colonize::UnitData soldier{};
    soldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
    soldier.owner = 1;
    soldier.x = 21;
    soldier.y = 20;
    const int soldierIdx = state.addUnit(soldier);
    assert(MovementSystem::boardUnitOntoShip(state, gd, soldierIdx, caravelIdx));

    CombatOdds odds = CombatSystem::calculateCombatOdds(state, gd, frigateIdx, caravelIdx);
    CombatResult res = CombatSystem::resolveCombat(state, gd, odds, true);
    assert(res.defenderLoss == CombatLossType::DamagedShip);

    // No land unit should remain stranded on ocean at (21, 20)
    for (const auto& u : state.getUnits()) {
      assert(u.type != static_cast<uint8_t>(Colonize::UnitType::Soldier));
    }
  }

  // 2. Sunk Privateer carrying an embarked Colonist: passenger is lost along with the ship
  {
    GameState state2;
    setupNations(state2);
    state2.setGameData(&gd);
    paintOcean(state2);

    Colonize::UnitData frigate{};
    frigate.type = static_cast<uint8_t>(Colonize::UnitType::Frigate);
    frigate.owner = 0;
    frigate.x = 20;
    frigate.y = 20;
    const int frigateIdx = state2.addUnit(frigate);

    Colonize::UnitData priv{};
    priv.type = static_cast<uint8_t>(Colonize::UnitType::Privateer);
    priv.owner = 1;
    priv.x = 21;
    priv.y = 20;
    const int privIdx = state2.addUnit(priv);

    Colonize::UnitData col{};
    col.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
    col.owner = 1;
    col.x = 21;
    col.y = 20;
    const int colIdx = state2.addUnit(col);
    assert(MovementSystem::boardUnitOntoShip(state2, gd, colIdx, privIdx));

    CombatOdds odds = CombatSystem::calculateCombatOdds(state2, gd, frigateIdx, privIdx);
    CombatResult res = CombatSystem::resolveCombat(state2, gd, odds, true);
    assert(res.defenderLoss == CombatLossType::SunkPrivateer);
    assert(state2.getUnits().size() == 1); // Only the victorious Frigate remains
    assert(state2.getUnits()[0].type == static_cast<uint8_t>(Colonize::UnitType::Frigate));
  }

  // 3. Passenger at index < attackerIdx removed on ship damage -> removedAtOrBeforeAttacker == 1
  {
    GameState state3;
    setupNations(state3);
    state3.setGameData(&gd);
    paintOcean(state3);

    Colonize::UnitData passenger{};
    passenger.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
    passenger.owner = 1;
    passenger.x = 21;
    passenger.y = 20;
    const int pIdx = state3.addUnit(passenger); // index 0 (< attacker)

    Colonize::UnitData caravel{};
    caravel.type = static_cast<uint8_t>(Colonize::UnitType::Caravel);
    caravel.owner = 1;
    caravel.x = 21;
    caravel.y = 20;
    const int caravelIdx = state3.addUnit(caravel); // index 1
    assert(MovementSystem::boardUnitOntoShip(state3, gd, pIdx, caravelIdx));

    Colonize::UnitData frigate{};
    frigate.type = static_cast<uint8_t>(Colonize::UnitType::Frigate);
    frigate.owner = 0;
    frigate.x = 20;
    frigate.y = 20;
    const int frigateIdx = state3.addUnit(frigate); // index 2 (> passenger)

    CombatOdds odds = CombatSystem::calculateCombatOdds(state3, gd, frigateIdx, caravelIdx);
    CombatResult res = CombatSystem::resolveCombat(state3, gd, odds, true);
    assert(res.defenderLoss == CombatLossType::DamagedShip);
    assert(res.removedAtOrBeforeAttacker == 1);
  }

  // 4. @DEMOTE, @ARTILLERY, @ARTILLERY2, and @VETERAN populate stringTokens cleanly
  {
    GameState state4;
    setupNations(state4);
    state4.setGameData(&gd);

    // Dragoon demotion -> @DEMOTE with 3 stringTokens
    Colonize::UnitData atk{};
    atk.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
    atk.owner = 0;
    atk.x = 10;
    atk.y = 10;
    state4.addUnit(atk);

    Colonize::UnitData def{};
    def.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
    def.owner = 1;
    def.x = 11;
    def.y = 10;
    state4.addUnit(def);

    CombatOdds odds = CombatSystem::calculateCombatOdds(state4, gd, 0, 1);
    CombatResult res = CombatSystem::resolveCombat(state4, gd, odds, true);
    assert(res.dialogName == "DEMOTE");
    assert(res.stringTokens.size() == 3);
    assert(!res.stringTokens[0].empty());
    assert(!res.stringTokens[1].empty());
    assert(!res.stringTokens[2].empty());

    // Artillery damage -> @ARTILLERY, second hit -> @ARTILLERY2
    state4.getUnits().clear();
    state4.addUnit(atk);
    Colonize::UnitData art{};
    art.type = static_cast<uint8_t>(Colonize::UnitType::Artillery);
    art.owner = 1;
    art.x = 11;
    art.y = 10;
    state4.addUnit(art);

    CombatOdds oddsA1 = CombatSystem::calculateCombatOdds(state4, gd, 0, 1);
    CombatResult resA1 = CombatSystem::resolveCombat(state4, gd, oddsA1, true);
    assert(resA1.dialogName == "ARTILLERY");
    assert(resA1.stringTokens.size() == 2);

    CombatOdds oddsA2 = CombatSystem::calculateCombatOdds(state4, gd, 0, 1);
    CombatResult resA2 = CombatSystem::resolveCombat(state4, gd, oddsA2, true);
    assert(resA2.dialogName == "ARTILLERY2");
    assert(resA2.stringTokens.size() == 2);

    // Veteran promotion -> @VETERAN with 1 stringToken
    state4.getUnits().clear();
    state4.setFoundingFatherOwner(Colonize::FoundingFatherId::GeorgeWashington, 0);
    state4.addUnit(atk);
    state4.addUnit(def);
    CombatOdds oddsV = CombatSystem::calculateCombatOdds(state4, gd, 0, 1);
    CombatResult resV = CombatSystem::resolveCombat(state4, gd, oddsV, true);
    assert(resV.dialogName == "VETERAN");
    assert(resV.stringTokens.size() == 1);
    assert(!resV.stringTokens[0].empty());
  }

  std::cout << "[PASS] testNavalLossRemovesEmbarkedPassengers\n";
}

void testIndianCapitalDestructionResetsAgitation() {
  Colonize::GameData gd;
  GameState state;
  state.setGameData(&gd);

  // Tribe 1 (Aztec, raw nation 5): high aggression & village alarm toward Spain (nation 2)
  state.getIndianRelations(1)->aggr[2].aggr = 100;
  state.getIndianRelations(1)->aggr[0].aggr = 60;
  // Tribe 4 (Cherokee, raw nation 8): unrelated tribe with high aggression toward Spain
  state.getIndianRelations(4)->aggr[2].aggr = 90;

  // Non-capital Aztec village (pop 1 so next hit destroys it)
  Colonize::TribeData aztecSub{};
  aztecSub.x = 12;
  aztecSub.y = 10;
  aztecSub.nation = 5;
  aztecSub.population = 1;
  aztecSub.state.capital = 0;
  aztecSub.setAlarm(2, 80);
  aztecSub.setAlarm(0, 45);
  state.getTribes().push_back(aztecSub);

  // Capital Aztec village (pop 1 so next hit destroys it)
  Colonize::TribeData aztecCap{};
  aztecCap.x = 14;
  aztecCap.y = 10;
  aztecCap.nation = 5;
  aztecCap.population = 1;
  aztecCap.state.capital = 1;
  aztecCap.setAlarm(2, 95);
  state.getTribes().push_back(aztecCap);

  // Surviving second Aztec village
  Colonize::TribeData aztecOther{};
  aztecOther.x = 18;
  aztecOther.y = 12;
  aztecOther.nation = 5;
  aztecOther.population = 2;
  aztecOther.state.capital = 0;
  aztecOther.setAlarm(2, 70);
  aztecOther.setAlarm(0, 30);
  state.getTribes().push_back(aztecOther);

  // Unrelated Cherokee village
  Colonize::TribeData cherokeeV{};
  cherokeeV.x = 30;
  cherokeeV.y = 30;
  cherokeeV.nation = 8;
  cherokeeV.population = 3;
  cherokeeV.setAlarm(2, 85);
  state.getTribes().push_back(cherokeeV);

  // Spanish Dragoon attacker
  Colonize::UnitData dragoon{};
  dragoon.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  dragoon.owner = 2;
  dragoon.x = 11;
  dragoon.y = 10;
  int atkIdx = state.addUnit(dragoon);

  // 1. Destroying a non-capital village must NOT reset agitation
  CombatOdds subOdds = CombatSystem::calculateCombatOdds(state, gd, atkIdx, -1, -1, 0);
  CombatResult subRes = CombatSystem::resolveCombat(state, gd, subOdds, true);
  assert(subRes.destroyedVillage);
  assert(!subRes.destroyedTribalCapital);
  assert(subRes.bowedTribeIndex == -1);
  assert(state.getIndianRelations(1)->aggr[2].aggr == 100);
  assert(state.getTribes()[1].getAlarm(2) == 70); // aztecOther shifted to index 1

  // 2. Destroying the Aztec capital (now index 0) resets Aztec agitation toward Spain
  state.getUnit(atkIdx)->x = 13;
  state.getUnit(atkIdx)->y = 10;
  CombatOdds capOdds = CombatSystem::calculateCombatOdds(state, gd, atkIdx, -1, -1, 0);
  CombatResult capRes = CombatSystem::resolveCombat(state, gd, capOdds, true);
  assert(capRes.destroyedVillage);
  assert(capRes.destroyedTribalCapital);
  assert(capRes.bowedTribeIndex == 1);
  assert(state.getIndianRelations(1)->aggr[2].aggr == 15);
  assert(state.getIndianRelations(1)->aggr[0].aggr == 60); // Other European nations untouched
  assert(state.getTribes()[0].getAlarm(2) == 0);           // aztecOther alarm toward Spain cleared
  assert(state.getTribes()[0].getAlarm(0) == 30);          // aztecOther alarm toward England untouched

  // Unrelated Cherokee tribe must remain completely untouched
  assert(state.getIndianRelations(4)->aggr[2].aggr == 90);
  assert(state.getTribes()[1].getAlarm(2) == 85);

  std::cout << "[PASS] testIndianCapitalDestructionResetsAgitation\n";
}

void testMilitaryEscortDefendsBeforeNonMilitary() {
  GameState state;
  setupNations(state);
  Colonize::GameData gd = loadTestData();
  state.setGameData(&gd);
  Colonize::MapTile grass{};
  grass.full = 0x02; // Grassland
  for (int y = 0; y < state.getMapHeight(); ++y) {
    for (int x = 0; x < state.getMapWidth(); ++x) {
      state.setTile(0, x, y, grass);
    }
  }

  CombatSystem::setWar(state, 0, 1, true);
  CombatSystem::setWar(state, 0, 4, true);

  // 1. Treasure (lower index) + Soldier (higher index) on same tile
  Colonize::UnitData treasure{};
  treasure.type = static_cast<uint8_t>(Colonize::UnitType::Treasure);
  treasure.owner = 0;
  treasure.x = 15;
  treasure.y = 15;
  treasure.profession = 50; // 5000 gold
  const int treasureIdx = state.addUnit(treasure);

  Colonize::UnitData escort{};
  escort.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  escort.owner = 0;
  escort.x = 15;
  escort.y = 15;
  const int escortIdx = state.addUnit(escort);

  Colonize::UnitData frenchDragoon{};
  frenchDragoon.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  frenchDragoon.owner = 1;
  frenchDragoon.x = 16;
  frenchDragoon.y = 15;
  const int frenchIdx = state.addUnit(frenchDragoon);

  Colonize::UnitData nativeBrave{};
  nativeBrave.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  nativeBrave.owner = 4;
  nativeBrave.x = 14;
  nativeBrave.y = 15;
  const int braveIdx = state.addUnit(nativeBrave);

  assert(CombatSystem::findStrongestDefender(state, gd, 15, 15, frenchIdx) == escortIdx);
  assert(CombatSystem::findStrongestDefender(state, gd, 15, 15, braveIdx) == escortIdx);

  auto euroIntent = CombatSystem::checkCombatIntent(state, gd, frenchIdx, 15, 15);
  assert(euroIntent.status == CombatIntentStatus::AttackHostileUnit);
  assert(euroIntent.targetUnitIndex == escortIdx);

  auto nativeIntent = CombatSystem::checkCombatIntent(state, gd, braveIdx, 15, 15);
  assert(nativeIntent.status == CombatIntentStatus::AttackHostileUnit);
  assert(nativeIntent.targetUnitIndex == escortIdx);
  (void)treasureIdx;

  // 2. Fortified disarmed Veteran Colonist (lower index) + unfortified regular Soldier (higher index)
  Colonize::UnitData vetColonist{};
  vetColonist.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  vetColonist.profession = static_cast<uint8_t>(Colonize::Profession::VeteranSoldier);
  vetColonist.order = UnitActionSystem::kOrderFortified;
  vetColonist.owner = 0;
  vetColonist.x = 20;
  vetColonist.y = 20;
  state.addUnit(vetColonist);

  Colonize::UnitData regSoldier{};
  regSoldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  regSoldier.owner = 0;
  regSoldier.x = 20;
  regSoldier.y = 20;
  const int regSoldierIdx = state.addUnit(regSoldier);

  Colonize::UnitData att2{};
  att2.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  att2.owner = 1;
  att2.x = 21;
  att2.y = 20;
  const int att2Idx = state.addUnit(att2);

  assert(CombatSystem::findStrongestDefender(state, gd, 20, 20, att2Idx) == regSoldierIdx);
  assert(CombatSystem::checkCombatIntent(state, gd, att2Idx, 20, 20).targetUnitIndex == regSoldierIdx);

  // 3. Only non-military units on tile: Colonist (def 1) still defends before Treasure (def 0)
  Colonize::UnitData tr3{};
  tr3.type = static_cast<uint8_t>(Colonize::UnitType::Treasure);
  tr3.owner = 0;
  tr3.x = 24;
  tr3.y = 24;
  state.addUnit(tr3);

  Colonize::UnitData col3{};
  col3.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  col3.owner = 0;
  col3.x = 24;
  col3.y = 24;
  const int col3Idx = state.addUnit(col3);

  Colonize::UnitData att3{};
  att3.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  att3.owner = 1;
  att3.x = 25;
  att3.y = 24;
  const int att3Idx = state.addUnit(att3);

  assert(CombatSystem::findStrongestDefender(state, gd, 24, 24, att3Idx) == col3Idx);

  std::cout << "[PASS] testMilitaryEscortDefendsBeforeNonMilitary\n";
}

void testLandUnitsCannotAttackShipsOrEmbarkedUnits() {
  Colonize::GameData gd;
  assert(gd.load(ViceroyTest::getAssetsDirString()));

  GameState state;
  state.setGameData(&gd);
  state.setPlayerControl(0, Colonize::PlayerControl::Human);
  state.setPlayerControl(1, Colonize::PlayerControl::AI);

  // Land at x=10, water at x=11
  auto setTerrain = [&](int x, int y, uint8_t l0) {
    Colonize::MapTile t0{};
    t0.full = l0;
    state.setTile(0, x, y, t0);
  };
  for (int y = 8; y <= 14; ++y) {
    setTerrain(10, y, 2);    // Grassland
    setTerrain(11, y, 0x19); // Ocean
  }

  // English ship at sea (11, 10) carrying an English Soldier passenger
  Colonize::UnitData ship{};
  ship.type = static_cast<uint8_t>(Colonize::UnitType::Caravel);
  ship.owner = 0;
  ship.x = 11;
  ship.y = 10;
  const int shipIdx = state.addUnit(ship);

  Colonize::UnitData passenger{};
  passenger.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  passenger.owner = 0;
  passenger.x = 11;
  passenger.y = 10;
  passenger.order = UnitActionSystem::kOrderSentry;
  const int passIdx = state.addUnit(passenger);
  assert(MovementSystem::boardUnitOntoShip(state, gd, passIdx, shipIdx));

  // Hostile land attackers of every faction on adjacent shore (10, 10)
  CombatSystem::setWar(state, 0, 1, true);
  CombatSystem::setWar(state, 0, 4, true);

  auto addLandAttacker = [&](uint8_t owner, Colonize::UnitType type, uint8_t royal = 0) {
    Colonize::UnitData u{};
    u.type = static_cast<uint8_t>(type);
    u.owner = owner;
    u.x = 10;
    u.y = 10;
    u.royalFlags = royal;
    return state.addUnit(u);
  };

  const int euroSoldierIdx = addLandAttacker(1, Colonize::UnitType::Soldier);
  const int euroDragoonIdx = addLandAttacker(1, Colonize::UnitType::Dragoon);
  const int euroArtilleryIdx = addLandAttacker(1, Colonize::UnitType::Artillery);
  const int nativeMountedIdx = addLandAttacker(4, Colonize::UnitType::MountedWarrior);

  for (int attIdx : {euroSoldierIdx, euroDragoonIdx, euroArtilleryIdx, nativeMountedIdx}) {
    assert(CombatSystem::findStrongestDefender(state, gd, 11, 10, attIdx) == -1);
    assert(CombatSystem::checkCombatIntent(state, gd, attIdx, 11, 10).status ==
           CombatIntentStatus::None);
  }

  // Also test docked ship with embarked Soldier in coastal colony at (10, 12) (no land garrison):
  // land attackers attack the colony militia (defIdx == -1), NEVER the docked ship or its passenger.
  Colonize::ColonyData port{};
  std::snprintf(port.name, sizeof(port.name), "PortRoyal");
  port.nation = 0;
  port.x = 10;
  port.y = 12;
  port.population = 2;
  state.addColony(port);

  Colonize::UnitData dockedShip{};
  dockedShip.type = static_cast<uint8_t>(Colonize::UnitType::Frigate);
  dockedShip.owner = 0;
  dockedShip.x = 10;
  dockedShip.y = 12;
  const int dockedShipIdx = state.addUnit(dockedShip);

  Colonize::UnitData dockedPass{};
  dockedPass.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  dockedPass.owner = 0;
  dockedPass.x = 10;
  dockedPass.y = 12;
  dockedPass.order = UnitActionSystem::kOrderSentry;
  const int dockedPassIdx = state.addUnit(dockedPass);
  assert(MovementSystem::boardUnitOntoShip(state, gd, dockedPassIdx, dockedShipIdx));

  for (int attIdx : {euroSoldierIdx, nativeMountedIdx}) {
    assert(CombatSystem::findStrongestDefender(state, gd, 10, 12, attIdx) == -1);
    const auto intent = CombatSystem::checkCombatIntent(state, gd, attIdx, 10, 12);
    assert(intent.status == CombatIntentStatus::AttackHostileColony);
    assert(intent.targetUnitIndex == -1);
  }

  std::cout << "[PASS] testLandUnitsCannotAttackShipsOrEmbarkedUnits\n";
}

void testVillageSizeMultiHitDestruction() {
  GameState state;
  setupNations(state);
  Colonize::GameData gd = loadTestData();
  state.setGameData(&gd);
  state.getPlayer(2).control = static_cast<uint8_t>(Colonize::PlayerControl::Human);

  // Set authentic civ levels: Inca=3 (Civilized), Aztec=2 (Advanced), Cherokee=1 (Agrarian), Apache=0 (Semi-Nomadic)
  state.getIndianRelations(0)->level = 3;
  state.getIndianRelations(1)->level = 2;
  state.getIndianRelations(4)->level = 1;
  state.getIndianRelations(5)->level = 0;

  // Spanish Veteran Dragoon attacker
  Colonize::UnitData dragoon{};
  dragoon.type = static_cast<uint8_t>(Colonize::UnitType::Dragoon);
  dragoon.profession = static_cast<uint8_t>(Colonize::Profession::VeteranDragoon);
  dragoon.owner = 2;
  dragoon.x = 10;
  dragoon.y = 10;
  const int atkIdx = state.addUnit(dragoon);

  // Helper: verify a village of given population takes exactly `expectedHits` winning attacks to burn down
  auto verifyVillageHits = [&](uint8_t rawNation, uint8_t pop, bool isCapital, int expectedHits) {
    Colonize::TribeData v{};
    v.x = 11;
    v.y = 10;
    v.nation = rawNation;
    v.population = pop;
    v.state.capital = isCapital ? 1 : 0;
    state.getTribes().push_back(v);
    const int vIdx = static_cast<int>(state.getTribes().size()) - 1;
    const uint8_t burnedBefore = state.getNation(2).villagesBurned;

    for (int hit = 1; hit <= expectedHits; ++hit) {
      state.getUnit(atkIdx)->moves = 0;
      CombatOdds odds = CombatSystem::calculateCombatOdds(state, gd, atkIdx, -1, -1, vIdx);
      CombatResult res = CombatSystem::resolveCombat(state, gd, odds, true);
      assert(res.attackerWon);
      if (hit < expectedHits) {
        assert(res.damagedVillage);
        assert(!res.destroyedVillage);
        assert(res.dialogName.empty());
        assert(res.treasureSpawnGold == 0);
        assert(state.getNation(2).villagesBurned == burnedBefore);
        assert(state.getTribes()[vIdx].population == static_cast<uint8_t>(pop - hit));
      } else {
        assert(!res.damagedVillage);
        assert(res.destroyedVillage);
        assert(res.dialogName == "LOOT");
        assert(res.soundName == "ColonyBurning");
        assert(res.treasureSpawnGold > 0);
        assert(state.getNation(2).villagesBurned == burnedBefore + 1);
      }
    }
  };

  // Semi-Nomadic Camp (pop 3 -> 3 hits) & Capital (pop 4 -> 4 hits)
  verifyVillageHits(9, 3, false, 3);
  verifyVillageHits(9, 4, true, 4);
  // Agrarian Village (pop 5 -> 5 hits) & Capital (pop 7 -> 7 hits)
  verifyVillageHits(8, 5, false, 5);
  verifyVillageHits(8, 7, true, 7);
  // Advanced Aztec City (pop 7 -> 7 hits) & Capital (pop 10 -> 10 hits)
  verifyVillageHits(5, 7, false, 7);
  verifyVillageHits(5, 10, true, 10);
  // Civilized Inca City (pop 9 -> 9 hits) & Capital (pop 13 -> 13 hits)
  verifyVillageHits(4, 9, false, 9);
  verifyVillageHits(4, 13, true, 13);

  // Grudge flag set for human attacker on destroyed Aztec tribe (index 1)
  assert((state.getIndianRelations(1)->aiFlags & Colonize::kIndianAiFlagGrudge) != 0);

  // Verify a defending Brave on a village tile absorbs the hit without reducing village population
  Colonize::TribeData guardedVillage{};
  guardedVillage.x = 11;
  guardedVillage.y = 10;
  guardedVillage.nation = 5; // Aztec
  guardedVillage.population = 2;
  state.getTribes().push_back(guardedVillage);
  const int gvIdx = static_cast<int>(state.getTribes().size()) - 1;

  Colonize::UnitData brave{};
  brave.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  brave.owner = 5;
  brave.x = 11;
  brave.y = 10;
  const int braveIdx = state.addUnit(brave);

  state.getUnit(atkIdx)->moves = 0;
  CombatOdds braveOdds = CombatSystem::calculateCombatOdds(state, gd, atkIdx, braveIdx, -1, gvIdx);
  CombatResult braveRes = CombatSystem::resolveCombat(state, gd, braveOdds, true);
  assert(braveRes.attackerWon);
  assert(!braveRes.damagedVillage);
  assert(!braveRes.destroyedVillage);
  assert(state.getTribes()[gvIdx].population == 2); // Population untouched while Brave defended

  // Verify intrinsic village defense scales with tribe armedBraves / horsePool (VICEROY.EXE:0x5c9d0)
  state.getIndianRelations(1)->armedBraves = 0;
  state.getIndianRelations(1)->horsePool = 0;
  CombatOdds baseVillageOdds = CombatSystem::calculateCombatOdds(state, gd, atkIdx, -1, -1, gvIdx);
  assert(baseVillageOdds.defenderType == static_cast<uint8_t>(Colonize::UnitType::Brave));
  assert(baseVillageOdds.baseDefense == 1.0f);

  state.getIndianRelations(1)->armedBraves = 2;
  CombatOdds armedVillageOdds = CombatSystem::calculateCombatOdds(state, gd, atkIdx, -1, -1, gvIdx);
  assert(armedVillageOdds.defenderType == static_cast<uint8_t>(Colonize::UnitType::ArmedBrave));
  assert(armedVillageOdds.baseDefense == 2.0f);

  state.getIndianRelations(1)->horsePool = 25;
  CombatOdds mountedWarriorVillageOdds = CombatSystem::calculateCombatOdds(state, gd, atkIdx, -1, -1, gvIdx);
  assert(mountedWarriorVillageOdds.defenderType == static_cast<uint8_t>(Colonize::UnitType::MountedWarrior));
  assert(mountedWarriorVillageOdds.baseDefense == 3.0f);

  // Verify Artillery attacking a Native Village gets full +50% Attack Bonus (and no -75% Artillery In Open),
  // whereas Artillery attacking an unfortified unit in open terrain suffers -75% Artillery In Open.
  Colonize::UnitData art{};
  art.type = static_cast<uint8_t>(Colonize::UnitType::Artillery);
  art.owner = 0; // English
  art.x = 10;
  art.y = 10;
  const int artIdx = state.addUnit(art);

  auto hasMod = [](const std::vector<CombatModifier>& mods, const std::string& label, int pct) {
    for (const auto& m : mods) {
      if (m.label == label && m.percent == pct) return true;
    }
    return false;
  };

  CombatOdds artVillageOdds = CombatSystem::calculateCombatOdds(state, gd, artIdx, -1, -1, gvIdx);
  assert(hasMod(artVillageOdds.attackModifiers, "Attack Bonus", 50));
  assert(!hasMod(artVillageOdds.attackModifiers, "Artillery In Open", -75));
  assert(artVillageOdds.effectiveAttack > 10.0f); // 7 * 1.5 = 10.5

  // Artillery attacking an unfortified Brave in open terrain suffers -75% Artillery In Open
  Colonize::UnitData openBrave{};
  openBrave.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  openBrave.owner = 5;
  openBrave.x = 10;
  openBrave.y = 11;
  const int openBraveIdx = state.addUnit(openBrave);

  CombatOdds artOpenOdds = CombatSystem::calculateCombatOdds(state, gd, artIdx, openBraveIdx, -1, -1);
  assert(hasMod(artOpenOdds.attackModifiers, "Attack Bonus", 50));
  assert(hasMod(artOpenOdds.attackModifiers, "Artillery In Open", -75));
  assert(artOpenOdds.effectiveAttack < 3.0f); // 7 * 1.5 * 0.25 = 2.625

  // Artillery attacking a fortified European unit avoids -75% Artillery In Open
  Colonize::UnitData fortSoldier{};
  fortSoldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  fortSoldier.owner = 1; // French
  fortSoldier.x = 9;
  fortSoldier.y = 10;
  fortSoldier.order = UnitActionSystem::kOrderFortified;
  const int fortSoldierIdx = state.addUnit(fortSoldier);

  CombatOdds artFortUnitOdds = CombatSystem::calculateCombatOdds(state, gd, artIdx, fortSoldierIdx, -1, -1);
  assert(hasMod(artFortUnitOdds.attackModifiers, "Attack Bonus", 50));
  assert(!hasMod(artFortUnitOdds.attackModifiers, "Artillery In Open", -75));
  assert(artFortUnitOdds.effectiveAttack > 10.0f);

  std::cout << "[PASS] testVillageSizeMultiHitDestruction\n";
}

void testDosCombatModifiersParity() {
  GameState state;
  setupNations(state);
  Colonize::GameData gd = loadTestData();
  state.setGameData(&gd);

  auto hasMod = [](const std::vector<CombatModifier>& mods, const std::string& label, int pct) {
    for (const auto& m : mods) {
      if (m.label == label && m.percent == pct) return true;
    }
    return false;
  };
  auto hasLabel = [](const std::vector<CombatModifier>& mods, const std::string& label) {
    for (const auto& m : mods) {
      if (m.label == label) return true;
    }
    return false;
  };

  // Setup forested tile at (15, 15) and mountains tile at (16, 15)
  Colonize::MapTile forest{};
  forest.full = 0x0A; // Forested Grassland (+50% terrain def)
  state.setTile(0, 15, 15, forest);
  Colonize::MapTile mountains{};
  mountains.full = 0xA2; // Mountains (+150% terrain def)
  state.setTile(0, 16, 15, mountains);

  // Set civ levels: Inca=3, Aztec=2, Cherokee=1, Apache=0
  state.getIndianRelations(0)->level = 3;
  state.getIndianRelations(1)->level = 2;
  state.getIndianRelations(4)->level = 1;
  state.getIndianRelations(5)->level = 0;

  Colonize::UnitData soldier{};
  soldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  soldier.owner = 0;
  soldier.x = 14;
  soldier.y = 15;
  const int solIdx = state.addUnit(soldier);

  // 1. Native Settlement Defense replaces terrain defense
  // Camp (+50%), Village Capital (+100%), Aztec City (+100%), Inca Capital (+200%)
  Colonize::TribeData camp{};
  camp.x = 15; camp.y = 15; camp.nation = 9; camp.population = 3; camp.state.capital = 0;
  state.getTribes().push_back(camp);
  CombatOdds campOdds = CombatSystem::calculateCombatOdds(state, gd, solIdx, -1, -1, 0);
  assert(hasMod(campOdds.defenseModifiers, "Camp", 50));
  assert(!hasLabel(campOdds.defenseModifiers, "Terrain"));

  Colonize::TribeData vilCap{};
  vilCap.x = 15; vilCap.y = 15; vilCap.nation = 8; vilCap.population = 7; vilCap.state.capital = 1;
  state.getTribes().push_back(vilCap);
  CombatOdds vilCapOdds = CombatSystem::calculateCombatOdds(state, gd, solIdx, -1, -1, 1);
  assert(hasMod(vilCapOdds.defenseModifiers, "Capital", 100));

  Colonize::TribeData aztecCity{};
  aztecCity.x = 15; aztecCity.y = 15; aztecCity.nation = 5; aztecCity.population = 7; aztecCity.state.capital = 0;
  state.getTribes().push_back(aztecCity);
  CombatOdds aztecCityOdds = CombatSystem::calculateCombatOdds(state, gd, solIdx, -1, -1, 2);
  assert(hasMod(aztecCityOdds.defenseModifiers, "City", 100));

  Colonize::TribeData incaCap{};
  incaCap.x = 15; incaCap.y = 15; incaCap.nation = 4; incaCap.population = 13; incaCap.state.capital = 1;
  state.getTribes().push_back(incaCap);
  CombatOdds incaCapOdds = CombatSystem::calculateCombatOdds(state, gd, solIdx, -1, -1, 3);
  assert(hasMod(incaCapOdds.defenseModifiers, "Capital", 200));

  // 2. Damaged Artillery base strength is 5/3 instead of 7/5
  Colonize::UnitData dmgArt{};
  dmgArt.type = static_cast<uint8_t>(Colonize::UnitType::Artillery);
  dmgArt.owner = 0;
  dmgArt.x = 14; dmgArt.y = 15;
  dmgArt.setDamaged(true);
  const int dmgArtIdx = state.addUnit(dmgArt);

  Colonize::UnitData frSoldier{};
  frSoldier.type = static_cast<uint8_t>(Colonize::UnitType::Soldier);
  frSoldier.owner = 1;
  frSoldier.x = 15; frSoldier.y = 15;
  const int frSolIdx = state.addUnit(frSoldier);

  CombatOdds dmgArtAttOdds = CombatSystem::calculateCombatOdds(state, gd, dmgArtIdx, frSolIdx);
  assert(dmgArtAttOdds.baseAttack == 5.0f);
  CombatOdds dmgArtDefOdds = CombatSystem::calculateCombatOdds(state, gd, frSolIdx, dmgArtIdx);
  assert(dmgArtDefOdds.baseDefense == 3.0f);

  // 3. Naval Cargo Overload Malus (-12.5% per occupied hold)
  Colonize::UnitData frigate{};
  frigate.type = static_cast<uint8_t>(Colonize::UnitType::Frigate);
  frigate.owner = 0;
  frigate.x = 2; frigate.y = 2;
  frigate.holdsOccupied = 4; // -50%
  const int frigIdx = state.addUnit(frigate);

  Colonize::UnitData galleon{};
  galleon.type = static_cast<uint8_t>(Colonize::UnitType::Galleon);
  galleon.owner = 1;
  galleon.x = 3; galleon.y = 2;
  galleon.holdsOccupied = 2; // -25%
  const int galIdx = state.addUnit(galleon);

  CombatOdds navalOdds = CombatSystem::calculateCombatOdds(state, gd, frigIdx, galIdx);
  assert(hasMod(navalOdds.attackModifiers, "Cargo", -50));
  assert(hasMod(navalOdds.defenseModifiers, "Cargo", -25));
  assert(navalOdds.effectiveAttack == 8.0f);  // 16 * 0.5
  assert(navalOdds.effectiveDefense == 7.5f); // 10 * 0.75

  // 4. Unfortified Colony Defense (+50%)
  Colonize::ColonyData unfortCol{};
  std::snprintf(unfortCol.name, sizeof(unfortCol.name), "NewTown");
  unfortCol.x = 20; unfortCol.y = 20; unfortCol.nation = 1; unfortCol.population = 2;
  unfortCol.buildings.stockade = 0;
  state.addColony(unfortCol);
  CombatOdds unfortColOdds = CombatSystem::calculateCombatOdds(state, gd, solIdx, -1, 0, -1);
  assert(hasMod(unfortColOdds.defenseModifiers, "Colony", 50));

  // 5. Ambush transfers terrain bonus (no double-counting) and Fortified defender negates Ambush
  Colonize::UnitData brave{};
  brave.type = static_cast<uint8_t>(Colonize::UnitType::Brave);
  brave.owner = 5;
  brave.x = 14; brave.y = 15;
  const int braveIdx = state.addUnit(brave);

  state.getUnit(frSolIdx)->order = UnitActionSystem::kOrderNone;
  CombatOdds ambushOdds = CombatSystem::calculateCombatOdds(state, gd, braveIdx, frSolIdx);
  assert(hasMod(ambushOdds.attackModifiers, "Ambush", 50));
  assert(!hasLabel(ambushOdds.defenseModifiers, "Terrain")); // Transferred, not double-counted

  state.getUnit(frSolIdx)->order = UnitActionSystem::kOrderFortified;
  CombatOdds fortVsAmbushOdds = CombatSystem::calculateCombatOdds(state, gd, braveIdx, frSolIdx);
  assert(!hasLabel(fortVsAmbushOdds.attackModifiers, "Ambush")); // Fortified negates Ambush
  assert(hasMod(fortVsAmbushOdds.defenseModifiers, "Terrain", 50));
  assert(hasMod(fortVsAmbushOdds.defenseModifiers, "Fortified", 50));

  // 6. Fortified stacking cap: stacks on Stockade (+100%), NOT on Fort (+150%) or Mountains (+150%)
  state.getUnit(frSolIdx)->x = 16; state.getUnit(frSolIdx)->y = 15; // Mountains (+150%)
  CombatOdds mtnFortOdds = CombatSystem::calculateCombatOdds(state, gd, solIdx, frSolIdx);
  assert(hasMod(mtnFortOdds.defenseModifiers, "Terrain", 150));
  assert(!hasLabel(mtnFortOdds.defenseModifiers, "Fortified"));

  state.getColonies()[0].buildings.stockade = 1; // Stockade (+100%)
  state.getUnit(frSolIdx)->x = 20; state.getUnit(frSolIdx)->y = 20;
  CombatOdds stockFortOdds = CombatSystem::calculateCombatOdds(state, gd, solIdx, frSolIdx, 0, -1);
  assert(hasMod(stockFortOdds.defenseModifiers, "Colony", 100));
  assert(hasMod(stockFortOdds.defenseModifiers, "Fortified", 50));

  state.getColonies()[0].buildings.stockade = 3; // Fort (+150%)
  CombatOdds fortColFortOdds = CombatSystem::calculateCombatOdds(state, gd, solIdx, frSolIdx, 0, -1);
  assert(hasMod(fortColFortOdds.defenseModifiers, "Colony", 150));
  assert(!hasLabel(fortColFortOdds.defenseModifiers, "Fortified"));

  // 7. Armed land attacker (>1) vs unarmed land defender (<2) halves defender defense (-50%)
  Colonize::UnitData unarmedCol{};
  unarmedCol.type = static_cast<uint8_t>(Colonize::UnitType::Colonist);
  unarmedCol.owner = 1;
  unarmedCol.x = 14; unarmedCol.y = 14;
  const int unarmedIdx = state.addUnit(unarmedCol);
  CombatOdds unarmedOdds = CombatSystem::calculateCombatOdds(state, gd, solIdx, unarmedIdx);
  assert(hasMod(unarmedOdds.defenseModifiers, "Unarmed", -50));

  // 8. Fortified Artillery outside colony avoids -75% Artillery In Open
  state.getUnit(dmgArtIdx)->order = UnitActionSystem::kOrderNone;
  CombatOdds openArtDefOdds = CombatSystem::calculateCombatOdds(state, gd, frSolIdx, dmgArtIdx);
  assert(hasMod(openArtDefOdds.defenseModifiers, "Artillery In Open", -75));

  state.getUnit(dmgArtIdx)->order = UnitActionSystem::kOrderFortified;
  CombatOdds fortArtDefOdds = CombatSystem::calculateCombatOdds(state, gd, frSolIdx, dmgArtIdx);
  assert(!hasLabel(fortArtDefOdds.defenseModifiers, "Artillery In Open"));

  // 9. Previewing strongest defender (allowPaulRevereMuster=false) never mutates Paul Revere muskets/units
  Colonize::ColonyData prCol{};
  std::snprintf(prCol.name, sizeof(prCol.name), "Lexington");
  prCol.nation = 0;
  prCol.x = 18;
  prCol.y = 18;
  prCol.population = 1;
  prCol.profession[0] = static_cast<uint8_t>(Colonize::Profession::FreeColonist);
  prCol.stock[static_cast<size_t>(Colonize::CargoType::Muskets)] = 50;
  const int prColIdx = state.addColony(prCol);
  state.setNationFoundingFather(0, Colonize::FoundingFatherId::PaulRevere, true);
  const size_t unitsBeforePreview = state.getUnits().size();
  const int previewDef = CombatSystem::findStrongestDefender(
      state, gd, 18, 18, frSolIdx, /*allowPaulRevereMuster=*/false);
  assert(previewDef < 0);
  assert(state.getUnits().size() == unitsBeforePreview);
  assert(state.getColonies()[prColIdx].stock[static_cast<size_t>(Colonize::CargoType::Muskets)] == 50);

  const int committedDef = CombatSystem::findStrongestDefender(
      state, gd, 18, 18, frSolIdx, /*allowPaulRevereMuster=*/true);
  assert(committedDef >= 0);
  assert(state.getUnits().size() == unitsBeforePreview + 1);
  assert(state.getColonies()[prColIdx].stock[static_cast<size_t>(Colonize::CargoType::Muskets)] == 0);

  std::cout << "[PASS] testDosCombatModifiersParity\n";
}

int main() {
  std::cout << "Running Viceroy Epic 6 Combat System Tests...\n";
  testCombatBaseStrengthAndModifiers();
  testUnitLossCascadeHierarchy();
  testGeorgeWashingtonPromotion();
  testPaulRevereMinutemanResponse();
  testColonyCaptureAndPlunder();
  testIndianVillageConquestAndCortes();
  testCoastalFortBombardment();
  testPrivateerCommerceRaiding();
  testMercenaryOffers();
  testCombatAnalysisLayoutAndMultipleBonuses();
  testNativeColonyRaidsAndBurning();
  testNativeWeaponAndHorseCapture();
  testCombatSoundEffects();
  testTurnSystemMercenaryOffer();
  testCombatTokensAndDrydockRouting();
  testMultiHoldSeizureAndFatigueThreshold();
  testCombatIntentMixedNavalUnarmedAndRevolution();
  testNavalLossRemovesEmbarkedPassengers();
  testIndianCapitalDestructionResetsAgitation();
  testMilitaryEscortDefendsBeforeNonMilitary();
  testLandUnitsCannotAttackShipsOrEmbarkedUnits();
  testVillageSizeMultiHitDestruction();
  testDosCombatModifiersParity();
  std::cout << "All Epic 6 Combat System Tests PASSED successfully!\n";
  return 0;
}
