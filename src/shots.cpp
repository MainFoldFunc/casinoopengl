#include "shots.h"

#include <filesystem>
#include <functional>
#include <initializer_list>
#include <vector>

#include "app.h"
#include "gl.h"
#include "render.h"

namespace {

int cid(int suit, int rank) { return makeCard(suit, rank).id; }

const float kDt = 1.0f / 60.0f;

void advance(App& app, float seconds) {
    int n = std::max(1, (int)std::lround(seconds / kDt));
    for (int i = 0; i < n; ++i) {
        app.update(kDt);
        app.in.clearEdges();
    }
}

bool advanceUntil(App& app, const std::function<bool()>& pred, float maxSeconds) {
    int n = (int)std::lround(maxSeconds / kDt);
    for (int i = 0; i < n; ++i) {
        if (pred()) return true;
        app.update(kDt);
        app.in.clearEdges();
    }
    return pred();
}

void rigShoe(BlackjackGame& g, std::initializer_list<int> top) {
    int p = g.shoe.pos;
    int i = 0;
    for (int c : top) {
        if (p + i < (int)g.shoe.cards.size()) g.shoe.cards[p + i] = (uint8_t)c;
        ++i;
    }
}

void freshApp(App& app, uint32_t seed) {
    app.boot(true, seed, true, true);
    app.fade = 0.0f;
    app.fadeDir = 0;
}

// Boots into the table in the Dealing phase with a rigged shoe.
void beginDeal(App& app, uint32_t seed, int bet, std::initializer_list<int> top) {
    freshApp(app, seed);
    app.enterTable();
    app.game.addBet(bet);
    rigShoe(app.game, top);
    app.bankrollShown = (float)app.game.bankroll;
    app.game.deal();
    app.drainGameEvents();
    app.syncPhase();
}

bool snap(App& app, const std::string& path) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    app.r.beginFrame();
    app.draw();
    return app.r.saveFbo(path, 3);
}

struct Scenario {
    const char* name;
    std::function<bool(App&, const std::string&, uint32_t)> run;
};

}  // namespace

int runShots(const std::string& dir, const std::string& only, const std::string& outPath, uint32_t seed) {
    if (!glfwInit()) {
        std::fprintf(stderr, "[shots] glfwInit failed\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* win = glfwCreateWindow(VW * 3, VH * 3, "velvet-palms-shots", nullptr, nullptr);
    if (!win) {
        std::fprintf(stderr, "[shots] failed to create hidden GLFW window\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(win);

    App app;
    if (!app.r.init()) {
        std::fprintf(stderr, "[shots] renderer init failed\n");
        glfwDestroyWindow(win);
        glfwTerminate();
        return 1;
    }

    const std::string base = dir.empty() ? "screenshots" : dir;
    auto outFor = [&](const char* name) {
        if (!only.empty() && !outPath.empty()) return outPath;
        return base + "/" + name + ".png";
    };

    std::vector<Scenario> scenarios = {
        {"title",
         [](App& a, const std::string& out, uint32_t seed) {
             freshApp(a, seed);
             advance(a, 1.1f);
             return snap(a, out);
         }},
        {"lobby",
         [](App& a, const std::string& out, uint32_t seed) {
             freshApp(a, seed);
             a.save.lifetimeWager = 4200;
             a.save.hands = 87;
             a.save.wins = 42;
             a.save.losses = 38;
             a.save.pushes = 7;
             a.save.blackjacks = 4;
             a.save.bestWin = 275;
             a.save.cardBack = 1;
             a.game.bankroll = 1845;
             a.prevUnlocked = a.save.unlockedBacks();
             a.enterLobby();
             a.bankrollShown = 1845.0f;
             advance(a, 0.9f);
             return snap(a, out);
         }},
        {"table_bet",
         [](App& a, const std::string& out, uint32_t seed) {
             freshApp(a, seed);
             a.enterTable();
             a.game.addBet(25);
             a.game.addBet(25);
             a.game.addBet(5);
             a.bankrollShown = (float)a.game.bankroll;
             advance(a, 0.9f);
             return snap(a, out);
         }},
        {"table_deal",
         [](App& a, const std::string& out, uint32_t seed) {
             beginDeal(a, seed, 25, {cid(0, 0), cid(3, 12), cid(1, 12), cid(2, 6)});
             advance(a, 0.36f);
             return snap(a, out);
         }},
        {"table_player",
         [](App& a, const std::string& out, uint32_t seed) {
             beginDeal(a, seed, 25, {cid(0, 7), cid(3, 8), cid(1, 7), cid(2, 6)});
             advanceUntil(a, [&]() { return a.game.phase == BJPhase::PlayerTurn; }, 3.0f);
             advance(a, 0.22f);
             a.bankrollShown = (float)a.game.bankroll;
             return snap(a, out);
         }},
        {"table_split",
         [](App& a, const std::string& out, uint32_t seed) {
             beginDeal(a, seed, 25, {cid(0, 7), cid(3, 8), cid(1, 7), cid(2, 6), cid(2, 2), cid(3, 9)});
             advanceUntil(a, [&]() { return a.game.phase == BJPhase::PlayerTurn; }, 3.0f);
             advance(a, 0.1f);
             a.tableActionSplit();
             advance(a, 0.75f);
             a.bankrollShown = (float)a.game.bankroll;
             return snap(a, out);
         }},
        {"table_blackjack",
         [](App& a, const std::string& out, uint32_t seed) {
             beginDeal(a, seed, 100, {cid(0, 0), cid(3, 8), cid(1, 12), cid(2, 6), cid(2, 9)});
             bool settled = advanceUntil(a, [&]() { return a.game.phase == BJPhase::Settle; }, 9.0f);
             if (!settled) std::fprintf(stderr, "[shots] blackjack scenario did not settle\n");
             advance(a, 0.45f);
             a.bankrollShown = (float)a.game.bankroll;
             return snap(a, out);
         }},
        {"table_win",
         [](App& a, const std::string& out, uint32_t seed) {
             beginDeal(a, seed, 50, {cid(2, 10), cid(0, 9), cid(3, 8), cid(1, 6)});
             advanceUntil(a, [&]() { return a.game.phase == BJPhase::PlayerTurn; }, 3.0f);
             advance(a, 0.1f);
             a.tableActionStand();
             bool settled = advanceUntil(a, [&]() { return a.game.phase == BJPhase::Settle; }, 6.0f);
             if (!settled) std::fprintf(stderr, "[shots] win scenario did not settle\n");
             advance(a, 0.45f);
             a.bankrollShown = (float)a.game.bankroll;
             return snap(a, out);
         }},
        {"help",
         [](App& a, const std::string& out, uint32_t seed) {
             freshApp(a, seed);
             a.enterTable();
             advance(a, 0.4f);
             a.showHelp = true;
             advance(a, 0.3f);
             return snap(a, out);
         }},
    };

    int failures = 0;
    for (const Scenario& sc : scenarios) {
        if (!only.empty() && only != sc.name) continue;
        std::string out = outFor(sc.name);
        bool ok = sc.run(app, out, seed);
        std::printf("[shots] %s -> %s (%s)\n", sc.name, out.c_str(), ok ? "ok" : "failed");
        if (!ok) failures++;
    }
    if (!only.empty()) {
        bool found = false;
        for (const Scenario& sc : scenarios)
            if (only == sc.name) found = true;
        if (!found) {
            std::fprintf(stderr, "[shots] unknown scenario '%s'\n", only.c_str());
            failures++;
        }
    }

    app.r.shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();
    return failures == 0 ? 0 : 1;
}
