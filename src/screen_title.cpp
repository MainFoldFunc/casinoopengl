// Title screen: synthwave sunset, neon logo with flicker, drifting embers.
#include "app.h"

void App::updateTitle(float dt) {
    if (!busyTransition() && (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE) ||
                              in.mpressed)) {
        audio.play(Sfx::Click, 0.8f);
        transition([this]() { enterLobby(); });
    }
    if (in.key(GLFW_KEY_ESCAPE)) quit = true;

    // ambient embers / suit sparkles drifting up from the neon grid
    titleEmitT -= dt;
    if (titleEmitT <= 0.0f) {
        titleEmitT = fxRng.range(0.05f, 0.14f);
        Particle p;
        bool leftSide = fxRng.chance(0.5f);
        p.x = leftSide ? fxRng.range(18.0f, 160.0f) : fxRng.range(320.0f, 462.0f);
        p.y = fxRng.range(120.0f, 266.0f);
        p.vx = fxRng.range(-5.0f, 5.0f);
        p.vy = -fxRng.range(7.0f, 22.0f);
        p.life = p.maxLife = fxRng.range(1.8f, 3.4f);
        p.drag = 0.1f;
        p.grav = -2.0f;
        if (fxRng.chance(0.24f)) {
            p.kind = 3;
            p.icon = fxRng.chance(0.5f) ? ICON_SPADE : ICON_DIAMOND;
            p.c = fxRng.chance(0.5f) ? pal::pinkHi : pal::gold;
            p.x = leftSide ? fxRng.range(10.0f, 100.0f) : fxRng.range(380.0f, 470.0f);
            p.vy = -fxRng.range(10.0f, 20.0f);
        } else {
            p.kind = 1;
            int r = (int)fxRng.range(3);
            p.c = r == 0 ? hexc(0xff5c9a) : (r == 1 ? hexc(0xffd866) : hexc(0x4de8ff));
            p.size = fxRng.range(2.5f, 5.5f);
            if (fxRng.chance(0.2f)) {
                p.kind = 0;
                p.size = 1.0f + (float)fxRng.range(2);
            }
        }
        if (parts.size() < 850) parts.push_back(p);
    }
}

void App::drawTitle() {
    r.spr(r.titleBg, 0, 0);

    // gentle breathing glow behind the logo
    float breathe = 0.5f + 0.5f * std::sin(T * 1.3f);
    r.glow(240, 66, 120, Color(255, 61, 138, (uint8_t)(16 + 14 * breathe)));
    r.glow(240, 92, 80, Color(255, 170, 70, (uint8_t)(10 + 10 * breathe)));

    // neon tube flicker (occasional deterministic dips)
    float fl = 1.0f;
    float cyc = std::fmod(T, 7.3f);
    if (cyc > 5.90f && cyc < 6.02f) fl = 0.55f;
    else if (cyc > 6.10f && cyc < 6.17f) fl = 0.82f;
    else if (cyc > 7.02f && cyc < 7.08f) fl = 0.72f;
    if (busyTransition()) fl = 1.0f;
    int lx = (VW - r.titleLogo.w) / 2;
    int ly = 12;
    r.spr(r.titleLogo, (float)lx, (float)ly, Color(255, 255, 255, (uint8_t)(255 * fl)));
    if (fl < 0.9f) {
        // brief pink halo when the tubes stutter
        r.glow(240, 62, 100, Color(255, 90, 160, (uint8_t)(22 * (1.0f - fl) * 2)));
    }

    // twinkling stars (fixed procedural set)
    for (int i = 0; i < 14; ++i) {
        float sx = 40.0f + (float)((i * 97) % 400);
        float sy = 22.0f + (float)((i * 53) % 120);
        float tw = 0.5f + 0.5f * std::sin(T * (1.2f + (i % 5) * 0.37f) + i * 1.7f);
        if (tw > 0.72f) {
            float s = 2.0f + 2.5f * tw;
            r.glow(sx, sy, s + 2, Color(255, 220, 245, (uint8_t)(90 * (tw - 0.6f) * 2.5f)));
            r.rect(sx, sy, 1, 1, Color(255, 255, 255, (uint8_t)(160 + 95 * tw)));
        }
    }

    // CTA ribbon
    float pulse = 0.5f + 0.5f * std::sin(T * 3.4f);
    int bw = 232, bh = 25;
    int bx = (VW - bw) / 2, by = 225;
    r.rrect(bx + 2, by + 3, bw, bh, Color(3, 2, 8, 110));
    r.rrect(bx, by, bw, bh, Color(8, 5, 16, 175));
    r.hline(bx + 4, bx + bw - 5, by, withA(pal::gold3, (uint8_t)(120 + 80 * pulse)));
    r.hline(bx + 4, bx + bw - 5, by + bh - 1, withA(pal::gold3, (uint8_t)(120 + 80 * pulse)));
    // little corner diamonds
    for (int side = 0; side < 2; ++side) {
        int dx = side == 0 ? bx - 5 : bx + bw + 4;
        int dy = by + bh / 2;
        r.rect(dx, dy - 1, 3, 3, withA(pal::pink, (uint8_t)(140 + 100 * pulse)));
        r.rect(dx + 1, dy - 2, 1, 5, withA(pal::pink, (uint8_t)(140 + 100 * pulse)));
        r.rect(dx + 1, dy, 1, 1, hexc(0xfff0f6));
    }
    float ta = 0.72f + 0.28f * pulse;
    Color ctaCol = ::fade(hexc(0xfff3d6), 0.80f + 0.20f * pulse);
    r.text(FontId::Big, "PRESS ENTER TO PLAY", 241, by + 7, Color(26, 9, 24, 200), 2.0f, Align::Center);
    r.textOut(FontId::Big, "PRESS ENTER TO PLAY", 240, by + 6, ctaCol, hexc(0x43122c), 2.0f, Align::Center);
    // tiny prompt markers
    int aw = (int)r.textW(FontId::Big, "PRESS ENTER TO PLAY", 2.0f);
    int axL = 240 - aw / 2 - 12, axR = 240 + aw / 2 + 10;
    int ac = (int)(4 + 3 * pulse);
    Color acol = withA(pal::pink, (uint8_t)(150 + 100 * pulse));
    r.rect((float)(axL - ac), by + 12, 4, 1, acol);
    r.rect((float)(axL - ac + 1), by + 11, 3, 3, acol);
    r.rect((float)(axR + ac), by + 12, 4, 1, acol);
    r.rect((float)(axR + ac), by + 11, 3, 3, acol);

    // footer
    {
        const char* foot = "INSERT COURAGE  -  NO REAL MONEY  -  V1.0";
        float fw = r.textW(FontId::Small, foot);
        int fx = (int)std::round(240.0f - fw * 0.5f) - 6;
        r.rrect(fx, 252, (int)fw + 12, 11, Color(8, 5, 16, 150));
        r.text(FontId::Small, foot, 240, 256, withA(hexc(0xe6d8f2), 235), 1.0f, Align::Center);
    }
    (void)ta;
}
