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

}  // namespace

Sim::Sim(Renderer& rr, Audio& au, Input& ii) : r(rr), audio(au), in(ii) {
    // Default spawn point inside the salon.
    px = 400.f;
    py = 300.f;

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
    const int kCount = 10;
    float anchorsX[10] = {410, 460, 390, 430, 140, 160, 660, 690, 150, 680};
    float anchorsY[10] = {250, 270, 330, 290, 130, 150, 130, 150, 460, 460};
    for (int i = 0; i < kCount; ++i) {
        Guest g;
        g.x = anchorsX[i];
        g.y = anchorsY[i];
        g.homeX = anchorsX[i];
        g.homeY = anchorsY[i];
        g.resist = 30 + (i * 7) % 55;   // 30..~84
        g.intox = 0;
        g.ego = 35 + (i * 11) % 50;     // 35..84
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
    gameMin = kNightStartMin;
    realAcc = 0.f;
    escapeTriggered = false;
    escaped = false;
    nightEnded = false;
    nightFailed = false;
    policeShout = false;
    shoutT = 0.f;
    interactOpen = false;
    interactIdx = -1;
    miniActive = false;
    payOpen = false;
    incidentT = 0.f;
    // Reposition guests around their anchors / table.
    for (auto& g : guests) {
        g.x = g.homeX + fxRng.range(-16.f, 16.f);
        g.y = g.homeY + fxRng.range(-16.f, 16.f);
        g.state = GuestState::Wander;
        g.stateT = 0.f;
        g.fleeing = false;
    }
    // Place a few guests at the table seats.
    float seatOffs[6][2] = {{350,230},{470,230},{350,300},{470,300},{410,210},{440,315}};
    int nSeats = (int)guests.size() < 6 ? (int)guests.size() : 6;
    for (int i = 0; i < nSeats; ++i) {
        guests[i].x = seatOffs[i][0];
        guests[i].y = seatOffs[i][1];
        guests[i].state = GuestState::Seat;
        guests[i].seatX = (int)seatOffs[i][0];
        guests[i].seatY = (int)seatOffs[i][1];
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
    Guest& guest = guests[g];
    // Can the guest be convinced to play?
    bool canPlay = (guest.resist < 65) || (guest.intox > 30) || (guest.ego > 70);
    if (!canPlay) {
        onToast("GOSC ODMOWIL GRY", pal::lavender);
        return;
    }
    miniActive = true;
    miniGuest = g;
    miniRevealed = false;
    miniResult = 0;
    miniT = 0.f;
    int ante = guest.cash < 10 ? guest.cash : 10;
    if (ante <= 0) ante = 5;
    miniPot = ante;
    guest.cash -= ante;
    audio.play(Sfx::Chip, 0.6f);
}

void Sim::updateMini(float dt) {
    if (!miniActive) return;
    miniT += dt;
    if (!miniRevealed && miniT > 1.0f) {
        miniRevealed = true;
        miniPlayerCard = 2 + fxRng.irange(2, 14);
        miniGuestCard = 2 + fxRng.irange(2, 14);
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
            // Guest wins: they take their ante back plus equal from the house.
            if (cash >= miniPot) cash -= miniPot;
            guest.cash += miniPot * 2;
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
    char buf[64];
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
    onToast("ZWIJAMY SIE - DO DRZWI!", pal::red);
    audio.play(Sfx::Whoosh, 0.6f);
}

void Sim::endNight(bool success) {
    nightEnded = true;
    escaped = success;
    if (success) {
        rep += cash / 50;
        onToast("UDANE WYJSCIE", pal::green);
    } else {
        int lost = cash / 2;
        cash -= lost;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "ZŁAPANY - STRATA $%d", lost);
        onToast(buf, pal::red);
        rep = clampf(rep - 10, 0, 10000);
    }
    screen = Screen::DayAfter;
    audio.play(success ? Sfx::Win : Sfx::Lose, 0.8f);
}

// Guest AI update.
static void updateGuest(Guest& g, const Sim& s, float dt, Rng& rng) {
    (void)s;
    g.stateT += dt;
    g.frame += dt * 8.f;

    float speed = 30.f;
    if (g.fleeing) speed = 110.f;
    else if (g.state == GuestState::Drink) speed = 0.f;

    float tx = g.homeX, ty = g.homeY;
    if (g.state == GuestState::Seat) { tx = (float)g.seatX; ty = (float)g.seatY; }

    // Pick a new wander target periodically.
    if (g.state == GuestState::Wander && !g.fleeing && g.stateT > 2.0f) {
        g.stateT = 0.f;
        g.homeX = g.x + rng.range(-64.f, 64.f);
        g.homeY = g.y + rng.range(-48.f, 48.f);
        // Clamp home to map.
        g.homeX = clampf(g.homeX, 32.f, kWorldW - 64.f);
        g.homeY = clampf(g.homeY, 32.f, kWorldH - 64.f);
        // Sometimes go drink at the bar.
        if (rng.chance(0.15f)) { g.state = GuestState::Drink; g.stateT = 0.f; }
        // Sometimes sit at table.
        if (rng.chance(0.10f)) { g.state = GuestState::Seat; g.stateT = 0.f; }
    }

    if (g.state == GuestState::Seat && g.stateT > 8.f && rng.chance(0.02f)) {
        g.state = GuestState::Wander;
        g.stateT = 0.f;
    }
    if (g.state == GuestState::Drink && g.stateT > 5.f) {
        g.state = GuestState::Wander;
        g.stateT = 0.f;
    }

    if (g.fleeing) {
        // Run away from player.
        float dx = g.x + 16.f - (s.px + 16.f);
        float dy = g.y + 16.f - (s.py + 16.f);
        float d = std::sqrt(dx * dx + dy * dy);
        if (d > 0.f) { dx /= d; dy /= d; }
        g.x += dx * speed * dt;
        g.y += dy * speed * dt;
        // Clamp.
        g.x = clampf(g.x, 0.f, kWorldW - 32.f);
        g.y = clampf(g.y, 0.f, kWorldH - 32.f);
        return;
    }

    // Move toward target.
    float dx = tx - (g.x + 16.f);
    float dy = ty - (g.y + 16.f);
    float d = std::sqrt(dx * dx + dy * dy);
    if (d > 6.f) {
        dx /= d; dy /= d;
        float nx = g.x + dx * speed * dt;
        float ny = g.y + dy * speed * dt;
        // Simple wall avoidance: try x then y.
        float hw = 14.f, hh = 14.f;
        if (!s.collidesWithWalls(nx, g.y + 4.f, hw, hh)) g.x = nx;
        if (!s.collidesWithWalls(g.x + 4.f, ny, hw, hh)) g.y = ny;
        g.x = clampf(g.x, 0.f, kWorldW - 32.f);
        g.y = clampf(g.y, 0.f, kWorldH - 32.f);
    }

    // Sober up slowly.
    if (g.intox > 0) g.intox = (int)std::max(0, g.intox - (int)(dt * 4.f));
}

void Sim::updateNight(float dt) {
    // Global inputs (also handled by App, but consume here for gameplay).
    // Time.
    realAcc += dt * timeScale;
    while (realAcc >= 1.f) {
        gameMin += 1.f;
        realAcc -= 1.f;
    }
    if (gameMin >= kNightEndMin && !nightEnded && !escapeTriggered) {
        // Night over, forced evacuation.
        triggerEscape();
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
                onToast("ALARM - PSY! GOSCIE UCIEKaja", pal::red);
            }
        }
    }
    if (policeShout) {
        shoutT -= dt;
        if (shoutT <= 0.f) { policeShout = false; shoutT = 0.f; }
        // Guests stop fleeing after shout ends.
        for (auto& g : guests) {
            if (!policeShout) g.fleeing = false;
        }
    }

    // Player movement.
    float dx = 0.f, dy = 0.f;
    if (in.keyDown(GLFW_KEY_W) || in.keyDown(GLFW_KEY_UP)) dy = -1.f;
    if (in.keyDown(GLFW_KEY_S) || in.keyDown(GLFW_KEY_DOWN)) dy = 1.f;
    if (in.keyDown(GLFW_KEY_A) || in.keyDown(GLFW_KEY_LEFT)) dx = -1.f;
    if (in.keyDown(GLFW_KEY_D) || in.keyDown(GLFW_KEY_RIGHT)) dx = 1.f;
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
        float hw = 12.f, hh = 12.f;
        if (!playerCollides(nx, py + 4.f, hw, hh)) px = nx;
        if (!playerCollides(px + 4.f, ny, hw, hh)) py = ny;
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
    if (interactOpen) {
        if (in.key(GLFW_KEY_UP) || in.key(GLFW_KEY_W)) { interactSel = (interactSel - 1 + 3) % 3; }
        if (in.key(GLFW_KEY_DOWN) || in.key(GLFW_KEY_S)) { interactSel = (interactSel + 1) % 3; }
        if (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_SPACE)) {
            Guest& g = guests[interactIdx];
            if (interactSel == 0) {
                // Napoj (free shot): costs $5, raises intox, lowers resist.
                if (cash >= 5) {
                    cash -= 5;
                    g.intox = clampf(g.intox + 30, 0, 100);
                    g.resist = clampf(g.resist - 20, 0, 100);
                    g.trust = clampf(g.trust + 8, 0, 100);
                    g.state = GuestState::Drink;
                    g.stateT = 0.f;
                    onToast("DARMOWY STRZAL PODANY", pal::pink);
                } else {
                    onToast("BRAK GOTOWKI NA STRZAL", pal::red);
                }
            } else if (interactSel == 1) {
                startMiniGame(interactIdx);
            } else {
                closeInteract();
            }
        }
    }

    // Mini-game.
    updateMini(dt);
    if (miniActive && miniRevealed && (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_SPACE) || in.key(GLFW_KEY_ESCAPE))) {
        finishMini();
    }

    // Payment phase collection (C near table).
    if (!payOpen && !miniActive && !interactOpen) {
        Rectf hit{px + 4.f, py + 4.f, 24.f, 24.f};
        if (in.key(GLFW_KEY_C) && hit.intersects(table)) {
            collectPayment();
        }
    }

    // Trigger escape (X).
    if (in.key(GLFW_KEY_X) && !escapeTriggered && !nightEnded) {
        triggerEscape();
    }

    // Guests AI.
    for (auto& g : guests) updateGuest(g, *this, dt, fxRng);

    // Escape reached doors?
    if (escapeTriggered && !nightEnded) {
        Rectf hit{px + 4.f, py + 4.f, 24.f, 24.f};
        if (hit.intersects(doors)) {
            escaped = true;
            endNight(true);
        }
    }
}

void Sim::updateDayAfter(float dt) {
    (void)dt;
    if (path == Path::None) {
        if (in.key(GLFW_KEY_1)) path = Path::Underground;
        if (in.key(GLFW_KEY_2)) path = Path::Prestige;
        if (path != Path::None) onToast("SCIEZKA WBRANa", pal::gold);
    } else {
        if (in.key(GLFW_KEY_K)) {
            if (!hasBackpack && cash >= 300) {
                cash -= 300; hasBackpack = true;
                onToast("KUPIONO: WIEKSZY PLECAK", pal::gold);
            } else if (!rakeMagnet && cash >= 500) {
                cash -= 500; rakeMagnet = true;
                onToast("KUPIONO: MAGNES DO STOLA", pal::gold);
            } else if (!jammer && cash >= 700) {
                cash -= 700; jammer = true;
                onToast("KUPIONO: ZAGLUSZACZ WI-FI", pal::gold);
            } else {
                onToast("BRAK GOTOWKI / WSZYSTKO KUPIONE", pal::lavender);
            }
        }
    }
    if ((in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER)) && path != Path::None) {
        startNight();
        screen = Screen::Night;
        audio.play(Sfx::Whoosh, 0.5f);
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
    r.textSh(FontId::Small, "WYJSCIE", doors.x + 2.f, doors.y + doors.y * 0.f + 4.f, pal::cream, hexc(0x0e0819));
    r.text(FontId::Small, "WYJSCIE", doors.x + 4.f, doors.y + 30.f, pal::cream, 0.7f);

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

    // Phase bar (thin) under time.
    int phaseWidth = 400;
    float phasePct = clampf((float)cash / 1500.f, 0.f, 1.f);
    float pw = phasePct * phaseWidth;
    r.rect(40.f, 18.f, (float)phaseWidth, 5.f, pal::plum3);
    r.rect(40.f, 18.f, pw, 5.f, pal::gold);
    r.text(FontId::Small, phaseName(), 40.f, 24.f, pal::lavender, 0.7f);

    // Controls hint.
    r.text(FontId::Small, "WASD = RUCH   E = KONTAKT   C = PROWIZJA (PRZY STOLE)   X = ZWIJAM SIE   M = MUZYKA",
           8.f, 256.f, pal::lavenderDim, 0.6f);
}

void Sim::drawUI() {
    drawHUD();

    // Interaction menu.
    if (interactOpen && interactIdx >= 0) {
        Guest& g = guests[interactIdx];
        int mx = 160, my = 90, mw = 160, mh = 92;
        r.rrect(mx + 2, my + 3, mw, mh, Color(3, 2, 8, 120));
        r.rrect(mx, my, mw, mh, pal::ink);
        r.rrect(mx + 1, my + 1, mw - 2, mh - 2, pal::gold3);
        r.rrect(mx + 2, my + 2, mw - 4, mh - 4, pal::plum2);
        r.textSh(FontId::Big, "KONTAKT", mx + 10, my + 8, pal::gold, hexc(0x0e0819));
        std::string cashStr = "KASA: $" + std::to_string(g.cash);
        std::string riskStr = "RYZYKO: " + std::to_string(clampf(100 - g.resist, 0, 100)) + "%";
        r.text(FontId::Small, cashStr, mx + 10, my + 24, pal::cream, 0.8f);
        r.text(FontId::Small, riskStr, mx + 10, my + 34, g.resist < 40 ? pal::green : pal::lavender, 0.8f);

        const char* opts[3] = {"1. NAPOJ (DARMOWY STRZAL)", "2. ZAPROPOZUJ GRE", "3. ODEJDZ"};
        for (int i = 0; i < 3; ++i) {
            bool sel = (i == interactSel);
            Color tc = sel ? pal::gold : pal::cream;
            r.textSh(FontId::Small, opts[i], mx + 14, my + 50 + i * 13, tc, hexc(0x0e0819), 0.8f);
            if (sel) r.text(FontId::Small, ">>", mx + 6, my + 50 + i * 13, pal::gold, 0.8f);
        }
        r.text(FontId::Small, "STRZalki/WASD = WBIERZ   ENTER = AKCEPTUJ   ESC = ZAMKNIJ",
               mx + 8, my + mh - 9, pal::lavenderDim, 0.6f);
    }

    // Payment phase offer.
    if (payOpen) {
        int mx = 130, my = 100, mw = 220, mh = 70;
        r.rrect(mx + 2, my + 3, mw, mh, Color(3, 2, 8, 120));
        r.rrect(mx, my, mw, mh, pal::ink);
        r.rrect(mx + 1, my + 1, mw - 2, mh - 2, pal::gold3);
        r.rrect(mx + 2, my + 2, mw - 4, mh - 4, pal::plum2);
        r.textSh(FontId::Big, "POBIERZ PROWIZJE?", mx + 10, my + 8, pal::gold, hexc(0x0e0819));
        r.text(FontId::Small, phaseName(), mx + 10, my + 28, pal::cream, 0.8f);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "+$%d DO KASY", payAmount);
        r.textSh(FontId::Big, buf, mx + 10, my + 40, pal::gold, hexc(0x0e0819));
        r.text(FontId::Small, "C = ZBIERZ   ESC = ANULUJ", mx + 10, my + mh - 10, pal::lavenderDim, 0.6f);
    }

    // Mini-game overlay.
    if (miniActive) {
        drawMini();
    }

    // Escape status.
    if (escapeTriggered && !nightEnded) {
        r.textSh(FontId::Big, "EWAKUACJA - DO DRZWI!", 120.f, 130.f, pal::red, hexc(0x0e0819), 1.2f);
        r.text(FontId::Big, "EWAKUACJA - DO DRZWI!", 120.f, 130.f, pal::red, 1.2f);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "TORBA CIĘZKA: %.0f%%", bagWeight * 100.f);
        r.text(FontId::Small, buf, 160.f, 150.f, pal::cream, 0.8f);
    }
}

void Sim::drawMini() {
    int cx = 240, cy = 110;
    int cw = 100, ch = 130;
    // Two cards.
    auto drawCard = [&](int x, int y, int cardVal, bool reveal, const char* label) {
        r.rrect(x, y, (float)cw, (float)ch, pal::ink);
        r.frame(x, y, (float)cw, (float)ch, pal::gold, 2.f);
        r.rect(x + 2, y + 2, cw - 4, ch - 4, pal::cream);
        if (reveal) {
            char rank[2] = {rankChar(cardVal), 0};
            char suit[2] = {suitChar(cardVal), 0};
            Color suitCol = (cardVal & 1) ? pal::red : pal::ink;
            r.textSh(FontId::Big, rank, x + 6, y + 8, suitCol, hexc(0x0e0819), 1.0f);
            r.text(FontId::Big, rank, x + 6, y + 8, suitCol, 1.0f);
            r.text(FontId::Small, suit, x + cw - 14, y + ch - 14, suitCol, 0.8f);
            r.text(FontId::Small, suit, x + cw - 14, y + ch - 14, suitCol, 0.8f);
        } else {
            r.textSh(FontId::Big, "?", x + cw * 0.5f - 4, y + ch * 0.5f - 6, pal::gold, hexc(0x0e0819));
        }
        r.text(FontId::Small, label, x + 2, y + ch + 2, pal::lavender, 0.7f);
    };
    drawCard(cx - cw - 10, cy, miniPlayerCard, miniRevealed, "TY");
    drawCard(cx + 10, cy, miniGuestCard, miniRevealed, "GOSC");

    if (miniRevealed) {
        const char* res = miniResult == 1 ? "WYGRANA" : (miniResult == -1 ? "PRZEGRANA" : "REMIS");
        Color rc = miniResult == 1 ? pal::green : (miniResult == -1 ? pal::red : pal::lavender);
        r.textSh(FontId::Big, res, cx - 36, cy + ch + 24, rc, hexc(0x0e0819), 1.2f);
        r.text(FontId::Big, res, cx - 36, cy + ch + 24, rc, 1.2f);
        r.text(FontId::Small, "ENTER/SPACJA = NASTEPNA RUNDA   ESC = ZAMKNIJ", cx - 100, cy + ch + 46, pal::lavenderDim, 0.6f);
    } else {
        r.text(FontId::Small, "TALIA...", cx - 20, cy + ch + 10, pal::lavenderDim, 0.7f);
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
    r.text(FontId::Small, "TAKTYCZNY SYMULATOR SZMERANEGO KASYNA", 240.f, 106.f, pal::lavender, 0.8f, Align::Center);
    r.text(FontId::Small, "PIXEL ART 32X32  *  OPENGL  *  NEAREST NEIGHBOR", 240.f, 116.f, pal::lavenderDim, 0.7f, Align::Center);
    r.text(FontId::Small, "ZACZYNASZ Z ZEREM. ROZKRĘC ALGORITM, ZBIERAJ PROWIZJE, ZWIJ SIĘ PRZED POLICJA.",
           240.f, 128.f, pal::cream, 0.7f, Align::Center);
    // Player sprite preview.
    r.spr(texPlayerIdle, 224.f, 150.f);
    r.text(FontId::Small, "GRACZ", 240.f, 186.f, pal::gold, 0.8f, Align::Center);
    r.textSh(FontId::Big, "ENTER - START NOCY", 240.f, 214.f, pal::gold, hexc(0x0e0819), 1.2f, Align::Center);
    r.text(FontId::Big, "ENTER - START NOCY", 240.f, 214.f, pal::gold, 1.2f, Align::Center);
    r.text(FontId::Small, "ESC - WYJSCIE", 240.f, 240.f, pal::lavender, 0.9f, Align::Center);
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
        r.text(FontId::Small, "WBIERZ SCIEZKE KARIERY:", 240.f, y, pal::cream, 0.8f, Align::Center);
        y += 12;
        r.textSh(FontId::Big, "1. UNDERGROUND (ULICA)", 240.f - 100, y, pal::pink, hexc(0x0e0819), 0.9f, Align::Center);
        r.textSh(FontId::Big, "2. PRESTIZ (SALONY)", 240.f + 100, y, pal::cyan, hexc(0x0e0819), 0.9f, Align::Center);
        y += 34;
        r.text(FontId::Small, "1 = UNDERGROUND   2 = PRESTIZ", 240.f, y, pal::lavenderDim, 0.7f, Align::Center);
        y += 30;
    } else {
        const char* pname = path == Path::Underground ? "UNDERGROUND (ULICA)" : "PRESTIZ (SALONY)";
        std::snprintf(buf, sizeof(buf), "SCIEZKA: %s", pname);
        r.text(FontId::Small, buf, 240.f, y, pal::gold, 0.8f, Align::Center);
        y += 22;
        // Upgrades.
        r.text(FontId::Small, "ULEPSZENIA (KOSZT $):", 240.f, y, pal::cream, 0.8f, Align::Center);
        y += 14;
        struct Upg { const char* name; int cost; bool owned; };
        Upg upgs[3] = {
            {"WIĘKSZY PLECAK (-CIEZAR TORBY)", 300, hasBackpack},
            {"MAGNES DO STOLA (+PROWIZJA)", 500, rakeMagnet},
            {"ZAGLUSZACZ WI-FI (ODPORNOSC NA PSY)", 700, jammer},
        };
        for (auto& u : upgs) {
            std::snprintf(buf, sizeof(buf), "%s  $%d", u.name, u.cost);
            Color tc = u.owned ? pal::gold : ((cash >= u.cost) ? pal::cream : pal::lavenderDim);
            r.text(FontId::Small, buf, 80.f, y, tc, 0.75f);
            r.text(FontId::Small, u.owned ? "KUPIONE" : "KUP (K)", 360.f, y, pal::gold, 0.75f);
            y += 14;
        }
        y += 8;
    }

    r.textSh(FontId::Big, "ENTER - NASTEPNA NOC", 240.f, 238.f, pal::gold, hexc(0x0e0819), 1.0f, Align::Center);
    r.text(FontId::Big, "ENTER - NASTEPNA NOC", 240.f, 238.f, pal::gold, 1.0f, Align::Center);
    r.text(FontId::Small, "M = MUZYKA   ESC = MENU", 240.f, 260.f, pal::lavenderDim, 0.6f, Align::Center);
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
