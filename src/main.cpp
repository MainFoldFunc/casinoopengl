// HOUSE EDGE - entry point, window/input plumbing and CLI.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>

#include "app.h"
#include "selftest.h"
#include "gl.h"

namespace {

struct Options {
    bool nosave = false;
    bool fresh = false;
    bool mute = false;
    bool selftest = false;
    uint32_t seed = 0;
    bool seedSet = false;
    float autoQuit = 0.0f;
    std::string shotsDir;    // if set: render title/night/dayafter shots and exit
    std::string shotDir = "screenshots";  // F12 screenshot output directory
};

void printUsage() {
    std::printf(
        "HOUSE EDGE - a top-down pixel-art casino sim\n"
        "\n"
        "Usage: house-edge [options]\n"
        "  --nosave    Do not read or write the save file\n"
        "  --fresh     Ignore existing save data for this session\n"
        "  --mute      Start with sound muted\n"
        "  --seed N    Fixed RNG seed\n"
        "  --selftest  Run headless input / gameplay self-test\n"
        "  --shots DIR Render title/night/day-after screenshots and exit\n"
        "  --shotdir D Directory for F12 screenshots (default: screenshots)\n"
        "  --seconds N Quit automatically after N seconds (smoke testing)\n"
        "  --help      Show this help\n");
}

bool parseArgs(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--nosave") o.nosave = true;
        else if (a == "--fresh") o.fresh = true;
        else if (a == "--mute") o.mute = true;
        else if (a == "--selftest") o.selftest = true;
        else if (a == "--shots") {
            if (i + 1 >= argc) { std::fprintf(stderr, "--shots requires a directory\n"); return false; }
            o.shotsDir = argv[++i];
        } else if (a == "--shotdir") {
            if (i + 1 >= argc) { std::fprintf(stderr, "--shotdir requires a directory\n"); return false; }
            o.shotDir = argv[++i];
        } else if (a == "--help" || a == "-h") { printUsage(); std::exit(0); }
        else if (a == "--seed") {
            if (i + 1 >= argc) { std::fprintf(stderr, "--seed requires a number\n"); return false; }
            o.seed = (uint32_t)std::strtoul(argv[++i], nullptr, 10); o.seedSet = true;
        } else if (a == "--seconds") {
            if (i + 1 >= argc) { std::fprintf(stderr, "--seconds requires a number\n"); return false; }
            o.autoQuit = (float)std::atof(argv[++i]);
        } else {
            std::fprintf(stderr, "Unknown option: %s\n\n", a.c_str());
            printUsage();
            return false;
        }
    }
    return true;
}

App* appOf(GLFWwindow* w) { return (App*)glfwGetWindowUserPointer(w); }

void updateVirtualMouse(GLFWwindow* w, App& app) {
    int fbW = 0, fbH = 0, winW = 0, winH = 0;
    glfwGetFramebufferSize(w, &fbW, &fbH);
    glfwGetWindowSize(w, &winW, &winH);
    double cx = 0, cy = 0;
    glfwGetCursorPos(w, &cx, &cy);
    if (fbW <= 0 || fbH <= 0 || winW <= 0 || winH <= 0) return;
    float fx = (float)cx * ((float)fbW / (float)winW);
    float fy = (float)cy * ((float)fbH / (float)winH);
    int scale = std::max(1, std::min(fbW / VW, fbH / VH));
    float dw = (float)(VW * scale), dh = (float)(VH * scale);
    float dx = std::floor((fbW - dw) * 0.5f), dy = std::floor((fbH - dh) * 0.5f);
    app.in.mx = (fx - dx) / (float)scale;
    app.in.my = (fy - dy) / (float)scale;
    app.in.rawMx = (float)cx;
    app.in.rawMy = (float)cy;
}

struct FullscreenState {
    bool full = false;
    int x = 80, y = 60, w = 1440, h = 810;
};

void toggleFullscreen(GLFWwindow* w, FullscreenState& fs) {
    if (!fs.full) {
        glfwGetWindowPos(w, &fs.x, &fs.y);
        glfwGetWindowSize(w, &fs.w, &fs.h);
        GLFWmonitor* mon = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = mon ? glfwGetVideoMode(mon) : nullptr;
        if (!mon || !mode) return;
        glfwSetWindowMonitor(w, mon, 0, 0, mode->width, mode->height, mode->refreshRate);
        fs.full = true;
    } else {
        glfwSetWindowMonitor(w, nullptr, fs.x, fs.y, fs.w, fs.h, 0);
        fs.full = false;
    }
}

void keyCallback(GLFWwindow* w, int key, int scancode, int action, int mods) {
    (void)scancode;
    (void)mods;
    App* app = appOf(w);
    if (!app) return;
    static FullscreenState gFs;
    if (key == GLFW_KEY_F11 && action == GLFW_PRESS) { toggleFullscreen(w, gFs); return; }
    if (key < 0 || key >= 512) return;
    if (action == GLFW_PRESS) {
        app->in.down[key] = true;
        app->in.pressed[key] = true;
    } else if (action == GLFW_RELEASE) {
        app->in.down[key] = false;
        app->in.released[key] = true;
    }
}

void mouseButtonCallback(GLFWwindow* w, int button, int action, int mods) {
    (void)mods;
    if (button != GLFW_MOUSE_BUTTON_LEFT) return;
    App* app = appOf(w);
    if (!app) return;
    if (action == GLFW_PRESS) {
        app->in.mdown = true;
        app->in.mpressed = true;
    } else if (action == GLFW_RELEASE) {
        app->in.mdown = false;
        app->in.mreleased = true;
    }
}

bool ensureDir(const std::string& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return !ec;
}

int runShots(const std::string& dir, uint32_t seed) {
    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialize GLFW\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* win = glfwCreateWindow(480, 270, "house-edge-shots", nullptr, nullptr);
    if (!win) {
        std::fprintf(stderr, "Failed to create window (OpenGL 3.3 core required)\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(win);

    App app;
    glfwSetWindowUserPointer(win, &app);
    if (!app.r.init()) {
        std::fprintf(stderr, "Renderer initialization failed\n");
        glfwDestroyWindow(win);
        glfwTerminate();
        return 1;
    }
    app.audio.init(true);
    app.boot(true, seed, true, true);
    ensureDir(dir);

    bool ok = true;
    auto capture = [&](const char* name) {
        app.r.beginFrame();
        app.draw();
        ok = app.r.saveFbo(dir + "/" + name, 3) && ok;
        app.r.endFrame(480, 270);
        glfwSwapBuffers(win);
    };
    auto step = [&](float dt = 1.0f / 60.0f) {
        app.update(dt);
        app.in.clearEdges();
    };
    auto tap = [&](int key) {
        app.in.pressed[key] = true;
        app.in.down[key] = true;
        step();
        app.in.down[key] = false;
    };
    auto advance = [&](int frames, float dt = 1.0f / 60.0f) {
        for (int i = 0; i < frames; ++i) step(dt);
    };

    // Title (finish the boot fade first).
    app.update(0.4f);
    app.fade = 0.0f;
    app.fadeDir = 0;
    capture("title.png");

    // Help overlay.
    tap(GLFW_KEY_F1);
    app.in.clearEdges();
    capture("help.png");
    tap(GLFW_KEY_ESCAPE);

    // Opening story: Karta 2 prologue, then Karta 1 house-party intro.
    tap(GLFW_KEY_ENTER);
    app.fade = 0.0f;
    app.fadeDir = 0;
    step();
    capture("story_prologue.png");
    for (int i = 0; i < 64 && app.screen == AppScreen::Story; ++i) {
        if (!app.sim.storyPages.empty() && app.sim.storyPage >= 0 &&
            app.sim.storyPage < (int)app.sim.storyPages.size() &&
            app.sim.storyPages[app.sim.storyPage].chapter.find("DOMÓWKA") != std::string::npos)
            break;
        tap(GLFW_KEY_ENTER);
    }
    capture("story_house.png");

    // Finish the opening story -> night.
    for (int i = 0; i < 64 && app.screen == AppScreen::Story; ++i) tap(GLFW_KEY_ENTER);
    app.fade = 0.0f;
    app.fadeDir = 0;
    step();
    capture("night.png");

    // Interaction menu at the default spawn.
    tap(GLFW_KEY_E);
    capture("interact.png");

    // Poker (house-dealer): start with key 2, deal hole cards and the flop,
    // then capture the mid-hand dealing prompt.
    tap(GLFW_KEY_2);
    tap(GLFW_KEY_1);  // guest
    tap(GLFW_KEY_2);  // house
    tap(GLFW_KEY_1);  // guest
    tap(GLFW_KEY_2);  // house
    tap(GLFW_KEY_B);  // burn
    tap(GLFW_KEY_3);  // flop (3 cards)
    advance(2);
    capture("mini.png");

    // Burn/turn, burn/river, then capture the settled result.
    tap(GLFW_KEY_B);
    tap(GLFW_KEY_3);
    tap(GLFW_KEY_B);
    tap(GLFW_KEY_3);
    advance(2);
    capture("poker_result.png");

    // Close the result and trigger the escape.
    tap(GLFW_KEY_ENTER);
    tap(GLFW_KEY_X);
    capture("escape.png");

    // Walk right then down through the real doors to reach the day-after
    // screen (no teleporting).
    app.in.down[GLFW_KEY_D] = true;
    for (int i = 0; i < 400 && app.screen == AppScreen::Night; ++i) step();
    app.in.down[GLFW_KEY_D] = false;
    app.in.down[GLFW_KEY_S] = true;
    for (int i = 0; i < 140 && app.screen == AppScreen::Night; ++i) step();
    app.in.down[GLFW_KEY_S] = false;
    advance(2);
    capture("dayafter_call.png");

    // Advance the invitation phone-call pages, then show the path choice.
    for (int i = 0; i < 64 && app.sim.dayStoryActive; ++i) tap(GLFW_KEY_ENTER);
    capture("dayafter.png");

    // Path chosen + upgrades visible with some cash to buy.
    tap(GLFW_KEY_1);
    app.sim.cash = 900;
    advance(2);
    capture("dayafter_path.png");

    // Underground path intro story and venue night.
    tap(GLFW_KEY_ENTER);
    app.fade = 0.0f;
    app.fadeDir = 0;
    capture("story_underground.png");
    for (int i = 0; i < 64 && app.screen == AppScreen::Story; ++i) tap(GLFW_KEY_ENTER);
    step();
    capture("night_underground.png");
    tap(GLFW_KEY_E);
    capture("interact_underground.png");

    app.audio.shutdown();
    app.r.shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();
    return ok ? 0 : 1;
}

int runGame(const Options& opts, uint32_t seed) {
    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialize GLFW\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 0);

    int winW = 1440, winH = 810;
    if (GLFWmonitor* mon = glfwGetPrimaryMonitor()) {
        if (const GLFWvidmode* mode = glfwGetVideoMode(mon)) {
            if (mode->width < winW || mode->height < winH) { winW = 960; winH = 540; }
            if (mode->width < winW || mode->height < winH) { winW = 480; winH = 270; }
        }
    }
    GLFWwindow* win = glfwCreateWindow(winW, winH, "HOUSE EDGE", nullptr, nullptr);
    if (!win) {
        std::fprintf(stderr, "Failed to create window (OpenGL 3.3 core required)\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);

    App app;
    glfwSetWindowUserPointer(win, &app);
    glfwSetKeyCallback(win, keyCallback);
    glfwSetMouseButtonCallback(win, mouseButtonCallback);

    if (!app.r.init()) {
        std::fprintf(stderr, "Renderer initialization failed\n");
        glfwDestroyWindow(win);
        glfwTerminate();
        return 1;
    }
    app.audio.init(true);
    app.shotDir = opts.shotDir;
    app.boot(opts.fresh, seed, opts.nosave, opts.mute);

    double last = glfwGetTime();
    double start = last;
    while (!glfwWindowShouldClose(win) && !app.quit) {
        glfwPollEvents();
        updateVirtualMouse(win, app);
        double now = glfwGetTime();
        float dt = (float)(now - last);
        last = now;
        if (dt < 0.0f) dt = 0.0f;
        if (dt > 0.05f) dt = 0.05f;

        app.update(dt);
        if (app.quit) break;

        int fbW = 0, fbH = 0;
        glfwGetFramebufferSize(win, &fbW, &fbH);
        if (fbW > 0 && fbH > 0) {
            app.r.beginFrame();
            app.draw();
            if (app.shotRequested) {
                app.shotRequested = false;
                ensureDir(app.shotDir);
                char name[64];
                std::snprintf(name, sizeof(name), "shot_%04d.png", app.shotCounter++);
                app.r.saveFbo(app.shotDir + "/" + name, 3);
            }
            app.r.endFrame(fbW, fbH);
            glfwSwapBuffers(win);
        }
        app.in.clearEdges();

        if (opts.autoQuit > 0.0f && now - start >= (double)opts.autoQuit) break;
    }

    app.audio.shutdown();
    app.r.shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    Options opts;
    if (!parseArgs(argc, argv, opts)) return 2;
    if (!opts.seedSet) opts.seed = 0x5EED1234u;
    uint32_t seed = opts.seedSet ? opts.seed : (uint32_t)std::time(nullptr) ^ 0x9E3779B9u;

    if (opts.selftest) {
        return runSelfTest(seed);
    }
    if (!opts.shotsDir.empty()) {
        return runShots(opts.shotsDir, seed);
    }
    return runGame(opts, seed);
}
