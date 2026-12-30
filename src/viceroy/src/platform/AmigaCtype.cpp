// Workaround for the m68k-amigaos GCC 16 toolchain with libnix (-noixemul).
//
// The character table of the C++ locale does not match libnix's, so letters
// such as 'n', 'f', 'b' and 'V' count as white space: `stream >> word` cuts
// words at them ("Audience" reads as "Audie" "ce"). Give C++ the table the C
// library classifies with.
#if defined(__amigaos__) && !defined(__MORPHOS__)

#include <ctype.h>
#include <locale>

namespace Viceroy {

// call before any stream is made
void amigaFixCtype() {
    const auto* table = reinterpret_cast<const std::ctype_base::mask*>(__locale_ctype_()) + 1;
    std::locale::global(std::locale(std::locale::classic(), new std::ctype<char>(table, false)));
}

} // namespace Viceroy

#endif
