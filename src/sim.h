#pragma once
// House edge - top-down pixel art casino sim (GDD).
// Built on top of the existing OpenGL renderer / audio / input infrastructure.

#include "core.h"
#include "render.h"

#include <vector>
#include <string>
#include <array>
#include <functional>

class Audio;  // forward declared (reference member), full def in sim.cpp
struct Input; // defined in app.h

static constexpr float kTile = 32.0f;
static constexpr int kMapW = 26;   // tiles
static constexpr int kMapH = 18;   // tiles
static constexpr float kWorldW = kMapW * kTile;
static constexpr float kWorldH = kMapH * kTile;

// Full night = 20:00 -> 04:00 = 8 hours = 480 game minutes.
static constexpr float kNightStartMin = 20.f * 60.f;
static constexpr float kNightEndMin = kNightStartMin + 480.f;

// Safe player spawn: open floor in the salon, just below the card table.
static constexpr float kSpawnX = 400.f;
static constexpr float kSpawnY = 370.f;

struct Rectf {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
    bool intersects(const Rectf& o) const {
        return x < o.x + o.w && x + w > o.x && y < o.y + o.h && y + h > o.y;
    }
};

enum class GuestState { Wander, Seat, Drink, Flee };

struct Guest {
    float x = 0, y = 0;
    float vx = 0, vy = 0;
    GuestState state = GuestState::Wander;
    float stateT = 0;
    float homeX = 0, homeY = 0;   // wander anchor
    int seatX = 0, seatY = 0;     // table seat tile
    // attributes (0-100)
    int resist = 50;
    int intox = 0;
    int ego = 50;
    int trust = 60;
    int cash = 40;           // zloty w kieszeni
    int bankLimit = 140;     // limit BLIK/przelew
    Color col = pal::cream;
    float frame = 0;
    bool fleeing = false;
    float soberAcc = 0;   // fractional intoxication decay accumulator
};

class Sim {
public:
    Renderer& r;
    Audio& audio;
    Input& in;

    std::function<void(std::string, Color)> onToast;

    Rng fxRng{0x9E3779B9C0FFEEULL};

    // screens
    enum class Screen { Title, Night, DayAfter };
    Screen screen = Screen::Title;

    // --- shared textures (loaded once) ---
    Texture texPlayerIdle;
    Texture texPlayerWalk[4];
    Texture texFloor[6];
    Texture texTable;

    // --- night state ---
    float gameMin = kNightStartMin;  // game minutes past 20:00
    float realAcc = 0.f;
    float timeScale = 4.5f;          // game minutes per real second
    bool nightActive = false;
    bool escapeTriggered = false;
    bool escaped = false;
    bool nightEnded = false;
    bool nightFailed = false;

    int cash = 0;          // gotowka zebrana tej nocy
    int rep = 0;           // reputacja (szacun / fason)
    int salTrust = 60;     // zaufanie sali

    enum class Path { None, Underground, Prestige };
    Path path = Path::None;

    // player
    float px = kSpawnX, py = kSpawnY;   // world pos (top-left of 32x32 sprite)
    float pSpeed = 96.f;
    int pDir = 0;                   // 0=right,1=down,2=left,3=up (walk anim)
    bool pMoving = false;
    float pAnim = 0.f;
    float bagWeight = 0.f;          // 0..1, slows movement (gotowka + fanty)
    bool hasBackpack = false;       // upgrade: mniejszy udzial wagi
    bool rakeMagnet = false;        // upgrade: wieksza prowizja
    bool jammer = false;            // upgrade: odpornosc na alarm PSY

    // world
    std::vector<Guest> guests;
    std::vector<Rectf> walls;
    Rectf table{};
    Rectf doors{};
    Rectf bar{};

    // interaction menu
    int interactIdx = -1;
    bool interactOpen = false;
    int interactSel = 0;  // 0=napoj,1=gra,2=odejdz

    // mini-game: wyzsza karta
    bool miniActive = false;
    int miniGuest = -1;
    int miniPot = 0;
    int miniPlayerCard = 0;
    int miniGuestCard = 0;
    bool miniRevealed = false;
    int miniResult = 0;  // -1 przegrana, 0 remis, 1 wygrana
    float miniT = 0.f;

    // payment phase offer
    bool payOpen = false;
    int payPhase = 1;   // 1=rake,2=gotowka,3=BLIK,4=fanty/kreska
    int payAmount = 0;

    // incidents
    float incidentT = 0.f;
    bool policeShout = false;
    float shoutT = 0.f;

    Sim(Renderer& rr, Audio& au, Input& ii);

    void loadTextures();
    void generateMap();
    void spawnGuests();
    void startNight();

    void update(float dt);
    void updateNight(float dt);
    void updateDayAfter(float dt);

    void draw();
    void drawTitle();
    void drawNight();
    void drawWorld();
    void drawUI();
    void drawHUD();
    void drawDayAfter();
    void drawMini();

    // gameplay actions
    void interact();
    void closeInteract();
    void startMiniGame(int g);
    void updateMini(float dt);
    void finishMini();
    void collectPayment();
    void offerPayment();
    void triggerEscape();
    void endNight(bool success);

    // helpers
    std::string timeStr() const;
    std::string phaseName() const;
    bool playerCollides(float x, float y, float w, float h) const;
    bool collidesWithWalls(float x, float y, float w, float h) const;
    Color guestColor(const Guest& g) const;
    int nearestGuest(float cx, float cy, float maxDist) const;
};
