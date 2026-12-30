#include "cards.h"

HandEval evalHand(const std::vector<Card>& cards) {
    HandEval e;
    int aces = 0;
    for (const Card& c : cards) {
        int v = c.value();
        if (v == 11) ++aces;
        e.total += v;
    }
    while (e.total > 21 && aces > 0) {
        e.total -= 10;
        --aces;
    }
    e.soft = aces > 0;
    e.blackjack = cards.size() == 2 && e.total == 21;
    return e;
}

void Shoe::reset(int decks) {
    cards.clear();
    cards.reserve((size_t)decks * 52);
    for (int d = 0; d < decks; ++d)
        for (int i = 0; i < 52; ++i) cards.push_back((uint8_t)i);
    pos = 0;
}

void Shoe::shuffle(Rng& rng) {
    for (int i = (int)cards.size() - 1; i > 0; --i) {
        int j = (int)rng.range((uint32_t)(i + 1));
        std::swap(cards[i], cards[j]);
    }
    pos = 0;
}

Card Shoe::draw() {
    if (pos >= (int)cards.size()) {
        pos = 0;  // safety net; callers reshuffle before this can happen
    }
    return Card{cards[pos++]};
}
