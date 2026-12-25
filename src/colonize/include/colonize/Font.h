#pragma once
#include <vector>
#include <cstdint>
#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include "MadsPack.h"

namespace Colonize {

struct RGBA {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 0;
};

struct RenderedTextLine {
    size_t startIndex = 0;
    size_t length = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    int advanceWidth = 0;
};

struct RenderedText {
    std::vector<RGBA> pixels;
    int width = 0;
    int height = 0;
    int advanceWidth = 0;
    int lineHeight = 0;
    int pixelScale = 1; // pixels holds width*pixelScale x height*pixelScale
    std::vector<RenderedTextLine> lines;
};

struct TextRenderOptions {
    RGBA textColor{255, 255, 255, 255};
    RGBA highlightColor{255, 255, 255, 255};
    RGBA shadowColor{0, 0, 0, 255};
    std::optional<int> maxWidth;
    bool wrap = false;
    int spaceWidth = 0;
    // Above 1: smooth letters at this many pixels per font pixel. The layout
    // stays that of the original font.
    int smoothScale = 1;
};

class Font {
public:
    static constexpr size_t MAX_CHARS = 128;
    static constexpr std::array<uint8_t, 4> FONT_COLORS = {0xFF, 0x0F, 0x07, 0x08};

    explicit Font(const MadsPack& madsPack);

    // Accessors
    uint8_t getMaxHeight() const { return _maxHeight; }
    uint8_t getMaxWidth() const { return _maxWidth; }
    uint8_t getCharWidth(char c) const { return _charWidths[c & 0x7F]; }
    
    // Get the pixel width for a character (may be larger than charWidth due to encoding)
    int getCharPixelWidth(char c) const {
        int charWidth = _charWidths[c & 0x7F];
        if (charWidth == 0) return 0;
        return calculateBpp(charWidth) * 4;
    }
    
    // Get the pixel data for a specific character (cached)
    const std::vector<uint8_t>& getCharacterPixels(char c) const;

    // Render a string into an RGBA bitmap with optional wrapping.
    RenderedText renderText(const std::string& text, const TextRenderOptions& options) const;

    // Measure the advance width of a string without rendering.
    int measureTextWidth(const std::string& text, int spaceWidth = 0) const;
    
    // Helper to calculate string width with given spacing
    int calculateStringWidth(const std::string& text, int spaceWidth = 0) const;
    
    // Calculate bytes per pixel row for a given character width
    static int calculateBpp(int charWidth);

private:
    std::vector<uint8_t> decodeCharacter(char c, size_t& dataOffset) const;

    // one letter of a word, at its place in the original layout
    struct SmoothLetter {
        int code = 0;            // the shape drawn
        int left = 0, right = 0; // ink of the original letter, in font pixels
        bool shadowed = false;
        bool bar = false;        // I, l, !: its width is its stroke, never scaled
        int width = 0;           // in smooth pixels
    };
    void drawSmoothLine(RenderedText& out, const std::string& line, int y, int spaceWidth,
                        const TextRenderOptions& options) const;
    void drawSmoothWord(RenderedText& out, std::vector<SmoothLetter>& word, int y,
                        const TextRenderOptions& options) const;
    void drawSmoothGlyph(RenderedText& out, const SmoothLetter& letter, int left, int y,
                         const TextRenderOptions& options) const;

    uint8_t _maxHeight;
    uint8_t _maxWidth;
    bool _smoothable = false; // false for fonts drawn mostly in the shadow colour
    // rows of the original font, and one width factor for all smooth letters
    void measureSmooth();
    int _baseline = 0;  // first row below the capitals
    int _capRows = 0;   // height of H
    int _xRows = 0;     // height of x
    bool _capitalsOnly = false;
    float _widen = 1.0f; // master width factor relative to the cap height scale
    int _shadowX = 1, _shadowY = 0; // one shadow direction for every smooth letter
    std::array<uint8_t, MAX_CHARS> _charWidths;
    std::array<uint32_t, MAX_CHARS> _charOffsets;
    std::vector<uint8_t> _charData;
    std::array<std::vector<uint8_t>, MAX_CHARS> _cachedGlyphs;
    mutable std::unordered_map<int, std::vector<uint8_t>> _smoothGlyphs; // coverage by (width, scale, char)
};

} // namespace Colonize