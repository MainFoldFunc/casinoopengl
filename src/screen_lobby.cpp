// Lobby: casino floor backdrop, hero Blackjack card, coming-soon rows, Club Velvet panel.
#include "app.h"

void App::enterLobby() {
    screen = Screen::Lobby;
    lobbyT = 0;
    bankrollShown = (float)game.bankroll;
}

void App::cycleBack(int dir) {
    if (busyTransition()) return;
    int unlocked = save.unlockedBacks();
    if (unlocked <= 1) {
        audio.play(Sfx::Deny, 0.65f);
        toast("EARN 150 COMP TO UNLOCK MIDNIGHT DECO", pal::lavender);
        return;
    }
    int next = ((save.cardBack + dir) % unlocked + unlocked) % unlocked;
    selectBack(next);
}

void App::selectBack(int idx) {
    if (idx < 0 || idx >= kNumCardBacks) return;
    if (!save.backUnlocked(idx)) {
        audio.play(Sfx::Deny, 0.65f);
        toast(std::string("LOCKED - REACH ") + std::to_string(kBackThresholds[idx]) + " COMP", pal::lavender);
        return;
    }
    if (idx == save.cardBack) {
        audio.play(Sfx::Tick, 0.4f);
        return;
    }
    save.cardBack = idx;
    backChangeT = 0.32f;
    audio.play(Sfx::Chip, 0.75f);
    audio.play(Sfx::Tick, 0.4f);
    save.save();
    spawnSparkles(326, 226, 9, hexc(kBackColors[idx]), 42.0f);
}

void App::updateLobby(float dt) {
    lobbyT += dt;
    if (backChangeT > 0) backChangeT = std::max(0.0f, backChangeT - dt);
    updateHudButtons();
    if (showHelp || busyTransition()) return;

    // ambient neon dust around the palm marquee
    lobbyEmitT -= dt;
    if (lobbyEmitT <= 0) {
        lobbyEmitT = fxRng.range(0.22f, 0.55f);
        Particle p;
        p.kind = 1;
        p.x = fxRng.range(166.0f, 314.0f);
        p.y = fxRng.range(40.0f, 94.0f);
        p.vx = fxRng.range(-4.0f, 4.0f);
        p.vy = -fxRng.range(4.0f, 11.0f);
        p.life = p.maxLife = fxRng.range(0.8f, 1.7f);
        p.c = fxRng.chance(0.5f) ? hexc(0x5fe3ff) : hexc(0xff5c9a);
        p.size = fxRng.range(2.5f, 4.5f);
        if (parts.size() < 850) parts.push_back(p);
    }

    // enter table (Enter/Space, PLAY button, or the hero panel)
    bool playClick = in.clickIn(32, 160, 84, 20) || in.clickIn(22, 102, 232, 94);
    if (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE) || playClick) {
        audio.play(Sfx::Click, 0.85f);
        transition([this]() { enterTable(); });
        return;
    }
    // card back cycling
    bool swatchClick = in.clickIn(304, 202, 152, 48);
    if (in.key(GLFW_KEY_Q) || in.key(GLFW_KEY_LEFT)) cycleBack(-1);
    else if (in.key(GLFW_KEY_E) || in.key(GLFW_KEY_RIGHT) || swatchClick) cycleBack(1);
    for (int k = 0; k < 4; ++k) {
        if (in.key(GLFW_KEY_1 + k)) {
            if (save.backUnlocked(k)) selectBack(k);
            else {
                audio.play(Sfx::Deny, 0.65f);
                toast(std::string("LOCKED - REACH ") + std::to_string(kBackThresholds[k]) + " COMP", pal::lavender);
            }
        }
    }
    // coming-soon rows
    const char* soonNames[3] = {"SLOTS", "ROULETTE", "VIDEO POKER"};
    for (int i = 0; i < 3; ++i) {
        int y = 102 + i * 33;
        if (in.clickIn(262, (float)y, 196, 28)) {
            audio.play(Sfx::Deny, 0.55f);
            toast(std::string(soonNames[i]) + " IS COMING SOON", pal::lavender);
        }
    }
    // back to title
    if (in.key(GLFW_KEY_ESCAPE)) {
        audio.play(Sfx::Click, 0.7f);
        transition([this]() {
            screen = Screen::Title;
            bankrollShown = (float)game.bankroll;
            save.save();
        });
    }
}

void App::drawMiniIcon(int kind, int x, int y) {
    if (kind == 0) {  // slots: three reels
        r.rect((float)x, (float)y, 12, 12, hexc(0x3a2b4e));
        r.rect((float)(x + 1), (float)(y + 1), 10, 10, hexc(0x0b0616));
        for (int j = 0; j < 3; ++j) {
            int rx = x + 1 + j * 3 + (j > 0 ? j - 1 : 0);  // 1, 4, 7 -> widths 3,3,3 w/ gaps? keep 1px
            rx = x + (j == 0 ? 1 : (j == 1 ? 5 : 9));
            r.rect((float)rx, (float)(y + 2), 2, 8, pal::cream);
            r.rect((float)rx, (float)(y + 2), 2, 1, hexc(0xb9a98c));
            r.rect((float)rx, (float)(y + 9), 2, 1, hexc(0xb9a98c));
        }
        // three tiny 7s — 1px-wide glyph at 3px tall? use 2px wide "7" shapes
        for (int j = 0; j < 3; ++j) {
            int rx = x + (j == 0 ? 1 : (j == 1 ? 5 : 9));
            Color c = j == 1 ? hexc(0xff4d8d) : (j == 0 ? hexc(0x3fa8d8) : hexc(0xd9a53c));
            r.rect((float)rx, (float)(y + 4), 2, 1, c);
            r.rect((float)(rx + 1), (float)(y + 5), 1, 2, c);
            r.rect((float)rx, (float)(y + 7), 1, 1, c);
        }
    } else if (kind == 1) {  // roulette wheel
        r.rrect(x, y, 12, 12, pal::gold3);
        r.rrect(x + 1, y + 1, 10, 10, hexc(0x8f1d3c));
        r.rect(x + 2, y + 3, 8, 1, hexc(0x3a0c1a));
        r.rect(x + 2, y + 8, 8, 1, hexc(0x3a0c1a));
        r.vline(x + 5, y + 2, 8, hexc(0x3a0c1a));
        r.vline(x + 6, y + 2, 8, hexc(0x3a0c1a));
        r.rrect(x + 4, y + 4, 4, 4, hexc(0x180f29));
        r.rect(x + 5, y + 5, 2, 2, pal::gold);
        r.rect(x + 9, y + 2, 2, 2, pal::cream);
    } else {  // video poker: two mini cards
        r.rect(x + 0, y + 2, 8, 10, hexc(0x08050f));
        r.rect(x + 1, y + 3, 6, 8, pal::cream);
        r.rect(x + 5, y + 1, 7, 10, hexc(0x08050f));
        r.rect(x + 6, y + 2, 5, 8, pal::cream);
        r.rect(x + 2, y + 5, 2, 1, hexc(0xc9203c));
        r.rect(x + 2, y + 6, 1, 1, hexc(0xc9203c));
        r.rect(x + 3, y + 6, 1, 1, hexc(0xc9203c));
        r.rect(x + 2, y + 7, 2, 1, hexc(0xc9203c));
        r.rect(x + 7, y + 4, 3, 1, hexc(0xc9203c));
        r.rect(x + 8, y + 5, 1, 3, hexc(0xc9203c));
        r.rect(x + 7, y + 6, 1, 1, hexc(0xc9203c));
    }
}

void App::drawLobby() {
    r.spr(r.lobbyBg, 0, 0);

    // ------------------------------------------------------------- hero panel
    bool heroHover = in.mouseIn(22, 102, 232, 94) && !busyTransition();
    drawPanel(22, 102, 232, 94, hexc(0x180f29), heroHover ? pal::gold : pal::gold3, true);
    if (heroHover) {
        r.frame(23, 103, 230, 92, withA(pal::gold, 90), 1);
    }
    // open indicator
    float openPulse = 0.5f + 0.5f * std::sin(T * 4.2f);
    r.glow(35, 113, 7, Color(110, 255, 160, (uint8_t)(70 + 90 * openPulse)));
    r.rect(34, 112, 3, 3, mixc(hexc(0x3fae70), hexc(0x8fffb4), openPulse));
    r.text(FontId::Small, "TABLE 01  -  OPEN NOW", 41, 110, pal::mint);
    r.textSh(FontId::Big, "BLACKJACK", 32, 119, pal::cream, hexc(0x8a5a1b), 2.0f, Align::Left, 1, 2);
    r.text(FontId::Small, "SIX-DECK SHOE  -  PAYS 3 TO 2", 32, 139, hexc(0xc9b8a0));
    r.text(FontId::Small, "SPLIT, DOUBLE  -  STANDS ON 17", 32, 146, hexc(0x8f7fa8));

    // floating hero cards
    float bob1 = std::sin(T * 1.5f) * 1.6f;
    float bob2 = std::sin(T * 1.5f + 1.15f) * 1.6f;
    drawCard(164.0f, 114.0f + bob1, 0, true, 1.0f, true);    // A of spades
    drawCard(186.0f, 123.0f + bob2, 1 * 13 + 12, true, 1.0f, true);  // K of hearts
    // chips beside the cards
    r.region(r.chips, 4 * 16, 0, 16, 16, 226, 141 + bob1);
    r.region(r.chips, 3 * 16, 0, 16, 16, 226, 143 + bob1);
    r.region(r.chips, 2 * 16, 0, 16, 16, 224, 145 + bob1);
    r.region(r.chips, 1 * 16, 0, 16, 16, 226, 147 + bob1);
    r.region(r.chips, 1 * 16, 0, 16, 16, 225, 149 + bob1);
    r.region(r.chips, 2 * 16, 0, 16, 16, 206, 174 + bob2 * 0.6f);
    r.region(r.chips, 3 * 16, 0, 16, 16, 207, 176 + bob2 * 0.6f);
    // sparkle on the ace
    float sp = 0.5f + 0.5f * std::sin(T * 2.7f);
    if (sp > 0.55f) {
        float a = (sp - 0.55f) / 0.45f;
        float sx = 168.0f, sy = 118.0f + bob1;
        r.glow(sx, sy, 6.0f + 3.0f * a, Color(255, 244, 200, (uint8_t)(150 * a)));
        r.rect(sx - 1, sy, 3, 1, Color(255, 255, 240, (uint8_t)(230 * a)));
        r.rect(sx, sy - 1, 1, 3, Color(255, 255, 240, (uint8_t)(230 * a)));
    }

    // PLAY button
    bool btnHover = in.mouseIn(32, 160, 84, 20) && !busyTransition();
    if (btnHover) r.glow(74, 170, 54, Color(255, 190, 70, 36));
    (void)uiButton(32, 160, 84, 20, "PLAY  >", nullptr, 0, true, 1);
    float bp = 0.55f + 0.45f * std::sin(T * 3.6f);
    r.text(FontId::Small, "PRESS ENTER", 124, 168, withA(pal::lavender, (uint8_t)(150 + 90 * bp)));

    // ------------------------------------------------------- coming soon rows
    static const char* soonNames[3] = {"SLOTS", "ROULETTE", "VIDEO POKER"};
    for (int i = 0; i < 3; ++i) {
        int y = 102 + i * 33;
        bool hov = in.mouseIn(262, (float)y, 196, 28);
        drawPanel(262, y, 196, 28, hexc(0x140d22), hov ? hexc(0x7a6694) : hexc(0x5a466e), true);
        // icon box
        r.rrect(268, y + 4, 20, 20, hexc(0x08050f));
        r.rrect(269, y + 5, 18, 18, hexc(0x1c1430));
        drawMiniIcon(i, 272, y + 8);
        r.textSh(FontId::Big, soonNames[i], 294, y + 6, hexc(0xcbbbe0), hexc(0x0a0612));
        r.text(FontId::Small, "COMING SOON", 294, y + 16, hexc(0x6f5f86));
        // lock + SOON badge
        drawIcon(ICON_LOCK, 410, y + 8, hexc(0x5a466e));
        drawPill(426, y + 8, 25, 11, hexc(0x2a1f44), hexc(0x5a466e));
        r.text(FontId::Small, "SOON", 438.5f, y + 11, hexc(0xb9a8d0), 1.0f, Align::Center);
    }

    // ---------------------------------------------------------- club velvet
    drawPanel(22, 200, 434, 56, hexc(0x180f29), pal::gold3, true);
    r.textSh(FontId::Big, "CLUB VELVET", 32, 206, pal::gold, pal::goldDark);
    {
        int tier = save.tier();
        Color tc = hexc(kTierColors[tier]);
        drawPill(96, 205, 50, 11, mixc(tc, pal::ink, 0.78f), tc);
        r.text(FontId::Small, kTierNames[tier], 121.0f, 208, tc, 1.0f, Align::Center);
    }

    // progress bar
    long long comp = save.comp();
    int nextThr = save.nextThreshold();
    int tierThr = kBackThresholds[save.tier()];
    float frac = 1.0f;
    if (nextThr >= 0) {
        frac = clampf((float)(comp - tierThr) / (float)(nextThr - tierThr), 0.0f, 1.0f);
    }
    int bx = 32, by = 221, bw = 196, bh = 9;
    r.rrect(bx, by, bw, bh, hexc(0x08050f));
    r.rect(bx + 1, by + 1, bw - 2, bh - 2, hexc(0x120b20));
    r.frame(bx, by, bw, bh, hexc(0x4a3a64), 1);
    int innerW = bw - 2;
    int fillW = (int)std::lround(frac * innerW);
    if (fillW > 0) {
        bool all = nextThr < 0;
        Color cMain = all ? hexc(0xffd866) : hexc(0xff4d8d);
        Color cHi = all ? hexc(0xfff0b0) : hexc(0xff9ac2);
        Color cLo = all ? hexc(0xc98a2e) : hexc(0xc9317a);
        r.rect((float)(bx + 1), (float)(by + 1), (float)fillW, 7, cMain);
        r.rect((float)(bx + 2), (float)(by + 1), (float)std::max(0, fillW - 2), 2, cHi);
        r.rect((float)(bx + 2), (float)(by + 6), (float)std::max(0, fillW - 2), 2, cLo);
        // moving gloss band clipped to the fill
        int sx = bx + 1 + (int)std::fmod(T * 26.0f, (float)(fillW + 16)) - 12;
        int x0 = std::max(bx + 1, sx), x1 = std::min(bx + 1 + fillW, sx + 5);
        if (x1 > x0) r.rect((float)x0, (float)(by + 1), (float)(x1 - x0), 7, Color(255, 255, 255, 48));
        // diamond tip
        if (fillW >= 4) {
            int dx = bx + 1 + fillW - 1, dy = by + 4;
            Color dc = hexc(0xfff3c4);
            r.rect((float)(dx - 1), (float)dy, 3, 1, dc);
            r.rect((float)dx, (float)(dy - 1), 1, 3, dc);
            r.rect((float)dx, (float)dy, 1, 1, Color(255, 255, 255, 255));
        }
    }
    if (nextThr >= 0) {
        r.text(FontId::Small, "COMP " + std::to_string(comp) + "/" + std::to_string(nextThr), (float)(bx + bw + 6),
               (float)(by + 2), hexc(0xc9b8a0));
    } else {
        r.text(FontId::Small, "COMP " + std::to_string(comp) + "  -  TOP TIER", (float)(bx + bw + 6),
               (float)(by + 2), pal::gold);
    }

    // next unlock line (colored card back name)
    {
        float ty = 234.0f;
        float tx = 32.0f;
        if (nextThr >= 0) {
            int nbi = save.nextBackIndex();
            const char* prefix = "NEXT: ";
            r.text(FontId::Small, prefix, tx, ty, hexc(0x8f7fa8));
            tx += r.textW(FontId::Small, prefix);
            Color nc = hexc(kBackColors[nbi]);
            r.text(FontId::Small, kBackNames[nbi], tx, ty, nc);
            tx += r.textW(FontId::Small, kBackNames[nbi]);
            std::string tail = std::string(" AT ") + std::to_string(nextThr) + " COMP";
            r.text(FontId::Small, tail, tx, ty, hexc(0x8f7fa8));
        } else {
            r.text(FontId::Small, "ALL CARD BACKS UNLOCKED  -  ENJOY THE HIGH LIFE", tx, ty, pal::gold);
        }
    }
    // stats line
    {
        std::string s = "HANDS " + std::to_string(save.hands) + "  -  BLACKJACKS " + std::to_string(save.blackjacks) +
                        "  -  BEST WIN " + fmtMoney(save.bestWin);
        r.text(FontId::Small, s, 32, 243, hexc(0x7a6a92));
    }

    // divider
    r.rect(296, 206, 1, 44, hexc(0x3b2a55));
    r.rect(297, 206, 1, 44, Color(0, 0, 0, 70));

    // card back preview
    int cur = save.cardBack;
    Color curCol = hexc(kBackColors[cur]);
    float pop = 0.0f;
    if (backChangeT > 0) {
        float u = 1.0f - backChangeT / 0.32f;
        pop = -(float)std::llround(std::sin(u * 3.14159f) * 3.0f);
    }
    bool swHover = in.mouseIn(304, 202, 152, 48) && !busyTransition();
    if (backChangeT > 0) r.glow(326, 227, 44, ::fade(curCol, (backChangeT / 0.32f) * 0.55f));
    if (swHover) {
        float p2 = 0.5f + 0.5f * std::sin(T * 6.0f);
        r.frame(305, 199, 42, 56, withA(pal::gold, (uint8_t)(140 + 90 * p2)), 1);
        r.frame(306, 200, 40, 54, withA(curCol, 140), 1);
    }
    r.rect(306, 203, 40, 52, Color(4, 2, 10, 110));
    r.rect(307, 201, 38, 52, hexc(0x08050f));
    drawCard(308.0f, 202.0f + pop, 0, false, 1.0f, false);
    // card text
    r.text(FontId::Small, "CARD BACK", 354, 205, hexc(0x9d8bb5));
    {
        std::string nm = kBackNames[cur];
        auto spPos = nm.find(' ');
        std::string l1 = spPos == std::string::npos ? nm : nm.substr(0, spPos);
        std::string l2 = spPos == std::string::npos ? "" : nm.substr(spPos + 1);
        r.textSh(FontId::Big, l1, 354, 212, curCol, hexc(0x0e0819));
        r.textSh(FontId::Big, l2, 354, 222, pal::cream, hexc(0x0e0819));
    }
    int unlocked = save.unlockedBacks();
    if (unlocked > 1) {
        float hp = 0.6f + 0.4f * std::sin(T * 3.0f);
        r.text(FontId::Small, "[Q/E] OR CLICK TO CHANGE", 354, 234, withA(pal::mint, (uint8_t)(170 + 85 * hp)));
    } else {
        r.text(FontId::Small, "UNLOCK MORE AT 150 COMP", 354, 234, hexc(0x6f5f86));
    }
    r.text(FontId::Small, std::to_string(cur + 1) + " OF 4 SELECTED  -  " + std::to_string(unlocked) + " UNLOCKED", 354,
           243, hexc(0x7a6a92));

    // footer hints
    r.text(FontId::Small, "ENTER  PLAY BLACKJACK   -   Q/E  CARD BACK   -   M  MUSIC   -   F1  HELP   -   ESC  TITLE", 240,
           260.5f, Color(8, 5, 16, 190), 1.0f, Align::Center);
    r.text(FontId::Small, "ENTER  PLAY BLACKJACK   -   Q/E  CARD BACK   -   M  MUSIC   -   F1  HELP   -   ESC  TITLE", 240,
           260, hexc(0x9d8bb5), 1.0f, Align::Center);

    drawHud();
}
