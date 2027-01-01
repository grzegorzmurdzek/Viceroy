#pragma once

#include <cstdint>
#include <cstdlib>
#ifdef __amigaos__
#include <ctime>
#include <proto/dos.h>
#include <dos/dos.h>
#else
#include <random>
#endif

namespace Viceroy {

/** A non-deterministic seed. std::random_device throws "device not available" on AmigaOS. */
inline uint32_t randomSeed() {
#ifdef __amigaos__
    static uint32_t calls = 0;
    struct DateStamp now;
    DateStamp(&now);
    uint32_t x = static_cast<uint32_t>(std::time(nullptr)) * 2654435761u;
    x ^= static_cast<uint32_t>(now.ds_Tick) << 16 ^ static_cast<uint32_t>(std::clock()) ^ (++calls * 0x9E3779B9u);
    x ^= x >> 16;
    return x * 0x85EBCA6Bu;
#else
    return std::random_device{}();
#endif
}

/** Seeds std::rand(), used by rumors, immigration, royal taxes and the natives. Without it every start repeats the same rolls. */
inline void seedStdRand() {
    std::srand(static_cast<unsigned int>(randomSeed()));
}

} // namespace Viceroy
