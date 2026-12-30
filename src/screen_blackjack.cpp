// Blackjack table: dealer, cards, chips, betting controls and all the table juice.
#include "app.h"

namespace {

constexpr float kCardW = 36.0f;
constexpr float kCardH = 50.0f;
constexpr float kShoeX = 423.0f;
constexpr float kShoeY = 86.0f;

int chipAtlasIdx(int denom) {
    switch (denom) {
        case 1: return 0;
        case 5: return 1;
        case 25: return 2;
        case 100: return 3;
        case 500: return 4;
        default: return 0;
    }
}

// Largest-first chip decomposition (bottom of the drawn stack = index 0).
std::vector<int> chipBreakdown(int amount, int maxShow) {
    static const int vals[5] = {500, 100, 25, 5, 1};
    std::vector<int> out;
    int rem = amount;
    for (int d = 0; d < 5 && (int)out.size() < maxShow; ++d) {
        while (rem >= vals[d] && (int)out.size() < maxShow) {
            out.push_back(chipAtlasIdx(vals[d]));
            rem -= vals[d];
        }
    }
    if (out.empty() && amount > 0) out.push_back(0);
    return out;
}

void spawnChipFlies(App& app, int amount, float x0, float y0, float x1, float y1, bool fadeOut, float baseDelay,
                    float dur, float arc) {
    auto chips = chipBreakdown(amount, 5);
    for (size_t i = 0; i < chips.size(); ++i) {
        app.spawnChipFly(x0, y0, x1, y1, chips[i], baseDelay + 0.055f * (float)i, dur, fadeOut, arc);
    }
}

// Pixel ellipse ring (outline) with optional translucent interior fill.
void ellipseRing(Renderer& r, int cx, int cy, float rx, float ry, float th, Color ring, Color inside) {
    int iry = (int)std::ceil(ry);
    for (int dy = -iry; dy <= iry; ++dy) {
        float yy = (float)dy + 0.5f;
        float q = 1.0f - (yy * yy) / (ry * ry);
        if (q < 0.0f) continue;
        float ex = rx * std::sqrt(q);
        int x0 = (int)std::floor(-ex + 0.5f);
        int x1 = (int)std::ceil(ex - 0.5f);
        if (x1 < x0) continue;
        if (inside.a > 0) r.rect((float)(cx + x0), (float)(cy + dy), (float)(x1 - x0 + 1), 1.0f, inside);
        float iry2 = ry - th, irx2 = rx - th;
        int ix0 = 1, ix1 = 0;
        if (iry2 > 0.5f && irx2 > 0.5f) {
            float q2 = 1.0f - (yy * yy) / (iry2 * iry2);
            if (q2 > 0.0f) {
                float ie = irx2 * std::sqrt(q2);
                ix0 = (int)std::floor(-ie + 0.5f);
                ix1 = (int)std::ceil(ie - 0.5f);
            }
        }
        if (ix1 < ix0) {
            r.rect((float)(cx + x0), (float)(cy + dy), (float)(x1 - x0 + 1), 1.0f, ring);
        } else {
            if (ix0 > x0) r.rect((float)(cx + x0), (float)(cy + dy), (float)(ix0 - x0), 1.0f, ring);
            if (x1 > ix1) r.rect((float)(cx + ix1 + 1), (float)(cy + dy), (float)(x1 - ix1), 1.0f, ring);
        }
    }
}

std::vector<std::string> wrapText(const Renderer& r, FontId f, const std::string& s, float maxW) {
    std::vector<std::string> lines;
    std::string cur;
    size_t i = 0;
    while (i < s.size()) {
        // take next word (with trailing spaces skipped)
        while (i < s.size() && s[i] == ' ') ++i;
        size_t j = i;
        while (j < s.size() && s[j] != ' ') ++j;
        if (j == i) break;
        std::string word = s.substr(i, j - i);
        i = j;
        std::string cand = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && r.textW(f, cand) > maxW) {
            lines.push_back(cur);
            cur = word;
        } else {
            cur = cand;
        }
        // hard-break absurdly long words
        while (r.textW(f, cur) > maxW * 1.4f && cur.size() > 4) {
            size_t cut = cur.size() - 1;
            while (cut > 1 && r.textW(f, cur.substr(0, cut)) > maxW) --cut;
            lines.push_back(cur.substr(0, cut));
            cur = cur.substr(cut);
        }
    }
    if (!cur.empty()) lines.push_back(cur);
    if (lines.empty()) lines.push_back("");
    if (lines.size() > 4) lines.resize(4);
    return lines;
}

const char* chipGlyph(int idx) {
    static const char* kNames[5] = {"1", "5", "25", "100", "500"};
    return kNames[idx < 0 || idx > 4 ? 0 : idx];
}

void drawChipButton(Renderer& r, const Input& in, int x, int y, int w, int h, int chipIdx, char keyChar,
                    bool affordable) {
    bool hov = affordable && in.mouseIn((float)x, (float)y, (float)w, (float)h);
    bool press = hov && in.mdown;
    r.rrect((float)(x + 1), (float)(y + 2), (float)w, (float)h, Color(3, 2, 8, 120));
    r.rrect((float)x, (float)y, (float)w, (float)h, hexc(0x08050f));
    r.rrect((float)(x + 1), (float)(y + 1), (float)(w - 2), (float)(h - 2), hov ? pal::gold : hexc(0x6b5a86));
    r.rrect((float)(x + 2), (float)(y + 2), (float)(w - 4), (float)(h - 4),
            press ? hexc(0x2a2044) : (hov ? hexc(0x3e2e63) : hexc(0x231a3a)));
    r.hline((float)(x + 5), (float)(x + w - 6), (float)(y + 3), hexc(0x4c3a70));
    r.text(FontId::Small, std::string(1, keyChar), (float)(x + 3), (float)(y + 2),
           affordable ? pal::gold : hexc(0x655878));
    Color tint = affordable ? Color(255, 255, 255, 255) : Color(128, 122, 140, 255);
    r.region(r.chips, (float)(chipIdx * 16), 0, 16, 16, (float)(x + (w - 16) / 2), (float)(y + 3 + (press ? 1 : 0)),
             tint);
    r.text(FontId::Small, chipGlyph(chipIdx), (float)(x + w * 0.5f), (float)(y + 20),
           affordable ? pal::cream : hexc(0x655878), 1.0f, Align::Center);
}

}  // namespace

// ===========================================================================
// Entry / exit
// ===========================================================================
void App::enterTable() {
    screen = Screen::Table;
    resetTableVisuals();
    lastPhase = game.phase;
    phaseT = 0;
    bankrollShown = (float)game.bankroll;
    prevUnlocked = save.unlockedBacks();
    showHelp = false;
}

void App::leaveTable() {
    if (game.phase == BJPhase::Betting && game.pendingBet > 0) game.clearBet();
    syncSave(true, false);
    resetTableVisuals();
    enterLobby();
}

void App::resetTableVisuals() {
    for (int i = 0; i < 5; ++i) shown[i] = 0;
    cardQueue.clear();
    cardActive.clear();
    cardLaunchT = 0;
    holeFlip = 0;
    holeFlipping = false;
    holeFaceUp = false;
    dealWaitT = 0;
    dealerStep = 0;
    dealerTimer = 0;
    expr = 0;
    exprTimer = 0;
    blinkTimer = 2.5f;
    blinkT = 0;
    bubbleText.clear();
    bubbleT = 0;
    bubbleDur = 0;
    bannerOn = false;
    bannerT = 0;
    bannerDur = 0;
    settleFxDone = false;
    inputLock = 0;
    shakeMag = 0;
    shakeT = 0;
    shakeX = 0;
    shakeY = 0;
    phaseT = 0;
}

void App::kick(float mag, float dur) {
    shakeMag = mag;
    shakeDur = std::max(0.01f, dur);
    shakeT = shakeDur;
}

// ===========================================================================
// Layout helpers
// ===========================================================================
void App::handCenter(int n, int h, float& cx) const {
    static const float c1[1] = {240};
    static const float c2[2] = {162, 318};
    static const float c3[3] = {96, 240, 384};
    static const float c4[4] = {80, 187, 293, 400};
    if (n < 1) n = 1;
    if (n > 4) n = 4;
    if (h < 0) h = 0;
    if (h >= n) h = n - 1;
    switch (n) {
        case 1: cx = c1[h]; break;
        case 2: cx = c2[h]; break;
        case 3: cx = c3[h]; break;
        default: cx = c4[h]; break;
    }
}

float App::handCardY(int n) const {
    (void)n;
    return 147.0f;
}

float App::handStep(int n, int cards) const {
    static const float base[4] = {17.0f, 14.0f, 10.0f, 7.0f};
    int ni = std::max(1, std::min(4, n));
    float step = base[ni - 1];
    if (cards > 6) step = std::min(step, 38.0f / (float)(cards - 1));
    return step;
}

void App::handBetCx(int h, int n, float& cx) const { handCenter(n, h, cx); }

void App::cardSlot(int target, int idx, float& x, float& y) const {
    if (target >= 4) {
        int n = std::max(1, (int)game.dealer.size());
        float step = n > 1 ? std::min(24.0f, 128.0f / (float)(n - 1)) : 0.0f;
        float total = kCardW + step * (float)(n - 1);
        x = 240.0f - total * 0.5f + (float)idx * step;
        y = 78.0f;
        return;
    }
    int n = std::max(1, std::min(kMaxHands, (int)game.hands.size()));
    int h = std::max(0, std::min(n - 1, target));
    int cards = 1;
    if (h < (int)game.hands.size()) cards = std::max(1, (int)game.hands[h].cards.size());
    float step = handStep(n, cards);
    float total = kCardW + step * (float)(cards - 1);
    float cx = 240.0f;
    handCenter(n, h, cx);
    x = cx - total * 0.5f + (float)idx * step;
    y = handCardY(n);
}

int App::pendingFor(int target) const {
    int c = 0;
    for (const CardFlight& f : cardActive)
        if (f.target == target) ++c;
    for (const CardFlight& f : cardQueue)
        if (f.target == target) ++c;
    return c;
}

// ===========================================================================
// Game event handling
// ===========================================================================
void App::drainGameEvents() {
    for (const BJEvent& ev : game.events) {
        switch (ev.type) {
            case EvType::DealCard: {
                int target = ev.hand >= 0 ? ev.hand : 4;
                if (target > 3) target = 4;
                CardFlight f;
                f.target = target;
                f.idx = shown[target] + pendingFor(target);
                f.card = ev.card.id;
                f.faceUp = ev.faceUp;
                if (target == 4 && f.idx == 1) {
                    f.faceUp = false;
                    holeFaceUp = false;
                }
                cardQueue.push_back(f);
                break;
            }
            case EvType::SplitHand: {
                int h = ev.hand;
                if (h < 0) h = 0;
                for (int i = kMaxHands - 2; i >= h + 1; --i) shown[i + 1] = shown[i];
                shown[h] = 1;
                if (h + 1 < 4) shown[h + 1] = 1;
                for (auto& f : cardQueue)
                    if (f.target > h && f.target < 4) f.target++;
                for (auto& f : cardActive)
                    if (f.target > h && f.target < 4) {
                        f.target++;
                        cardSlot(f.target, f.idx, f.x1, f.y1);
                    }
                audio.play(Sfx::Chip, 0.8f);
                float cx = 240;
                float n = (float)std::max(1, (int)game.hands.size());
                handCenter((int)n, h, cx);
                spawnSparkles(cx, 196, 8, pal::gold, 40.0f);
                kick(1.0f, 0.14f);
                break;
            }
            case EvType::HoleReveal: {
                holeFlipping = true;
                holeFlip = 0.0f;
                holeFaceUp = false;
                break;
            }
            case EvType::Doubled: {
                audio.play(Sfx::Chip, 0.95f);
                int n = std::max(1, (int)game.hands.size());
                float cx = 240;
                handBetCx(std::max(0, ev.hand), n, cx);
                spawnFloat(cx, 197, "DOUBLE", pal::gold, 0.9f, FontId::Small, 1.0f);
                spawnSparkles(cx, 206, 7, pal::gold, 40.0f);
                kick(1.1f, 0.14f);
                break;
            }
            case EvType::Shuffle: {
                audio.play(Sfx::Shuffle, 0.85f);
                toast("SHUFFLING THE SHOE", pal::lavender);
                break;
            }
            case EvType::Bailout: {
                audio.play(Sfx::Bailout, 0.9f);
                toast("HOUSE BAILOUT  +$100  -  ON THE HOUSE", pal::mint);
                spawnFloat(112, 14, "+$100", pal::mint, 1.0f, FontId::Big, 1.5f);
                spawnSparkles(62, 12, 12, pal::gold, 52.0f);
                break;
            }
            case EvType::Settle: {
                if (!settleFxDone) {
                    settleFxDone = true;
                    onSettleFx();
                }
                break;
            }
        }
    }
    game.events.clear();
}

void App::syncPhase() {
    BJPhase np = game.phase;
    if (np != lastPhase) {
        BJPhase old = lastPhase;
        lastPhase = np;
        onPhaseEnter(np, old);
    }
}

void App::onPhaseEnter(BJPhase ph, BJPhase old) {
    (void)old;
    phaseT = 0;
    switch (ph) {
        case BJPhase::Betting: {
            for (int i = 0; i < 5; ++i) shown[i] = 0;
            cardQueue.clear();
            cardActive.clear();
            cardLaunchT = 0;
            holeFlip = 0;
            holeFlipping = false;
            holeFaceUp = false;
            expr = 0;
            exprTimer = 0;
            bubbleDur = 0;
            bubbleText.clear();
            bannerOn = false;
            bannerT = 0;
            chipFlies.clear();
            settleFxDone = false;
            dealWaitT = 0;
            dealerStep = 0;
            dealerTimer = 0;
            inputLock = 0.12f;
            break;
        }
        case BJPhase::Dealing:
            dealWaitT = 0;
            break;
        case BJPhase::PlayerTurn:
            inputLock = std::max(inputLock, 0.05f);
            break;
        case BJPhase::DealerTurn:
            dealerStep = 0;
            dealerTimer = 0;
            holeFlipping = false;
            holeFlip = 0;
            holeFaceUp = false;
            break;
        case BJPhase::Settle:
            break;
    }
}

void App::say(const std::string& text, int newExpr, float dur) {
    bubbleText = text;
    bubbleT = 0;
    bubbleDur = dur;
    expr = newExpr;
    exprTimer = dur;
}

void App::showBanner(const std::string& text, Color c, float dur) {
    bannerText = text;
    bannerCol = c;
    bannerT = 0;
    bannerDur = dur;
    bannerOn = true;
}

// ===========================================================================
// Settle juice
// ===========================================================================
void App::onSettleFx() {
    int n = std::max(1, (int)game.hands.size());
    bool playerNaturalWin = false;
    bool anyBust = false, allBust = true, anyWin = false;
    for (const BJHand& h : game.hands) {
        if (h.busted()) {
            anyBust = true;
        } else {
            allBust = false;
        }
        if (h.outcome > 0) {
            anyWin = true;
            if (h.natural()) playerNaturalWin = true;
        }
    }

    int totalBet = 0;
    for (const BJHand& h : game.hands) totalBet += h.bet;
    int net = game.lastNet;
    int dealerTot = game.dealerTotal();
    bool dealerBJ = game.dealer.size() == 2 && dealerTot == 21;

    // Per-hand floats & chip movement
    for (int hi = 0; hi < n && hi < (int)game.hands.size(); ++hi) {
        const BJHand& h = game.hands[hi];
        float cx = 240.0f;
        handBetCx(hi, n, cx);
        if (h.outcome > 0) {
            int profit = h.net;
            spawnFloat(cx, 201, fmtSigned(profit), h.natural() ? pal::gold : pal::mint, 1.0f, FontId::Big, 1.7f);
            spawnSparkles(cx, 192, 10, pal::gold, 46.0f);
            auto chips = chipBreakdown(profit, 5);
            for (size_t i = 0; i < chips.size(); ++i)
                spawnChipFly(cx, 203, 14, 10, chips[i], 0.10f + 0.07f * (float)i, 0.50f, true, 18.0f);
        } else if (h.outcome < 0) {
            spawnFloat(cx, 201, fmtSigned(h.net), pal::red, 1.0f, FontId::Big, 1.6f);
            auto chips = chipBreakdown(h.bet, 4);
            for (size_t i = 0; i < chips.size(); ++i)
                spawnChipFly(cx, 203, 240, 44, chips[i], 0.12f + 0.07f * (float)i, 0.46f, true, 14.0f);
        } else {
            spawnFloat(cx, 201, "PUSH", pal::lavender, 1.0f, FontId::Big, 1.5f);
            auto chips = chipBreakdown(h.bet, 4);
            for (size_t i = 0; i < chips.size(); ++i)
                spawnChipFly(cx, 203, 14, 10, chips[i], 0.12f + 0.06f * (float)i, 0.48f, true, 14.0f);
        }
    }

    // Banner, dealer reaction, audio, confetti, shake
    if (playerNaturalWin) {
        showBanner("BLACKJACK!", pal::gold, 2.4f);
        say("A natural! Paid three to two.", 4, 2.6f);
        audio.play(Sfx::BigWin, 0.95f);
        spawnConfetti(90, 240, 118, 170, 150.0f);
        kick(4.6f, 0.5f);
    } else if (net > 0) {
        bool big = net >= 75 || net >= totalBet * 2;
        showBanner(big ? "BIG WIN!" : "YOU WIN!", pal::mint, 2.2f);
        say(anyBust ? "Ouch... the dealer busts!" : (big ? "No! My chips!" : "Well played."), anyBust ? 4 : 3, 2.4f);
        audio.play(big ? Sfx::BigWin : Sfx::Win, big ? 0.9f : 0.85f);
        if (big) {
            spawnConfetti(60, 240, 118, 150, 130.0f);
            kick(3.2f, 0.38f);
        } else {
            kick(1.4f, 0.2f);
        }
    } else if (net == 0) {
        showBanner("PUSH", pal::lavender, 1.9f);
        say("Push. Nobody wins.", 0, 2.0f);
        audio.play(Sfx::Push, 0.8f);
    } else if (allBust) {
        showBanner("BUST!", pal::red, 2.0f);
        say("Too hot for you!", 2, 2.2f);
        audio.play(Sfx::Bust, 0.9f);
        kick(2.2f, 0.28f);
    } else if (dealerBJ) {
        showBanner("DEALER BLACKJACK", pal::red, 2.1f);
        say("House natural. Tough luck.", 4, 2.4f);
        audio.play(Sfx::Lose, 0.85f);
        kick(2.0f, 0.25f);
    } else {
        showBanner(anyWin ? "HOUSE WINS" : "DEALER WINS", pal::red, 2.0f);
        say(anyWin ? "The house takes the edge." : "Dealer takes it!", 2, 2.2f);
        audio.play(Sfx::Lose, 0.85f);
        kick(1.6f, 0.22f);
    }
    nextRoundDelay = (playerNaturalWin || net >= 75) ? 3.5f : 2.9f;

    syncSave(true, true);
}

// ===========================================================================
// Actions
// ===========================================================================
void App::tableActionHit() {
    if (game.phase != BJPhase::PlayerTurn || !cardsIdle() || inputLock > 0) return;
    if (!game.canHit()) {
        audio.play(Sfx::Deny, 0.6f);
        return;
    }
    game.hit();
    audio.play(Sfx::Tick, 0.45f);
    inputLock = 0.08f;
    drainGameEvents();
    syncPhase();
}

void App::tableActionStand() {
    if (game.phase != BJPhase::PlayerTurn || !cardsIdle() || inputLock > 0) return;
    if (!game.canStand()) {
        audio.play(Sfx::Deny, 0.6f);
        return;
    }
    game.stand();
    audio.play(Sfx::Click, 0.5f);
    inputLock = 0.10f;
    drainGameEvents();
    syncPhase();
}

void App::tableActionDouble() {
    if (game.phase != BJPhase::PlayerTurn || !cardsIdle() || inputLock > 0) return;
    if (!game.canDouble()) {
        audio.play(Sfx::Deny, 0.6f);
        const BJHand& h = game.hands[game.active];
        if (h.splitAces) toast("NO DOUBLE ON SPLIT ACES", pal::lavender);
        else if (h.cards.size() != 2) toast("DOUBLE ONLY ON FIRST TWO CARDS", pal::lavender);
        else toast("NOT ENOUGH FUNDS TO DOUBLE", pal::lavender);
        return;
    }
    game.doubleDown();
    inputLock = 0.12f;
    drainGameEvents();
    syncPhase();
}

void App::tableActionSplit() {
    if (game.phase != BJPhase::PlayerTurn || !cardsIdle() || inputLock > 0) return;
    if (!game.canSplit()) {
        audio.play(Sfx::Deny, 0.6f);
        const BJHand& h = game.hands[game.active];
        if ((int)game.hands.size() >= kMaxHands) toast("MAXIMUM FOUR HANDS", pal::lavender);
        else if (h.cards.size() != 2) toast("SPLIT ONLY ON FIRST TWO CARDS", pal::lavender);
        else if (h.cards[0].value() != h.cards[1].value()) toast("PAIR REQUIRED TO SPLIT", pal::lavender);
        else toast("NOT ENOUGH FUNDS TO SPLIT", pal::lavender);
        return;
    }
    game.split();
    inputLock = 0.10f;
    drainGameEvents();
    syncPhase();
}

void App::tableActionBet(int amount, float fx, float fy) {
    if (game.phase != BJPhase::Betting || busyTransition()) return;
    if (amount <= 0) return;
    if (game.pendingBet + amount > kMaxBet) {
        audio.play(Sfx::Deny, 0.6f);
        toast("TABLE MAXIMUM $2,000", pal::lavender);
        return;
    }
    if (game.bankroll < amount) {
        audio.play(Sfx::Deny, 0.6f);
        toast("NOT ENOUGH FUNDS", pal::lavender);
        return;
    }
    if (game.addBet(amount)) {
        audio.play(Sfx::Chip, 0.65f + fxRng.range(0.0f, 0.15f));
        spawnChipFly(fx, fy, 240.0f, 206.0f, chipAtlasIdx(amount), 0.0f, 0.30f, false, 9.0f);
    }
}

void App::tableActionClear() {
    if (game.phase != BJPhase::Betting || game.pendingBet <= 0) return;
    int amt = game.pendingBet;
    game.clearBet();
    audio.play(Sfx::Tick, 0.5f);
    audio.play(Sfx::Chip, 0.45f);
    spawnChipFlies(*this, amt, 240.0f, 206.0f, 14.0f, 10.0f, true, 0.0f, 0.34f, 8.0f);
}

void App::tableActionRebet() {
    if (game.phase != BJPhase::Betting) return;
    if (game.lastBet <= 0) {
        audio.play(Sfx::Deny, 0.6f);
        toast("NO PREVIOUS BET", pal::lavender);
        return;
    }
    if (game.bankroll + game.pendingBet < game.lastBet) {
        audio.play(Sfx::Deny, 0.6f);
        toast("NOT ENOUGH FUNDS", pal::lavender);
        return;
    }
    if (game.rebet()) {
        audio.play(Sfx::Chip, 0.8f);
        spawnChipFlies(*this, game.pendingBet, 109.0f, 240.0f, 240.0f, 206.0f, false, 0.0f, 0.30f, 10.0f);
    }
}

void App::tableActionDeal() {
    if (game.phase != BJPhase::Betting || busyTransition()) return;
    if (!game.canDeal()) {
        audio.play(Sfx::Deny, 0.6f);
        toast("PLACE A BET FIRST", pal::lavender);
        return;
    }
    audio.play(Sfx::Click, 0.55f);
    game.deal();
    drainGameEvents();
    syncPhase();
}

void App::tableActionNextRound() {
    if (game.phase != BJPhase::Settle) return;
    game.startNextRound();
    drainGameEvents();
    syncPhase();
    audio.play(Sfx::Tick, 0.4f);
}

// ===========================================================================
// Input
// ===========================================================================
void App::tableInput() {
    if (game.phase == BJPhase::Betting) {
        if (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE)) {
            tableActionDeal();
            return;
        }
        if (in.key(GLFW_KEY_C) || in.key(GLFW_KEY_BACKSPACE)) tableActionClear();
        if (in.key(GLFW_KEY_R)) tableActionRebet();
        for (int i = 0; i < 5; ++i)
            if (in.key(GLFW_KEY_1 + i)) tableActionBet(kChipValues[i], 142.0f + i * 40.0f + 18.0f, 244.0f);

        if (in.clickIn(16, 232, 62, 24)) tableActionClear();
        if (in.clickIn(82, 232, 54, 24)) tableActionRebet();
        for (int i = 0; i < 5; ++i)
            if (in.clickIn(140 + i * 40, 230, 40, 28)) tableActionBet(kChipValues[i], 142.0f + i * 40.0f + 18.0f, 244.0f);
        if (in.clickIn(348, 231, 116, 26)) tableActionDeal();
    } else if (game.phase == BJPhase::PlayerTurn) {
        if (in.key(GLFW_KEY_H)) tableActionHit();
        else if (in.key(GLFW_KEY_S)) tableActionStand();
        else if (in.key(GLFW_KEY_D)) tableActionDouble();
        else if (in.key(GLFW_KEY_P)) tableActionSplit();
        if (in.clickIn(67, 233, 82, 24)) tableActionHit();
        else if (in.clickIn(155, 233, 82, 24)) tableActionStand();
        else if (in.clickIn(243, 233, 82, 24)) tableActionDouble();
        else if (in.clickIn(331, 233, 82, 24)) tableActionSplit();
    }
}

// ===========================================================================
// Update
// ===========================================================================
void App::updateTable(float dt) {
    updateHudButtons();
    if (busyTransition()) return;

    if (inputLock > 0) inputLock = std::max(0.0f, inputLock - dt);
    if (shakeT > 0) {
        shakeT -= dt;
        if (shakeT <= 0) {
            shakeT = 0;
            shakeX = 0;
            shakeY = 0;
        } else {
            float f = shakeT / shakeDur;
            float m = shakeMag * f;
            shakeX = std::round(fxRng.range(-m, m));
            shakeY = std::round(fxRng.range(-m, m) * 0.7f);
        }
    }
    phaseT += dt;

    updateCardAnims(dt);

    // dealer face / bubble / banner timers
    if (exprTimer > 0) {
        exprTimer -= dt;
        if (exprTimer <= 0) expr = 0;
    }
    if (blinkT > 0) {
        blinkT -= dt;
    } else {
        blinkTimer -= dt;
        if (blinkTimer <= 0) {
            blinkT = 0.13f;
            blinkTimer = fxRng.range(2.2f, 4.8f);
        }
    }
    if (bubbleDur > 0) {
        bubbleT += dt;
        if (bubbleT >= bubbleDur) {
            bubbleDur = 0;
            bubbleText.clear();
        }
    }
    if (bannerOn) {
        bannerT += dt;
        if (bannerT >= bannerDur) bannerOn = false;
    }

    switch (game.phase) {
        case BJPhase::Betting: {
            if (in.key(GLFW_KEY_ESCAPE)) {
                audio.play(Sfx::Click, 0.7f);
                transition([this]() { leaveTable(); });
                return;
            }
            if (inputLock <= 0) tableInput();
            break;
        }
        case BJPhase::Dealing: {
            if (cardsIdle()) {
                dealWaitT += dt;
                if (dealWaitT >= 0.22f) {
                    dealWaitT = 0;
                    game.afterDeal();
                    syncPhase();
                }
            }
            break;
        }
        case BJPhase::PlayerTurn: {
            if (in.key(GLFW_KEY_ESCAPE)) {
                audio.play(Sfx::Deny, 0.6f);
                toast("FINISH THE HAND FIRST", pal::lavender);
            }
            if (cardsIdle() && inputLock <= 0) tableInput();
            break;
        }
        case BJPhase::DealerTurn: {
            if (in.key(GLFW_KEY_ESCAPE)) {
                audio.play(Sfx::Deny, 0.6f);
                toast("FINISH THE HAND FIRST", pal::lavender);
            }
            if (cardsIdle()) {
                if (!game.dealerRevealed) {
                    game.revealHole();
                    drainGameEvents();
                } else {
                    dealerTimer += dt;
                    float wait = (dealerStep == 0) ? 0.36f : 0.55f;
                    if (dealerTimer >= wait) {
                        dealerTimer = 0;
                        if (game.dealerNeedsDraw() && game.anyHandAlive()) {
                            game.dealerDraw();
                            drainGameEvents();
                            dealerStep++;
                        } else {
                            game.settle();
                            drainGameEvents();
                            syncPhase();
                            return;
                        }
                    }
                }
            }
            break;
        }
        case BJPhase::Settle: {
            if (in.key(GLFW_KEY_ESCAPE)) {
                audio.play(Sfx::Deny, 0.5f);
                toast("THE HAND IS SETTLING", pal::lavender);
            }
            bool skip = phaseT > 0.7f &&
                        (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE) ||
                         (in.mpressed && in.my > 20.0f));
            if (phaseT >= nextRoundDelay || skip) tableActionNextRound();
            break;
        }
    }
}

void App::updateCardAnims(float dt) {
    // launch queued cards at a steady cadence
    if (cardLaunchT > 0) cardLaunchT -= dt;
    if (cardLaunchT <= 0 && !cardQueue.empty()) {
        CardFlight f = cardQueue.front();
        cardQueue.pop_front();
        if (f.target > 3) f.target = 4;
        float x1, y1;
        cardSlot(f.target, f.idx, x1, y1);
        f.x0 = kShoeX;
        f.y0 = kShoeY;
        f.x1 = x1;
        f.y1 = y1;
        f.t = 0;
        f.dur = 0.30f;
        cardActive.push_back(f);
        audio.play(Sfx::CardDeal, 0.55f + fxRng.range(0.0f, 0.18f));
        cardLaunchT = 0.135f;
    }
    // advance in-flight cards
    for (size_t i = 0; i < cardActive.size();) {
        CardFlight& f = cardActive[i];
        f.t += dt;
        if (f.t >= f.dur) {
            if (f.target >= 0 && f.target < 5) shown[f.target] = std::min(shown[f.target] + 1, 8);
            spawnSparkles(f.x1 + 18.0f, f.y1 + 44.0f, 2, Color(255, 245, 220, 150), 18.0f);
            cardActive.erase(cardActive.begin() + (long)i);
        } else {
            ++i;
        }
    }
    // hole-card flip
    if (holeFlipping) {
        float prev = holeFlip;
        holeFlip += dt / 0.52f;
        if (prev < 0.5f && holeFlip >= 0.5f) {
            holeFaceUp = true;
            audio.play(Sfx::CardFlip, 0.85f);
            float hx, hy;
            cardSlot(4, 1, hx, hy);
            spawnSparkles(hx + 18.0f, hy + 25.0f, 6, hexc(0xfff0c0), 34.0f);
            kick(1.2f, 0.14f);
        }
        if (holeFlip >= 1.0f) {
            holeFlip = 1.0f;
            holeFlipping = false;
            holeFaceUp = true;
        }
    }
}

// ===========================================================================
// Drawing primitives
// ===========================================================================
void App::drawCard(float x, float y, int card, bool faceUp, float widthScale, bool shadow) {
    int idx = faceUp ? card : (52 + std::max(0, std::min(kNumCardBacks - 1, save.cardBack)));
    if (idx < 0 || idx > 55) idx = 0;
    float w = kCardW * std::max(0.05f, widthScale);
    float dx = x + (kCardW - w) * 0.5f;
    if (shadow) {
        r.rrect(std::floor(dx) + 2.0f, std::floor(y) + 3.0f, std::max(3.0f, w), kCardH, Color(0, 0, 0, 78));
    }
    int col = idx % 12, row = idx / 12;
    r.regionScaled(r.cards, (float)(col * 36), (float)(row * 50), kCardW, kCardH, dx, y, w, kCardH,
                   Color(255, 255, 255, 255));
}

void App::drawChipStack(float cx, float baseBottomY, int amount, int maxShow) {
    if (amount <= 0) return;
    auto chips = chipBreakdown(amount, maxShow);
    for (size_t i = 0; i < chips.size(); ++i) {
        float y = baseBottomY - 16.0f - (float)i * 3.0f;
        r.region(r.chips, (float)(chips[i] * 16), 0, 16, 16, std::round(cx - 8.0f), y, Color(255, 255, 255, 255));
    }
}

void App::drawHandBadge(float x, float y, int total, bool active, bool bust, bool blackjack, bool hidden) {
    const int w = 26, h = 14;
    int ix = (int)std::round(x), iy = (int)std::round(y);
    Color border = bust ? pal::red : (blackjack ? pal::gold : (active ? pal::gold : hexc(0x6b5a86)));
    Color fill = bust ? hexc(0x3a1020) : (active ? hexc(0x2c2047) : hexc(0x181028));
    if (active) {
        float p = 0.5f + 0.5f * std::sin(T * 6.0f);
        r.glow(x + w * 0.5f, y + h * 0.5f, 16.0f, ::fade(pal::gold, 26.0f + 22.0f * p));
    }
    drawPill(ix, iy, w, h, fill, border);
    if (hidden) {
        r.text(FontId::Big, "?", x + w * 0.5f, y + 3.0f, pal::lavender, 1.0f, Align::Center);
        return;
    }
    std::string s = std::to_string(total);
    Color tc = bust ? pal::red : (active ? pal::gold : pal::cream);
    r.text(FontId::Big, s, x + w * 0.5f, y + 3.0f, tc, 1.0f, Align::Center);
    if (blackjack) r.rect(x + w - 5.0f, y + 2.0f, 2.0f, 2.0f, pal::gold);
}

void App::drawDealerAndBubble() {
    int bob = (std::sin(T * 1.9f) > 0.88f) ? 1 : 0;
    r.glow(240.0f, 47.0f, 36.0f, Color(255, 190, 225, 16));
    int ex = curDealerExpr();
    r.region(r.dealer, (float)(ex * 48), 0, 48, 56, 216.0f, (float)(17 + bob));

    if (bubbleDur > 0 && !bubbleText.empty()) {
        float age = bubbleT;
        float rem = bubbleDur - bubbleT;
        float a = std::min(clampf(age / 0.14f, 0.0f, 1.0f), clampf(rem / 0.25f, 0.0f, 1.0f));
        auto lines = wrapText(r, FontId::Small, bubbleText, 102.0f);
        float maxW = 0;
        for (const auto& l : lines) maxW = std::max(maxW, r.textW(FontId::Small, l));
        int bw = std::max(30, (int)maxW + 12);
        int bh = (int)lines.size() * 8 + 5;
        float slide = (1.0f - easeOutCubic(clampf(age / 0.16f, 0.0f, 1.0f))) * 5.0f;
        float bx = 269.0f - slide;
        float by = 21.0f;
        // shadow + ink border + cream body
        r.rrect(bx + 2.0f, by + 2.0f, (float)bw, (float)bh, Color(3, 2, 8, (uint8_t)(95 * a)));
        r.rrect(bx, by, (float)bw, (float)bh, ::fade(hexc(0x140d20), a));
        r.rrect(bx + 1.0f, by + 1.0f, (float)(bw - 2), (float)(bh - 2), ::fade(hexc(0xf3e6cc), a));
        r.hline(bx + 3.0f, bx + bw - 4.0f, by + 2.0f, ::fade(hexc(0xfffaf0), a));
        // tail pointing toward the dealer
        int ty = (int)clampf(40.0f, by + 5.0f, by + bh - 4.0f);
        r.rect(bx - 2.0f, (float)(ty - 2), 2.0f, 4.0f, ::fade(hexc(0x140d20), a));
        r.rect(bx - 1.0f, (float)(ty - 1), 2.0f, 2.0f, ::fade(hexc(0xf3e6cc), a));
        for (size_t i = 0; i < lines.size(); ++i) {
            float lw = r.textW(FontId::Small, lines[i]);
            r.text(FontId::Small, lines[i], bx + (bw - lw) * 0.5f, by + 3.0f + (float)i * 8.0f,
                   ::fade(hexc(0x24142e), a));
        }
    }
}

void App::drawBanner() {
    if (!bannerOn) return;
    float age = bannerT;
    float rem = bannerDur - bannerT;
    float a = std::min(clampf(age / 0.14f, 0.0f, 1.0f), clampf(rem / 0.28f, 0.0f, 1.0f));
    int y0 = 113, y1 = 141;
    // dark ribbon across the felt
    r.rect(0, (float)y0, (float)VW, (float)(y1 - y0), Color(8, 4, 16, (uint8_t)(205 * a)));
    r.rect(0, (float)(y0 + 2), (float)VW, (float)(y1 - y0 - 4), Color(22, 12, 36, (uint8_t)(160 * a)));
    r.hline(0, (float)VW, (float)y0, ::fade(bannerCol, 0.95f * a));
    r.hline(0, (float)VW, (float)(y0 + 1), ::fade(bannerCol, 0.35f * a));
    r.hline(0, (float)VW, (float)(y1 - 1), ::fade(bannerCol, 0.95f * a));
    r.hline(0, (float)VW, (float)(y1 - 2), ::fade(bannerCol, 0.35f * a));
    // sweeping shine
    {
        float sweepX = -60.0f + std::fmod(age * 420.0f, 600.0f);
        int sx0 = std::max(0, (int)sweepX), sx1 = std::min(VW, (int)(sweepX + 34.0f));
        if (sx1 > sx0) r.rect((float)sx0, (float)(y0 + 2), (float)(sx1 - sx0), (float)(y1 - y0 - 4),
                              Color(255, 255, 255, (uint8_t)(28 * a)));
    }
    // side ornaments
    float tw = r.textW(FontId::Big, bannerText, 2.0f);
    int lx = (int)(240.0f - tw * 0.5f - 18.0f);
    int rx = (int)(240.0f + tw * 0.5f + 18.0f);
    for (int side = 0; side < 2; ++side) {
        int dx = side == 0 ? lx : rx;
        Color c = ::fade(bannerCol, a);
        r.rect((float)(dx - 2), 126.0f, 5.0f, 1.0f, c);
        r.rect((float)(dx - 1), 125.0f, 3.0f, 3.0f, c);
        r.rect((float)dx, 124.0f, 1.0f, 5.0f, c);
        r.rect((float)dx, 126.0f, 1.0f, 1.0f, Color(255, 255, 255, (uint8_t)(220 * a)));
    }
    float ty = 121.0f + (1.0f - easeOutCubic(clampf(age / 0.16f, 0.0f, 1.0f))) * 3.0f;
    r.text(FontId::Big, bannerText, 242.0f, ty + 2.0f, Color(4, 2, 10, (uint8_t)(190 * a)), 2.0f, Align::Center);
    r.textOut(FontId::Big, bannerText, 240.0f, ty, ::fade(bannerCol, a), hexc(0x120818, (uint8_t)(220 * a)), 2.0f,
              Align::Center);
}

// ===========================================================================
// Draw
// ===========================================================================
void App::drawTable() {
    r.setCam(shakeX, shakeY);
    r.spr(r.tableBg, 0, 0);

    drawDealerAndBubble();

    int hn = std::max(1, std::min(kMaxHands, (int)game.hands.size()));

    // ---------------- betting phase ----------------
    if (game.phase == BJPhase::Betting) {
        float pulse = 0.5f + 0.5f * std::sin(T * 3.2f);
        r.text(FontId::Big, "PLACE YOUR BET", 241.0f, 159.0f, Color(4, 30, 18, 200), 2.0f, Align::Center);
        r.text(FontId::Big, "PLACE YOUR BET", 240.0f, 158.0f, ::fade(pal::cream, 0.86f + 0.14f * pulse), 2.0f,
               Align::Center);
        const char* sub = "ADD CHIPS BELOW  -  PRESS ENTER TO DEAL";
        r.text(FontId::Small, sub, 241.0f, 181.0f, Color(4, 30, 18, 180), 1.0f, Align::Center);
        r.text(FontId::Small, sub, 240.0f, 180.0f, hexc(0xbfe6cf), 1.0f, Align::Center);

        // bet spot ring
        bool hasBet = game.pendingBet > 0;
        Color ringC = hasBet ? mixc(pal::gold2, pal::gold, pulse) : withA(hexc(0xcfe8d8), (uint8_t)(110 + 50 * pulse));
        ellipseRing(r, 240, 213, 24.0f, 11.0f, 2.0f, ringC, Color(4, 22, 14, 78));
        if (hasBet) r.glow(240.0f, 210.0f, 28.0f, Color(255, 200, 90, 18));
        if (hasBet) drawChipStack(240.0f, 222.0f, game.pendingBet, 5);

        // amount pill beside the ring
        {
            std::string amtTxt = hasBet ? fmtMoney(game.pendingBet) : std::string("MIN $1");
            int tw = (int)r.textW(FontId::Big, amtTxt);
            int pw = std::max(58, tw + 18);
            int px = 270, py = 197;
            drawPill(px, py, pw, 18, hexc(0x120b20), hasBet ? pal::gold : hexc(0x6b5a86));
            r.hline((float)(px + 4), (float)(px + pw - 5), (float)(py + 2), hexc(0x3b2a55));
            r.text(FontId::Big, amtTxt, (float)(px + pw / 2), (float)(py + 5),
                   hasBet ? pal::gold : hexc(0x8f7fa8), 1.0f, Align::Center);
            if (hasBet) {
                r.text(FontId::Small, "BET", (float)(px + pw / 2), (float)(py + 22), hexc(0xbfe6cf), 1.0f, Align::Center);
            }
        }

        // controls
        bool canClear = hasBet;
        (void)uiButton(16, 232, 62, 24, "CLEAR", "C", 1, canClear);
        bool canRebet = game.lastBet > 0 && game.bankroll + game.pendingBet >= game.lastBet;
        (void)uiButton(82, 232, 54, 24, "REBET", "R", 1, canRebet);
        for (int i = 0; i < 5; ++i) {
            int denom = kChipValues[i];
            bool aff = game.bankroll >= denom && game.pendingBet + denom <= kMaxBet;
            drawChipButton(r, in, 142 + i * 40, 230, 36, 28, i, (char)('1' + i), aff);
        }
        bool canDeal = game.canDeal();
        if (canDeal) r.glow(406.0f, 244.0f, 64.0f, Color(255, 190, 70, 22));
        (void)uiButton(348, 231, 116, 26, "DEAL", "ENTER", 0, canDeal);

        const char* hint = "1-5 CHIPS  -  C CLEAR  -  R REBET  -  ENTER DEAL  -  F1 HELP  -  ESC LEAVE";
        r.text(FontId::Small, hint, 241.0f, 261.0f, Color(4, 30, 18, 190), 1.0f, Align::Center);
        r.text(FontId::Small, hint, 240.0f, 260.0f, hexc(0x9fc9b2), 1.0f, Align::Center);
    } else {
        // ---------------- hand bet spots ----------------
        for (int h = 0; h < hn && h < (int)game.hands.size(); ++h) {
            float cx = 240.0f;
            handBetCx(h, hn, cx);
            bool activeH = (game.phase == BJPhase::PlayerTurn && h == game.active);
            float pulse = 0.5f + 0.5f * std::sin(T * 6.0f);
            Color ringC = activeH ? mixc(pal::gold2, pal::gold, pulse) : withA(pal::gold3, 190);
            ellipseRing(r, (int)cx, 213, 24.0f, 11.0f, 2.0f, ringC, Color(4, 22, 14, 74));
            if (activeH) r.glow(cx, 211.0f, 28.0f, Color(255, 205, 95, (uint8_t)(20 + 18 * pulse)));
            drawChipStack(cx, 222.0f, game.hands[h].bet, 5);
            const BJHand& hh = game.hands[h];
            if (game.phase == BJPhase::Settle) {
                std::string s;
                Color c;
                if (hh.outcome > 0) {
                    s = (hh.natural() ? "BLACKJACK +" : "WIN +") + fmtMoney(hh.net).substr(1);
                    c = hh.natural() ? pal::gold : pal::mint;
                } else if (hh.outcome < 0) {
                    s = hh.busted() ? "BUST" : ("LOSE -" + fmtMoney(-hh.net).substr(1));
                    c = pal::red;
                } else {
                    s = "PUSH";
                    c = pal::lavender;
                }
                r.text(FontId::Small, s, cx + 1.0f, 228.0f, Color(4, 30, 18, 200), 1.0f, Align::Center);
                r.text(FontId::Small, s, cx, 227.0f, c, 1.0f, Align::Center);
            } else {
                std::string amt = fmtMoney(hh.bet);
                r.text(FontId::Small, amt, cx + 1.0f, 228.0f, Color(4, 30, 18, 190), 1.0f, Align::Center);
                r.text(FontId::Small, amt, cx, 227.0f, hexc(0xd8f0df), 1.0f, Align::Center);
            }
        }

        // ---------------- dealer cards ----------------
        int dn = (int)game.dealer.size();
        for (int i = 0; i < shown[4] && i < dn; ++i) {
            float x, y;
            cardSlot(4, i, x, y);
            bool faceUp = (i != 1) || holeFaceUp || (holeFlipping && holeFlip >= 0.5f);
            float ws = 1.0f;
            if (i == 1 && holeFlipping) ws = std::max(0.10f, std::fabs(std::cos(holeFlip * 3.14159265f)));
            drawCard(x, y, game.dealer[i].id, faceUp, ws, true);
        }
        if (dn > 0 && shown[4] >= dn && (game.dealerRevealed || holeFaceUp)) {
            float lx, ly;
            cardSlot(4, dn - 1, lx, ly);
            int tot = game.dealerTotal();
            bool bust = tot > 21;
            int bx = (int)lx + 36 + 5;
            int by = 96;
            drawPill(bx, by, 28, 14, hexc(0x140d22), bust ? pal::red : pal::gold3);
            r.text(FontId::Big, std::to_string(tot), (float)(bx + 14), (float)(by + 3), bust ? pal::red : pal::cream,
                   1.0f, Align::Center);
            if (dn == 2 && tot == 21) {
                r.text(FontId::Small, "BJ", (float)(bx + 14), (float)(by + 16), pal::gold, 1.0f, Align::Center);
            }
        }

        // ---------------- player hands ----------------
        for (int h = 0; h < hn && h < (int)game.hands.size(); ++h) {
            const BJHand& hh = game.hands[h];
            int cards = (int)hh.cards.size();
            bool activeH = (game.phase == BJPhase::PlayerTurn && h == game.active);
            for (int i = 0; i < shown[h] && i < cards; ++i) {
                float x, y;
                cardSlot(h, i, x, y);
                drawCard(x, y, hh.cards[i].id, true, 1.0f, true);
            }
            if (shown[h] > 0 && cards > 0) {
                float lx, ly;
                int vis = std::min(shown[h], cards);
                cardSlot(h, vis - 1, lx, ly);
                std::vector<Card> shownCards(hh.cards.begin(), hh.cards.begin() + vis);
                HandEval ev = evalHand(shownCards);
                bool natVis = vis == 2 && ev.blackjack;
                drawHandBadge(lx + 36.0f + 4.0f, handCardY(hn) + 3.0f, ev.total, activeH, ev.total > 21, natVis);
            }
            if (activeH && hn > 1) {
                // bobbing gold pointer between the active hand's cards and its bet spot
                float cx = 240.0f;
                handCenter(hn, h, cx);
                float pulse = 0.5f + 0.5f * std::sin(T * 6.0f);
                int top = 197 + (pulse > 0.5f ? 1 : 0);
                for (int row = 0; row < 5; ++row) {
                    int w = 9 - row * 2;
                    if (w <= 0) break;
                    r.rect(cx - w * 0.5f, (float)(top + row + 1), (float)w, 1.0f, Color(6, 4, 12, 200));
                }
                Color c0 = mixc(pal::gold2, pal::gold, pulse);
                for (int row = 0; row < 5; ++row) {
                    int w = 9 - row * 2;
                    if (w <= 0) break;
                    r.rect(cx - w * 0.5f, (float)(top + row), (float)w, 1.0f, c0);
                }
                r.rect(cx - 1.0f, (float)(top + 1), 2.0f, 1.0f, Color(255, 250, 220, 230));
            }
        }

        // in-flight cards on top of the felt
        for (const CardFlight& f : cardActive) {
            float u = clampf(f.t / f.dur, 0.0f, 1.0f);
            float e = easeOutCubic(u);
            float x = lerpf(f.x0, f.x1, e);
            float y = lerpf(f.y0, f.y1, e) - std::sin(u * 3.14159265f) * 7.0f;
            float ws = 0.82f + 0.18f * e;
            bool faceUp = f.faceUp;
            if (f.target == 4 && f.idx == 1 && !f.faceUp) faceUp = false;
            drawCard(x, y, f.card, faceUp, ws, true);
        }
    }

    // ---------------- action bar (player turn) ----------------
    if (game.phase == BJPhase::PlayerTurn) {
        bool ready = cardsIdle() && inputLock <= 0;
        bool canHit = ready && game.canHit();
        bool canStand = ready && game.canStand();
        bool canDouble = ready && game.canDouble();
        bool canSplit = ready && game.canSplit();
        (void)uiButton(67, 233, 82, 24, "HIT", "H", 0, canHit);
        (void)uiButton(155, 233, 82, 24, "STAND", "S", 1, canStand);
        (void)uiButton(243, 233, 82, 24, "DOUBLE", "D", 1, canDouble);
        (void)uiButton(331, 233, 82, 24, "SPLIT", "P", 1, canSplit);
        const char* hint = "H HIT  -  S STAND  -  D DOUBLE  -  P SPLIT  -  F1 HELP";
        r.text(FontId::Small, hint, 241.0f, 261.0f, Color(4, 30, 18, 190), 1.0f, Align::Center);
        r.text(FontId::Small, hint, 240.0f, 260.0f, hexc(0x9fc9b2), 1.0f, Align::Center);
    }

    // ---------------- settle prompt ----------------
    if (game.phase == BJPhase::Settle) {
        float p = 0.55f + 0.45f * std::sin(T * 4.0f);
        const char* hint = (phaseT > 0.7f) ? "ENTER / CLICK  -  DEAL NEXT ROUND" : "SETTLING...";
        r.text(FontId::Small, hint, 241.0f, 250.0f, Color(4, 30, 18, 180), 1.0f, Align::Center);
        r.text(FontId::Small, hint, 240.0f, 249.0f, withA(pal::lavender, (uint8_t)(150 + 90 * p)), 1.0f, Align::Center);
        // auto-advance timer bar
        float frac = clampf(1.0f - phaseT / nextRoundDelay, 0.0f, 1.0f);
        int bw = 120, bx = 240 - bw / 2, by = 257;
        r.rrect((float)bx, (float)by, (float)bw, 4.0f, hexc(0x0a1c14));
        if (frac > 0.01f) r.rect((float)(bx + 1), (float)(by + 1), (float)std::max(1, (int)std::round((bw - 2) * frac)), 2.0f,
                                 withA(pal::gold, 200));
    }

    drawBanner();
    drawHud();
}
