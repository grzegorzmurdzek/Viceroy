#pragma once

#include <cstdint>
#include <vector>

#include "colonize/Gsound.h"

namespace Viceroy {

/**
 * The Amiga game has no module for the English, French and Spanish anthems. This builds
 * one from the PC notes with the instrument of `model` (Col30, its Dutch anthem), voiced
 * the same way. `sixteenth` is a sixteenth note of the tune in PC ticks.
 * Returns an empty vector when the data does not fit.
 */
std::vector<uint8_t> makeAnthemModule(const Colonize::TrackVisualInfo& tune, uint32_t sixteenth,
                                      const std::vector<uint8_t>& model);

} // namespace Viceroy
