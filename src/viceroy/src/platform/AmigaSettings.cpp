#ifdef __amigaos__

#define _DEFAULT_SOURCE // setenv/unsetenv under -std=c++23

#include "platform_amiga_settings.h"

#include <SDL.h>
#include <cstdlib>
#include <fstream>

namespace Viceroy {

std::vector<std::string> amigaSettingsArguments(const char* path) {
    std::vector<std::string> args;
    // environment variables outlive the program on AmigaOS: forget earlier choices
    for (const char* name : {"VICEROY_MUSIC", "VICEROY_MODS"}) {
        unsetenv(name);
    }
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (value.empty()) continue;
        if (key == "assets") args.push_back("--assets=" + value);
        else if (key == "fonts") args.push_back("--fonts=" + value);
        else if (key == "size") args.push_back(value == "640" ? "--2x" : value == "960" ? "--3x" : "--native");
        else if (key == "field") args.push_back("--field=" + value);
        else if (key == "windows") args.push_back("--windows=" + value);
        else if (key == "backdrop") args.push_back("--backdrop=" + value);
        else if (key == "modeid") SDL_setenv("SDL_OS3_MODEID", value.c_str(), 1);
#ifndef __MORPHOS__ // MorphOS has its own SDL2: leave the driver choice to it
        else if (key == "audio") // SDL keeps its own environment here; fall back to Paula without AHI
            SDL_setenv("SDL_AUDIODRIVER", value == "ahi" ? "ahi,paula" : "paula", 1);
#endif
        else if (key == "music") setenv("VICEROY_MUSIC", value.c_str(), 1);
        else if (key == "mods") setenv("VICEROY_MODS", value.c_str(), 1);
    }
    return args;
}

} // namespace Viceroy

#endif
