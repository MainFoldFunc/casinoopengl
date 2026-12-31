// HOUSE EDGE - top-down pixel art casino sim (GDD).
// Application shell: window/input/FX shared UI + the Sim gameplay object.

#pragma once

#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "audio.h"
#include "core.h"
#include "render.h"
#include "sim.h"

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

enum class AppScreen { Title, Story, Night, DayAfter };

// --- juice / FX ---
struct Particle {
    float x = 0, y = 0, vx = 0, vy = 0;
    float life = 0, maxLife = 1;
    float size = 2, grav = 0, drag = 0, phase = 0, sway = 0;
    Color c;
    uint8_t kind = 0;
    int icon = 0;
};

struct FloatText {
    float x = 0, y = 0, vy = -14, life = 0, maxLife = 1.2f;
    std::string s;
    Color c;
    float scale = 1;
    FontId font = FontId::Big;
};

struct Toast {
    std::string s;
    Color c;
    float life = 0, maxLife = 2.4f;
};

class App {
public:
    App() : sim(r, audio, in) {}

    Renderer r;
    Audio audio;
    Input in;
    Sim sim;

    // global state
    bool quit = false;
    AppScreen screen = AppScreen::Title;
    bool showHelp = false;
    float T = 0, dt = 0;
    Rng fxRng{0xC0FFEE1234ULL};
    float fade = 0.0f;  // 1 = fully black
    int fadeDir = -1;   // -1 fading in, +1 fading out, 0 idle
    std::function<void()> fadeAction;

    // FX containers
    std::vector<Particle> parts;
    std::vector<FloatText> floats;
    std::vector<Toast> toasts;

    // title anim
    float titleT = 0;

    // Screenshots (F12). Set shotDir from CLI (--shotdir).
    std::string shotDir = "screenshots";
    bool shotRequested = false;
    int shotCounter = 0;

    // ---------- core lifecycle ----------
    void boot(bool fresh, uint32_t seed, bool nosave, bool startMuted);
    void update(float dt);
    void draw();
    void syncScreenFromSim();

    // ---------- transitions & persistence ----------
    void transition(std::function<void()> fn);
    bool busyTransition() const { return fadeDir != 0; }
    void updateFade(float dt);
    void drawFade();

    // ---------- update / draw dispatch ----------
    void updateTitle(float dt);
    void drawTitle();
    void updateStory(float dt);
    void drawStory();
    void updateNight(float dt);
    void drawNight();
    void updateDayAfter(float dt);
    void drawDayAfter();

    // ---------- shared FX ----------
    void updateFx(float dt);
    void drawFx();
    void drawToasts();
    void spawnSparkles(float cx, float cy, int n, Color c, float speed = 40.0f);
    void spawnFloat(float x, float y, const std::string& text, Color c, float scale = 1.0f,
                    FontId font = FontId::Big, float life = 1.2f);
    void toast(const std::string& text, Color c = pal::cream);

    // ---------- fade ----------
    void drawHelp();
};
