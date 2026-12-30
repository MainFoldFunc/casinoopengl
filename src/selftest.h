// Headless self-test: verifies input handling and core Sim logic without
// requiring a visible display (uses a hidden GLFW window for OpenGL context).
#pragma once

#include <cstdint>

// Returns 0 on success, non-zero if any check failed.
int runSelfTest(uint32_t seed);
