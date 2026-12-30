// Headless input-driven flow test: drives App::update with synthetic keys/mouse
// through the real screen transitions, table actions, save syncing and bailout.
#pragma once

#include <cstdint>

int runFlowTest(uint32_t seed);
