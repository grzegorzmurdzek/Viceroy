#pragma once

#include <string>
#include <vector>

namespace Viceroy {

/** Reads key=value settings, sets the matching environment variables and returns game arguments. */
std::vector<std::string> amigaSettingsArguments(const char* path);

} // namespace Viceroy
