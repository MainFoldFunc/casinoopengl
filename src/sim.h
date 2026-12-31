#pragma once
// House edge - top-down pixel art casino sim (GDD).
// Built on top of the existing OpenGL renderer / audio / input infrastructure.

#include "core.h"
#include "render.h"

#include <vector>
#include <string>
#include <array>
#include <functional>

class Audio;  // forward declared (reference member), full def in sim.cpp
struct Input; // defined in app.h

static constexpr float kTile = 32.0f;
static constexpr int kMapW = 20;   // tiles (matches assets/map_betatest/mapa_beta_test.tmx)
static constexpr int kMapH = 15;   // tiles
static constexpr float kWorldW = kMapW * kTile;
static constexpr float kWorldH = kMapH * kTile;

// Full night = 20:00 -> 04:00 = 8 hours = 480 game minutes.
static constexpr float kNightStartMin = 20.f * 60.f;
static constexpr float kNightEndMin = kNightStartMin + 480.f;
static constexpr float kMidnightMin = 24.f * 60.f;

// Fallback spawn (the real spawn is read from the Tiled "npcty" player object).
// The player's feet hitbox is a small box at the bottom of the 32x32 sprite so
// the character can stand right at the bottom edge of the card table.
static constexpr float kSpawnX = 303.667f;
static constexpr float kSpawnY = 132.667f;

struct Rectf {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
    bool intersects(const Rectf& o) const {
        return x < o.x + o.w && x + w > o.x && y < o.y + o.h && y + h > o.y;
    }
};

inline Rectf playerHitbox(float px, float py) {
    // Sprite is 32x32; the walkable feet box sits at the bottom edge.
    return Rectf{px + 6.f, py + 28.f, 20.f, 4.f};
}

enum class GuestState { Wander, Seat, Drink, Flee };

// Loot / valuables taken in payment phase 4.
enum class LootType { Electronics, Watch, Art, HotGoods, Chain, Keys };

struct LootItem {
    LootType type = LootType::Electronics;
    std::string name;
    int marketValue = 0;
    float weight = 0.08f;
    bool stolen = false;
};

struct Guest {
    float x = 0, y = 0;
    float vx = 0, vy = 0;
    GuestState state = GuestState::Wander;
    float stateT = 0;
    float homeX = 0, homeY = 0;   // wander anchor (sprite center)
    float seatX = 0, seatY = 0;   // table seat anchor (sprite center, from Tiled NPC object)
    int sprite = 0;               // 0..2 -> npc_1/npc_2/npc_3_base.png from Tiled tileset
    // attributes (0-100)
    int resist = 50;
    int intox = 0;
    int ego = 50;
    int trust = 60;
    int cash = 40;           // zloty w kieszeni
    int bankLimit = 140;     // limit BLIK/przelew
    int aggr = 50;           // aggression (Underground: fists)
    int aware = 50;          // spostrzegawczosc (spots cheating)
    bool freebet = false;    // freebet chip armed for next game
    bool narc = false;       // undercover / snitch tendency
    bool passedOut = false;  // corner-death incident
    Color col = pal::cream;
    float frame = 0;
    bool fleeing = false;
    float soberAcc = 0;   // fractional intoxication decay accumulator
};

// A sprite placed from the Tiled map (tile layer cell or tile object).
struct MapSprite {
    std::string source;
    int srcX = 0, srcY = 0, srcW = 0, srcH = 0;  // region inside the source texture
    float x = 0, y = 0, w = 0, h = 0;            // destination rect (post-rotation bounds)
    float rotation = 0.f;                        // degrees clockwise around Tiled bottom-left pivot
    Texture tex;
};

// Initial guest position taken from a Tiled NPC tile object.
struct NpcSpawn {
    float cx = 0, cy = 0;  // sprite center
    float topX = 0, topY = 0;
    int variant = 0;       // 0..2 -> npc_1/npc_2/npc_3
    std::string source;
};

class Sim {
public:
    Renderer& r;
    Audio& audio;
    Input& in;

    std::function<void(std::string, Color)> onToast;

    Rng fxRng{0x9E3779B9C0FFEEULL};

    // screens
    enum class Screen { Title, Night, DayAfter };
    Screen screen = Screen::Title;

    // --- shared textures (loaded once) ---
    Texture texPlayerIdle;
    Texture texPlayerWalk[4];
    Texture texNpc[3];

    // --- night state ---
    float gameMin = kNightStartMin;  // game minutes past 20:00
    float realAcc = 0.f;
    float timeScale = 4.5f;          // game minutes per real second
    bool nightActive = false;
    bool escapeTriggered = false;
    bool escaped = false;
    bool nightEnded = false;
    bool nightFailed = false;

    int cash = 0;          // physical cash on hand
    int rep = 0;           // general reputation
    int streetRep = 0;     // Underground respect
    int salonRep = 0;      // Prestige status
    int style = 50;        // Prestige style bar (0..100)
    int salTrust = 60;     // zaufanie sali

    // economy / meta progression
    int digital = 0;       // dirty transfer/crypto balance (must be laundered)
    int trail = 0;         // digital trail carried into next night suspicion
    int suspicion = 0;     // current night suspicion (0..100)
    int debt = 0;          // outstanding kreska risk
    int nightsPlayed = 0;
    int careerWins = 0;
    bool injured = false;  // slows player until doctor visit
    bool campaignOver = false;
    std::string gameOverReason;
    int lastLoss = 0;
    int lastBail = 0;
    bool lastArrest = false;
    bool lastLynch = false;
    int venue = 0;         // selected venue tier 0..3
    int maxVenue = 0;      // highest unlocked venue tier
    int dayPage = 0;       // Day-After tab: 0 upgrades, 1 deals, 2 crew/venue
    std::vector<LootItem> loot;

    enum class Path { None, Underground, Prestige };
    Path path = Path::None;

    // player
    float px = kSpawnX, py = kSpawnY;   // world pos (top-left of 32x32 sprite)
    float pSpeed = 96.f;
    int pDir = 0;                   // 0=right,1=down,2=left,3=up (walk anim)
    bool pMoving = false;
    float pAnim = 0.f;
    float bagWeight = 0.f;          // 0..1, slows movement (cash + loot)
    bool hasBackpack = false;       // upgrade: smaller bag weight
    bool rakeMagnet = false;        // upgrade: bigger rake
    bool jammer = false;            // upgrade: police/insta jammer
    bool hasTerminal = false;       // upgrade: straw-man terminal
    bool hasFakeBottles = false;    // upgrade: fake bottles
    bool hasBarman = false;         // crew: barman
    bool hasHypeMan = false;        // crew: hype-man
    bool hasBouncer = false;        // crew: bouncer
    bool hasDriver = false;         // crew: doorman / driver

    // world (geometry parsed from assets/map_betatest/mapa_beta_test.tmx)
    std::vector<Guest> guests;
    std::vector<Rectf> walls;
    Rectf table{};
    Rectf doors{};
    Rectf bar{};
    Rectf fuseBox{};
    Rectf balconyExit{};
    float spawnX = kSpawnX;
    float spawnY = kSpawnY;
    std::vector<MapSprite> floorSprites;
    std::vector<MapSprite> furnitureSprites;
    std::vector<MapSprite> decalSprites;
    std::vector<NpcSpawn> npcSpawns;

    // power cut / blackout
    float blackoutT = 0.f;
    float fuseCooldown = 0.f;

    // interaction menu
    int interactIdx = -1;
    bool interactOpen = false;
    int interactSel = 0;  // 0..5

    // mini-games
    enum class MiniType { HigherCard, SocialBet, Cups, Roulette };
    MiniType selectedGame = MiniType::HigherCard;
    bool miniActive = false;
    MiniType miniType = MiniType::HigherCard;
    int miniGuest = -1;
    int miniPot = 0;
    int miniPlayerCard = 0;
    int miniGuestCard = 0;
    bool miniRevealed = false;
    int miniResult = 0;  // -1 przegrana, 0 remis, 1 wygrana
    float miniT = 0.f;
    int miniPick = -1;
    int miniStage = 0;
    bool miniCheatQueued = false;
    bool miniCheatUsed = false;
    bool miniCheatCaught = false;
    std::string miniDesc;
    std::string miniResultText;
    int miniWinner = 0;  // for social bet
    int payGuest = -1;   // guest linked to the current payment offer

    // payment phase offer
    bool payOpen = false;
    int payPhase = 1;   // 1=rake,2=gotowka,3=BLIK,4=fanty/kreska
    int payAmount = 0;

    // incidents
    enum class Incident {
        None,
        LeftParty, CornerDeath, Thugs, NoGoods, Firecracker, HotLoot, Strobe, Fight,
        Suit, InstaLive, Mathematician, SponsorWife, BankBlock, Lawyer, ImageDisaster,
        GoldenMinute
    };
    float incidentT = 0.f;
    bool policeShout = false;
    float shoutT = 0.f;
    Incident activeIncident = Incident::None;
    Incident lastIncident = Incident::None;
    int incidentGuest = -1;
    int incidentGuest2 = -1;
    std::string incidentTitle;
    std::string incidentDesc;
    std::array<std::string, 3> incidentOpts;
    int incidentOptionCount = 0;
    float incidentTimer = 0.f;
    float incidentFullTime = 0.f;
    bool goldenMinuteDone = false;
    bool blackoutRigged = false;  // next mini-game guaranteed by enjoying blackout
    float tableClosedT = 0.f;     // temporarly closed table (undercover check)
    float incidentCooldown = 0.f;

    // misc timers / path mechanics
    float hypeT = 0.f;
    float styleT = 0.f;
    float midnightAcc = 0.f;
    int lastMinute = -1;
    float stimT = 0.f;
    bool stimUsed = false;

    // save system
    bool saveEnabled = false;
    bool saveFailed = false;
    std::string savePath = "house_edge.sav";

    Sim(Renderer& rr, Audio& au, Input& ii);

    void loadTextures();
    void generateMap();
    void spawnGuests();
    void startNight();
    void resetCampaign();

    void update(float dt);
    void updateNight(float dt);
    void updateDayAfter(float dt);

    void draw();
    void drawTitle();
    void drawNight();
    void drawWorld();
    void drawUI();
    void drawHUD();
    void drawDayAfter();
    void drawMini();

    // gameplay actions
    void interact();
    void closeInteract();
    void giveDrink(int g);
    void giveFreebet(int g);
    void pressureEgo(int g);
    void crowdHype();
    bool canGuestPlay(const Guest& g) const;
    void startMiniGame(int g);
    void startMiniGameWithType(int g, MiniType t);
    void updateMini(float dt);
    void finishMini();
    bool cheatAttempt(Guest& g, const char* what);
    void collectPayment();
    void collectLoot();
    void giveCredit();
    void offerPayment();
    void triggerEscape();
    void endNight(bool success);

    // incidents
    void startIncidentById(int id);
    void resolveIncident(int choice);
    void updateIncident(float dt);
    void maybeTriggerIncident();
    void goldenMinute();

    // persuasion / economy helpers
    int drinkCost() const;
    float computeBagWeight() const;
    void addLoot(LootType type, int marketValue);
    void fomoPulse(float cx, float cy, float radius, int dResist, int dEgo);
    std::string venueName() const;
    std::string roomName() const;
    float roomMuffle() const;
    int venueMultPct() const;

    // day-after actions
    bool tryBuyUpgrade(int idx);
    void sellLoot(int pawnOption);
    void launderMoney(int option);
    void callDoctor();
    bool tryHireCrew(int idx);
    bool trySelectVenue(int v);

    // save / load
    bool saveGame() const;
    bool saveGameTo(const std::string& path) const;
    bool loadGame();
    bool loadGameFrom(const std::string& path);

    // helpers
    std::string timeStr() const;
    std::string phaseName() const;
    bool playerCollides(float x, float y, float w, float h) const;
    bool collidesWithWalls(float x, float y, float w, float h) const;
    Color guestColor(const Guest& g) const;
    int nearestGuest(float cx, float cy, float maxDist) const;
};
