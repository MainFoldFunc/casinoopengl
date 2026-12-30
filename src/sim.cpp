#include "sim.h"
#include "app.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "audio.h"

namespace {

// Rank character for a card value 2..14 (2-9,T,J,Q,K,A).
char rankChar(int v) {
    if (v >= 2 && v <= 9) return (char)('0' + v);
    if (v == 10) return 'T';
    if (v == 11) return 'J';
    if (v == 12) return 'Q';
    if (v == 13) return 'K';
    return 'A'; // 14
}

// Suit symbol (ASCII-safe).
char suitChar(int s) {
    static const char k[4] = {'S', 'H', 'D', 'C'};
    return k[s & 3];
}

// Seat centers (guest sprite center) around the card table. The first six are
// occupied at the start of every night; every guest has a valid seat target.
struct SeatPos {
    float cx, cy;
};
const SeatPos kSeats[10] = {
    {392.f, 338.f},  // 0: bottom-left, right next to the player spawn
    {452.f, 338.f},  // 1: bottom-right
    {334.f, 248.f},  // 2: left-top
    {334.f, 300.f},  // 3: left-bottom
    {514.f, 248.f},  // 4: right-top
    {514.f, 300.f},  // 5: right-bottom
    {430.f, 198.f},  // 6: top-left
    {484.f, 198.f},  // 7: top-right
    {300.f, 270.f},  // 8: far left
    {540.f, 270.f},  // 9: far right
};

}  // namespace

Sim::Sim(Renderer& rr, Audio& au, Input& ii) : r(rr), audio(au), in(ii) {
    // Default spawn point inside the salon (open floor, clear of the table).
    px = kSpawnX;
    py = kSpawnY;

    // Table in the center of the salon.
    table = {360.f, 230.f, 128.f, 85.f};

    // Bar in the kitchen.
    bar = {96.f, 104.f, 64.f, 24.f};

    // Main exit doors in the bottom-right (entry/entryway).
    doors = {784.f, 440.f, 40.f, 96.f};

    generateMap();
    spawnGuests();
}

void Sim::loadTextures() {
    texPlayerIdle = r.loadTexture("player_walk/player_base.png");
    texPlayerWalk[0] = r.loadTexture("player_walk/walking_animation/player_base1.png");
    texPlayerWalk[1] = r.loadTexture("player_walk/walking_animation/player_base2.png");
    texPlayerWalk[2] = r.loadTexture("player_walk/walking_animation/player_base3.png");
    texPlayerWalk[3] = r.loadTexture("player_walk/walking_animation/player_base4.png");
    for (int i = 0; i < 6; ++i) {
        char name[64];
        std::snprintf(name, sizeof(name), "map_building_elements/floor_tile%d.png", i + 1);
        texFloor[i] = r.loadTexture(name);
    }
    texTable = r.loadTexture("map_building_elements/card_table.png");
}

void Sim::generateMap() {
    walls.clear();

    auto addWall = [&](float x, float y, float w, float h) {
        walls.push_back({x, y, w, h});
    };

    // Outer border walls.
    addWall(0, 0, kWorldW, 16.f);
    addWall(0, kWorldH - 16.f, kWorldW, 16.f);
    addWall(0, 0, 16.f, kWorldH);
    addWall(kWorldW - 16.f, 0, 16.f, kWorldH);

    // Interior walls forming rooms (salons / kuchnia / przedpokoj / balkon / wejscie).
    // Kitchen (top-left) walls.
    addWall(64.f, 64.f, 192.f, 16.f);
    addWall(64.f, 80.f, 16.f, 112.f);
    addWall(240.f, 80.f, 16.f, 112.f);
    // Kitchen door opening left open.

    // Hallway / bathroom (top-right) walls.
    addWall(576.f, 64.f, 192.f, 16.f);
    addWall(752.f, 80.f, 16.f, 112.f);
    addWall(576.f, 80.f, 16.f, 112.f);

    // Salon dividing walls / pillars.
    addWall(256.f, 160.f, 16.f, 96.f);
    addWall(560.f, 160.f, 16.f, 96.f);
    addWall(256.f, 416.f, 16.f, 96.f);
    addWall(560.f, 416.f, 16.f, 96.f);

    // Balcony railing (bottom-left).
    addWall(64.f, 416.f, 160.f, 16.f);
    addWall(64.f, 432.f, 16.f, 64.f);
    addWall(208.f, 432.f, 16.f, 64.f);

    // Entry corridor walls (bottom-right) leading to doors.
    addWall(576.f, 416.f, 160.f, 16.f);
    addWall(736.f, 432.f, 16.f, 64.f);
    // Doors opening handled separately (doors rect is passable when escaping).

    // A couple of interior pillars in the salon.
    addWall(384.f, 200.f, 20.f, 20.f);
    addWall(440.f, 300.f, 20.f, 20.f);
}

void Sim::spawnGuests() {
    guests.clear();
    // A handful of guests anchored in different rooms / around the table.
    // homeX/homeY are CENTER coordinates; sprite top-left is center - 16.
    const int kCount = 10;
    float anchorsX[10] = {410, 460, 390, 430, 140, 160, 660, 690, 150, 680};
    float anchorsY[10] = {250, 270, 330, 290, 130, 150, 130, 150, 460, 460};
    for (int i = 0; i < kCount; ++i) {
        Guest g;
        g.homeX = anchorsX[i];
        g.homeY = anchorsY[i];
        g.x = anchorsX[i] - 16.f;
        g.y = anchorsY[i] - 16.f;
        g.seatX = (int)kSeats[i].cx;
        g.seatY = (int)kSeats[i].cy;
        g.resist = 30 + (i * 7) % 55;   // 30..~84
        g.intox = 0;
        g.ego = 35 + (i * 11) % 50;     // 35..~84
        g.trust = 50 + (i * 9) % 40;
        g.cash = 20 + (i * 13) % 90;    // 20..~110
        g.bankLimit = 100 + (i * 37) % 200;
        // Distinct pastel-ish pixel colors.
        static const Color cols[10] = {
            pal::pink, pal::cyan, pal::mint, pal::gold, pal::lavender,
            hexc(0xff8a65), hexc(0x64b5f6), hexc(0xffab40), hexc(0xce93d8), hexc(0x80deea),
        };
        g.col = cols[i];
        guests.push_back(g);
    }
}

void Sim::startNight() {
    screen = Screen::Night;
    gameMin = kNightStartMin;
    realAcc = 0.f;
    nightActive = true;
    escapeTriggered = false;
    escaped = false;
    nightEnded = false;
    nightFailed = false;
    policeShout = false;
    shoutT = 0.f;
    interactOpen = false;
    interactIdx = -1;
    interactSel = 0;
    miniActive = false;
    miniGuest = -1;
    miniPot = 0;
    miniPlayerCard = 0;
    miniGuestCard = 0;
    miniRevealed = false;
    miniResult = 0;
    miniT = 0.f;
    payOpen = false;
    payPhase = 1;
    payAmount = 0;
    incidentT = 0.f;
    bagWeight = 0.f;
    px = kSpawnX;
    py = kSpawnY;
    pDir = 1;
    pMoving = false;
    pAnim = 0.f;
    // Reposition guests around their anchors / table and refresh their stats
    // for the new night (fresh crowd so guests cannot stay broke forever).
    for (size_t i = 0; i < guests.size(); ++i) {
        Guest& g = guests[i];
        int ii = (int)i;
        g.x = clampf(g.homeX - 16.f + fxRng.range(-16.f, 16.f), 16.f, kWorldW - 48.f);
        g.y = clampf(g.homeY - 16.f + fxRng.range(-16.f, 16.f), 16.f, kWorldH - 48.f);
        g.resist = 30 + (ii * 7) % 55;
        g.intox = 0;
        g.ego = 35 + (ii * 11) % 50;
        g.trust = 50 + (ii * 9) % 40;
        g.cash = 20 + (ii * 13) % 90;
        g.bankLimit = 100 + (ii * 37) % 200;
        g.state = GuestState::Wander;
        g.stateT = 0.f;
        g.fleeing = false;
        g.soberAcc = 0.f;
        g.seatX = (int)kSeats[i].cx;
        g.seatY = (int)kSeats[i].cy;
    }
    // Place the first six guests at the table seats (bottom seats included,
    // so there is someone within interaction range of the player spawn).
    int nSeats = (int)guests.size() < 6 ? (int)guests.size() : 6;
    for (int i = 0; i < nSeats; ++i) {
        guests[i].x = kSeats[i].cx - 16.f;
        guests[i].y = kSeats[i].cy - 16.f;
        guests[i].state = GuestState::Seat;
        guests[i].stateT = 0.f;
    }
}

std::string Sim::timeStr() const {
    int total = (int)std::floor(gameMin);
    int hour = (total / 60) % 24;
    int minute = total % 60;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", hour, minute);
    return buf;
}

std::string Sim::phaseName() const {
    switch (payPhase) {
        case 1: return "FAZA 1 - PROWIZJA (RAKE)";
        case 2: return "FAZA 2 - GOTOWKA DO BANKU";
        case 3: return "FAZA 3 - BLIK / PRZELEW / KRIPTO";
        case 4: return "FAZA 4 - FANTY I KRESKA";
        default: return "FAZA 1 - PROWIZJA";
    }
}

bool Sim::collidesWithWalls(float x, float y, float w, float h) const {
    Rectf rct{x, y, w, h};
    for (const auto& wl : walls) {
        if (rct.intersects(wl)) return true;
    }
    return false;
}

bool Sim::playerCollides(float x, float y, float w, float h) const {
    if (x < 0 || y < 0 || x + w > kWorldW || y + h > kWorldH) return true;
    if (collidesWithWalls(x, y, w, h)) return true;
    // Table is solid unless we are escaping through it (not possible).
    Rectf rct{x, y, w, h};
    if (rct.intersects(table)) return true;
    return false;
}

Color Sim::guestColor(const Guest& g) const {
    Color c = g.col;
    if (g.intox > 60) c = mixc(c, pal::red, 0.35f);
    if (g.fleeing) c = mixc(c, pal::pink, 0.5f);
    return c;
}

int Sim::nearestGuest(float cx, float cy, float maxDist) const {
    int best = -1;
    float bestD = maxDist * maxDist;
    for (size_t i = 0; i < guests.size(); ++i) {
        const Guest& g = guests[i];
        float dx = g.x + 16.f - cx;
        float dy = g.y + 16.f - cy;
        float d = dx * dx + dy * dy;
        if (d < bestD) { bestD = d; best = (int)i; }
    }
    return best;
}

void Sim::interact() {
    if (miniActive || payOpen || nightEnded) return;
    float cx = px + 16.f, cy = py + 16.f;
    int g = nearestGuest(cx, cy, 96.f);
    if (g < 0) {
        onToast("NIKODEGO NIE MA W ZASIEGU", pal::lavender);
        return;
    }
    interactIdx = g;
    interactOpen = true;
    interactSel = 0;
}

void Sim::closeInteract() {
    interactOpen = false;
    interactIdx = -1;
    interactSel = 0;
}

void Sim::startMiniGame(int g) {
    closeInteract();
    if (g < 0 || g >= (int)guests.size()) return;
    Guest& guest = guests[g];
    // Can the guest be convinced to play?
    bool canPlay = (guest.resist < 65) || (guest.intox > 30) || (guest.ego > 70);
    if (!canPlay) {
        onToast("GOSC ODMOWIL GRY", pal::lavender);
        return;
    }
    if (guest.cash <= 0) {
        onToast("GOSC NIE MA JUZ KASY", pal::lavender);
        return;
    }
    miniActive = true;
    miniGuest = g;
    miniRevealed = false;
    miniResult = 0;
    miniT = 0.f;
    int ante = guest.cash < 10 ? guest.cash : 10;
    if (ante < 1) ante = 1;
    miniPot = ante;
    guest.cash -= ante;
    audio.play(Sfx::Chip, 0.6f);
}

void Sim::updateMini(float dt) {
    if (!miniActive) return;
    if (miniGuest < 0 || miniGuest >= (int)guests.size()) {
        finishMini();
        return;
    }
    miniT += dt;
    if (!miniRevealed && miniT > 1.0f) {
        miniRevealed = true;
        miniPlayerCard = fxRng.irange(2, 14);
        miniGuestCard = fxRng.irange(2, 14);
        if (miniPlayerCard > miniGuestCard) miniResult = 1;
        else if (miniPlayerCard < miniGuestCard) miniResult = -1;
        else miniResult = 0;

        Guest& guest = guests[miniGuest];
        if (miniResult == 1) {
            int rake = miniPot / 5; // 20% house rake
            int net = miniPot - rake;
            cash += net;
            guest.resist = clampf(guest.resist + 10, 0, 100);
            guest.trust = clampf(guest.trust - 5, 0, 100);
            char buf[64];
            std::snprintf(buf, sizeof(buf), "WYGRANA +$%d (prowizja %d)", net, rake);
            onToast(buf, pal::gold);
            audio.play(Sfx::Win, 0.8f);
        } else if (miniResult == -1) {
            // Guest wins: gets ante back plus whatever the player can cover.
            int loss = std::min(cash, miniPot);
            cash -= loss;
            guest.cash += miniPot + loss;
            guest.ego = clampf(guest.ego + 10, 0, 100);
            onToast("PRZEGRANA", pal::red);
            audio.play(Sfx::Lose, 0.8f);
        } else {
            guest.cash += miniPot; // push, return ante
            onToast("REMIS", pal::lavender);
            audio.play(Sfx::Push, 0.6f);
        }
    }
}

void Sim::finishMini() {
    if (!miniActive) return;
    miniActive = false;
    miniGuest = -1;
    // After a game, offer the payment phase.
    offerPayment();
}

void Sim::offerPayment() {
    payOpen = true;
    // Determine current phase based on accumulated cash.
    if (cash >= 1500) payPhase = 4;
    else if (cash >= 800) payPhase = 3;
    else if (cash >= 300) payPhase = 2;
    else payPhase = 1;
    // Lump sum collectable this round.
    int base = 0;
    switch (payPhase) {
        case 1: base = 25; break;
        case 2: base = 60; break;
        case 3: base = 140; break;
        case 4: base = 300; break;
    }
    payAmount = base + (salTrust / 2);
    audio.play(Sfx::Chip, 0.7f);
}

void Sim::collectPayment() {
    if (!payOpen) return;
    int amount = payAmount;
    if (rakeMagnet) amount = (int)(amount * 1.5f);
    cash += amount;
    rep += amount / 50;
    char buf[96];
    std::snprintf(buf, sizeof(buf), "ZEBRANO +$%d [%s]", amount, phaseName().c_str());
    onToast(buf, pal::gold);
    payOpen = false;
    audio.play(Sfx::Win, 0.7f);
}

void Sim::triggerEscape() {
    if (nightEnded || escapeTriggered) return;
    escapeTriggered = true;
    policeShout = true;
    shoutT = 6.f;
    for (auto& g : guests) g.fleeing = true;
    bagWeight = clampf((float)cash / 3000.f, 0.f, 0.8f);
    // Close any modal so the player can actually run for the doors.
    interactOpen = false;
    interactIdx = -1;
    miniActive = false;
    miniGuest = -1;
    payOpen = false;
    onToast("ZWIJAMY SIE - DO DRZWI!", pal::red);
    audio.play(Sfx::Whoosh, 0.6f);
}

void Sim::endNight(bool success) {
    nightEnded = true;
    nightActive = false;
    escaped = success;
    nightFailed = !success;
    interactOpen = false;
    interactIdx = -1;
    miniActive = false;
    payOpen = false;
    if (success) {
        rep += cash / 50;
        onToast("UDANE WYJSCIE", pal::green);
    } else {
        int lost = cash / 2;
        cash -= lost;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "ZLAPANY - STRATA $%d", lost);
        onToast(buf, pal::red);
        rep = clampf(rep - 10, 0, 10000);
    }
    screen = Screen::DayAfter;
    audio.play(success ? Sfx::Win : Sfx::Lose, 0.8f);
}

// Guest AI update. Guest positions are sprite top-left; home/seat targets are
// sprite centers.
static void updateGuest(Guest& g, const Sim& s, float dt, Rng& rng) {
    g.stateT += dt;
    g.frame += dt * 8.f;

    // Sober up slowly (accumulate fractions so dt < 1s actually decays).
    if (g.intox > 0) {
        g.soberAcc += dt * 4.f;
        while (g.soberAcc >= 1.f) {
            g.soberAcc -= 1.f;
            if (g.intox > 0) --g.intox;
        }
    }

    float speed = 30.f;
    if (g.fleeing) speed = 110.f;
    else if (g.state == GuestState::Drink) speed = 0.f;

    float tx = g.homeX, ty = g.homeY;
    if (g.state == GuestState::Seat) { tx = (float)g.seatX; ty = (float)g.seatY; }

    // Pick a new wander target periodically.
    if (g.state == GuestState::Wander && !g.fleeing && g.stateT > 2.0f) {
        g.stateT = 0.f;
        float cx = g.x + 16.f, cy = g.y + 16.f;
        g.homeX = clampf(cx + rng.range(-64.f, 64.f), 32.f, kWorldW - 32.f);
        g.homeY = clampf(cy + rng.range(-48.f, 48.f), 32.f, kWorldH - 32.f);
        float r = rng.unit();
        if (r < 0.15f) {
            g.state = GuestState::Drink;
            g.stateT = 0.f;
        } else if (r < 0.25f) {
            g.state = GuestState::Seat;
            g.stateT = 0.f;
        }
    }

    if (g.state == GuestState::Seat && g.stateT > 8.f && rng.chance(0.5f * dt)) {
        g.state = GuestState::Wander;
        g.stateT = 0.f;
    }
    if (g.state == GuestState::Drink && g.stateT > 5.f) {
        g.state = GuestState::Wander;
        g.stateT = 0.f;
    }

    auto blocked = [&](float x, float y) {
        Rectf hit{x + 4.f, y + 4.f, 14.f, 14.f};
        return s.collidesWithWalls(hit.x, hit.y, hit.w, hit.h) || hit.intersects(s.table);
    };

    if (g.fleeing) {
        // Run away from player.
        float dx = g.x + 16.f - (s.px + 16.f);
        float dy = g.y + 16.f - (s.py + 16.f);
        float d = std::sqrt(dx * dx + dy * dy);
        if (d > 0.f) { dx /= d; dy /= d; }
        float nx = clampf(g.x + dx * speed * dt, 0.f, kWorldW - 32.f);
        float ny = clampf(g.y + dy * speed * dt, 0.f, kWorldH - 32.f);
        if (!blocked(nx, g.y)) g.x = nx;
        if (!blocked(g.x, ny)) g.y = ny;
        return;
    }

    // Move toward target.
    float dx = tx - (g.x + 16.f);
    float dy = ty - (g.y + 16.f);
    float d = std::sqrt(dx * dx + dy * dy);
    if (d > 4.f) {
        dx /= d; dy /= d;
        float nx = clampf(g.x + dx * speed * dt, 0.f, kWorldW - 32.f);
        float ny = clampf(g.y + dy * speed * dt, 0.f, kWorldH - 32.f);
        // Simple wall/table avoidance: try x then y.
        if (!blocked(nx, g.y)) g.x = nx;
        if (!blocked(g.x, ny)) g.y = ny;
    }
}

void Sim::updateNight(float dt) {
    if (nightEnded || screen != Screen::Night) return;

    // Time.
    realAcc += dt * timeScale;
    while (realAcc >= 1.f) {
        gameMin += 1.f;
        realAcc -= 1.f;
    }
    if (gameMin >= kNightEndMin && !nightEnded && !escapeTriggered) {
        // Night over, forced evacuation.
        triggerEscape();
        onToast("04:00 - KONIEC NOCY, ZWIJAMY SIE!", pal::gold);
    }
    if (!nightEnded && gameMin >= kNightEndMin + 60.f) {
        // Still inside an hour after closing time: the police catch the player.
        endNight(false);
        return;
    }

    // Incidents: police shout.
    if (!escapeTriggered) {
        incidentT += dt;
        if (incidentT > 18.f + fxRng.range(0.f, 14.f)) {
            incidentT = 0.f;
            if (!jammer && fxRng.chance(0.35f)) {
                policeShout = true;
                shoutT = 7.f;
                for (auto& g : guests) g.fleeing = true;
                onToast("ALARM - PSY! GOSCIE UCIEKAJA", pal::red);
            }
        }
    }
    if (policeShout) {
        shoutT -= dt;
        if (shoutT <= 0.f) {
            policeShout = false;
            shoutT = 0.f;
            // Guests stop fleeing after the shout ends (unless raid escape is on).
            if (!escapeTriggered) {
                for (auto& g : guests) g.fleeing = false;
            }
        }
    }

    // Player movement (frozen while a modal menu/panel/mini-game is open).
    float dx = 0.f, dy = 0.f;
    const bool modalBefore = interactOpen || payOpen || miniActive;
    if (!modalBefore) {
        if (in.keyDown(GLFW_KEY_W) || in.keyDown(GLFW_KEY_UP)) dy = -1.f;
        if (in.keyDown(GLFW_KEY_S) || in.keyDown(GLFW_KEY_DOWN)) dy = 1.f;
        if (in.keyDown(GLFW_KEY_A) || in.keyDown(GLFW_KEY_LEFT)) dx = -1.f;
        if (in.keyDown(GLFW_KEY_D) || in.keyDown(GLFW_KEY_RIGHT)) dx = 1.f;
    }
    pMoving = (dx != 0.f || dy != 0.f);
    if (dx != 0.f && dy != 0.f) { float inv = 1.f / 1.41421356f; dx *= inv; dy *= inv; }

    if (pMoving) {
        // Direction for walk animation.
        if (dx < 0) pDir = 2; else if (dx > 0) pDir = 0;
        else if (dy < 0) pDir = 3; else pDir = 1;
        float slow = bagWeight * 0.55f;
        if (hasBackpack) slow *= 0.5f;
        float speed = pSpeed * (1.f - slow);
        if (escapeTriggered) speed *= 0.9f;
        float nx = px + dx * speed * dt;
        float ny = py + dy * speed * dt;
        auto collides = [&](float x, float y) {
            return playerCollides(x + 4.f, y + 4.f, 12.f, 12.f);
        };
        if (!collides(nx, py)) px = nx;
        if (!collides(px, ny)) py = ny;
        px = clampf(px, 0.f, kWorldW - 32.f);
        py = clampf(py, 0.f, kWorldH - 32.f);
    }
    if (pMoving) pAnim += dt * 12.f; else pAnim = 0.f;

    // Interaction (E) - edge triggered so holding does not spam.
    if (in.key(GLFW_KEY_E)) {
        if (!interactOpen && !miniActive && !payOpen) interact();
    }
    if (in.key(GLFW_KEY_ESCAPE)) {
        if (interactOpen) closeInteract();
        else if (payOpen) payOpen = false;
    }

    // Interaction menu activation.
    if (interactOpen && interactIdx >= 0 && interactIdx < (int)guests.size()) {
        if (in.key(GLFW_KEY_UP) || in.key(GLFW_KEY_W)) {
            interactSel = (interactSel + 2) % 3;
            audio.play(Sfx::Click, 0.4f);
        }
        if (in.key(GLFW_KEY_DOWN) || in.key(GLFW_KEY_S)) {
            interactSel = (interactSel + 1) % 3;
            audio.play(Sfx::Click, 0.4f);
        }
        int activate = -1;
        if (in.key(GLFW_KEY_1) || in.key(GLFW_KEY_KP_1)) activate = 0;
        else if (in.key(GLFW_KEY_2) || in.key(GLFW_KEY_KP_2)) activate = 1;
        else if (in.key(GLFW_KEY_3) || in.key(GLFW_KEY_KP_3)) activate = 2;
        else if (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE))
            activate = interactSel;

        if (activate >= 0) {
            Guest& g = guests[interactIdx];
            if (activate == 0) {
                // Napoj (free shot for guest): costs the house $5.
                if (cash >= 5) {
                    cash -= 5;
                    g.intox = (int)clampf((float)g.intox + 30.f, 0.f, 100.f);
                    g.resist = (int)clampf((float)g.resist - 20.f, 0.f, 100.f);
                    g.trust = (int)clampf((float)g.trust + 8.f, 0.f, 100.f);
                    g.state = GuestState::Drink;
                    g.stateT = 0.f;
                    onToast("DARMOWY STRZAL PODANY", pal::pink);
                    audio.play(Sfx::Chip, 0.5f);
                } else {
                    onToast("BRAK GOTOWKI NA STRZAL", pal::red);
                }
            } else if (activate == 1) {
                startMiniGame(interactIdx);
            } else {
                closeInteract();
            }
        }
    }

    // Mini-game.
    updateMini(dt);
    if (miniActive && miniRevealed &&
        (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE) ||
         in.key(GLFW_KEY_ESCAPE))) {
        finishMini();
    }

    // Payment collection (C) works anywhere while the payment panel is open.
    if (payOpen && !miniActive && !interactOpen) {
        if (in.key(GLFW_KEY_C)) {
            collectPayment();
        }
    }

    // Trigger escape (X).
    if (in.key(GLFW_KEY_X) && !escapeTriggered && !nightEnded && !interactOpen && !miniActive && !payOpen) {
        triggerEscape();
    }

    // Guests AI.
    for (auto& g : guests) updateGuest(g, *this, dt, fxRng);

    // Escape reached doors?
    if (escapeTriggered && !nightEnded) {
        Rectf hit{px + 4.f, py + 4.f, 24.f, 24.f};
        if (hit.intersects(doors)) {
            endNight(true);
        }
    }
}

void Sim::updateDayAfter(float dt) {
    (void)dt;
    auto tryBuy = [&](int idx) -> bool {
        bool owned = idx == 0 ? hasBackpack : (idx == 1 ? rakeMagnet : jammer);
        int cost = idx == 0 ? 300 : (idx == 1 ? 500 : 700);
        const char* name = idx == 0 ? "WIEKSZY PLECAK" : (idx == 1 ? "MAGNES DO STOLA" : "ZAGLUSZACZ WI-FI");
        if (owned) {
            onToast("JUZ KUPIONE", pal::lavender);
            return false;
        }
        if (cash < cost) {
            onToast("BRAK GOTOWKI", pal::red);
            return false;
        }
        cash -= cost;
        if (idx == 0) hasBackpack = true;
        else if (idx == 1) rakeMagnet = true;
        else jammer = true;
        char buf[96];
        std::snprintf(buf, sizeof(buf), "KUPIONO: %s", name);
        onToast(buf, pal::gold);
        audio.play(Sfx::Chip, 0.6f);
        return true;
    };

    if (path == Path::None) {
        bool chosen = false;
        if (in.key(GLFW_KEY_1) || in.key(GLFW_KEY_KP_1)) {
            path = Path::Underground;
            chosen = true;
        } else if (in.key(GLFW_KEY_2) || in.key(GLFW_KEY_KP_2)) {
            path = Path::Prestige;
            chosen = true;
        }
        if (chosen) {
            onToast(path == Path::Underground ? "SCIEZKA: UNDERGROUND" : "SCIEZKA: PRESTIZ", pal::gold);
            audio.play(Sfx::Click, 0.7f);
        }
    } else {
        if (in.key(GLFW_KEY_1) || in.key(GLFW_KEY_KP_1)) tryBuy(0);
        else if (in.key(GLFW_KEY_2) || in.key(GLFW_KEY_KP_2)) tryBuy(1);
        else if (in.key(GLFW_KEY_3) || in.key(GLFW_KEY_KP_3)) tryBuy(2);
        else if (in.key(GLFW_KEY_K)) {
            // Quick-buy: first unowned upgrade, in order.
            bool anyUnowned = false;
            bool bought = false;
            const bool owned[3] = {hasBackpack, rakeMagnet, jammer};
            const int costs[3] = {300, 500, 700};
            for (int i = 0; i < 3; ++i) {
                if (owned[i]) continue;
                anyUnowned = true;
                if (cash >= costs[i]) {
                    tryBuy(i);
                    bought = true;
                    break;
                }
            }
            if (!anyUnowned) onToast("WSZYSTKO KUPIONE", pal::lavender);
            else if (!bought) onToast("BRAK GOTOWKI", pal::red);
        }
    }
    if (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER)) {
        if (path != Path::None) {
            startNight();
            audio.play(Sfx::Whoosh, 0.5f);
        } else {
            onToast("NAJPIERW WYBIERZ SCIEZKE (1/2)", pal::lavender);
        }
    }
}

void Sim::drawWorld() {
    float camX = clampf(240.f - px, 480.f - kWorldW, 0.f);
    float camY = clampf(135.f - py, 270.f - kWorldH, 0.f);
    r.setCam(camX, camY);

    // Floor tiles across the whole map.
    for (int ty = 0; ty < kMapH; ++ty) {
        for (int tx = 0; tx < kMapW; ++tx) {
            float wx = tx * kTile;
            float wy = ty * kTile;
            // Cull to screen.
            float sx = wx + camX;
            float sy = wy + camY;
            if (sx < -kTile || sx > 480 || sy < -kTile || sy > 270) continue;
            const Texture& t = texFloor[(tx * 7 + ty * 3) % 6];
            // Warm tint for floor.
            r.region(t, 0, 0, (float)t.w, (float)t.h, wx, wy, mixc(pal::cream, pal::plum3, 0.3f));
        }
    }

    // Walls.
    for (const auto& wl : walls) {
        r.rect(wl.x, wl.y, wl.w, wl.h, pal::plum2);
        r.rect(wl.x, wl.y, wl.w, 2.f, pal::plum4);
    }

    // Bar.
    r.rect(bar.x, bar.y, bar.w, bar.h, hexc(0x8e44ad));
    r.rect(bar.x, bar.y, bar.w, 2.f, pal::pink);

    // Table.
    r.region(texTable, 0, 0, (float)texTable.w, (float)texTable.h, table.x, table.y);
    r.frame(table.x, table.y, table.w, table.h, pal::gold3, 2.f);

    // Doors (exit).
    r.rect(doors.x, doors.y, doors.w, doors.h, pal::red);
    r.frame(doors.x, doors.y, doors.w, doors.h, pal::gold, 2.f);
    r.textSh(FontId::Small, "WYJSCIE", doors.x + doors.w * 0.5f, doors.y + 38.f, pal::cream, hexc(0x0e0819), 1.0f,
             Align::Center);

    // Guests.
    for (const auto& g : guests) {
        Color c = guestColor(g);
        float bx = g.x + 4.f, by = g.y + 4.f;
        r.rect(bx, by, 24.f, 24.f, c);
        r.frame(bx, by, 24.f, 24.f, hexc(0x0e0819), 1.f);
        // little face dot
        r.rect(bx + 8.f, by + 8.f, 2.f, 2.f, hexc(0x0e0819));
    }

    // Player.
    int frameIdx = 0;
    if (pMoving) {
        frameIdx = (int)(pAnim * 10.f) % 4;
        r.spr(texPlayerWalk[frameIdx], px, py);
    } else {
        r.spr(texPlayerIdle, px, py);
    }
    r.frame(px, py, 32.f, 32.f, hexc(0x0e0819), 1.f);
}

void Sim::drawHUD() {
    // Top bar: time, cash, phase, rep.
    r.rect(0, 0, 480.f, 16.f, pal::ink);
    r.textSh(FontId::Big, "CZAS " + timeStr(), 10.f, 3.f, pal::gold, hexc(0x0e0819), 1.0f);
    r.text(FontId::Big, "CZAS " + timeStr(), 10.f, 3.f, pal::gold, 1.0f);

    // Cash.
    std::string cashStr = "KASA: $" + std::to_string(cash);
    float cw = r.textW(FontId::Big, cashStr);
    r.textSh(FontId::Big, cashStr, 200.f - cw * 0.5f, 3.f, pal::cream, hexc(0x0e0819), 1.0f);

    // Phase / rep on right.
    std::string repStr = "REP: " + std::to_string(rep);
    float rw = r.textW(FontId::Big, repStr);
    r.textSh(FontId::Big, repStr, 470.f - rw, 3.f, pal::lavender, hexc(0x0e0819), 1.0f);
    r.text(FontId::Big, repStr, 470.f - rw, 3.f, pal::lavender, 1.0f);

    // Phase bar (thin) under time, with a dark backing so it stays readable
    // over the bright casino floor.
    int phaseWidth = 400;
    float phasePct = clampf((float)cash / 1500.f, 0.f, 1.f);
    float pw = phasePct * phaseWidth;
    std::string ph = phaseName();
    float phW = r.textW(FontId::Small, ph);
    r.rect(36.f, 17.f, phW + 12.f, 14.f, Color(14, 8, 25, 210));
    r.rect(40.f, 18.f, (float)phaseWidth, 5.f, pal::plum3);
    r.rect(40.f, 18.f, pw, 5.f, pal::gold);
    r.text(FontId::Small, ph, 40.f, 24.f, pal::cream, 1.0f);

    // Controls hint on a dark bottom strip.
    r.rect(0.f, 250.f, 480.f, 20.f, pal::ink);
    r.rect(0.f, 250.f, 480.f, 1.f, pal::plum4);
    r.text(FontId::Small, "WASD = RUCH   E = KONTAKT   C = ODBIERZ PROWIZJE   X = ZWIJAM SIE   F1 = POMOC",
           240.f, 257.f, pal::lavender, 1.0f, Align::Center);
}

void Sim::drawUI() {
    drawHUD();
    if (interactOpen || payOpen || miniActive) {
        r.rect(0.f, 32.f, 480.f, 218.f, Color(8, 4, 16, 150));
    }

    // Interaction menu.
    if (interactOpen && interactIdx >= 0) {
        Guest& g = guests[interactIdx];
        int mx = 140, my = 88, mw = 200, mh = 98;
        r.rrect(mx + 2, my + 3, mw, mh, Color(3, 2, 8, 120));
        r.rrect(mx, my, mw, mh, pal::ink);
        r.rrect(mx + 1, my + 1, mw - 2, mh - 2, pal::gold3);
        r.rrect(mx + 2, my + 2, mw - 4, mh - 4, pal::plum2);
        r.textSh(FontId::Big, "KONTAKT", mx + 10, my + 8, pal::gold, hexc(0x0e0819));
        std::string cashStr = "KASA: $" + std::to_string(g.cash);
        std::string riskStr = "RYZYKO: " + std::to_string((int)clampf(100.f - (float)g.resist, 0.f, 100.f)) + "%";
        r.text(FontId::Small, cashStr, mx + 10, my + 24, pal::cream, 1.0f);
        r.text(FontId::Small, riskStr, mx + 10, my + 34, g.resist < 40 ? pal::green : pal::lavender, 1.0f);

        const char* opts[3] = {"1. NAPOJ (DARMOWY STRZAL)", "2. ZAPROPOZUJ GRE", "3. ODEJDZ"};
        for (int i = 0; i < 3; ++i) {
            bool sel = (i == interactSel);
            Color tc = sel ? pal::gold : pal::cream;
            r.textSh(FontId::Small, opts[i], mx + 14, my + 52 + i * 13, tc, hexc(0x0e0819), 1.0f);
            if (sel) r.text(FontId::Small, ">>", mx + 6, my + 52 + i * 13, pal::gold, 1.0f);
        }
        r.text(FontId::Small, "1/2/3 = WYBOR   ENTER = OK   ESC = ZAMKNIJ",
               mx + mw * 0.5f, my + mh - 10, pal::lavender, 1.0f, Align::Center);
    }

    // Payment phase offer.
    if (payOpen) {
        int mx = 130, my = 100, mw = 220, mh = 70;
        r.rrect(mx + 2, my + 3, mw, mh, Color(3, 2, 8, 120));
        r.rrect(mx, my, mw, mh, pal::ink);
        r.rrect(mx + 1, my + 1, mw - 2, mh - 2, pal::gold3);
        r.rrect(mx + 2, my + 2, mw - 4, mh - 4, pal::plum2);
        r.textSh(FontId::Big, "POBIERZ PROWIZJE?", mx + 10, my + 8, pal::gold, hexc(0x0e0819));
        r.text(FontId::Small, phaseName(), mx + 10, my + 28, pal::cream, 1.0f);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "+$%d DO KASY", payAmount);
        r.textSh(FontId::Big, buf, mx + 10, my + 40, pal::gold, hexc(0x0e0819));
        r.text(FontId::Small, "C = ZBIERZ   ESC = ANULUJ", mx + 10, my + mh - 10, pal::lavender, 1.0f);
    }

    // Mini-game overlay.
    if (miniActive) {
        drawMini();
    }

    // Escape status.
    if (escapeTriggered && !nightEnded) {
        r.rrect(140.f, 126.f, 200.f, 34.f, Color(14, 8, 25, 220));
        r.frame(140.f, 126.f, 200.f, 34.f, pal::red, 1.f);
        r.textSh(FontId::Big, "EWAKUACJA - DO DRZWI!", 240.f, 131.f, pal::red, hexc(0x0e0819), 1.0f, Align::Center);
        r.text(FontId::Big, "EWAKUACJA - DO DRZWI!", 240.f, 131.f, pal::red, 1.0f, Align::Center);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "TORBA CIEZKA: %.0f%%", bagWeight * 100.f);
        r.text(FontId::Small, buf, 240.f, 146.f, pal::cream, 1.0f, Align::Center);
    }
}

void Sim::drawMini() {
    // Layout fits between the HUD phase strip (top) and the controls strip
    // (bottom 250..270): cards y 56..168, labels 172..178, result 190..203,
    // hint 210..216.
    int cx = 240, cy = 56;
    int cw = 90, ch = 112;
    // Two cards.
    auto drawCard = [&](int x, int y, int cardVal, bool reveal, const char* label) {
        r.rrect(x + 2, y + 3, (float)cw, (float)ch, Color(3, 2, 8, 120));
        r.rrect(x, y, (float)cw, (float)ch, pal::ink);
        r.frame(x, y, (float)cw, (float)ch, pal::gold, 2.f);
        r.rect(x + 2, y + 2, cw - 4, ch - 4, pal::cream);
        if (reveal) {
            char rank[2] = {rankChar(cardVal), 0};
            char suit[2] = {suitChar(cardVal), 0};
            Color suitCol = (suit[0] == 'H' || suit[0] == 'D') ? pal::red : pal::ink;
            r.text(FontId::Big, rank, x + 8, y + 8, suitCol, 1.4f);
            r.text(FontId::Big, rank, x + cw * 0.5f, y + ch * 0.5f - 10, suitCol, 1.8f, Align::Center);
            r.text(FontId::Small, suit, x + cw - 14, y + ch - 14, suitCol, 1.0f);
        } else {
            r.text(FontId::Big, "?", x + cw * 0.5f, y + ch * 0.5f - 8, pal::gold3, 1.8f, Align::Center);
        }
        r.text(FontId::Small, label, x + cw * 0.5f, y + ch + 4, pal::lavender, 1.0f, Align::Center);
    };
    drawCard(cx - cw - 8, cy, miniPlayerCard, miniRevealed, "TY");
    drawCard(cx + 8, cy, miniGuestCard, miniRevealed, "GOSC");

    if (miniRevealed) {
        const char* res = miniResult == 1 ? "WYGRANA" : (miniResult == -1 ? "PRZEGRANA" : "REMIS");
        Color rc = miniResult == 1 ? pal::green : (miniResult == -1 ? pal::red : pal::lavender);
        r.textSh(FontId::Big, res, cx, cy + ch + 22, rc, hexc(0x0e0819), 1.5f, Align::Center);
        r.text(FontId::Big, res, cx, cy + ch + 22, rc, 1.5f, Align::Center);
        r.text(FontId::Small, "ENTER / SPACJA / ESC = ZAMKNIJ", cx, cy + ch + 42, pal::cream, 1.0f,
               Align::Center);
    } else {
        r.text(FontId::Small, "TALIA...", cx, cy + ch + 22, pal::lavender, 1.0f, Align::Center);
    }
}

void Sim::drawNight() {
    drawWorld();
    r.setCam(0.f, 0.f);  // UI in screen space.
    drawUI();
}

void Sim::drawTitle() {
    r.rect(0, 0, 480.f, 270.f, pal::plum);
    // Neon border.
    r.frame(20.f, 20.f, 440.f, 230.f, pal::gold, 3.f);
    r.frame(22.f, 22.f, 436.f, 226.f, pal::pink, 2.f);
    r.textSh(FontId::Big, "HOUSE EDGE", 240.f, 58.f, pal::gold, hexc(0x0e0819), 2.2f, Align::Center, 2.f, 2.f);
    r.text(FontId::Big, "HOUSE EDGE", 240.f, 58.f, pal::gold, 2.2f, Align::Center);
    r.hline(120.f, 360.f, 92.f, pal::gold3);
    r.hline(120.f, 360.f, 93.f, pal::ink);
    r.text(FontId::Small, "TAKTYCZNY SYMULATOR SZMERANEGO KASYNA", 240.f, 106.f, pal::lavender, 1.0f, Align::Center);
    r.text(FontId::Small, "PIXEL ART 32X32  *  OPENGL  *  NEAREST NEIGHBOR", 240.f, 116.f, pal::lavenderDim, 1.0f, Align::Center);
    r.text(FontId::Small, "ZACZYNASZ Z ZEREM. ROZKREC ALGORYTM, ZBIERAJ PROWIZJE, ZWIJ SIE PRZED POLICJA.",
           240.f, 128.f, pal::cream, 1.0f, Align::Center);
    // Player sprite preview.
    r.spr(texPlayerIdle, 224.f, 150.f);
    r.text(FontId::Small, "GRACZ", 240.f, 186.f, pal::gold, 1.0f, Align::Center);
    r.textSh(FontId::Big, "ENTER / KLIK - START NOCY", 240.f, 214.f, pal::gold, hexc(0x0e0819), 1.2f, Align::Center);
    r.text(FontId::Big, "ENTER / KLIK - START NOCY", 240.f, 214.f, pal::gold, 1.2f, Align::Center);
    r.text(FontId::Small, "ESC - WYJSCIE", 240.f, 240.f, pal::lavender, 1.0f, Align::Center);
}

void Sim::drawDayAfter() {
    r.rect(0, 0, 480.f, 270.f, pal::plum2);
    r.frame(30.f, 20.f, 420.f, 230.f, pal::gold3, 3.f);
    r.textSh(FontId::Big, "DZIEN PO", 240.f, 38.f, pal::gold, hexc(0x0e0819), 1.8f, Align::Center);
    r.text(FontId::Big, "DZIEN PO", 240.f, 38.f, pal::gold, 1.8f, Align::Center);

    float y = 66.f;
    char buf[96];
    std::snprintf(buf, sizeof(buf), "GOTOWKA Z NOCY: $%d", cash);
    r.text(FontId::Big, buf, 240.f, y, pal::cream, 1.0f, Align::Center);
    y += 24;
    std::snprintf(buf, sizeof(buf), "REPUTACJA: %d", rep);
    r.text(FontId::Big, buf, 240.f, y, pal::lavender, 1.0f, Align::Center);
    y += 26;

    // Path choice.
    if (path == Path::None) {
        r.text(FontId::Small, "WYBIERZ SCIEZKE KARIERY:", 240.f, y, pal::cream, 1.0f, Align::Center);
        y += 12;
        r.textSh(FontId::Big, "1. UNDERGROUND (ULICA)", 240.f - 100, y, pal::pink, hexc(0x0e0819), 0.9f, Align::Center);
        r.textSh(FontId::Big, "2. PRESTIZ (SALONY)", 240.f + 100, y, pal::cyan, hexc(0x0e0819), 0.9f, Align::Center);
        y += 34;
        r.text(FontId::Small, "1 = UNDERGROUND   2 = PRESTIZ", 240.f, y, pal::lavenderDim, 1.0f, Align::Center);
        y += 30;
    } else {
        const char* pname = path == Path::Underground ? "UNDERGROUND (ULICA)" : "PRESTIZ (SALONY)";
        std::snprintf(buf, sizeof(buf), "SCIEZKA: %s", pname);
        r.text(FontId::Small, buf, 240.f, y, pal::gold, 1.0f, Align::Center);
        y += 22;
        // Upgrades.
        r.text(FontId::Small, "ULEPSZENIA (WYBIERZ 1/2/3):", 240.f, y, pal::cream, 1.0f, Align::Center);
        y += 14;
        struct Upg { const char* name; int cost; bool owned; };
        Upg upgs[3] = {
            {"WIEKSZY PLECAK (-CIEZAR TORBY)", 300, hasBackpack},
            {"MAGNES DO STOLA (+PROWIZJA)", 500, rakeMagnet},
            {"ZAGLUSZACZ WI-FI (ODPORNOSC NA PSY)", 700, jammer},
        };
        for (int i = 0; i < 3; ++i) {
            const Upg& u = upgs[i];
            std::snprintf(buf, sizeof(buf), "%d. %s  $%d", i + 1, u.name, u.cost);
            Color tc = u.owned ? pal::gold : ((cash >= u.cost) ? pal::cream : pal::lavenderDim);
            r.text(FontId::Small, buf, 56.f, y, tc, 1.0f);
            r.text(FontId::Small, u.owned ? "KUPIONE" : "KUP", 388.f, y, u.owned ? pal::gold : pal::lavender, 1.0f);
            y += 14;
        }
        y += 8;
    }

    Color enterCol = path != Path::None ? pal::gold : pal::lavenderDim;
    r.textSh(FontId::Big, "ENTER - NASTEPNA NOC", 240.f, 238.f, enterCol, hexc(0x0e0819), 1.0f, Align::Center);
    r.text(FontId::Big, "ENTER - NASTEPNA NOC", 240.f, 238.f, enterCol, 1.0f, Align::Center);
    r.text(FontId::Small, "1/2/3 = KUP ULEPSZENIE   K = NASTEPNY ZAKUP   F1 = POMOC", 240.f, 260.f,
           pal::lavenderDim, 1.0f, Align::Center);
}

void Sim::update(float dt) {
    switch (screen) {
        case Screen::Night: updateNight(dt); break;
        case Screen::DayAfter: updateDayAfter(dt); break;
        case Screen::Title: break;
    }
}

void Sim::draw() {
    switch (screen) {
        case Screen::Title: drawTitle(); break;
        case Screen::Night: drawNight(); break;
        case Screen::DayAfter: drawDayAfter(); break;
    }
}
