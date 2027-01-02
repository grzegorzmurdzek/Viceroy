# Changelog

All notable changes to Viceroy are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- Experimental ports to AmigaOS 3.x (m68k) and MorphOS (PowerPC): big-endian support, a native settings program in six languages, Amiga soundtrack modules, a larger map area with zoom, smooth fonts and an Amiga-style window layout. Build and packaging scripts are in `ports/amiga`.
- MorphOS: the Amiga layout with several system windows (map, small map, info, arrows and popups), system menus, and windows on Ambient or on an own screen.
- AmigaOS and MorphOS: the information window of the window layout can be made taller or lower, to list more or fewer units.
- AmigaOS and MorphOS: with the Amiga soundtrack, "Love Forever" now plays, from the Amiga module `Col7` (it was silently skipped before).
- AmigaOS and MorphOS: with the Amiga soundtrack, the English, French and Spanish anthems now play too. The Amiga game has no module for them, so the game builds one from the PC notes and the instrument of the Dutch anthem (`Col30`).
- `src/viceroy/CMakeLists.txt` lists the module player and the anthem builder, which the sound manager uses.
- The map can be dragged with the right mouse button held; a click without dragging still centres on the tile. In the window layout the system menus open with the right button anywhere but over the map, the screen title bar included.

### Fixed
- AmigaOS: with AHI chosen as the sound output the game had no music, and it hung when you tried to leave it. The AHI driver of the patched SDL2 now opens `ahi.device` in the audio thread and keeps the sample format it chose.
- VIEW -> Move Pieces leaves the free map cursor of View Pieces and returns to the active unit; before, the arrow keys kept moving the cursor.
- Random events (rumors, immigrants, royal taxes, natives) no longer repeat the same rolls after every start of the game.
- A ship at sea with units aboard cannot be disbanded, as in the original; before, its passengers were left on open water.
- With the free map cursor of View Pieces, order keys and menu orders no longer reach the unit that was active before; F and Space return to it, and choosing a unit on the map leaves the cursor.
- Shift+D without an active unit no longer asks to disband a nameless unit.
- The window cannot be resized during the opening cinematic.
- AmigaOS: words were split at some letters where text is read word by word (the throne room scroll, terrain descriptions), because of the toolchain's character table.
- AmigaOS and MorphOS: with smooth letters on, the throne room scroll is written with them instead of the hard to read calligraphy.
- AmigaOS and MorphOS: the arrow buttons of the window layout look pressed while held.
- MorphOS: the settings program keeps the saved window layout instead of going back to one window.
- MorphOS: the backdrop of an own screen keeps the proportions of the original picture and is smoothed, instead of being stretched to the screen.
- AmigaOS and MorphOS: in the window layout an advisor portrait shares a wooden window with its dialog, instead of showing the map around it.
- AmigaOS and MorphOS: dialog windows open in the middle of the map window.
- AmigaOS and MorphOS: a resized window snaps to a whole multiple of 320×200 and no longer keeps leftovers of the previous picture.

## [0.9.8] - 2026-12-26

### Added
- Added `KingThroneScreen` (`src/viceroy/include/screens/KingThroneScreen.h`, `src/viceroy/src/screens/KingThroneScreen.cpp`) implementing all three MS-DOS full-screen Royal Throne Room scenes (`VICEROY.EXE 0x74a6e`): **1492 Royal Audience** (`KINGLSS1.PIK` + `<NATION>1.SS` + `KING1.SS` + `@VICEROY`/`@VICEROY2`, triggered on new game start with `MusicTrack::KingAudience`), **King Defeated** (`KINGLSS1.PIK` + `<NATION>1.SS` + `KINGLOSE.SS` + `@KINGLOSE`, chained between `@WINNING` and `ClosingCelebrationScreen` on Revolution Victory), and **King Victorious** (`KINGLSS2.PIK` + `<NATION>2.SS` + `KINGWIN.SS` + `@KINGWIN`, chained after `@LOSING1..3` on Revolution Defeat), rendering `FONTKING.FF` parchment calligraphy using the PIK's embedded palette indices (`0xF2` / `0x2F`) with fade-in/fade-out transitions.
- Added **Royal Audience (1492 Intro)...**, **King Loses (Independence Won)...**, and **King Victorious (Revolution Lost)...** with a **Select Country Variation** (`@VICEROY_SEQUENCE_NATION`: England, France, Spain, Netherlands) picker to the **Play Sequences** (`@VICEROY_SEQUENCES`) menu in `extensions/GAME.TXT.EXT` and `GameScreenDialogs.cpp`.

### Fixed
- Prevented colonies from offering Town Hall (indices `9`, `10`, `11`) or unused Capitol / Capitol Expansion (indices `30`, `31`) as construction projects in `Colony::getAvailableConstructionProjects()` and `AI::ClassicColonyGovernor`, since every colony already starts with a Town Hall and Town Hall upgrades / Capitol are unused cut content in MS-DOS Colonization.
- Fixed **Combat Analysis** (`COMBAT ANALYSIS`) dialog behavior across player and AI engagements (`AIEventSink`, `ClassicUnitTactics`, `ClassicNativeController`, `GameScreen`, `GameScreenDialogs`):
  - AI European, REF, and Native attacks against human units or colonies now attach pre-combat `CombatOdds` and attacker/defender unit snapshots to `AIMoveEvent` and display the `COMBAT ANALYSIS` breakdown during AI turn playback whenever **Combat Analysis** is enabled in Game Options (using pre-combat snapshots and coordinate-based colony fortification lookup so destroyed units/colonies still render accurately).
  - Confirming a player-initiated `COMBAT ANALYSIS` dialog now routes through `resolveAndAnimateCombat()` so the combat slide/clash animation plays consistently instead of jumping straight to the result dialog.
  - Attacking with a fatigued land unit (`< 1` full MP remaining) now prompts `@HALF` before `COMBAT ANALYSIS` rather than skipping `@HALF` when Combat Analysis is enabled.
- Played the foreign nation's full 4-voice National Anthem (`Colonize::getNationalAnthem`: `EnglishNationalAnthem`, `FrenchAnthem`, `SpanishAnthem`, `DutchAnthem`) on every European diplomatic audience (`VICEROY.EXE:0x57d3e–0x57da7`: `GameScreen::presentAIDiplomacyPrompt` on `EuropeanFirstContact` and `EuropeanAudience`, plus `WoodcutScreen` on `MeetingFellowEuropeans` via `NativeContactResult::metEuropeanNation`).
- Fixed missing and mismatched MS-DOS combat modifiers (`CombatSystem::calculateCombatOdds`, `CombatSystem::findStrongestDefender`), matching `VICEROY.EXE` (`0x7b12–0x7e1b`, `0x5cb51–0x5cbd9`): added Native Settlement defense bonuses (`+50%` Camp/Village, `+100%` Camp/Village Capital & Aztec/Inca City, `+200%` Aztec/Inca Capital, replacing terrain defense), Damaged Artillery `-2` base strength (`5/3`), Naval Cargo Overload `-12.5%` per occupied hold, unfortified Colony `+50%` defense, Ambush terrain transfer (no longer double-counted on defenders) and Fortified Ambush negation, Fortified `+50%` stacking cap (`< 125%` existing defense, non-naval only), armed-vs-unarmed `-50%` defender penalty, and fortified outdoor Artillery exemption from `-75% Artillery In Open`.
- Fixed Artillery attack modifiers (`CombatSystem::calculateCombatOdds`), matching MS-DOS `VICEROY.EXE` (`0x5cade`, `0x5cb83–0x5cbb3`) and `PEDIA.TXT`: Artillery now receives the full `+50%` Attack Bonus without penalty when attacking Native Villages, Colonies, or fortified European units, suffers `-75%` (`Artillery In Open`) when attacking unprotected targets in open terrain, and applies combat modifiers multiplicatively.
- Fixed Indian villages, cities, and capitals burning down in a single attack (`CombatSystem::calculateCombatOdds`, `CombatSystem::resolveCombat`, `CombatResult::damagedVillage`), matching MS-DOS `VICEROY.EXE` (`0x5c9d0–0x5c9f1`, `0x5d320–0x5d37e`): attacks when a native unit occupies the settlement tile now resolve against that unit without damaging the settlement; winning attacks against an unoccupied settlement decrement `TribeData::population` while `population > 1` (requiring 3/4 hits for Semi-Nomadic camps/capitals, 5/7 for Agrarian villages/capitals, 7/10 for Advanced Aztec cities/capitals, and 9/13 for Civilized Inca cities/capitals) and only burn the settlement (`@LOOT`, `ColonyBurning` SFX, `villagesBurned++`, `kIndianAiFlagGrudge`, and `@INDIANBOW` for capitals) once `population <= 1`; intrinsic village defense now scales with `IndianRelationsData::armedBraves` (`ArmedBrave`) and `horsePool >= 25` (`MountedBrave`/`MountedWarrior`); and village combat/loot names use `NAMES.TXT @LEVELS` (`GameData::getCivLevels()`).
- Fixed colony population number color for colonies with 100% Rebel Sentiment (`statusFlags & 0x02` / `solPct >= 100`) rendering bright green instead of bright cyan (`PaletteIndex::ExclamCyanBright`, VGA index `0x0B`), matching MS-DOS `VICEROY.EXE` (`0x448B..0x44A8`): added `EntityRenderer::getColonyPopulationColorIndex()` (`White` `0x0F` < 50%, `SelectionGreen` `0x0A` ≥ 50%, `ExclamCyanBright` `0x0B` 100% / unanimous flag) and applied it to `MapViewportWidget::renderColonyLabels()` and `ColonyAdviserScreen`.
- Fixed Royal Expeditionary Force (REF) units being selectable/playable by the human player during the War of Independence: excluded `UnitActionSystem::isREFUnit()` across `getPlayerUnitsAtTile()` (`UnitSelectionDialog`), `MapViewportWidget::handleMouseClick()`, `SidePanelWidget::renderTileUnitList()`, `ColonyScreen` (`getColonyDockUnitIndices`, `getColonyMilitaryUnitIndices`, harbor checks), `Colony::canAddUnitToColony()`, `LaborAdviserScreen`, and `ScoreScreen`; updated `UnitActionSystem::isREFUnit()` to recognize units owned by a withdrawn `kingRefNation` slot; updated `TurnSystem` REF invasion waves and Tory uprisings to spawn under the withdrawn `kingRefNation` slot when available; and extracted `AI::ClassicDiplomacyStrategy::ensureKingRefNationSlot()` so declaring Independence (or REF colony capture) before the War of the Spanish Succession triggers Spanish Succession (ceding the weakest AI to the strongest AI and marking it `Withdrawn`) instead of assigning `kingRefNation` to an active European rival.
- Fixed colonists ending up unassigned on grass (`occupation = 19`) when founding or joining a colony, and aligned citizen auto-assignment (`Colony::autoAssignCitizen` / `Colony::autoAssignFoundingCitizen`) with original MS-DOS `VICEROY.EXE` (`0x2EC12..0x2EC59`, `05d9:2e74`, `05d9:289a`): pressing `B` / `ActionId::JoinColony` on a friendly colony (`GameScreenDialogs`, `GameScreen`) and AI colony joins (`ClassicUnitTactics`) now auto-assign the joining citizen; `ColonyScreen` rejects dragging outside units onto unworkable water tiles (without Docks for non-Fishermen) before consuming the unit; `Colony::autoAssignCitizen` evaluates food balance, applies the human Carpenter shortcut (`population >= 3`, no food deficit, active project, no Carpenter yet), scores unworked/unblocked surrounding tiles (excluding Indian-claimed tiles for human players) across all 9 outdoor jobs by food need or market/workshop value with a 2× specialist bonus, and falls back to Carpenter's Shop (`13`) when no outdoor tile is workable; and `Colony::assignToTile` now recognizes Hills tiles so they default to Ore (`6`) instead of 0-yield cash crops.
- Fixed defeated Veteran Soldiers and Continental Army units losing their muskets and becoming unarmed Veteran Soldiers (`CombatSystem`, `EntityRenderer`, `SidePanelWidget`, `GameScreenDialogs`, `Colony`, `ColonyScreen`), matching MS-DOS `VICEROY.EXE` (`0x5b2a8–0x5b38d`, `0x3e0fe–0x3e17c`): demoted `Soldier` / `ContinentalArmy` units retain `Profession::VeteranSoldier` as `UnitType::Colonist` (and demoted Veteran Dragoons normalize `Profession::VeteranDragoon` to `Profession::VeteranSoldier`, while disarmed Jesuit Missionaries revert to `UnitType::Missionary`), render with the unarmed `Icons::Unit::SoldierWithoutMuskets` sprite (`59`) only when unarmed, lose the `+50%` Veteran combat bonus (`CombatSystem::isVeteran`) until re-armed with muskets, Independence mobilization (`@MOBILIZE` / `@MOBILIZE2`) restricts Continental Army/Cavalry muster strictly to armed Veteran Soldiers and Dragoons, and moving armed military or Continental Army/Cavalry units to a Schoolhouse/College/University strips their muskets/horses back into colony stock (reverting non-veterans to their ordinary profession and rejecting ineligible teachers, while veterans/Continental troops become unarmed Veteran Soldiers).
- Fixed Schoolhouse, College, and University teacher eligibility and education progression (`Colony`, `ColonyScreen`, `TurnSystem`, `ClassicColonyGovernor`, `Dialog`): enforced data-driven `NAMES.TXT @JOB` `studentLevel` validation (`Colony::checkTeacherEligibility` / `Colony::canProfessionTeachInColony`) across drag-and-drop, outside-unit drops, Jobs menu selection, and `Colony::assignToBuilding()` so non-specialists (Indian Converts, Free Colonists, Indentured Servants, Petty Criminals) are rejected with `@NOTEACHER`, higher-tier specialists prompt `@NEEDCOLLEGE` or `@NEEDUNIVERSITY`, and full schools prompt `@SCHOOL1` or `@COLLEGE2`; fixed `TurnSystem` education progression to reject invalid teachers, exclude Indian Converts and specialists from being chosen as students, include authentic DOS Free Colonist ID `28` (`Colony::isEligibleStudent`), reset school slot progress when a teacher leaves or clears specialty, emit `@TRAINFAIL` when a colony has a teacher with no eligible students, and gate `@TRAINCRIMINAL` on `reportWhenColonistsTrained`.
- Fixed combat defender selection and AI land target filtering so military escorts always defend before non-military units (such as Treasure Trains, Wagon Trains, and unarmed Colonists/Pioneers/Missionaries) and no land unit can target or attack ships or embarked passengers: updated `CombatSystem::findStrongestDefender()` and `CombatSystem::checkCombatIntent()` to prioritize armed units (`attack > 0`) over non-military units and exclude ships and embarked passengers from land combat, routed European AI (`ClassicUnitTactics`) and Native AI (`ClassicNativeController`) attacks through `CombatSystem::findStrongestDefender()`, and filtered units on water tiles or aboard ships out of AI land target selection.
- Fixed Founding Father ownership to be tracked independently per nation via `NationData::foundingFatherBitmap[5]` across all difficulties, matching original MS-DOS `VICEROY.EXE` (`0x0bac4`, `0x3b730`, `0x3b7b0`, `0x3ba72`, `0x3be08`): electing a Founding Father no longer blocks other nations from nominating or electing the same father or cancels their active nomination, while `SaveGameHeader::foundingFather[25]` preserves the first-claimer record (`GameState`, `CongressSystem`, `FogOfWarSystem`, `CongressScreen`, `ScoreScreen`).
- Fixed mercenary purchase delivery (`@MERCENARIES` / `@MERCS`) to match MS-DOS `VICEROY.EXE` (`0x3D30E–0x3D74A`, `0x3E2EC–0x3E611`): mercenaries are now delivered directly to a player-owned coastal colony (never a foreign colony, weighted by population, with an open adjacent sea tile) rather than the European docks, with all spawned units assigned to the purchasing player's nation (`owner == playerNation`, `Profession::VeteranSoldier`, `ContinentalArmy`/`ContinentalCavalry` during Independence), and `GameScreen` now centers the map on the colony, spawns a temporary Man-O'-War offshore, displays `@MERCS` with the offering nationality and colony name, animates each mercenary disembarking onto the colony tile, and sails the temporary ship away before disappearing.
- Fixed off-by-one `GSOUND.COL` track ID mappings across Independence (`0x29–0x2d`), Military (`0x2e–0x31`), and Indian (`0x32`, `0x33`, `0x35`, `0x36`) tunes in `MusicId.h` and `Gsound.cpp` matching `VICEROY.EXE` (`0x233c0–0x2340a`, `0x56a45–0x56a62`, `0x4fbe–0x4fe8`): meeting the Aztecs now plays **Tenochtitlan** (`0x35`), meeting the Incas now plays **Pizarro at Cuzco** (`0x36`, pan flute, previously mislabeled `TheFriarAndTheNun`), meeting woodland tribes and the Main Menu (`MainMenuScreen`) play **Natives** (`0x33`), and `@PICKINDEPENDENCE` / `@PICKMILITARY` / `@PICKINDIAN` jukebox selections map to their exact MS-DOS tracks.
- Fixed Pocahontas Founding Father tension reset and 50% alarm generation reduction: `NativeSystem::applyPocahontas()` now also clears `aggrHigh`, `tensionAccumulator`, and `kIndianAiFlagGrudge`; `ClassicNativeController::updateTribalVillagesAndAlarm()` syncs cleared grudge/burn flags and halves border encroachment alarm under Pocahontas; and `ExplorationSystem::escalateIndianAlarm()`, `NativeSystem::resolveDemandTribute()`, `ColonyScreen` land seizures, and `INDIANBEGFOOD` refusals now halve their alarm/aggression increases when Pocahontas is in Congress.
- Fixed native tribal agitation leaking across all 8 tribes during Lost City Rumor events (`@LOSTCITY4` burial mounds, `@LOSTCITY8` holy shrines, `@SCREWED`): scoped `ExplorationSystem::escalateIndianAlarm()` strictly to the single nearest tribe and its nearby villages, matching `VICEROY.EXE`.
- Added tribal capital destruction agitation reset (`@INDIANBOW`, `VICEROY.EXE:0x5e1f0–0x5e2bc`): destroying a native tribe's capital while surviving villages remain now lowers that tribe's aggression toward the conqueror to `15`, clears `alarm` toward the conqueror on its remaining villages, and chains the `@INDIANBOW` dialog after `@LOOT` (`CombatSystem::resolveCombat`, `GameScreen::presentCombatResultDialog`).
- Fixed abandoning a 1-resident colony as an equipped unit (Soldier, Pioneer, Scout, Dragoon, or Missionary) from the fence profession dialog: extended `Colony::abandonColony()` to accept the selected `UnitType` and pioneer tool count, re-validating resident, fortification rule, unit capacity, and warehouse equipment before spawning the unit on the colony tile (preserving owner and specialty) and removing the colony via `GameState::removeColony()` (without double-invoking `TradeRouteSystem::onColonyRemoved()`); `ColonyScreen::promptAbandonColonyDialog()` now closes the colony screen only when abandonment succeeds.
- Fixed swapped `PHYS0.SS` resource sprite indices in `Colonize::PhysResource` (`PhysSprites.h`), `TileRenderer`, and `TerrainInfoScreen`: Plains **Wheat** (`@RESOURCE[2]`) now renders sprite `91` instead of sprite `102`, and Hills **Ore Deposit** (`@RESOURCE[13]`) now renders sprite `102` (`PhysResource::OreDeposit`, `+2` Ore) instead of the Minerals sprite `95`, matching the `89 + resourceId` layout in `PHYS0.SS`.
- Fixed Prime Timber (and other forest prime resources) appearing on Hills and Mountains in scenario maps (`AMER2.MP`) and raw terrain lookups: normalized `.MP` Layer 0/1 conversion in `Colonize::Map::toSaveGameMapData()` to match MS-DOS `VICEROY.EXE` (`COLONY01.SAV` — stripping forest bits from Hills/Mountains, normalizing HeavyForest to LightForest, enforcing Arctic/Sea Lane borders, and setting Layer 1 Pacific Ocean `0x20` and open-ocean fishery suppression `0x04`), and aligned prime-resource and terrain-type precedence across `TileRenderer`, `Colony`, `SidePanelWidget`, and `TerrainInfoScreen` with `VICEROY.EXE` (`FUN_1373_0458` / `FUN_13d3_0006` — Hills/Mountains take precedence over Forest, Arctic and Sea Lanes never host prime resources, and Layer 1 bit `0x04` suppresses depleted Hills Ore Deposits).
- Prevented the macOS GitHub Actions release workflow (`.github/workflows/release.yml`) from auto-updating Homebrew and compiling `cmake` from source by using the preinstalled `cmake`/`ninja` when present and setting `HOMEBREW_NO_AUTO_UPDATE=1` and `HOMEBREW_NO_INSTALLED_DEPENDENTS_CHECK=1`.

## [0.9.7] - 2026-12-24

### Added
- Added **Play Sequences** (`@VICEROY_SEQUENCES`) to the **Cheat** menu via `extensions/MENU.TXT.EXT` (`@CUP`) and `extensions/GAME.TXT.EXT`, allowing on-demand preview of the King's Audience (Tax Demand), Opening Cinematic, Declaration of Independence signature ceremony, and Closing Celebration without mutating campaign state.
- Added a foreign nation / native tribe turn indicator at the bottom of the right sidebar (`SidePanelWidget`): during another nation's or tribe's turn, displays `"Waiting for your turn"` and `"(Press space to skip)"` (in gold when skippable, loaded from `extensions/LABELS.TXT.EXT` `@MISC[222..223]`), plus an 8px-high full-width color stripe in the faction's palette color with the faction name (`NAMES.TXT @COUNTRY` / `@TRIBES`) centered on top of the stripe in the tiny font using the faction's darker palette tone. Pressing `Space` during AI turn playback skips all remaining turn animations while still applying all AI moves and advancing directly to the player's next turn.
- Added **Foreign Move Sight Radius** (`foreign_move_sight_radius`, default `1 tile`, choices `1/2/3/4/5/8/12 tiles`) to the **Gameplay & Engine Caps** (`@VICEROY_GAMEPLAY`) dialog and `GameState` (`getForeignMoveSightRadius` / `setForeignMoveSightRadius`), allowing players to expand the watched tile radius around their colonies and units over explored terrain while defaulting to the authentic MS-DOS 1-tile adjacency rule.
- Display `Go To` order destinations in the right side panel (`SidePanelWidget`) for all units with a `Go To` order: shows the nation's `@HOMEPORT` name from `NAMES.TXT` (plus `(<Pacific>)` loaded from `extensions/LABELS.TXT.EXT` `@MISC[221]` when routing through the Pacific Ocean), the target colony name when heading to a colony, or `(x,y)` coordinates otherwise, with automatic line wrapping to fit the 80px panel.

### Changed
- Reaching the 1800 / 1850 forced retirement year (`@RETIRING` / `@RETIRING2`) now prompts `@SCORED` (`"That's all."` / `"Keep playing anyway."`) after `ScoreScreen` → `RankScreen` → `HallOfFameScreen`, matching the post-independence victory flow; continuing sets `GameState::isRetirementScored()` (persisted in `SaveGameHeader::revolutionFlags` bit 6) so retirement alerts do not re-trigger on subsequent turns. Manual `GAME -> Retire` continues to return directly to the Main Menu.

### Fixed
- Fixed missing macOS window decorations (title bar and window controls) after disabling Fullscreen in display options: created the initial window bordered/resizable before entering fullscreen (`main.cpp`) and forced Cocoa to re-apply the titled/resizable style mask (`SDL_SetWindowBordered` / `SDL_SetWindowResizable`) when exiting fullscreen in `ScreenManager::applyDisplayConfig()`.
- Fixed the King Audience display (`KingAudienceScreen`) and pinky-ring animation (`Dialog` / `DialogRenderer`): rendered royal audiences as authentic responsive overlays over the map (instead of using the War of Independence `KINGLSS1.PIK` / `KINGLOSE.SS` / `KINGWIN.SS` throne-room backdrops), mapped all King audience dialogs to `KING.SS`, and composited the 8-frame `KING2.SS` right-arm/pinky-ring overlay on top of `KING.SS` matching the original pacing (initial pause before raising the ring, advancing frames `0 → 7` once and holding on the extended ring frame).
- Rendered `EuropeScreen` action buttons (`RECRUIT`, `PURCHASE`, `TRAIN`) in their sunken/pressed state matching the original behavior (inverted `ButtonHighlight`/`InactiveBorder` bevel, `White` interior fill, `LightGray` hotkey, `Black` label) for as long as the opened message dialog remains open.
- Adjusted the colony screen lower-left rebel and Tory sentiment percentage labels in `ColonyMiddleSectionWidget` 4px outward (rebel sentiment moved left from `x=19` to `x=15`, Tory sentiment moved right from `x=100` to `x=104`).
- Fixed AI foreign and native unit move visibility (`AITurnManager::isForeignMoveVisibleToPlayer`) matching the original behavior: removed the permanent Layer 3 map-exploration check (`FogOfWarSystem::isTileVisible`) so distant moves across explored terrain are no longer animated—only moves starting or ending within Chebyshev distance ≤ 1 of a human colony or on-map non-REF human unit (or when Cheat → Reveal Map is active) are shown, still gated by `Show Foreign Moves` / `Show Indian Moves` for non-combat moves.
- Fixed spurious `DISCOVERY OF THE PACIFIC OCEAN` woodcut triggers during/after AI turns: removed the end-of-turn full-map visibility scan from `TurnSystem::advanceTurn()`, updated `TurnSystem::isPacificOceanTile()` to use authentic MS-DOS Layer 1 bit `0x20` Pacific markers (with a fallback that excludes eastern Atlantic halves of all-water rows), checked the 3×3 neighborhood around moving human units in `TurnSystem::checkMapExploreMilestonesWithContacts()` so land and sea discoveries trigger immediately on the human player's move (and strictly once via `events.discoveryOfThePacificOcean`), and gated exploration milestones on `actingNation == humanNation` with `PlayerControl::Human`.
- Fixed missing or stale `GAME.TXT` messagebox placeholder substitutions across `@DEMOTE` (all combat demotion branches in `CombatSystem::resolveCombat`), `@ARTILLERY` / `@ARTILLERY2` (routed damaged/destroyed artillery away from `@DEMOTE` with nationality and unit name tokens), `@CONTINENTAL` and `@VETERAN` (populated winning unit class and cleared stale loser tokens), `@SUREDISBAND` (populated active unit name), `@NOTENOUGH` in native war-incitement (populated treasury gold), `@TRADE1` (populated `%NUMBER1$` haggle counter-offer), `@KINGGALLEON3` (`%NUMBER0` key cleanup), and zero-valued `%NUMBER0..2` substitutions in `GameScreen::processNextTurnAlert()`.
- Fixed `NativeSystem::computeVillageMarket` to query `GameData::getOtherTerrain()` for Mountain and Hill tiles so tribal silver (`silverBonus`) and ore yields are properly counted instead of falling back to base terrain tables.
- Fixed tribal supply depletion on negative `IndianRelationsData::stock[]` values (`traded < 0`) in `NativeSystem::computeVillageMarket` so buying 100 tons depletes supply symmetrically instead of truncating toward zero.
- Fixed `NativeSystem::evaluateTradeOffer` haggle `counterOffer` increments to scale proportionally with partial cargo lot sizes and used `std::stable_sort` for deterministic `BADCARGO` alternative recommendations.
- Fixed AI unit-loop index invalidation in `ClassicUnitTactics` when `CombatSystem::resolveCombat` removes embarked passengers at indices `<= attackerUnitIndex` (`CombatResult::removedAtOrBeforeAttacker`).
- Fixed AI naval units stalling on coastal Indian villages during greedy 1-step fallback in `ClassicUnitTactics::executeMoveStep` by skipping intermediate native villages.
- Fixed dragging colonists onto Muskets or Tools warehouse bins in `ColonyScreen::handleWarehouseBinCitizenInteraction` to honor the **Allow Abandoning Fortified Colonies** (`allow_abandon_fortified_colony`) option.
- Fixed `Screen::handleModalDialog` to consume numpad, `Home`, and `End` keys in its fallback path when a text input field is focused.
- Fixed `AssetSetup` BFS discovery (`resolveSourceAssetsDirectory`) to enforce `kMaxVisitedDirs` inside the inner directory loop using non-throwing `directory_iterator::increment(iterEc)`, and isolated `detectInstalledAssetsDirectory` from host Steam roots when custom `extraSteamRoots` are supplied.
- Fixed `SidePanelWidget` long-word wrapping (`wrapPanelTextLines`), bottom-overflow clipping in `renderTileUnitList` for multi-line wrapped `Go To` labels, and `(0,0)` coordinate formatting.
- Fixed `ORDERS -> Go to Port` (`@SAILPORT`) when selecting **Europe** (and Europe-bound trade route sea-lane selection) to route ships to the reachable High Seas (`SeaLane`) tile minimizing total travel turns via `MovementSystem::findBestSeaLaneForEurope`, factoring in naval sailing turns plus transatlantic transit time (including the +2-turn Pacific Ocean malus until **Ferdinand Magellan** joins the Continental Congress, evaluating Atlantic shortcuts even when starting on a Pacific `SeaLane`, and not prematurely departing on an intermediate Pacific `SeaLane`).
- Fixed clicking or activating `(More)` in the colony colonist profession selection dialog (and other chained `ColonyScreen` modal dialogs) closing the dialog instead of opening the outside-colony profession assignment dialog (`SELECT_BARRIER_PROFESSION`) or next page, by routing all `ColonyScreen` dialog replacements/closures through `setActiveDialog()`/`closeActiveDialog()` and retaining the active dialog `shared_ptr` across `handleModalDialog()`.
- Fixed AI land units moving or appearing over water by forbidding intermediate water tiles in `MovementSystem::findPath` for land units, guarding `ClassicUnitTactics::executeMoveStep` and `ClassicNativeController` against stepping land units onto water, removing embarked passengers when a ship is damaged or sunk in `CombatSystem::resolveCombat`, and resolving carrier membership/passenger positions and `transportChain` unlinking against `_aiPlayback.playbackUnits` during AI move playback (`MapViewportWidget` / `GameScreen::applyAIPlaybackMoveUpdate`).
- Fixed foreign AI nations failing to sail their starting ships off the High Seas, disembark their Pioneer/Soldier expeditions, and found colonies on generated maps (`ClassicUnitTactics`): added water-BFS passenger delivery (`findPassengerDeliveryTarget` / `disembarkAllPassengers`) so ships carrying passengers sail to a reachable friendly coastal colony or best coastal colony site and disembark ashore, assigned `kOrderAI5` to Pioneers (and fallback land units when no Colonist/Pioneer is present) when the nation has no colony on the continent, and routed idle empty transports back to Europe (`kOrderAI18`) when dock units are waiting.
- Fixed additional AI logic bugs across `ClassicUnitTactics`, `ClassicEuropeLogistics`, `ClassicColonyGovernor`, `ClassicDiplomacyStrategy`, and `ClassicNativeController`: routed partially loaded AI ships to Europe (`kOrderAI18`) when no other coastal surplus remains and switched `kOrderAI18` to `MovementSystem::findBestSeaLaneForEurope` so ships never stall on unreachable opposite-ocean sea lanes; initialized AI-recruited `HardyPioneer` units in Europe with `100` tools; allowed AI indoor-specialist colonists (and colonists at colony cap or with no valid settlement site) to join existing friendly colonies via `Colony::addUnitToColony`; preserved teacher occupation `18` (instead of invalid `20`/`21`) in `ClassicColonyGovernor::reassignCitizens`; capped native horse breeding at `(activeVillages + 25) * 2` (`OVL12:1816`), applied tangible cargo/building damage on AI colony `@RAIDWREAK` raids, and used `cres.removedAtOrBeforeAttacker` for native field-combat indexing; and allowed foreign colony `@TRADEWITH` offers to draw from AI warehouse stocks `> 100` tons (clamped to `100` tons per hold).

## [0.9.6] - 2026-12-23

### Added
- Made ordinary (`unit_move_speed_ms`, default `500 ms`) and fast piece slide (`unit_fast_move_speed_ms`, default `250 ms`) unit movement animation speeds independently configurable in `ClientConfig` (`viceroy.cfg`) and exposed them in the **Gameplay & Engine Caps** (`@VICEROY_GAMEPLAY`) dialog.
- Added Steam (`libraryfolders.vdf` + Windows/macOS Boxer/Linux native, Flatpak, and Snap roots) and GOG Colonization asset auto-detection (`detectInstalledAssetsDirectory`) to pre-populate the first-run asset setup prompt without requiring Steam APIs.
- Added **Allow Abandoning Fortified Colonies** (`allow_abandon_fortified_colony`, off by default) to the **Gameplay & Engine Caps** (`@VICEROY_GAMEPLAY`) dialog, allowing colonists to leave colonies with a Stockade, Fort, or Fortress and abandon/destroy the colony when population reaches 0.

### Fixed
- Disabled macOS Fullscreen Spaces (`SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES=0`) so desktop fullscreen uses a borderless window without vertical mouse coordinate offsets under `sdl2-compat`/SDL3 or the macOS menu bar sliding down over the top game menu.
- Initialized `DialogRenderer` with actual renderer output dimensions on startup when launching directly into fullscreen.
- Added full numpad arrow (`KP_8/2/4/6/7/9/1/3`) and `Home`/`PageUp`/`End`/`PageDown` support across overworld movement/scrolling (`GameScreen`) and dialog/menu navigation (`Screen::handleModalDialog`, `MainMenuScreen`, `KingAudienceScreen`, `NewGameScreen`, `GameMenu`), while preserving numpad digit entry in focused text inputs.
- Hardened `AssetSetup` (`resolveSourceAssetsDirectory` / `copyRequiredAssets`) with bounded depth-6 BFS subfolder discovery for non-standard Colonization directory layouts, writable-permission handling when overwriting read-only CD-ROM/GOG files, required validation of `COLDIG.BIN` and `GSOUND.COL`, and post-copy validation of all 9 required core files.
- Managed `SDL_StartTextInput()` / `SDL_StopTextInput()` automatically via `Screen::wantsTextInput()` in `ScreenManager`, fixing broken keyboard text entry in colony naming, leader naming, save naming, trade route naming, and other text input dialogs (especially after first-run asset setup and under `sdl2-compat`/SDL3).
- Fixed naval trading with coastal Indian villages by allowing European ships to target adjacent coastal villages in `MovementSystem::canTraverse` (keeping the ship on its adjacent water tile and opening the village trade dialog).
- Replaced placeholder native trading prices in `NativeSystem` with the original village supply/demand, selling (`@TRADE0`/`@TRADE1`), and buying (`@BUY0`/`@BUY1`) pricing formulas (factoring 5×5 local terrain yields, capital bonuses, tribe `armedBraves`/`horseHerds`, difficulty, alarm, and `IndianRelationsData::stock[]` trade saturation).

## [0.9.5] - 2026-12-21

### Added
- Added `macos-15-intel` (`x86_64`) runner to the `.github/workflows/release.yml` macOS matrix so releases build both Apple Silicon (`arm64`) and Intel (`x86_64`) macOS app bundles.

## [0.9.4] - 2026-12-21

### Fixed
- Removed invalid `$<COMPILE_LANGUAGE:CXX>` `filesystem` link library rule in `src/viceroy/CMakeLists.txt` that broke Windows/MSVC CMake generation.
- Fixed Windows MSVC `CVT1100` duplicate manifest resource error by passing `viceroy.manifest` directly to `target_sources` on MSVC instead of embedding a second `RT_MANIFEST` in `viceroy.rc`.
- Resolved MSVC `/W4` narrowing conversion (`C4244`/`C4267`), local shadowing (`C4456`), nameless-struct (`C4201`), and CRT deprecation (`C4996`) warnings across `colonize` and `viceroy`.
- Added missing standard library headers for GCC 13 and MSVC builds (`<cstring>` in `ColonyScreen.cpp`, `<limits>` in `MovementSystem.cpp`, `<array>` in `ClassicNativeController.cpp`, and `<filesystem>` in `src/viewer/src/main.cpp`).
- Resolved GCC 13 compiler warnings and tightened cargo-hold bounds checks across `HallOfFame.cpp`, `GameScreenDialogs.cpp`, `Colony.cpp`, `ColonizopediaScreen.cpp`, `ColonyScreen.cpp`, and `ColonyMiddleSectionWidget.cpp`.
- Updated `scripts/build-appimage.sh` to populate top-level `AppDir/.DirIcon`, provide the `appdata.xml` AppStream alias, and use `LINUXDEPLOY_OUTPUT_VERSION` instead of deprecated `VERSION`.

## [0.9.3] - 2026-12-16

### Added
- Windows release builds use the official prebuilt SDL2 / SDL2_mixer packages (SHA-256 pinned) instead of compiling dependencies with vcpkg. Note: the official SDL2_mixer Windows build has no FluidSynth, so custom SoundFonts are not supported in the prebuilt Windows release (it uses the Windows built-in MIDI synthesizer); they are still honored on Linux and macOS, and on Windows when building from source against an SDL2_mixer with FluidSynth.

### Changed
- Updated documentation and metadata files in regards to the project's copyright.

## [0.9.2] - 2026-12-16

### Added
- GitHub Actions release workflow (`.github/workflows/release.yml`) building a Linux AppImage (Viceroy only), a self-contained macOS `Viceroy.app` (zipped), and a Windows x64 ZIP bundle on every version tag, then publishing them with SHA-256 checksums to a GitHub Release.
- Windows release builds use the official prebuilt SDL2 / SDL2_mixer packages (SHA-256 pinned) instead of compiling dependencies with vcpkg. Note: the official SDL2_mixer Windows build has no FluidSynth, so custom SoundFonts are not supported in the prebuilt Windows release (it uses the Windows built-in MIDI synthesizer); they are still honored on Linux and macOS, and on Windows when building from source against an SDL2_mixer with FluidSynth.
- `scripts/build-appimage.sh` for building the Viceroy Linux AppImage locally (bundles shared libraries via `linuxdeploy` plus their Debian copyright files).
- Original application icons (`SVG`, `PNG`, `ICO`, `ICNS`) and platform metadata for macOS (`Info.plist`), Windows (`viceroy.rc` / `viewer.rc` / High-DPI manifest), and Linux (`.desktop` and AppStream `.metainfo.xml`).
- Release packaging pipeline (`package_release` CMake target + `VICEROY_BUNDLE_RUNTIME_DEPS`) bundling required runtime shared libraries and third-party license texts alongside stripped Release binaries.
- Release helper (`scripts/release.sh`) and tag validation hook (`scripts/hooks/pre-push`) to keep `cmake/GitVersion.cmake` and `CHANGELOG.md` synchronized on releases.
- GNU General Public License v3 (`LICENSE`) for clean-room distribution.
- First-launch SDL2 asset setup prompt (`AssetSetup` / `AssetSetupPrompt`) allowing players to type, paste, browse, or drag-and-drop an existing Colonization installation folder and optionally copy required DOS files into Viceroy's shared user assets directory.
- Reusable cross-platform native OS file and directory picker helper (`NativeFileDialog`) wired into both the first-launch setup prompt and in-game `@type=dir` / `@type=file` configuration dialogs (`...` button and `Ctrl/Cmd+O`).
- CMake installation targets for `viceroy`, `viewer`, built-in `extensions/` (`*.EXT`), and `LICENSE` / `README.md`, plus CPack metadata and `GNUInstallDirs` support.

### Changed
- Removed bundled repo-local `assets/` directory assumptions and personal filesystem paths across code, tests, build files, and documentation; asset resolution now uses `ClientConfig::resolveAssetsPath()` (`--assets`, `VICEROY_ASSETS_PATH`, user `viceroy.cfg`, and shared user data directory).
- Updated `VICEROY_PATHS` and `VICEROY_AUDIO` dialog options in `extensions/GAME.TXT.EXT` to declarative `@type=dir` and `@type=file` fields with SoundFont `.sf2` filtering.

### Removed
- Removed repo-local `copy_assets` build/install rules and non-essential map preview image from `docs/`.

## [0.9.1] - 2026-12-15

### Fixed
- Fixed gameplay playthrough bugs across Sections 1–8 and hardened codebase across three review passes with updated engine documentation.

## [0.9.0] - 2026-12-10

### Added
- Epics 13–14: multi-scale display scaling, windowed sub-screens, `*.EXT` data/UI overlay framework, Viceroy Options (`OptionRegistry` + `ClientConfig`), and native `.VSV` user save format.

## [0.8.1] - 2026-12-07

### Fixed
- Code and documentation audit fixes, data-driven policy cleanup, and compiler warning elimination.

## [0.8.0] - 2026-12-04

### Added
- Completed Epic 12 for 1:1 MS-DOS gameplay parity.

## [0.7.1] - 2026-12-03

### Fixed
- Fixed MS-DOS `.SAV` unit/colony flags, Layer 2 owners, and tile chains.

## [0.7.0] - 2026-12-03

### Added
- Modular map generator, native tribe placement, and authentic Turn-0 setup.

## [0.6.0] - 2026-12-01

### Added
- Epic 8 AI engines, DOS save parity, dynamic maps, and new-game expeditions.

## [0.5.0] - 2026-11-23

### Fixed
- Proper end-of-turn handling and turn progression fixes.

## [0.4.0] - 2026-11-20

### Added
- Water color cycling and additional bug fixes.

## [0.3.0] - 2026-11-17

### Changed
- Version bump to 0.3.0.

## [0.2.0] - 2026-11-09

### Changed
- Initial tagged milestone 0.2.0.
