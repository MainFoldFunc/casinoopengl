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
    (void)nosave;

    fxRng = Rng((uint64_t)seed * 0x9E3779B97F4A7C15ULL + 0xC0FFEE1234ULL);
    sim.fxRng = Rng((uint64_t)seed * 0xD1B54A32D192ED03ULL + 0x9E3779B9C0FFEEULL);

    audio.setMusicWanted(true);
    audio.setMuted(startMuted);
    sim.onToast = [this](std::string s, Color c) { this->toast(std::move(s), c); };
    sim.loadTextures();
    sim.startNight();
    sim.screen = Sim::Screen::Title;

    screen = AppScreen::Title;
    showHelp = false;
    fade = 1.0f;
    fadeDir = -1;
    fadeAction = nullptr;
    T = 0;
    parts.clear();
    floats.clear();
    toasts.clear();
    shotRequested = false;
    shotCounter = 0;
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
void App::syncScreenFromSim() {
    AppScreen prev = screen;
    switch (sim.screen) {
        case Sim::Screen::Title: screen = AppScreen::Title; break;
        case Sim::Screen::Story: screen = AppScreen::Story; break;
        case Sim::Screen::Night: screen = AppScreen::Night; break;
        case Sim::Screen::DayAfter: screen = AppScreen::DayAfter; break;
    }
    // Stale night toasts should not bleed into a new night or the day-after
    // screen (which may open with the phone-call/SMS story modal).
    if ((screen == AppScreen::Night || screen == AppScreen::DayAfter) && prev != screen) {
        toasts.clear();
    }
}

void App::update(float dt) {
    this->dt = dt;
    T += dt;
    updateFade(dt);

    if (in.key(GLFW_KEY_F12)) {
        shotRequested = true;
    }
    if (in.key(GLFW_KEY_F1)) {
        showHelp = !showHelp;
        audio.play(Sfx::Click, 0.7f);
    }
    if (showHelp) {
        if (in.key(GLFW_KEY_ESCAPE) || in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) ||
            in.key(GLFW_KEY_SPACE)) {
            showHelp = false;
            audio.play(Sfx::Click, 0.6f);
        }
        updateFx(dt);
        return;
    }

    // Global music toggle (edge-triggered so holding M doesn't spam-toggle).
    if (in.key(GLFW_KEY_M)) {
        bool on = !audio.musicWanted();
        audio.setMusicWanted(on);
        toast(on ? "MUSIC ON" : "MUSIC OFF", pal::lavender);
    }

    // Quit from title.
    if (screen == AppScreen::Title && in.key(GLFW_KEY_ESCAPE)) {
        quit = true;
    }

    switch (screen) {
        case AppScreen::Title: updateTitle(dt); break;
        case AppScreen::Story: updateStory(dt); break;
        case AppScreen::Night: sim.updateNight(dt); break;
        case AppScreen::DayAfter: sim.updateDayAfter(dt); break;
    }
    syncScreenFromSim();
    updateFx(dt);
}

void App::draw() {
    switch (screen) {
        case AppScreen::Title: drawTitle(); break;
        case AppScreen::Story: drawStory(); break;
        case AppScreen::Night: sim.drawNight(); break;
        case AppScreen::DayAfter: sim.drawDayAfter(); break;
    }
    bool narrative = (screen == AppScreen::Story) ||
                     (screen == AppScreen::DayAfter && sim.dayStoryActive);
    if (!narrative) {
        drawFx();
        // The poker panel shows its own result/fine feedback; toasts would
        // overlap its heading at the top-right.
        if (!(screen == AppScreen::Night && sim.miniActive)) drawToasts();
    }
    drawFade();
    if (showHelp) drawHelp();
}

// ===========================================================================
// Title
// ===========================================================================
void App::updateTitle(float dt) {
    titleT += dt;
    auto begin = [&]() {
        sim.beginOpeningStory();
        screen = AppScreen::Story;
        fade = 0.0f;
        fadeDir = 0;
        audio.play(Sfx::Whoosh, 0.5f);
    };
    if (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE)) {
        begin();
    } else if (in.mpressed) {
        // Mouse click anywhere in the window also starts the night.
        begin();
    }
}

void App::drawTitle() {
    sim.drawTitle();
}

// ===========================================================================
// Story / Night / DayAfter (delegated to Sim)
// ===========================================================================
void App::updateStory(float dt) {
    sim.updateStory(dt);
    if (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE) || in.mpressed) {
        sim.advanceStory();
    } else if (in.key(GLFW_KEY_ESCAPE)) {
        sim.skipStory();
    }
}
void App::drawStory() { sim.drawStory(); }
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
    // Stack below the HUD and right-aligned so toasts do not cover the phase
    // bar or the centered Day-After heading.
    float y = 36.0f;
    for (const Toast& t : toasts) {
        float age = t.maxLife - t.life;
        float in = easeOutCubic(clampf(age / 0.22f, 0.0f, 1.0f));
        float a = std::min(clampf(age / 0.15f + 0.15f, 0.0f, 1.0f), clampf(t.life / 0.35f, 0.0f, 1.0f));
        float w = r.textW(FontId::Big, t.s) + 20.0f;
        float x = 474.0f - w;
        float yy = y - (1.0f - in) * 7.0f;
        r.rrect(x, yy, w, 15, Color(8, 5, 16, (uint8_t)(210 * a)));
        r.rrect(x + 1, yy + 1, w - 2, 13, Color(26, 17, 48, (uint8_t)(235 * a)));
        r.hline(x + 4, x + w - 5, yy + 1, ::fade(t.c, 0.75f * a));
        r.hline(x + 4, x + w - 5, yy + 13, ::fade(t.c, 0.35f * a));
        r.text(FontId::Big, t.s, x + w * 0.5f, yy + 4, ::fade(t.c, a), 1.0f, Align::Center);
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
        "WASD / STRZAŁKI  -  RUCH GRACZA",
        "E  -  KONTAKT Z GOŚCIEM (NAPOJ / GRA / ODEJDŹ)",
        "POKER: 1 GOŚĆ  2 DOM  B SPAL  3 STÓŁ  (BŁĄD = KARA)",
        "X  -  ZWIJAMY SIĘ (EWAKUACJA DO DRZWI)",
        "ENTER / SPACJA / KLIK  -  DALEJ W HISTORII",
        "M  -  MUZYKA ON / OFF   F12  -  SCREENSHOT",
        "F1  -  POMOC   ESC  -  POMIŃ HISTORIĘ / WYJŚCIE Z TYTUŁU",
    };
    int yy = py + 42;
    for (const char* s : lines) {
        r.text(FontId::Small, s, 240, yy, hexc(0xcbbbe0), 1.0f, Align::Center);
        yy += 12;
    }
    float pulse = 0.7f + 0.3f * std::fabs(std::sin(T * 3.0f));
    r.text(FontId::Small, "F1 / ESC / ENTER - ZAMKNIJ", 240, py + ph - 14, ::fade(pal::gold, pulse), 1.0f, Align::Center);
}
