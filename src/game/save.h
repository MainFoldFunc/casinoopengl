// Persistent profile: bankroll, Club Velvet comp progress, stats, settings.
// Stored as a tiny key=value text file under $XDG_DATA_HOME (or ~/.local/share).
#pragma once

#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "../core.h"

static constexpr int kNumCardBacks = 4;
static constexpr int kBackThresholds[kNumCardBacks] = {0, 150, 500, 1200};
static constexpr const char* kBackNames[kNumCardBacks] = {"CRIMSON CLASSIC", "MIDNIGHT DECO", "JADE EMPRESS",
                                                          "OBSIDIAN GOLD"};
static constexpr uint32_t kBackColors[kNumCardBacks] = {0xff6a8e, 0x5fd8ff, 0x5fe0a4, 0xffd866};
static constexpr const char* kTierNames[kNumCardBacks] = {"SILVER", "MIDNIGHT", "JADE", "OBSIDIAN"};
static constexpr uint32_t kTierColors[kNumCardBacks] = {0xc9b8e0, 0x5fd8ff, 0x5fe0a4, 0xffd866};

struct SaveData {
    int bankroll = 500;
    long long lifetimeWager = 0;
    int cardBack = 0;
    long long bestWin = 0;
    long long hands = 0, wins = 0, losses = 0, pushes = 0, blackjacks = 0;
    bool music = true, sound = true;
    bool nosave = false;

    long long comp() const { return lifetimeWager / 10; }
    int unlockedBacks() const {
        int n = 1;
        for (int i = 1; i < kNumCardBacks; ++i)
            if (comp() >= kBackThresholds[i]) n = i + 1;
        return n;
    }
    bool backUnlocked(int idx) const { return idx >= 0 && idx < kNumCardBacks && comp() >= kBackThresholds[idx]; }
    int tier() const {
        int t = 0;
        for (int i = 1; i < kNumCardBacks; ++i)
            if (comp() >= kBackThresholds[i]) t = i;
        return t;
    }
    int nextThreshold() const {
        for (int i = 1; i < kNumCardBacks; ++i)
            if (comp() < kBackThresholds[i]) return kBackThresholds[i];
        return -1;
    }
    int nextBackIndex() const {
        for (int i = 1; i < kNumCardBacks; ++i)
            if (comp() < kBackThresholds[i]) return i;
        return -1;
    }

    static std::string savePath() {
        const char* xdg = std::getenv("XDG_DATA_HOME");
        std::string base;
        if (xdg && xdg[0]) {
            base = xdg;
        } else {
            const char* home = std::getenv("HOME");
            base = home ? std::string(home) + "/.local/share" : std::string(".");
        }
        return base + "/velvet-palms/save.txt";
    }

    bool load() {
        if (nosave) return false;
        std::ifstream f(savePath());
        if (!f) return false;
        std::string line;
        while (std::getline(f, line)) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq);
            std::string v = line.substr(eq + 1);
            long long n = std::atoll(v.c_str());
            if (k == "bankroll") bankroll = (int)n;
            else if (k == "lifetimeWager") lifetimeWager = n;
            else if (k == "cardBack") cardBack = (int)n;
            else if (k == "bestWin") bestWin = n;
            else if (k == "hands") hands = n;
            else if (k == "wins") wins = n;
            else if (k == "losses") losses = n;
            else if (k == "pushes") pushes = n;
            else if (k == "blackjacks") blackjacks = n;
            else if (k == "music") music = n != 0;
            else if (k == "sound") sound = n != 0;
        }
        if (bankroll < 0) bankroll = 0;
        if (cardBack < 0 || cardBack >= kNumCardBacks) cardBack = 0;
        if (!backUnlocked(cardBack)) cardBack = 0;
        return true;
    }

    void save() const {
        if (nosave) return;
        std::string path = savePath();
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        std::ofstream f(path, std::ios::trunc);
        if (!f) return;
        f << "version=1\n";
        f << "bankroll=" << bankroll << "\n";
        f << "lifetimeWager=" << lifetimeWager << "\n";
        f << "cardBack=" << cardBack << "\n";
        f << "bestWin=" << bestWin << "\n";
        f << "hands=" << hands << "\n";
        f << "wins=" << wins << "\n";
        f << "losses=" << losses << "\n";
        f << "pushes=" << pushes << "\n";
        f << "blackjacks=" << blackjacks << "\n";
        f << "music=" << (music ? 1 : 0) << "\n";
        f << "sound=" << (sound ? 1 : 0) << "\n";
    }
};
