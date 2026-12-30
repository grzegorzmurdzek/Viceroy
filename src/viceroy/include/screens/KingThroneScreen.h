#pragma once

#include "Screen.h"
#include "colonize/SaveGame.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Viceroy {

/**
 * Full-screen MS-DOS King's Throne Room scenes (VICEROY.EXE 0x74a6e).
 *
 * Composites:
 *  1. KINGLSS1.PIK or KINGLSS2.PIK (320x200 throne room + parchment scroll)
 *  2. Nation-specific royal banner ({ENGLND,FRANCE,SPAIN,DUTCH}{1,2}.SS)
 *  3. King pose sprite (KING1.SS, KINGLOSE.SS, or KINGWIN.SS)
 *  4. Borderless FONTKING.FF parchment text from GAME.TXT (@VICEROY/@VICEROY2,
 *     @KINGLOSE, or @KINGWIN) using exact PIK palette indices 0xF2 / 0x2F.
 */
enum class KingThroneScene {
    NewGameAudience, // KINGLSS1.PIK + <NATION>1.SS + KING1.SS    + @VICEROY / @VICEROY2
    KingLose,        // KINGLSS1.PIK + <NATION>1.SS + KINGLOSE.SS + @KINGLOSE (player won)
    KingWin          // KINGLSS2.PIK + <NATION>2.SS + KINGWIN.SS  + @KINGWIN  (player lost)
};

class KingThroneScreen : public Screen {
public:
    // Exact DOS FONTKING.FF palette indices in KINGLSS1/2.PIK (VICEROY.EXE 0x74c42..0x74c53)
    static constexpr uint8_t kKingFontColor1Index = 0xF2; // 242: sepia brown ink/shadow
    static constexpr uint8_t kKingFontColor2Index = 0x2F; // 47: royal crimson highlight/ink

    KingThroneScreen(KingThroneScene scene,
                     Colonize::Nation nation,
                     std::string motherCountryName = {},
                     std::function<void()> onFinished = nullptr,
                     bool playSceneMusic = true);

    void onEnter() override;
    void onExit() override;
    ScreenResult handleEvent(const SDL_Event& event) override;
    ScreenResult update(float deltaTime) override;
    void render(SDL_Renderer* renderer) override;
    // every frame while fading, then still like any other screen
    uint64_t animationStamp() override {
        return _fadePhase == FadePhase::Visible ? Screen::animationStamp() : 0;
    }

    // Asset resolution helpers (exposed for unit testing)
    static std::string getBackgroundPikFilename(KingThroneScene scene);
    static std::string getNationBannerFilename(KingThroneScene scene, Colonize::Nation nation);
    static std::string getKingSpriteFilename(KingThroneScene scene);
    static std::string getDialogEntryName(KingThroneScene scene, Colonize::Nation nation);

private:
    struct WrappedLine {
        std::string text;
        bool centered = false;
    };

    enum class FadePhase {
        FadingIn,
        Visible,
        FadingOut
    };

    void prepareScrollText();
    void beginDismiss();
    void completeDismiss();
    std::string resolveMotherCountry() const;

    KingThroneScene _scene;
    Colonize::Nation _nation;
    std::string _motherCountryName;
    std::function<void()> _onFinished;
    bool _playSceneMusic = true;
    bool _startedMusic = false;
    bool _isDismissed = false;

    FadePhase _fadePhase = FadePhase::FadingIn;
    float _fadeTimer = 0.0f;
    static constexpr float kFadeInDuration = 0.35f;
    static constexpr float kFadeOutDuration = 0.25f;

    int _textX = 232;
    int _textY = 21;
    int _textWidth = 78;
    std::vector<WrappedLine> _wrappedLines;
};

} // namespace Viceroy
