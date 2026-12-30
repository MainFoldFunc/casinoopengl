// VELVET PALMS - entry point, window/input plumbing and CLI.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>

#include "app.h"
#include "flowtest.h"
#include "gl.h"
#include "render.h"
#include "selftest.h"
#include "shots.h"

namespace {

struct Options {
    bool nosave = false;
    bool fresh = false;
    bool mute = false;
    bool selftest = false;
    bool flowtest = false;
    bool showHelp = false;
    uint32_t seed = 0;
    bool seedSet = false;
    std::string shotName;
    std::string shotOut;
    bool shotsAll = false;
    std::string shotsDir = "screenshots";
    float autoQuit = 0.0f;
};

void printUsage() {
    std::printf(
        "VELVET PALMS - a neon pixel-art casino suite\n"
        "\n"
        "Usage: velvet-palms [options]\n"
        "  --nosave            Do not read or write the save file\n"
        "  --fresh             Ignore existing save data for this session\n"
        "  --mute              Start with sound muted\n"
        "  --seed N            Fixed RNG seed for the shoe\n"
        "  --selftest          Run rule tests, 20,000 hand simulation + UI flow test\n"
        "  --flowtest          Run only the headless input-driven UI flow test\n"
        "  --shot NAME [OUT]   Render a scripted screenshot (offscreen GL)\n"
        "  --shots [DIR]       Render all scripted screenshots into DIR (default: screenshots)\n"
        "  --seconds N         Quit automatically after N seconds (smoke testing)\n"
        "  --help              Show this help\n");
}

bool parseArgs(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--nosave") {
            o.nosave = true;
        } else if (a == "--fresh") {
            o.fresh = true;
        } else if (a == "--mute") {
            o.mute = true;
        } else if (a == "--selftest") {
            o.selftest = true;
        } else if (a == "--flowtest") {
            o.flowtest = true;
        } else if (a == "--help" || a == "-h") {
            o.showHelp = true;
        } else if (a == "--seed") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "--seed requires a number\n");
                return false;
            }
            o.seed = (uint32_t)std::strtoul(argv[++i], nullptr, 10);
            o.seedSet = true;
        } else if (a == "--shot") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "--shot requires a scenario name\n");
                return false;
            }
            o.shotName = argv[++i];
            if (i + 1 < argc && argv[i + 1][0] != '-') o.shotOut = argv[++i];
        } else if (a == "--shots") {
            o.shotsAll = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.shotsDir = argv[++i];
        } else if (a == "--seconds") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "--seconds requires a number\n");
                return false;
            }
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
    static FullscreenState gFs;  // single window app
    if (key == GLFW_KEY_F11 && action == GLFW_PRESS) {
        toggleFullscreen(w, gFs);
        return;
    }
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
            if (mode->width < winW || mode->height < winH) {
                winW = 960;
                winH = 540;
            }
            if (mode->width < winW || mode->height < winH) {
                winW = 480;
                winH = 270;
            }
        }
    }
    GLFWwindow* win = glfwCreateWindow(winW, winH, "VELVET PALMS", nullptr, nullptr);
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
            app.r.endFrame(fbW, fbH);
            glfwSwapBuffers(win);
        }
        app.in.clearEdges();

        if (opts.autoQuit > 0.0f && now - start >= (double)opts.autoQuit) break;
    }

    // Persist cleanly: refund any un-dealt bet, and never write a half-played hand.
    if (app.game.phase == BJPhase::Betting) {
        if (app.game.pendingBet > 0) app.game.clearBet();
        app.syncSave(true, false);
    } else {
        app.save.save();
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
    if (opts.showHelp) {
        printUsage();
        return 0;
    }
    if (!opts.seedSet) opts.seed = 0x5EED1234u;

    if (opts.selftest) {
        uint32_t s = opts.seedSet ? opts.seed : 20261229u;
        int rc = runSelfTest(s);
        int rc2 = runFlowTest(s);
        return rc ? rc : rc2;
    }
    if (opts.flowtest) {
        uint32_t s = opts.seedSet ? opts.seed : 20261229u;
        return runFlowTest(s);
    }
    if (opts.shotName.size() || opts.shotsAll) {
        std::string only = opts.shotsAll ? std::string() : opts.shotName;
        std::string dir = opts.shotsDir;
        return runShots(dir, only, opts.shotOut, opts.seed);
    }

    uint32_t seed = opts.seedSet ? opts.seed : (uint32_t)std::time(nullptr) ^ 0x9E3779B9u;
    return runGame(opts, seed);
}
