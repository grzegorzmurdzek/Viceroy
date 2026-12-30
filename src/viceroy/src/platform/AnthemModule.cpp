#include "platform_amiga_anthem.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace Viceroy {

namespace {
const uint16_t kPeriods[36] = {856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
                               428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
                               214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113};
constexpr uint32_t kPcTickThirdUs = 49280; // a tick of the PC sequencer, in 1/3 microseconds
constexpr uint32_t kSpeed = 6;

// Module channel -> PC voice, volume (0: the sample's own) and median note, as in Col30:
// bass, two harmony voices, and the melody below them.
struct Voice { uint8_t source, volume; int centre; };
const Voice kVoices[4] = {{3, 0x30, 2}, {2, 0x20, 24}, {1, 0x20, 28}, {0, 0, 19}};

/** Module notes (0 = C-1) for a part: whole octaves towards the centre, strays folded in. */
std::vector<int> fitOctave(const std::vector<Colonize::NoteVisualEvent>& notes, int centre) {
    std::vector<int> keys;
    for (const auto& n : notes) keys.push_back(n.pitch - 24);
    std::vector<int> sorted = keys;
    std::sort(sorted.begin(), sorted.end());
    const int median = sorted[sorted.size() / 2];
    int best = 0, bestCost = -1;
    for (int shift = -60; shift <= 12; shift += 12) {
        const int out = static_cast<int>(std::count_if(keys.begin(), keys.end(), [shift](int k) {
            return k + shift < 0 || k + shift > 35;
        }));
        const int cost = std::abs(median + shift - centre) + 4 * out;
        if (bestCost < 0 || cost < bestCost) { best = shift; bestCost = cost; }
    }
    for (int& k : keys) {
        k += best;
        while (k < 0) k += 12;
        while (k > 35) k -= 12;
    }
    return keys;
}
} // namespace

std::vector<uint8_t> makeAnthemModule(const Colonize::TrackVisualInfo& tune, uint32_t sixteenth,
                                      const std::vector<uint8_t>& model) {
    if (!sixteenth || model.size() < 1084 || std::memcmp(&model[1080], "M.K.", 4) != 0) return {};
    const size_t samples =
        1084 + (static_cast<size_t>(*std::max_element(&model[952], &model[1080])) + 1) * 1024;
    if (samples >= model.size()) return {};

    // nearest row, a tie goes to the even one so that dotted pairs do not all lean one way
    auto rowOf = [sixteenth](uint32_t tick) {
        const uint32_t row = tick / sixteenth, twice = tick % sixteenth * 2;
        return row + (twice > sixteenth || (twice == sixteenth && (row & 1)) ? 1 : 0);
    };
    std::vector<Colonize::NoteVisualEvent> parts[4];
    uint32_t end = 0;
    for (const auto& n : tune.notes) {
        if (n.voiceIndex < 4) parts[n.voiceIndex].push_back(n);
        end = std::max(end, rowOf(n.startTick + n.duration));
    }
    for (auto& part : parts) {
        if (part.empty()) return {};
        std::stable_sort(part.begin(), part.end(),
                         [](const auto& a, const auto& b) { return a.startTick < b.startTick; });
    }

    const uint32_t last = end + 3;
    const uint32_t patterns = last / 64 + 1;
    if (patterns > 8) return {};
    std::vector<uint8_t> mod(1084 + patterns * 1024, 0);
    std::memcpy(&mod[20], &model[20], 30); // the one instrument of Col30
    mod[950] = static_cast<uint8_t>(patterns);
    mod[951] = 127;
    for (uint32_t i = 0; i < patterns; ++i) mod[952 + i] = static_cast<uint8_t>(i);
    std::memcpy(&mod[1080], "M.K.", 4);

    auto cell = [&mod](uint32_t row, int channel) { return &mod[1084 + row * 16 + channel * 4]; };
    auto effect = [&cell](uint32_t row, int channel, uint8_t command, uint8_t param) {
        uint8_t* c = cell(row, channel);
        c[2] = static_cast<uint8_t>((c[2] & 0xF0) | command);
        c[3] = param;
    };

    for (int channel = 0; channel < 4; ++channel) {
        const Voice& voice = kVoices[channel];
        const auto& notes = parts[voice.source];
        const std::vector<int> pitched = fitOctave(notes, voice.centre);
        for (size_t i = 0; i < notes.size(); ++i) {
            const uint32_t row = rowOf(notes[i].startTick);
            const uint32_t stop = rowOf(notes[i].startTick + notes[i].duration);
            const uint16_t period = kPeriods[pitched[i]];
            const bool setVolume = i == 0 && voice.volume;
            uint8_t* c = cell(row, channel);
            c[0] = static_cast<uint8_t>(period >> 8);
            c[1] = static_cast<uint8_t>(period & 0xFF);
            c[2] = static_cast<uint8_t>((c[2] & 0x0F) | (i == 0 || !voice.volume ? 0x10 : 0));
            if (setVolume) effect(row, channel, 0xC, voice.volume);
            const uint32_t after = i + 1 < notes.size() ? rowOf(notes[i + 1].startTick) : end;
            if (after > stop + 1) effect(stop, channel, 0xC, 0);
        }
    }
    // the ending of Col30: hold, slide the volume away, stop
    for (int channel = 0; channel < 4; ++channel) {
        effect(end, channel, 0xA, 0x08);
        effect(end + 1, channel, 0xA, 0x08);
        effect(end + 2, channel, 0xC, 0);
    }
    const uint32_t row3 = sixteenth * kPcTickThirdUs; // row length, 1/3 us
    effect(0, 3, 0xF, kSpeed);
    effect(1, 0, 0xF, static_cast<uint8_t>((kSpeed * 2500000u * 3 + row3 / 2) / row3));
    effect(last, 0, 0xD, 0);

    mod.insert(mod.end(), model.begin() + static_cast<std::ptrdiff_t>(samples), model.end());
    return mod;
}

} // namespace Viceroy
