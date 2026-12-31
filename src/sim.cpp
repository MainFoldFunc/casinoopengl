#include "sim.h"
#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "audio.h"
#include "tmx.h"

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

std::string baseNameOf(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

struct ResolvedTile {
    std::string source;
    std::string tilesetName;
    int srcX = 0, srcY = 0, srcW = 0, srcH = 0;
    bool valid = false;
};

// Resolves a global tile id to its image (single-image atlas or image collection).
ResolvedTile resolveTile(const TmxMap& map, unsigned gid) {
    ResolvedTile out;
    if (!gid) return out;
    const TmxTileset* best = nullptr;
    for (const auto& ts : map.tilesets) {
        if (gid >= (unsigned)ts.firstgid && (!best || ts.firstgid > best->firstgid)) best = &ts;
    }
    if (!best) return out;
    int local = (int)gid - best->firstgid;
    auto it = best->tileImages.find(local);
    if (it != best->tileImages.end()) {
        const TmxTileImage& ti = it->second;
        out.source = ti.source;
        out.tilesetName = best->name;
        out.srcW = ti.width > 0 ? ti.width : best->tileWidth;
        out.srcH = ti.height > 0 ? ti.height : best->tileHeight;
        out.valid = !out.source.empty();
        return out;
    }
    if (!best->imageSource.empty()) {
        int cols = best->columns > 0 ? best->columns : 1;
        if (cols <= 0) cols = 1;
        int tx = local % cols;
        int ty = local / cols;
        out.source = best->imageSource;
        out.tilesetName = best->name;
        out.srcX = tx * best->tileWidth;
        out.srcY = ty * best->tileHeight;
        out.srcW = best->tileWidth;
        out.srcH = best->tileHeight;
        out.valid = out.srcW > 0 && out.srcH > 0;
    }
    return out;
}

// Converts a Tiled tile object into a world-space sprite. Tiled tile objects
// use a bottom-left anchor at (object.x, object.y) and rotate clockwise around
// that pivot, so rotated objects keep a well-defined axis-aligned bound rect.
void buildObjectSprite(const TmxObject& o, const ResolvedTile& tr, MapSprite& s) {
    s.source = tr.source;
    s.srcX = tr.srcX;
    s.srcY = tr.srcY;
    s.srcW = tr.srcW;
    s.srcH = tr.srcH;
    float sw = o.width > 0.f ? o.width : (float)tr.srcW;
    float sh = o.height > 0.f ? o.height : (float)tr.srcH;
    int turns = ((int)std::lround(o.rotation / 90.f) % 4 + 4) % 4;
    if (turns == 0) {
        s.x = o.x;
        s.y = o.y - sh;
        s.w = sw;
        s.h = sh;
    } else if (turns == 1) {
        s.x = o.x;
        s.y = o.y;
        s.w = sh;
        s.h = sw;
    } else if (turns == 2) {
        s.x = o.x - sw;
        s.y = o.y;
        s.w = sw;
        s.h = sh;
    } else {
        s.x = o.x - sh;
        s.y = o.y - sw;
        s.w = sh;
        s.h = sw;
    }
    s.rotation = o.rotation;
}

void drawMapSprite(Renderer& r, const MapSprite& s, Color tint) {
    if (s.tex.id == 0 || s.tex.w <= 0 || s.tex.h <= 0 || s.srcW <= 0 || s.srcH <= 0) return;
    float iw = 1.f / (float)s.tex.w;
    float ih = 1.f / (float)s.tex.h;
    float u0 = (float)s.srcX * iw;
    float v0 = (float)s.srcY * ih;
    float u1 = (float)(s.srcX + s.srcW) * iw;
    float v1 = (float)(s.srcY + s.srcH) * ih;
    int turns = ((int)std::lround(s.rotation / 90.f) % 4 + 4) % 4;
    if (turns == 0) {
        r.quad(s.tex, s.x, s.y, s.w, s.h, u0, v0, u1, v1, tint);
    } else {
        r.quadRot(s.tex, s.x, s.y, s.w, s.h, u0, v0, u1, v1, turns, tint);
    }
}

// ---------------------------------------------------------------------------
// Story text helpers (Karta 1 + Karta 2 prologue, Polish with diacritics)
// ---------------------------------------------------------------------------
size_t utf8Count(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

std::vector<std::string> wrapStory(const std::string& text, size_t maxCols = 96) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        std::string para = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        std::string line;
        size_t lineCols = 0;
        size_t i = 0;
        while (i < para.size()) {
            while (i < para.size() && para[i] == ' ') ++i;
            size_t j = i;
            while (j < para.size() && para[j] != ' ') ++j;
            if (j == i) break;
            std::string word = para.substr(i, j - i);
            size_t wl = utf8Count(word);
            if (line.empty()) {
                line = word;
                lineCols = wl;
            } else if (lineCols + 1 + wl <= maxCols) {
                line += " ";
                line += word;
                lineCols += 1 + wl;
            } else {
                out.push_back(line);
                line = word;
                lineCols = wl;
            }
            i = j;
        }
        if (!line.empty()) out.push_back(line);
        if (end == std::string::npos) break;
        start = end + 1;
        if (start >= text.size()) break;
    }
    return out;
}

struct StoryBuilder {
    std::vector<StoryPage>& out;
    std::string chapter;
    Color accent;
    StoryPage cur;
    int lineCount = 0;
    int maxLines = 15;

    StoryBuilder(std::vector<StoryPage>& o, const std::string& ch, Color ac) : out(o), chapter(ch), accent(ac) {}

    void flush() {
        if (cur.lines.empty()) return;
        cur.chapter = chapter;
        cur.accent = accent;
        out.push_back(cur);
        cur = StoryPage{};
        lineCount = 0;
    }
    void ensure(int need) {
        if (lineCount + need > maxLines && !cur.lines.empty()) flush();
    }
    void blank() {
        if (cur.lines.empty()) return;
        ensure(1);
        cur.lines.push_back({"", pal::cream, false});
        lineCount++;
    }
    void paragraph(const std::string& text, Color col = pal::cream, bool trailingBlank = true) {
        for (const auto& line : wrapStory(text)) {
            ensure(1);
            cur.lines.push_back({line, col, false});
            lineCount++;
        }
        if (trailingBlank) blank();
    }
    void big(const std::string& text, Color col = pal::gold) {
        ensure(1);
        cur.lines.push_back({text, col, true});
        lineCount++;
    }
    void speaker(const std::string& name, const std::string& text, Color nameCol = pal::gold,
                 Color textCol = pal::cream) {
        auto lines = wrapStory(text);
        if (lineCount + 1 + (lines.empty() ? 0 : 1) > maxLines && !cur.lines.empty()) flush();
        cur.lines.push_back({name, nameCol, true});
        lineCount++;
        for (const auto& line : lines) {
            ensure(1);
            cur.lines.push_back({line, textCol, false});
            lineCount++;
        }
        blank();
    }
    void done() { flush(); }
};

const std::vector<std::string>& prologueParagraphs() {
    static const std::vector<std::string> p = {
        R"TXT(-M…Miriam… - imię wymsknęło mi się z ust przypadkiem, nie opuściło moich ust od prawie ponad roku… od czasu jej pogrzebu.)TXT",
        R"TXT(Wypiłem trochę sporo dzisiaj, ostatnio sporo piję i nie jestem w stanie przestać, po śmierci mojej ukochanej Miriam moje życie straciło sens i pogrążyłem się w uzależnieniu iii… przepijam każdą wypłatę ale no wracając do Miriam.)TXT",
        R"TXT(Miriam była najpiękniejszą kobietą jaką kiedykolwiek widziałem, miała przecudne rude falowane włosy, niebieskie niczym letnie niebo oczy i przecudne piegi na nosie… ah jak ja za nią tęsknię.)TXT",
        R"TXT(Poznaliśmy się jak mieliśmy po 16 lat, pomogłem jej sięgnąć picie z górnej półki w sklepie na naszym osiedlu, nigdy wcześniej jej nie widziałem lecz od tamtego momentu zakochałem się, codziennie przychodziłem do tego sklepu tylko by popatrzeć na nią chociaż przez minutę z nadzieją, że mnie nie zauważy lecz końcowo zaczęliśmy rozmawiać a po paru miesiącach zgodziła się zostać moją dziewczyną.)TXT",
        R"TXT(Jak skończyliśmy 19 lat wynajęliśmy przytulną kawalerkę, mała i ciasna ale nasza, życie z nią było cudowne, po ciężkiej pracy jej śmiech rozświetlał mi dzień a objęcie ramion uspokajał natrętne myśli.)TXT",
        R"TXT(Jak skończyła 21 lat zachorowała, nowotwór mózgu lecz nie poddawała się, codziennie udawała że nie umiera powoli a ja nie miałem jak temu zapobiec, codziennie oglądałem jak miłość mojego życia umiera przed moimi oczami.)TXT",
        R"TXT(Dwa lata później zmarła, 23 lipca w dzień moich 23 urodzin, od tej pory nienawidzę ich.)TXT",
        R"TXT(Po śmierci Miriam popadłem w depresję i pogrążyłem się w alkoholu.)TXT",
        R"TXT(Teraz wspominając ją mam 25 lat, jest 23 lipca… moje urodziny a jej druga rocznica śmierci a ja leżę zachlany na stole w barze a mój kumpel Aiden próbuje mnie obudzić.)TXT",
        R"TXT(-Matt do cholery wstawaj ludzie się patrzą do kurwy! - mówi potrząsając moim ramieniem.)TXT",
        R"TXT(-Kurwa spierdalaj… gdzie Miriam…? - taaaa jestem tak schlany, że zapomniałem o tym że nie ma jej już 2 lata. Aiden uciszył się na moment, mam zamknięte oczy ale wiem że popatrzył na mnie tym swoim smutnym wzrokiem.)TXT",
        R"TXT(-Wracajmy do domu stary… - i wziął mnie pod ramię i zaprowadził do mojej kawalerki, która nadal była urządzona tak jak moja Miriam zaplanowała.)TXT",
    };
    return p;
}

void buildOpeningPages(std::vector<StoryPage>& out) {
    {
        StoryBuilder b(out, "KARTA 2 - PROLOG", pal::gold);
        b.big("MATTHIAS - WSPOMNIENIE MIRIAM", pal::pink);
        b.blank();
        for (const auto& para : prologueParagraphs()) b.paragraph(para);
        b.done();
    }
    {
        StoryBuilder b(out, "DOMÓWKA U ZIOMKA - rok później", pal::gold);
        b.big("KARTA 1 - PIERWSZY POZIOM", pal::pink);
        b.paragraph(R"TXT(Minął rok. Matthias nadal pije, ale wstał z baru i wrócił do swojej kawalerki, w której wszystko przypomina Miriam. Nie potrafi jeszcze żyć bez niej, ale nauczył się wstawać rano.)TXT");
        b.paragraph(R"TXT(Kuba to ziomek Matthiasa z osiedla, przyjaciel z dzieciństwa. Od śmierci Miriam próbuje wyciągać go z domu. Tym razem nie przyjął odmowy i zaciągnął go na domówkę do swojego mieszkania.)TXT");
        b.paragraph(R"TXT(Domówka u ziomka to stary kawalerski flat Kuby, kilka butelek, głośna muzyka i stół zastawiony kartami. Matthias nie planował grać. W kurtce od miesięcy nosił starą talię kart jeszcze z czasów Miriam. Dziś pierwszy raz od roku wyjął ją, gdy Kuba poprosił go, żeby usiadł przy stole i rozdał karty.)TXT");
        b.paragraph(R"TXT(Tak zaczyna się pierwsza noc Matthiasa za stołem. Matthias ma 28 lat.)TXT");
        b.speaker("KUBA", R"TXT(Stary, tylko ty tu umiesz rozdawać. Zrób to dla mnie, dobrze? Tylko bez głupot, to tylko karty.)TXT", pal::cyan);
        b.speaker("MATTHIAS", R"TXT(Nie wiem, czy jeszcze pamiętam, jak się tasuje. Ale... daj mi tę talię.)TXT", pal::cream);
        b.big("POSTACIE NA DOMÓWCE", pal::pink);
        b.paragraph(R"TXT(JONAS - niemiecki inwestor, chętny do gier na duże stawki, lecz bardzo ostrożny, obserwator.)TXT", pal::gold);
        b.paragraph(R"TXT(DMITRIJ - lokalny dres. Nikt go nie prosił, a się pojawił. Wielkie ego, chętny do bicia się, lecz nieostrożny.)TXT", pal::gold);
        b.paragraph(R"TXT(Po nocy Matthias dostanie telefon od jednego z nich z prośbą o poprowadzenie gier. O tym, kto zadzwoni, zdecyduje to, kto więcej wygrał i komu Matthias bardziej się przypodoba. Ten wybór otworzy ścieżkę Underground albo Salony.)TXT");
        b.done();
    }
}

void buildUndergroundPages(std::vector<StoryPage>& out) {
    StoryBuilder b(out, "ŚCIEŻKA UNDERGROUND - GARAŻ POD BLOKAMI", pal::pink);
    b.big("PIERWSZE MIEJSCE: GARAŻ POD BLOKAMI", pal::gold);
    b.paragraph(R"TXT(Pierwsze miejsce na tej ścieżce to garaż pod blokami. Betonowe ściany, stary stół, narzędzia pod ścianą i tania wódka w plastikowych kubkach. Bez kelnerów, bez garniturów, bez świadków. Tutaj gra się szybko i na gotówkę.)TXT");
    b.speaker("DMITRIJ", R"TXT(Witaj w moim drugim domu, młody. Nic się nie zmienia, tylko inne miejsce. Siadaj, pokaż, co potrafisz.)TXT", pal::pink);
    b.big("POSTACIE ISTOTNE W GARAŻU", pal::pink);
    b.paragraph(R"TXT(DMITRIJ - nic się nie zmienia, tylko w innym miejscu.)TXT", pal::gold);
    b.paragraph(R"TXT(PETER - znajomy Dmitrija. Podobnie jak on egoistyczny, a po procentach bardzo nierozsądny.)TXT", pal::gold);
    b.paragraph(R"TXT(CHRISTOPHER - szwagier Petera. Zaproszony tutaj, przychodzi z nadzieją na wygraną.)TXT", pal::gold);
    b.paragraph(R"TXT(Tania wódka leje się strumieniami, a przy stole słychać tylko szelest kart i nerwowe śmiechy. Tej nocy Matthias przekona się, kto naprawdę trzyma nerwy na wodzy.)TXT");
    b.done();
}

void buildSalonyPages(std::vector<StoryPage>& out) {
    StoryBuilder b(out, "ŚCIEŻKA SALONY - MAŁA GALA CHARYTATYWNA", pal::cyan);
    b.big("PIERWSZE MIEJSCE: MAŁA GALA CHARYTATYWNA", pal::gold);
    b.paragraph(R"TXT(Mała gala charytatywna finansowana przez Jonasa odbywa się w bocznym salonie starego hotelu. Oficjalnie zbiera pieniądze na oddział dziecięcej onkologii - Jonas mówi, że to sprawa osobista i nie znosi pytań.)TXT");
    b.paragraph(R"TXT(Eleganccy goście sączą szampana, licytują obrazy i udają, że nie widzą, jak część z nich znika za drzwiami do bocznego pokoju. Tam stoi stół do gry, stawki są znacznie większe, a dyskrecja jest warunkiem wstępu. Jonas potrzebuje kogoś, kto poprowadzi ten stół.)TXT");
    b.speaker("JONAS", R"TXT(Dobrze, że przyszedłeś. Na sali wszyscy są dla szczytnego celu. W bocznym pokoju liczy się tylko to, kto dobrze rozdaje i milczy.)TXT", pal::cyan);
    b.big("POSTACIE ISTOTNE NA GALI", pal::pink);
    b.paragraph(R"TXT(JONAS - ten sam co wcześniej. Niemiecki inwestor, ostrożny obserwator.)TXT", pal::gold);
    b.paragraph(R"TXT(KEN - brytyjski kierowca wyścigowy z za dużą wypłatą i dużą chęcią do kłótni.)TXT", pal::gold);
    b.paragraph(R"TXT(MARGARET - właścicielka firmy taksówkarskiej. Bardzo lubi szampan.)TXT", pal::gold);
    b.paragraph(R"TXT(W blasku żyrandoli i kieliszków Matthias wchodzi do świata, w którym jedna noc może zmienić nazwisko. Wystarczy, że nikt nie zauważy, kto naprawdę rozdaje karty.)TXT");
    b.done();
}

// ---------------------------------------------------------------------------
// Poker hand evaluation (7-card Hold'em best 5 of 7).
// Card encoding: (rank << 2) | suit; rank 2..14, suit 0=S 1=H 2=D 3=C.
// Score layout: category * 15^5 + five base-15 tiebreak ranks.
// Categories: 0 high card, 1 pair, 2 two pair, 3 trips, 4 straight,
//             5 flush, 6 full house, 7 quads, 8 straight flush.
// ---------------------------------------------------------------------------
int encodePokerScore(int cat, std::initializer_list<int> ks) {
    int vals[5] = {0, 0, 0, 0, 0};
    int i = 0;
    for (int k : ks) {
        if (i < 5) vals[i++] = k;
    }
    int score = cat;
    for (int j = 0; j < 5; ++j) score = score * 15 + vals[j];
    return score;
}

int evalPokerFive(const int* cards) {
    int ranks[5];
    int counts[15] = {0};
    int suits[4] = {0};
    for (int i = 0; i < 5; ++i) {
        ranks[i] = cards[i] >> 2;
        int suit = cards[i] & 3;
        ++counts[ranks[i]];
        ++suits[suit];
    }
    bool flush = false;
    for (int s = 0; s < 4; ++s)
        if (suits[s] == 5) flush = true;

    int unique[5];
    int nUnique = 0;
    for (int r = 14; r >= 2; --r)
        if (counts[r] > 0) unique[nUnique++] = r;

    bool straight = false;
    int straightHigh = 0;
    if (nUnique == 5) {
        bool run = true;
        for (int i = 1; i < 5; ++i)
            if (unique[i - 1] - unique[i] != 1) run = false;
        if (run) {
            straight = true;
            straightHigh = unique[0];
        } else if (unique[0] == 14 && unique[1] == 5 && unique[2] == 4 &&
                   unique[3] == 3 && unique[4] == 2) {
            straight = true;  // wheel A-2-3-4-5
            straightHigh = 5;
        }
    }

    int four = 0;
    int tripRanks[2] = {0, 0};
    int pairRanks[2] = {0, 0};
    int nTrip = 0, nPair = 0;
    for (int r = 14; r >= 2; --r) {
        if (counts[r] == 4) {
            four = r;
        } else if (counts[r] == 3) {
            if (nTrip < 2) tripRanks[nTrip++] = r;
        } else if (counts[r] == 2) {
            if (nPair < 2) pairRanks[nPair++] = r;
        }
    }

    if (straight && flush) return encodePokerScore(8, {straightHigh});
    if (four) {
        int kicker = 0;
        for (int r = 14; r >= 2; --r)
            if (r != four && counts[r] > 0) { kicker = r; break; }
        return encodePokerScore(7, {four, kicker});
    }
    if (nTrip >= 1 && (nPair >= 1 || nTrip >= 2)) {
        int trip = tripRanks[0];
        int pair = nPair >= 1 ? pairRanks[0] : tripRanks[1];
        if (nTrip >= 2 && tripRanks[1] > pair) pair = tripRanks[1];
        return encodePokerScore(6, {trip, pair});
    }
    if (flush) {
        return encodePokerScore(5, {unique[0], unique[1], unique[2], unique[3], unique[4]});
    }
    if (straight) return encodePokerScore(4, {straightHigh});
    if (nTrip == 1) {
        int k1 = 0, k2 = 0;
        for (int r = 14; r >= 2; --r) {
            if (counts[r] == 1) {
                if (!k1) k1 = r;
                else if (!k2) k2 = r;
            }
        }
        return encodePokerScore(3, {tripRanks[0], k1, k2});
    }
    if (nPair >= 2) {
        int kicker = 0;
        for (int r = 14; r >= 2; --r)
            if (counts[r] == 1) { kicker = r; break; }
        return encodePokerScore(2, {pairRanks[0], pairRanks[1], kicker});
    }
    if (nPair == 1) {
        int ks[3] = {0, 0, 0};
        int n = 0;
        for (int r = 14; r >= 2; --r)
            if (counts[r] == 1 && n < 3) ks[n++] = r;
        return encodePokerScore(1, {pairRanks[0], ks[0], ks[1], ks[2]});
    }
    return encodePokerScore(0, {unique[0], unique[1], unique[2], unique[3], unique[4]});
}

int evalPokerBest(const int* cards, int n) {
    int best = -1;
    for (int a = 0; a < n - 4; ++a)
        for (int b = a + 1; b < n - 3; ++b)
            for (int c = b + 1; c < n - 2; ++c)
                for (int d = c + 1; d < n - 1; ++d)
                    for (int e = d + 1; e < n; ++e) {
                        int five[5] = {cards[a], cards[b], cards[c], cards[d], cards[e]};
                        best = std::max(best, evalPokerFive(five));
                    }
    return best;
}

}  // namespace

Sim::Sim(Renderer& rr, Audio& au, Input& ii) : r(rr), audio(au), in(ii) {
    // Fallback table; generateMap() replaces it with the Tiled "meble" tile.
    table = {256.f, 75.f, 128.f, 85.f};
    bar = {};

    // Exit doors on the right wall, vertically centred (in-bounds for 20x15).
    doors = {592.f, 200.f, 48.f, 80.f};

    generateMap();
    px = spawnX;
    py = spawnY;
    spawnGuests();
}

void Sim::loadTextures() {
    texPlayerIdle = r.loadTexture("player_walk/player_base.png");
    texPlayerWalk[0] = r.loadTexture("player_walk/walking_animation/player_base1.png");
    texPlayerWalk[1] = r.loadTexture("player_walk/walking_animation/player_base2.png");
    texPlayerWalk[2] = r.loadTexture("player_walk/walking_animation/player_base3.png");
    texPlayerWalk[3] = r.loadTexture("player_walk/walking_animation/player_base4.png");

    std::map<std::string, Texture> cache;
    auto texFor = [&](const std::string& source) -> Texture {
        if (source.empty()) return Texture{};
        auto it = cache.find(source);
        if (it != cache.end()) return it->second;
        Texture t = r.loadTexture(source);
        cache[source] = t;
        return t;
    };
    for (auto& s : floorSprites) s.tex = texFor(s.source);
    for (auto& s : furnitureSprites) s.tex = texFor(s.source);
    for (auto& s : decalSprites) s.tex = texFor(s.source);

    std::string npcSource[3];
    for (const auto& n : npcSpawns) {
        if (n.variant >= 0 && n.variant < 3 && npcSource[n.variant].empty()) {
            npcSource[n.variant] = n.source;
        }
    }
    for (int i = 0; i < 3; ++i) {
        if (!npcSource[i].empty()) {
            texNpc[i] = texFor(npcSource[i]);
        } else {
            char name[64];
            std::snprintf(name, sizeof(name), "npc/npc_%d_base.png", i + 1);
            texNpc[i] = texFor(name);
        }
    }
}

void Sim::generateMap() {
    floorSprites.clear();
    furnitureSprites.clear();
    decalSprites.clear();
    npcSpawns.clear();
    walls.clear();
    table = {256.f, 75.f, 128.f, 85.f};
    spawnX = kSpawnX;
    spawnY = kSpawnY;

    std::string tmxPath = findAsset("map_betatest/mapa_beta_test.tmx");
    TmxMap map;
    if (!tmxPath.empty() && loadTmxMap(tmxPath, map)) {
        // Tile layers: "meble" is the furniture layer, the rest is the floor.
        // Tiled anchors a tile image's bottom-left corner to the cell's
        // bottom-left, which matters for the 128x85 card table tile.
        for (const auto& layer : map.tileLayers) {
            bool isFurniture = layer.name.find("meble") != std::string::npos;
            for (int ty = 0; ty < layer.height; ++ty) {
                for (int tx = 0; tx < layer.width; ++tx) {
                    unsigned gid = layer.gids[(size_t)ty * (size_t)layer.width + (size_t)tx];
                    if (!gid) continue;
                    ResolvedTile tr = resolveTile(map, gid);
                    if (!tr.valid) continue;
                    MapSprite s;
                    s.source = tr.source;
                    s.srcX = tr.srcX;
                    s.srcY = tr.srcY;
                    s.srcW = tr.srcW;
                    s.srcH = tr.srcH;
                    s.w = (float)tr.srcW;
                    s.h = (float)tr.srcH;
                    s.x = (float)tx * (float)map.tileWidth;
                    s.y = (float)(ty + 1) * (float)map.tileHeight - s.h;
                    if (isFurniture) {
                        furnitureSprites.push_back(s);
                        std::string base = baseNameOf(tr.source);
                        if (base.find("card_table") != std::string::npos || tr.tilesetName == "Meble") {
                            table = {s.x, s.y, s.w, s.h};
                        } else {
                            walls.push_back({s.x, s.y, s.w, s.h});
                        }
                    } else {
                        floorSprites.push_back(s);
                    }
                }
            }
        }

        // Object layers: "npcty" has NPCs + the player spawn, "decale" has decals.
        bool foundPlayer = false;
        float mapPlayerX = 0.f, mapPlayerY = 0.f;
        for (const auto& ol : map.objectLayers) {
            bool isNpc = ol.name.find("npc") != std::string::npos;
            bool isDecal = ol.name.find("decal") != std::string::npos;
            if (!isNpc && !isDecal) continue;
            for (const auto& o : ol.objects) {
                if (!o.gid) continue;
                ResolvedTile tr = resolveTile(map, o.gid);
                if (!tr.valid) continue;
                MapSprite s;
                buildObjectSprite(o, tr, s);
                if (isNpc) {
                    std::string base = baseNameOf(tr.source);
                    bool isPlayer = base.find("player") != std::string::npos ||
                                    tr.tilesetName == "main character";
                    if (isPlayer) {
                        if (!foundPlayer) {
                            mapPlayerX = s.x;
                            mapPlayerY = s.y;
                            foundPlayer = true;
                        }
                    } else {
                        NpcSpawn n;
                        n.cx = s.x + s.w * 0.5f;
                        n.cy = s.y + s.h * 0.5f;
                        n.topX = s.x;
                        n.topY = s.y;
                        if (base.find("npc_2") != std::string::npos) n.variant = 1;
                        else if (base.find("npc_3") != std::string::npos) n.variant = 2;
                        else n.variant = 0;
                        n.source = tr.source;
                        npcSpawns.push_back(n);
                    }
                } else {
                    decalSprites.push_back(s);
                }
            }
        }
        if (foundPlayer) {
            spawnX = mapPlayerX;
            spawnY = mapPlayerY;
        } else {
            spawnX = table.x + table.w * 0.5f - 16.f;
            spawnY = table.y + table.h - 28.f;
        }
    } else {
        spawnX = table.x + table.w * 0.5f - 16.f;
        spawnY = table.y + table.h - 28.f;
    }

    // Safety: if the map player object would start inside solid geometry,
    // nudge the spawn down until the feet hitbox is clear.
    for (int i = 0; i < 128; ++i) {
        Rectf hb = playerHitbox(spawnX, spawnY);
        if (!playerCollides(hb.x, hb.y, hb.w, hb.h)) break;
        spawnY += 0.5f;
    }
}

void Sim::spawnGuests() {
    guests.clear();
    // Guests are anchored at the Tiled NPC tile objects around the table.
    // homeX/homeY/seatX/seatY are CENTER coordinates; sprite top-left is center - 16.
    static const Color cols[10] = {
        pal::pink, pal::cyan, pal::mint, pal::gold, pal::lavender,
        hexc(0xff8a65), hexc(0x64b5f6), hexc(0xffab40), hexc(0xce93d8), hexc(0x80deea),
    };
    for (size_t i = 0; i < npcSpawns.size(); ++i) {
        const NpcSpawn& n = npcSpawns[i];
        int ii = (int)i;
        Guest g;
        g.homeX = n.cx;
        g.homeY = n.cy;
        g.x = n.topX;
        g.y = n.topY;
        g.seatX = n.cx;
        g.seatY = n.cy;
        g.sprite = n.variant;
        g.resist = 30 + (ii * 7) % 55;   // 30..~84
        g.intox = 0;
        g.ego = 35 + (ii * 11) % 50;     // 35..~84
        g.trust = 50 + (ii * 9) % 40;
        g.cash = 20 + (ii * 13) % 90;    // 20..~110
        g.bankLimit = 100 + (ii * 37) % 200;
        g.col = cols[i % 10];
        guests.push_back(g);
    }
    if (guests.empty()) {
        // Map failed to load: keep the game playable with one fallback guest.
        Guest g;
        g.homeX = table.x + table.w * 0.5f;
        g.homeY = table.y + table.h + 24.f;
        g.x = g.homeX - 16.f;
        g.y = g.homeY - 16.f;
        g.seatX = g.homeX;
        g.seatY = g.homeY;
        g.sprite = 0;
        g.col = cols[0];
        guests.push_back(g);
    }
}

void Sim::assignStoryRoles() {
    nightVenue = path == Path::None ? 0 : (path == Path::Underground ? 1 : 2);
    for (auto& g : guests) {
        g.storyRole = StoryRole::Extra;
        g.storyName.clear();
        g.storyDesc.clear();
    }
    auto setRole = [&](int idx, StoryRole role, const char* name, const char* desc) {
        if (idx < 0 || idx >= (int)guests.size()) return;
        guests[idx].storyRole = role;
        guests[idx].storyName = name;
        guests[idx].storyDesc = desc;
    };
    if (nightVenue == 0) {
        // Domówka u ziomka: Jonas and Dmitrij are the two named guests.
        setRole(4, StoryRole::Jonas, "JONAS",
                "NIEMIECKI INWESTOR. CHĘTNY DO GIER NA DUŻE STAWKI, LECZ BARDZO OSTROŻNY, OBSERWATOR.");
        setRole(1, StoryRole::Dmitrij, "DMITRIJ",
                "LOKALNY DRES. NIKT GO NIE PROSIŁ, A SIĘ POJAWIŁ. WIELKIE EGO, CHĘTNY DO BICIA SIĘ, LECZ NIEOSTROŻNY.");
        for (size_t i = 0; i < guests.size(); ++i) {
            if (guests[i].storyName.empty()) {
                guests[i].storyName = "GOŚĆ DOMÓWKI";
                guests[i].storyDesc = "ZNAJOMY KUBY. PRZYSZEDŁ NA DOMÓWKĘ I ZOSTAŁ PRZY STOLE.";
            }
        }
    } else if (nightVenue == 1) {
        // Underground: garage under the blocks.
        setRole(4, StoryRole::Dmitrij, "DMITRIJ",
                "NIC SIĘ NIE ZMIENIA, TYLKO W INNYM MIEJSCU.");
        setRole(0, StoryRole::Peter, "PETER",
                "ZNAJOMY DMITRIJA. PODOBNIE JAK ON EGOISTYCZNY, A PO PROCENTACH BARDZO NIEROZSĄDNY.");
        setRole(2, StoryRole::Christopher, "CHRISTOPHER",
                "SZWAGIER PETERA. ZAPROSZONY TUTAJ, PRZYCHODZI Z NADZIEJĄ NA WYGRANĄ.");
        for (size_t i = 0; i < guests.size(); ++i) {
            if (guests[i].storyName.empty()) {
                guests[i].storyName = "BYWALEC Z GARAŻU";
                guests[i].storyDesc = "KOLEGA DMITRIJA. PRZYSZEDŁ NA GRĘ I TANIĄ WÓDKĘ.";
            }
        }
    } else {
        // Salony: small charity gala funded by Jonas.
        setRole(4, StoryRole::Jonas, "JONAS",
                "TEN SAM CO WCZEŚNIEJ. NIEMIECKI INWESTOR, OSTROŻNY OBSERWATOR.");
        setRole(1, StoryRole::Ken, "KEN",
                "BRYTYJSKI KIEROWCA WYŚCIGOWY Z ZA DUŻĄ WYPŁATĄ I DUŻĄ CHĘCIĄ DO KŁÓTNI.");
        setRole(2, StoryRole::Margaret, "MARGARET",
                "WŁAŚCICIELKA FIRMY TAKSÓWKARSKIEJ. BARDZO LUBI SZAMPAN.");
        for (size_t i = 0; i < guests.size(); ++i) {
            if (guests[i].storyName.empty()) {
                guests[i].storyName = "GOŚĆ GALI";
                guests[i].storyDesc = "ZAPROSZONY NA GALĘ CHARYTATYWNĄ. DYSKRECJA I DUŻE STAWKI.";
            }
        }
    }
}

void Sim::setupVenueDialogues() {
    tableDialogues.clear();
    dialogueIdx = 0;
    dialogueTimer = 4.0f;
    dialogueShowT = 0.f;
    dialogueSpeaker.clear();
    dialogueText.clear();
    if (nightVenue == 0) {
        tableDialogues = {
            {"JONAS", "Obserwuję twoje ręce od pierwszego rozdania. Karty układasz jak ktoś, kto wie, co robi."},
            {"DMITRIJ", "Bo wie. Tylko po co od razu mówić o tym na głos? Ja tu przyszedłem wygrać, a nie filozofować."},
            {"JONAS", "Ostrożność nie jest strachem. To po prostu rachunek zysków i strat."},
            {"DMITRIJ", "Mówisz jak na gali, a siedzisz na domówce na osiedlu. Zabawny z ciebie gość, Jonas."},
            {"JONAS", "Wkrótce organizuję małą galę charytatywną. Eleganccy ludzie, duże stawki, dyskrecja. Ktoś taki jak on mógłby tam poprowadzić stół."},
            {"DMITRIJ", "A ja znam garaż pod blokami, gdzie nikt nie pyta o garnitur. Tylko o to, czy umiesz się bić i czy masz wódkę."},
            {"GOŚĆ DOMÓWKI", "Matthias, stary, Kuba mówił, że od roku nie ruszałeś kart. Dziś pierwszy raz widzę, jak się uśmiechasz."},
            {"DMITRIJ", "Jak wygrasz więcej niż ja, to może cię zaproszę. Jak przegrasz... to też, ale będziesz mi winny."},
        };
    } else if (nightVenue == 1) {
        tableDialogues = {
            {"DMITRIJ", "Garaż jak garaż. Stary stół, narzędzia pod ścianą, wódka w plastikowym kubku. Tu nic się nie zmienia, tylko miejsce inne."},
            {"PETER", "Dmitrij, mój drogi, po dwóch setkach każdy jest mistrzem blefu. Nalej i patrz, jak wygrywam."},
            {"CHRISTOPHER", "Peter, to moja ostatnia kasa w tym miesiącu. Obiecałem żonie, że wrócę z wygraną."},
            {"DMITRIJ", "Szwagier się boi? Nic dziwnego. Peter po procentach nie myśli, a ty za niego płacisz."},
            {"PETER", "Ktoś tu wygra, ktoś straci. Taka robota. Prawda, rozdający?"},
            {"CHRISTOPHER", "Tylko dobrze tasuj. Chcę chociaż raz zobaczyć, jak szczęście działa na moją stronę."},
        };
    } else {
        tableDialogues = {
            {"JONAS", "Gala ma zbierać pieniądze na oddział dziecięcy. Oficjalnie wszyscy są tu dla szczytnego celu."},
            {"KEN", "A potem schodzimy do bocznego pokoju i nagle szczytny cel ma procent od puli. Brytyjczycy nazywają to pragmatyzmem."},
            {"MARGARET", "Ken, przestań się kłócić. Wypij szampana i przegraj z klasą. Inaczej twoja pensja kierowcy pójdzie na moje taksówki."},
            {"KEN", "Moja pensja jest za duża, żeby przegrać z taksówkarzem. I za mała, żeby milczeć, kiedy się nudzę."},
            {"JONAS", "Matthias, tutaj liczy się dyskrecja. Ci ludzie mają pieniądze i reputację, a jedna noc może zbudować albo zniszczyć twoje nazwisko."},
            {"MARGARET", "Jeszcze szampana! I podaj karty, młody człowieku. Zobaczymy, czy masz szczęście do bogatych pań."},
        };
    }
}

int Sim::chooseCaller() const {
    int js = jonasWon + jonasFavor * 15;
    int ds = dmitrijWon + dmitrijFavor * 15;
    return ds > js ? (int)StoryRole::Dmitrij : (int)StoryRole::Jonas;
}

std::string Sim::venueLabel() const {
    if (path == Path::Underground) return "GARAŻ POD BLOKAMI";
    if (path == Path::Prestige) return "MAŁA GALA CHARYTATYWNA";
    return "DOMÓWKA U ZIOMKA";
}

std::string Sim::guestStoryName(const Guest& g) const {
    return g.storyName.empty() ? std::string("GOŚĆ") : g.storyName;
}

void Sim::startNight() {
    screen = Screen::Night;
    dayStoryActive = false;
    dayStoryPage = 0;
    if (path == Path::None) {
        jonasFavor = dmitrijFavor = 0;
        jonasWon = dmitrijWon = 0;
        lastCallerRole = (int)StoryRole::Jonas;
    }
    gameMin = kNightStartMin;
    realAcc = 0.f;
    nightActive = true;
    escapeTriggered = false;
    escaped = false;
    nightEnded = false;
    nightFailed = false;
    interactOpen = false;
    interactIdx = -1;
    interactSel = 0;
    miniActive = false;
    miniGuest = -1;
    miniPot = 0;
    pokerDeckPos = 0;
    pokerBoardCount = 0;
    pokerDealStep = 0;
    pokerMistakes = 0;
    pokerBurnCount = 0;
    pokerAnte = 0;
    pokerRake = 0;
    pokerNet = 0;
    miniRevealed = false;
    miniResult = 0;
    miniT = 0.f;
    pokerErrorT = 0.f;
    pokerHouseScore = 0;
    pokerGuestScore = 0;
    miniResultText.clear();
    bagWeight = 0.f;
    px = spawnX;
    py = spawnY;
    pDir = 1;
    pMoving = false;
    pAnim = 0.f;
    // Reposition guests around their Tiled map anchors / table and refresh
    // their stats for the new night (fresh crowd so guests cannot stay broke).
    for (size_t i = 0; i < guests.size(); ++i) {
        Guest& g = guests[i];
        int ii = (int)i;
        g.homeX = g.seatX;
        g.homeY = g.seatY;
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
    }
    // Start the night with every guest seated exactly at its Tiled NPC object
    // position (the map already places 7 NPCs around the table, player south).
    for (auto& g : guests) {
        g.x = g.seatX - 16.f;
        g.y = g.seatY - 16.f;
        g.state = GuestState::Seat;
        g.stateT = 0.f;
        g.fleeing = false;
    }
    assignStoryRoles();
    setupVenueDialogues();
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
    if (cash >= 1500) return "FAZA 4 - FANTY I KRESKA";
    if (cash >= 800) return "FAZA 3 - BLIK / PRZELEW / KRIPTO";
    if (cash >= 300) return "FAZA 2 - GOTOWKA DO BANKU";
    return "FAZA 1 - PROWIZJA (RAKE)";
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
    if (miniActive || nightEnded) return;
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
        onToast("GOŚĆ ODMÓWIŁ GRY", pal::lavender);
        return;
    }
    if (guest.cash <= 0) {
        onToast("GOŚĆ NIE MA JUŻ KASY", pal::lavender);
        return;
    }
    if (cash <= 0) {
        onToast("BRAK BUDŻETU NA GRĘ", pal::red);
        return;
    }
    // Both sides post a matching ante from their own bankroll. A minimum
    // stake of $2 guarantees the house can still lose money on a lost hand
    // even after crediting its 20% rake (rake < ante for every 2..10 ante).
    int ante = std::min(10, std::min(guest.cash, cash));
    if (ante < 2) {
        onToast(guest.cash < 2 ? "GOŚĆ NIE MA JUŻ KASY" : "BRAK BUDŻETU NA GRĘ", pal::red);
        return;
    }
    miniActive = true;
    miniGuest = g;
    miniRevealed = false;
    miniResult = 0;
    miniT = 0.f;
    pokerErrorT = 0.f;
    pokerDealStep = 0;
    pokerMistakes = 0;
    pokerBoardCount = 0;
    pokerBurnCount = 0;
    pokerDeckPos = 0;
    pokerAnte = ante;
    miniPot = ante * 2;
    pokerRake = 0;
    pokerNet = 0;
    pokerStartCash = cash;
    pokerHouseScore = 0;
    pokerGuestScore = 0;
    miniResultText.clear();
    for (int& c : pokerHouseCards) c = 0;
    for (int& c : pokerGuestCards) c = 0;
    for (int& c : pokerBoardCards) c = 0;
    int idx = 0;
    for (int r = 2; r <= 14; ++r)
        for (int s = 0; s < 4; ++s) pokerDeck[idx++] = (r << 2) | s;
    for (int i = 51; i > 0; --i) {
        int j = fxRng.irange(0, i);
        std::swap(pokerDeck[i], pokerDeck[j]);
    }
    guest.cash -= ante;
    cash -= ante;
    audio.play(Sfx::Shuffle, 0.55f);
}

Sim::PokerAction Sim::pokerExpectedAction() const {
    // Heads-up Hold'em deal order with the player as house/dealer (button):
    // first card to the guest on the dealer's left, then the house; repeat;
    // burn, flop (3), burn, turn, burn, river.
    switch (pokerDealStep) {
        case 0:
        case 2:
            return PokerAction::Guest;
        case 1:
        case 3:
            return PokerAction::House;
        case 4:
        case 6:
        case 8:
            return PokerAction::Burn;
        default:
            return PokerAction::Board;
    }
}

void Sim::pokerDealCard() {
    PokerAction act = pokerExpectedAction();
    if (act == PokerAction::House) {
        int slot = (pokerDealStep == 1) ? 0 : 1;
        pokerHouseCards[slot] = pokerDeck[pokerDeckPos++];
    } else if (act == PokerAction::Guest) {
        int slot = (pokerDealStep == 0) ? 0 : 1;
        pokerGuestCards[slot] = pokerDeck[pokerDeckPos++];
    } else if (act == PokerAction::Burn) {
        ++pokerDeckPos;
        ++pokerBurnCount;
    } else {
        int count = (pokerDealStep == 5) ? 3 : 1;  // flop, turn, river
        for (int i = 0; i < count && pokerBoardCount < 5; ++i) {
            pokerBoardCards[pokerBoardCount++] = pokerDeck[pokerDeckPos++];
        }
    }
    audio.play(act == PokerAction::Burn ? Sfx::CardFlip : Sfx::CardDeal, 0.65f);
    ++pokerDealStep;
    if (pokerDealStep >= kPokerDealSteps) settlePoker(false);
}

int Sim::evaluatePokerCards(const int* cards, int n) const {
    return evalPokerBest(cards, n);
}

std::string Sim::pokerHandName(int score) const {
    static const char* names[9] = {
        "WYSOKA KARTA", "PARA", "DWIE PARY", "TRÓJKA",
        "STRIT", "KOLOR", "FULL HOUSE", "KARET", "POKER"
    };
    if (score < 0) return "?";
    int cat = score / 759375;  // 15^5
    if (cat < 0 || cat > 8) return "?";
    return names[cat];
}

void Sim::settlePoker(bool voided) {
    Guest& guest = guests[miniGuest];
    if (pokerBoardCount >= 5) {
        int h7[7], g7[7];
        for (int i = 0; i < 2; ++i) {
            h7[i] = pokerHouseCards[i];
            g7[i] = pokerGuestCards[i];
        }
        for (int i = 0; i < 5; ++i) {
            h7[i + 2] = pokerBoardCards[i];
            g7[i + 2] = pokerBoardCards[i];
        }
        pokerHouseScore = evaluatePokerCards(h7, 7);
        pokerGuestScore = evaluatePokerCards(g7, 7);
        miniResultText = "DOM: " + pokerHandName(pokerHouseScore) +
                         "  -  GOŚĆ: " + pokerHandName(pokerGuestScore);
    } else {
        pokerHouseScore = 0;
        pokerGuestScore = 0;
        miniResultText = "ROZDANIE PRZERWANE PRZEZ BŁĘDY";
    }

    int outcome = -2;
    if (!voided) {
        if (pokerHouseScore > pokerGuestScore) outcome = 1;
        else if (pokerHouseScore < pokerGuestScore) outcome = -1;
        else outcome = 0;
    }
    miniResult = outcome;

    // House rake is always collected from the pot, win or lose.
    int rake = std::max(1, miniPot / 5);
    if (rakeMagnet) rake = (int)(rake * 1.5f);
    if (rake > miniPot) rake = miniPot;
    pokerRake = rake;
    lastRake = rake;
    cash += rake;

    int remaining = miniPot - rake;
    if (outcome == 1) {
        cash += remaining;
        guest.resist = (int)clampf((float)guest.resist + 10.f, 0.f, 100.f);
        guest.trust = (int)clampf((float)guest.trust - 5.f, 0.f, 100.f);
        if (guest.storyRole == StoryRole::Jonas) jonasFavor -= 1;
        else if (guest.storyRole == StoryRole::Dmitrij) dmitrijFavor -= 1;
    } else if (outcome == 0) {
        int share = remaining / 2;
        cash += share;
        guest.cash += remaining - share;
    } else {
        guest.cash += remaining;
        if (outcome == -1) {
            guest.ego = (int)clampf((float)guest.ego + 10.f, 0.f, 100.f);
            int profit = std::max(0, remaining - pokerAnte);
            if (guest.storyRole == StoryRole::Jonas) {
                jonasWon += profit;
                jonasFavor += 2;
            } else if (guest.storyRole == StoryRole::Dmitrij) {
                dmitrijWon += profit;
                dmitrijFavor += 2;
            }
        }
    }

    pokerNet = cash - pokerStartCash;
    miniRevealed = true;
    char buf[128];
    if (outcome == 1) {
        std::snprintf(buf, sizeof(buf), "WYGRANA DOMU %s (PROWIZJA +$%d)",
                      fmtSigned(pokerNet).c_str(), rake);
        onToast(buf, pal::gold);
        audio.play(Sfx::Win, 0.8f);
    } else if (outcome == 0) {
        std::snprintf(buf, sizeof(buf), "REMIS %s (PROWIZJA +$%d)",
                      fmtSigned(pokerNet).c_str(), rake);
        onToast(buf, pal::lavender);
        audio.play(Sfx::Push, 0.6f);
    } else {
        std::snprintf(buf, sizeof(buf), "%s %s (PROWIZJA +$%d)",
                      outcome == -2 ? "BŁĄD ROZDANIA" : "PRZEGRANA DOMU",
                      fmtSigned(pokerNet).c_str(), rake);
        onToast(buf, pal::red);
        audio.play(Sfx::Lose, 0.8f);
    }
}

void Sim::pokerMistake() {
    int fine = dealerManual ? 2 : 5;
    if (fine > cash) fine = cash;
    if (fine < 0) fine = 0;
    cash -= fine;
    ++pokerMistakes;
    pokerErrorT = 0.5f;
    Guest& guest = guests[miniGuest];
    guest.trust = (int)clampf((float)guest.trust - 10.f, 0.f, 100.f);
    char buf[96];
    std::snprintf(buf, sizeof(buf), "BŁĄD ROZDANIA: -$%d (ZAUFANIE -10)", fine);
    onToast(buf, pal::red);
    audio.play(Sfx::Deny, 0.7f);
    if (pokerMistakes >= 3) settlePoker(true);
}

void Sim::updateMini(float dt) {
    if (!miniActive) return;
    if (miniGuest < 0 || miniGuest >= (int)guests.size()) {
        finishMini();
        return;
    }
    miniT += dt;
    if (pokerErrorT > 0.f) pokerErrorT = std::max(0.f, pokerErrorT - dt);
}

void Sim::finishMini() {
    if (!miniActive) return;
    miniActive = false;
    miniGuest = -1;
    miniPot = 0;
}

void Sim::triggerEscape() {
    if (nightEnded || escapeTriggered) return;
    // If the 04:00 evacuation interrupts an unfinished poker hand, refund the
    // matching antes so the player does not lose budget to a closed modal.
    if (miniActive && !miniRevealed && miniGuest >= 0 && miniGuest < (int)guests.size()) {
        cash += pokerAnte;
        guests[miniGuest].cash += pokerAnte;
    }
    escapeTriggered = true;
    for (auto& g : guests) g.fleeing = true;
    bagWeight = clampf((float)cash / 3000.f, 0.f, 0.8f);
    // Close any modal so the player can actually run for the doors.
    interactOpen = false;
    interactIdx = -1;
    miniActive = false;
    miniGuest = -1;
    onToast("ZWIJAMY SIĘ - DO DRZWI!", pal::red);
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
    dayStoryActive = false;
    dayStoryPage = 0;
    if (path == Path::None && !houseCallShown) {
        houseCallShown = true;
        lastCallerRole = chooseCaller();
        buildPhoneCallPages(lastCallerRole, dayStoryPages, dayStoryAccent);
        dayStoryActive = !dayStoryPages.empty();
    } else if (path != Path::None && success && !smsShown) {
        smsShown = true;
        buildSmsPages(path, dayStoryPages, dayStoryAccent);
        dayStoryActive = !dayStoryPages.empty();
    }
    audio.play(success ? Sfx::Win : Sfx::Lose, 0.8f);
}

// ---------------------------------------------------------------------------
// Story scene flow
// ---------------------------------------------------------------------------
void Sim::beginOpeningStory() {
    storyPages.clear();
    storyPage = 0;
    storyNext = StoryNext::FirstNight;
    buildOpeningPages(storyPages);
    screen = storyPages.empty() ? Screen::Night : Screen::Story;
    if (storyPages.empty()) startNight();
}

void Sim::beginPathStory() {
    storyPages.clear();
    storyPage = 0;
    storyNext = StoryNext::PathNight;
    if (path == Path::Underground) buildUndergroundPages(storyPages);
    else buildSalonyPages(storyPages);
    screen = storyPages.empty() ? Screen::Night : Screen::Story;
    if (storyPages.empty()) finishStory();
}

void Sim::updateStory(float dt) { (void)dt; }

void Sim::advanceStory() {
    if (screen != Screen::Story) return;
    if (storyPage + 1 < (int)storyPages.size()) {
        ++storyPage;
    } else {
        finishStory();
    }
}

void Sim::skipStory() {
    if (screen == Screen::Story) finishStory();
}

void Sim::finishStory() {
    StoryNext next = storyNext;
    storyNext = StoryNext::None;
    storyPages.clear();
    storyPage = 0;
    if (next == StoryNext::PathNight) pathIntroShown = true;
    if (next == StoryNext::FirstNight || next == StoryNext::PathNight) {
        startNight();
    } else {
        screen = Screen::Title;
    }
}

void Sim::drawStoryPage(const StoryPage& page, int pageIdx, int pageCount, const std::string& hint,
                        Color accent, bool modal) {
    (void)modal;
    r.rect(0.f, 0.f, (float)VW, (float)VH, Color(9, 5, 18, 255));
    r.rect(0.f, 0.f, (float)VW, 12.f, Color(accent.r, accent.g, accent.b, 40));
    r.frame(12.f, 10.f, (float)VW - 24.f, (float)VH - 20.f, accent, 2.f);
    r.frame(15.f, 13.f, (float)VW - 30.f, (float)VH - 26.f, pal::gold3, 1.f);
    // Chapter heading, scaled down if it would overflow the panel.
    float ts = r.textW(FontId::Big, page.chapter, 1.0f) <= 430.f ? 1.0f : 0.8f;
    r.textSh(FontId::Big, page.chapter, (float)VW * 0.5f, 22.f, accent, hexc(0x0e0819), ts, Align::Center);
    r.hline(28.f, 40.f, (float)VW - 56.f, pal::gold3);
    r.rect(24.f, 44.f, (float)VW - 48.f, 190.f, Color(18, 11, 32, 255));
    r.frame(24.f, 44.f, (float)VW - 48.f, 190.f, withA(accent, 150), 1.f);
    float y = 52.f;
    for (const auto& line : page.lines) {
        if (line.text.empty()) {
            y += 4.f;
            continue;
        }
        if (line.big) {
            r.textSh(FontId::Big, line.text, 34.f, y, line.color, hexc(0x0e0819), 1.0f);
            y += 11.f;
        } else {
            r.text(FontId::Small, line.text, 34.f, y, line.color, 1.0f);
            y += 9.f;
        }
    }
    r.text(FontId::Small, hint, 30.f, 242.f, pal::lavender, 1.0f);
    char pgbuf[48];
    std::snprintf(pgbuf, sizeof(pgbuf), "STRONA %d/%d", pageIdx + 1, pageCount);
    r.text(FontId::Small, pgbuf, (float)VW - 30.f, 242.f, pal::gold, 1.0f, Align::Right);
}

void Sim::drawStory() {
    r.setCam(0.f, 0.f);
    if (storyPages.empty() || storyPage < 0 || storyPage >= (int)storyPages.size()) {
        r.rect(0.f, 0.f, (float)VW, (float)VH, pal::plum);
        return;
    }
    drawStoryPage(storyPages[storyPage], storyPage, (int)storyPages.size(),
                  "ENTER / SPACJA / KLIK - DALEJ    ESC - POMIŃ", pal::gold, false);
}

void Sim::buildPhoneCallPages(int callerRole, std::vector<StoryPage>& out, Color& accent) {
    out.clear();
    bool jonas = callerRole == (int)StoryRole::Jonas;
    accent = jonas ? pal::cyan : pal::pink;
    StoryBuilder b(out, jonas ? "TELEFON - JONAS" : "TELEFON - DMITRIJ", accent);
    if (jonas) {
        b.paragraph(R"TXT(Po nocy przy stole Matthias odbiera telefon od Jonasa. Głos po drugiej stronie jest spokojny, jakby Jonas wszystko już wcześniej przemyślał.)TXT");
        b.speaker("MATTHIAS", R"TXT(Halo?)TXT", pal::cream);
        b.speaker("JONAS", R"TXT(Matthias? Tu Jonas. Nie dzwonię, żeby oceniać twoją grę. Była... interesująca.)TXT", pal::cyan);
        b.speaker("JONAS", R"TXT(Widziałem, jak traktujesz karty i ludzi. Jesteś ostrożny, potrafisz obserwować. To rzadkie przy stole.)TXT", pal::cyan);
        b.speaker("JONAS", R"TXT(Organizuję małą galę charytatywną. Eleganccy goście, duże stawki i pełna dyskrecja. Potrzebuję kogoś, kto poprowadzi tam gry.)TXT", pal::cyan);
        b.speaker("MATTHIAS", R"TXT(Dlaczego ja? Nie znam tych ludzi.)TXT", pal::cream);
        b.speaker("JONAS", R"TXT(Tym lepiej. Będziesz patrzył na ich ręce, a nie na nazwiska. Zapłata będzie godna, a ty zyskasz nazwisko. Odezwę się przed galą.)TXT", pal::cyan);
        b.paragraph(R"TXT(Jonas się rozłącza. Ta rozmowa otwiera ścieżkę SALONY - małą galę charytatywną finansowaną przez Jonasa.)TXT");
    } else {
        b.paragraph(R"TXT(Po nocy przy stole Matthias odbiera telefon od Dmitrija. W tle słychać głośną muzykę i czyjś śmiech.)TXT");
        b.speaker("MATTHIAS", R"TXT(Halo?)TXT", pal::cream);
        b.speaker("DMITRIJ", R"TXT(Siema, młody! Dmitrij tu. Dobrze ci szło przy stole, tylko za mało pewności siebie.)TXT", pal::pink);
        b.speaker("DMITRIJ", R"TXT(Mam garaż pod blokami. Stary stół, narzędzia pod ścianą i tania wódka. Zbiera się ekipa i gra na poważnie.)TXT", pal::pink);
        b.speaker("DMITRIJ", R"TXT(Przyjdź i poprowadź gry. Nikt nie będzie pytał o garnitur. Liczy się to, kto trzyma karty i kto się nie boi.)TXT", pal::pink);
        b.speaker("MATTHIAS", R"TXT(A ty co z tego masz?)TXT", pal::cream);
        b.speaker("DMITRIJ", R"TXT(Ja po prostu lubię wygrywać. Ty masz okazję zarobić. Będziesz miał moje plecy, dopóki nie zaczniesz grać przeciwko mnie.)TXT", pal::pink);
        b.paragraph(R"TXT(Dmitrij się rozłącza. Ta rozmowa otwiera ścieżkę UNDERGROUND - garaż pod blokami.)TXT");
    }
    b.done();
}

void Sim::buildSmsPages(Path p, std::vector<StoryPage>& out, Color& accent) {
    out.clear();
    accent = pal::cyan;
    StoryBuilder b(out, "NIEZNANY NUMER - SMS", accent);
    b.big("NIEZNANY NUMER", pal::cyan);
    b.blank();
    if (p == Path::Underground) {
        b.paragraph(R"TXT(Dobrze rozdawałeś karty w garażu. Widziałem każdy ruch. Zapraszam cię na kolejne wydarzenie: sobota, 22:00, stary magazyn przy torach. Weź swoją talię. Większa stawka i inni ludzie. Nikt nie musi wiedzieć, że to ty. - Anonim)TXT", pal::gold);
    } else {
        b.paragraph(R"TXT(Dobrze rozdawałeś karty na gali. Widziałem każdy ruch. Zapraszam cię na kolejne wydarzenie: sobota, 22:00, prywatny salon w hotelu. Weź swoją talię. Większa stawka i inni ludzie. Nikt nie musi wiedzieć, że to ty. - Anonim)TXT", pal::gold);
    }
    b.paragraph(R"TXT(Matthias czyta wiadomość kilka razy. Ktoś obserwował go przy stole i wie, że dobrze rozdawał karty. Zaproszenie na kolejne wydarzenie nie jest przypadkiem.)TXT");
    b.done();
}

void Sim::beginDayStory() {
    if (dayStoryPages.empty()) {
        dayStoryActive = false;
        return;
    }
    dayStoryActive = true;
    dayStoryPage = 0;
}

void Sim::advanceDayStory() {
    if (!dayStoryActive) return;
    if (dayStoryPage + 1 < (int)dayStoryPages.size()) {
        ++dayStoryPage;
    } else {
        dayStoryActive = false;
        dayStoryPage = 0;
        dayStoryPages.clear();
    }
}

void Sim::drawDayStory() {
    if (!dayStoryActive || dayStoryPages.empty()) return;
    if (dayStoryPage < 0 || dayStoryPage >= (int)dayStoryPages.size()) dayStoryPage = 0;
    drawStoryPage(dayStoryPages[dayStoryPage], dayStoryPage, (int)dayStoryPages.size(),
                  "ENTER / SPACJA / KLIK - DALEJ    ESC - ZAMKNIJ", dayStoryAccent, true);
}

void Sim::updateDialogue(float dt) {
    if (tableDialogues.empty()) return;
    if (dialogueShowT > 0.f) dialogueShowT -= dt;
    dialogueTimer -= dt;
    if (dialogueTimer <= 0.f) {
        const StoryDialogue& d = tableDialogues[(size_t)dialogueIdx % tableDialogues.size()];
        dialogueSpeaker = d.speaker;
        dialogueText = d.text;
        dialogueIdx = (int)((size_t)dialogueIdx + 1) % (int)tableDialogues.size();
        dialogueShowT = 6.5f;
        dialogueTimer = 12.0f;
    }
}

void Sim::drawDialogue() {
    if (dialogueShowT <= 0.f || dialogueSpeaker.empty() || dialogueText.empty()) return;
    auto lines = wrapStory(dialogueText, 98);
    if (lines.size() > 2) lines.resize(2);
    float h = 28.f + (float)lines.size() * 9.f;
    float y = 246.f - h;
    r.rrect(20.f, y, 440.f, h, Color(10, 6, 22, 225));
    r.frame(20.f, y, 440.f, h, pal::gold3, 1.f);
    r.text(FontId::Big, dialogueSpeaker, 28.f, y + 5.f, pal::gold);
    for (size_t i = 0; i < lines.size(); ++i) {
        r.text(FontId::Small, lines[i], 28.f, y + 17.f + (float)i * 9.f, pal::cream);
    }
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
        onToast("04:00 - KONIEC NOCY, ZWIJAMY SIĘ!", pal::gold);
    }
    if (!nightEnded && gameMin >= kNightEndMin + 60.f) {
        // Still inside an hour after closing time: the police catch the player.
        endNight(false);
        return;
    }

    if (!escapeTriggered) updateDialogue(dt);

    // The random "PSY!" police alert is disabled for now. Only the forced
    // evacuation at 04:00 makes guests flee.

    // Player movement (frozen while a modal menu/poker hand is open).
    float dx = 0.f, dy = 0.f;
    const bool modalBefore = interactOpen || miniActive;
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
            Rectf hb = playerHitbox(x, y);
            return playerCollides(hb.x, hb.y, hb.w, hb.h);
        };
        if (!collides(nx, py)) px = nx;
        if (!collides(px, ny)) py = ny;
        px = clampf(px, 0.f, kWorldW - 32.f);
        py = clampf(py, 0.f, kWorldH - 32.f);
    }
    if (pMoving) pAnim += dt * 12.f; else pAnim = 0.f;

    // Interaction (E) - edge triggered so holding does not spam.
    if (in.key(GLFW_KEY_E)) {
        if (!interactOpen && !miniActive) interact();
    }
    if (in.key(GLFW_KEY_ESCAPE)) {
        if (interactOpen) closeInteract();
    }

    // Interaction menu activation. Remember whether the poker hand was already
    // running at the start of this frame so the menu's "2" key that starts a
    // hand cannot also be interpreted as the first deal action in that frame.
    const bool pokerRunningAtFrameStart = miniActive;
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
                    if (g.storyRole == StoryRole::Jonas) jonasFavor += 2;
                    else if (g.storyRole == StoryRole::Dmitrij) dmitrijFavor += 2;
                    onToast("DARMOWY STRZAŁ PODANY", pal::pink);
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

    // Poker (main mini-game): deal cards in correct order; mistakes cost money
    // and trust. 1=guest, 2=house, B=burn, 3=board.
    updateMini(dt);
    if (miniActive && pokerRunningAtFrameStart) {
        if (!miniRevealed) {
            int action = -1;
            if (in.key(GLFW_KEY_1) || in.key(GLFW_KEY_KP_1)) action = (int)PokerAction::Guest;
            else if (in.key(GLFW_KEY_2) || in.key(GLFW_KEY_KP_2)) action = (int)PokerAction::House;
            else if (in.key(GLFW_KEY_3) || in.key(GLFW_KEY_KP_3)) action = (int)PokerAction::Board;
            else if (in.key(GLFW_KEY_B)) action = (int)PokerAction::Burn;
            if (action >= 0) {
                if (action == (int)pokerExpectedAction()) pokerDealCard();
                else pokerMistake();
            }
        } else if (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) ||
                   in.key(GLFW_KEY_SPACE) || in.key(GLFW_KEY_ESCAPE)) {
            finishMini();
        }
    }

    // Trigger escape (X).
    if (in.key(GLFW_KEY_X) && !escapeTriggered && !nightEnded && !interactOpen && !miniActive) {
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
    if (dayStoryActive) {
        if (in.key(GLFW_KEY_ENTER) || in.key(GLFW_KEY_KP_ENTER) || in.key(GLFW_KEY_SPACE) || in.mpressed) {
            advanceDayStory();
        } else if (in.key(GLFW_KEY_ESCAPE)) {
            dayStoryActive = false;
            dayStoryPage = 0;
            dayStoryPages.clear();
        }
        return;
    }
    auto tryBuy = [&](int idx) -> bool {
        bool owned = idx == 0 ? hasBackpack : (idx == 1 ? rakeMagnet : dealerManual);
        int cost = idx == 0 ? 300 : (idx == 1 ? 500 : 700);
        const char* name = idx == 0 ? "WIEKSZY PLECAK" : (idx == 1 ? "MAGNES DO STOLU" : "PORADNIK DEALERA");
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
        else dealerManual = true;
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
            const bool owned[3] = {hasBackpack, rakeMagnet, dealerManual};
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
            if (!pathIntroShown) {
                beginPathStory();
            } else {
                startNight();
            }
            audio.play(Sfx::Whoosh, 0.5f);
        } else {
            onToast("NAJPIERW WYBIERZ ŚCIEŻKĘ (1/2)", pal::lavender);
        }
    }
}

void Sim::drawWorld() {
    float camX = clampf(240.f - px, 480.f - kWorldW, 0.f);
    float camY = clampf(135.f - py, 270.f - kWorldH, 0.f);
    r.setCam(camX, camY);

    auto visible = [&](const MapSprite& s) {
        float sx = s.x + camX;
        float sy = s.y + camY;
        return sx < (float)VW && sx + s.w > 0.f && sy < (float)VH && sy + s.h > 0.f;
    };

    Color mapTint(255, 255, 255, 255);
    if (nightVenue == 1) mapTint = Color(196, 202, 218, 255);       // garaż: chłodny beton
    else if (nightVenue == 2) mapTint = Color(255, 244, 222, 255);  // gala: ciepłe światło

    // Floor tile layer from Tiled.
    for (const auto& s : floorSprites) {
        if (visible(s)) drawMapSprite(r, s, mapTint);
    }

    // Exit doors on the right wall (in bounds for the 20x15 map).
    r.rect(doors.x, doors.y, doors.w, doors.h, pal::red);
    r.frame(doors.x, doors.y, doors.w, doors.h, pal::gold, 2.f);
    r.textSh(FontId::Small, "WYJSCIE", doors.x + doors.w * 0.5f, doors.y + 38.f, pal::cream, hexc(0x0e0819), 1.0f,
             Align::Center);

    // Furniture layer ("meble", includes the card table) and decal objects.
    for (const auto& s : furnitureSprites) {
        if (visible(s)) drawMapSprite(r, s, mapTint);
    }
    for (const auto& s : decalSprites) {
        if (visible(s)) drawMapSprite(r, s, mapTint);
    }

    // Guests (NPC sprites from the Tiled tileset, one per map NPC object).
    for (const auto& g : guests) {
        int variant = g.sprite;
        if (variant < 0 || variant > 2) variant = 0;
        const Texture& tex = texNpc[variant];
        if (tex.id != 0) {
            Color tint = mixc(Color(), guestColor(g), 0.16f);
            r.spr(tex, g.x, g.y, tint);
        } else {
            Color c = guestColor(g);
            float bx = g.x + 4.f, by = g.y + 4.f;
            r.rect(bx, by, 24.f, 24.f, c);
            r.frame(bx, by, 24.f, 24.f, hexc(0x0e0819), 1.f);
            r.rect(bx + 8.f, by + 8.f, 2.f, 2.f, hexc(0x0e0819));
        }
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
    std::string cashStr = "BUDŻET: $" + std::to_string(cash);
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
    std::string ph = venueLabel() + "  -  " + phaseName();
    float phW = r.textW(FontId::Small, ph);
    r.rect(36.f, 17.f, phW + 12.f, 14.f, Color(14, 8, 25, 210));
    r.rect(40.f, 18.f, (float)phaseWidth, 4.f, pal::plum3);
    r.rect(40.f, 18.f, pw, 4.f, pal::gold);
    r.text(FontId::Small, ph, 40.f, 24.f, pal::cream, 1.0f);

    // Controls hint on a dark bottom strip.
    r.rect(0.f, 250.f, 480.f, 20.f, pal::ink);
    r.rect(0.f, 250.f, 480.f, 1.f, pal::plum4);
    r.text(FontId::Small, "WASD = RUCH   E = KONTAKT   X = ZWIJAMY SIĘ   F1 = POMOC",
           240.f, 257.f, pal::lavender, 1.0f, Align::Center);
}

void Sim::drawUI() {
    drawHUD();
    if (interactOpen || miniActive) {
        r.rect(0.f, 32.f, 480.f, 218.f, Color(8, 4, 16, 150));
    }

    // Interaction menu.
    if (interactOpen && interactIdx >= 0) {
        Guest& g = guests[interactIdx];
        int mx = 88, my = 58, mw = 304, mh = 132;
        r.rrect(mx + 2, my + 3, mw, mh, Color(3, 2, 8, 120));
        r.rrect(mx, my, mw, mh, pal::ink);
        r.rrect(mx + 1, my + 1, mw - 2, mh - 2, pal::gold3);
        r.rrect(mx + 2, my + 2, mw - 4, mh - 4, pal::plum2);
        std::string title = "KONTAKT - " + guestStoryName(g);
        r.textSh(FontId::Big, title, mx + 10, my + 8, pal::gold, hexc(0x0e0819));
        if (!g.storyDesc.empty()) {
            auto descLines = wrapStory(g.storyDesc, 70);
            for (size_t i = 0; i < descLines.size() && i < 2; ++i) {
                r.text(FontId::Small, descLines[i], mx + 10, my + 22 + (float)i * 9.f, pal::lavender, 1.0f);
            }
        }
        std::string cashStr = "KASA: $" + std::to_string(g.cash);
        std::string riskStr = "RYZYKO: " + std::to_string((int)clampf(100.f - (float)g.resist, 0.f, 100.f)) + "%";
        r.text(FontId::Small, cashStr, mx + 10, my + 44, pal::cream, 1.0f);
        r.text(FontId::Small, riskStr, mx + 114, my + 44, g.resist < 40 ? pal::green : pal::lavender, 1.0f);

        const char* opts[3] = {"1. NAPÓJ (DARMOWY STRZAŁ)", "2. ZAPROPONUJ GRĘ", "3. ODEJDŹ"};
        for (int i = 0; i < 3; ++i) {
            bool sel = (i == interactSel);
            Color tc = sel ? pal::gold : pal::cream;
            r.textSh(FontId::Small, opts[i], mx + 18, my + 60 + i * 13, tc, hexc(0x0e0819), 1.0f);
            if (sel) r.text(FontId::Small, ">>", mx + 6, my + 60 + i * 13, pal::gold, 1.0f);
        }
        r.text(FontId::Small, "1/2/3 = WYBÓR   ENTER = OK   ESC = ZAMKNIJ",
               mx + mw * 0.5f, my + mh - 10, pal::lavender, 1.0f, Align::Center);
    }

    // Mini-game overlay.
    if (miniActive) {
        drawMini();
    }

    if (!interactOpen && !miniActive && !escapeTriggered) drawDialogue();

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
    // Poker / house-dealer panel. Fits between the HUD (top 32 px) and the
    // controls strip (bottom 250..270).
    const float px = 18.f, py = 36.f, pw = 444.f, ph = 208.f;
    const bool errFlash = pokerErrorT > 0.f;
    r.rrect(px + 2.f, py + 3.f, pw, ph, Color(3, 2, 8, 150));
    r.rrect(px, py, pw, ph, pal::ink);
    r.rrect(px + 1.f, py + 1.f, pw - 2.f, ph - 2.f, errFlash ? pal::red : pal::gold3);
    r.rrect(px + 2.f, py + 2.f, pw - 4.f, ph - 4.f, pal::plum2);
    if (errFlash) r.frame(px + 4.f, py + 4.f, pw - 8.f, ph - 8.f, withA(pal::red, 170), 1.f);

    r.textSh(FontId::Big, "POKER - TY JESTEŚ DOMEM", 240.f, 41.f, pal::gold, hexc(0x0e0819), 1.0f,
             Align::Center);

    const int fine = dealerManual ? 2 : 5;
    int shownRake = std::max(1, miniPot / 5);
    if (rakeMagnet) shownRake = (int)(shownRake * 1.5f);
    if (shownRake > miniPot) shownRake = miniPot;
    char buf[160];
    std::snprintf(buf, sizeof(buf), "PULA $%d   PROWIZJA $%d   BŁĘDY %d/3   KARA $%d   SPALONE %d",
                  miniPot, shownRake, pokerMistakes, fine, pokerBurnCount);
    r.text(FontId::Small, buf, 240.f, 53.f, pal::lavender, 1.0f, Align::Center);

    // Nine card slots: guest hole cards (left), community board (center),
    // house hole cards (right). Undealt slots are empty placeholders.
    const float cw = 34.f, ch = 48.f, cy = 68.f;
    const float gx[2] = {61.f, 99.f};
    const float bx[5] = {147.f, 185.f, 223.f, 261.f, 299.f};
    const float hx[2] = {347.f, 385.f};
    auto drawCardAt = [&](float x, int card, bool faceDown) {
        if (card == 0) {
            r.rrect(x, cy, cw, ch, pal::plum3);
            r.frame(x, cy, cw, ch, pal::plum4, 1.f);
            return;
        }
        r.rrect(x + 1.f, cy + 2.f, cw, ch, Color(3, 2, 8, 120));
        r.rrect(x, cy, cw, ch, pal::ink);
        r.frame(x, cy, cw, ch, pal::gold, 1.f);
        if (faceDown) {
            r.rrect(x + 2.f, cy + 2.f, cw - 4.f, ch - 4.f, pal::plum3);
            r.frame(x + 3.f, cy + 3.f, cw - 6.f, ch - 6.f, pal::gold3, 1.f);
            r.text(FontId::Big, "?", x + cw * 0.5f, cy + ch * 0.5f - 4.f, pal::gold, 1.2f,
                   Align::Center);
            return;
        }
        r.rect(x + 2.f, cy + 2.f, cw - 4.f, ch - 4.f, pal::cream);
        int rank = card >> 2;
        int suit = card & 3;
        char rk[2] = {rankChar(rank), 0};
        char st[2] = {suitChar(suit), 0};
        Color sc = (suit == 1 || suit == 2) ? pal::red : pal::ink;
        r.text(FontId::Big, rk, x + 4.f, cy + 4.f, sc, 0.85f);
        r.text(FontId::Small, st, x + cw - 9.f, cy + 4.f, sc, 1.0f);
        r.text(FontId::Big, rk, x + cw * 0.5f, cy + 15.f, sc, 1.35f, Align::Center);
        r.text(FontId::Big, st, x + cw * 0.5f, cy + 31.f, sc, 1.1f, Align::Center);
    };
    for (int i = 0; i < 2; ++i) drawCardAt(gx[i], pokerGuestCards[i], !miniRevealed);
    for (int i = 0; i < 5; ++i) drawCardAt(bx[i], pokerBoardCards[i], false);
    for (int i = 0; i < 2; ++i) drawCardAt(hx[i], pokerHouseCards[i], false);

    r.text(FontId::Small, "GOŚĆ", 97.f, 119.f, pal::lavender, 1.0f, Align::Center);
    r.text(FontId::Small, "STÓŁ", 240.f, 119.f, pal::lavender, 1.0f, Align::Center);
    r.text(FontId::Small, "DOM", 383.f, 119.f, pal::lavender, 1.0f, Align::Center);

    if (!miniRevealed) {
        const char* prompt = "";
        switch (pokerExpectedAction()) {
            case PokerAction::Guest: prompt = "TERAZ: GOŚĆ - KLIKNIJ 1"; break;
            case PokerAction::House: prompt = "TERAZ: DOM - KLIKNIJ 2"; break;
            case PokerAction::Burn: prompt = "TERAZ: SPAL KARTĘ - KLIKNIJ B"; break;
            case PokerAction::Board:
                if (pokerDealStep == 5) prompt = "TERAZ: FLOP (3 KARTY) - KLIKNIJ 3";
                else if (pokerDealStep == 7) prompt = "TERAZ: TURN - KLIKNIJ 3";
                else prompt = "TERAZ: RIVER - KLIKNIJ 3";
                break;
        }
        r.textSh(FontId::Big, prompt, 240.f, 136.f, pal::gold, hexc(0x0e0819), 1.0f, Align::Center);
        r.text(FontId::Small, "1 GOŚĆ   2 DOM   B SPAL   3 STÓŁ", 240.f, 154.f, pal::cream, 1.0f,
               Align::Center);
        std::snprintf(buf, sizeof(buf), "BŁĘDY %d/3  -  TRZY BŁĘDY ANULUJĄ ROZDANIE", pokerMistakes);
        r.text(FontId::Small, buf, 240.f, 166.f, pokerMistakes > 0 ? pal::red : pal::lavender, 1.0f,
               Align::Center);
        if (pokerErrorT > 0.f) {
            std::snprintf(buf, sizeof(buf), "BŁĄD! KARA -$%d, ZAUFANIE GOŚCIA -10", fine);
            r.text(FontId::Big, buf, 240.f, 184.f, pal::red, 1.0f, Align::Center);
        } else {
            r.text(FontId::Small, "ROZDAJESZ KARTY W KOLEJNOŚCI - OD LEWEJ DO DOMU", 240.f, 184.f,
                   pal::lavenderDim, 1.0f, Align::Center);
        }
    } else {
        r.text(FontId::Small, miniResultText, 240.f, 132.f, pal::cream, 1.0f, Align::Center);
        const char* res = "REMIS";
        Color rc = pal::lavender;
        if (miniResult == 1) {
            res = "WYGRANA DOMU";
            rc = pal::green;
        } else if (miniResult == -1) {
            res = "PRZEGRANA DOMU";
            rc = pal::red;
        } else if (miniResult == -2) {
            res = "BŁĄD ROZDANIA - ANULOWANE";
            rc = pal::red;
        }
        r.textSh(FontId::Big, res, 240.f, 145.f, rc, hexc(0x0e0819), 1.0f, Align::Center);
        std::snprintf(buf, sizeof(buf), "BILANS %s   PROWIZJA +$%d",
                      fmtSigned(pokerNet).c_str(), pokerRake);
        r.text(FontId::Big, buf, 240.f, 163.f, pal::gold, 1.0f, Align::Center);
        std::snprintf(buf, sizeof(buf), "PULA $%d   STAWKA $%d   BŁĘDY %d/3", miniPot, pokerAnte,
                      pokerMistakes);
        r.text(FontId::Small, buf, 240.f, 181.f, pal::lavender, 1.0f, Align::Center);
        r.text(FontId::Small, "PROWIZJA JEST ZAWSZE TWOJA - NAWET PRZY PRZEGRANEJ", 240.f, 195.f,
               pal::cream, 1.0f, Align::Center);
        r.text(FontId::Small, "ENTER / SPACJA / ESC = ZAMKNIJ", 240.f, 216.f, pal::cream, 1.0f,
               Align::Center);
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
    r.hline(120.f, 92.f, 240.f, pal::gold3);
    r.hline(120.f, 93.f, 240.f, pal::ink);
    r.text(FontId::Small, "KARTA 1: DOMÓWKA U ZIOMKA  *  MATTHIAS, LAT 28", 240.f, 104.f, pal::lavender, 1.0f, Align::Center);
    r.text(FontId::Small, "PROLOG + UNDERGROUND / SALONY  *  PIXEL ART 32X32", 240.f, 114.f, pal::lavenderDim, 1.0f, Align::Center);
    r.text(FontId::Small, "MASZ $100 BUDŻETU. ROZDAWAJ KARTY, ZBIERAJ PROWIZJĘ, ZWIŃ SIĘ PRZED ŚWITEM.",
           240.f, 126.f, pal::cream, 1.0f, Align::Center);
    // Player sprite preview.
    r.spr(texPlayerIdle, 224.f, 148.f);
    r.text(FontId::Small, "MATTHIAS", 240.f, 184.f, pal::gold, 1.0f, Align::Center);
    r.textSh(FontId::Big, "ENTER / KLIK - ROZPOCZNIJ HISTORIĘ", 240.f, 212.f, pal::gold, hexc(0x0e0819), 1.0f, Align::Center);
    r.text(FontId::Big, "ENTER / KLIK - ROZPOCZNIJ HISTORIĘ", 240.f, 212.f, pal::gold, 1.0f, Align::Center);
    r.text(FontId::Small, "ESC - WYJŚCIE", 240.f, 238.f, pal::lavender, 1.0f, Align::Center);
}

void Sim::drawDayAfter() {
    r.rect(0, 0, 480.f, 270.f, pal::plum2);
    if (dayStoryActive) {
        drawDayStory();
        return;
    }
    r.frame(24.f, 12.f, 432.f, 244.f, pal::gold3, 3.f);
    r.textSh(FontId::Big, "DZIEŃ PO", 240.f, 22.f, pal::gold, hexc(0x0e0819), 1.6f, Align::Center);
    r.text(FontId::Big, "DZIEŃ PO", 240.f, 22.f, pal::gold, 1.6f, Align::Center);

    char buf[160];
    std::snprintf(buf, sizeof(buf), "BUDŻET: $%d    REPUTACJA: %d", cash, rep);
    r.text(FontId::Big, buf, 240.f, 44.f, pal::cream, 1.0f, Align::Center);
    std::snprintf(buf, sizeof(buf), "WYGRANE: JONAS $%d  DMITRIJ $%d   SYMPATIA: J %d / D %d", jonasWon,
                  dmitrijWon, jonasFavor, dmitrijFavor);
    r.text(FontId::Small, buf, 240.f, 58.f, pal::lavender, 1.0f, Align::Center);

    if (path == Path::None) {
        r.text(FontId::Small, "WYBIERZ ŚCIEŻKĘ KARIERY:", 240.f, 78.f, pal::cream, 1.0f, Align::Center);
        r.textSh(FontId::Big, "1. UNDERGROUND", 126.f, 94.f, pal::pink, hexc(0x0e0819), 0.9f, Align::Center);
        r.textSh(FontId::Big, "2. SALONY", 354.f, 94.f, pal::cyan, hexc(0x0e0819), 0.9f, Align::Center);
        r.text(FontId::Small, "GARAŻ POD BLOKAMI", 126.f, 110.f, pal::gold, 1.0f, Align::Center);
        r.text(FontId::Small, "MAŁA GALA CHARYTATYWNA", 354.f, 110.f, pal::gold, 1.0f, Align::Center);
        r.text(FontId::Small, "STARY STÓŁ, NARZĘDZIA,", 126.f, 122.f, pal::lavender, 1.0f, Align::Center);
        r.text(FontId::Small, "TANIA WÓDKA.", 126.f, 131.f, pal::lavender, 1.0f, Align::Center);
        r.text(FontId::Small, "ELEGANCY GOŚCIE,", 354.f, 122.f, pal::lavender, 1.0f, Align::Center);
        r.text(FontId::Small, "DUŻE STAWKI, DYSKRECJA.", 354.f, 131.f, pal::lavender, 1.0f, Align::Center);
        if (lastCallerRole == (int)StoryRole::Dmitrij) {
            r.text(FontId::Small, "PROPOZYCJA PO TELEFONIE: DMITRIJ -> UNDERGROUND", 240.f, 152.f, pal::pink, 1.0f, Align::Center);
        } else {
            r.text(FontId::Small, "PROPOZYCJA PO TELEFONIE: JONAS -> SALONY", 240.f, 152.f, pal::cyan, 1.0f, Align::Center);
        }
        r.text(FontId::Small, "1 = UNDERGROUND    2 = SALONY", 240.f, 170.f, pal::lavenderDim, 1.0f, Align::Center);
        r.text(FontId::Small, "WYBÓR OTWIERA PIERWSZĄ NOC NA WYBRANEJ ŚCIEŻCE.", 240.f, 184.f,
               pal::lavenderDim, 1.0f, Align::Center);
    } else {
        std::string pname = venueLabel();
        r.text(FontId::Small, ("ŚCIEŻKA: " + pname).c_str(), 240.f, 78.f, pal::gold, 1.0f, Align::Center);
        r.text(FontId::Small, "ULEPSZENIA (WYBIERZ 1/2/3):", 240.f, 94.f, pal::cream, 1.0f, Align::Center);
        struct Upg { const char* name; int cost; bool owned; };
        Upg upgs[3] = {
            {"WIĘKSZY PLECAK (-CIĘŻAR TORBY)", 300, hasBackpack},
            {"MAGNES DO STOŁU (+PROWIZJA)", 500, rakeMagnet},
            {"PORADNIK DEALERA (MNIEJSZE KARY)", 700, dealerManual},
        };
        float y = 110.f;
        for (int i = 0; i < 3; ++i) {
            const Upg& u = upgs[i];
            std::snprintf(buf, sizeof(buf), "%d. %s  $%d", i + 1, u.name, u.cost);
            Color tc = u.owned ? pal::gold : ((cash >= u.cost) ? pal::cream : pal::lavenderDim);
            r.text(FontId::Small, buf, 48.f, y, tc, 1.0f);
            r.text(FontId::Small, u.owned ? "KUPIONE" : "KUP", 404.f, y, u.owned ? pal::gold : pal::lavender, 1.0f);
            y += 13.f;
        }
        if (path == Path::Underground) {
            r.text(FontId::Small, "W GARAŻU CZEKAJĄ: DMITRIJ, PETER I CHRISTOPHER.", 240.f, 166.f, pal::pink,
                   1.0f, Align::Center);
            r.text(FontId::Small, "STARY STÓŁ, NARZĘDZIA POD ŚCIANĄ I TANIA WÓDKA.", 240.f, 180.f,
                   pal::lavender, 1.0f, Align::Center);
        } else {
            r.text(FontId::Small, "NA GALI CZEKAJĄ: JONAS, KEN I MARGARET.", 240.f, 166.f, pal::cyan,
                   1.0f, Align::Center);
            r.text(FontId::Small, "MAŁA GALA CHARYTATYWNA FINANSOWANA PRZEZ JONASA.", 240.f, 180.f,
                   pal::lavender, 1.0f, Align::Center);
        }
    }

    Color enterCol = path != Path::None ? pal::gold : pal::lavenderDim;
    r.textSh(FontId::Big, "ENTER - NASTĘPNA NOC", 240.f, 234.f, enterCol, hexc(0x0e0819), 1.0f, Align::Center);
    r.text(FontId::Big, "ENTER - NASTĘPNA NOC", 240.f, 234.f, enterCol, 1.0f, Align::Center);
    r.text(FontId::Small, "1/2/3 = KUP ULEPSZENIE   K = NASTĘPNY ZAKUP   F1 = POMOC", 240.f, 258.f,
           pal::lavenderDim, 1.0f, Align::Center);
}

void Sim::update(float dt) {
    switch (screen) {
        case Screen::Story: updateStory(dt); break;
        case Screen::Night: updateNight(dt); break;
        case Screen::DayAfter: updateDayAfter(dt); break;
        case Screen::Title: break;
    }
}

void Sim::draw() {
    switch (screen) {
        case Screen::Title: drawTitle(); break;
        case Screen::Story: drawStory(); break;
        case Screen::Night: drawNight(); break;
        case Screen::DayAfter: drawDayAfter(); break;
    }
}
