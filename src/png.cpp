#include "png.h"

#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

uint32_t be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
void putBe32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x >> 24));
    v.push_back((uint8_t)(x >> 16));
    v.push_back((uint8_t)(x >> 8));
    v.push_back((uint8_t)x);
}

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (sz < 0) {
        std::fclose(f);
        return false;
    }
    out.resize((size_t)sz);
    size_t got = std::fread(out.data(), 1, (size_t)sz, f);
    std::fclose(f);
    return got == (size_t)sz;
}

inline uint8_t paeth(uint8_t a, uint8_t b, uint8_t c) {
    int p = (int)a + (int)b - (int)c;
    int pa = std::abs(p - (int)a), pb = std::abs(p - (int)b), pc = std::abs(p - (int)c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

void appendChunk(std::vector<uint8_t>& out, const char tag[4], const uint8_t* data, size_t len) {
    putBe32(out, (uint32_t)len);
    size_t tagPos = out.size();
    out.push_back((uint8_t)tag[0]);
    out.push_back((uint8_t)tag[1]);
    out.push_back((uint8_t)tag[2]);
    out.push_back((uint8_t)tag[3]);
    out.insert(out.end(), data, data + len);
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, out.data() + tagPos, (uInt)(4 + len));
    putBe32(out, (uint32_t)crc);
}

}  // namespace

bool loadPng(const std::string& path, Image& out) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> file;
    if (!readFile(path, file)) {
        std::fprintf(stderr, "[png] cannot open %s\n", path.c_str());
        return false;
    }
    if (file.size() < 8 || std::memcmp(file.data(), sig, 8) != 0) {
        std::fprintf(stderr, "[png] %s is not a PNG\n", path.c_str());
        return false;
    }
    int w = 0, h = 0, bitDepth = 0, colorType = 0, interlace = 0;
    std::vector<uint8_t> idat;
    size_t pos = 8;
    while (pos + 12 <= file.size()) {
        uint32_t len = be32(file.data() + pos);
        const uint8_t* tag = file.data() + pos + 4;
        const uint8_t* data = file.data() + pos + 8;
        if (pos + 12 + (size_t)len > file.size()) break;
        if (std::memcmp(tag, "IHDR", 4) == 0 && len >= 13) {
            w = (int)be32(data);
            h = (int)be32(data + 4);
            bitDepth = data[8];
            colorType = data[9];
            interlace = data[12];
        } else if (std::memcmp(tag, "IDAT", 4) == 0) {
            idat.insert(idat.end(), data, data + len);
        } else if (std::memcmp(tag, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + (size_t)len;
    }
    if (w <= 0 || h <= 0 || bitDepth != 8 || interlace != 0 || (colorType != 6 && colorType != 2)) {
        std::fprintf(stderr, "[png] %s: unsupported format (depth %d, type %d, interlace %d)\n", path.c_str(),
                     bitDepth, colorType, interlace);
        return false;
    }
    int ch = (colorType == 6) ? 4 : 3;
    size_t stride = (size_t)w * ch;
    size_t rawSize = (stride + 1) * (size_t)h;
    std::vector<uint8_t> raw(rawSize);
    uLongf destLen = (uLongf)rawSize;
    int zr = uncompress(raw.data(), &destLen, idat.data(), (uLong)idat.size());
    if (zr != Z_OK || destLen != rawSize) {
        std::fprintf(stderr, "[png] %s: zlib inflate failed (%d)\n", path.c_str(), zr);
        return false;
    }
    out.w = w;
    out.h = h;
    out.rgba.assign((size_t)w * h * 4, 0);
    std::vector<uint8_t> prev(stride, 0), cur(stride, 0);
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = raw.data() + (size_t)y * (stride + 1);
        uint8_t filter = row[0];
        const uint8_t* src = row + 1;
        for (size_t x = 0; x < stride; ++x) {
            uint8_t a = x >= (size_t)ch ? cur[x - ch] : 0;
            uint8_t b = prev[x];
            uint8_t c = x >= (size_t)ch ? prev[x - ch] : 0;
            uint8_t v = src[x];
            switch (filter) {
                case 0: cur[x] = v; break;
                case 1: cur[x] = (uint8_t)(v + a); break;
                case 2: cur[x] = (uint8_t)(v + b); break;
                case 3: cur[x] = (uint8_t)(v + ((a + b) >> 1)); break;
                case 4: cur[x] = (uint8_t)(v + paeth(a, b, c)); break;
                default: cur[x] = v; break;
            }
        }
        uint8_t* dst = out.rgba.data() + (size_t)y * w * 4;
        if (ch == 4) {
            std::memcpy(dst, cur.data(), stride);
        } else {
            for (int x = 0; x < w; ++x) {
                dst[x * 4 + 0] = cur[x * 3 + 0];
                dst[x * 4 + 1] = cur[x * 3 + 1];
                dst[x * 4 + 2] = cur[x * 3 + 2];
                dst[x * 4 + 3] = 255;
            }
        }
        prev.swap(cur);
    }
    return true;
}

bool savePng(const std::string& path, int w, int h, const uint8_t* rgba) {
    size_t stride = (size_t)w * 4;
    std::vector<uint8_t> raw((stride + 1) * (size_t)h);
    for (int y = 0; y < h; ++y) {
        raw[(size_t)y * (stride + 1)] = 0;
        std::memcpy(raw.data() + (size_t)y * (stride + 1) + 1, rgba + (size_t)y * stride, stride);
    }
    uLongf compLen = compressBound((uLong)raw.size());
    std::vector<uint8_t> comp(compLen);
    if (compress2(comp.data(), &compLen, raw.data(), (uLong)raw.size(), 6) != Z_OK) return false;
    std::vector<uint8_t> out;
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    out.insert(out.end(), sig, sig + 8);
    uint8_t ihdr[13] = {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w,
                        (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8), (uint8_t)h,
                        8, 6, 0, 0, 0};
    appendChunk(out, "IHDR", ihdr, 13);
    appendChunk(out, "IDAT", comp.data(), compLen);
    appendChunk(out, "IEND", nullptr, 0);
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    size_t wrote = std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    return wrote == out.size();
}
