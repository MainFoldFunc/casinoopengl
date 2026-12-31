#include "render.h"

#include <unistd.h>

#include <cstdio>
#include <cstring>

#include "gen/font_data.h"
#include "png.h"

namespace {

const char* kVert = R"(#version 330 core
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec4 aCol;
uniform mat4 uProj;
out vec2 vUV;
out vec4 vCol;
void main() {
    vUV = aUV;
    vCol = aCol;
    gl_Position = uProj * vec4(aPos, 0.0, 1.0);
}
)";

const char* kFrag = R"(#version 330 core
in vec2 vUV;
in vec4 vCol;
uniform sampler2D uTex;
out vec4 oCol;
void main() {
    vec4 c = texture(uTex, vUV) * vCol;
    if (c.a < 0.004) discard;
    oCol = c;
}
)";

GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[gl] shader compile error:\n%s\n", log);
    }
    return s;
}

void ortho(float* m, float w, float h) {
    // Maps (0..w, 0..h) with y down to NDC (-1..1, 1..-1). Column-major.
    float v[16] = {2.0f / w, 0, 0, 0, 0, -2.0f / h, 0, 0, 0, 0, -1, 0, -1, 1, 0, 1};
    std::memcpy(m, v, sizeof(v));
}

std::string exeDir() {
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return ".";
    buf[n] = 0;
    std::string s(buf);
    size_t p = s.find_last_of('/');
    return p == std::string::npos ? "." : s.substr(0, p);
}

}  // namespace

std::string findAsset(const std::string& name) {
    if (!name.empty() && name[0] == '/') return name;
    std::vector<std::string> cands;
    if (const char* env = std::getenv("VELVET_ASSETS")) cands.push_back(std::string(env) + "/" + name);
    cands.push_back("assets/" + name);
    std::string ed = exeDir();
    cands.push_back(ed + "/assets/" + name);
    cands.push_back(ed + "/../assets/" + name);
    for (const auto& c : cands) {
        if (access(c.c_str(), R_OK) == 0) return c;
    }
    return "";
}

Texture Renderer::loadTexture(const std::string& name) {
    std::string path = findAsset(name);
    Image img;
    if (path.empty() || !loadPng(path, img)) {
        std::fprintf(stderr, "[tex] failed to load '%s'\n", name.c_str());
        return fallback_;
    }
    Texture t;
    t.w = img.w;
    t.h = img.h;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

bool Renderer::init() {
    // shader
    GLuint vs = compile(GL_VERTEX_SHADER, kVert);
    GLuint fs = compile(GL_FRAGMENT_SHADER, kFrag);
    prog_ = glCreateProgram();
    glAttachShader(prog_, vs);
    glAttachShader(prog_, fs);
    glLinkProgram(prog_);
    GLint ok = 0;
    glGetProgramiv(prog_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(prog_, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[gl] program link error:\n%s\n", log);
        return false;
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    uProj_ = glGetUniformLocation(prog_, "uProj");
    uTex_ = glGetUniformLocation(prog_, "uTex");

    // geometry
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(Vtx) * kMaxVerts), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)(sizeof(float) * 2));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), (void*)(sizeof(float) * 4));
    glBindVertexArray(0);

    // FBO (480x270 RGBA8)
    glGenTextures(1, &fboTex_);
    glBindTexture(GL_TEXTURE_2D, fboTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, VW, VH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTex_, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[gl] FBO incomplete\n");
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    ortho(projFbo_, (float)VW, (float)VH);
    verts_.reserve(kMaxVerts);

    // white texel
    uint8_t px[4] = {255, 255, 255, 255};
    glGenTextures(1, &white.id);
    glBindTexture(GL_TEXTURE_2D, white.id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    white.w = white.h = 1;

    // magenta fallback
    uint8_t fb[4] = {255, 0, 255, 255};
    glGenTextures(1, &fallback_.id);
    glBindTexture(GL_TEXTURE_2D, fallback_.id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, fb);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    fallback_.w = fallback_.h = 1;

    // assets
    glowTex = loadTexture("glow.png");
    cards = loadTexture("cards.png");
    chips = loadTexture("chips.png");
    dealer = loadTexture("dealer.png");
    icons = loadTexture("icons.png");
    font5Tex = loadTexture("font5.png");
    font3Tex = loadTexture("font3.png");
    titleBg = loadTexture("title_bg.png");
    if (!findAsset("title_logo.png").empty()) titleLogo = loadTexture("title_logo.png");
    lobbyBg = loadTexture("lobby_bg.png");
    tableBg = loadTexture("table_bg.png");

    inited_ = true;
    return true;
}

void Renderer::shutdown() {
    if (!inited_) return;
    inited_ = false;
    glDeleteProgram(prog_);
    glDeleteFramebuffers(1, &fbo_);
    glDeleteTextures(1, &fboTex_);
    glDeleteVertexArrays(1, &vao_);
    glDeleteBuffers(1, &vbo_);
}

void Renderer::beginFrame() {
    verts_.clear();
    curTex_ = nullptr;
    camX_ = camY_ = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, VW, VH);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(0.03f, 0.02f, 0.06f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(prog_);
    glUniformMatrix4fv(uProj_, 1, GL_FALSE, projFbo_);
    glUniform1i(uTex_, 0);
    glActiveTexture(GL_TEXTURE0);
}

void Renderer::endFrame(int fbW, int fbH) {
    flush();
    fbW_ = fbW;
    fbH_ = fbH;
    ortho(projFb_, (float)fbW, (float)fbH);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbW, fbH);
    glDisable(GL_BLEND);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(prog_);
    glUniformMatrix4fv(uProj_, 1, GL_FALSE, projFb_);
    int scale = std::max(1, std::min(fbW / VW, fbH / VH));
    float dw = (float)(VW * scale), dh = (float)(VH * scale);
    float dx = std::floor((fbW - dw) * 0.5f), dy = std::floor((fbH - dh) * 0.5f);
    glBindTexture(GL_TEXTURE_2D, fboTex_);
    // The FBO is rendered top-down into GL's bottom-up texture space, so v=1 is the scene's top row.
    Vtx v[4] = {{dx, dy, 0, 1, 255, 255, 255, 255},
                {dx + dw, dy, 1, 1, 255, 255, 255, 255},
                {dx + dw, dy + dh, 1, 0, 255, 255, 255, 255},
                {dx, dy + dh, 0, 0, 255, 255, 255, 255}};
    // push FBO texture directly (flush() would reset curTex_ and skip since main batch empty)
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(v), v);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    glBindVertexArray(0);
    glEnable(GL_BLEND);
}

void Renderer::flush() {
    if (verts_.empty() || !curTex_) {
        verts_.clear();
        return;
    }
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(verts_.size() * sizeof(Vtx)), verts_.data());
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts_.size());
    glBindVertexArray(0);
    verts_.clear();
}

void Renderer::bindTex(const Texture& t) {
    if (curTex_ == &t) return;
    flush();
    curTex_ = &t;
    glBindTexture(GL_TEXTURE_2D, t.id);
}

void Renderer::pushQuad(const Texture& t, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                        Color c) {
    bindTex(t);
    if ((int)verts_.size() + 6 > kMaxVerts) flush();
    float fx = std::floor(x + 0.5f + camX_), fy = std::floor(y + 0.5f + camY_);
    float fw = std::floor(w + 0.5f), fh = std::floor(h + 0.5f);
    if (fw <= 0 || fh <= 0) return;
    Vtx a{fx, fy, u0, v0, c.r, c.g, c.b, c.a};
    Vtx b{fx + fw, fy, u1, v0, c.r, c.g, c.b, c.a};
    Vtx d{fx + fw, fy + fh, u1, v1, c.r, c.g, c.b, c.a};
    Vtx e{fx, fy + fh, u0, v1, c.r, c.g, c.b, c.a};
    verts_.push_back(a);
    verts_.push_back(b);
    verts_.push_back(d);
    verts_.push_back(a);
    verts_.push_back(d);
    verts_.push_back(e);
}

void Renderer::rect(float x, float y, float w, float h, Color c) {
    pushQuad(white, x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, c);
}

void Renderer::rrect(float x, float y, float w, float h, Color c) {
    if (w < 4 || h < 4) {
        rect(x, y, w, h, c);
        return;
    }
    rect(x + 2, y, w - 4, 1, c);
    rect(x + 1, y + 1, w - 2, 1, c);
    rect(x, y + 2, w, h - 4, c);
    rect(x + 1, y + h - 2, w - 2, 1, c);
    rect(x + 2, y + h - 1, w - 4, 1, c);
}

void Renderer::frame(float x, float y, float w, float h, Color c, float t) {
    rect(x, y, w, t, c);
    rect(x, y + h - t, w, t, c);
    rect(x, y + t, t, h - 2 * t, c);
    rect(x + w - t, y + t, t, h - 2 * t, c);
}

void Renderer::quad(const Texture& t, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                    Color c) {
    pushQuad(t, x, y, w, h, u0, v0, u1, v1, c);
}

void Renderer::quadRot(const Texture& t, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                       int quarterTurns, Color c) {
    quarterTurns = ((quarterTurns % 4) + 4) % 4;
    if (quarterTurns == 0) {
        pushQuad(t, x, y, w, h, u0, v0, u1, v1, c);
        return;
    }
    bindTex(t);
    if ((int)verts_.size() + 6 > kMaxVerts) flush();
    float fx = std::floor(x + 0.5f + camX_), fy = std::floor(y + 0.5f + camY_);
    float fw = std::floor(w + 0.5f), fh = std::floor(h + 0.5f);
    if (fw <= 0 || fh <= 0) return;
    // Source UV corners in clockwise order: TL, TR, BR, BL.
    const float us[4] = {u0, u1, u1, u0};
    const float vs[4] = {v0, v0, v1, v1};
    const float xs[4] = {fx, fx + fw, fx + fw, fx};
    const float ys[4] = {fy, fy, fy + fh, fy + fh};
    Vtx p[4];
    for (int i = 0; i < 4; ++i) {
        int si = (i - quarterTurns + 4) % 4;
        p[i] = {xs[i], ys[i], us[si], vs[si], c.r, c.g, c.b, c.a};
    }
    verts_.push_back(p[0]);
    verts_.push_back(p[1]);
    verts_.push_back(p[2]);
    verts_.push_back(p[0]);
    verts_.push_back(p[2]);
    verts_.push_back(p[3]);
}

void Renderer::spr(const Texture& t, float x, float y, Color c) { pushQuad(t, x, y, (float)t.w, (float)t.h, 0, 0, 1, 1, c); }

void Renderer::sprScaled(const Texture& t, float x, float y, float w, float h, Color c) {
    pushQuad(t, x, y, w, h, 0, 0, 1, 1, c);
}

void Renderer::region(const Texture& t, float sx, float sy, float sw, float sh, float dx, float dy, Color c) {
    float iw = 1.0f / t.w, ih = 1.0f / t.h;
    pushQuad(t, dx, dy, sw, sh, sx * iw, sy * ih, (sx + sw) * iw, (sy + sh) * ih, c);
}

void Renderer::regionScaled(const Texture& t, float sx, float sy, float sw, float sh, float dx, float dy, float dw,
                            float dh, Color c) {
    float iw = 1.0f / t.w, ih = 1.0f / t.h;
    pushQuad(t, dx, dy, dw, dh, sx * iw, sy * ih, (sx + sw) * iw, (sy + sh) * ih, c);
}

void Renderer::glow(float cx, float cy, float radius, Color c) {
    pushQuad(glowTex, cx - radius, cy - radius, radius * 2, radius * 2, 0, 0, 1, 1, c);
}

namespace {

// Decodes one UTF-8 code point from s starting at i (advances i).
uint32_t nextUtf8(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i++];
    if (c < 0x80) return c;
    int extra = 0;
    uint32_t cp = 0;
    if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
    else return '?';
    for (int k = 0; k < extra; ++k) {
        if (i >= s.size()) return '?';
        unsigned char cc = (unsigned char)s[i++];
        if ((cc & 0xC0) != 0x80) return '?';
        cp = (cp << 6) | (cc & 0x3F);
    }
    return cp;
}

// Maps a Unicode code point to the font atlas slot. The atlas has 95 ASCII
// slots (32..126) followed by 9 uppercase Polish letters and an ellipsis.
int fontSlot(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') cp -= 32;
    switch (cp) {  // lowercase Polish -> uppercase slot
        case 0x105: cp = 0x104; break;
        case 0x107: cp = 0x106; break;
        case 0x119: cp = 0x118; break;
        case 0x142: cp = 0x141; break;
        case 0x144: cp = 0x143; break;
        case 0xF3:  cp = 0xD3;  break;
        case 0x15B: cp = 0x15A; break;
        case 0x17A: cp = 0x179; break;
        case 0x17C: cp = 0x17B; break;
    }
    if (cp >= 32 && cp <= 126) return (int)cp - 32;
    static const uint32_t extra[10] = {0x104, 0x106, 0x118, 0x141, 0x143, 0xD3, 0x15A, 0x179, 0x17B, 0x2026};
    for (int k = 0; k < 10; ++k)
        if (cp == extra[k]) return 95 + k;
    return '?' - 32;
}

}  // namespace

void Renderer::glyph(FontId f, uint32_t cp, float x, float y, Color c, float scale) {
    int idx = fontSlot(cp);
    const int cols = 16;
    int cellW, cellH;
    Texture* tex;
    if (f == FontId::Big) {
        cellW = 8;
        cellH = 8;
        tex = &font5Tex;
    } else {
        cellW = 4;
        cellH = 8;  // rows 0..1 reserved for accents above the 5px body
        tex = &font3Tex;
    }
    int gx = (idx % cols) * cellW, gy = (idx / cols) * cellH;
    float iw = 1.0f / tex->w, ih = 1.0f / tex->h;
    // Small-font glyphs have two leading rows (accent + blank); draw the
    // cell two pixels higher so the body stays on the caller's baseline.
    float dy = (f == FontId::Small) ? y - 2.0f * scale : y;
    pushQuad(*tex, x, dy, cellW * scale, cellH * scale, gx * iw, gy * ih, (gx + cellW) * iw, (gy + cellH) * ih, c);
}

float Renderer::textW(FontId f, const std::string& s, float scale) const {
    if (s.empty()) return 0;
    float w = 0;
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = nextUtf8(s, i);
        int idx = fontSlot(cp);
        if (f == FontId::Big) {
            w += kFont5Adv[idx];
        } else {
            w += 4;
        }
    }
    w -= 1;  // no trailing gap
    return w * scale;
}

void Renderer::text(FontId f, const std::string& s, float x, float y, Color c, float scale, Align a) {
    float w = textW(f, s, scale);
    float cx = x;
    if (a == Align::Center) cx -= std::floor(w * 0.5f);
    else if (a == Align::Right) cx -= w;
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = nextUtf8(s, i);
        glyph(f, cp, cx, y, c, scale);
        int idx = fontSlot(cp);
        int adv = (f == FontId::Big) ? kFont5Adv[idx] : 4;
        cx += adv * scale;
    }
}

void Renderer::textSh(FontId f, const std::string& s, float x, float y, Color c, Color shadow, float scale, Align a,
                      float dx, float dy) {
    text(f, s, x + dx, y + dy, shadow, scale, a);
    text(f, s, x, y, c, scale, a);
}

void Renderer::textOut(FontId f, const std::string& s, float x, float y, Color c, Color outline, float scale,
                       Align a) {
    for (int oy = -1; oy <= 1; ++oy)
        for (int ox = -1; ox <= 1; ++ox)
            if (ox || oy) text(f, s, x + ox, y + oy, outline, scale, a);
    text(f, s, x, y, c, scale, a);
}

bool Renderer::saveFbo(const std::string& path, int upscale) {
    flush();
    std::vector<uint8_t> px((size_t)VW * VH * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, VW, VH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    int W = VW * upscale, H = VH * upscale;
    std::vector<uint8_t> out((size_t)W * H * 4);
    for (int y = 0; y < H; ++y) {
        int sy = VH - 1 - y / upscale;
        for (int x = 0; x < W; ++x) {
            int sx = x / upscale;
            const uint8_t* sp = &px[((size_t)sy * VW + sx) * 4];
            uint8_t* dp = &out[((size_t)y * W + x) * 4];
            dp[0] = sp[0];
            dp[1] = sp[1];
            dp[2] = sp[2];
            dp[3] = 255;
        }
    }
    bool ok = savePng(path, W, H, out.data());
    if (!ok) std::fprintf(stderr, "[png] failed to save %s\n", path.c_str());
    return ok;
}
