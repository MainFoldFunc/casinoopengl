#include "selftest.h"
#include "app.h"
#include "gl.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

int gChecks = 0;
int gFailures = 0;

void ck(bool cond, const char* desc) {
    gChecks++;
    if (!cond) {
        gFailures++;
        std::fprintf(stderr, "[selftest] FAIL: %s\n", desc);
    } else {
        std::fprintf(stderr, "[selftest] ok:   %s\n", desc);
    }
}

void clearAll(Input& in) {
    for (int i = 0; i < 512; ++i) {
        in.down[i] = false;
        in.pressed[i] = false;
        in.released[i] = false;
    }
    in.mdown = false;
    in.mpressed = false;
    in.mreleased = false;
}

}  // namespace

int runSelfTest(uint32_t seed) {
    if (!glfwInit()) {
        std::fprintf(stderr, "[selftest] glfwInit failed\n");
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    GLFWwindow* win = glfwCreateWindow(480, 270, "house-edge-selftest", nullptr, nullptr);
    if (!win) {
        std::fprintf(stderr, "[selftest] window creation failed\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(win);

    App app;
    glfwSetWindowUserPointer(win, &app);

    if (!app.r.init()) {
        std::fprintf(stderr, "[selftest] renderer init failed\n");
        glfwDestroyWindow(win);
        glfwTerminate();
        return 1;
    }
    app.audio.init(true);
    app.boot(true, seed, true, true);  // fresh, no save, muted

    // Simulate one real frame: update + clear one-shot edges (like main loop).
    auto step = [&](float dt = 1.0f / 60.0f) {
        app.update(dt);
        app.in.clearEdges();
    };
    auto tap = [&](int key, float dt = 1.0f / 60.0f) {
        app.in.pressed[key] = true;
        app.in.down[key] = true;
        step(dt);
        app.in.down[key] = false;
    };
    auto advance = [&](int frames, float dt = 1.0f / 60.0f) {
        for (int i = 0; i < frames; ++i) step(dt);
    };
    auto drawFrame = [&]() {
        app.r.beginFrame();
        app.draw();
        app.r.endFrame(480, 270);
    };

    // -----------------------------------------------------------------
    // Boot / title / safe spawn
    // -----------------------------------------------------------------
    ck(app.screen == AppScreen::Title, "boots on title screen");
    ck(app.sim.screen == Sim::Screen::Title, "Sim screen mirrors title");
    ck(app.audio.muted(), "startMuted (--mute) is applied");
    ck(kMapW == 20 && kMapH == 15 && kWorldW == 640.f && kWorldH == 480.f,
       "world dimensions match the 20x15 Tiled map (640x480)");
    ck(std::fabs(app.sim.table.x - 256.f) < 0.01f && std::fabs(app.sim.table.y - 75.f) < 0.01f &&
           std::fabs(app.sim.table.w - 128.f) < 0.01f && std::fabs(app.sim.table.h - 85.f) < 0.01f,
       "card table rect comes from the Tiled furniture layer (256,75 128x85)");
    ck(app.sim.floorSprites.size() == (size_t)kMapW * (size_t)kMapH,
       "Tiled floor tile layer loaded (300 floor tiles)");
    ck(!app.sim.furnitureSprites.empty(), "Tiled furniture layer loaded");
    ck(app.sim.decalSprites.size() == 35, "all 35 Tiled decal objects loaded");
    {
        bool rotated = false;
        bool decalTextures = true;
        for (const auto& d : app.sim.decalSprites) {
            if (std::fabs(d.rotation) > 0.1f) rotated = true;
            if (d.tex.id == 0) decalTextures = false;
        }
        ck(rotated, "rotated Tiled decal objects preserved");
        ck(decalTextures, "decal textures loaded from Tiled tileset");
    }
    ck(app.sim.npcSpawns.size() == 7 && app.sim.guests.size() == 7,
       "7 Tiled NPC objects spawned as guests");
    ck(app.sim.texNpc[0].w == 32 && app.sim.texNpc[1].w == 32 && app.sim.texNpc[2].w == 32,
       "NPC tileset textures loaded for guests");
    ck(app.sim.floorSprites[0].tex.id != 0 && app.sim.furnitureSprites[0].tex.id != 0,
       "map layer textures loaded");
    ck(std::fabs(app.sim.spawnX - 303.667f) < 0.05f && std::fabs(app.sim.spawnY - 132.667f) < 0.05f,
       "player spawn read from Tiled npcty player object");
    ck(app.sim.px == app.sim.spawnX && app.sim.py == app.sim.spawnY,
       "player starts at map-derived spawn");
    {
        Rectf hit = playerHitbox(app.sim.px, app.sim.py);
        ck(!app.sim.playerCollides(hit.x, hit.y, hit.w, hit.h),
           "default player spawn is not stuck in table/walls");
        ck(!hit.intersects(app.sim.table), "default spawn hitbox does not intersect table");
    }
    {
        const Rectf& d = app.sim.doors;
        ck(d.x >= 0 && d.y >= 0 && d.x + d.w <= kWorldW && d.y + d.h <= kWorldH && d.w > 0 && d.h > 0,
           "exit doors relocated inside the Tiled map bounds");
    }
    drawFrame();

    // -----------------------------------------------------------------
    // Help overlay: opens, blocks gameplay, closes with ESC and ENTER
    // -----------------------------------------------------------------
    tap(GLFW_KEY_F1);
    ck(app.showHelp, "F1 opens help overlay");
    tap(GLFW_KEY_E);
    ck(!app.sim.interactOpen, "help overlay blocks gameplay input");
    tap(GLFW_KEY_ESCAPE);
    ck(!app.showHelp && !app.quit, "ESC closes help without quitting");
    tap(GLFW_KEY_F1);
    tap(GLFW_KEY_ENTER);
    ck(!app.showHelp, "ENTER closes help overlay");
    ck(app.screen == AppScreen::Title, "still on title after closing help");

    // -----------------------------------------------------------------
    // Title -> night via Enter
    // -----------------------------------------------------------------
    tap(GLFW_KEY_ENTER);
    ck(app.screen == AppScreen::Night && app.sim.screen == Sim::Screen::Night,
       "Enter transitions title -> night on App and Sim");
    ck(app.sim.gameMin == kNightStartMin, "night starts at 20:00");
    ck(!app.sim.nightEnded && !app.sim.escapeTriggered, "fresh night state resets");

    // -----------------------------------------------------------------
    // Movement from the real default spawn (no teleporting)
    // -----------------------------------------------------------------
    {
        float x0 = app.sim.px, y0 = app.sim.py;
        app.in.down[GLFW_KEY_D] = true;
        advance(3);
        app.in.down[GLFW_KEY_D] = false;
        ck(app.sim.px > x0, "D moves player right from default spawn");
        ck(app.sim.py == y0, "moving right keeps Y unchanged");

        app.in.down[GLFW_KEY_A] = true;
        advance(3);
        app.in.down[GLFW_KEY_A] = false;
        ck(app.sim.px < x0 + 4.0f, "A moves player left from default spawn");

        float yb = app.sim.py;
        app.in.down[GLFW_KEY_S] = true;
        advance(3);
        app.in.down[GLFW_KEY_S] = false;
        ck(app.sim.py > yb, "S moves player down from default spawn");

        yb = app.sim.py;
        app.in.down[GLFW_KEY_W] = true;
        advance(3);
        app.in.down[GLFW_KEY_W] = false;
        ck(app.sim.py < yb, "W moves player up from default spawn");

        // Arrow key movement too.
        float xb = app.sim.px;
        app.in.down[GLFW_KEY_RIGHT] = true;
        advance(2);
        app.in.down[GLFW_KEY_RIGHT] = false;
        ck(app.sim.px > xb, "RIGHT arrow moves player right");

        // Normalize back to the spawn point for the interaction test.
        app.sim.px = app.sim.spawnX;
        app.sim.py = app.sim.spawnY;
    }

    // -----------------------------------------------------------------
    // Music toggle is edge-triggered (holding M must not spam-toggle)
    // -----------------------------------------------------------------
    {
        bool before = app.audio.musicWanted();
        app.in.down[GLFW_KEY_M] = true;
        app.in.pressed[GLFW_KEY_M] = true;
        step();
        ck(app.audio.musicWanted() != before, "M toggles music on press");
        step();
        step();
        ck(app.audio.musicWanted() != before, "holding M does not toggle repeatedly");
        app.in.down[GLFW_KEY_M] = false;
        tap(GLFW_KEY_M);
        ck(app.audio.musicWanted() == before, "M toggles music back after release");
    }

    // F12 screenshot request (file writing is handled by main loop).
    tap(GLFW_KEY_F12);
    ck(app.shotRequested, "F12 requests a screenshot");
    app.shotRequested = false;

    // -----------------------------------------------------------------
    // Interaction menu / drink failure with $0 / close
    // -----------------------------------------------------------------
    tap(GLFW_KEY_E);
    ck(app.sim.interactOpen, "E opens contact menu near guest at spawn");
    int gIdx = app.sim.interactIdx;
    ck(gIdx >= 0 && gIdx < (int)app.sim.guests.size(), "contact menu targets valid guest");
    tap(GLFW_KEY_ESCAPE);
    ck(!app.sim.interactOpen, "ESC closes contact menu");

    // With $0 the drink option must fail cleanly and not change cash.
    tap(GLFW_KEY_E);
    ck(app.sim.interactOpen, "contact menu reopens");
    int cash0 = app.sim.cash;
    int intox0 = app.sim.guests[gIdx].intox;
    tap(GLFW_KEY_1);
    ck(app.sim.cash == cash0, "drink with no cash does not change cash");
    ck(app.sim.guests[gIdx].intox == intox0, "drink with no cash does not intoxicate guest");
    ck(app.sim.interactOpen, "menu stays open after failed drink");
    tap(GLFW_KEY_ESCAPE);

    // -----------------------------------------------------------------
    // Mini-game from menu -> reveal -> finish -> payment panel
    // -----------------------------------------------------------------
    tap(GLFW_KEY_E);
    ck(app.sim.interactOpen, "menu opens for mini-game");
    gIdx = app.sim.interactIdx;
    int guestCashBefore = app.sim.guests[gIdx].cash;
    tap(GLFW_KEY_2);
    ck(app.sim.miniActive, "key 2 starts higher-card mini-game");
    ck(!app.sim.interactOpen, "interaction menu closed when mini-game starts");
    ck(app.sim.miniGuest == gIdx, "mini-game uses selected guest");
    ck(app.sim.guests[gIdx].cash < guestCashBefore, "guest ante is deducted");

    // The card is not revealed before 1 second.
    advance(5);
    ck(app.sim.miniActive && !app.sim.miniRevealed, "mini-game hides cards briefly");

    // Advance 1.5s (dt 0.05 = max main-loop dt).
    advance(30, 0.05f);
    ck(app.sim.miniRevealed, "mini-game reveals cards after delay");
    ck(app.sim.miniPlayerCard >= 2 && app.sim.miniPlayerCard <= 14,
       "player card value is in 2..14");
    ck(app.sim.miniGuestCard >= 2 && app.sim.miniGuestCard <= 14,
       "guest card value is in 2..14");
    ck(app.sim.miniResult >= -1 && app.sim.miniResult <= 1, "mini-game result is valid");

    tap(GLFW_KEY_ENTER);
    ck(!app.sim.miniActive, "ENTER finishes revealed mini-game");
    ck(app.sim.payOpen, "finishing mini-game opens payment panel");
    ck(app.sim.payAmount > 0, "payment offer has positive amount");

    // Payment collection works at spawn (no table proximity required) with C.
    {
        Rectf hit = playerHitbox(app.sim.px, app.sim.py);
        ck(!hit.intersects(app.sim.table), "player feet are not on the table during collection");
        int cashBefore = app.sim.cash;
        int offer = app.sim.payAmount;
        tap(GLFW_KEY_C);
        ck(!app.sim.payOpen, "C closes payment panel");
        ck(app.sim.cash == cashBefore + offer, "C collects payment without table proximity");
    }

    // Edge case: a broke guest cannot start a mini-game with negative cash.
    {
        int savedCash = app.sim.guests[2].cash;
        app.sim.guests[2].cash = 0;
        app.sim.startMiniGame(2);
        ck(!app.sim.miniActive, "broke guest does not start a mini-game");
        ck(app.sim.guests[2].cash == 0, "broke guest cash never goes negative");
        app.sim.payOpen = false;
        app.sim.guests[2].cash = savedCash;
    }

    // Card value range across many rounds (catches 2 + irange(2,14) bug).
    {
        int savedCash = app.sim.cash;
        int savedRep = app.sim.rep;
        Guest savedGuest = app.sim.guests[0];
        bool cardsOk = true;
        int rounds = 0;
        for (int i = 0; i < 24; ++i) {
            Guest& g = app.sim.guests[0];
            g.cash = 100;
            g.resist = 0;
            app.sim.payOpen = false;
            app.sim.miniActive = false;
            app.sim.startMiniGame(0);
            if (!app.sim.miniActive) { cardsOk = false; break; }
            app.sim.updateMini(1.2f);
            if (!app.sim.miniRevealed) cardsOk = false;
            if (app.sim.miniPlayerCard < 2 || app.sim.miniPlayerCard > 14) cardsOk = false;
            if (app.sim.miniGuestCard < 2 || app.sim.miniGuestCard > 14) cardsOk = false;
            app.sim.finishMini();
            app.sim.payOpen = false;
            ++rounds;
        }
        ck(cardsOk && rounds == 24, "card values stay in 2..14 across 24 rounds");
        app.sim.cash = savedCash;
        app.sim.rep = savedRep;
        app.sim.guests[0] = savedGuest;
        app.sim.payOpen = false;
        app.sim.miniActive = false;
    }

    // -----------------------------------------------------------------
    // Drink works once the player has cash
    // -----------------------------------------------------------------
    app.sim.px = app.sim.spawnX;
    app.sim.py = app.sim.spawnY;
    tap(GLFW_KEY_E);
    ck(app.sim.interactOpen, "menu opens near guest after payment");
    gIdx = app.sim.interactIdx;
    {
        int cashBefore = app.sim.cash;
        int intoxBefore = app.sim.guests[gIdx].intox;
        int resistBefore = app.sim.guests[gIdx].resist;
        tap(GLFW_KEY_1);
        ck(app.sim.cash == cashBefore - 5, "drink charges the house $5");
        ck(app.sim.guests[gIdx].intox > intoxBefore, "drink raises guest intoxication");
        ck(app.sim.guests[gIdx].resist < resistBefore, "drink lowers guest resistance");
        int intoxAfterDrink = app.sim.guests[gIdx].intox;
        advance(30);  // 0.5s -> ~2 points of sobering
        ck(app.sim.guests[gIdx].intox < intoxAfterDrink,
           "guest intoxication decays over time (fractional accumulator)");
        tap(GLFW_KEY_ESCAPE);
        ck(!app.sim.interactOpen, "ESC closes menu after drink");
    }

    // -----------------------------------------------------------------
    // Escape: X, walk right, walk down through the doors using real keys
    // -----------------------------------------------------------------
    tap(GLFW_KEY_X);
    ck(app.sim.escapeTriggered, "X triggers evacuation");
    ck(app.sim.bagWeight >= 0.0f && app.sim.bagWeight <= 0.8f, "bag weight computed");
    {
        app.in.down[GLFW_KEY_D] = true;
        for (int i = 0; i < 400 && app.screen == AppScreen::Night; ++i) step();
        app.in.down[GLFW_KEY_D] = false;
        ck(app.sim.px >= kWorldW - 34.f, "player can walk right across the map while escaping");
        ck(app.screen == AppScreen::Night, "not at exit yet after moving right");

        app.in.down[GLFW_KEY_S] = true;
        for (int i = 0; i < 120 && app.screen == AppScreen::Night; ++i) step();
        app.in.down[GLFW_KEY_S] = false;
        ck(app.screen == AppScreen::DayAfter,
           "reaching doors transitions Night -> DayAfter (App sync)");
        ck(app.sim.screen == Sim::Screen::DayAfter, "Sim screen is DayAfter after escape");
        ck(app.sim.nightEnded && app.sim.escaped && !app.sim.nightFailed,
           "successful escape marks night ended/success");
    }
    drawFrame();

    // -----------------------------------------------------------------
    // Day-after: path choice, upgrades, next night
    // -----------------------------------------------------------------
    ck(app.sim.path == Sim::Path::None, "day-after starts with no career path");
    tap(GLFW_KEY_ENTER);
    ck(app.screen == AppScreen::DayAfter, "ENTER before choosing path does not start night");
    tap(GLFW_KEY_1);
    ck(app.sim.path == Sim::Path::Underground, "key 1 selects Underground path");
    ck(app.screen == AppScreen::DayAfter, "path choice stays on day-after");

    {
        int cashBefore = app.sim.cash;
        tap(GLFW_KEY_K);
        ck(app.sim.cash == cashBefore && !app.sim.hasBackpack,
           "K cannot buy upgrade when cash is insufficient");
    }

    app.sim.cash = 1000;
    tap(GLFW_KEY_1);
    ck(app.sim.hasBackpack && app.sim.cash == 700, "key 1 buys bigger backpack for $300");
    tap(GLFW_KEY_3);
    ck(app.sim.jammer && app.sim.cash == 0, "key 3 buys jammer for $700");
    tap(GLFW_KEY_2);
    ck(!app.sim.rakeMagnet && app.sim.cash == 0, "key 2 cannot buy unaffordable magnet");
    tap(GLFW_KEY_K);
    ck(!app.sim.rakeMagnet && app.sim.cash == 0, "K skips unaffordable unowned upgrade");
    app.sim.cash = 600;
    tap(GLFW_KEY_K);
    ck(app.sim.rakeMagnet && app.sim.cash == 100, "K quick-buys next affordable upgrade");
    tap(GLFW_KEY_K);
    ck(app.sim.cash == 100, "K does nothing when everything is owned");

    // Enter starts the next night, resetting night state but keeping meta.
    tap(GLFW_KEY_ENTER);
    ck(app.screen == AppScreen::Night && app.sim.screen == Sim::Screen::Night,
       "ENTER transitions DayAfter -> next Night (App sync)");
    ck(!app.sim.nightEnded && !app.sim.escapeTriggered && app.sim.gameMin == kNightStartMin,
       "next night resets night state");
    ck(app.sim.px == app.sim.spawnX && app.sim.py == app.sim.spawnY,
       "next night respawns player at safe map spawn");
    ck(app.sim.cash == 100 && app.sim.hasBackpack && app.sim.rakeMagnet && app.sim.jammer,
       "cash/upgrades/path carry over to next night");
    {
        bool seatsOk = true;
        bool guestCashOk = true;
        for (const auto& g : app.sim.guests) {
            if (g.seatX <= 0 || g.seatY <= 0) seatsOk = false;
            if (g.cash < 0) guestCashOk = false;
        }
        ck(app.sim.guests.size() == app.sim.npcSpawns.size() && app.sim.guests.size() == 7,
           "7 guests spawned from Tiled NPC objects for next night");
        ck(seatsOk, "all guests have valid seat targets");
        ck(guestCashOk, "no guest has negative cash");
        ck(app.sim.guests[0].intox == 0 && app.sim.guests[0].cash == 20,
           "next night refreshes guest stats (fresh crowd)");
    }
    {
        float xb = app.sim.px;
        app.in.down[GLFW_KEY_D] = true;
        advance(3);
        app.in.down[GLFW_KEY_D] = false;
        ck(app.sim.px > xb, "player can move at start of next night");
    }
    drawFrame();

    // Forced evacuation at 04:00; failing to leave within the next game hour
    // gets the player caught (penalty path).
    app.sim.gameMin = kNightEndMin;
    step();
    ck(app.sim.escapeTriggered, "04:00 forces evacuation");
    {
        int cashBefore = app.sim.cash;
        app.sim.gameMin = kNightEndMin + 60.f;
        step();
        ck(app.sim.nightFailed && app.screen == AppScreen::DayAfter,
           "not escaping by 05:00 fails the night");
        ck(app.sim.cash == cashBefore - cashBefore / 2, "caught penalty halves cash");
    }

    // Runner: verify Prestige path choice on the failure day-after screen.
    {
        app.sim.path = Sim::Path::None;
        tap(GLFW_KEY_2);
        ck(app.sim.path == Sim::Path::Prestige, "key 2 selects Prestige path");
    }


    // -----------------------------------------------------------------
    // Title mouse click starts the night; ESC on title quits
    // -----------------------------------------------------------------
    app.screen = AppScreen::Title;
    app.sim.screen = Sim::Screen::Title;
    clearAll(app.in);
    app.in.mpressed = true;
    step();
    ck(app.screen == AppScreen::Night && app.sim.screen == Sim::Screen::Night,
       "mouse click transitions title -> night");
    ck(app.sim.gameMin == kNightStartMin, "mouse-start fresh night at 20:00");

    app.screen = AppScreen::Title;
    app.sim.screen = Sim::Screen::Title;
    app.quit = false;
    clearAll(app.in);
    tap(GLFW_KEY_ESCAPE);
    ck(app.quit, "ESC quits from title screen");
    drawFrame();  // title draw smoke test

    // -----------------------------------------------------------------
    // Summary
    // -----------------------------------------------------------------
    std::fprintf(stderr, "[selftest] %d checks, %d failures\n", gChecks, gFailures);

    app.audio.shutdown();
    app.r.shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();

    return gFailures ? 1 : 0;
}
