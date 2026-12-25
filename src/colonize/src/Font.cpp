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

        if (smooth > 1) {
            drawSmoothLine(rendered, line.text, currentY, spaceWidth, options);
            continue;
        }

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

    if (capital.shadowX < 999) {
        _shadowX = capital.shadowX - capital.minX;
        _shadowY = capital.shadowY - capital.minY;
    }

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

void Font::drawSmoothLine(RenderedText& out, const std::string& line, int y, int spaceWidth,
                          const TextRenderOptions& options) const {
    std::vector<SmoothLetter> word;
    int x = 0;
    auto flush = [&]() {
        drawSmoothWord(out, word, y, options);
        word.clear();
    };
    for (const char c : line) {
        if (c == ' ') {
            flush();
            x += spaceWidth;
            continue;
        }
        const auto& glyph = getCharacterPixels(c);
        const int pixelWidth = getCharPixelWidth(c);
        const int code = static_cast<unsigned char>(c);
        const Ink ink = inkOf(glyph, pixelWidth);
        if (ink.maxX < 0 || code < SmoothGlyphs::kFirst || code > SmoothGlyphs::kLast) {
            flush();
        } else {
            SmoothLetter letter;
            letter.code = _capitalsOnly ? std::toupper(code) : code;
            letter.left = x + ink.minX;
            letter.right = x + ink.maxX + 1;
            letter.shadowed = ink.shadowX < pixelWidth;
            word.push_back(letter);
        }
        x += getCharWidth(c);
    }
    flush();
}

// Letters of one word get equal gaps and share one width factor, inside the room
// the original word takes. Placed one by one over the original letters, they
// would repeat its pixel grid as uneven spacing.
void Font::drawSmoothWord(RenderedText& out, std::vector<SmoothLetter>& word, int y,
                          const TextRenderOptions& options) const {
    if (word.empty()) return;
    const int scale = out.pixelScale;
    const auto& h = SmoothGlyphs::kMasters['H' - SmoothGlyphs::kFirst];
    const float unit = static_cast<float>(_capRows * scale) / h.height;
    float bars = 0, others = 0;
    for (auto& letter : word) {
        const auto& m = SmoothGlyphs::kMasters[letter.code - SmoothGlyphs::kFirst];
        letter.bar = m.width * 3 < m.height;
        letter.width = std::max(scale, static_cast<int>(std::lround(m.width * unit * _widen)));
        (letter.bar ? bars : others) += letter.width;
    }
    const int left = word.front().left * scale;
    // shadowed fonts have a column to spare after the last letter
    const int span = word.back().right * scale - left + (word.back().shadowed ? scale * 2 / 3 : 0);

    if (word.size() == 1) {
        SmoothLetter& letter = word.front();
        // a narrow original must not thin the strokes: a lone "1" gets the width
        // that digits reach inside numbers
        if (std::isdigit(letter.code)) {
            letter.width = std::max(letter.width * 115 / 100, span * 9 / 10);
        } else if (!letter.bar) {
            letter.width = std::clamp(letter.width, span * 9 / 10,
                                      std::max(span * 11 / 10, letter.width));
        }
        drawSmoothGlyph(out, letter, left + (span - letter.width) / 2, y, options);
        return;
    }

    const float gaps = static_cast<float>(word.size() - 1);
    const float natural = (span - bars - others) / gaps;
    const float gap = std::clamp(natural, scale * 0.6f, scale * 1.2f);
    float factor = 1.0f;
    if (gap != natural && others > 0) {
        factor = std::clamp((span - gap * gaps - bars) / others, 0.75f, 1.15f);
    }
    float total = 0;
    for (auto& letter : word) {
        if (!letter.bar) letter.width = static_cast<int>(std::lround(letter.width * factor));
        total += letter.width;
    }
    // room left over stays after the word, not between its letters; the word
    // keeps its start, as it may continue a highlighted first letter
    const float spacing = std::min((span - total) / gaps, scale * 1.2f);
    float pen = static_cast<float>(left);
    for (const auto& letter : word) {
        drawSmoothGlyph(out, letter, static_cast<int>(std::lround(pen)), y, options);
        pen += letter.width + spacing;
    }
}

namespace {
// Area average of the master glyph: every source pixel counts by the part of it
// that falls into the target pixel, so equal strokes stay equal.
std::vector<uint8_t> scaleMaster(const SmoothGlyphs::Master& master, int width, int height) {
    std::vector<uint8_t> coverage(static_cast<size_t>(width) * height, 0);
    const uint8_t* src = SmoothGlyphs::kPixels + master.offset;
    const float stepX = static_cast<float>(master.width) / width;
    const float stepY = static_cast<float>(master.height) / height;
    for (int row = 0; row < height; ++row) {
        const float y0 = row * stepY, y1 = y0 + stepY;
        for (int col = 0; col < width; ++col) {
            const float x0 = col * stepX, x1 = x0 + stepX;
            float sum = 0;
            for (int sy = static_cast<int>(y0); sy < master.height && sy < y1; ++sy) {
                const float wy = std::min(sy + 1.0f, y1) - std::max(static_cast<float>(sy), y0);
                for (int sx = static_cast<int>(x0); sx < master.width && sx < x1; ++sx) {
                    const float wx = std::min(sx + 1.0f, x1) - std::max(static_cast<float>(sx), x0);
                    sum += wx * wy * src[sy * master.width + sx];
                }
            }
            const int value = static_cast<int>(sum / (stepX * stepY));
            // steeper edges: small letters would look washed out
            coverage[static_cast<size_t>(row) * width + col] =
                static_cast<uint8_t>(std::clamp((value - 128) * 3 / 2 + 140, 0, 255));
        }
    }
    return coverage;
}
} // namespace

// Every smooth letter uses the same vertical scale, baseline and x-height.
void Font::drawSmoothGlyph(RenderedText& out, const SmoothLetter& letter, int left, int y,
                           const TextRenderOptions& options) const {
    const int scale = out.pixelScale;
    const auto& master = SmoothGlyphs::kMasters[letter.code - SmoothGlyphs::kFirst];
    const auto& h = SmoothGlyphs::kMasters['H' - SmoothGlyphs::kFirst];
    const auto& small = SmoothGlyphs::kMasters['x' - SmoothGlyphs::kFirst];
    // rows above the baseline: up to the x-height and above it scale separately.
    // The slight overshoot of round letters is dropped, so edges line up.
    auto rows = [&](int above) {
        if (std::abs(above) <= 1) above = 0;
        if (std::abs(above - small.above) <= 1) above = small.above;
        if (std::abs(above - h.above) <= 1) above = h.above;
        const float x = static_cast<float>(small.above), cap = static_cast<float>(h.above);
        const float value = above <= x
            ? above * _xRows / x
            : _xRows + (above - x) * (_capRows - _xRows) / (cap - x);
        return static_cast<int>(std::lround((_baseline - value) * scale));
    };
    const int top = rows(master.above);
    const int boxH = std::max(1, rows(master.above - master.height) - top);
    const int boxW = std::max(1, letter.width);

    auto& coverage = _smoothGlyphs[(boxW << 16) + scale * 256 + letter.code];
    if (coverage.empty()) coverage = scaleMaster(master, boxW, boxH);

    const int outW = out.width * scale;
    const int outH = out.height * scale;
    auto paint = [&](int atX, int atY, RGBA colour) {
        for (int row = 0; row < boxH; ++row) {
            const int dy = atY + row;
            if (dy < 0 || dy >= outH) continue;
            for (int col = 0; col < boxW; ++col) {
                const int dx = atX + col;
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
    const int glyphTop = y * scale + top;
    if (letter.shadowed && options.shadowColor.a) {
        paint(left + _shadowX * scale, glyphTop + _shadowY * scale, options.shadowColor);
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