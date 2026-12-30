// Offscreen scripted screenshot generation for docs / visual regression.
#pragma once

#include <cstdint>
#include <string>

// dir: output directory (used when only is empty).
// only: if non-empty, render just this scenario; outPath overrides the file path when non-empty.
int runShots(const std::string& dir, const std::string& only, const std::string& outPath, uint32_t seed);
