// Procedural audio: all sound effects and the lounge music loop are synthesized
// at startup (no audio files), mixed and streamed to ALSA from a worker thread.
// Degrades gracefully to silence when no audio device is available.
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

#include "core.h"

enum class Sfx : int {
    Click,
    Chip,
    CardDeal,
    CardFlip,
    Shuffle,
    Win,
    BigWin,
    Lose,
    Push,
    Bust,
    Comp,
    Bailout,
    Deny,
    Tick,
    Whoosh,
    Count
};

class Audio {
public:
    ~Audio() { shutdown(); }

    // Opens the ALSA device and (optionally) starts the mixing thread.
    // Returns false (and becomes a silent no-op) if audio is unavailable.
    bool init(bool startThread = true);
    void shutdown();

    void play(Sfx s, float gain = 1.0f);

    // Thread-safe control flags (applied smoothly in the mixer).
    void setMusicWanted(bool on);
    bool musicWanted() const { return musicWanted_.load(); }
    void setMuted(bool m);
    bool muted() const { return muted_.load(); }
    bool available() const { return !sfx_.empty(); }

private:
    struct Voice {
        const std::vector<float>* buf = nullptr;
        double pos = 0.0;
        float gain = 1.0f;
    };

    void buildSfx();
    void buildMusic();
    void threadMain();
    void renderBlock(int16_t* out, int frames);

    // shared control
    std::atomic<bool> musicWanted_{true};
    std::atomic<bool> muted_{false};
    std::atomic<bool> running_{false};
    std::mutex mu_;
    std::vector<int> pending_;
    std::vector<float> pendingGains_;

    // audio-thread-only
    std::vector<Voice> voices_;
    std::vector<std::vector<float>> sfx_;
    std::vector<int16_t> music_;  // stereo interleaved
    size_t musicPos_ = 0;
    float musicGain_ = 0.0f;

    // ALSA
    void* pcm_ = nullptr;
    std::thread thread_;
};
