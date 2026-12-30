#include "blackjack.h"

void BlackjackGame::init(uint32_t seed, int startBankroll) {
    rng = Rng(seed ? seed : 1);
    bankroll = startBankroll;
    stats = GameStats{};
    phase = BJPhase::Betting;
    pendingBet = 0;
    lastBet = 0;
    hands.clear();
    dealer.clear();
    active = 0;
    dealerRevealed = false;
    events.clear();
    rounds = 0;
    lastNet = 0;
    shoe.reset(kDecks);
    shoe.shuffle(rng);
    startNextRound();
    events.clear();
}

int BlackjackGame::totalStaked() const {
    int s = 0;
    for (const auto& h : hands) s += h.bet;
    return s;
}

bool BlackjackGame::addBet(int amount) {
    if (phase != BJPhase::Betting) return false;
    if (amount <= 0 || bankroll < amount) return false;
    if (pendingBet + amount > kMaxBet) return false;
    bankroll -= amount;
    pendingBet += amount;
    return true;
}

void BlackjackGame::clearBet() {
    if (phase != BJPhase::Betting) return;
    bankroll += pendingBet;
    pendingBet = 0;
}

bool BlackjackGame::rebet() {
    if (phase != BJPhase::Betting || lastBet <= 0) return false;
    if (lastBet > kMaxBet) return false;
    if (bankroll + pendingBet < lastBet) return false;
    clearBet();
    return addBet(lastBet);
}

void BlackjackGame::deal() {
    if (!canDeal()) return;
    if (shoe.needsShuffle()) {
        shoe.shuffle(rng);
        emit(EvType::Shuffle, -2, Card{}, true, shoe.remaining());
    }
    hands.clear();
    dealer.clear();
    active = 0;
    dealerRevealed = false;
    rounds++;

    BJHand h;
    h.bet = pendingBet;
    lastBet = pendingBet;
    stats.lifetimeWager += pendingBet;
    pendingBet = 0;
    hands.push_back(h);

    phase = BJPhase::Dealing;

    // Classic deal order: player, dealer up, player, dealer hole.
    Card p1 = shoe.draw();
    hands[0].cards.push_back(p1);
    emit(EvType::DealCard, 0, p1, true);
    Card d1 = shoe.draw();
    dealer.push_back(d1);
    emit(EvType::DealCard, -1, d1, true);
    Card p2 = shoe.draw();
    hands[0].cards.push_back(p2);
    emit(EvType::DealCard, 0, p2, true);
    Card d2 = shoe.draw();
    dealer.push_back(d2);
    emit(EvType::DealCard, -1, d2, false);
}

BJPhase BlackjackGame::afterDeal() {
    if (phase != BJPhase::Dealing) return phase;
    bool playerBJ = hands.size() == 1 && hands[0].natural();
    bool dealerBJ = dealer.size() == 2 && evalHand(dealer).total == 21;
    phase = (playerBJ || dealerBJ) ? BJPhase::DealerTurn : BJPhase::PlayerTurn;
    return phase;
}

bool BlackjackGame::canHit() const {
    if (phase != BJPhase::PlayerTurn || active < 0 || active >= (int)hands.size()) return false;
    const BJHand& h = hands[active];
    if (h.stood || h.doubled) return false;
    return evalHand(h.cards).total < 21;
}

bool BlackjackGame::canStand() const {
    if (phase != BJPhase::PlayerTurn || active < 0 || active >= (int)hands.size()) return false;
    return !hands[active].stood;
}

bool BlackjackGame::canDouble() const {
    if (phase != BJPhase::PlayerTurn || active < 0 || active >= (int)hands.size()) return false;
    const BJHand& h = hands[active];
    if (h.stood || h.splitAces) return false;
    return h.cards.size() == 2 && bankroll >= h.bet;
}

bool BlackjackGame::canSplit() const {
    if (phase != BJPhase::PlayerTurn || active < 0 || active >= (int)hands.size()) return false;
    if ((int)hands.size() >= kMaxHands) return false;
    const BJHand& h = hands[active];
    if (h.stood || h.cards.size() != 2) return false;
    if (bankroll < h.bet) return false;
    return h.cards[0].value() == h.cards[1].value();  // 10/J/Q/K all count as 10
}

bool BlackjackGame::anyHandAlive() const {
    for (const auto& h : hands)
        if (evalHand(h.cards).total <= 21) return true;
    return false;
}

void BlackjackGame::beginDealer() { phase = BJPhase::DealerTurn; }

void BlackjackGame::advanceHand() {
    int next = -1;
    for (int i = active + 1; i < (int)hands.size(); ++i) {
        if (!hands[i].stood) {
            next = i;
            break;
        }
    }
    if (next < 0) {
        beginDealer();
        return;
    }
    active = next;
    // A fresh split hand can come out already totaling 21: it is not a natural,
    // but the player never needs to act on it.
    BJHand& h = hands[active];
    if (!h.stood && h.cards.size() >= 2 && evalHand(h.cards).total >= 21) {
        h.stood = true;
        advanceHand();
    }
}

bool BlackjackGame::hit() {
    if (!canHit()) return false;
    BJHand& h = hands[active];
    Card c = shoe.draw();
    h.cards.push_back(c);
    emit(EvType::DealCard, active, c, true);
    if (evalHand(h.cards).total >= 21) {
        h.stood = true;
        advanceHand();
    }
    return true;
}

bool BlackjackGame::stand() {
    if (!canStand()) return false;
    hands[active].stood = true;
    advanceHand();
    return true;
}

bool BlackjackGame::doubleDown() {
    if (!canDouble()) return false;
    BJHand& h = hands[active];
    bankroll -= h.bet;
    stats.lifetimeWager += h.bet;
    h.bet *= 2;
    h.doubled = true;
    emit(EvType::Doubled, active, Card{}, true, h.bet);
    Card c = shoe.draw();
    h.cards.push_back(c);
    emit(EvType::DealCard, active, c, true);
    h.stood = true;
    advanceHand();
    return true;
}

bool BlackjackGame::split() {
    if (!canSplit()) return false;
    BJHand& h = hands[active];
    bankroll -= h.bet;
    stats.lifetimeWager += h.bet;
    Card moved = h.cards[1];
    h.cards.pop_back();
    h.fromSplit = true;
    bool aces = moved.rank() == 0;
    h.splitAces = aces;

    BJHand nh;
    nh.bet = h.bet;
    nh.fromSplit = true;
    nh.splitAces = aces;
    nh.cards.push_back(moved);

    emit(EvType::SplitHand, active);
    hands.insert(hands.begin() + active + 1, nh);

    Card c1 = shoe.draw();
    hands[active].cards.push_back(c1);
    emit(EvType::DealCard, active, c1, true);
    Card c2 = shoe.draw();
    hands[active + 1].cards.push_back(c2);
    emit(EvType::DealCard, active + 1, c2, true);

    if (aces) {
        // Split aces receive exactly one card each and stand automatically.
        hands[active].stood = true;
        hands[active + 1].stood = true;
        advanceHand();
    } else if (evalHand(hands[active].cards).total >= 21) {
        hands[active].stood = true;
        advanceHand();
    }
    return true;
}

Card BlackjackGame::dealerDraw() {
    Card c = shoe.draw();
    dealer.push_back(c);
    emit(EvType::DealCard, -1, c, true);
    return c;
}

void BlackjackGame::revealHole() {
    if (dealerRevealed) return;
    dealerRevealed = true;
    emit(EvType::HoleReveal, -2);
}

void BlackjackGame::settle() {
    if (phase == BJPhase::Settle) return;
    dealerRevealed = true;
    HandEval de = evalHand(dealer);
    bool dealerBJ = dealer.size() == 2 && de.total == 21;
    int totalNet = 0;

    for (auto& h : hands) {
        HandEval pe = evalHand(h.cards);
        bool nat = h.natural();
        int payout = 0, outcome = 0;
        if (pe.total > 21) {
            payout = 0;
            outcome = -1;
        } else if (nat) {
            if (dealerBJ) {
                payout = h.bet;
                outcome = 0;
            } else {
                int profit = (h.bet * 3 + 1) / 2;  // 3:2 rounded in player's favour
                payout = h.bet + profit;
                outcome = 1;
                stats.blackjacks++;
            }
        } else if (dealerBJ) {
            payout = 0;
            outcome = -1;
        } else if (de.total > 21 || pe.total > de.total) {
            payout = h.bet * 2;
            outcome = 1;
        } else if (pe.total == de.total) {
            payout = h.bet;
            outcome = 0;
        } else {
            payout = 0;
            outcome = -1;
        }
        h.resolved = true;
        h.payout = payout;
        h.net = payout - h.bet;
        h.outcome = outcome;
        bankroll += payout;
        totalNet += h.net;
        stats.hands++;
        if (outcome > 0) stats.wins++;
        else if (outcome < 0) stats.losses++;
        else stats.pushes++;
    }
    lastNet = totalNet;
    if (totalNet > (int)stats.bestWin) stats.bestWin = totalNet;
    phase = BJPhase::Settle;
    emit(EvType::Settle, -2, Card{}, true, totalNet);
}

void BlackjackGame::startNextRound() {
    hands.clear();
    dealer.clear();
    active = 0;
    dealerRevealed = false;
    pendingBet = 0;
    if (bankroll <= 0) {
        bankroll += kBailoutAmount;
        emit(EvType::Bailout, -2, Card{}, true, kBailoutAmount);
    }
    if (lastBet > 0 && lastBet <= kMaxBet && bankroll >= lastBet) {
        bankroll -= lastBet;
        pendingBet = lastBet;
    }
    phase = BJPhase::Betting;
}
