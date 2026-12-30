#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Viceroy {

/** Minimal 4-channel ProTracker replayer for the Amiga Colonization soundtrack. */
class ModPlayer {
public:
    bool load(const std::string& path);
    bool loadData(std::vector<uint8_t> data);
    void start(int outputRate);
    /** Mixes mono signed 8-bit samples; silence once a non-looping song ended. */
    void render(int8_t* out, size_t frames, bool loop, int volume /* 0..128 */);
    bool finished() const { return _finished; }

private:
    struct Sample { size_t offset = 0; uint32_t length = 0, loopStart = 0, loopLength = 0; int finetune = 0, volume = 0; };
    struct Channel {
        int sample = 0, period = 0, target = 0, volume = 0, offset = 0;
        int portaSpeed = 0, vibSpeed = 0, vibDepth = 0, vibPos = 0, tremSpeed = 0, tremDepth = 0, tremPos = 0;
        int loopRow = 0, loopCount = 0, effect = 0, param = 0, notePeriod = 0;
        int outPeriod = 0, outVolume = 0;
        uint32_t pos = 0, frac = 0, step = 0;
        bool active = false;
    };

    void tick(bool loop);
    void row();
    void trigger(Channel& c);

    std::vector<uint8_t> _data;
    Sample _samples[32];
    Channel _channels[4];
    int _songLength = 0, _rate = 22050;
    int _order = 0, _row = 0, _tick = 0, _speed = 6, _tempo = 125, _delay = 0;
    int _jumpOrder = -1, _jumpRow = -1;
    size_t _samplesLeft = 0;
    bool _finished = true, _ending = false;
};

} // namespace Viceroy
