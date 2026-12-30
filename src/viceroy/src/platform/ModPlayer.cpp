#include "platform_amiga_mod.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

namespace Viceroy {

namespace {
constexpr uint32_t kPaulaClock = 3546895; // PAL
const uint8_t kSine[32] = {0, 24, 49, 74, 97, 120, 141, 161, 180, 197, 212, 224, 235, 244, 250, 253,
                           255, 253, 250, 244, 235, 224, 212, 197, 180, 161, 141, 120, 97, 74, 49, 24};

int wave(int pos, int depth) {
    const int v = kSine[pos & 31] * depth;
    return (pos & 32) ? -v : v;
}
int semitone(int period, int n) { return static_cast<int>(period / std::pow(2.0, n / 12.0) + 0.5); }
} // namespace

bool ModPlayer::load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return loadData({});
    return loadData({std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
}

bool ModPlayer::loadData(std::vector<uint8_t> data) {
    _data = std::move(data);
    _finished = true;
    if (_data.size() < 1084 || std::memcmp(&_data[1080], "M.K.", 4) != 0) {
        _data.clear();
        return false;
    }
    auto word = [this](size_t at) { return static_cast<uint32_t>(_data[at] << 8 | _data[at + 1]) * 2; };
    _songLength = std::clamp<int>(_data[950], 1, 128);
    int patterns = 0;
    for (int i = 0; i < 128; ++i) patterns = std::max<int>(patterns, _data[952 + i] + 1);
    size_t offset = 1084 + static_cast<size_t>(patterns) * 1024;
    if (offset > _data.size()) {
        _data.clear();
        return false;
    }
    for (int i = 1; i < 32; ++i) {
        const size_t h = 20 + static_cast<size_t>(i - 1) * 30;
        Sample& s = _samples[i];
        s.offset = offset;
        s.length = word(h + 22);
        s.finetune = (_data[h + 24] & 15) > 7 ? (_data[h + 24] & 15) - 16 : (_data[h + 24] & 15);
        s.volume = std::min<int>(_data[h + 25], 64);
        s.loopStart = word(h + 26);
        s.loopLength = word(h + 28);
        offset += s.length;
        if (s.offset > _data.size()) s.length = 0;
        s.length = std::min<uint32_t>(s.length, static_cast<uint32_t>(_data.size() - std::min(s.offset, _data.size())));
        if (s.loopLength <= 2 || s.loopStart >= s.length) s.loopLength = 0;
        else s.loopLength = std::min(s.loopLength, s.length - s.loopStart);
    }
    return true;
}

void ModPlayer::start(int outputRate) {
    _rate = outputRate;
    for (Channel& c : _channels) c = Channel{};
    _order = _row = _tick = _delay = 0;
    _speed = 6;
    _tempo = 125;
    _jumpOrder = _jumpRow = -1;
    _samplesLeft = 0;
    _ending = false;
    _finished = _data.empty();
}

void ModPlayer::trigger(Channel& c) {
    c.period = c.notePeriod;
    c.pos = static_cast<uint32_t>(c.effect == 9 ? c.offset * 256 : 0);
    c.frac = 0;
    c.vibPos = c.tremPos = 0;
    c.active = c.sample > 0;
}

void ModPlayer::row() {
    const int pattern = _data[952 + _order];
    const uint8_t* cell = &_data[1084 + pattern * 1024 + _row * 16];
    for (Channel& c : _channels) {
        const int sample = (cell[0] & 0xF0) | (cell[2] >> 4);
        const int period = (cell[0] & 15) << 8 | cell[1];
        c.effect = cell[2] & 15;
        c.param = cell[3];
        cell += 4;
        const int x = c.param >> 4, y = c.param & 15;
        if (sample > 0 && sample < 32) {
            c.sample = sample;
            c.volume = _samples[sample].volume;
        }
        if (c.effect == 9 && c.param) c.offset = c.param;
        if (period) {
            const double tune = std::pow(2.0, -_samples[c.sample].finetune / 96.0);
            const int tuned = static_cast<int>(period * tune + 0.5);
            if (c.effect == 3 || c.effect == 5) {
                c.target = tuned;
            } else {
                c.notePeriod = tuned;
                if (!(c.effect == 14 && x == 13 && y)) trigger(c);
            }
        }
        switch (c.effect) {
        case 3: if (c.param) c.portaSpeed = c.param; break;
        case 4: if (x) c.vibSpeed = x; if (y) c.vibDepth = y; break;
        case 7: if (x) c.tremSpeed = x; if (y) c.tremDepth = y; break;
        case 11: _jumpOrder = c.param; if (_jumpRow < 0) _jumpRow = 0; break;
        case 12: c.volume = std::min(c.param, 64); break;
        case 13: _jumpRow = x * 10 + y; if (_jumpOrder < 0) _jumpOrder = _order + 1; break;
        case 14:
            switch (x) {
            case 1: c.period = std::max(113, c.period - y); break;
            case 2: c.period = std::min(856, c.period + y); break;
            case 6:
                if (!y) c.loopRow = _row;
                else if (!c.loopCount) { c.loopCount = y; _jumpOrder = _order; _jumpRow = c.loopRow; }
                else if (--c.loopCount) { _jumpOrder = _order; _jumpRow = c.loopRow; }
                break;
            case 10: c.volume = std::min(c.volume + y, 64); break;
            case 11: c.volume = std::max(c.volume - y, 0); break;
            case 14: _delay = y; break;
            }
            break;
        case 15:
            if (c.param >= 32) _tempo = c.param;
            else if (c.param) _speed = c.param;
            break;
        }
    }
}

void ModPlayer::tick(bool loop) {
    if (_tick == 0 && _ending && !loop) {
        _finished = true;
        return;
    }
    if (_tick == 0) row();
    for (Channel& c : _channels) {
        const int x = c.param >> 4, y = c.param & 15;
        int period = c.period, volume = c.volume;
        const bool later = _tick > 0;
        auto slide = [&c, x, y] { c.volume = std::clamp(c.volume + (x ? x : -y), 0, 64); };
        auto porta = [&c] {
            if (!c.target) return;
            if (c.period < c.target) c.period = std::min(c.period + c.portaSpeed, c.target);
            else c.period = std::max(c.period - c.portaSpeed, c.target);
        };
        switch (c.effect) {
        case 0:
            if (c.param) period = semitone(c.period, _tick % 3 == 1 ? x : _tick % 3 == 2 ? y : 0);
            break;
        case 1: if (later) c.period = std::max(113, c.period - c.param); period = c.period; break;
        case 2: if (later) c.period = std::min(856, c.period + c.param); period = c.period; break;
        case 3: if (later) porta(); period = c.period; break;
        case 5: if (later) { porta(); slide(); } period = c.period; volume = c.volume; break;
        case 6: if (later) slide(); volume = c.volume; [[fallthrough]];
        case 4:
            period = c.period + wave(c.vibPos, c.vibDepth) / 128;
            if (later) c.vibPos = (c.vibPos + c.vibSpeed) & 63;
            break;
        case 7:
            volume = std::clamp(c.volume + wave(c.tremPos, c.tremDepth) / 64, 0, 64);
            if (later) c.tremPos = (c.tremPos + c.tremSpeed) & 63;
            break;
        case 10: if (later) slide(); volume = c.volume; break;
        case 14:
            if (x == 9 && y && later && _tick % y == 0) { c.pos = 0; c.frac = 0; c.active = c.sample > 0; }
            if (x == 12 && _tick == y) c.volume = volume = 0;
            if (x == 13 && y && _tick == y && c.notePeriod) { trigger(c); period = c.period; }
            break;
        }
        c.outPeriod = period;
        c.outVolume = volume;
        // 16.16 fixed point step
        c.step = period > 0 ? static_cast<uint32_t>((static_cast<uint64_t>(kPaulaClock) << 16) /
                                                    (static_cast<uint64_t>(period) * _rate))
                            : 0;
    }
    _samplesLeft = static_cast<size_t>(_rate) * 5 / (_tempo * 2);

    if (++_tick < _speed * (1 + _delay)) return;
    _tick = 0;
    _delay = 0;
    int order = _order, next = _row + 1;
    if (_jumpRow >= 0) {
        order = _jumpOrder;
        next = _jumpRow < 64 ? _jumpRow : 0;
        // jumping back to an earlier position is how modules loop forever
        if (order < _order) _ending = true;
        _jumpOrder = _jumpRow = -1;
    } else if (next >= 64) {
        next = 0;
        ++order;
    }
    if (order >= _songLength) {
        order = 0;
        _ending = true;
    }
    _order = order;
    _row = next;
}

void ModPlayer::render(int8_t* out, size_t frames, bool loop, int volume) {
    std::memset(out, 0, frames);
    size_t done = 0;
    while (done < frames && !_finished) {
        if (!_samplesLeft) {
            tick(loop);
            continue;
        }
        const size_t n = std::min(_samplesLeft, frames - done);
        int16_t mix[64];
        for (size_t at = 0; at < n;) {
            const size_t part = std::min<size_t>(n - at, 64);
            std::memset(mix, 0, sizeof(mix));
            for (Channel& c : _channels) {
                if (!c.active) continue;
                const Sample& s = _samples[c.sample];
                const int8_t* pcm = reinterpret_cast<const int8_t*>(_data.data()) + s.offset;
                const uint32_t end = s.loopLength ? s.loopStart + s.loopLength : s.length;
                for (size_t i = 0; i < part; ++i) {
                    if (c.pos >= end) {
                        if (!s.loopLength) { c.active = false; break; }
                        c.pos = s.loopStart + (c.pos - end) % s.loopLength;
                    }
                    mix[i] = static_cast<int16_t>(mix[i] + ((pcm[c.pos] * c.outVolume) >> 6));
                    c.frac += c.step;
                    c.pos += c.frac >> 16;
                    c.frac &= 0xFFFF;
                }
            }
            // four channels share the 8-bit range; most tunes rarely peak on all of them
            for (size_t i = 0; i < part; ++i)
                out[done + at + i] = static_cast<int8_t>(std::clamp((mix[i] * volume) >> 8, -128, 127));
            at += part;
        }
        done += n;
        _samplesLeft -= n;
    }
}

} // namespace Viceroy
