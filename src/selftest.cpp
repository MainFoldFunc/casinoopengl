#include "selftest.h"

#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "core.h"
#include "game/blackjack.h"
#include "game/save.h"

namespace {

int gFails = 0;
int gChecks = 0;
const char* gCase = "";

void check(bool cond, const char* what) {
    ++gChecks;
    if (!cond) {
        ++gFails;
        std::printf("  [FAIL] %s: %s\n", gCase, what);
    }
}

void section(const char* name) {
    gCase = name;
    std::printf("- %s\n", name);
}

int cardId(int suit, int rank) { return makeCard(suit, rank).id; }

// Fresh game with rigged top-of-shoe (deal order: p1, d1, p2, d2, then subsequent draws).
void setup(BlackjackGame& g, std::initializer_list<int> top, int bankroll = 1000) {
    g.init(1, bankroll);
    g.shoe.reset(kDecks);
    g.shoe.pos = 0;
    int i = 0;
    for (int c : top) {
        if (i < (int)g.shoe.cards.size()) g.shoe.cards[i] = (uint8_t)c;
        ++i;
    }
    g.events.clear();
}

void finishDealer(BlackjackGame& g) {
    g.revealHole();
    int guard = 0;
    while (g.dealerNeedsDraw() && g.anyHandAlive() && guard++ < 32) g.dealerDraw();
    g.settle();
}

// Basic strategy (6 decks, S17, DAS, no surrender) -> 0 hit, 1 stand, 2 double, 3 split
int basicStrategy(const BlackjackGame& g) {
    const BJHand& h = g.hands[g.active];
    HandEval ev = evalHand(h.cards);
    int total = ev.total;
    int up = g.dealer[0].value();  // Ace = 11
    bool pair = h.cards.size() == 2 && h.cards[0].value() == h.cards[1].value() && g.canSplit();
    if (pair) {
        int r = h.cards[0].rank();
        switch (r) {
            case 0: return 3;  // A,A
            case 1: return (up >= 2 && up <= 7) ? 3 : 0;   // 2,2
            case 2: return (up >= 2 && up <= 7) ? 3 : 0;   // 3,3
            case 3: return (up == 5 || up == 6) ? 3 : 0;   // 4,4
            case 5: return (up >= 2 && up <= 6) ? 3 : 0;   // 6,6
            case 6: return (up >= 2 && up <= 7) ? 3 : 0;   // 7,7
            case 7: return 3;                              // 8,8
            case 8: return ((up >= 2 && up <= 6) || up == 8 || up == 9) ? 3 : 1;  // 9,9
            default: break;  // 10-value pair: never split, fall through as hard total
        }
        // 5,5 and 10s fall through with pair flag handled below
    }
    bool canD = g.canDouble();
    if (ev.soft) {
        if (total >= 19) return 1;
        if (total == 18) {
            if (up >= 3 && up <= 6 && canD) return 2;
            if (up >= 2 && up <= 6) return 1;
            if (up == 7 || up == 8) return 1;
            return 0;
        }
        if (total == 17) return (up >= 3 && up <= 6 && canD) ? 2 : 0;
        if (total >= 15) return (up >= 4 && up <= 6 && canD) ? 2 : 0;
        if (total >= 13) return (up >= 5 && up <= 6 && canD) ? 2 : 0;
        return 0;
    }
    if (total >= 17) return 1;
    if (total >= 13) return (up >= 2 && up <= 6) ? 1 : 0;
    if (total == 12) return (up >= 4 && up <= 6) ? 1 : 0;
    if (total == 11) return canD ? 2 : 0;
    if (total == 10) return (up <= 9 && canD) ? 2 : 0;
    if (total == 9) return (up >= 3 && up <= 6 && canD) ? 2 : 0;
    return 0;
}

void testEval() {
    section("hand evaluation");
    check(evalHand({}).total == 0, "empty hand 0");
    check(evalHand({makeCard(0, 0), makeCard(1, 4)}).total == 16, "A+5 = 16");
    check(evalHand({makeCard(0, 0), makeCard(1, 4)}).soft, "A+5 soft");
    auto e2 = evalHand({makeCard(0, 0), makeCard(1, 4), makeCard(2, 9)});
    check(e2.total == 16 && !e2.soft && !e2.blackjack, "A+5+10 = hard 16");
    auto e3 = evalHand({makeCard(0, 0), makeCard(1, 0)});
    check(e3.total == 12 && e3.soft, "A+A = soft 12");
    auto e4 = evalHand({makeCard(0, 0), makeCard(1, 0), makeCard(2, 0)});
    check(e4.total == 13 && e4.soft, "A+A+A = soft 13");
    auto e5 = evalHand({makeCard(0, 0), makeCard(1, 12)});
    check(e5.total == 21 && e5.blackjack && e5.soft, "A+K blackjack");
    auto e6 = evalHand({makeCard(0, 0), makeCard(1, 4), makeCard(2, 4)});
    check(e6.total == 21 && !e6.blackjack && e6.soft, "A+5+5 21 not natural");
    auto e7 = evalHand({makeCard(0, 12), makeCard(1, 11), makeCard(2, 4)});
    check(e7.total == 25 && !e7.blackjack, "K+Q+5 bust");
    auto e8 = evalHand({makeCard(0, 0), makeCard(1, 4), makeCard(2, 9)});
    check(e8.total == 16 && !e8.soft, "A+5+10 hard 16");
    auto e9 = evalHand({makeCard(0, 0), makeCard(1, 0), makeCard(2, 4), makeCard(3, 4)});
    check(e9.total == 12 && !e9.soft, "A+A+5+5 hard 12");
}

void testShoe() {
    section("shoe");
    Shoe s;
    s.reset(6);
    check((int)s.cards.size() == 312, "6 decks = 312 cards");
    int counts[52] = {0};
    for (uint8_t c : s.cards) counts[c]++;
    bool all6 = true;
    for (int i = 0; i < 52; ++i)
        if (counts[i] != 6) all6 = false;
    check(all6, "6 of each card id");
    s.draw();
    s.draw();
    check(s.remaining() == 310, "draw reduces remaining");
    s.pos = 312 - 78;
    check(!s.needsShuffle(), "exactly 25% remaining does not shuffle");
    s.pos = 312 - 77;
    check(s.needsShuffle(), "below 25% remaining triggers shuffle");
    Rng rng(7);
    s.shuffle(rng);
    check(s.pos == 0 && s.remaining() == 312, "shuffle resets shoe");
    bool differs = false;
    for (int i = 0; i < 52; ++i)
        if (s.cards[i] != (uint8_t)i) differs = true;
    check(differs, "shuffle changes order");
    int counts2[52] = {0};
    for (uint8_t c : s.cards) counts2[c]++;
    bool all6b = true;
    for (int i = 0; i < 52; ++i)
        if (counts2[i] != 6) all6b = false;
    check(all6b, "shuffle preserves composition");
}

void testBetting() {
    section("betting limits & bankroll");
    BlackjackGame g;
    g.init(1, 100);
    g.events.clear();
    check(!g.canDeal(), "cannot deal with no bet");
    check(!g.addBet(0), "reject zero bet");
    check(!g.addBet(-5), "reject negative bet");
    check(!g.addBet(101), "reject bet above bankroll");
    check(g.addBet(40) && g.bankroll == 60 && g.pendingBet == 40, "addBet deducts bankroll");
    check(g.canDeal(), "can deal with bet");
    check(!g.addBet(61), "reject bet above remaining bankroll");
    check(!g.addBet(1961), "reject bet pushing past max");
    g.clearBet();
    check(g.bankroll == 100 && g.pendingBet == 0, "clearBet refunds");
    g.bankroll = 5000;
    check(g.addBet(2000) && g.pendingBet == 2000, "max bet 2000 allowed");
    check(!g.addBet(1), "one past max rejected");
    g.clearBet();
    check(g.bankroll == 5000, "refund after max");
    check(!g.rebet(), "rebet without lastBet fails");
    // lastBet flow
    setup(g, {cardId(0, 9), cardId(1, 8), cardId(2, 9), cardId(3, 8), cardId(0, 1)});  // 10+10=20 vs 9+9=18
    // note: cards chosen: p1 10s, d1 10h? actually dealer up 10; fine
    g.bankroll = 100;
    check(g.addBet(30), "bet 30");
    g.deal();
    g.afterDeal();
    g.stand();
    finishDealer(g);
    check(g.lastBet == 30, "lastBet stored");
    g.startNextRound();
    check(g.pendingBet == 30 && g.bankroll == 100 + (g.lastNet) - 30, "startNextRound prefills lastBet when affordable");
    g.clearBet();
    g.lastBet = 500;
    g.bankroll = 100;
    g.startNextRound();
    check(g.pendingBet == 0 && g.bankroll == 100, "no prefill when unaffordable");
}

void testNaturals() {
    section("naturals & 3:2 payout");
    BlackjackGame g;
    // bet 5 natural, dealer 16 -> draws 10 -> bust 26
    setup(g, {cardId(0, 0), cardId(3, 8), cardId(1, 12), cardId(2, 6), cardId(2, 9)}, 100);
    check(g.addBet(5), "bet 5");
    g.deal();
    check(g.afterDeal() == BJPhase::DealerTurn, "player natural -> dealer turn");
    g.revealHole();
    check(g.dealerNeedsDraw(), "dealer 16 draws");
    g.dealerDraw();
    check(g.dealerTotal() == 26, "dealer busts with 10");
    g.settle();
    check(g.bankroll == 108, "bet 5 natural pays 8 profit (3:2)");
    check(g.lastNet == 8, "lastNet 8");
    check(g.hands[0].payout == 13 && g.hands[0].outcome == 1, "payout 13 outcome win");
    check(g.stats.blackjacks == 1 && g.stats.wins == 1 && g.stats.hands == 1, "stats natural");
    check(g.stats.lifetimeWager == 5, "lifetime wager");

    // rounding table, bet odd amounts
    const int bets[] = {1, 2, 3, 5, 7, 25};
    const int profits[] = {2, 3, 5, 8, 11, 38};
    for (int i = 0; i < 6; ++i) {
        setup(g, {cardId(0, 0), cardId(3, 8), cardId(1, 12), cardId(2, 6), cardId(2, 9)}, 100);
        int b = bets[i];
        g.addBet(b);
        g.deal();
        g.afterDeal();
        finishDealer(g);
        check(g.lastNet == profits[i], "3:2 profit rounded in player's favour");
        check(g.bankroll == 100 + profits[i], "bankroll after natural");
    }

    // natural vs dealer natural -> push 3:2 void
    setup(g, {cardId(0, 0), cardId(1, 0), cardId(0, 12), cardId(2, 11)}, 100);
    g.addBet(10);
    g.deal();
    check(g.afterDeal() == BJPhase::DealerTurn, "both natural -> dealer turn");
    finishDealer(g);
    check(g.hands[0].outcome == 0 && g.hands[0].payout == 10, "natural vs natural pushes");
    check(g.bankroll == 100, "bankroll unchanged on natural push");
    check(g.stats.blackjacks == 0 && g.stats.pushes == 1, "pushed natural not counted as blackjack win");

    // dealer natural beats player 20
    setup(g, {cardId(0, 12), cardId(1, 0), cardId(2, 11), cardId(3, 11)}, 100);
    g.addBet(10);
    g.deal();
    check(g.afterDeal() == BJPhase::DealerTurn, "dealer natural -> dealer turn");
    finishDealer(g);
    check(g.hands[0].outcome == -1 && g.hands[0].payout == 0, "dealer natural wins vs 20");
    check(g.bankroll == 90, "bankroll after dealer natural");
}

void testDealerRules() {
    section("dealer stands on all 17");
    BlackjackGame g;
    // dealer 10+7 = 17, player 20
    setup(g, {cardId(0, 12), cardId(1, 9), cardId(1, 11), cardId(2, 6)}, 100);
    g.addBet(10);
    g.deal();
    check(g.afterDeal() == BJPhase::PlayerTurn, "20 vs 9 -> player turn");
    check(g.canStand() && g.canHit(), "actions: hit/stand available");
    check(g.canDouble(), "double allowed on first two cards with funds");
    g.stand();
    check(g.phase == BJPhase::DealerTurn, "stand -> dealer turn");
    check(g.dealerTotal() == 17 && !g.dealerNeedsDraw(), "dealer stands on 17");
    g.revealHole();
    g.settle();
    check(g.hands[0].outcome == 1 && g.bankroll == 110, "20 beats 17");
    check(g.dealer.size() == 2, "dealer drew no extra card on 17");

    // dealer soft 17 stands (A+6)
    setup(g, {cardId(0, 8), cardId(1, 0), cardId(1, 8), cardId(2, 5)}, 100);  // player 9+9=18, dealer A+6
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(g.dealerTotal() == 17 && !g.dealerNeedsDraw(), "dealer stands on soft 17");
    g.stand();
    g.revealHole();
    g.settle();
    check(g.hands[0].outcome == 1, "18 beats soft 17");

    // dealer 16 draws to 18 -> push vs 18
    setup(g, {cardId(0, 9), cardId(1, 9), cardId(1, 7), cardId(2, 5), cardId(3, 1)}, 100);  // p 10+8=18, d 10+6=16, draws 2 -> 18
    g.addBet(10);
    g.deal();
    g.afterDeal();
    g.stand();
    g.revealHole();
    check(g.dealerNeedsDraw(), "dealer 16 draws");
    g.dealerDraw();
    check(g.dealerTotal() == 18, "dealer 16+2=18");
    g.settle();
    check(g.hands[0].outcome == 0 && g.bankroll == 100, "18 vs 18 push");

    // player bust loses even though dealer would bust
    setup(g, {cardId(0, 9), cardId(1, 9), cardId(1, 5), cardId(2, 5), cardId(3, 9)}, 100);  // p 10+6=16 hits 10 -> 26; dealer 10+6=16
    g.addBet(10);
    g.deal();
    g.afterDeal();
    g.hit();
    check(g.hands[0].busted(), "player busts on 26");
    check(g.phase == BJPhase::DealerTurn, "bust advances to dealer turn");
    g.revealHole();
    check(g.dealerNeedsDraw(), "dealer would draw");
    check(!g.anyHandAlive(), "no alive hand");
    g.settle();
    check(g.hands[0].outcome == -1 && g.bankroll == 90, "bust loses even if dealer stands low");
}

void testDouble() {
    section("double down");
    BlackjackGame g;
    // p 5+6=11, d 9+7=16, double card 10 -> 21; dealer draws 10 -> 26
    setup(g, {cardId(0, 4), cardId(2, 8), cardId(1, 5), cardId(3, 6), cardId(0, 9), cardId(3, 9)}, 100);
    check(g.addBet(10), "bet 10");
    g.deal();
    check(g.afterDeal() == BJPhase::PlayerTurn, "player turn");
    check(g.canDouble(), "double allowed");
    check(g.doubleDown(), "doubleDown succeeds");
    check(g.bankroll == 80, "double deducts another bet");
    check(g.hands[0].bet == 20 && g.hands[0].doubled && g.hands[0].stood, "bet doubled, auto stood");
    check(g.hands[0].cards.size() == 3 && g.activeTotal() == 21, "one card dealt, total 21");
    check(g.stats.lifetimeWager == 20, "double wager counted");
    check(g.phase == BJPhase::DealerTurn, "double ends player turn");
    g.revealHole();
    g.dealerDraw();
    check(g.dealerTotal() == 26, "dealer busts");
    g.settle();
    check(g.hands[0].outcome == 1 && g.hands[0].net == 20 && g.bankroll == 120, "double win pays 2x");
    check(g.stats.wins == 1 && g.stats.hands == 1, "double stats");

    // cannot double with 3+ cards
    setup(g, {cardId(0, 3), cardId(2, 8), cardId(1, 3), cardId(3, 6), cardId(0, 1)}, 100);  // p 4+4=8 hits 2 -> 10
    g.addBet(10);
    g.deal();
    g.afterDeal();
    g.hit();
    check(!g.canDouble(), "no double after hit");
    check(!g.doubleDown(), "doubleDown rejected with 3 cards");

    // cannot double without funds
    setup(g, {cardId(0, 4), cardId(2, 8), cardId(1, 5), cardId(3, 6)}, 15);
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(g.bankroll == 5 && !g.canDouble(), "no double when bankroll < bet");

    // cannot double on split aces (auto stood)
    setup(g, {cardId(0, 0), cardId(2, 8), cardId(1, 0), cardId(3, 6), cardId(2, 4), cardId(3, 9)}, 200);
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(g.split(), "split aces");
    check(!g.canDouble(), "no double on split aces");
}

void testSplit() {
    section("splitting");
    BlackjackGame g;
    // 8,8 vs dealer 9+7=16; next 3 (hand0=11), 10 (hand1=18); dealer draws 10 -> bust
    setup(g, {cardId(0, 7), cardId(3, 8), cardId(1, 7), cardId(2, 6), cardId(2, 2), cardId(3, 9), cardId(0, 9)}, 200);
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(g.canSplit(), "pair splittable");
    check(g.split(), "split succeeds");
    check(g.hands.size() == 2 && g.active == 0, "two hands, active 0");
    check(g.bankroll == 180 && g.hands[0].bet == 10 && g.hands[1].bet == 10, "split deducts second bet");
    check(g.hands[0].total() == 11 && g.hands[1].total() == 18, "cards split correctly + one each");
    check(g.stats.lifetimeWager == 20, "split wager counted");
    check(g.phase == BJPhase::PlayerTurn, "still player turn");
    // DAS allowed
    check(g.canDouble(), "double after split allowed");
    g.stand();  // hand0 11
    check(g.active == 1, "advanced to hand 1");
    g.stand();  // hand1 18
    check(g.phase == BJPhase::DealerTurn, "both hands done -> dealer");
    g.revealHole();
    g.dealerDraw();
    g.settle();
    check(g.hands[0].outcome == 1 && g.hands[1].outcome == 1, "both split hands win vs dealer bust");
    check(g.bankroll == 220 && g.lastNet == 20, "split both win +20 net");
    check(g.stats.hands == 2 && g.stats.wins == 2, "split stats count hands");

    // split 10-value mixed ranks K + Q allowed; 4 hands max
    setup(g, {cardId(0, 12), cardId(1, 8), cardId(1, 11), cardId(2, 6)}, 200);  // K + Q
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(g.canSplit(), "K+Q (both 10) splittable");

    // split chain to 4 hands, cannot split a 5th time
    setup(g, {cardId(0, 7), cardId(3, 8), cardId(1, 7), cardId(2, 6),   // 8s vs 9+7
              cardId(2, 7), cardId(3, 7),                                // split1: 8c, 8d -> hands 0,1 pairs, hand2 old? (old empty)
              cardId(2, 2), cardId(2, 3),                                // split2: 3c, 4c
              cardId(2, 4), cardId(2, 5),                                // split3: 5c, 6c
              cardId(0, 9)},                                             // dealer draw 10 -> 26
             200);
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(g.split(), "split #1");
    // hands: [8s,8c] active 0, [8h,8d] (was moved 8h? actually moved p2=8h with new 8d -> [8h,8d]), old hand? no
    check(g.hands.size() == 2, "2 hands after first split");
    check(g.canSplit(), "active hand pair 8s+8c can split again");
    check(g.split(), "split #2");
    check(g.hands.size() == 3, "3 hands");
    g.stand();  // hand0
    g.stand();  // hand1
    check(g.active == 2, "active hand 2");
    check(g.canSplit(), "hand2 [8h,8d] pair splittable");
    check(g.split(), "split #3 -> 4 hands");
    check(g.hands.size() == 4, "4 hands max");
    check(!g.canSplit(), "cannot split beyond 4 hands");
    // finish all hands
    int guard = 0;
    while (g.phase == BJPhase::PlayerTurn && guard++ < 8) g.stand();
    check(g.phase == BJPhase::DealerTurn, "all 4 hands done -> dealer turn");
    g.revealHole();
    check(g.dealerNeedsDraw(), "dealer 16 needs draw");
    g.dealerDraw();
    check(g.dealerTotal() == 26, "dealer busts");
    g.settle();
    check(g.stats.hands == 4 && g.stats.wins == 4, "all four hands win vs dealer bust");
    check(g.lastNet == 40, "net +40 on four hands");

    // split aces: one card each, auto-stand, 21 not natural -> 1:1
    setup(g, {cardId(0, 0), cardId(2, 8), cardId(1, 0), cardId(3, 6), cardId(2, 4), cardId(3, 12), cardId(0, 9)}, 200);
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(g.split(), "split aces");
    check(g.hands.size() == 2, "2 aces hands");
    check(g.hands[0].splitAces && g.hands[1].splitAces, "splitAces flags");
    check(g.hands[0].cards.size() == 2 && g.hands[1].cards.size() == 2, "one extra card each");
    check(g.hands[0].total() == 16 && g.hands[1].total() == 21, "ace hands 16 and 21");
    check(g.phase == BJPhase::DealerTurn, "split aces auto-stand");
    check(g.hands[1].natural() == false, "split 21 is not natural");
    g.revealHole();
    g.dealerDraw();
    check(g.dealerTotal() == 26, "dealer busts");
    g.settle();
    check(g.hands[0].outcome == 1 && g.hands[1].outcome == 1, "both ace hands win");
    check(g.hands[1].payout == 20 && g.hands[1].net == 10, "split 21 pays even money");
    check(g.stats.blackjacks == 0, "no blackjack count for split 21");

    // split 21 auto-stand after non-ace split and advance to next hand
    setup(g, {cardId(0, 12), cardId(2, 8), cardId(1, 11), cardId(3, 6), cardId(0, 0), cardId(3, 8), cardId(3, 9)}, 200);
    // K + Q vs 9+7; split gives hand0 [K, A] = 21, hand1 [Q, 9] = 19
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(g.split(), "split K+Q");
    check(g.hands[0].total() == 21 && g.hands[0].stood, "split 21 auto-stood");
    check(!g.hands[0].natural(), "split 21 non-natural");
    check(g.active == 1 && g.phase == BJPhase::PlayerTurn, "auto-advance to hand 1");
    g.stand();
    check(g.phase == BJPhase::DealerTurn, "dealer turn");
    g.revealHole();
    g.dealerDraw();
    g.settle();
    check(g.hands[0].outcome == 1 && g.hands[0].payout == 20, "split 21 pays 1:1");
    check(g.stats.blackjacks == 0, "split 21 not counted as blackjack");

    // mixed outcomes: hand0 18 push, hand1 17 loses vs dealer 18
    setup(g, {cardId(0, 7), cardId(1, 9), cardId(1, 7), cardId(3, 7), cardId(2, 9), cardId(3, 8)}, 200);
    // 8s vs 10+8=18; split cards: 10c -> hand0 18, 9d -> hand1 17
    g.addBet(10);
    g.deal();
    g.afterDeal();
    g.split();
    g.stand();
    g.stand();
    g.revealHole();
    check(!g.dealerNeedsDraw(), "dealer stands 18");
    g.settle();
    check(g.hands[0].outcome == 0 && g.hands[1].outcome == -1, "push + loss split");
    check(g.lastNet == -10 && g.bankroll == 190, "net -10");
    check(g.stats.pushes == 1 && g.stats.losses == 1 && g.stats.hands == 2, "split mixed stats");

    // split when insufficient funds
    setup(g, {cardId(0, 7), cardId(1, 9), cardId(1, 7), cardId(3, 7)}, 10);
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(!g.canSplit() && !g.split(), "no split without funds");
}

void testAutoStand() {
    section("auto-stand on 21 after hit");
    BlackjackGame g;
    // p 10+6=16 hits 5 -> 21, dealer 10+7=17
    setup(g, {cardId(0, 9), cardId(1, 9), cardId(1, 5), cardId(2, 6), cardId(2, 4)}, 100);
    g.addBet(10);
    g.deal();
    g.afterDeal();
    check(g.hit(), "hit 16 -> 21");
    check(g.hands[0].total() == 21 && g.hands[0].stood, "21 auto-stood");
    check(g.phase == BJPhase::DealerTurn, "auto-stand advances to dealer");
    g.revealHole();
    g.settle();
    check(g.hands[0].outcome == 1 && g.lastNet == 10, "three-card 21 wins even money");
    check(g.stats.blackjacks == 0, "three-card 21 not blackjack");

    // split hand receiving 21 is handled (covered in split tests); hit on 20 -> canHit false
    check(!g.canHit(), "turn over");
}

void testBailout() {
    section("bailout & next round");
    BlackjackGame g;
    // player 16 loses 10 vs dealer 10+8=18 -> bankroll 0
    setup(g, {cardId(0, 9), cardId(1, 9), cardId(1, 5), cardId(3, 7)}, 10);
    g.addBet(10);
    g.deal();
    g.afterDeal();
    g.stand();
    finishDealer(g);
    check(g.bankroll == 0 && g.lastNet == -10, "busted bankroll");
    g.startNextRound();
    check(g.bankroll == 90 && g.pendingBet == 10, "bailout +100 then prefill lastBet 10");
    bool sawBailout = false;
    for (const BJEvent& ev : g.events)
        if (ev.type == EvType::Bailout && ev.value == kBailoutAmount) sawBailout = true;
    check(sawBailout, "bailout event emitted");
    check(g.phase == BJPhase::Betting, "phase Betting after startNextRound");
    g.events.clear();
    g.clearBet();
    check(g.bankroll == 100, "clearBet returns prefill");

    g.lastBet = 250;
    g.bankroll = 0;
    g.events.clear();
    g.startNextRound();
    check(g.bankroll == 100 && g.pendingBet == 0, "no prefill when lastBet > bailout");
    check(g.events.size() == 1 && g.events[0].type == EvType::Bailout, "bailout event alone");
}

void testShuffleEvent() {
    section("shoe shuffle event");
    BlackjackGame g;
    g.init(99, 500);
    g.shoe.pos = (int)g.shoe.cards.size() - 40;
    g.events.clear();
    g.addBet(10);
    g.deal();
    check(!g.events.empty() && g.events[0].type == EvType::Shuffle, "shuffle event first");
    check(g.hands.size() == 1 && g.hands[0].cards.size() == 2, "cards dealt after shuffle");
    check(g.dealer.size() == 2, "dealer two cards");
}

void testSave() {
    section("save & progression");
    SaveData s;
    check(s.bankroll == 500 && s.comp() == 0 && s.unlockedBacks() == 1 && s.tier() == 0, "defaults");
    check(s.nextThreshold() == 150 && s.nextBackIndex() == 1, "first next threshold");
    s.lifetimeWager = 1499;
    check(s.comp() == 149 && s.unlockedBacks() == 1 && !s.backUnlocked(1), "149 comp locked");
    s.lifetimeWager = 1500;
    check(s.comp() == 150 && s.unlockedBacks() == 2 && s.backUnlocked(1) && !s.backUnlocked(2), "150 unlocks Midnight");
    check(s.tier() == 1 && s.nextThreshold() == 500 && s.nextBackIndex() == 2, "Midnight tier");
    s.lifetimeWager = 5000;
    check(s.comp() == 500 && s.unlockedBacks() == 3 && s.tier() == 2, "500 unlocks Jade");
    s.lifetimeWager = 12000;
    check(s.comp() == 1200 && s.unlockedBacks() == 4 && s.tier() == 3, "1200 unlocks Obsidian");
    check(s.nextThreshold() == -1 && s.nextBackIndex() == -1, "all unlocked");

    // round-trip via temp XDG dir
    const char* oldXdg = std::getenv("XDG_DATA_HOME");
    std::string oldVal = oldXdg ? oldXdg : "";
    std::string tmp = "/tmp/velvet-palms-selftest-" + std::to_string((long)getpid());
    setenv("XDG_DATA_HOME", tmp.c_str(), 1);
    {
        SaveData a;
        a.bankroll = 1234;
        a.lifetimeWager = 6789;
        a.cardBack = 2;
        a.bestWin = 321;
        a.hands = 44;
        a.wins = 20;
        a.losses = 18;
        a.pushes = 6;
        a.blackjacks = 3;
        a.music = false;
        a.sound = false;
        a.save();
        SaveData b;
        check(b.load(), "load returns true");
        check(b.bankroll == 1234 && b.lifetimeWager == 6789 && b.cardBack == 2, "roundtrip core fields");
        check(b.bestWin == 321 && b.hands == 44 && b.wins == 20 && b.losses == 18 && b.pushes == 6 &&
                  b.blackjacks == 3,
              "roundtrip stats");
        check(b.music == false && b.sound == false, "roundtrip settings");
        check(b.comp() == 678 && b.unlockedBacks() == 3, "roundtrip comp");
        // invalid cardBack clamps to unlocked
        SaveData c;
        c.bankroll = 10;
        c.cardBack = 3;
        c.save();
        SaveData d;
        d.load();
        check(d.cardBack == 0, "locked cardBack reset on load");
    }
    std::error_code ec;
    std::filesystem::remove_all(tmp, ec);
    if (oldXdg) setenv("XDG_DATA_HOME", oldVal.c_str(), 1);
    else unsetenv("XDG_DATA_HOME");
}

void testMonteCarlo(uint32_t seed) {
    section("monte carlo (20,000 auto-played rounds)");
    BlackjackGame g;
    const int kRounds = 20000;
    const int kBet = 10;
    g.init(seed ? seed : 20261229u, 100000);

    long long totalNet = 0;
    long long totalWager = 0;
    long long bailouts = 0;
    long long handsPlayed = 0, wins = 0, losses = 0, pushes = 0, blackjacks = 0;
    long long splits = 0, doubles = 0, fourHands = 0, dealerBusts = 0;
    int initialBank = g.bankroll;

    for (int round = 0; round < kRounds; ++round) {
        if (gFails > 40) break;
        // startNextRound was already called (or initial state)
        if (g.phase != BJPhase::Betting) {
            check(false, "round does not start in Betting");
            break;
        }
        // bankroll owned by player including the pending bet
        long long owned = (long long)g.bankroll + g.pendingBet;
        if (g.pendingBet == 0) {
            if (!g.addBet(kBet)) {
                check(false, "auto bet failed");
                break;
            }
        }
        check((long long)g.bankroll + g.pendingBet == owned, "betting conserves chips");
        int localHandsAtStart = (int)g.stats.hands;
        int localWinsStart = (int)g.stats.wins;
        int localLossStart = (int)g.stats.losses;
        int localPushStart = (int)g.stats.pushes;
        int localBjStart = (int)g.stats.blackjacks;
        long long localWagerStart = g.stats.lifetimeWager;
        int roundDoubles = 0;

        g.events.clear();
        g.deal();
        g.afterDeal();
        g.events.clear();

        int guard = 0;
        while (g.phase == BJPhase::PlayerTurn && guard++ < 64) {
            int act = basicStrategy(g);
            bool ok = false;
            if (act == 0) ok = g.hit();
            else if (act == 1) ok = g.stand();
            else if (act == 2) ok = g.doubleDown();
            else ok = g.split();
            if (!ok) {
                // fall back to a legal action
                if (g.canStand()) ok = g.stand();
                else if (g.canHit()) ok = g.hit();
                else {
                    check(false, "no legal action available");
                    break;
                }
            }
            if (act == 2 && ok) roundDoubles++;
            g.events.clear();
        }
        check(g.phase == BJPhase::DealerTurn || g.phase == BJPhase::Settle, "player loop ends in dealer/settle");

        int dealerBefore = (int)g.dealer.size();
        if (g.phase == BJPhase::DealerTurn) {
            g.revealHole();
            g.events.clear();
            int dguard = 0;
            while (g.dealerNeedsDraw() && g.anyHandAlive() && dguard++ < 32) {
                g.dealerDraw();
                g.events.clear();
            }
            g.settle();
        } else if (g.phase != BJPhase::Settle) {
            check(false, "unexpected phase before settle");
        }
        g.events.clear();
        (void)dealerBefore;

        // ---- invariants after settle ----
        if (g.hands.empty() || g.hands.size() > (size_t)kMaxHands) {
            check(false, "hand count in 1..4");
            break;
        }
        if (g.hands.size() == 4) fourHands++;
        if (g.hands.size() > 1) splits += (int)g.hands.size() - 1;
        doubles += roundDoubles;
        long long staked = 0, paid = 0;
        bool anyAlive = false;
        HandEval de = evalHand(g.dealer);
        bool dealerBJ = g.dealer.size() == 2 && de.total == 21;
        if (de.total > 21) dealerBusts++;
        for (const BJHand& h : g.hands) {
            staked += h.bet;
            paid += h.payout;
            HandEval pe = evalHand(h.cards);
            if (pe.total <= 21) anyAlive = true;
            bool nat = h.natural();
            int expPay = 0, expOut = 0;
            if (pe.total > 21) {
                expPay = 0;
                expOut = -1;
            } else if (nat) {
                if (dealerBJ) {
                    expPay = h.bet;
                    expOut = 0;
                } else {
                    expPay = h.bet + (h.bet * 3 + 1) / 2;
                    expOut = 1;
                }
            } else if (dealerBJ) {
                expPay = 0;
                expOut = -1;
            } else if (de.total > 21 || pe.total > de.total) {
                expPay = h.bet * 2;
                expOut = 1;
            } else if (pe.total == de.total) {
                expPay = h.bet;
                expOut = 0;
            } else {
                expPay = 0;
                expOut = -1;
            }
            if (h.payout != expPay || h.outcome != expOut || h.net != expPay - h.bet) {
                check(false, "hand payout/outcome/net matches rules");
                break;
            }
            if (h.outcome > 0) wins++;
            else if (h.outcome < 0) losses++;
            else pushes++;
            if (h.outcome > 0 && nat) blackjacks++;
            handsPlayed++;
        }
        if ((long long)g.bankroll != owned - staked + paid) check(false, "bankroll conserved over round");
        if (g.bankroll < 0) check(false, "bankroll never negative");
        if (!g.dealerRevealed) check(false, "dealer revealed at settle");
        if (anyAlive && de.total < 17) check(false, "dealer stands on 17+ when a hand is alive");
        if (g.hands.size() > 1) {
            for (const BJHand& h : g.hands)
                if (!h.fromSplit) check(false, "multi-hand hands marked fromSplit");
        }
        if ((int)g.stats.hands - localHandsAtStart != (int)g.hands.size()) check(false, "stats.hands increments");
        int rw = 0, rl = 0, rp = 0, rbj = 0;
        for (const BJHand& h : g.hands) {
            if (h.outcome > 0) {
                rw++;
                if (h.natural()) rbj++;
            } else if (h.outcome < 0) rl++;
            else rp++;
        }
        if ((int)g.stats.wins - localWinsStart != rw) check(false, "stats.wins delta");
        if ((int)g.stats.losses - localLossStart != rl) check(false, "stats.losses delta");
        if ((int)g.stats.pushes - localPushStart != rp) check(false, "stats.pushes delta");
        if ((int)g.stats.blackjacks - localBjStart != rbj) check(false, "stats.blackjacks delta");
        if (g.stats.lifetimeWager - localWagerStart != staked) check(false, "lifetimeWager tracks staked");
        if (g.lastNet != (int)(paid - staked)) check(false, "lastNet = paid - staked");
        if (g.stats.bestWin < 0) check(false, "bestWin non-negative");

        totalWager += staked;
        totalNet += (long long)g.lastNet;

        // next round; track bailout
        g.startNextRound();
        bool bailed = false;
        for (const BJEvent& ev : g.events)
            if (ev.type == EvType::Bailout) bailed = true;
        if (bailed) {
            bailouts++;
            if (g.pendingBet + g.bankroll != kBailoutAmount) {
                // after prefilling lastBet, owned = 100; check bailout was 100 on empty bankroll
                check(g.bankroll + g.pendingBet == kBailoutAmount, "bailout leaves 100 owned");
            }
        }
        g.events.clear();
    }

    long long st = g.stats.hands, sw = g.stats.wins, sl = g.stats.losses, sp = g.stats.pushes, sb = g.stats.blackjacks;
    check(st == handsPlayed, "total hands match");
    check(sw == wins && sl == losses && sp == pushes, "total W/L/P match");
    check(st == sw + sl + sp, "hands = W + L + P");
    check(sb == blackjacks, "total blackjacks match");
    check(g.stats.lifetimeWager == totalWager, "lifetime wager total match");
    check(splits > 100 && doubles > 100 && blackjacks > 100, "strategy exercised splits/doubles/naturals");
    check(fourHands > 0, "reached 4-hand splits at least once");
    check(dealerBusts > 100, "dealer busts observed");

    double houseEdge = totalWager > 0 ? -(double)totalNet / (double)totalWager * 100.0 : 0.0;
    std::printf("  simulation: %d rounds, %lld hands, %lld wager, net %+lld, bailouts %lld\n", kRounds, handsPlayed,
                totalWager, totalNet, bailouts);
    std::printf("  results: W %lld / L %lld / P %lld, naturals %lld, splits %lld, doubles %lld, 4-hand rounds %lld\n",
                wins, losses, pushes, blackjacks, splits, doubles, fourHands);
    std::printf("  measured house edge: %+.2f%% (start bank %d, end bank %d)\n", houseEdge, initialBank, g.bankroll);
    // Sanity band: a 20k x $10 sample with basic strategy should be nowhere near a 10% edge.
    check(houseEdge > -5.0 && houseEdge < 6.0, "house edge within sane band");
}

}  // namespace

int runSelfTest(uint32_t seed) {
    gFails = 0;
    gChecks = 0;
    std::printf("VELVET PALMS self-test (seed %u)\n", seed);
    testEval();
    testShoe();
    testBetting();
    testNaturals();
    testDealerRules();
    testDouble();
    testSplit();
    testAutoStand();
    testBailout();
    testShuffleEvent();
    testSave();
    testMonteCarlo(seed);
    std::printf("\n%d checks, %d failures -> %s\n", gChecks, gFails, gFails == 0 ? "ALL PASS" : "FAILED");
    return gFails == 0 ? 0 : 1;
}
