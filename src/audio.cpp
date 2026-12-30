#include "audio.h"

#include <alsa/asoundlib.h>

#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

constexpr int SR = 44100;
constexpr float PI_F = 3.14159265358979f;
constexpr float TAU = 6.28318530718f;

inline float midiHz(float m) { return 440.0f * std::pow(2.0f, (m - 69.0f) / 12.0f); }

inline float waveSample(int wave, float ph, float t) {
    switch (wave) {
        case 0: return std::sin(ph);
        case 1: return (2.0f / PI_F) * std::asin(std::sin(ph));
        case 2: return std::sin(ph) + 0.35f * std::sin(3 * ph) + 0.18f * std::sin(5 * ph);
        case 3: return std::sin(ph) + 0.32f * std::sin(2.01f * ph) + 0.10f * std::sin(3.02f * ph);
        case 4:
            return std::sin(ph) + 0.26f * std::exp(-t * 7.0f) * std::sin(4.0f * ph) +
                   0.07f * std::exp(-t * 14.0f) * std::sin(10.0f * ph);
        case 5: return std::sin(ph) + 0.35f * std::exp(-t * 9.0f) * std::sin(2.0f * ph);
        default: return std::sin(ph);
    }
}

// Adds a synthesized tone. If outR != nullptr the destination is a looped stereo
// buffer (events wrapping past the end wrap around for a seamless music loop).
void addTone(std::vector<float>& outL, float t0, float dur, float f0, float f1, float amp, float attack, float decay,
             int wave, std::vector<float>* outR = nullptr, float pan = 0.0f, bool wrap = false, float vib = 0.0f,
             float vibHz = 5.5f) {
    long long n = (long long)(dur * SR);
    long long s0 = (long long)std::llround(t0 * SR);
    long long len = (long long)outL.size();
    if (n <= 0 || len <= 0) return;
    if (!wrap && s0 >= len) return;
    float gl = 1.0f, gr = 1.0f;
    if (outR) {
        gl = std::sqrt(0.5f * (1.0f - pan));
        gr = std::sqrt(0.5f * (1.0f + pan));
    }
    float ph = 0.0f;
    float rel = std::min(0.04f, dur * 0.35f);
    if (attack < 0.0005f) attack = 0.0005f;
    if (rel < 0.001f) rel = 0.001f;
    for (long long i = 0; i < n; ++i) {
        long long idx = s0 + i;
        if (wrap) {
            idx %= len;
            if (idx < 0) idx += len;
        } else if (idx >= len) {
            break;
        }
        float t = (float)i / (float)SR;
        float u = (float)i / (float)n;
        float f = f0 + (f1 - f0) * u;
        if (vib != 0.0f) f *= 1.0f + vib * std::sin(TAU * vibHz * t);
        ph += TAU * f / (float)SR;
        if (ph > TAU * 1024.0f) ph -= TAU * 1024.0f;
        float env = std::min(1.0f, t / attack) * std::min(1.0f, (dur - t) / rel);
        if (decay > 0.0f) env *= std::exp(-decay * t);
        float s = waveSample(wave, ph, t) * amp * env;
        outL[(size_t)idx] += s * gl;
        if (outR) (*outR)[(size_t)idx] += s * gr;
    }
}

void addNoise(std::vector<float>& outL, float t0, float dur, float amp, float attack, float decay, float lpCoef,
              Rng& rng, std::vector<float>* outR = nullptr, float pan = 0.0f, bool wrap = false) {
    long long n = (long long)(dur * SR);
    long long s0 = (long long)std::llround(t0 * SR);
    long long len = (long long)outL.size();
    if (n <= 0 || len <= 0) return;
    if (!wrap && s0 >= len) return;
    float gl = 1.0f, gr = 1.0f;
    if (outR) {
        gl = std::sqrt(0.5f * (1.0f - pan));
        gr = std::sqrt(0.5f * (1.0f + pan));
    }
    float rel = std::min(0.02f, dur * 0.35f);
    if (attack < 0.0003f) attack = 0.0003f;
    if (rel < 0.0008f) rel = 0.0008f;
    float lp = 0.0f;
    for (long long i = 0; i < n; ++i) {
        long long idx = s0 + i;
        if (wrap) {
            idx %= len;
            if (idx < 0) idx += len;
        } else if (idx >= len) {
            break;
        }
        float t = (float)i / (float)SR;
        float w = rng.unit() * 2.0f - 1.0f;
        lp += lpCoef * (w - lp);
        float env = std::min(1.0f, t / attack) * std::min(1.0f, (dur - t) / rel) * std::exp(-decay * t);
        float s = lp * amp * env;
        outL[(size_t)idx] += s * gl;
        if (outR) (*outR)[(size_t)idx] += s * gr;
    }
}

std::vector<float> makeBuf(float seconds) { return std::vector<float>((size_t)(seconds * SR), 0.0f); }

void clampBuf(std::vector<float>& b) {
    for (float& v : b) v = clampf(v, -1.0f, 1.0f);
}

}  // namespace

void Audio::buildSfx() {
    sfx_.clear();
    // Sfx::Count doubles as the final "count" tick sound, so the table needs Count + 1 slots.
    sfx_.resize((size_t)Sfx::Count + 1);
    Rng rng(4242);

    // Click
    {
        auto b = makeBuf(0.06f);
        addTone(b, 0.0f, 0.04f, 1250, 880, 0.42f, 0.001f, 40.0f, 0);
        addNoise(b, 0.0f, 0.018f, 0.25f, 0.0005f, 90.0f, 0.8f, rng);
        clampBuf(b);
        sfx_[(int)Sfx::Click] = std::move(b);
    }
    // Chip (clack + ring)
    {
        auto b = makeBuf(0.16f);
        addNoise(b, 0.0f, 0.022f, 0.55f, 0.0005f, 110.0f, 0.75f, rng);
        addTone(b, 0.0f, 0.06f, 2500, 1950, 0.22f, 0.001f, 38.0f, 0);
        addTone(b, 0.006f, 0.07f, 640, 430, 0.34f, 0.001f, 30.0f, 1);
        addTone(b, 0.012f, 0.08f, 1300, 1200, 0.10f, 0.002f, 30.0f, 0);
        clampBuf(b);
        sfx_[(int)Sfx::Chip] = std::move(b);
    }
    // CardDeal (swish)
    {
        auto b = makeBuf(0.22f);
        addNoise(b, 0.0f, 0.16f, 0.42f, 0.035f, 16.0f, 0.55f, rng);
        addTone(b, 0.0f, 0.12f, 1050, 480, 0.07f, 0.02f, 12.0f, 0);
        clampBuf(b);
        sfx_[(int)Sfx::CardDeal] = std::move(b);
    }
    // CardFlip (snap)
    {
        auto b = makeBuf(0.12f);
        addNoise(b, 0.0f, 0.05f, 0.45f, 0.001f, 55.0f, 0.8f, rng);
        addTone(b, 0.0f, 0.06f, 340, 190, 0.30f, 0.001f, 36.0f, 0);
        clampBuf(b);
        sfx_[(int)Sfx::CardFlip] = std::move(b);
    }
    // Shuffle (riffled ripples)
    {
        auto b = makeBuf(0.62f);
        for (int i = 0; i < 5; ++i) {
            float t0 = 0.02f + i * 0.105f;
            addNoise(b, t0, 0.085f, 0.30f, 0.025f, 26.0f, 0.62f, rng);
            addNoise(b, t0 + 0.02f, 0.03f, 0.16f, 0.002f, 70.0f, 0.85f, rng);
        }
        addTone(b, 0.02f, 0.5f, 140, 110, 0.05f, 0.05f, 4.0f, 0);
        clampBuf(b);
        sfx_[(int)Sfx::Shuffle] = std::move(b);
    }
    // Win (ascending chime arpeggio)
    {
        auto b = makeBuf(1.0f);
        const float notes[5] = {523.25f, 659.25f, 783.99f, 1046.5f, 1318.5f};
        for (int i = 0; i < 5; ++i)
            addTone(b, i * 0.068f, 0.55f, notes[i], notes[i], 0.27f, 0.004f, 6.5f, 3);
        addTone(b, 0.30f, 0.5f, 523.25f, 523.25f, 0.10f, 0.01f, 4.0f, 4);
        addNoise(b, 0.28f, 0.35f, 0.05f, 0.05f, 8.0f, 0.9f, rng);
        clampBuf(b);
        sfx_[(int)Sfx::Win] = std::move(b);
    }
    // BigWin (fanfare + sparkle)
    {
        auto b = makeBuf(1.7f);
        const float notes[8] = {523.25f, 659.25f, 783.99f, 1046.5f, 1318.5f, 1568.0f, 2093.0f, 2637.0f};
        for (int i = 0; i < 8; ++i) addTone(b, i * 0.058f, 0.75f, notes[i], notes[i], 0.26f, 0.003f, 4.2f, 3);
        // warm chord swell underneath
        const float chord[4] = {261.63f, 392.0f, 523.25f, 659.25f};
        for (int i = 0; i < 4; ++i) addTone(b, 0.05f, 1.2f, chord[i], chord[i], 0.10f, 0.06f, 1.8f, 4);
        // shimmering bells
        for (int i = 0; i < 6; ++i)
            addTone(b, 0.42f + i * 0.09f, 0.35f, 1568.0f + (i % 3) * 220.0f, 2093.0f, 0.07f, 0.004f, 9.0f, 3);
        addNoise(b, 0.35f, 0.9f, 0.06f, 0.1f, 4.0f, 0.92f, rng);
        clampBuf(b);
        sfx_[(int)Sfx::BigWin] = std::move(b);
    }
    // Lose (soft descending two notes)
    {
        auto b = makeBuf(0.75f);
        addTone(b, 0.0f, 0.28f, 329.6f, 320.0f, 0.26f, 0.012f, 3.0f, 1, nullptr, 0.0f, false, 0.004f, 5.0f);
        addTone(b, 0.16f, 0.45f, 246.9f, 233.0f, 0.28f, 0.012f, 2.6f, 1, nullptr, 0.0f, false, 0.005f, 5.0f);
        addTone(b, 0.16f, 0.45f, 123.5f, 116.5f, 0.12f, 0.02f, 3.0f, 0);
        clampBuf(b);
        sfx_[(int)Sfx::Lose] = std::move(b);
    }
    // Push (neutral double tap)
    {
        auto b = makeBuf(0.4f);
        addTone(b, 0.0f, 0.14f, 440.0f, 440.0f, 0.26f, 0.006f, 8.0f, 1);
        addTone(b, 0.10f, 0.2f, 440.0f, 440.0f, 0.24f, 0.006f, 6.0f, 1);
        clampBuf(b);
        sfx_[(int)Sfx::Push] = std::move(b);
    }
    // Bust (descending bwoomp)
    {
        auto b = makeBuf(0.65f);
        addTone(b, 0.0f, 0.5f, 250, 62, 0.34f, 0.008f, 3.0f, 2);
        addTone(b, 0.0f, 0.45f, 125, 40, 0.26f, 0.01f, 3.5f, 0);
        addNoise(b, 0.0f, 0.12f, 0.25f, 0.002f, 28.0f, 0.4f, rng);
        clampBuf(b);
        sfx_[(int)Sfx::Bust] = std::move(b);
    }
    // Comp (bright unlock ping)
    {
        auto b = makeBuf(0.7f);
        addTone(b, 0.0f, 0.5f, 1318.5f, 1318.5f, 0.24f, 0.004f, 6.0f, 3);
        addTone(b, 0.09f, 0.5f, 1975.5f, 1975.5f, 0.20f, 0.004f, 6.0f, 3);
        addTone(b, 0.18f, 0.4f, 2637.0f, 2637.0f, 0.10f, 0.004f, 8.0f, 3);
        clampBuf(b);
        sfx_[(int)Sfx::Comp] = std::move(b);
    }
    // Bailout (coin cascade)
    {
        auto b = makeBuf(0.7f);
        const float notes[4] = {1046.5f, 1318.5f, 1568.0f, 2093.0f};
        for (int i = 0; i < 4; ++i) {
            addTone(b, i * 0.06f, 0.35f, notes[i], notes[i], 0.22f, 0.003f, 9.0f, 3);
            addNoise(b, i * 0.06f, 0.02f, 0.2f, 0.0005f, 100.0f, 0.8f, rng);
        }
        clampBuf(b);
        sfx_[(int)Sfx::Bailout] = std::move(b);
    }
    // Deny (low double buzz)
    {
        auto b = makeBuf(0.24f);
        addTone(b, 0.0f, 0.08f, 138, 132, 0.26f, 0.003f, 6.0f, 2);
        addTone(b, 0.105f, 0.1f, 116, 110, 0.24f, 0.003f, 6.0f, 2);
        clampBuf(b);
        sfx_[(int)Sfx::Deny] = std::move(b);
    }
    // Tick
    {
        auto b = makeBuf(0.04f);
        addTone(b, 0.0f, 0.028f, 1750, 1700, 0.22f, 0.001f, 70.0f, 0);
        clampBuf(b);
        sfx_[(int)Sfx::Tick] = std::move(b);
    }
    // Whoosh (fade / transition)
    {
        auto b = makeBuf(0.4f);
        addNoise(b, 0.0f, 0.32f, 0.30f, 0.13f, 11.0f, 0.35f, rng);
        addTone(b, 0.0f, 0.3f, 220, 440, 0.06f, 0.1f, 9.0f, 0);
        clampBuf(b);
        sfx_[(int)Sfx::Whoosh] = std::move(b);
    }
    // Count (soft tick for rolling numbers)
    {
        auto b = makeBuf(0.04f);
        addTone(b, 0.0f, 0.026f, 1320, 1320, 0.16f, 0.001f, 80.0f, 0);
        clampBuf(b);
        sfx_[(int)Sfx::Count] = std::move(b);
    }
}

void Audio::buildMusic() {
    // A warm 16-bar lounge/swing loop at 92 BPM (Am7 | Dm7 | G7 | Cmaj7 ...).
    const float bpm = 92.0f;
    const float beat = 60.0f / bpm;
    const float bar = beat * 4.0f;
    const int bars = 16;
    const size_t frames = (size_t)std::llround((double)(bars * bar) * SR);
    std::vector<float> L(frames, 0.0f), R(frames, 0.0f);
    Rng rng(20260704);

    enum { Am7 = 0, Dm7, G7, Cmaj7, Fmaj7, Bm7b5, E7 };
    static const int kProg[16] = {Am7, Dm7,  G7, Cmaj7, Fmaj7, Bm7b5, E7, Am7,
                                  Dm7, G7,   Cmaj7, Fmaj7, Bm7b5, E7, Am7, E7};
    static const int kRoot[7] = {45, 38, 43, 36, 41, 35, 40};
    static const int kThird[7] = {48, 41, 47, 40, 45, 38, 44};
    static const int kFifth[7] = {52, 45, 50, 43, 48, 41, 47};
    static const int kChord[7][4] = {{57, 60, 64, 67},
                                     {50, 53, 57, 60},
                                     {55, 59, 62, 65},
                                     {52, 55, 59, 64},
                                     {53, 57, 60, 64},
                                     {50, 53, 57, 60},
                                     {52, 56, 59, 62}};

    auto stepTime = [&](int step) {
        // Swing eighths: off-beat lands at 0.64 of the beat.
        return (float)(step >> 1) * beat + ((step & 1) ? 0.64f * beat : 0.0f);
    };

    for (int b = 0; b < bars; ++b) {
        const float t0 = b * bar;
        const int ch = kProg[b];
        const int nextCh = kProg[(b + 1) % bars];

        // --- upright bass: walking quarter notes ---
        int root = kRoot[ch];
        int nextRoot = kRoot[nextCh];
        int walk[4];
        walk[0] = root;
        walk[1] = kThird[ch];
        walk[2] = kFifth[ch];
        // chromatic / scale approach into the next root
        if (nextRoot > root) walk[3] = nextRoot - 1;
        else if (nextRoot < root) walk[3] = nextRoot + 1;
        else walk[3] = root + 2;
        for (int q = 0; q < 4; ++q) {
            float t = t0 + q * beat;
            float f = midiHz((float)walk[q]);
            addTone(L, t, beat * 0.95f, f, f, 0.30f, 0.008f, 2.6f, 5, &R, 0.0f, true);
            addTone(L, t, 0.05f, f * 2, f * 2, 0.03f, 0.002f, 30.0f, 0, &R, 0.0f, true);
        }

        // --- electric piano comping (swung hits) ---
        struct Hit {
            int step;
            float durBeats;
            float amp;
        };
        static const Hit patA[2] = {{0, 1.25f, 1.0f}, {3, 0.42f, 0.72f}};
        static const Hit patB[3] = {{0, 0.95f, 0.92f}, {3, 0.42f, 0.72f}, {6, 0.55f, 0.78f}};
        static const Hit patC[4] = {{0, 0.55f, 0.86f}, {2, 0.45f, 0.66f}, {4, 0.6f, 0.80f}, {7, 0.38f, 0.62f}};
        const Hit* hits = patA;
        int nHits = 2;
        if (b % 4 == 1) {
            hits = patB;
            nHits = 3;
        } else if (b % 4 == 3) {
            hits = patC;
            nHits = 4;
        }
        for (int h = 0; h < nHits; ++h) {
            float ts = t0 + stepTime(hits[h].step);
            for (int n = 0; n < 4; ++n) {
                float f = midiHz((float)kChord[ch][n]);
                float pan = -0.35f + n * 0.23f;
                addTone(L, ts + n * 0.006f, hits[h].durBeats * beat, f, f, 0.052f * hits[h].amp, 0.012f, 3.6f, 4,
                        &R, pan, true);
            }
        }

        // --- drums: kick, brush snare, swung ride/hat ---
        for (int q = 0; q < 4; ++q) {
            float t = t0 + q * beat;
            if (q == 0 || q == 2) {
                addTone(L, t, 0.17f, 112, 44, 0.30f, 0.002f, 15.0f, 0, &R, 0.0f, true);
                addNoise(L, t, 0.012f, 0.07f, 0.0005f, 120.0f, 0.5f, rng, &R, 0.0f, true);
            }
            if (q == 1 || q == 3) {
                addNoise(L, t, 0.13f, 0.115f, 0.006f, 22.0f, 0.55f, rng, &R, 0.12f, true);
                addTone(L, t, 0.07f, 195, 150, 0.07f, 0.002f, 32.0f, 0, &R, 0.05f, true);
            }
        }
        for (int s = 0; s < 8; ++s) {
            float t = t0 + stepTime(s);
            float amp = (s % 2 == 0) ? 0.052f : 0.036f;
            addNoise(L, t, 0.035f, amp, 0.001f, 72.0f, 0.95f, rng, &R, -0.18f, true);
            if (s % 2 == 1) addTone(L, t, 0.07f, 4700.0f, 4700.0f, 0.013f, 0.002f, 55.0f, 0, &R, 0.22f, true);
        }
    }

    // --- vibraphone melody (enters from bar 0, sparse and airy) ---
    struct MNote {
        uint8_t bar, step, midi;
    };
    static const MNote kMel[] = {
        {0, 0, 76},  {0, 3, 74},  {0, 4, 72},  {0, 6, 69},
        {1, 0, 72},  {1, 1, 74},  {1, 2, 76},  {1, 5, 72},  {1, 6, 74},
        {2, 0, 71},  {2, 2, 74},  {2, 3, 71},  {2, 4, 69},  {2, 6, 67},
        {3, 0, 72},  {3, 4, 76},  {3, 5, 74},  {3, 6, 72},
        {4, 0, 69},  {4, 1, 72},  {4, 2, 76},  {4, 4, 77},  {4, 6, 76},
        {5, 0, 74},  {5, 2, 71},  {5, 3, 74},  {5, 4, 77},  {5, 6, 74},
        {6, 0, 71},  {6, 1, 68},  {6, 2, 71},  {6, 3, 74},  {6, 4, 76},
        {7, 0, 72},  {7, 2, 69},  {7, 3, 67},  {7, 4, 69},
        {8, 0, 74},  {8, 2, 72},  {8, 3, 69},  {8, 4, 72},  {8, 6, 74},
        {9, 0, 71},  {9, 2, 74},  {9, 3, 76},  {9, 4, 74},  {9, 6, 71},
        {10, 0, 67}, {10, 1, 71}, {10, 2, 72}, {10, 3, 74}, {10, 4, 76},
        {11, 0, 77}, {11, 2, 76}, {11, 3, 72}, {11, 4, 69},
        {12, 0, 71}, {12, 2, 74}, {12, 3, 71}, {12, 4, 68}, {12, 6, 71},
        {13, 0, 74}, {13, 1, 71}, {13, 2, 68}, {13, 3, 71}, {13, 4, 74}, {13, 6, 76},
        {14, 0, 72}, {14, 2, 76}, {14, 4, 74}, {14, 5, 72}, {14, 6, 69},
        {15, 0, 68}, {15, 2, 71}, {15, 4, 74}, {15, 6, 71},
    };
    for (const MNote& mn : kMel) {
        float t = mn.bar * bar + stepTime(mn.step);
        float f = midiHz((float)mn.midi);
        float pan = ((mn.bar + mn.step) & 1) ? 0.16f : -0.14f;
        addTone(L, t, 0.95f, f, f, 0.105f, 0.012f, 2.4f, 4, &R, pan, true);
        addTone(L, t, 0.5f, f * 2.0f, f * 2.0f, 0.018f, 0.008f, 5.0f, 3, &R, pan, true);
    }

    // master: normalize, convert to interleaved stereo S16
    float peak = 0.0f;
    for (size_t i = 0; i < frames; ++i) {
        peak = std::max(peak, std::fabs(L[i]));
        peak = std::max(peak, std::fabs(R[i]));
    }
    float scale = (peak > 0.001f) ? (0.82f / peak) : 1.0f;
    music_.resize(frames * 2);
    for (size_t i = 0; i < frames; ++i) {
        float l = std::tanh(L[i] * scale * 1.1f) * 0.9f;
        float r = std::tanh(R[i] * scale * 1.1f) * 0.9f;
        music_[i * 2 + 0] = (int16_t)(clampf(l, -1.0f, 1.0f) * 32767.0f);
        music_[i * 2 + 1] = (int16_t)(clampf(r, -1.0f, 1.0f) * 32767.0f);
    }
    musicPos_ = 0;
}

bool Audio::init(bool startThread) {
    buildSfx();
    buildMusic();
    if (!startThread) return true;

    snd_pcm_t* pcm = nullptr;
    int err = snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, 0);
    if (err < 0) {
        std::fprintf(stderr, "[audio] ALSA open failed (%s) - running silent\n", snd_strerror(err));
        return false;
    }
    snd_pcm_hw_params_t* hw = nullptr;
    snd_pcm_hw_params_alloca(&hw);
    snd_pcm_hw_params_any(pcm, hw);
    snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED);
    snd_pcm_hw_params_set_format(pcm, hw, SND_PCM_FORMAT_S16_LE);
    snd_pcm_hw_params_set_channels(pcm, hw, 2);
    unsigned int rate = SR;
    snd_pcm_hw_params_set_rate_near(pcm, hw, &rate, nullptr);
    snd_pcm_uframes_t period = 512;
    snd_pcm_uframes_t buffer = 2048;
    snd_pcm_hw_params_set_period_size_near(pcm, hw, &period, nullptr);
    snd_pcm_hw_params_set_buffer_size_near(pcm, hw, &buffer);
    err = snd_pcm_hw_params(pcm, hw);
    if (err < 0) {
        std::fprintf(stderr, "[audio] ALSA hw_params failed (%s) - running silent\n", snd_strerror(err));
        snd_pcm_close(pcm);
        return false;
    }
    snd_pcm_prepare(pcm);
    pcm_ = (void*)pcm;
    running_.store(true);
    thread_ = std::thread(&Audio::threadMain, this);
    return true;
}

void Audio::shutdown() {
    running_.store(false);
    if (thread_.joinable()) thread_.join();
    if (pcm_) {
        snd_pcm_t* pcm = (snd_pcm_t*)pcm_;
        snd_pcm_drop(pcm);
        snd_pcm_close(pcm);
        pcm_ = nullptr;
    }
}

void Audio::play(Sfx s, float gain) {
    if (sfx_.empty()) return;
    std::lock_guard<std::mutex> lk(mu_);
    if (pending_.size() >= 48) return;
    pending_.push_back((int)s);
    pendingGains_.push_back(clampf(gain, 0.0f, 2.0f));
}

void Audio::threadMain() {
    const int frames = 512;
    std::vector<int16_t> out((size_t)frames * 2);
    snd_pcm_t* pcm = (snd_pcm_t*)pcm_;
    while (running_.load()) {
        renderBlock(out.data(), frames);
        snd_pcm_sframes_t w = snd_pcm_writei(pcm, out.data(), (snd_pcm_uframes_t)frames);
        if (w < 0) {
            if (w == -EPIPE) {
                snd_pcm_prepare(pcm);
            } else if (w == -ESTRPIPE) {
                int r;
                while ((r = snd_pcm_resume(pcm)) == -EAGAIN) usleep(5000);
                if (r < 0) snd_pcm_prepare(pcm);
            } else if (w == -EAGAIN) {
                snd_pcm_wait(pcm, 50);
            } else {
                usleep(4000);
            }
        }
    }
}

void Audio::renderBlock(int16_t* out, int frames) {
    const bool muted = muted_.load();
    // pull newly triggered sfx (discard while muted so nothing stale plays on unmute)
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!muted) {
            for (size_t i = 0; i < pending_.size(); ++i) {
                int id = pending_[i];
                float gain = (i < pendingGains_.size()) ? pendingGains_[i] : 1.0f;
                if (id >= 0 && id < (int)sfx_.size() && voices_.size() < 28) {
                    voices_.push_back(Voice{&sfx_[id], 0.0, gain});
                }
            }
        }
        pending_.clear();
        pendingGains_.clear();
    }
    if (muted) voices_.clear();
    const bool musicOn = musicWanted_.load();
    const float targetGain = musicOn ? 0.80f : 0.0f;
    musicGain_ += (targetGain - musicGain_) * 0.06f;
    if (std::fabs(targetGain - musicGain_) < 0.002f) musicGain_ = targetGain;

    const size_t mFrames = music_.size() / 2;
    for (int i = 0; i < frames; ++i) {
        float l = 0.0f, r = 0.0f;
        if (!muted) {
            if (mFrames > 0 && musicGain_ > 0.001f) {
                const int16_t* mp = &music_[musicPos_ * 2];
                l += (mp[0] / 32768.0f) * musicGain_;
                r += (mp[1] / 32768.0f) * musicGain_;
                if (++musicPos_ >= mFrames) musicPos_ = 0;
            }
            for (Voice& v : voices_) {
                size_t p = (size_t)v.pos;
                if (p >= v.buf->size()) continue;
                float s = (*v.buf)[p] * v.gain * 0.85f;
                l += s * 0.707f;
                r += s * 0.707f;
                v.pos += 1.0;
            }
        } else if (mFrames > 0) {
            // keep music position aligned during mute so unmuting resumes smoothly
        }
        if (!muted) {
            out[i * 2 + 0] = (int16_t)(clampf(l, -1.0f, 1.0f) * 32767.0f);
            out[i * 2 + 1] = (int16_t)(clampf(r, -1.0f, 1.0f) * 32767.0f);
        } else {
            out[i * 2 + 0] = 0;
            out[i * 2 + 1] = 0;
        }
    }
    // retire finished voices
    for (size_t i = 0; i < voices_.size();) {
        if ((size_t)voices_[i].pos >= voices_[i].buf->size())
            voices_.erase(voices_.begin() + (long)i);
        else
            ++i;
    }
}

void Audio::setMusicWanted(bool on) { musicWanted_.store(on); }
void Audio::setMuted(bool m) { muted_.store(m); }
