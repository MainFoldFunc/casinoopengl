#include "app.h"

#include <cmath>
#include <cstdio>
#include <cstring>

void Input::clearEdges() {
    std::memset(pressed, 0, sizeof(pressed));
    std::memset(released, 0, sizeof(released));
    mpressed = mreleased = false;
}

// ===========================================================================
// Lifecycle
// ===========================================================================
void App::boot(bool fresh, uint32_t seed, bool nosave, bool startMuted) {
    (void)fresh;
    (void)seed;
    (void)nosave;
    (void)startMuted;

    audio.setMusicWanted(true);
    sim.onToast = [this](std::string s, Color c) { this->toast(std::move(s), c); };
    sim.loadTextures();
    sim.startNight();

    screen = AppScreen::Title;
    showHelp = false;
    fade = 1.0f;
    fadeDir = -1;
    fadeAction = nullptr;
    T = 0;
    parts.clear();
    floats.clear();
    toasts.clear();
}

void App::updateFade(float dt) {
    if (fadeDir > 0) {
        fade += dt / 0.20f;
        if (fade >= 1.0f) {
            fade = 1.0f;
            if (fadeAction) {
                auto fn = fadeAction;
                fadeAction = nullptr;
                fn();
            }
            fadeDir = -1;
        }
    } else if (fadeDir < 0) {
        fade -= dt / 0.28f;
        if (fade <= 0.0f) {
            fade = 0.0f;
            fadeDir = 0;
        }
    }
}

void App::drawFade() {
    if (fade > 0.002f) r.rect(0, 0, VW, VH, Color(4, 2, 10, (uint8_t)clampf(fade * 255.0f, 0, 255)));
}

// ===========================================================================
// Main update / draw
// ===========================================================================
void App::update(float dt) {
    this->dt = dt;
    T += dt;
    updateFade(dt);

    if (in.key(GLFW_KEY_F1)) {
        showHelp = !showHelp;
        audio.play(Sfx::Click, 0.7f);
    }
    if (showHelp) {
        updateFx(dt);
        return;
    }

    // Global music toggle.
    if (in.keyDown(GLFW_KEY_M)) {
        bool on = !audio.musicWanted();
        audio.setMusicWanted(on);
        toast(on ? "MUSIC ON" : "MUSIC OFF", pal::lavender);
    }

    // Quit from title.
    if (screen == AppScreen::Title && in.keyDown(GLFW_KEY_ESCAPE)) {
        quit = true;
    }

    switch (screen) {
        case AppScreen::Title: updateTitle(dt); break;
        case AppScreen::Night: sim.update(dt); break;
        case AppScreen::DayAfter: sim.update(dt); break;
    }
    updateFx(dt);
}

void App::draw() {
    switch (screen) {
        case AppScreen::Title: drawTitle(); break;
        case AppScreen::Night: sim.draw(); break;
        case AppScreen::DayAfter: sim.draw(); break;
    }
    drawFx();
    drawToasts();
    drawFade();
    if (showHelp) drawHelp();
}

// ===========================================================================
// Title
// ===========================================================================
void App::updateTitle(float dt) {
    titleT += dt;
    if (in.keyDown(GLFW_KEY_ENTER) || in.keyDown(GLFW_KEY_KP_ENTER) || in.keyDown(GLFW_KEY_SPACE)) {
        screen = AppScreen::Night;
        sim.startNight();
        fade = 0.0f;
        fadeDir = 0;
        audio.play(Sfx::Whoosh, 0.5f);
    }
}

void App::drawTitle() {
    sim.drawTitle();
}

// ===========================================================================
// Night / DayAfter (delegated to Sim)
// ===========================================================================
void App::updateNight(float dt) { (void)dt; }
void App::drawNight() {}
void App::updateDayAfter(float dt) { (void)dt; }
void App::drawDayAfter() {}

// ===========================================================================
// FX
// ===========================================================================
void App::toast(const std::string& text, Color c) {
    Toast t;
    t.s = text;
    t.c = c;
    t.maxLife = 2.6f;
    t.life = t.maxLife;
    toasts.push_back(t);
    if (toasts.size() > 4) toasts.erase(toasts.begin());
}

void App::spawnFloat(float x, float y, const std::string& text, Color c, float scale, FontId font, float life) {
    FloatText f;
    f.x = x;
    f.y = y;
    f.s = text;
    f.c = c;
    f.scale = scale;
    f.font = font;
    f.life = life;
    f.maxLife = life;
    f.vy = -16.0f;
    floats.push_back(f);
}

void App::spawnSparkles(float cx, float cy, int n, Color c, float speed) {
    for (int i = 0; i < n; ++i) {
        Particle p;
        float a = fxRng.range(0.0f, 6.28318f);
        float sp = speed * fxRng.range(0.25f, 1.0f);
        p.x = cx + fxRng.range(-3.0f, 3.0f);
        p.y = cy + fxRng.range(-3.0f, 3.0f);
        p.vx = std::cos(a) * sp;
        p.vy = std::sin(a) * sp - 8.0f;
        p.grav = 26.0f;
        p.drag = 1.4f;
        p.life = p.maxLife = fxRng.range(0.35f, 0.85f);
        p.c = c;
        if (i % 3 == 0) {
            p.kind = 0;
            p.size = (float)(1 + (int)fxRng.range(2));
        } else {
            p.kind = 1;
            p.size = fxRng.range(3.0f, 6.0f);
        }
        if (parts.size() < 900) parts.push_back(p);
    }
}

void App::updateFx(float dt) {
    for (size_t i = 0; i < parts.size();) {
        Particle& p = parts[i];
        p.life -= dt;
        if (p.life <= 0) {
            parts.erase(parts.begin() + (long)i);
            continue;
        }
        p.phase += dt * 6.5f;
        p.x += p.vx * dt + (p.kind == 2 ? std::sin(p.phase) * p.sway * dt * 2.2f : 0.0f);
        p.y += p.vy * dt;
        p.vy += p.grav * dt;
        p.vx *= std::max(0.0f, 1.0f - p.drag * dt);
        ++i;
    }
    for (size_t i = 0; i < floats.size();) {
        FloatText& f = floats[i];
        f.life -= dt;
        f.y += f.vy * dt;
        f.vy += 22.0f * dt;
        if (f.life <= 0) floats.erase(floats.begin() + (long)i);
        else ++i;
    }
    for (size_t i = 0; i < toasts.size();) {
        toasts[i].life -= dt;
        if (toasts[i].life <= 0) toasts.erase(toasts.begin() + (long)i);
        else ++i;
    }
}

void App::drawFx() {
    for (const Particle& p : parts) {
        float a = clampf(p.life / std::min(0.35f, p.maxLife), 0.0f, 1.0f);
        Color c = ::fade(p.c, a);
        if (p.kind == 0) {
            r.rect(p.x, p.y, p.size, p.size, c);
        } else if (p.kind == 1) {
            r.glow(p.x, p.y, p.size, c);
        } else if (p.kind == 2) {
            float flutter = 0.35f + 0.65f * std::fabs(std::sin(p.phase));
            float h = std::max(1.0f, p.size * flutter);
            r.rect(p.x, p.y, p.size, h, c);
        }
    }
    for (const FloatText& f : floats) {
        float a = clampf(f.life / 0.4f, 0.0f, 1.0f);
        Color c = ::fade(f.c, a);
        Color sh = Color(10, 6, 18, (uint8_t)(150 * a));
        r.textSh(f.font, f.s, f.x, f.y, c, sh, f.scale, Align::Center, 1, 1);
    }
}

void App::drawToasts() {
    float y = 23.0f;
    for (const Toast& t : toasts) {
        float age = t.maxLife - t.life;
        float in = easeOutCubic(clampf(age / 0.22f, 0.0f, 1.0f));
        float a = std::min(clampf(age / 0.15f + 0.15f, 0.0f, 1.0f), clampf(t.life / 0.35f, 0.0f, 1.0f));
        float w = r.textW(FontId::Big, t.s) + 20.0f;
        float x = 240.0f - w * 0.5f;
        float yy = y - (1.0f - in) * 7.0f;
        r.rrect(x, yy, w, 15, Color(8, 5, 16, (uint8_t)(210 * a)));
        r.rrect(x + 1, yy + 1, w - 2, 13, Color(26, 17, 48, (uint8_t)(235 * a)));
        r.hline(x + 4, x + w - 5, yy + 1, ::fade(t.c, 0.75f * a));
        r.hline(x + 4, x + w - 5, yy + 13, ::fade(t.c, 0.35f * a));
        r.text(FontId::Big, t.s, 240, yy + 4, ::fade(t.c, a), 1.0f, Align::Center);
        y += 18.0f;
    }
}

void App::drawHelp() {
    r.rect(0, 0, VW, VH, Color(4, 2, 10, 185));
    int px = 52, py = 20, pw = 376, ph = 230;
    r.rrect(px + 2, py + 3, pw, ph, Color(3, 2, 8, 120));
    r.rrect(px, py, pw, ph, pal::ink);
    r.rrect(px + 1, py + 1, pw - 2, ph - 2, pal::gold3);
    r.rrect(px + 2, py + 2, pw - 4, ph - 4, pal::plum2);
    r.textSh(FontId::Big, "KONTROLA", 240, py + 10, pal::gold, hexc(0x0e0819), 1.8f, Align::Center);
    r.text(FontId::Big, "KONTROLA", 240, py + 10, pal::gold, 1.8f, Align::Center);
    r.hline(px + 16, px + pw - 17, py + 28, withA(pal::gold3, 150));
    r.hline(px + 16, px + pw - 17, py + 29, Color(0, 0, 0, 80));

    const char* lines[] = {
        "WASD / STRZALKI  -  RUCH GRACZA",
        "E  -  KONTAKT Z GOSciem (NAPOJ / GRE / ODEJDZ)",
        "C  -  POBIERZ PROWIZJE (PRZY STOLE)",
        "X  -  ZWIJAMY SIE (EWAKUACJA DO DRZWI)",
        "M  -  MUZYKA ON / OFF",
        "F1  -  POMOC   ESC  -  TYLKO TYTUL: WYJSCIE",
    };
    int yy = py + 42;
    for (const char* s : lines) {
        r.text(FontId::Small, s, 240, yy, hexc(0xcbbbe0), 0.9f, Align::Center);
        yy += 12;
    }
    float pulse = 0.7f + 0.3f * std::fabs(std::sin(T * 3.0f));
    r.text(FontId::Small, "F1 / ESC / ENTER - ZAMKNIJ", 240, py + ph - 14, ::fade(pal::gold, pulse), 1.0f, Align::Center);
}
