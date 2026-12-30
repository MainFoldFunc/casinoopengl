#include "flowtest.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <string>

#include "app.h"

namespace {

int gChecks = 0;
int gFails = 0;
constexpr float kDt = 1.0f / 60.0f;

void ck(bool cond, const char* what) {
    ++gChecks;
    if (!cond) {
        ++gFails;
        std::printf("  [FAIL] flow: %s\n", what);
    }
}

void step(App& a) {
    a.update(kDt);
    a.in.clearEdges();
}

void runFor(App& a, float sec) {
    int n = std::max(1, (int)std::lround(sec / kDt));
    for (int i = 0; i < n; ++i) step(a);
}

bool runUntil(App& a, const std::function<bool()>& pred, float maxSec) {
    int n = (int)std::lround(maxSec / kDt);
    for (int i = 0; i < n; ++i) {
        if (pred()) return true;
        step(a);
    }
    return pred();
}

void tap(App& a, int key) {
    a.in.pressed[key] = true;
    a.in.down[key] = true;
    step(a);
    a.in.down[key] = false;
}

void click(App& a, float x, float y) {
    a.in.mx = x;
    a.in.my = y;
    a.in.mdown = true;
    a.in.mpressed = true;
    step(a);
    a.in.mdown = false;
}

bool untilIdle(App& a, float maxSec = 2.0f) {
    return runUntil(a, [&]() { return !a.busyTransition(); }, maxSec);
}

int cid(int suit, int rank) { return makeCard(suit, rank).id; }

void rig(App& a, std::initializer_list<int> cards) {
    int p = a.game.shoe.pos;
    int i = 0;
    for (int c : cards) {
        if (p + i < (int)a.game.shoe.cards.size()) a.game.shoe.cards[p + i] = (uint8_t)c;
        ++i;
    }
}

bool anyToast(const App& a, const char* sub) {
    for (const Toast& t : a.toasts)
        if (t.s.find(sub) != std::string::npos) return true;
    return false;
}

}  // namespace

int runFlowTest(uint32_t seed) {
    gChecks = 0;
    gFails = 0;
    std::printf("- headless UI flow (title -> lobby -> table -> bailout -> lobby)\n");

    App a;
    a.boot(true, seed ? seed : 1, true, true);
    bool ok = untilIdle(a);
    ck(ok && a.screen == Screen::Title, "boots on title and fades in");

    // ---- title -> lobby ----
    tap(a, GLFW_KEY_ENTER);
    ok = runUntil(a, [&]() { return a.screen == Screen::Lobby && !a.busyTransition(); }, 2.0f);
    ck(ok, "Enter on title transitions to lobby");

    // ---- lobby -> table ----
    tap(a, GLFW_KEY_ENTER);
    ok = runUntil(a, [&]() { return a.screen == Screen::Table && !a.busyTransition(); }, 2.0f);
    ck(ok, "Enter on lobby transitions to table");
    ck(a.game.phase == BJPhase::Betting, "table starts in Betting");
    ck(a.game.bankroll == 500 && a.save.bankroll == 500, "fresh bankroll is $500");
    ck(!a.game.canDeal(), "cannot deal with no bet");

    // deal without bet is denied
    tap(a, GLFW_KEY_ENTER);
    ck(a.game.phase == BJPhase::Betting, "Enter with no bet stays in Betting");
    ck(anyToast(a, "PLACE A BET"), "no-bet denial toast");

    // chip keys: 25 + 5 + 100 + 1
    tap(a, GLFW_KEY_3);
    tap(a, GLFW_KEY_2);
    tap(a, GLFW_KEY_4);
    tap(a, GLFW_KEY_1);
    ck(a.game.pendingBet == 131 && a.game.bankroll == 369, "chips 25+5+100+1 = 131");
    tap(a, GLFW_KEY_C);
    ck(a.game.pendingBet == 0 && a.game.bankroll == 500, "C clears bet and refunds");
    runFor(a, 0.1f);

    // bet more than bankroll is rejected
    tap(a, GLFW_KEY_5);  // 500
    ck(a.game.pendingBet == 500 && a.game.bankroll == 0, "chip 500 accepted");
    tap(a, GLFW_KEY_1);
    ck(a.game.pendingBet == 500 && a.game.bankroll == 0, "chip beyond bankroll rejected");
    tap(a, GLFW_KEY_C);
    runFor(a, 0.1f);
    ck(a.game.bankroll == 500, "refunded after clear");

    // mouse: chip button 1, then CLEAR button, then REBET-less
    click(a, 160, 244);
    ck(a.game.pendingBet == 1 && a.game.bankroll == 499, "mouse click on $1 chip button");
    click(a, 40, 244);
    ck(a.game.pendingBet == 0 && a.game.bankroll == 500, "mouse click on CLEAR");
    runFor(a, 0.2f);
    a.in.mx = 0;
    a.in.my = 0;

    // ---- scenario A: split, double, dealer bust, win ----
    tap(a, GLFW_KEY_3);  // bet 25
    ck(a.game.pendingBet == 25, "bet 25 placed");
    rig(a, {cid(0, 7), cid(3, 8), cid(1, 7), cid(2, 6),   // 8s 9d 8h 7c
            cid(2, 2), cid(0, 9), cid(1, 9), cid(3, 9)});  // 3c 10s | double 10h | dealer 10d
    tap(a, GLFW_KEY_ENTER);
    ck(a.game.phase == BJPhase::Dealing, "Enter deals -> Dealing");
    ok = runUntil(a, [&]() { return a.game.phase == BJPhase::PlayerTurn; }, 3.0f);
    ck(ok, "deal completes -> PlayerTurn");
    runFor(a, 0.15f);
    ck(a.shown[0] == 2 && a.shown[4] == 2, "two cards visible for player and dealer");
    ck(!a.holeFaceUp, "hole card is face down in player turn");
    ck(a.game.bankroll == 475, "bankroll after placing 25 bet");

    // Esc during a hand is refused
    tap(a, GLFW_KEY_ESCAPE);
    ck(a.game.phase == BJPhase::PlayerTurn, "Esc mid-hand does not leave the table");
    ck(anyToast(a, "FINISH"), "Esc mid-hand shows finish-the-hand toast");

    // split via P
    tap(a, GLFW_KEY_P);
    ck(a.game.hands.size() == 2, "P splits pair");
    ck(a.game.active == 0 && a.game.bankroll == 450, "split deducts second 25 and stays on hand 0");
    runFor(a, 0.7f);
    ck(a.shown[0] == 2 && a.shown[1] == 2, "split hands each show 2 cards");
    ck(a.game.hands[0].total() == 11 && a.game.hands[1].total() == 18, "split totals 11 and 18");
    ck(a.cardsIdle(), "cards settled after split");

    // double via D on 8+3=11
    tap(a, GLFW_KEY_D);
    ck(a.game.hands[0].doubled && a.game.hands[0].bet == 50 && a.game.bankroll == 425, "double doubles bet");
    ck(a.game.hands[0].total() == 21, "double draws 10 for 21");
    runFor(a, 0.7f);
    ck(a.game.active == 1 && a.game.phase == BJPhase::PlayerTurn, "auto-stand on 21 advances to hand 1");
    ck(a.shown[0] == 3 && a.cardsIdle(), "third card landed on hand 0");

    // stand via S -> dealer reveals, draws, busts
    tap(a, GLFW_KEY_S);
    ck(a.game.phase == BJPhase::DealerTurn, "stand ends player turn");
    ok = runUntil(a, [&]() { return a.game.phase == BJPhase::Settle; }, 6.0f);
    ck(ok, "dealer turn settles");
    ck(a.game.dealerTotal() == 26 && a.shown[4] == 3, "dealer draws to 26 and third card landed");
    ck(a.holeFaceUp, "hole card revealed");
    ck(a.settleFxDone && a.bannerOn, "settle FX fired with banner");
    ck(a.game.hands[0].outcome == 1 && a.game.hands[0].net == 50, "doubled hand wins +50");
    ck(a.game.hands[1].outcome == 1 && a.game.hands[1].net == 25, "split hand wins +25");
    ck(a.game.lastNet == 75 && a.game.bankroll == 575, "bankroll 575 after +75 net");
    ck(a.game.stats.hands == 2 && a.game.stats.wins == 2, "stats count both hands");
    ck(a.game.stats.lifetimeWager == 75, "lifetime wager counts split + double");
    runFor(a, 0.05f);
    ck(a.save.bankroll == 575 && a.save.hands == 2 && a.save.wins == 2, "save synced at settle");
    ck(a.save.lifetimeWager == 75 && a.save.comp() == 7, "comp synced at settle");

    // auto-advance: settle waits, then Enter after 0.7s skips
    runFor(a, 0.8f);
    ck(a.game.phase == BJPhase::Settle, "settle screen still showing before skip");
    tap(a, GLFW_KEY_ENTER);
    ck(a.game.phase == BJPhase::Betting, "Enter skips payout and starts next round");
    ck(a.game.pendingBet == 25 && a.game.bankroll == 550, "last bet 25 prefilled after round");
    runFor(a, 0.2f);
    tap(a, GLFW_KEY_C);
    ck(a.game.pendingBet == 0 && a.game.bankroll == 575, "cleared prefill back to 575");
    runFor(a, 0.2f);

    // rebet: lastBet 25 still available
    tap(a, GLFW_KEY_R);
    ck(a.game.pendingBet == 25 && a.game.bankroll == 550, "R rebets last 25");
    tap(a, GLFW_KEY_C);
    runFor(a, 0.2f);

    // ---- scenario B: lose last dollar -> bailout + prefill ----
    a.game.bankroll = 10;
    a.game.pendingBet = 0;
    a.game.lastBet = 10;
    a.bankrollShown = 10;
    rig(a, {cid(2, 9), cid(0, 9), cid(1, 4), cid(3, 6)});  // 10c 10s 6h 8d -> 16 vs 18
    tap(a, GLFW_KEY_2);
    tap(a, GLFW_KEY_2);
    ck(a.game.pendingBet == 10 && a.game.bankroll == 0, "bet 5+5 = 10");
    tap(a, GLFW_KEY_ENTER);
    ok = runUntil(a, [&]() { return a.game.phase == BJPhase::PlayerTurn; }, 3.0f);
    ck(ok, "second deal reaches PlayerTurn");
    runFor(a, 0.15f);
    tap(a, GLFW_KEY_S);
    ok = runUntil(a, [&]() { return a.game.phase == BJPhase::Settle; }, 5.0f);
    ck(ok && a.game.bankroll == 0 && a.game.lastNet == -10, "lost last $10 -> bankroll 0");
    ck(a.game.stats.losses == 1, "loss counted");
    runFor(a, 0.85f);
    tap(a, GLFW_KEY_ENTER);
    ck(a.game.phase == BJPhase::Betting, "next round starts");
    ck(a.game.bankroll == 90 && a.game.pendingBet == 10, "bailout +100 then prefilled lastBet 10");
    ck(anyToast(a, "BAILOUT"), "bailout toast shown");
    ck(!a.floats.empty(), "bailout float spawned");
    bool sawBailoutFloat = false;
    for (const FloatText& f : a.floats)
        if (f.s == "+$100") sawBailoutFloat = true;
    ck(sawBailoutFloat, "bailout +$100 float");
    runFor(a, 0.2f);
    tap(a, GLFW_KEY_C);
    ck(a.game.pendingBet == 0 && a.game.bankroll == 100, "cleared prefill leaves 100");
    runFor(a, 0.2f);

    // ---- help pauses table updates ----
    float phaseBefore = a.phaseT;
    tap(a, GLFW_KEY_F1);
    ck(a.showHelp, "F1 opens help");
    runFor(a, 0.4f);
    ck(a.showHelp && a.phaseT == phaseBefore, "help overlay pauses table timer");
    tap(a, GLFW_KEY_F1);
    ck(!a.showHelp, "F1 closes help");
    runFor(a, 0.1f);
    ck(a.phaseT > phaseBefore, "table timer resumes after help");

    // ---- HUD toggles ----
    bool music0 = a.save.music;
    tap(a, GLFW_KEY_M);
    ck(a.save.music != music0 && a.audio.musicWanted() == a.save.music, "M toggles music flag");
    tap(a, GLFW_KEY_M);
    ck(a.save.music == music0, "M toggles music back");
    bool sound0 = a.save.sound;
    click(a, 447, 8);
    ck(a.save.sound != sound0 && a.audio.muted() == !a.save.sound, "sound icon toggles mute");
    runFor(a, 0.1f);
    click(a, 447, 8);
    ck(a.save.sound == sound0, "sound icon toggles back");
    runFor(a, 0.1f);

    // ---- escape leaves betting table -> lobby ----
    tap(a, GLFW_KEY_ESCAPE);
    ok = runUntil(a, [&]() { return a.screen == Screen::Lobby && !a.busyTransition(); }, 2.5f);
    ck(ok, "Esc in Betting returns to lobby");
    runFor(a, 0.1f);
    ck(a.save.bankroll == 100, "leaving table synced bankroll");

    // ---- lobby card-back selection ----
    a.save.lifetimeWager = 2000;  // 200 comp -> 2 backs unlocked
    ck(a.save.unlockedBacks() == 2, "200 comp unlocks 2 backs");
    a.save.cardBack = 0;
    tap(a, GLFW_KEY_E);
    ck(a.save.cardBack == 1, "E cycles to Midnight Deco");
    tap(a, GLFW_KEY_3);
    ck(a.save.cardBack == 1, "locked back 3 cannot be selected");
    tap(a, GLFW_KEY_1);
    ck(a.save.cardBack == 0, "key 1 selects Crimson Classic");
    tap(a, GLFW_KEY_Q);
    ck(a.save.cardBack == 1, "Q wraps around to last unlocked back");
    tap(a, GLFW_KEY_1);
    ck(a.save.cardBack == 0, "key 1 selects first back again");
    // clicking the swatch cycles forward
    click(a, 330, 225);
    ck(a.save.cardBack == 1, "clicking card back swatch selects back 1");
    runFor(a, 0.35f);

    // ---- mouse: PLAY button on hero panel ----
    click(a, 74, 170);
    ok = runUntil(a, [&]() { return a.screen == Screen::Table && !a.busyTransition(); }, 2.5f);
    ck(ok && a.game.phase == BJPhase::Betting, "mouse click PLAY enters table");
    runFor(a, 0.1f);
    tap(a, GLFW_KEY_ESCAPE);
    ok = runUntil(a, [&]() { return a.screen == Screen::Lobby && !a.busyTransition(); }, 2.5f);
    ck(ok, "back to lobby again");

    // ---- lobby -> title -> quit ----
    tap(a, GLFW_KEY_ESCAPE);
    ok = runUntil(a, [&]() { return a.screen == Screen::Title && !a.busyTransition(); }, 2.5f);
    ck(ok, "Esc in lobby returns to title");
    runFor(a, 0.1f);
    tap(a, GLFW_KEY_ESCAPE);
    ck(a.quit, "Esc on title requests quit");

    std::printf("  flow: %d checks, %d failures -> %s\n", gChecks, gFails, gFails == 0 ? "PASS" : "FAIL");
    return gFails == 0 ? 0 : 1;
}
