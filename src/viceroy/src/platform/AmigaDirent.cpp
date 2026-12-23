// Workaround for the m68k-amigaos GCC 16 toolchain with libnix (-noixemul).
//
// libnix's readdir() stores d_name at offset 8, but libstdc++ was built against
// a struct dirent with a 16-bit d_ino and reads the name at offset 6, so every
// name returned by std::filesystem::directory_iterator starts with two junk
// bytes (d_type, d_namlen) and no file can be opened or matched.
// Link with -Wl,--wrap=readdir.
//
// The wrapper moves the name down to where libstdc++ looks. Code that reads
// d_name through libnix's own header must therefore not call readdir(); this
// project only uses std::filesystem.
#if defined(__amigaos__) && !defined(__MORPHOS__) // MorphOS libstdc++ reads d_name correctly

#include <cstddef>
#include <cstring>
#include <dirent.h>

extern "C" struct dirent* __real_readdir(DIR* dir);

extern "C" struct dirent* __wrap_readdir(DIR* dir) {
    struct dirent* entry = __real_readdir(dir);
    if (entry) {
        char* bytes = reinterpret_cast<char*>(entry);
        std::memmove(bytes + offsetof(struct dirent, d_name) - 2, entry->d_name,
                     std::strlen(entry->d_name) + 1);
    }
    return entry;
}

#endif
