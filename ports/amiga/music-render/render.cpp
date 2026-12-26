// Host tool (macOS): renders the GSOUND.COL soundtrack to 8-bit 22050 Hz mono WAV
// for targets without a MIDI synth. Usage: render <GSOUND.COL> <outdir>
#include <AudioToolbox/AudioToolbox.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "colonize/Gsound.h"

static void check(OSStatus s, const char* what) {
    if (s != noErr) { std::fprintf(stderr, "%s failed: %d\n", what, (int)s); std::exit(1); }
}

static std::vector<float> render(const std::vector<uint8_t>& midi, double rate) {
    MusicSequence seq; check(NewMusicSequence(&seq), "sequence");
    CFDataRef data = CFDataCreate(nullptr, midi.data(), midi.size());
    check(MusicSequenceFileLoadData(seq, data, kMusicSequenceFile_MIDIType, 0), "load");
    CFRelease(data);
    AUGraph graph; check(NewAUGraph(&graph), "graph");
    AudioComponentDescription synth{kAudioUnitType_MusicDevice, kAudioUnitSubType_DLSSynth, kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponentDescription out{kAudioUnitType_Output, kAudioUnitSubType_GenericOutput, kAudioUnitManufacturer_Apple, 0, 0};
    AUNode sn, on; check(AUGraphAddNode(graph, &synth, &sn), "synth"); check(AUGraphAddNode(graph, &out, &on), "out");
    check(AUGraphOpen(graph), "open"); check(AUGraphConnectNodeInput(graph, sn, 0, on, 0), "connect");
    AudioUnit ou; check(AUGraphNodeInfo(graph, on, nullptr, &ou), "info");
    AudioStreamBasicDescription f{rate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 2, 32, 0};
    check(AudioUnitSetProperty(ou, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof f), "format");
    check(AUGraphInitialize(graph), "init");
    check(MusicSequenceSetAUGraph(seq, graph), "bind");

    MusicTimeStamp beats = 0; UInt32 n = 0; MusicSequenceGetTrackCount(seq, &n);
    for (UInt32 i = 0; i < n; ++i) {
        MusicTrack t; MusicSequenceGetIndTrack(seq, i, &t);
        MusicTimeStamp len = 0; UInt32 sz = sizeof len;
        MusicTrackGetProperty(t, kSequenceTrackProperty_TrackLength, &len, &sz);
        beats = std::max(beats, len);
    }
    Float64 seconds = 0; check(MusicSequenceGetSecondsForBeats(seq, beats, &seconds), "length");

    MusicPlayer player; check(NewMusicPlayer(&player), "player");
    MusicPlayerSetSequence(player, seq); MusicPlayerPreroll(player);
    check(MusicPlayerStart(player), "start");
    const size_t total = (size_t)((seconds + 0.5) * rate);
    std::vector<float> pcm, l(512), r(512);
    AudioTimeStamp ts{}; ts.mFlags = kAudioTimeStampSampleTimeValid;
    while (pcm.size() < total) {
        struct { AudioBufferList list; AudioBuffer second; } bl;
        bl.list.mNumberBuffers = 2;
        bl.list.mBuffers[0] = {1, 512 * 4, l.data()};
        bl.list.mBuffers[1] = {1, 512 * 4, r.data()};
        AudioUnitRenderActionFlags flags = 0;
        check(AudioUnitRender(ou, &flags, &ts, 0, 512, &bl.list), "render");
        for (int i = 0; i < 512; ++i) pcm.push_back((l[i] + r[i]) * 0.5f);
        ts.mSampleTime += 512;
    }
    MusicPlayerStop(player); DisposeMusicPlayer(player); DisposeMusicSequence(seq); DisposeAUGraph(graph);
    return pcm;
}

static void le(FILE* f, uint32_t v, int bytes) { while (bytes--) { std::fputc(v & 255, f); v >>= 8; } }

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const Colonize::Gsound gs{std::string(argv[1])};
    for (const auto& info : gs.getTracks()) {
        const auto midi = gs.createStandardMidi(info.id);
        if (midi.empty()) continue;
        const auto pcm = render(midi, 22050);
        float peak = 0; for (float s : pcm) peak = std::max(peak, std::abs(s));
        const float gain = peak > 0 ? std::min(0.95f / peak, 8.0f) : 1;
        char path[1024]; std::snprintf(path, sizeof path, "%s/%d.WAV", argv[2], (int)info.id);
        FILE* f = std::fopen(path, "wb");
        const uint32_t size = (uint32_t)pcm.size();
        std::fputs("RIFF", f); le(f, 36 + size, 4); std::fputs("WAVEfmt ", f); le(f, 16, 4); le(f, 1, 2); le(f, 1, 2);
        le(f, 22050, 4); le(f, 22050, 4); le(f, 1, 2); le(f, 8, 2); std::fputs("data", f); le(f, size, 4);
        for (float s : pcm) std::fputc(128 + (int)(s * gain * 127), f);
        std::fclose(f);
        std::printf("%2d %-32s %5.1f s peak %.2f\n", (int)info.id, info.name.c_str(), size / 22050.0, peak);
    }
}
