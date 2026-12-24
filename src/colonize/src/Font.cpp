#include "colonize/Font.h"
#include "colonize/utils.h"
#include "SmoothGlyphs.h"
#include <stdexcept>
#include <cstring>
#include <cctype>
#include <cmath>
#include <algorithm>

namespace Colonize {

namespace {

struct WrappedLine {
    std::string text;
    size_t startIndex = 0;
    size_t length = 0;
    int width = 0;
};

RGBA transparentPixel() {
    return RGBA{0, 0, 0, 0};
}

int spaceWidthFor(const Font& font, const TextRenderOptions& options) {
    if (options.spaceWidth > 0) {
        return options.spaceWidth;
    }
    int fontSpace = font.getCharWidth(' ');
    return fontSpace > 0 ? fontSpace : 4;
}

int measureWidth(const Font& font, const std::string& text, int spaceWidth) {
    if (spaceWidth <= 0) {
        int fontSpace = font.getCharWidth(' ');
        spaceWidth = fontSpace > 0 ? fontSpace : 4;
    }
    int width = 0;
    for (char c : text) {
        if (c == ' ') {
            width += spaceWidth;
            continue;
        }
        width += font.getCharWidth(c);
    }
    return width;
}

int measureRenderedWidth(const Font& font, const std::string& text, int spaceWidth) {
    if (spaceWidth <= 0) {
        int fontSpace = font.getCharWidth(' ');
        spaceWidth = fontSpace > 0 ? fontSpace : 4;
    }
    int currentX = 0;
    int maxExtent = 0;

    for (char c : text) {
        if (c == ' ') {
            currentX += spaceWidth;
            continue;
        }

        int charWidth = font.getCharWidth(c);
        int pixelWidth = font.getCharPixelWidth(c);

        if (pixelWidth > 0) {
            maxExtent = std::max(maxExtent, currentX + pixelWidth);
        }

        currentX += charWidth;
    }

    return maxExtent;
}

std::vector<WrappedLine> wrapParagraph(const Font& font, const std::string& paragraph,
                                       size_t paragraphStart, int maxWidth, int spaceWidth) {
    std::vector<WrappedLine> lines;
    if (paragraph.empty()) {
        lines.push_back(WrappedLine{"", paragraphStart, 0, 0});
        return lines;
    }

    size_t index = 0;
    while (index < paragraph.size()) {
        while (index < paragraph.size() && paragraph[index] == ' ') {
            ++index;
        }
        if (index >= paragraph.size()) {
            break;
        }

        size_t lineStart = index;
        size_t lineEnd = index;
        int lineWidth = 0;
        bool consumedWord = false;

        while (index < paragraph.size()) {
            while (index < paragraph.size() && paragraph[index] == ' ') {
                ++index;
            }
            if (index >= paragraph.size()) {
                break;
            }

            size_t wordStart = index;
            while (index < paragraph.size() && paragraph[index] != ' ') {
                ++index;
            }

            std::string candidate = paragraph.substr(lineStart, lineEnd - lineStart);
            if (!candidate.empty()) {
                candidate += ' ';
            }
            candidate += paragraph.substr(wordStart, index - wordStart);

            int candidateWidth = measureWidth(font, candidate, spaceWidth);
            if (consumedWord && candidateWidth > maxWidth) {
                index = wordStart;
                break;
            }

            lineEnd = index;
            lineWidth = candidateWidth;
            consumedWord = true;

            if (candidateWidth > maxWidth) {
                break;
            }
        }

        if (!consumedWord) {
            break;
        }

        std::string lineText = paragraph.substr(lineStart, lineEnd - lineStart);
        lines.push_back(WrappedLine{lineText, paragraphStart + lineStart, lineText.size(), lineWidth});

        while (index < paragraph.size() && paragraph[index] == ' ') {
            ++index;
        }
    }

    if (lines.empty()) {
        lines.push_back(WrappedLine{"", paragraphStart, 0, 0});
    }

    return lines;
}

std::vector<WrappedLine> layoutLines(const Font& font, const std::string& text,
                                     const TextRenderOptions& options) {
    std::vector<WrappedLine> lines;
    const int spaceWidth = spaceWidthFor(font, options);

    size_t paragraphStart = 0;
    while (paragraphStart <= text.size()) {
        size_t paragraphEnd = text.find('\n', paragraphStart);
        if (paragraphEnd == std::string::npos) {
            paragraphEnd = text.size();
        }

        std::string paragraph = text.substr(paragraphStart, paragraphEnd - paragraphStart);
        if (options.wrap && options.maxWidth.has_value() && options.maxWidth.value() > 0) {
            auto wrapped = wrapParagraph(font, paragraph, paragraphStart, options.maxWidth.value(), spaceWidth);
            lines.insert(lines.end(), wrapped.begin(), wrapped.end());
        } else {
            lines.push_back(WrappedLine{
                paragraph,
                paragraphStart,
                paragraph.size(),
                measureWidth(font, paragraph, spaceWidth)
            });
        }

        if (paragraphEnd == text.size()) {
            break;
        }
        paragraphStart = paragraphEnd + 1;
        if (paragraphStart == text.size()) {
            lines.push_back(WrappedLine{"", paragraphStart, 0, 0});
            break;
        }
    }

    if (lines.empty()) {
        lines.push_back(WrappedLine{"", 0, 0, 0});
    }

    return lines;
}

} // namespace

Font::Font(const MadsPack& madsPack) {
    if (madsPack.getCount() < 1) {
        throw std::runtime_error("Invalid font format: insufficient entries");
    }

    const auto& fontData = madsPack.getItem(0)._data;
    if (fontData.size() < 386) {
        throw std::runtime_error("Invalid font format: header too short");
    }
    
    // Read max dimensions
    _maxHeight = fontData[0];
    _maxWidth = fontData[1];

    // Read character widths
    // File has 128 bytes of width data at offset 2
    // Character widths are shifted: char N uses width at file position 2+(N-1)
    // So _charWidths[1] = file[2], _charWidths[2] = file[3], etc.
    _charWidths[0] = 0;
    std::memcpy(_charWidths.data() + 1, fontData.data() + 2, 127);

    constexpr uint32_t startOffset = 386;
    uint32_t fontDataSize = (fontData.size() >= startOffset) 
        ? static_cast<uint32_t>(fontData.size() - startOffset) : 0;

    // Read character offsets
    // So _charOffsets[1] = file[2+128+0], _charOffsets[2] = file[2+128+2], etc.
    _charOffsets[0] = 0;
    for (size_t i = 1; i < 128; ++i) {
        uint16_t val = ReadLE<uint16_t>(fontData.data() + (2 + 128 + (i - 1) * 2));
        _charOffsets[i] = (val >= startOffset) ? (val - startOffset) : 0;
    }

    // Store character data
    _charData.resize(fontDataSize);
    if (fontDataSize > 0) {
        std::memcpy(_charData.data(), fontData.data() + startOffset, fontDataSize);
    }

    // Pre-decode all glyphs into _cachedGlyphs
    for (size_t i = 0; i < MAX_CHARS; ++i) {
        if (_charWidths[i] > 0) {
            size_t dataOffset = _charOffsets[i];
            _cachedGlyphs[i] = decodeCharacter(static_cast<char>(i), dataOffset);
        }
    }

    size_t text = 0, shadow = 0;
    for (const auto& glyph : _cachedGlyphs) {
        for (const uint8_t value : glyph) {
            text += value == 0x0F;
            shadow += value == 0x08;
        }
    }
    _smoothable = text > shadow;
    if (_smoothable) measureSmooth();
}

int Font::calculateBpp(int charWidth) {
    if (charWidth > 12) return 4;
    if (charWidth > 8)  return 3;
    if (charWidth > 4)  return 2;
    return 1;
}

const std::vector<uint8_t>& Font::getCharacterPixels(char c) const {
    static const std::vector<uint8_t> empty;
    uint8_t theChar = static_cast<uint8_t>(c) & 0x7F;
    if (theChar >= MAX_CHARS || _charWidths[theChar] == 0) {
        return empty;
    }
    return _cachedGlyphs[theChar];
}

RenderedText Font::renderText(const std::string& text, const TextRenderOptions& options) const {
    RenderedText rendered;
    rendered.lineHeight = _maxHeight;

    auto lines = layoutLines(*this, text, options);
    rendered.lines.reserve(lines.size());
    const int spaceWidth = spaceWidthFor(*this, options);

    int maxWidth = 0;
    int maxAdvanceWidth = 0;
    for (size_t lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
        const WrappedLine& line = lines[lineIndex];
        int renderedLineWidth = measureRenderedWidth(*this, line.text, spaceWidth);
        maxWidth = std::max(maxWidth, renderedLineWidth);
        maxAdvanceWidth = std::max(maxAdvanceWidth, line.width);
        rendered.lines.push_back(RenderedTextLine{
            line.startIndex,
            line.length,
            static_cast<int>(lineIndex) * _maxHeight,
            renderedLineWidth,
            _maxHeight,
            line.width
        });
    }

    rendered.width = maxWidth;
    rendered.height = static_cast<int>(lines.size()) * _maxHeight;
    rendered.advanceWidth = maxAdvanceWidth;

    if (rendered.width <= 0 || rendered.height <= 0) {
        return rendered;
    }

    const int smooth = _smoothable ? std::max(1, options.smoothScale) : 1;
    rendered.pixelScale = smooth;
    rendered.pixels.assign(static_cast<size_t>(rendered.width) * rendered.height * smooth * smooth,
                           transparentPixel());

    for (size_t lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
        const WrappedLine& line = lines[lineIndex];
        int currentX = 0;
        int currentY = static_cast<int>(lineIndex) * _maxHeight;

        for (char c : line.text) {
            if (c == ' ') {
                currentX += spaceWidth;
                continue;
            }

            const auto& glyphPixels = getCharacterPixels(c);
            if (glyphPixels.empty()) {
                currentX += getCharWidth(c);
                continue;
            }

            int pixelWidth = getCharPixelWidth(c);
            int charWidth = getCharWidth(c);
            if (pixelWidth == 0 || charWidth == 0) {
                continue;
            }

            if (smooth > 1) {
                drawSmoothGlyph(rendered, c, currentX, currentY, options);
                currentX += charWidth;
                continue;
            }

            for (int row = 0; row < _maxHeight; ++row) {
                for (int col = 0; col < pixelWidth; ++col) {
                    size_t srcIndex = static_cast<size_t>(row) * pixelWidth + col;
                    if (srcIndex >= glyphPixels.size()) {
                        break;
                    }

                    int destX = currentX + col;
                    int destY = currentY + row;
                    if (destX < 0 || destX >= rendered.width || destY < 0 || destY >= rendered.height) {
                        continue;
                    }

                    RGBA pixel;
                    switch (glyphPixels[srcIndex]) {
                        case 0xFF:
                        case 0x00:
                            pixel = transparentPixel();
                            break;
                        case 0x0F:
                            pixel = options.textColor;
                            break;
                        case 0x07:
                            pixel = options.highlightColor;
                            break;
                        case 0x08:
                            pixel = options.shadowColor;
                            break;
                        default:
                            pixel = options.textColor;
                            break;
                    }

                    if (pixel.a == 0) {
                        continue;
                    }

                    rendered.pixels[static_cast<size_t>(destY) * rendered.width + destX] = pixel;
                }
            }

            currentX += charWidth;
        }
    }

    return rendered;
}

namespace {
struct Ink { int minX = 999, maxX = -1, minY = 999, maxY = -1, shadowX = 999, shadowY = 999; };
Ink inkOf(const std::vector<uint8_t>& glyph, int width) {
    Ink ink;
    for (size_t i = 0; width > 0 && i < glyph.size(); ++i) {
        const int col = static_cast<int>(i % width), row = static_cast<int>(i / width);
        if (glyph[i] == 0x08) {
            ink.shadowX = std::min(ink.shadowX, col);
            ink.shadowY = std::min(ink.shadowY, row);
        } else if (glyph[i] != 0xFF && glyph[i] != 0x00) {
            ink.minX = std::min(ink.minX, col);
            ink.maxX = std::max(ink.maxX, col);
            ink.minY = std::min(ink.minY, row);
            ink.maxY = std::max(ink.maxY, row);
        }
    }
    return ink;
}
} // namespace

void Font::measureSmooth() {
    const Ink capital = inkOf(getCharacterPixels('H'), getCharPixelWidth('H'));
    const Ink small = inkOf(getCharacterPixels('x'), getCharPixelWidth('x'));
    if (capital.maxY < 0) {
        _smoothable = false;
        return;
    }
    _baseline = capital.maxY + 1;
    _capRows = _baseline - capital.minY;
    _xRows = small.maxY < 0 ? _capRows : _baseline - small.minY;

    // some fonts draw their small letters as capitals
    const Ink a = inkOf(getCharacterPixels('a'), getCharPixelWidth('a'));
    _capitalsOnly = a.maxY >= 0 && _baseline - a.minY >= _capRows;

    // one factor for the whole font keeps the stroke weight even
    const auto& h = SmoothGlyphs::kMasters['H' - SmoothGlyphs::kFirst];
    std::vector<float> factors;
    for (const char c : std::string("abcdeghknopqsuvxyzABCDEGHKNOPRSUVXYZ")) {
        const Ink ink = inkOf(getCharacterPixels(c), getCharPixelWidth(c));
        if (ink.maxX < 0) continue;
        const char shape = _capitalsOnly ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        const auto& m = SmoothGlyphs::kMasters[shape - SmoothGlyphs::kFirst];
        const float natural = static_cast<float>(m.width) * _capRows / h.height;
        factors.push_back((ink.maxX - ink.minX + 1) / natural);
    }
    if (!factors.empty()) {
        std::nth_element(factors.begin(), factors.begin() + factors.size() / 2, factors.end());
        _widen = factors[factors.size() / 2];
    }
}

// Every smooth letter uses the same vertical scale, baseline and x-height, and
// the same width factor; the original letter only says where it goes.
void Font::drawSmoothGlyph(RenderedText& out, char c, int x, int y,
                           const TextRenderOptions& options) const {
    const auto& glyph = getCharacterPixels(c);
    const int pixelWidth = getCharPixelWidth(c);
    const int scale = out.pixelScale;
    const int code = static_cast<unsigned char>(c);
    const Ink ink = inkOf(glyph, pixelWidth);
    if (ink.maxX < 0 || code < SmoothGlyphs::kFirst || code > SmoothGlyphs::kLast) return;

    const int shape = _capitalsOnly ? std::toupper(code) : code;
    const auto& master = SmoothGlyphs::kMasters[shape - SmoothGlyphs::kFirst];
    const auto& h = SmoothGlyphs::kMasters['H' - SmoothGlyphs::kFirst];
    const auto& small = SmoothGlyphs::kMasters['x' - SmoothGlyphs::kFirst];
    // rows above the baseline: up to the x-height and above it scale separately
    auto rows = [&](int above) {
        const float x = static_cast<float>(small.above), cap = static_cast<float>(h.above);
        const float value = above <= x
            ? above * _xRows / x
            : _xRows + (above - x) * (_capRows - _xRows) / (cap - x);
        return static_cast<int>(std::lround((_baseline - value) * scale));
    };
    const int top = rows(master.above);
    const int boxH = std::max(1, rows(master.above - master.height) - top);
    const float unit = static_cast<float>(_capRows * scale) / h.height;
    // never wider than the room the original letter has
    const int room = std::max(1, static_cast<int>(getCharWidth(c))) * scale;
    // stay close to the original letter's width, so that spacing remains even
    const int inked = (ink.maxX - ink.minX + 1) * scale;
    const int natural = static_cast<int>(std::lround(master.width * unit * _widen));
    // shadowed fonts have a column to spare: without it they look thin and loose
    const int target = inked + (ink.shadowX < pixelWidth ? scale * 2 / 3 : 0);
    int boxW = std::clamp(natural, target * 9 / 10, target * 11 / 10);
    if (master.width * 3 < master.height) {
        boxW = std::min(boxW, std::max(scale, natural)); // I, l: a bar, not a block
    }
    boxW = std::clamp(boxW, 1, room);

    auto& coverage = _smoothGlyphs[scale * 256 + code];
    if (coverage.empty()) {
        coverage.assign(static_cast<size_t>(boxW) * boxH, 0);
        const uint8_t* src = SmoothGlyphs::kPixels + master.offset;
        // box filter from the master glyph
        for (int row = 0; row < boxH; ++row) {
            const int y0 = row * master.height / boxH;
            const int y1 = std::max(y0 + 1, (row + 1) * master.height / boxH);
            for (int col = 0; col < boxW; ++col) {
                const int x0 = col * master.width / boxW;
                const int x1 = std::max(x0 + 1, (col + 1) * master.width / boxW);
                int sum = 0;
                for (int sy = y0; sy < y1; ++sy)
                    for (int sx = x0; sx < x1; ++sx) sum += src[sy * master.width + sx];
                int value = sum / ((y1 - y0) * (x1 - x0));
                // steeper edges: small letters would look washed out
                value = std::clamp((value - 128) * 3 / 2 + 140, 0, 255);
                coverage[static_cast<size_t>(row) * boxW + col] = static_cast<uint8_t>(value);
            }
        }
    }

    const int outW = out.width * scale;
    const int outH = out.height * scale;
    auto paint = [&](int left, int top, RGBA colour) {
        for (int row = 0; row < boxH; ++row) {
            const int dy = top + row;
            if (dy < 0 || dy >= outH) continue;
            for (int col = 0; col < boxW; ++col) {
                const int dx = left + col;
                const int alpha = coverage[static_cast<size_t>(row) * boxW + col] * colour.a / 255;
                if (dx < 0 || dx >= outW || alpha == 0) continue;
                RGBA& dst = out.pixels[static_cast<size_t>(dy) * outW + dx];
                const int below = dst.a * (255 - alpha) / 255;
                const int total = alpha + below;
                dst.r = static_cast<uint8_t>((colour.r * alpha + dst.r * below) / total);
                dst.g = static_cast<uint8_t>((colour.g * alpha + dst.g * below) / total);
                dst.b = static_cast<uint8_t>((colour.b * alpha + dst.b * below) / total);
                dst.a = static_cast<uint8_t>(total);
            }
        }
    };
    // centred over the original letter's ink
    const int left = x * scale + std::max(0, ((ink.minX + ink.maxX + 1) * scale - boxW) / 2);
    const int glyphTop = y * scale + top;
    if (ink.shadowX < pixelWidth && options.shadowColor.a) {
        paint(left + (ink.shadowX - ink.minX) * scale, glyphTop + (ink.shadowY - ink.minY) * scale,
              options.shadowColor);
    }
    paint(left, glyphTop, options.textColor);
}

int Font::measureTextWidth(const std::string& text, int spaceWidth) const {
    return measureWidth(*this, text, spaceWidth);
}

std::vector<uint8_t> Font::decodeCharacter(char c, size_t& dataOffset) const {
    char theChar = c & 0x7F;
    int charWidth = _charWidths[theChar];
    int charBpp = calculateBpp(charWidth);
    
    std::vector<uint8_t> pixels;
    pixels.reserve(_maxHeight * charBpp * 4);

    for (int i = 0; i < _maxHeight; ++i) {
        // Each character stores exactly charBpp bytes per row (no padding)
        for (int j = 0; j < charBpp; ++j) {
            uint8_t val = (dataOffset < _charData.size()) ? _charData[dataOffset++] : 0;
            
            // Decode 4 pixels from each byte (2 bits each, MSB first)
            // Bits 7-6, then 5-4, then 3-2, then 1-0
            pixels.push_back(FONT_COLORS[(val >> 6) & 0x03]);
            pixels.push_back(FONT_COLORS[(val >> 4) & 0x03]);
            pixels.push_back(FONT_COLORS[(val >> 2) & 0x03]);
            pixels.push_back(FONT_COLORS[(val >> 0) & 0x03]);
        }
    }

    return pixels;
}

int Font::calculateStringWidth(const std::string& text, int spaceWidth) const {
    return measureTextWidth(text, spaceWidth);
}

} // namespace Colonize