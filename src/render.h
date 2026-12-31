// Batched 2D sprite/tile renderer: draws into a 480x270 pixel-art FBO and
// blits it integer-scaled to the window.
#pragma once

#include <string>
#include <vector>

#include "core.h"
#include "gl.h"

struct Texture {
    GLuint id = 0;
    int w = 0, h = 0;
};

enum class FontId { Small, Big };
enum class Align { Left, Center, Right };

class Renderer {
public:
    bool init();
    void shutdown();

    // Loads assets/<name> (searches cwd, exe dir, exe/..). Falls back to a magenta 1x1.
    Texture loadTexture(const std::string& name);

    void beginFrame();
    // Blits the virtual framebuffer to the window (integer scaling, letterboxed).
    void endFrame(int fbW, int fbH);
    void setCam(float x, float y) { camX_ = x; camY_ = y; }

    // --- primitives (virtual pixel coordinates, origin top-left) ---
    void rect(float x, float y, float w, float h, Color c);
    void rrect(float x, float y, float w, float h, Color c);  // 2px rounded corner block
    void frame(float x, float y, float w, float h, Color c, float t = 1.0f);
    void hline(float x, float y, float w, Color c) { rect(x, y, w, 1, c); }
    void vline(float x, float y, float h, Color c) { rect(x, y, 1, h, c); }

    // --- textures ---
    void quad(const Texture& t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, Color c);
    // Draws a texture region rotated clockwise by quarterTurns * 90 degrees.
    // x/y/w/h is the destination axis-aligned bounding box (w/h swapped for odd turns).
    void quadRot(const Texture& t, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                 int quarterTurns, Color c = Color());
    void spr(const Texture& t, float x, float y, Color c = Color());
    void sprScaled(const Texture& t, float x, float y, float w, float h, Color c = Color());
    void region(const Texture& t, float sx, float sy, float sw, float sh, float dx, float dy, Color c = Color());
    void regionScaled(const Texture& t, float sx, float sy, float sw, float sh, float dx, float dy, float dw, float dh,
                      Color c = Color());
    void glow(float cx, float cy, float radius, Color c);

    // --- text ---
    float textW(FontId f, const std::string& s, float scale = 1.0f) const;
    void text(FontId f, const std::string& s, float x, float y, Color c, float scale = 1.0f, Align a = Align::Left);
    void textSh(FontId f, const std::string& s, float x, float y, Color c, Color shadow, float scale = 1.0f,
                Align a = Align::Left, float dx = 1, float dy = 1);
    void textOut(FontId f, const std::string& s, float x, float y, Color c, Color outline, float scale = 1.0f,
                 Align a = Align::Left);

    // Saves the current virtual framebuffer as a PNG (nearest-neighbour upscaled).
    bool saveFbo(const std::string& path, int upscale = 3);

    // Shared UI textures (loaded by init()).
    Texture white, glowTex, cards, chips, dealer, icons, font5Tex, font3Tex, titleBg, titleLogo, lobbyBg, tableBg;

private:
    void flush();
    void bindTex(const Texture& t);
    void pushQuad(const Texture& t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, Color c);
    void glyph(FontId f, uint32_t cp, float x, float y, Color c, float scale);
    void setProj(bool fbo);

    struct Vtx {
        float x, y, u, v;
        uint8_t r, g, b, a;
    };
    static constexpr int kMaxVerts = 4 * 8192;

    GLuint prog_ = 0, vao_ = 0, vbo_ = 0, fbo_ = 0, fboTex_ = 0;
    GLint uProj_ = -1, uTex_ = -1;
    std::vector<Vtx> verts_;
    const Texture* curTex_ = nullptr;
    float camX_ = 0, camY_ = 0;
    int fbW_ = 0, fbH_ = 0;
    float projFbo_[16]{}, projFb_[16]{};
    Texture fallback_;
    bool inited_ = false;
};

// Finds an asset file by name; returns empty string if missing.
std::string findAsset(const std::string& name);
