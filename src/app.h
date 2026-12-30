// VELVET PALMS - application state (screens, input, FX, shared UI helpers).
#pragma once

#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "audio.h"
#include "core.h"
#include "game/blackjack.h"
#include "game/save.h"
#include "gen/icon_data.h"
#include "render.h"

static constexpr int kChipValues[5] = {1, 5, 25, 100, 500};

struct Input {
    bool down[512]{};
    bool pressed[512]{};
    bool released[512]{};
    float mx = 0, my = 0;  // virtual coordinates (480x270 space)
    float rawMx = 0, rawMy = 0;
    bool mdown = false, mpressed = false, mreleased = false;

    bool key(int k) const { return k >= 0 && k < 512 && pressed[k]; }
    bool keyDown(int k) const { return k >= 0 && k < 512 && down[k]; }
    bool keyUp(int k) const { return k >= 0 && k < 512 && released[k]; }
    bool mouseIn(float x, float y, float w, float h) const { return mx >= x && my >= y && mx < x + w && my < y + h; }
    bool clickIn(float x, float y, float w, float h) const { return mpressed && mouseIn(x, y, w, h); }
    void clearEdges();
};

enum class Screen { Title, Lobby, Table };

// --- juice / FX ---
struct Particle {
    float x = 0, y = 0, vx = 0, vy = 0;
    float life = 0, maxLife = 1;
    float size = 2, grav = 0, drag = 0, phase = 0, sway = 0;
    Color c;
    uint8_t kind = 0;  // 0 = pixel, 1 = glow sprite, 2 = confetti, 3 = icon sprite
    int icon = 0;
};

struct FloatText {
    float x = 0, y = 0, vy = -14, life = 0, maxLife = 1.2f;
    std::string s;
    Color c;
    float scale = 1;
    FontId font = FontId::Big;
};

struct FlyChip {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float delay = 0, t = 0, dur = 0.5f;
    int denom = 0;
    bool fadeOut = false;
    bool landed = false;
    float arc = 12;
};

struct Toast {
    std::string s;
    Color c;
    float life = 0, maxLife = 2.4f;
};

struct CardFlight {
    int target = 0;  // 0..3 hand, 4 = dealer
    int idx = 0;
    int card = 0;
    bool faceUp = true;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float t = 0, dur = 0.3f;
    float delay = 0;
};

class App {
public:
    Renderer r;
    Audio audio;
    SaveData save;
    BlackjackGame game;
    Input in;

    // global state
    bool quit = false;
    Screen screen = Screen::Title;
    bool showHelp = false;
    float T = 0, dt = 0;
    Rng fxRng{0xC0FFEE1234ULL};
    float fade = 0.0f;  // 1 = fully black
    int fadeDir = -1;   // -1 fading in, +1 fading out, 0 idle
    std::function<void()> fadeAction;
    float bankrollShown = 500;
    int prevUnlocked = 1;
    float helpAnim = 0;
    uint32_t seed_ = 1;

    // FX containers
    std::vector<Particle> parts;
    std::vector<FloatText> floats;
    std::vector<FlyChip> chipFlies;
    std::vector<Toast> toasts;

    // title state
    float titleEmitT = 0;

    // lobby state
    float lobbyT = 0;
    float backChangeT = 0;
    float lobbyEmitT = 0;

    // table state
    int shown[5]{};  // revealed cards per hand (0..3) and dealer (4)
    std::deque<CardFlight> cardQueue;
    std::vector<CardFlight> cardActive;
    float cardLaunchT = 0;
    float holeFlip = 0;
    bool holeFlipping = false;
    bool holeFaceUp = false;
    BJPhase lastPhase = BJPhase::Settle;
    float phaseT = 0;
    int dealerStep = 0;
    float dealerTimer = 0;
    int expr = 0;  // dealer expression override 0 neutral,1 blink,2 happy,3 sad,4 wow
    float exprTimer = 0;
    float blinkTimer = 2.5f, blinkT = 0;
    std::string bubbleText;
    float bubbleT = 0, bubbleDur = 0;
    std::string bannerText;
    Color bannerCol;
    float bannerT = 0, bannerDur = 0;
    bool bannerOn = false;
    float dealWaitT = 0;
    float nextRoundDelay = 3.0f;
    bool settleFxDone = false;
    float inputLock = 0;  // brief lock after actions
    float shakeMag = 0, shakeT = 0, shakeDur = 0.35f, shakeX = 0, shakeY = 0;
    void kick(float mag, float dur);

    // ---------- core lifecycle ----------
    void boot(bool fresh, uint32_t seed, bool nosave, bool startMuted);
    void update(float dt);
    void draw();

    // ---------- transitions & persistence ----------
    void transition(std::function<void()> fn);
    bool busyTransition() const { return fadeDir != 0; }
    void syncSave(bool write, bool notify);
    void applySaveToGame();

    // ---------- update / draw dispatch ----------
    void updateTitle(float dt);
    void drawTitle();
    void updateLobby(float dt);
    void drawLobby();
    void updateTable(float dt);
    void drawTable();

    // ---------- shared FX ----------
    void updateFx(float dt);
    void drawFx();
    void drawToasts();
    void spawnConfetti(int n, float cx, float cy, float spread, float upSpeed = 90.0f);
    void spawnSparkles(float cx, float cy, int n, Color c, float speed = 40.0f);
    void spawnFloat(float x, float y, const std::string& text, Color c, float scale = 1.0f,
                    FontId font = FontId::Big, float life = 1.2f);
    void spawnChipFly(float x0, float y0, float x1, float y1, int denom, float delay = 0.0f, float dur = 0.45f,
                      bool fadeOut = false, float arc = 14.0f);
    void toast(const std::string& text, Color c = pal::cream);

    // ---------- shared UI ----------
    bool uiButton(int x, int y, int w, int h, const char* label, const char* hint, int style, bool enabled = true,
                  int labelScale = 1);
    void drawPanel(int x, int y, int w, int h, Color fill, Color border, bool shadow = true);
    void drawPill(int x, int y, int w, int h, Color fill, Color border);
    void drawIcon(int iconIdx, int x, int y, Color c);
    void drawHud();
    void updateHudButtons();
    void drawFade();
    void drawHelp();
    void updateFade(float dt);

    // ---------- lobby helpers ----------
    void enterLobby();
    void cycleBack(int dir);
    void selectBack(int idx);
    void drawMiniIcon(int kind, int x, int y);

    // ---------- table helpers ----------
    void enterTable();
    void leaveTable();
    void resetTableVisuals();
    void drainGameEvents();
    void updateCardAnims(float dt);
    bool cardsIdle() const { return cardQueue.empty() && cardActive.empty() && !holeFlipping; }
    int pendingFor(int target) const;
    void handCenter(int n, int h, float& cx) const;
    float handCardY(int n) const;
    float handStep(int n, int cards) const;
    void handBetCx(int h, int n, float& cx) const;
    void cardSlot(int target, int idx, float& x, float& y) const;
    void drawCard(float x, float y, int card, bool faceUp, float widthScale = 1.0f, bool shadow = true);
    void drawChipStack(float cx, float baseBottomY, int amount, int maxShow = 5);
    void drawHandBadge(float x, float y, int total, bool active, bool bust, bool blackjack, bool hidden = false);
    void tableInput();
    void tableActionHit();
    void tableActionStand();
    void tableActionDouble();
    void tableActionSplit();
    void tableActionBet(int amount, float fx, float fy);
    void tableActionClear();
    void tableActionRebet();
    void tableActionDeal();
    void tableActionNextRound();
    void onPhaseEnter(BJPhase ph, BJPhase old);
    void onSettleFx();
    void say(const std::string& text, int newExpr, float dur = 1.8f);
    void showBanner(const std::string& text, Color c, float dur = 1.7f);
    void syncPhase();
    int curDealerExpr() const { return (expr == 0 && blinkT > 0) ? 1 : expr; }
    void drawDealerAndBubble();
    void drawBanner();
};

// Global debug helpers
std::string tableDbgPhase(BJPhase p);
