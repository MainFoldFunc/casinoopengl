// Playing cards, shoe, and blackjack hand evaluation.
#pragma once

#include <cstdint>
#include <vector>

#include "../core.h"

// Card id = suit * 13 + rank.
// Suits: 0 = Spades, 1 = Hearts, 2 = Clubs, 3 = Diamonds (matches cards.png atlas).
// Ranks: 0 = A, 1..8 = 2..9, 9 = 10, 10 = J, 11 = Q, 12 = K.
struct Card {
    uint8_t id = 0;
    int suit() const { return id / 13; }
    int rank() const { return id % 13; }
    int value() const {
        int r = rank();
        if (r == 0) return 11;
        if (r >= 9) return 10;
        return r + 1;
    }
    bool isRed() const { return suit() == 1 || suit() == 3; }
};

inline const char* rankName(int rank) {
    static const char* kNames[13] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    return kNames[rank < 0 || rank > 12 ? 0 : rank];
}
inline Card makeCard(int suit, int rank) { return Card{(uint8_t)(suit * 13 + rank)}; }

struct HandEval {
    int total = 0;
    bool soft = false;       // an ace is still counted as 11
    bool blackjack = false;  // exactly two cards totaling 21
};

HandEval evalHand(const std::vector<Card>& cards);

constexpr int kDecks = 6;
constexpr int kShoeSize = kDecks * 52;

struct Shoe {
    std::vector<uint8_t> cards;
    int pos = 0;

    void reset(int decks = kDecks);
    void shuffle(Rng& rng);
    int remaining() const { return (int)cards.size() - pos; }
    bool needsShuffle() const { return remaining() * 4 < (int)cards.size(); }  // < 25% left
    Card draw();
};
