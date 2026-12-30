#include "screens/KingThroneScreen.h"
#include "AssetManager.h"
#include "PaletteConstants.h"
#include "TextBlit.h"
#include "colonize/Font.h"
#include "colonize/GameData.h"
#include "colonize/TextParser.h"
#include "widgets/Dialog.h"
#include "managers/FontManager.h"
#include "rendering/EntityRenderer.h"
#include "rendering/RenderUtils.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <sstream>

namespace Viceroy {

namespace {

std::string replaceAll(std::string text, const std::string& from, const std::string& to) {
    if (from.empty()) return text;
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

std::vector<std::string> wrapParagraph(const std::string& text,
                                       int maxWidth,
                                       const Colonize::Font* font) {
    std::vector<std::string> result;
    if (text.empty()) {
        return result;
    }

    auto measure = [font](const std::string& s) -> int {
        if (font) {
            return font->calculateStringWidth(s);
        }
        return static_cast<int>(s.size()) * 5;
    };

    std::istringstream iss(text);
    std::string word;
    std::string current;

    while (iss >> word) {
        if (current.empty()) {
            current = word;
        } else {
            const std::string candidate = current + " " + word;
            if (measure(candidate) <= maxWidth) {
                current = candidate;
            } else {
                result.push_back(current);
                current = word;
            }
        }
    }
    if (!current.empty()) {
        result.push_back(current);
    }
    return result;
}

// The scroll's calligraphy is hard to read once enlarged: with smooth letters
// on, it is written with those.
FontType scrollFont() {
#ifdef __amigaos__
    if (amigaSmoothText()) return FontType::Tiny;
#endif
    return FontType::King;
}

} // namespace

std::string KingThroneScreen::getBackgroundPikFilename(KingThroneScene scene) {
    return (scene == KingThroneScene::KingWin) ? "KINGLSS2.PIK" : "KINGLSS1.PIK";
}

std::string KingThroneScreen::getNationBannerFilename(KingThroneScene scene,
                                                      Colonize::Nation nation) {
    const char* prefix = "ENGLND";
    switch (nation) {
        case Colonize::Nation::English: prefix = "ENGLND"; break;
        case Colonize::Nation::French:  prefix = "FRANCE"; break;
        case Colonize::Nation::Spanish: prefix = "SPAIN";  break;
        case Colonize::Nation::Dutch:   prefix = "DUTCH";  break;
        default:                        prefix = "ENGLND"; break;
    }
    const char* suffix = (scene == KingThroneScene::KingWin) ? "2.SS" : "1.SS";
    return std::string(prefix) + suffix;
}

std::string KingThroneScreen::getKingSpriteFilename(KingThroneScene scene) {
    switch (scene) {
        case KingThroneScene::NewGameAudience: return "KING1.SS";
        case KingThroneScene::KingLose:        return "KINGLOSE.SS";
        case KingThroneScene::KingWin:         return "KINGWIN.SS";
    }
    return "KING1.SS";
}

std::string KingThroneScreen::getDialogEntryName(KingThroneScene scene,
                                                 Colonize::Nation nation) {
    switch (scene) {
        case KingThroneScene::NewGameAudience:
            return (nation == Colonize::Nation::Dutch) ? "VICEROY2" : "VICEROY";
        case KingThroneScene::KingLose:
            return "KINGLOSE";
        case KingThroneScene::KingWin:
            return "KINGWIN";
    }
    return "VICEROY";
}

KingThroneScreen::KingThroneScreen(KingThroneScene scene,
                                   Colonize::Nation nation,
                                   std::string motherCountryName,
                                   std::function<void()> onFinished,
                                   bool playSceneMusic)
    : _scene(scene)
    , _nation(nation)
    , _motherCountryName(std::move(motherCountryName))
    , _onFinished(std::move(onFinished))
    , _playSceneMusic(playSceneMusic) {}

std::string KingThroneScreen::resolveMotherCountry() const {
    if (!_motherCountryName.empty()) {
        return _motherCountryName;
    }
    if (getGameData()) {
        if (const auto* country = getGameData()->getCountryByIndex(static_cast<int>(_nation))) {
            if (!country->name.empty()) {
                return country->name;
            }
        }
    }
    return {};
}

void KingThroneScreen::prepareScrollText() {
    _wrappedLines.clear();

    // DOS defaults matching GAME.TXT @VICEROY / @KINGLOSE / @KINGWIN
    switch (_scene) {
        case KingThroneScene::NewGameAudience:
            _textX = 232;
            _textY = 21;
            _textWidth = 78;
            break;
        case KingThroneScene::KingLose:
            _textX = 232;
            _textY = 31;
            _textWidth = 68;
            break;
        case KingThroneScene::KingWin:
            _textX = 202;
            _textY = 125;
            _textWidth = 90;
            break;
    }

    const std::string entryName = getDialogEntryName(_scene, _nation);
    const Colonize::TextEntry* entry = nullptr;
    if (getDialogManager()) {
        entry = getDialogManager()->getEntry(entryName);
    }
    if (!entry) {
        return;
    }

    if (entry->ui.x.has_value()) _textX = *entry->ui.x;
    if (entry->ui.y.has_value()) _textY = *entry->ui.y;
    if (entry->ui.width.has_value()) _textWidth = *entry->ui.width;

    const std::string country = resolveMotherCountry();
    const Colonize::Font* font = _fontManager ? _fontManager->getFont(scrollFont()) : nullptr;

    std::string paragraphBuf;
    auto flushParagraph = [&]() {
        if (paragraphBuf.empty()) return;
        auto lines = wrapParagraph(paragraphBuf, _textWidth, font);
        for (auto& l : lines) {
            _wrappedLines.push_back({std::move(l), false});
        }
        paragraphBuf.clear();
    };

    for (const auto& line : entry->lines) {
        std::string plain = line.getPlainText();
        plain = replaceAll(plain, "%COUNTRY", country);
        plain = replaceAll(plain, "%STRING0", country);

        if (line.centered || line.newParagraph) {
            flushParagraph();
            if (plain.empty()) {
                // Blank spacer line (^ on its own)
                _wrappedLines.push_back({"", true});
            } else {
                auto wrapped = wrapParagraph(plain, _textWidth, font);
                for (auto& l : wrapped) {
                    _wrappedLines.push_back({std::move(l), true});
                }
            }
        } else if (plain.empty()) {
            flushParagraph();
            _wrappedLines.push_back({"", false});
        } else {
            if (!paragraphBuf.empty()) {
                paragraphBuf += ' ';
            }
            paragraphBuf += plain;
        }
    }
    flushParagraph();
}

void KingThroneScreen::onEnter() {
    _isDismissed = false;
    _fadePhase = FadePhase::FadingIn;
    _fadeTimer = 0.0f;
    _startedMusic = false;

    prepareScrollText();

    if (_playSceneMusic) {
        switch (_scene) {
            case KingThroneScene::NewGameAudience:
                // Exact DOS behavior (0x74b67: push 0x3e; call play_music)
                playEventMusic(MusicTrack::KingAudience);
                _startedMusic = true;
                break;
            case KingThroneScene::KingLose:
                playEventMusic(MusicTrack::VictoryCelebration);
                _startedMusic = true;
                break;
            case KingThroneScene::KingWin:
                playEventMusic(MusicTrack::DefeatLoss);
                _startedMusic = true;
                break;
        }
    }
}

void KingThroneScreen::onExit() {
    if (_startedMusic) {
        stopMusic();
        _startedMusic = false;
    }
}

void KingThroneScreen::beginDismiss() {
    if (_isDismissed || _fadePhase == FadePhase::FadingOut) {
        return;
    }
    _fadePhase = FadePhase::FadingOut;
    _fadeTimer = 0.0f;
}

void KingThroneScreen::completeDismiss() {
    if (_isDismissed) {
        return;
    }
    _isDismissed = true;
    auto cb = std::move(_onFinished);
    if (getScreenManager()) {
        getScreenManager()->popScreen();
    }
    if (cb) {
        cb();
    }
}

ScreenResult KingThroneScreen::handleEvent(const SDL_Event& event) {
    if (_isDismissed) {
        return ScreenResult::Continue;
    }

    bool dismiss = false;
    if (event.type == SDL_KEYDOWN) {
        const SDL_Keycode sym = event.key.keysym.sym;
        if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER ||
            sym == SDLK_SPACE || sym == SDLK_ESCAPE) {
            dismiss = true;
        }
    } else if (event.type == SDL_MOUSEBUTTONDOWN &&
               (event.button.button == SDL_BUTTON_LEFT ||
                event.button.button == SDL_BUTTON_RIGHT)) {
        dismiss = true;
    }

    if (dismiss) {
        if (_fadePhase == FadePhase::FadingIn) {
            // Snap fade-in complete on first input or dismiss immediately
            _fadePhase = FadePhase::Visible;
            _fadeTimer = kFadeInDuration;
        } else {
            beginDismiss();
        }
    }

    return ScreenResult::Continue;
}

ScreenResult KingThroneScreen::update(float deltaTime) {
    if (_isDismissed) {
        return ScreenResult::Continue;
    }

    if (_fadePhase == FadePhase::FadingIn) {
        _fadeTimer += deltaTime;
        if (_fadeTimer >= kFadeInDuration) {
            _fadeTimer = kFadeInDuration;
            _fadePhase = FadePhase::Visible;
        }
    } else if (_fadePhase == FadePhase::FadingOut) {
        _fadeTimer += deltaTime;
        if (_fadeTimer >= kFadeOutDuration) {
            completeDismiss();
        }
    }

    return ScreenResult::Continue;
}

void KingThroneScreen::render(SDL_Renderer* renderer) {
    assert(renderer != nullptr && "KingThroneScreen::render called with null renderer");
    setRenderer(renderer);

    int screenW = 640;
    int screenH = 400;
    SDL_GetRendererOutputSize(renderer, &screenW, &screenH);

    // Fill letterbox margins with palette black
    const SDL_Color black = getColor(PaletteIndex::Black);
    SDL_SetRenderDrawColor(renderer, black.r, black.g, black.b, 255);
    SDL_RenderClear(renderer);

    const float scaleX = static_cast<float>(screenW) / 320.0f;
    const float scaleY = static_cast<float>(screenH) / 200.0f;
    const float scale = std::min(scaleX, scaleY);
    const int viewW = static_cast<int>(std::lround(320.0f * scale));
    const int viewH = static_cast<int>(std::lround(200.0f * scale));
    const int originX = (screenW - viewW) / 2;
    const int originY = (screenH - viewH) / 2;

    if (!_assetManager) {
        return;
    }

    // 1. Background throne room (KINGLSS1.PIK or KINGLSS2.PIK)
    if (auto bg = _assetManager->loadPicture(getBackgroundPikFilename(_scene))) {
        if (bg->texture) {
            SDL_Rect dst{originX, originY, viewW, viewH};
            SDL_RenderCopy(renderer, bg->texture, nullptr, &dst);
        }
    }

    auto drawAnchoredSprite = [&](const std::string& sheetName) -> std::shared_ptr<const CachedSpriteSheet> {
        auto sheet = _assetManager->loadSpriteSheet(sheetName);
        if (!sheet || sheet->getSpriteCount() == 0 || !sheet->data) {
            return sheet;
        }
        SDL_Texture* tex = sheet->getSprite(0);
        if (!tex) {
            return sheet;
        }
        const auto& sp = sheet->data->getSprite(0);
        // Exact DOS MADS anchor placement (VICEROY.EXE 0x74b36..0x74b47 / 0x74ba8..0x74bb9)
        const int vx = sp.getAnchorX() - static_cast<int>(sp.getWidth()) / 2;
        const int vy = sp.getAnchorY() - static_cast<int>(sp.getHeight());
        SDL_Rect dst{
            originX + static_cast<int>(std::lround(vx * scale)),
            originY + static_cast<int>(std::lround(vy * scale)),
            static_cast<int>(std::lround(sp.getWidth() * scale)),
            static_cast<int>(std::lround(sp.getHeight() * scale))
        };
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
        return sheet;
    };

    // 2. Nation-specific royal tapestry banner ({ENGLND,FRANCE,SPAIN,DUTCH}{1,2}.SS)
    auto bannerSheet = drawAnchoredSprite(getNationBannerFilename(_scene, _nation));

    // 3. King pose overlay (KING1.SS, KINGLOSE.SS, or KINGWIN.SS)
    auto kingSheet = drawAnchoredSprite(getKingSpriteFilename(_scene));

    // 4. Parchment scroll text in FONTKING.FF using embedded PIK/SS palette colors (0xF2 / 0x2F)
    if (!_wrappedLines.empty() && _fontManager) {
        const Colonize::Palette* scenePal = nullptr;
        if (kingSheet && kingSheet->data && kingSheet->data->hasPalette()) {
            scenePal = &kingSheet->data->getPalette();
        } else if (bannerSheet && bannerSheet->data && bannerSheet->data->hasPalette()) {
            scenePal = &bannerSheet->data->getPalette();
        }

        SDL_Color inkColor = getColor(PaletteIndex::BrownSelection);
        SDL_Color highlightColor = getColor(PaletteIndex::BrownBorder);
        if (scenePal) {
            // In DOS 0x74c42..0x74c53: [0x1f18]=0xF2 (warm sepia), [0x1f1e]=0x2F (royal crimson)
            inkColor = EntityRenderer::getPaletteColor(scenePal, kKingFontColor2Index);
            highlightColor = EntityRenderer::getPaletteColor(scenePal, kKingFontColor1Index);
        }

        const Colonize::Font* font = _fontManager->getFont(FontType::King);
        const FontType type = scrollFont();
        const int lineHeight = font ? std::max(7, font->getMaxHeight() + 1) : 8;
        int curY = _textY;

        for (const auto& line : _wrappedLines) {
            if (!line.text.empty()) {
                const int drawX = line.centered ? (_textX + _textWidth / 2) : _textX;
                const TextAlign align = line.centered ? TextAlign::Center : TextAlign::Left;
                Viceroy::drawText(renderer,
                                  _fontManager.get(),
                                  _textCache.get(),
                                  line.text,
                                  originX + static_cast<int>(std::lround(drawX * scale)),
                                  originY + static_cast<int>(std::lround(curY * scale)),
                                  inkColor,
                                  type,
                                  align,
                                  scale,
                                  scale,
                                  highlightColor,
                                  inkColor);
            }
            curY += lineHeight;
        }
    }

    // 5. Fade-in / fade-out black veil matching DOS 0x3b6 / 0xe2 transitions
    float blackAlpha = 0.0f;
    if (_fadePhase == FadePhase::FadingIn) {
        blackAlpha = 1.0f - std::clamp(_fadeTimer / kFadeInDuration, 0.0f, 1.0f);
    } else if (_fadePhase == FadePhase::FadingOut) {
        blackAlpha = std::clamp(_fadeTimer / kFadeOutDuration, 0.0f, 1.0f);
    }

    if (blackAlpha > 0.001f) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, black.r, black.g, black.b,
                               static_cast<Uint8>(std::lround(blackAlpha * 255.0f)));
        SDL_Rect fullRect{originX, originY, viewW, viewH};
        SDL_RenderFillRect(renderer, &fullRect);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    }
}

} // namespace Viceroy
