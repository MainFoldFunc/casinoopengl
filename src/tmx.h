// Minimal Tiled (.tmx / .tsx) map loader used by the game world.
// Supports orthogonal tile layers with CSV data, image-collection and
// single-image tilesets, and tile objects (with rotation).
#pragma once

#include <map>
#include <string>
#include <vector>

struct TmxTileImage {
    std::string source;  // path resolved relative to the tileset directory
    int width = 0;
    int height = 0;
};

struct TmxTileset {
    int firstgid = 1;
    std::string name;
    int tileWidth = 32;
    int tileHeight = 32;
    int tileCount = 0;
    int columns = 0;
    // Single-image tileset (atlas); empty for image-collection tilesets.
    std::string imageSource;
    int imageWidth = 0;
    int imageHeight = 0;
    int offsetX = 0;
    int offsetY = 0;
    // Image-collection tilesets: local tile id -> image.
    std::map<int, TmxTileImage> tileImages;
};

struct TmxTileLayer {
    std::string name;
    int width = 0;
    int height = 0;
    std::vector<unsigned> gids;  // row-major, flip flags masked off
};

struct TmxObject {
    int id = 0;
    unsigned gid = 0;
    std::string name;
    std::string type;
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
    float rotation = 0;
};

struct TmxObjectLayer {
    std::string name;
    std::vector<TmxObject> objects;
};

struct TmxMap {
    int width = 0;
    int height = 0;
    int tileWidth = 32;
    int tileHeight = 32;
    std::string baseDir;  // directory containing the .tmx file
    std::vector<TmxTileset> tilesets;
    std::vector<TmxTileLayer> tileLayers;
    std::vector<TmxObjectLayer> objectLayers;
    bool loaded = false;
};

// Loads a Tiled map (.tmx) and its external tilesets (.tsx).
bool loadTmxMap(const std::string& path, TmxMap& out);
