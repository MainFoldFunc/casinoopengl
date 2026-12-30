// Pure-logic self tests + Monte Carlo simulation (no window / GL / audio).
#pragma once

#include <cstdint>

// Returns 0 on success, non-zero if any check failed.
int runSelfTest(uint32_t seed);
