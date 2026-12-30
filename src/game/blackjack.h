// Pure blackjack rules engine (no rendering / audio dependencies) so it can be
// unit-tested and Monte-Carlo simulated via `--selftest`.
#pragma once

#include <vector>

#include "../core.h"
#include "cards.h"

static constexpr int kMinBet = 1;
static constexpr int kMaxBet = 2000;
static constexpr int kMaxHands = 4;
static constexpr int kBailoutAmount = 100;
static constexpr int kStartBankroll = 500;

enum class BJPhase { Betting, Dealing, PlayerTurn, DealerTurn, Settle };

struct BJHand {
    std::vector<Card> cards;
    int bet = 0;
    bool stood = false;
    bool doubled = false;
    bool fromSplit = false;
    bool splitAces = false;
    bool resolved = false;
    int outcome = 0;  // +1 win, 0 push, -1 loss
    int payout = 0;   // chips returned to bankroll
    int net = 0;      // payout - bet

    int total() const { return evalHand(cards).total; }
    bool busted() const { return total() > 21; }
    bool natural() const { return !fromSplit && cards.size() == 2 && evalHand(cards).total == 21; }
};

struct GameStats {
    long long hands = 0;
    long long wins = 0;
    long long losses = 0;
    long long pushes = 0;
    long long blackjacks = 0;
    long long bestWin = 0;       // biggest single-round net profit
    long long lifetimeWager = 0; // total chips staked (drives comp points)
};

enum class EvType : uint8_t { DealCard, SplitHand, HoleReveal, Doubled, Shuffle, Bailout, Settle };

struct BJEvent {
    EvType type = EvType::DealCard;
    int hand = -1;  // 0..3 player hand, -1 dealer, -2 none
    Card card{};
    bool faceUp = true;
    int value = 0;
};

class BlackjackGame {
public:
    int bankroll = kStartBankroll;
    GameStats stats;
    BJPhase phase = BJPhase::Betting;
    int pendingBet = 0;
    int lastBet = 0;
    std::vector<BJHand> hands;
    int active = 0;
    std::vector<Card> dealer;
    bool dealerRevealed = false;
    Shoe shoe;
    Rng rng;
    std::vector<BJEvent> events;
    int rounds = 0;
    int lastNet = 0;

    void init(uint32_t seed = 12345, int startBankroll = kStartBankroll);

    // --- betting phase ---
    bool addBet(int amount);
    void clearBet();
    bool rebet();
    bool canDeal() const { return phase == BJPhase::Betting && pendingBet >= kMinBet; }

    // --- round flow ---
    void deal();
    BJPhase afterDeal();

    // --- player actions (return true if the action was legal & applied) ---
    bool canHit() const;
    bool canStand() const;
    bool canDouble() const;
    bool canSplit() const;
    bool hit();
    bool stand();
    bool doubleDown();
    bool split();

    // --- dealer ---
    bool dealerNeedsDraw() const { return evalHand(dealer).total < 17; }
    bool anyHandAlive() const;
    Card dealerDraw();
    void revealHole();
    void settle();

    // Clears the table, applies bailout if broke, prefills lastBet when affordable.
    void startNextRound();

    int activeTotal() const { return evalHand(hands[active].cards).total; }
    int dealerTotal() const { return evalHand(dealer).total; }
    int totalStaked() const;

private:
    void emit(EvType t, int hand = -2, Card c = Card{}, bool faceUp = true, int value = 0) {
        events.push_back(BJEvent{t, hand, c, faceUp, value});
    }
    void advanceHand();
    void beginDealer();
};
