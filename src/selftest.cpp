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
    // Title -> opening story (Karta 2 prologue + Karta 1 house party) -> night
    // -----------------------------------------------------------------
    tap(GLFW_KEY_ENTER);
    ck(app.screen == AppScreen::Story && app.sim.screen == Sim::Screen::Story,
       "Enter transitions title -> opening story on App and Sim");
    ck(!app.sim.storyPages.empty() && app.sim.storyNext == Sim::StoryNext::FirstNight,
       "opening story pages built for the first night");
    {
        bool prologueChapter = false, prologueMiriam = false, houseParty = false;
        bool jonasDesc = false, dmitrijDesc = false;
        for (const auto& p : app.sim.storyPages) {
            if (p.chapter.find("KARTA 2 - PROLOG") != std::string::npos) prologueChapter = true;
            if (p.chapter.find("DOMÓWKA U ZIOMKA") != std::string::npos) houseParty = true;
            for (const auto& l : p.lines) {
                if (l.text.find("M…Miriam…") != std::string::npos) prologueMiriam = true;
                if (l.text.find("JONAS") != std::string::npos && l.text.find("inwestor") != std::string::npos)
                    jonasDesc = true;
                if (l.text.find("DMITRIJ") != std::string::npos && l.text.find("dres") != std::string::npos)
                    dmitrijDesc = true;
            }
        }
        ck(prologueChapter && prologueMiriam,
           "opening story includes Karta 2 prologue (exact Miriam line, ellipsis)");
        ck(houseParty && jonasDesc && dmitrijDesc,
           "opening story includes house-party intro and both characters");
    }
    {
        int before = app.sim.storyPage;
        int pages = (int)app.sim.storyPages.size();
        tap(GLFW_KEY_ENTER);
        if (pages > 1) ck(app.sim.storyPage == before + 1, "ENTER advances to the next story page");
        for (int i = 0; i < 64 && app.screen == AppScreen::Story; ++i) tap(GLFW_KEY_ENTER);
    }
    ck(app.screen == AppScreen::Night && app.sim.screen == Sim::Screen::Night,
       "advancing opening story transitions to night on App and Sim");
    ck(app.sim.storyPages.empty() && app.sim.storyNext == Sim::StoryNext::None,
       "finishing story clears story pages/next target");
    ck(app.sim.gameMin == kNightStartMin, "night starts at 20:00");
    ck(!app.sim.nightEnded && !app.sim.escapeTriggered, "fresh night state resets");
    ck(app.sim.cash == kStartBudget && kStartBudget == 100, "house starts with a $100 table budget");
    ck(app.sim.nightVenue == 0 && app.sim.guests.size() == 7, "house-party venue assigned");
    {
        bool foundJonas = false, foundDmitrij = false;
        for (const auto& g : app.sim.guests) {
            if (g.storyRole == StoryRole::Jonas && g.storyName == "JONAS") foundJonas = true;
            if (g.storyRole == StoryRole::Dmitrij && g.storyName == "DMITRIJ") foundDmitrij = true;
        }
        ck(foundJonas && foundDmitrij, "house-party story roles (Jonas/Dmitrij) assigned to Tiled guests");
        ck(!app.sim.tableDialogues.empty(), "house-party table dialogue lines prepared");
    }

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
    // Interaction menu / drink failure with no budget / close
    // -----------------------------------------------------------------
    tap(GLFW_KEY_E);
    ck(app.sim.interactOpen, "E opens contact menu near guest at spawn");
    int gIdx = app.sim.interactIdx;
    ck(gIdx >= 0 && gIdx < (int)app.sim.guests.size(), "contact menu targets valid guest");
    ck(gIdx >= 0 && app.sim.guests[gIdx].storyRole == StoryRole::Jonas &&
           app.sim.guestStoryName(app.sim.guests[gIdx]) == "JONAS",
       "contact menu near spawn shows story character Jonas");
    tap(GLFW_KEY_ESCAPE);
    ck(!app.sim.interactOpen, "ESC closes contact menu");

    // With no budget the drink option must fail cleanly and not change cash.
    {
        int budgetRestore = app.sim.cash;
        app.sim.cash = 0;
        tap(GLFW_KEY_E);
        ck(app.sim.interactOpen, "contact menu reopens");
        int cash0 = app.sim.cash;
        int intox0 = app.sim.guests[gIdx].intox;
        tap(GLFW_KEY_1);
        ck(app.sim.cash == cash0, "drink with no budget does not change cash");
        ck(app.sim.guests[gIdx].intox == intox0, "drink with no budget does not intoxicate guest");
        ck(app.sim.interactOpen, "menu stays open after failed drink");
        tap(GLFW_KEY_ESCAPE);
        app.sim.cash = budgetRestore;
    }

    // -----------------------------------------------------------------
    // Main poker game: player is the house / dealer. Deal order, budget
    // ante, rake always credited, loss deducts budget, mistakes punished.
    // -----------------------------------------------------------------
    auto cardOf = [](int rank, int suit) { return (rank << 2) | suit; };
    {
        const int pokerKeys[10] = {
            GLFW_KEY_1, GLFW_KEY_2, GLFW_KEY_1, GLFW_KEY_2, GLFW_KEY_B,
            GLFW_KEY_3, GLFW_KEY_B, GLFW_KEY_3, GLFW_KEY_B, GLFW_KEY_3
        };
        Guest savedPokerGuest = app.sim.guests[gIdx];

        tap(GLFW_KEY_E);
        ck(app.sim.interactOpen, "menu opens for poker");
        gIdx = app.sim.interactIdx;
        int budgetBefore = app.sim.cash;
        int guestCashBefore = app.sim.guests[gIdx].cash;
        int guestTrustBefore = app.sim.guests[gIdx].trust;
        tap(GLFW_KEY_2);
        ck(app.sim.miniActive, "key 2 starts the main poker game");
        ck(!app.sim.interactOpen, "interaction menu closed when poker starts");
        ck(app.sim.miniGuest == gIdx, "poker uses selected guest");
        ck(app.sim.pokerAnte == 10 && app.sim.miniPot == 20,
           "both sides post a $10 ante ($20 pot)");
        ck(app.sim.cash == budgetBefore - 10, "house ante is deducted from its budget");
        ck(app.sim.guests[gIdx].cash == guestCashBefore - 10, "guest ante is deducted");
        ck(app.sim.pokerDeckPos == 0 && app.sim.pokerBoardCount == 0 && app.sim.pokerDealStep == 0,
           "fresh poker hand state initialized");
        {
            bool deckOk = true;
            bool seen[60] = {};
            for (int i = 0; i < 52; ++i) {
                int c = app.sim.pokerDeck[i];
                int rank = c >> 2;
                int suit = c & 3;
                if (rank < 2 || rank > 14 || suit < 0 || suit > 3 || seen[c]) deckOk = false;
                seen[c] = true;
            }
            ck(deckOk, "poker deck is a shuffled 52-card deck with no duplicates");
        }
        ck(app.sim.pokerExpectedAction() == Sim::PokerAction::Guest,
           "first card goes to guest on dealer's left");

        // Wrong action while guest card is due: fine + trust loss, no card.
        tap(GLFW_KEY_2);
        ck(app.sim.pokerMistakes == 1, "wrong deal action counts as a mistake");
        ck(app.sim.cash == budgetBefore - 10 - 5, "misdeal fines the house budget $5");
        ck(app.sim.pokerDealStep == 0 && app.sim.pokerGuestCards[0] == 0,
           "mistake does not consume or deal a card");
        ck(app.sim.guests[gIdx].trust == guestTrustBefore - 10,
           "misdeal lowers guest trust by 10");

        // Correct deal order.
        tap(GLFW_KEY_1);
        ck(app.sim.pokerDealStep == 1 && app.sim.pokerGuestCards[0] != 0,
           "key 1 deals first guest card");
        tap(GLFW_KEY_2);
        ck(app.sim.pokerDealStep == 2 && app.sim.pokerHouseCards[0] != 0,
           "key 2 deals first house card");
        tap(GLFW_KEY_1);
        tap(GLFW_KEY_2);
        ck(app.sim.pokerHouseCards[1] != 0 && app.sim.pokerGuestCards[1] != 0,
           "second round completes both hole-card pairs");
        tap(GLFW_KEY_B);
        ck(app.sim.pokerBurnCount == 1 && app.sim.pokerBoardCount == 0,
           "burn card precedes the flop");
        tap(GLFW_KEY_3);
        ck(app.sim.pokerBoardCount == 3 && app.sim.pokerDealStep == 6,
           "flop deals three board cards");
        tap(GLFW_KEY_B);
        ck(app.sim.pokerBurnCount == 2, "burn card precedes the turn");
        tap(GLFW_KEY_3);
        ck(app.sim.pokerBoardCount == 4 && app.sim.pokerDealStep == 8,
           "turn deals one board card");
        tap(GLFW_KEY_B);
        ck(app.sim.pokerBurnCount == 3, "burn card precedes the river");
        int cashAfterMistake = app.sim.cash;
        tap(GLFW_KEY_3);
        ck(app.sim.miniRevealed && app.sim.miniActive, "river settles and reveals the hand");
        ck(app.sim.pokerBoardCount == 5 && app.sim.pokerDealStep == Sim::kPokerDealSteps,
           "hand completes full 5-card board after 10 deal steps");
        ck(app.sim.pokerDeckPos == 12, "4 hole cards + 3 burns + 5 board = 12 cards consumed");
        ck(app.sim.pokerHouseScore > 0 && app.sim.pokerGuestScore > 0,
           "both Hold'em hands evaluated");
        ck(app.sim.miniResult >= -1 && app.sim.miniResult <= 1,
           "settled poker result is win/tie/loss");
        ck(app.sim.pokerRake >= 1 && app.sim.lastRake == app.sim.pokerRake,
           "prowizja computed and recorded");
        {
            int remaining = app.sim.miniPot - app.sim.pokerRake;
            int expectedGain = app.sim.pokerRake;
            if (app.sim.miniResult == 1) expectedGain += remaining;
            else if (app.sim.miniResult == 0) expectedGain += remaining / 2;
            ck(app.sim.cash == cashAfterMistake + expectedGain,
               "payout matches result and rake is always credited");
        }
        tap(GLFW_KEY_ENTER);
        ck(!app.sim.miniActive, "ENTER closes revealed poker hand");

        // Controlled guest win: budget drops, prowizja is still credited.
        {
            Guest& g = app.sim.guests[gIdx];
            g.cash = 100;
            g.resist = 0;
            g.intox = 30;
            app.sim.cash = 100;
            app.sim.startMiniGame(gIdx);
            ck(app.sim.miniActive, "controlled poker hand starts");
            const int guestWinDeck[12] = {
                cardOf(14, 0), cardOf(2, 0), cardOf(14, 1), cardOf(7, 1),
                cardOf(3, 3), cardOf(13, 0), cardOf(12, 0), cardOf(11, 0),
                cardOf(3, 2), cardOf(9, 3), cardOf(4, 2), cardOf(5, 3)
            };
            for (int i = 0; i < 12; ++i) app.sim.pokerDeck[i] = guestWinDeck[i];
            app.sim.pokerDeckPos = 0;
            for (int k : pokerKeys) tap(k);
            ck(app.sim.miniRevealed && app.sim.miniResult == -1,
               "controlled hand: ace-pair guest beats house");
            ck(app.sim.pokerRake == 4 && app.sim.lastRake == 4,
               "prowizja is 20% of the $20 pot ($4)");
            ck(app.sim.cash == 94,
               "lost hand still credits $4 rake but budget drops $10 ante to $94");
            ck(app.sim.pokerNet == -6 && app.sim.cash < 100,
               "house loses money on a lost hand ($100 -> $94)");
            ck(app.sim.guests[gIdx].cash == 106,
               "winning guest receives pot minus rake ($100 -> $94 -> $106)");
            tap(GLFW_KEY_ENTER);
            ck(!app.sim.miniActive, "controlled lost hand closes with ENTER");
        }

        // Controlled house win: full pot minus rake, budget grows by ante.
        {
            Guest& g = app.sim.guests[gIdx];
            g.cash = 100;
            g.resist = 0;
            g.intox = 30;
            app.sim.cash = 100;
            app.sim.startMiniGame(gIdx);
            const int houseWinDeck[12] = {
                cardOf(2, 0), cardOf(14, 0), cardOf(7, 1), cardOf(14, 1),
                cardOf(3, 3), cardOf(13, 0), cardOf(12, 0), cardOf(11, 0),
                cardOf(3, 2), cardOf(9, 3), cardOf(4, 2), cardOf(5, 3)
            };
            for (int i = 0; i < 12; ++i) app.sim.pokerDeck[i] = houseWinDeck[i];
            app.sim.pokerDeckPos = 0;
            for (int k : pokerKeys) tap(k);
            ck(app.sim.miniRevealed && app.sim.miniResult == 1,
               "controlled hand: house ace-pair wins");
            ck(app.sim.cash == 110,
               "won hand pays pot minus rake plus rake -> budget +$10");
            ck(app.sim.pokerNet == 10, "winning hand net is +$10 (the guest ante)");
            ck(app.sim.guests[gIdx].cash == 90, "losing guest forfeits ante");
            tap(GLFW_KEY_ENTER);
        }

        // Three misdeals void the hand and penalize the house.
        {
            Guest& g = app.sim.guests[gIdx];
            g.cash = 100;
            g.resist = 0;
            g.intox = 30;
            app.sim.cash = 100;
            app.sim.dealerManual = false;
            app.sim.rakeMagnet = false;
            app.sim.startMiniGame(gIdx);
            int trust0 = g.trust;
            tap(GLFW_KEY_2);
            tap(GLFW_KEY_2);
            tap(GLFW_KEY_2);
            ck(app.sim.pokerMistakes == 3 && app.sim.miniRevealed,
               "third mistake ends the hand as a misdeal");
            ck(app.sim.miniResult == -2, "three mistakes void the hand");
            ck(app.sim.pokerBoardCount == 0 && app.sim.pokerDealStep == 0,
               "voided hand dealt no cards");
            ck(app.sim.cash == 79,
               "3x$5 fines + lost ante -$6 net +$4 rake leaves $79");
            ck(app.sim.pokerNet == -21 && app.sim.pokerRake == 4,
               "misdeal penalizes budget but still credits rake");
            ck(g.trust == trust0 - 30, "three misdeals cost 30 guest trust");
            ck(g.cash == 106, "voided hand returns pot minus rake to guest");
            tap(GLFW_KEY_ENTER);
            ck(!app.sim.miniActive, "misdeal result closes with ENTER");
        }

        // Dealer manual upgrade reduces the misdeal fine to $2.
        {
            Guest& g = app.sim.guests[gIdx];
            g.cash = 100;
            g.resist = 0;
            g.intox = 30;
            app.sim.cash = 100;
            app.sim.dealerManual = true;
            app.sim.startMiniGame(gIdx);
            tap(GLFW_KEY_2);
            ck(app.sim.pokerMistakes == 1 && app.sim.cash == 88,
               "dealer manual reduces misdeal fine to $2 ($100 - $10 ante - $2)");
            tap(GLFW_KEY_2);
            tap(GLFW_KEY_2);
            ck(app.sim.miniRevealed && app.sim.cash == 88,
               "three $2 fines + lost ante -$6 + $4 rake leaves $88");
            tap(GLFW_KEY_ENTER);
            app.sim.dealerManual = false;
            app.sim.rakeMagnet = false;
        }

        // Broke guest / insufficient budget edge cases.
        {
            int savedGuestCash = app.sim.guests[2].cash;
            app.sim.guests[2].cash = 0;
            app.sim.startMiniGame(2);
            ck(!app.sim.miniActive, "broke guest does not start poker");
            ck(app.sim.guests[2].cash == 0, "broke guest cash never goes negative");
            app.sim.guests[2].cash = 1;
            app.sim.startMiniGame(2);
            ck(!app.sim.miniActive, "guest with less than $2 cannot post minimum ante");
            app.sim.guests[2].cash = 100;
            int savedBudget = app.sim.cash;
            app.sim.cash = 0;
            app.sim.startMiniGame(2);
            ck(!app.sim.miniActive, "house with no budget cannot deal poker");
            app.sim.cash = savedBudget;
            app.sim.guests[2].cash = savedGuestCash;
        }

        // Card invariants across many rounds.
        {
            int savedCash = app.sim.cash;
            int savedRep = app.sim.rep;
            Guest savedGuest = app.sim.guests[0];
            bool roundsOk = true;
            for (int i = 0; i < 20 && roundsOk; ++i) {
                Guest& g = app.sim.guests[0];
                g.cash = 100;
                g.resist = 0;
                g.intox = 30;
                app.sim.cash = 100;
                app.sim.miniActive = false;
                app.sim.startMiniGame(0);
                if (!app.sim.miniActive) { roundsOk = false; break; }
                bool seen[60] = {};
                for (int j = 0; j < 12; ++j) {
                    int c = app.sim.pokerDeck[j];
                    int rank = c >> 2;
                    int suit = c & 3;
                    if (rank < 2 || rank > 14 || suit < 0 || suit > 3 || seen[c]) {
                        roundsOk = false;
                        break;
                    }
                    seen[c] = true;
                }
                if (!roundsOk) break;
                while (app.sim.pokerDealStep < Sim::kPokerDealSteps) app.sim.pokerDealCard();
                if (!app.sim.miniRevealed || app.sim.pokerBoardCount != 5 ||
                    app.sim.pokerBurnCount != 3 || app.sim.pokerHouseScore <= 0 ||
                    app.sim.pokerGuestScore <= 0 || app.sim.miniResult < -1 ||
                    app.sim.miniResult > 1)
                    roundsOk = false;
                app.sim.finishMini();
            }
            ck(roundsOk, "20 poker rounds deal unique valid cards with 5-card board and 3 burns");
            app.sim.cash = savedCash;
            app.sim.rep = savedRep;
            app.sim.guests[0] = savedGuest;
            app.sim.miniActive = false;
        }

        // Hand evaluator coverage.
        {
            auto score5 = [&](int a, int b, int c, int d, int e) {
                int arr[5] = {a, b, c, d, e};
                return app.sim.evaluatePokerCards(arr, 5);
            };
            int sf = score5(cardOf(10, 0), cardOf(11, 0), cardOf(12, 0), cardOf(13, 0), cardOf(14, 0));
            int quads = score5(cardOf(9, 0), cardOf(9, 1), cardOf(9, 2), cardOf(9, 3), cardOf(2, 0));
            int full = score5(cardOf(13, 0), cardOf(13, 1), cardOf(13, 2), cardOf(2, 0), cardOf(2, 1));
            int flush = score5(cardOf(14, 0), cardOf(13, 0), cardOf(12, 0), cardOf(11, 0), cardOf(9, 0));
            int straight = score5(cardOf(6, 0), cardOf(5, 1), cardOf(4, 2), cardOf(3, 3), cardOf(2, 0));
            int wheel = score5(cardOf(14, 0), cardOf(2, 1), cardOf(3, 2), cardOf(4, 3), cardOf(5, 0));
            int trips = score5(cardOf(7, 0), cardOf(7, 1), cardOf(7, 2), cardOf(13, 0), cardOf(2, 3));
            int twoPair = score5(cardOf(12, 0), cardOf(12, 1), cardOf(5, 2), cardOf(5, 3), cardOf(14, 0));
            int pair = score5(cardOf(11, 0), cardOf(11, 1), cardOf(14, 0), cardOf(13, 1), cardOf(3, 2));
            int high = score5(cardOf(14, 0), cardOf(13, 1), cardOf(12, 2), cardOf(11, 3), cardOf(9, 0));
            ck(sf > quads && quads > full && full > flush && flush > straight &&
                   straight > trips && trips > twoPair && twoPair > pair && pair > high,
               "poker evaluator ranks all hand categories correctly");
            ck(wheel < straight, "wheel A-2-3-4-5 counts as a five-high straight");
            ck(app.sim.pokerHandName(sf) == "POKER" && app.sim.pokerHandName(quads) == "KARET" &&
                   app.sim.pokerHandName(full) == "FULL HOUSE" &&
                   app.sim.pokerHandName(flush) == "KOLOR" &&
                   app.sim.pokerHandName(straight) == "STRIT" &&
                   app.sim.pokerHandName(trips) == "TRÓJKA" &&
                   app.sim.pokerHandName(twoPair) == "DWIE PARY" &&
                   app.sim.pokerHandName(pair) == "PARA" &&
                   app.sim.pokerHandName(high) == "WYSOKA KARTA",
               "poker hand names cover all nine categories");
            int seven[7] = {
                cardOf(14, 0), cardOf(14, 1), cardOf(2, 0), cardOf(13, 0),
                cardOf(12, 0), cardOf(11, 0), cardOf(9, 0)
            };
            ck(app.sim.evaluatePokerCards(seven, 7) == flush,
               "7-card evaluator picks the best 5-card flush");
        }

        // Restore state for the rest of the flow.
        app.sim.cash = budgetBefore;
        app.sim.guests[gIdx] = savedPokerGuest;
        app.sim.dealerManual = false;
        app.sim.rakeMagnet = false;
        app.sim.miniActive = false;
        app.sim.miniGuest = -1;
        app.sim.miniPot = 0;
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
    // Day-after: phone call story, path choice, upgrades, next night
    // -----------------------------------------------------------------
    ck(app.sim.path == Sim::Path::None, "day-after starts with no career path");
    ck(app.sim.dayStoryActive && app.sim.houseCallShown,
       "phone-call story opens after house night");
    ck(!app.sim.dayStoryPages.empty(), "phone-call story pages built");
    {
        bool phoneOk = false;
        for (const auto& p : app.sim.dayStoryPages)
            if (p.chapter.find("TELEFON") != std::string::npos) phoneOk = true;
        ck(phoneOk &&
               (app.sim.lastCallerRole == (int)StoryRole::Jonas ||
                app.sim.lastCallerRole == (int)StoryRole::Dmitrij),
           "phone call is from Jonas or Dmitrij based on house-night result");
        std::vector<StoryPage> jp, dp;
        Color ac;
        app.sim.buildPhoneCallPages((int)StoryRole::Jonas, jp, ac);
        app.sim.buildPhoneCallPages((int)StoryRole::Dmitrij, dp, ac);
        bool jOk = false, dOk = false;
        for (const auto& pg : jp)
            for (const auto& l : pg.lines)
                if (l.text.find("SALONY") != std::string::npos) jOk = true;
        for (const auto& pg : dp)
            for (const auto& l : pg.lines)
                if (l.text.find("UNDERGROUND") != std::string::npos) dOk = true;
        ck(!jp.empty() && !dp.empty() && jOk && dOk,
           "Jonas invites to Salony and Dmitrij invites to Underground");
        int sJF = app.sim.jonasFavor, sDF = app.sim.dmitrijFavor;
        int sJW = app.sim.jonasWon, sDW = app.sim.dmitrijWon;
        app.sim.jonasFavor = app.sim.dmitrijFavor = 0;
        app.sim.jonasWon = app.sim.dmitrijWon = 0;
        bool tieJonas = app.sim.chooseCaller() == (int)StoryRole::Jonas;
        app.sim.dmitrijWon = 80;
        bool dmitrijWonMore = app.sim.chooseCaller() == (int)StoryRole::Dmitrij;
        app.sim.dmitrijWon = 0;
        app.sim.jonasFavor = 3;
        bool jonasPleasedMore = app.sim.chooseCaller() == (int)StoryRole::Jonas;
        app.sim.jonasFavor = sJF; app.sim.dmitrijFavor = sDF;
        app.sim.jonasWon = sJW; app.sim.dmitrijWon = sDW;
        ck(tieJonas && dmitrijWonMore && jonasPleasedMore,
           "caller choice depends on winnings and favor with Matthias");
    }
    {
        int beforePage = app.sim.dayStoryPage;
        int callPages = (int)app.sim.dayStoryPages.size();
        tap(GLFW_KEY_ENTER);
        if (callPages > 1) ck(app.sim.dayStoryPage == beforePage + 1,
                              "ENTER advances phone-call story page");
        for (int i = 0; i < 64 && app.sim.dayStoryActive; ++i) tap(GLFW_KEY_ENTER);
        ck(!app.sim.dayStoryActive, "advancing phone-call pages closes the story modal");
    }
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
    ck(app.sim.dealerManual && app.sim.cash == 0, "key 3 buys dealer manual for $700");
    tap(GLFW_KEY_2);
    ck(!app.sim.rakeMagnet && app.sim.cash == 0, "key 2 cannot buy unaffordable magnet");
    tap(GLFW_KEY_K);
    ck(!app.sim.rakeMagnet && app.sim.cash == 0, "K skips unaffordable unowned upgrade");
    app.sim.cash = 600;
    tap(GLFW_KEY_K);
    ck(app.sim.rakeMagnet && app.sim.cash == 100, "K quick-buys next affordable upgrade");
    tap(GLFW_KEY_K);
    ck(app.sim.cash == 100, "K does nothing when everything is owned");

    // Enter starts the path intro story, then the next night.
    tap(GLFW_KEY_ENTER);
    ck(app.screen == AppScreen::Story && app.sim.screen == Sim::Screen::Story,
       "ENTER with Underground path opens path intro story");
    {
        bool undergroundStory = false;
        for (const auto& p : app.sim.storyPages)
            if (p.chapter.find("UNDERGROUND") != std::string::npos) undergroundStory = true;
        ck(undergroundStory && !app.sim.storyPages.empty(),
           "Underground intro tells garage/Peter/Christopher story");
    }
    tap(GLFW_KEY_ESCAPE);
    ck(app.sim.pathIntroShown, "ESC skips path intro and marks it shown");
    ck(app.screen == AppScreen::Night && app.sim.screen == Sim::Screen::Night,
       "path intro transitions DayAfter -> Night (App sync)");
    ck(!app.sim.nightEnded && !app.sim.escapeTriggered && app.sim.gameMin == kNightStartMin,
       "next night resets night state");
    ck(app.sim.px == app.sim.spawnX && app.sim.py == app.sim.spawnY,
       "next night respawns player at safe map spawn");
    ck(app.sim.cash == 100 && app.sim.hasBackpack && app.sim.rakeMagnet && app.sim.dealerManual,
       "budget/upgrades/path carry over to next night");
    {
        bool foundD = false, foundP = false, foundC = false;
        bool wrongVenue = false;
        for (const auto& g : app.sim.guests) {
            if (g.storyRole == StoryRole::Dmitrij && g.storyName == "DMITRIJ") foundD = true;
            if (g.storyRole == StoryRole::Peter && g.storyName == "PETER") foundP = true;
            if (g.storyRole == StoryRole::Christopher && g.storyName == "CHRISTOPHER") foundC = true;
            if (g.storyRole == StoryRole::Jonas || g.storyRole == StoryRole::Ken ||
                g.storyRole == StoryRole::Margaret) wrongVenue = true;
        }
        ck(foundD && foundP && foundC && !wrongVenue && app.sim.nightVenue == 1,
           "Underground venue assigns Dmitrij/Peter/Christopher roles");
        ck(!app.sim.tableDialogues.empty(), "Underground table dialogues prepared");
    }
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

    // Prestige (Salony) path intro, roles, and the post-night anonymous SMS.
    {
        app.sim.pathIntroShown = false;
        tap(GLFW_KEY_ENTER);
        ck(app.screen == AppScreen::Story && app.sim.screen == Sim::Screen::Story,
           "ENTER with Salony path opens path intro story");
        bool salonyStory = false;
        for (const auto& p : app.sim.storyPages)
            if (p.chapter.find("SALONY") != std::string::npos) salonyStory = true;
        ck(salonyStory, "Salony intro tells charity gala/Ken/Margaret story");
        tap(GLFW_KEY_ESCAPE);
        ck(app.screen == AppScreen::Night && app.sim.nightVenue == 2,
           "Salony path intro starts gala night");
        bool wrongVenue = false, foundJonas = false, foundKen = false, foundMargaret = false;
        for (const auto& g : app.sim.guests) {
            if (g.storyRole == StoryRole::Jonas) foundJonas = true;
            else if (g.storyRole == StoryRole::Ken) foundKen = true;
            else if (g.storyRole == StoryRole::Margaret) foundMargaret = true;
            else if (g.storyRole == StoryRole::Dmitrij || g.storyRole == StoryRole::Peter ||
                     g.storyRole == StoryRole::Christopher) wrongVenue = true;
        }
        ck(!wrongVenue && foundJonas && foundKen && foundMargaret,
           "Salony venue assigns Jonas/Ken/Margaret roles");
    }
    {
        app.sim.endNight(true);
        step();
        ck(app.screen == AppScreen::DayAfter && app.sim.dayStoryActive,
           "successful path night opens anonymous SMS story");
        ck(app.sim.smsShown && !app.sim.dayStoryPages.empty(),
           "anonymous SMS pages built after venue night");
        bool smsOk = false;
        for (const auto& p : app.sim.dayStoryPages)
            if (p.chapter.find("SMS") != std::string::npos) smsOk = true;
        ck(smsOk, "SMS story chapter present");
        tap(GLFW_KEY_ESCAPE);
        ck(!app.sim.dayStoryActive, "ESC dismisses SMS story");
    }

    // -----------------------------------------------------------------
    // PSY alarm removed: an idle night never makes guests flee on its own.
    // -----------------------------------------------------------------
    {
        app.sim.startNight();
        app.screen = AppScreen::Night;
        app.sim.cash = kStartBudget;
        bool anyFled = false;
        for (int i = 0; i < 800 && app.screen == AppScreen::Night; ++i) {
            step(0.05f);
            for (const auto& g : app.sim.guests)
                if (g.fleeing) anyFled = true;
        }
        ck(!anyFled, "idle night has no random PSY alert / guest flee");
        ck(!app.sim.escapeTriggered && app.sim.gameMin < kNightEndMin &&
               app.screen == AppScreen::Night,
           "idle night stays calm before 04:00 forced evacuation");
    }

    // -----------------------------------------------------------------
    // Title mouse click starts the opening story; ESC on title quits
    // -----------------------------------------------------------------
    app.screen = AppScreen::Title;
    app.sim.screen = Sim::Screen::Title;
    clearAll(app.in);
    app.in.mpressed = true;
    step();
    ck(app.screen == AppScreen::Story && app.sim.screen == Sim::Screen::Story,
       "mouse click transitions title -> opening story");
    tap(GLFW_KEY_ESCAPE);
    ck(app.screen == AppScreen::Night && app.sim.screen == Sim::Screen::Night,
       "ESC skips opening story into a fresh night");
    ck(app.sim.gameMin == kNightStartMin, "mouse-start night at 20:00");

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
