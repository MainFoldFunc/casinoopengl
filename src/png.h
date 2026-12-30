// Minimal PNG loader / writer (RGBA8, zlib-backed).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;  // w*h*4
    bool ok() const { return w > 0 && h > 0; }
};

// Loads 8-bit non-interlaced PNG (color types 2 RGB, 6 RGBA). Logs on failure.
bool loadPng(const std::string& path, Image& out);

// Writes RGBA8 PNG. Returns false on I/O failure.
bool savePng(const std::string& path, int w, int h, const uint8_t* rgba);
