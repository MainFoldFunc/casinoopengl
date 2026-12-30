#include "app.h"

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
    seed_ = seed ? seed : 1;
    save = SaveData{};
    save.nosave = nosave;
    if (!fresh) save.load();
    applySaveToGame();
    audio.setMusicWanted(save.music && !startMuted);
    audio.setMuted(startMuted || !save.sound);
    bankrollShown = (float)game.bankroll;
    screen = Screen::Title;
    showHelp = false;
    fade = 1.0f;
    fadeDir = -1;
    fadeAction = nullptr;
    T = 0;
    parts.clear();
    floats.clear();
    chipFlies.clear();
    toasts.clear();
}

void App::applySaveToGame() {
    game.init(seed_, save.bankroll);
    game.stats.lifetimeWager = save.lifetimeWager;
    game.stats.hands = save.hands;
    game.stats.wins = save.wins;
    game.stats.losses = save.losses;
    game.stats.pushes = save.pushes;
    game.stats.blackjacks = save.blackjacks;
    game.stats.bestWin = save.bestWin;
    game.events.clear();
    prevUnlocked = save.unlockedBacks();
    resetTableVisuals();
    bankrollShown = (float)game.bankroll;
}

void App::syncSave(bool write, bool notify) {
    save.bankroll = game.bankroll;
    save.lifetimeWager = game.stats.lifetimeWager;
    save.hands = game.stats.hands;
    save.wins = game.stats.wins;
    save.losses = game.stats.losses;
    save.pushes = game.stats.pushes;
    save.blackjacks = game.stats.blackjacks;
    save.bestWin = game.stats.bestWin;
    int unlocked = save.unlockedBacks();
    if (save.cardBack < 0 || save.cardBack >= kNumCardBacks) save.cardBack = 0;
    if (!save.backUnlocked(save.cardBack)) save.cardBack = 0;
    if (notify && unlocked > prevUnlocked) {
        int idx = unlocked - 1;
        toast(std::string("NEW CARD BACK UNLOCKED: ") + kBackNames[idx], hexc(kBackColors[idx]));
        audio.play(Sfx::Comp, 0.85f);
        if (screen == Screen::Table) {
            // celebratory sparkles around the HUD
            spawnSparkles(432, 12, 10, hexc(kBackColors[idx]), 55.0f);
        }
    }
    prevUnlocked = unlocked;
    if (write) save.save();
}

void App::transition(std::function<void()> fn) {
    if (fadeDir != 0) return;
    fadeAction = std::move(fn);
    fadeDir = 1;
    audio.play(Sfx::Whoosh, 0.38f);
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

    // bankroll roll-up
    {
        float diff = (float)game.bankroll - bankrollShown;
        if (std::fabs(diff) < 0.6f) bankrollShown = (float)game.bankroll;
        else bankrollShown += diff * std::min(1.0f, dt * 7.0f);
    }

    if (in.key(GLFW_KEY_F1)) {
        showHelp = !showHelp;
        audio.play(Sfx::Click, 0.7f);
    }
    if (showHelp) {
        helpAnim = std::min(1.0f, helpAnim + dt / 0.14f);
        if (in.key(GLFW_KEY_ESCAPE) || in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE)) {
            showHelp = false;
            audio.play(Sfx::Click, 0.7f);
        }
        updateFx(dt);
        return;
    }
    helpAnim = 0;

    // global music toggle
    if (in.key(GLFW_KEY_M)) {
        save.music = !save.music;
        audio.setMusicWanted(save.music);
        save.save();
        toast(save.music ? "MUSIC ON" : "MUSIC OFF", pal::lavender);
    }

    switch (screen) {
        case Screen::Title: updateTitle(dt); break;
        case Screen::Lobby: updateLobby(dt); break;
        case Screen::Table: updateTable(dt); break;
    }
    updateFx(dt);
}

void App::draw() {
    switch (screen) {
        case Screen::Title: drawTitle(); break;
        case Screen::Lobby: drawLobby(); break;
        case Screen::Table: drawTable(); break;
    }
    drawFx();
    drawToasts();
    drawFade();
    if (showHelp) drawHelp();
}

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
    if (toasts.size() > 3) toasts.erase(toasts.begin());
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

void App::spawnConfetti(int n, float cx, float cy, float spread, float upSpeed) {
    static const Color cols[7] = {pal::pink,       pal::gold, pal::cyan, pal::mint,
                                  pal::cream,      hexc(0xff8a3c), Color(255, 255, 255, 255)};
    for (int i = 0; i < n; ++i) {
        if (parts.size() >= 900) return;
        Particle p;
        p.kind = 2;
        p.x = cx + fxRng.range(-spread, spread);
        p.y = cy + fxRng.range(-spread * 0.25f, spread * 0.25f);
        p.vx = fxRng.range(-spread * 1.9f, spread * 1.9f);
        p.vy = -fxRng.range(upSpeed * 0.30f, upSpeed);
        p.grav = 150.0f;
        p.drag = 0.75f;
        p.life = p.maxLife = fxRng.range(1.5f, 2.8f);
        p.size = (float)(2 + (int)fxRng.range(3));
        p.phase = fxRng.range(0.0f, 6.28f);
        p.sway = fxRng.range(-18.0f, 18.0f);
        p.c = cols[(int)fxRng.range(7)];
        parts.push_back(p);
    }
}

void App::spawnChipFly(float x0, float y0, float x1, float y1, int denom, float delay, float dur, bool fadeOut, float arc) {
    FlyChip f;
    f.x0 = x0;
    f.y0 = y0;
    f.x1 = x1;
    f.y1 = y1;
    f.denom = denom;
    f.delay = delay;
    f.dur = dur;
    f.fadeOut = fadeOut;
    f.arc = arc;
    chipFlies.push_back(f);
}

void App::updateFx(float dt) {
    // chip flights
    for (size_t i = 0; i < chipFlies.size();) {
        FlyChip& f = chipFlies[i];
        if (f.delay > 0) f.delay -= dt;
        else f.t += dt;
        if (f.t >= f.dur + (f.fadeOut ? 0.12f : 0.0f)) {
            chipFlies.erase(chipFlies.begin() + (long)i);
        } else {
            ++i;
        }
    }
    // particles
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
    // floating texts
    for (size_t i = 0; i < floats.size();) {
        FloatText& f = floats[i];
        f.life -= dt;
        f.y += f.vy * dt;
        f.vy += 22.0f * dt;
        if (f.life <= 0) floats.erase(floats.begin() + (long)i);
        else ++i;
    }
    // toasts
    for (size_t i = 0; i < toasts.size();) {
        toasts[i].life -= dt;
        if (toasts[i].life <= 0) toasts.erase(toasts.begin() + (long)i);
        else ++i;
    }
}

void App::drawFx() {
    // chip flights
    for (const FlyChip& f : chipFlies) {
        if (f.delay > 0) continue;
        float u = clampf(f.t / f.dur, 0.0f, 1.0f);
        float e = easeOutCubic(u);
        float x = lerpf(f.x0, f.x1, e);
        float y = lerpf(f.y0, f.y1, e) - std::sin(u * 3.14159f) * f.arc;
        float a = 1.0f;
        if (f.fadeOut) a = 1.0f - clampf((f.t - f.dur * 0.55f) / (f.dur * 0.45f), 0.0f, 1.0f);
        if (f.fadeOut) a *= 1.0f - 0.15f * u;
        Color tint(255, 255, 255, (uint8_t)(clampf(a, 0.0f, 1.0f) * 255.0f));
        r.region(r.chips, f.denom * 16, 0, 16, 16, x - 8, y - 8, tint);
    }
    // particles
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
            r.rect(p.x, p.y, p.size, 1, ::fade(mixc(c, Color(255, 255, 255, 255), 0.35f), a));
        } else if (p.kind == 3) {
            r.region(r.icons, p.icon * 12, 0, 12, 12, p.x - 6, p.y - 6, c);
        }
    }
    // floating texts
    for (const FloatText& f : floats) {
        float a = clampf(f.life / 0.4f, 0.0f, 1.0f);
        float pop = f.maxLife - f.life < 0.1f ? 0.0f : 1.0f;
        (void)pop;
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

// ===========================================================================
// Shared UI widgets
// ===========================================================================
void App::drawPanel(int x, int y, int w, int h, Color fill, Color border, bool shadow) {
    if (shadow) r.rrect(x + 2, y + 3, w, h, Color(3, 2, 8, 120));
    r.rrect(x, y, w, h, hexc(0x08050f));
    r.rrect(x + 1, y + 1, w - 2, h - 2, border);
    r.rrect(x + 2, y + 2, w - 4, h - 4, fill);
    r.hline(x + 5, x + w - 6, y + 3, withA(mixc(fill, Color(255, 255, 255, 255), 0.14f), 255));
    // corner studs
    Color stud = mixc(border, Color(255, 255, 255, 255), 0.45f);
    r.rect(x + 2, y + 2, 1, 1, stud);
    r.rect(x + w - 3, y + 2, 1, 1, stud);
    r.rect(x + 2, y + h - 3, 1, 1, stud);
    r.rect(x + w - 3, y + h - 3, 1, 1, stud);
}

void App::drawPill(int x, int y, int w, int h, Color fill, Color border) {
    if (w < 4 || h < 4) {
        r.rect(x, y, w, h, fill);
        return;
    }
    r.rrect(x, y, w, h, border);
    r.rrect(x + 1, y + 1, w - 2, h - 2, fill);
}

void App::drawIcon(int iconIdx, int x, int y, Color c) {
    r.region(r.icons, iconIdx * kIconSize, 0, kIconSize, kIconSize, x, y, c);
}

bool App::uiButton(int x, int y, int w, int h, const char* label, const char* hint, int style, bool enabled,
                   int labelScale) {
    bool hover = enabled && in.mouseIn((float)x, (float)y, (float)w, (float)h);
    bool pressed = hover && in.mdown;
    Color cInk = hexc(0x08050f);
    Color cBorder, cFill, cHi, cLo, cText, cHint, cSh;
    if (style == 0) {  // primary gold
        if (!enabled) {
            cBorder = hexc(0x4a3c30);
            cFill = hexc(0x6a5a46);
            cHi = hexc(0x857150);
            cLo = hexc(0x463b2c);
            cText = hexc(0x33291f);
            cHint = hexc(0x33291f);
            cSh = cHi;
        } else {
            cBorder = hexc(0x4a2a0c);
            cFill = pressed ? hexc(0xdb9c2e) : (hover ? hexc(0xffd05c) : hexc(0xf0b83c));
            cHi = hexc(0xffeaa4);
            cLo = hexc(0xc9862a);
            cText = hexc(0x2a1408);
            cHint = hexc(0x6b4312);
            cSh = hexc(0xffe08a);
        }
    } else if (style == 1) {  // secondary plum
        if (!enabled) {
            cBorder = hexc(0x3a3048);
            cFill = hexc(0x221a31);
            cHi = hexc(0x2c223e);
            cLo = hexc(0x181221);
            cText = hexc(0x655878);
            cHint = hexc(0x514667);
            cSh = hexc(0x0e0819);
        } else {
            cBorder = hover ? hexc(0xffd866) : hexc(0x6b5a86);
            cFill = pressed ? hexc(0x2a2044) : (hover ? hexc(0x3e2e63) : hexc(0x2c2047));
            cHi = hexc(0x4c3a70);
            cLo = hexc(0x1a1330);
            cText = hover ? hexc(0xfff6e0) : hexc(0xf6ead2);
            cHint = hexc(0xa493bd);
            cSh = hexc(0x0e0819);
        }
    } else {  // danger crimson
        if (!enabled) {
            cBorder = hexc(0x40303c);
            cFill = hexc(0x2a1c2a);
            cHi = hexc(0x372636);
            cLo = hexc(0x1c121d);
            cText = hexc(0x655068);
            cHint = hexc(0x514058);
            cSh = hexc(0x0e0819);
        } else {
            cBorder = hover ? hexc(0xff9ab0) : hexc(0x6e2030);
            cFill = pressed ? hexc(0xa42a44) : (hover ? hexc(0xd84462) : hexc(0xb83450));
            cHi = hexc(0xea6a84);
            cLo = hexc(0x7e1e34);
            cText = hexc(0xfff3e6);
            cHint = hexc(0xffc6d0);
            cSh = hexc(0x3a0c18);
        }
    }
    r.rrect(x + 1, y + 2, w, h, Color(3, 2, 8, 120));
    r.rrect(x, y, w, h, cInk);
    r.rrect(x + 1, y + 1, w - 2, h - 2, cBorder);
    r.rrect(x + 2, y + 2, w - 4, h - 4, cFill);
    r.hline(x + 5, x + w - 6, y + 3, cHi);
    r.hline(x + 5, x + w - 6, y + h - 4, cLo);
    // corner glints
    r.rect(x + 3, y + 4, 1, 1, cHi);
    r.rect(x + w - 4, y + 4, 1, 1, cHi);
    if (hover) {
        // subtle outer glow line
        r.hline(x + 3, x + w - 4, y, withA(cHi, 120));
    }
    int textOff = pressed ? 1 : 0;
    if (hint && hint[0]) {
        int contentH = 7 * labelScale + 7;
        int ly = y + (h - contentH) / 2 + textOff;
        int hy = ly + 7 * labelScale + 2;
        if (style == 0) {
            r.text(FontId::Big, label, x + w * 0.5f, ly, cText, (float)labelScale, Align::Center);
        } else {
            r.textSh(FontId::Big, label, x + w * 0.5f, ly, cText, cSh, (float)labelScale, Align::Center, 1, 1);
        }
        r.text(FontId::Small, hint, x + w * 0.5f, hy, cHint, 1.0f, Align::Center);
    } else {
        int ly = y + (h - 7 * labelScale) / 2 + textOff;
        if (style == 0) {
            r.text(FontId::Big, label, x + w * 0.5f, ly, cText, (float)labelScale, Align::Center);
        } else {
            r.textSh(FontId::Big, label, x + w * 0.5f, ly, cText, cSh, (float)labelScale, Align::Center, 1, 1);
        }
    }
    return enabled && in.clickIn((float)x, (float)y, (float)w, (float)h);
}

// ===========================================================================
// HUD
// ===========================================================================
void App::updateHudButtons() {
    if (in.clickIn(456, 2, 14, 14)) {
        showHelp = true;
        audio.play(Sfx::Click, 0.7f);
    }
    if (in.clickIn(440, 2, 14, 14)) {
        save.sound = !save.sound;
        audio.setMuted(!save.sound);
        if (save.sound) audio.play(Sfx::Click, 0.7f);
        save.save();
        toast(save.sound ? "SOUND ON" : "SOUND OFF", pal::lavender);
    }
    if (in.clickIn(424, 2, 14, 14)) {
        save.music = !save.music;
        audio.setMusicWanted(save.music);
        audio.play(Sfx::Click, 0.7f);
        save.save();
        toast(save.music ? "MUSIC ON" : "MUSIC OFF", pal::lavender);
    }
}

void App::drawHud() {
    // left: bankroll
    r.region(r.chips, 1 * 16, 0, 16, 16, 4, 0);
    r.text(FontId::Small, "BANKROLL", 23, 1, pal::lavender);
    r.textSh(FontId::Big, fmtMoney((long long)std::llround(bankrollShown)), 23, 7, pal::gold, pal::goldDark);
    // center: brand
    r.textSh(FontId::Big, "VELVET PALMS", 240, 5, pal::gold, pal::goldDark, 1.0f, Align::Center);
    drawIcon(ICON_DIAMOND, 196, 3, withA(pal::pink, 220));
    drawIcon(ICON_DIAMOND, 272, 3, withA(pal::cyan, 220));
    // right: comp points
    r.text(FontId::Small, "COMP", 356, 6, pal::lavender, 1.0f, Align::Right);
    r.textSh(FontId::Big, std::to_string(save.comp()), 420, 5, hexc(0xff9ac2), hexc(0x5a1634), 1.0f, Align::Right);
    // icon buttons
    auto iconBtn = [&](int x, int icon, Color c) {
        if (in.mouseIn((float)x, 2, 14, 14)) r.rrect(x, 1, 14, 15, Color(255, 255, 255, 22));
        drawIcon(icon, x + 1, 2, c);
    };
    iconBtn(424, ICON_MUSIC, save.music ? pal::gold : hexc(0x6f6288));
    iconBtn(440, save.sound ? ICON_SOUND_ON : ICON_SOUND_OFF, save.sound ? pal::gold : hexc(0x6f6288));
    iconBtn(456, ICON_HELP, in.mouseIn(456, 2, 14, 14) ? pal::gold : pal::lavender);
    // subtle bottom shade inside HUD
    r.hline(0, VW, 15, Color(0, 0, 0, 60));
}

// ===========================================================================
// Help overlay
// ===========================================================================
void App::drawHelp() {
    r.rect(0, 0, VW, VH, Color(4, 2, 10, 185));
    int px = 52, py = 20, pw = 376, ph = 230;
    drawPanel(px, py, pw, ph, hexc(0x1a1130), pal::gold3, true);
    r.textSh(FontId::Big, "HOW TO PLAY", 240, py + 9, pal::gold, pal::goldDark, 2.0f, Align::Center, 2, 2);
    r.text(FontId::Small, "VELVET PALMS  -  HOUSE RULES & CONTROLS", 240, py + 28, pal::lavender, 1.0f, Align::Center);
    r.hline(px + 16, px + pw - 17, py + 37, withA(pal::gold3, 150));
    r.hline(px + 16, px + pw - 17, py + 38, Color(0, 0, 0, 80));

    int lx = px + 18, rx = px + 204, y = py + 45;
    auto header = [&](int x, int yy, const char* s, Color c) {
        r.textSh(FontId::Big, s, x, yy, c, hexc(0x0e0819));
    };
    auto kv = [&](int x, int yy, const char* k, const char* d) {
        r.text(FontId::Small, k, x, yy, pal::gold);
        r.text(FontId::Small, d, x + 64, yy, hexc(0xcbbbe0));
    };

    // ---- left column: controls ----
    header(lx, y, "BETTING", pal::pinkHi);
    y += 12;
    kv(lx, y, "1-5/CLICK", "PLACE CHIP");
    y += 8;
    kv(lx, y, "C/BKSPC", "CLEAR BET");
    y += 8;
    kv(lx, y, "R", "REBET LAST BET");
    y += 8;
    kv(lx, y, "ENTER", "DEAL CARDS");
    y += 14;
    header(lx, y, "PLAYING", pal::pinkHi);
    y += 12;
    kv(lx, y, "H", "HIT");
    y += 8;
    kv(lx, y, "S", "STAND");
    y += 8;
    kv(lx, y, "D", "DOUBLE DOWN");
    y += 8;
    kv(lx, y, "P", "SPLIT PAIR (UP TO 4)");
    y += 8;
    kv(lx, y, "ENTER", "NEXT ROUND / SKIP PAYOUT");
    y += 14;
    header(lx, y, "GLOBAL", pal::pinkHi);
    y += 12;
    kv(lx, y, "F1", "HELP (THIS SCREEN)");
    y += 8;
    kv(lx, y, "M", "MUSIC ON / OFF");
    y += 8;
    kv(lx, y, "ESC", "BACK / QUIT");
    y += 8;
    kv(lx, y, "F11", "FULLSCREEN");

    // ---- right column: rules ----
    int ry = py + 45;
    header(rx, ry, "HOUSE RULES", pal::cyan);
    ry += 12;
    const char* rules[] = {
        "- 6-DECK SHOE, RESHUFFLED AT 75%",
        "- BLACKJACK PAYS 3 TO 2",
        "- DEALER STANDS ON ALL 17",
        "- DOUBLE ON ANY TWO CARDS",
        "- SPLIT PAIRS UP TO 4 HANDS (DAS)",
        "- SPLIT ACES RECEIVE ONE CARD",
        "- SPLIT 21 PAYS EVEN MONEY",
        "- NO INSURANCE, NO SURRENDER",
    };
    for (const char* s : rules) {
        r.text(FontId::Small, s, rx, ry, hexc(0xcbbbe0));
        ry += 8;
    }
    ry += 6;
    header(rx, ry, "CLUB VELVET", pal::gold);
    ry += 12;
    const char* club[] = {
        "- EVERY $10 WAGERED = 1 COMP POINT",
        "- UNLOCK CARD BACKS AT 150/500/1200",
        "- BROKE? THE HOUSE SPOTS YOU $100",
        "- PROGRESS SAVES AUTOMATICALLY",
    };
    for (const char* s : club) {
        r.text(FontId::Small, s, rx, ry, hexc(0xcbbbe0));
        ry += 8;
    }

    // footer
    r.hline(px + 16, px + pw - 17, py + ph - 22, withA(pal::gold3, 150));
    float pulse = 0.72f + 0.28f * pulse01(T * 4.0f);
    r.text(FontId::Small, "F1 / ESC / ENTER  -  CLOSE", 240, py + ph - 14, ::fade(pal::gold, pulse), 1.0f,
            Align::Center);
}

std::string tableDbgPhase(BJPhase p) {
    switch (p) {
        case BJPhase::Betting: return "Betting";
        case BJPhase::Dealing: return "Dealing";
        case BJPhase::PlayerTurn: return "PlayerTurn";
        case BJPhase::DealerTurn: return "DealerTurn";
        case BJPhase::Settle: return "Settle";
    }
    return "?";
}
