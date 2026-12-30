#pragma once

#include "AIStrategies.h"

namespace Viceroy::AI {

/**
 * MS-DOS OVL15 European diplomacy evaluator, interactive audience handler,
 * scout/merchant colony entry resolver, and macro-events (OVL04:5896 King's
 * foreign wars, OVL06:0d3c Spanish Succession, OVL03:1e64 AI Independence).
 */
class ClassicDiplomacyStrategy final : public IEuropeanDiplomacyStrategy {
public:
    void evaluateTurnDiplomacy(
        AIContext& ctx,
        int nation,
        const IEuropeanPersonality& personality
    ) override;

    void evaluateMacroEvents(AIContext& ctx) override;

    void initiateEuropeanAudience(
        AIContext& ctx,
        int aiNation,
        int humanNation,
        const IEuropeanPersonality& personality
    ) override;

    void resolveScoutColonyEntry(
        AIContext& ctx,
        int unitIndex,
        int colonyIndex
    ) override;

    void resolveMerchantColonyEntry(
        AIContext& ctx,
        int unitIndex,
        int colonyIndex
    ) override;

    bool checkFirstContact(
        AIContext& ctx,
        int aiNation,
        int humanNation,
        const IEuropeanPersonality& personality
    ) override;

    /**
     * Ensures SaveGameHeader::kingRefNation points to a dedicated Withdrawn
     * European nation slot (never sharing a slot with an active AI rival).
     * If no Withdrawn slot exists and >= 2 active AI powers remain, runs the
     * War of the Spanish Succession transfer (OVL06:0d3c) and optionally fills
     * outPrompt with the @SUCCESSION announcement.
     * @return true if a Spanish Succession transfer was executed.
     */
    static bool ensureKingRefNationSlot(
        GameState& state,
        const Colonize::GameData& gameData,
        AIDiplomacyPrompt* outPrompt = nullptr,
        bool requireThresholds = false
    );

private:
    void evaluateAIvsAIDiplomacyTick(AIContext& ctx);
    void evaluateSpanishSuccession(AIContext& ctx) const;
    void evaluateAIDeclarationOfIndependence(AIContext& ctx, int aiNation) const;
    void evaluateKingsForeignWars(AIContext& ctx) const;
};

} // namespace Viceroy::AI
