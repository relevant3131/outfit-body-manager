// The engine - Weather (0.9.2 rewrite): every weather type of the game, set at once and kept; rain, wind, snow (EXP),
// lightning.
//
// How the game takes SET_WEATHER_TYPE (0x01F6A4A5A6E8B0E5, 7 cells), read from its handler in 1.0.2.1
// (research/weather/NOTES.md):
//   (hash, now, persist, overTime, seconds, flags, p6)
//   - the hash goes through the remap table (OVERCAST -> CLOUDS, HAIL -> AM_HAIL, which doesn't exist...), then the
//     list of weather types; a name that isn't a weather type does nothing at all;
//   - overTime && seconds > 0: an override transition to it over that time;
//   - now && persist: forced now and persistent: the previous and next weather are both set to it and the weather
//     cycle stops while it's persistent; flags bit 1 also switches the clouds over at once;
//   - now && !persist: a jump to where that weather sits in the current weather cycle, which then carries on. A
//     weather that isn't in the cycle (every AM_ weather of the main list) is ignored. This is what the engine passed
//     up to 0.9.1 (TRUE, FALSE, TRUE, 0): why the weather "didn't apply", or changed back soon after;
//   - !now && persist: kept for the next change only.
// CLEAR_WEATHER_TYPE_PERSIST hands it back to the cycle. _SET_WEATHER_TYPE_FROZEN(TRUE) makes the game skip its
// weather update: no cycle and no script transitions. SET_WIND_SPEED stores an override (negative: the weather's).
//
// Falling rain in this game comes only from the timecycle: each weather's precipitation module (W_MOD_precip_*) sets
// the rain probability and the GPU drops. SET_RAIN stores a value nothing visible reads (tested: rain 1.0 drew no rain),
// so Rain applies those modules as the script timecycle modifier (SET_TRANSITION_TIMECYCLE_MODIFIER(hash, seconds)).
// The same GPU drops can be hail (W_MOD_misc_Hail), white pellets: Snow is that on a precipitating weather, plus the
// game's snow level (below). One script modifier at a time, so Rain and Snow take turns.
//
// Translations (0.10.0): weather names in the selected language, by xuanwoa (github.com/xuanwoa, pull request #15).
#include "obm_engine.h"
#include "gatehook.h"
#include "version.h"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>

namespace weather {
namespace {

struct Type { const char* id; const char* label; int group; };
#include "weather_types.inc"   // kTypes: every weather type of the game

const int kTypeCount = int(sizeof(kTypes) / sizeof(kTypes[0]));
const char* const kGroupNames[] = {"", "Classic", "Winter", "Spring", "Summer", "Autumn", "Mission Weather"};
const char* const kGroupDesc[] = {
    "",
    "The older weather types the game still has (GTA V style), Sandstorm among them.",
    "The winter versions of the weathers, as the game uses them in winter.",
    "The spring versions of the weathers.",
    "The summer versions of the weathers.",
    "The autumn versions of the weathers.",
    "Weathers made for single story missions.",
};

const char* const kRainNames[] = {"Weather Decides", "None", "Drizzle", "Light Rain", "Rain", "Heavy Rain"};
const char* const kRainMods[] = {nullptr, "w_mod_precip_0", "w_mod_precip_100_drizzle", "w_mod_precip_40_rain",
                                 "w_mod_precip_100_rain", "w_mod_precip_100_heavyrain"};
const char* const kWindNames[] = {"Weather Decides", "Calm", "Breeze", "Windy", "Strong", "Gale"};
const float kWind[] = {-1.0f, 0.0f, 3.0f, 6.0f, 9.0f, 12.0f};

// Snow on the Ground (0.13.0: the rows Snow on the Ground, White Christmas and Snow Cover Settings, Snow's Whiteout,
// and ground snow under Snow and Snow Day) is built into lab builds only (build.bat lab, which defines OBM_LAB),
// until it's seen working in game: in Vodka and in darner (15 Dec) every setting was right and nothing lay on the
// ground, even with the coverage texture white. A release build has Snow as 0.12.1 had it: falling snow and the snow
// level (snow on cars, specks on the grass). OBM_SNOW_GROUND builds it in without the lab (the simulator).
#if defined(OBM_LAB) || defined(OBM_SNOW_GROUND)
constexpr bool kGroundBuiltIn = true;
#else
constexpr bool kGroundBuiltIn = false;
#endif

// Snow: the weather it sits on (it needs one that precipitates), the hail module's strength, the wind, the snow level
// without Snow on the Ground (0.12.1's), and how much lies on the ground with it (kGround, below: Follow the Snow).
struct SnowLevel { const char* name; const char* weather; float hail; float wind; float level; int ground; };
const SnowLevel kSnowLevels[] = {
    {"Off", nullptr, 0.f, -1.f, -0.01f, 0},
    {"Flurries", "am_drizzle", 0.6f, -1.f, 0.4f, 1},
    {"Light", "am_drizzle", 1.0f, -1.f, 0.6f, 2},
    {"Medium", "am_rain", 1.0f, -1.f, 0.8f, 2},
    {"Heavy", "am_heavyrain", 1.0f, -1.f, 1.0f, 3},
    {"Blizzard", "am_heavyrain", 1.0f, 12.f, 1.0f, 3},
    {"Whiteout", "am_heavyrain", 1.0f, 12.f, 1.0f, 4},  // 0.13.0, lab builds: the most of everything (last: left out)
};
const int kSnowCount = int(sizeof kSnowLevels / sizeof kSnowLevels[0]) - (kGroundBuiltIn ? 0 : 1);

std::vector<int> g_main;  // kTypes index of each row of the Weather list
int g_sel = 0;            // the Weather list's position
int g_cur = -1;           // kTypes index in force (any group), -1: the game's own
int g_rain = 0, g_wind = 0, g_snow = 0;  // g_snow: the snow level in force (0 off)
int g_snowSel = 0;        // the Snow list's position
int g_beforeSnow = -1;    // the weather before Snow took over
int g_own = -1;           // 2.0.0 beta 31: the weather you picked yourself (not a scene's, not Snow's sky): what the next start brings back
bool g_overSnow = false;  // it was picked while it snowed: it's the sky, not Snow's own
bool g_keep = false;      // Keep on Missions (Keep This Weather up to beta 30)
uint32_t g_hash = 0;      // what we asked for
uint32_t g_seen = 0;      // the type the game reports for it
uint32_t g_gameHash = 0;  // the game's own weather when the engine first took over (it's in the cycle)
int g_reapplied = 0;

// Our script timecycle modifier: its hash, strength and the index the game gave it.
uint32_t g_tcHash = 0;
float g_tcStrength = 1.f;
int g_tcIndex = -1;
double g_tcCheck = 0;
int g_tcReapplied = 0;

constexpr uint64_t kSetWeather = 0x01F6A4A5A6E8B0E5ull;
constexpr uint64_t kFrozen = 0x247EEB5028B53208ull;
constexpr uint64_t kForced = 0x0A2C87B322A9F541ull;
constexpr uint64_t kTcTransition = 0x0B7E27F3006D85F6ull;  // SET_TRANSITION_TIMECYCLE_MODIFIER(hash, seconds)

uint32_t forcedPersist() {
    if (!game::nativeOk(kForced)) return 0;
    uint32_t persist = 0, other = 0;
    vh::invoke<void>(kForced, &persist, &other);
    return persist;
}

void force(bool clouds) {
    if (!game::nativeOk(kSetWeather)) return;
    vh::invoke<void>(kSetWeather, g_hash, 1, 1, 0, 0.0f, clouds ? 2 : 0, 0);  // now, persistent; 2: clouds too
}

void setFrozen(bool on) {
    if (game::nativeOk(kFrozen)) vh::invoke<void>(kFrozen, on ? 1 : 0);
}

// ---- 2.0.0 beta 31: a picked weather stays (Hanna, 30 Dec: the weather does not save) ----
// Up to beta 30 a pick was only put back with Keep This Weather on. In Hanna's log something let go of it every 30 s: the runner's own fix
// for stuck weather (larp-more-better's weather.rs, read there, none of it used here) counts how long a weather has been forced in free
// roam and can't know that somebody picked it: 15 s after a mission, 30 s after a save, else 2 minutes. Now:
//   - in free roam the pick is looked at every frame, and one that was let go is back in that same frame;
//   - once it has been let go after standing a while, it's freshened every few seconds: the game's weather stands still for three frames
//     (or, with Keep on Missions, runs for three), its own switch for that and back. Such a fix starts counting again when that changes, so
//     it never gets to the end. Where nothing lets go of it, none of this is done;
//   - missions, activities and cutscenes have their own weather, and the pick is back once they're over. With Keep on Missions it stays then too;
//   - a weather somebody else forces in free roam (another mod's menu) is newer than the pick: the pick waits, and is back 3 s after that
//     one is let go. Two that both put theirs back would flicker: the pick waits then as well, and the menu says why.
enum class Has { Us, Story, Other };
struct Hold {
    Has who = Has::Us;
    int idx = -1;              // the forced weather's number, as the game had it when ours went on (-1: can't be read here)
    bool refused = false;      // the game hasn't loaded that weather: nothing to hold
    double putAt = -1e9;       // ours went on, by you or by this
    double from = -1e9;        // ours has stood since
    double lostAt = -1e9, storyAt = -1e9, freeAt = -1e9, waitTill = 0, next = 0;
    int quick = 0;             // put back again and again, each time gone within moments
    bool said = false;         // told once for each pick
    int letGo = 0;             // times it was let go after standing a while
    bool fresh = false, freshNo = false, turning = false, turnBack = false;
    int turnFrames = 0, letGoFresh = 0;
    double turnAt = 0, turnNext = 0;
} g_hold;
bool g_started = false;         // the world has been there once this session
double g_arrive = -1;           // when the world came back after a black screen or a switch; 0: seen to
double g_saveAt = 0;           // what's picked goes to weather.ini then (0: nothing new)
constexpr double kFreshEvery = 5.0, kStood = 8.0, kAfterStory = 3.0, kFreeFor = 3.0, kMoments = 1.5, kStandoff = 30.0;

void freshEnd() {
    if (g_hold.turning) setFrozen(g_hold.turnBack);
    g_hold.turning = false;
}
void freshTick(double now, const weatherfix::Sky& sky) {
    Hold& H = g_hold;
    if (H.turning) {
        if (++H.turnFrames >= 3 && now - H.turnAt >= 0.05) freshEnd(), H.turnNext = now + kFreshEvery;
    } else if (H.fresh && now >= H.turnNext) {
        H.turning = true, H.turnFrames = 0, H.turnAt = now;
        H.turnBack = sky.known ? sky.frozen : g_keep;
        setFrozen(!H.turnBack);
    }
}
bool storyHasIt() {  // a mission, an activity or a cutscene
    constexpr uint64_t kCutscene = 0x5729033625EDA6F2ull;
    return weatherfix::missionNow() == 1 || (game::nativeOk(kCutscene) && vh::invoke<BOOL>(kCutscene));
}
bool awayNow() { return CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS(); }
void changed() { g_saveAt = util::now() + 1.0; }  // you picked something: kept once you stop going through the list

// ---- the script timecycle modifier (Rain, Snow) ----
void tcApply(float seconds) {
    if (!g_tcHash || !game::nativeOk(kTcTransition)) return;
    vh::invoke<void>(kTcTransition, g_tcHash, seconds);
    GRAPHICS::SET_TIMECYCLE_MODIFIER_STRENGTH(g_tcStrength);
    g_tcIndex = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
}

void tcSet(const char* name, float strength) {
    g_tcHash = util::joaat(name);
    g_tcStrength = strength;
    g_tcReapplied = 0;
    tcApply(1.0f);
    g_tcCheck = util::now() + 2.0;
    util::log("weather: timecycle module %s (0x%08X) at %.2f, index %d", name, g_tcHash, strength, g_tcIndex);
}

void tcClear() {
    if (!g_tcHash) return;
    // Only ours: another script's modifier (a mission's) is left alone.
    if (GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX() == g_tcIndex) GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
    g_tcHash = 0;
    g_tcIndex = -1;
}

// ---- the snow level ----
// Worked out every frame in 0x1F6D020 as `override >= 0 ? override : blend(prev.Snow, next.Snow)`, the override being
// a float at 0xAB46408 that the game starts at -0.01 and never changes, and no native sets. It puts snow on cars and
// specks on grass. the engine writes it only on 1.0.2.1, after checking the code that reads it.
constexpr uint32_t kSnowReaderRva = 0x01F6D020;   // sub rsp,28h; vmovss xmm0,[rip+08BD93DCh] (-> 0xAB46408)
constexpr uint32_t kSnowOverrideRva = 0x0AB46408;
const uint8_t kSnowReader[] = {0x48, 0x83, 0xEC, 0x28, 0xC5, 0xFA, 0x10, 0x05, 0xDC, 0x93, 0xBD, 0x08};
int g_snowState = 0;  // 0 unchecked, 1 ok, -1 not this build
float* g_snowLevel = nullptr;

// The game's weather type table (read by the hash lookup at 0x1CD5210), for the lab's `wdump`: count at 0xAB45E80,
// array at 0xAB45EB8, 0x38 bytes each: +0x00 name hash, +0x28 the type's data. Remap table: count 0xAB45ED4, pairs
// {from, to} at 0xAB45ED8.
constexpr uint32_t kTypeCountRva = 0x0AB45E80, kTypeArrayRva = 0x0AB45EB8;
constexpr uint32_t kRemapCountRva = 0x0AB45ED4, kRemapArrayRva = 0x0AB45ED8;

bool snowOk() {
    if (g_snowState) return g_snowState > 0;
    g_snowState = -1;
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    if (!base) return false;
    MEMORY_BASIC_INFORMATION mi;
    uint32_t pe = 0, stamp = 0;
    if (!VirtualQuery(base, &mi, sizeof mi) || mi.State != MEM_COMMIT) return false;
    memcpy(&pe, base + 0x3C, 4);
    if (pe < 0x40 || pe > 0x1000) return false;
    memcpy(&stamp, base + pe + 8, 4);
    if (stamp != OBM_GAME_BUILD) { util::log("weather: snow level off: game build %u isn't 1.0.2.1", stamp); return false; }
    if (!VirtualQuery(base + kSnowReaderRva, &mi, sizeof mi) || mi.State != MEM_COMMIT ||
        memcmp(base + kSnowReaderRva, kSnowReader, sizeof kSnowReader) != 0) {
        util::log("weather: snow level off: the snow code isn't where 1.0.2.1 has it");
        return false;
    }
    if (!VirtualQuery(base + kSnowOverrideRva, &mi, sizeof mi) || mi.State != MEM_COMMIT ||
        !(mi.Protect & 0xCC)) {  // PAGE_READWRITE, _WRITECOPY, _EXECUTE_READWRITE, _EXECUTE_WRITECOPY
        util::log("weather: snow level off: its value isn't writable (protect 0x%X)", unsigned(mi.Protect));
        return false;
    }
    g_snowLevel = reinterpret_cast<float*>(const_cast<uint8_t*>(base) + kSnowOverrideRva);
    g_snowState = 1;
    util::log("weather: snow level ready (override now %.2f)", *g_snowLevel);
    return true;
}

bool readMem(uint64_t p, void* out, size_t n) {
    if (p < 0x10000) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof mi) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    memcpy(out, reinterpret_cast<const void*>(p), n);
    return true;
}

bool setSnowLevel(float v) {
    if (!snowOk()) return false;
    *g_snowLevel = v;
    util::log("weather: snow level %.2f (game snow level %.2f)", v, MISC::GET_SNOW_LEVEL());
    return true;
}

// ---- the snow on the ground (0.13.0) ----
// The game has a whole renderer for snow lying on the ground, unused (read in 1.0.2.1, research/weather/SNOW-NOTES.md):
// one object, made at boot (0x5778780 -> 0x5780C90), its pointer at image+0x92E32C8 (0x850 bytes):
//   +0x220 the coverage type, as Red Dead Redemption 2's: 0 primary, 1 secondary (both "secondary_coverage"),
//          2 xmas ("xmas_coverage"), 3 xmas secondary. Only 0 is ever set (0x5780FF0); nothing in this build sets 2.
//   +0x228 CFallenSnowData (common:/data/effects/fallensnow.xml): +0x228 Enabled, +0x230 its eight items (0x40 bytes:
//          SnowIntensity, SnowWrap, ... SnowFadeStart +0x1C, SnowFadeEnd +0x20, ... Threshold +0x2C, NoiseOff +0x30,
//          Season +0x34, Channel +0x38), +0x238 their count.
//   +0x2A0, +0x2A8, +0x2B0 the GPU constant buffers made from the items once, at boot (0x5782540): winter, spring and
//          the third set. The draw (0x3A07860) binds +0x2A0 (types 0, 1) or +0x2B0 (types 2, 3), and +0x2A8.
// Whether it draws at all (0xF6D430): the winter items' furthest fade (210 m) has to be over a limit (0xF6D4E0): 512 m
// for types 0 and 1, so the ground never gets snow there; 0 for the xmas types. That is the switch: type 2 draws
// everywhere, with the third set's thin look (threshold 0.7). Snow on the Ground sets type 2 and points the buffers it
// binds at winter's full cover (Covered and up), and gives the items winter's values pushed out (they're read live for
// the draw's limit and for where feet and wheels sink in). Everything is put back when it's off.
// The second gate (first in-game test, 15 Dec: only grass and verges got speckled white): each frame 0x3A07860 works
// out how much snow has built up from the air temperature at the camera (0x506F480: the timecycle's temperature plus the
// area's), full at 2.5 C or colder, none from 4 C (+0x814 / +0x818), into the per-frame block (0x91651D0); that and
// +0x808 pick the draw with the built-up layer (0x3A083DC). In Leonida it's never cold, so it's always 0. +0x810 set
// skips the temperature (the factor is 1): Snow on the Ground sets +0x810 and +0x808, and puts them back after.
struct FallenItem {
    float intensity, wrap, specInt, roughness, bumpScale, sharpness, normalBlend, fadeStart, fadeEnd, noise1, noise2,
        threshold;
    int32_t noiseOff, season, channel;
    float extra;
};
static_assert(sizeof(FallenItem) == 0x40, "CFallenSnowData item");

struct Ground { const char* name; float level; float wrap; float fadeStart, fadeEnd; bool solid; bool winterLook; };
const Ground kGround[] = {
    {"None", -0.01f, 0.f, 0.f, 0.f, false, false},
    {"Light", 0.5f, 0.f, 0.f, 0.f, false, false},             // the xmas coverage with its own thin look
    {"Covered", 0.85f, 0.7f, 600.f, 800.f, false, true},      // winter's full cover
    {"Deep", 1.0f, 1.0f, 1500.f, 2000.f, true, true},
    {"Extreme", 1.0f, 1.0f, 8000.f, 10000.f, true, true},
};
const int kGroundCount = int(sizeof kGround / sizeof kGround[0]);
const char* const kGroundPicks[] = {"Follow the Snow", "None", "Light", "Covered", "Deep", "Extreme"};

constexpr uint32_t kSnowObjRva = 0x092E32C8;   // the fallen snow renderer (set at 0x57787A5)
constexpr int kTypeOff = 0x220, kEnabledOff = 0x228, kItemsOff = 0x230, kCountOff = 0x238, kBufOff = 0x2A0;
// The third gate (in-game tests in Vodka and darner, 15 Dec: type 2, built up, every setting right, and still nothing on
// the ground): the coverage texture, which says where snow lies. The draw (0x3A07D10) binds the xmas coverage, a texture
// pointer at image+0x9165038 that the streamer fills from asset 0xD90A0D368B5154D6 only while it's empty (0xF6D36C), or
// when there's none the engine's default, image+0xA958670: the 1x1 opaque black made at boot (0x5BFE430, 0xFF000000).
// That asset isn't in 1.0.2.1, so the coverage is black and no snow lies anywhere. Snow on the Ground puts the engine's
// 1x1 white (image+0x9DD6F30, made beside it: 0x5BFE957) in the slot: snow everywhere the shader draws. Only the type's
// set-up (0x3A07550) clears the slot; it's put back when Snow on the Ground is off.
constexpr uint32_t kCoverRva = 0x09165038, kWhiteTexRva = 0x09DD6F30;
struct CodeSig { uint32_t rva; uint8_t n; uint8_t b[24]; };
const CodeSig kSnowCode[] = {
    {0x057787A5, 7, {0x48, 0x89, 0x35, 0x1C, 0xAB, 0xB6, 0x03}},                    // mov [0x92E32C8], rsi
    {0x05780CC4, 7, {0x0F, 0xB7, 0x86, 0x38, 0x02, 0x00, 0x00}},                    // movzx eax, word [rsi+238h]
    {0x05780CD4, 7, {0x48, 0x8B, 0x8E, 0x30, 0x02, 0x00, 0x00}},                    // mov rcx, [rsi+230h]
    {0x03A07AEE, 6, {0x8B, 0x8E, 0x20, 0x02, 0x00, 0x00}},                          // mov ecx, [rsi+220h]
    {0x03A07B06, 8, {0x48, 0x8B, 0x84, 0x06, 0xA0, 0x02, 0x00, 0x00}},              // mov rax, [rsi+rax+2A0h]
    {0x03A07B58, 7, {0x48, 0x8B, 0x86, 0xA8, 0x02, 0x00, 0x00}},                    // mov rax, [rsi+2A8h]
    {0x00F6D5CF, 13, {0x8B, 0x8E, 0x20, 0x02, 0x00, 0x00, 0xC5, 0xF8, 0x28, 0xF0, 0x83, 0xF9, 0x03}},
    {0x05780FF0, 17, {0x83, 0xB9, 0x20, 0x02, 0x00, 0x00, 0x00, 0xC7, 0x81, 0x20, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {0x03A07550, 11, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0xC5, 0xF8, 0x57, 0xC0}},  // coverage type set up
    // mov rax, [0x9165038]; test rax, rax; jne; mov rax, [0xA958670]: the coverage texture, the black default without
    {0x03A07D10, 19, {0x48, 0x8B, 0x05, 0x21, 0xD3, 0x75, 0x05, 0x48, 0x85, 0xC0, 0x75, 0x07, 0x48, 0x8B, 0x05, 0x4D, 0x09, 0xF5, 0x06}},
    {0x00F6D36C, 8, {0x48, 0x83, 0x3D, 0xC4, 0x7C, 0x1F, 0x08, 0x00}},              // cmp [0x9165038], 0: fills an empty slot only
    {0x05BFE93D, 10, {0x48, 0xB9, 0xB0, 0x57, 0xFC, 0xD6, 0x0A, 0xB0, 0x74, 0xEF}},  // movabs rcx, the 1x1 white's name
    {0x05BFE957, 7, {0x48, 0x89, 0x05, 0xD2, 0x85, 0x1D, 0x04}},                    // mov [0x9DD6F30], rax: the 1x1 white
};

uint8_t* g_snowObj = nullptr;       // the renderer, once checked
FallenItem* g_fallen = nullptr;     // its eight items
FallenItem g_fallenOrig[8];         // as the game had them
uint64_t g_bufOrig[3] = {};         // its three constant buffers
int32_t g_typeOrig = 0;
uint8_t g_flagsOrig[2] = {};        // +0x808 (the built-up layer) and +0x810 (no temperature) as the game had them
bool g_fallenChanged = false;
int g_fallenState = 0;              // 0 not looked, 1 ready, -1 not this build / not made yet
std::string g_fallenWhy;
int g_groundSel = 0;                // the Snow on the Ground list: 0 follow the snow, else kGround index + 1
int g_groundNow = 0;                // kGround index in force
bool g_winterHeld = false;          // the season held at winter (renderer not usable)
float g_levelNow = -0.01f, g_levelTarget = -0.01f;  // the snow level, eased towards its target
double g_groundCheck = 0;
void* g_testSnowObj = nullptr;      // the simulator's renderer (testFallen)
uint8_t* g_testImage = nullptr;     // the simulator's image (testSnowImage): the coverage slot and the white texture
uint64_t g_coverOrig = 0;           // the coverage slot as the game had it
bool g_coverSet = false;            // the 1x1 white is in it

bool fallenShape(const FallenItem* it) {
    for (int i = 0; i < 8; ++i) {
        const FallenItem& f = it[i];
        if (f.channel != (i & 1) || f.season < 0 || f.season > 3 || f.season != it[i & ~1].season) return false;
        if (!(f.fadeStart > 0.f && f.fadeEnd >= f.fadeStart && f.fadeEnd < 1e6f) || !(f.intensity >= 0.f && f.intensity <= 10.f))
            return false;
    }
    return it[0].season == 0;
}

template <class T> T objAt(int off) { T v; memcpy(&v, g_snowObj + off, sizeof v); return v; }
template <class T> void objSet(int off, T v) { memcpy(g_snowObj + off, &v, sizeof v); }

// The coverage texture: the engine's 1x1 white while there's snow on the ground, the game's own (black) after.
void coverApply(bool on) {
    uint8_t* base = g_testImage ? g_testImage : g_testSnowObj ? nullptr : static_cast<uint8_t*>(getGameBase());
    if (!base) return;
    const uint64_t slot = reinterpret_cast<uint64_t>(base) + kCoverRva;
    uint64_t cur = 0, white = 0;
    if (!readMem(slot, &cur, 8)) return;
    if (!on) {
        if (g_coverSet && readMem(reinterpret_cast<uint64_t>(base) + kWhiteTexRva, &white, 8) && cur == white)
            memcpy(reinterpret_cast<void*>(slot), &g_coverOrig, 8);
        g_coverSet = false;
        return;
    }
    if (!readMem(reinterpret_cast<uint64_t>(base) + kWhiteTexRva, &white, 8) || !white || cur == white) return;
    if (!g_coverSet) util::log("weather: snow on the ground: coverage texture %llX -> the 1x1 white %llX", (unsigned long long)cur,
                               (unsigned long long)white);
    g_coverOrig = cur;  // the game's (0: none streamed, the black default drawn), or what its set-up left
    memcpy(reinterpret_cast<void*>(slot), &white, 8);
    g_coverSet = true;
}

// The renderer, checked: the build, the code that sets and reads each field, then the object itself.
bool fallenReady() {
    if (g_fallenState) return g_fallenState > 0;
    if (g_testSnowObj) {
        g_snowObj = static_cast<uint8_t*>(g_testSnowObj);
    } else {
        if (!snowOk()) { g_fallenState = -1; g_fallenWhy = "1.0.2.1 only"; return false; }
        const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
        for (const CodeSig& c : kSnowCode) {
            uint8_t got[24] = {};
            if (!readMem(reinterpret_cast<uint64_t>(base) + c.rva, got, c.n) || memcmp(got, c.b, c.n) != 0) {
                g_fallenState = -1;
                g_fallenWhy = "the snow renderer's code isn't where 1.0.2.1 has it";
                util::log("weather: snow on the ground off: code at 0x%X differs", c.rva);
                return false;
            }
        }
        uint64_t obj = 0;
        if (!readMem(reinterpret_cast<uint64_t>(base) + kSnowObjRva, &obj, 8) || !obj) {
            g_fallenWhy = "the snow renderer isn't made yet";  // looked at again next time
            return false;
        }
        uint8_t probe[0x2C0];
        if (!readMem(obj, probe, sizeof probe)) { g_fallenWhy = "the snow renderer can't be read"; return false; }
        g_snowObj = reinterpret_cast<uint8_t*>(obj);
    }
    const uint64_t items = objAt<uint64_t>(kItemsOff);
    const uint16_t count = objAt<uint16_t>(kCountOff);
    FallenItem probe[8];
    if (count != 8 || !readMem(items, probe, sizeof probe) || !fallenShape(probe) || !objAt<uint64_t>(kBufOff) ||
        !objAt<uint64_t>(kBufOff + 8) || !objAt<uint64_t>(kBufOff + 16)) {
        g_fallenState = -1;
        g_fallenWhy = "the snow renderer isn't as 1.0.2.1 makes it";
        util::log("weather: snow on the ground off: renderer at %p: %u items at 0x%llX, buffers %llX %llX %llX", g_snowObj, count,
                  (unsigned long long)items, (unsigned long long)objAt<uint64_t>(kBufOff), (unsigned long long)objAt<uint64_t>(kBufOff + 8),
                  (unsigned long long)objAt<uint64_t>(kBufOff + 16));
        g_snowObj = nullptr;
        return false;
    }
    g_fallen = reinterpret_cast<FallenItem*>(items);
    memcpy(g_fallenOrig, g_fallen, sizeof g_fallenOrig);
    for (int i = 0; i < 3; ++i) g_bufOrig[i] = objAt<uint64_t>(kBufOff + 8 * i);
    g_typeOrig = objAt<int32_t>(kTypeOff);
    g_flagsOrig[0] = objAt<uint8_t>(0x808);
    g_flagsOrig[1] = objAt<uint8_t>(0x810);
    g_fallenState = 1;
    util::log("weather: snow on the ground: renderer at %p (coverage type %d, enabled %u, items at %p, buffers %llX %llX %llX)",
              g_snowObj, g_typeOrig, unsigned(objAt<uint8_t>(kEnabledOff)), (void*)g_fallen, (unsigned long long)g_bufOrig[0],
              (unsigned long long)g_bufOrig[1], (unsigned long long)g_bufOrig[2]);
    return true;
}

// The look for one strength (0 none: the game's own, put back).
void fallenApply(int g) {
    if (g_fallenState != 1) return;
    if (!fallenShape(g_fallen)) {  // the renderer was remade (a reload): check it again next time
        util::log("weather: snow on the ground: the renderer changed; checking again");
        g_fallenState = 0;
        g_fallenChanged = false;
        return;
    }
    if (g <= 0) {
        if (g_fallenChanged) {
            memcpy(g_fallen, g_fallenOrig, sizeof g_fallenOrig);
            for (int i = 0; i < 3; ++i) objSet<uint64_t>(kBufOff + 8 * i, g_bufOrig[i]);
            objSet<int32_t>(kTypeOff, g_typeOrig);
            objSet<uint8_t>(0x808, g_flagsOrig[0]);
            objSet<uint8_t>(0x810, g_flagsOrig[1]);
            coverApply(false);
        }
        g_fallenChanged = false;
        return;
    }
    const Ground& k = kGround[g];
    for (int i = 0; i < 8; ++i) {
        FallenItem v = g_fallenOrig[i & 1];  // winter, terrain or props
        v.season = g_fallenOrig[i].season;
        v.channel = g_fallenOrig[i].channel;
        v.extra = g_fallenOrig[i].extra;
        if (k.wrap > 0.f) {
            v.wrap = std::max(v.wrap, k.wrap);
            v.threshold = 0.f;
            v.intensity = std::max(v.intensity, 1.f);
        }
        if (k.fadeEnd > 0.f) {
            v.fadeStart = std::max(v.fadeStart, k.fadeStart);
            v.fadeEnd = std::max(v.fadeEnd, k.fadeEnd);
        }
        if (k.solid) v.noiseOff = 1;
        if (memcmp(&g_fallen[i], &v, sizeof v) != 0) g_fallen[i] = v;
    }
    // The buffers the draw binds: winter's full cover for Covered and up, the game's own (the xmas look) for Light.
    for (int i = 0; i < 3; ++i) {
        const uint64_t want = k.winterLook ? g_bufOrig[0] : g_bufOrig[i];
        if (objAt<uint64_t>(kBufOff + 8 * i) != want) objSet<uint64_t>(kBufOff + 8 * i, want);
    }
    if (objAt<int32_t>(kTypeOff) != 2) objSet<int32_t>(kTypeOff, 2);  // xmas coverage: drawn everywhere
    if (objAt<uint8_t>(0x810) != 1) objSet<uint8_t>(0x810, 1);        // built up whatever the temperature
    if (objAt<uint8_t>(0x808) != 1) objSet<uint8_t>(0x808, 1);        // and drawn with the built-up layer
    coverApply(true);                                                   // and lying everywhere (the coverage white)
    g_fallenChanged = true;
}

// ---- snow on the ground, 1.3.3 (Nate: "i was expecting snow on the ground") ----
// The way that works (facts from Dynamic Weather & Seasons by lagman-kgierek, GPL-3.0; this is our own code, see
// THIRD-PARTY.txt): on the fallen snow renderer (image+0x92E32C8), the xmas coverage type (+0x220 = 2) and "no
// temperature" (+0x810 = 1), and in the coverage slot (image+0x9165038) the game's white texture kept at
// image+0x9F361D0 (not the 1x1 white at 0x9DD6F30 the lab tried in 0.13.0, and the eight items and +0x808 left as the
// game has them). The renderer re-reads its draw limit (+0x3E8: 512 m with no snow, 0 with it) only once the camera is
// more than 1 m from the spot it keeps at +0x3F0, so moving that spot has it look again on the next frame; until the
// cover is built (+0x218 not 0) that's done again each second (2 minutes at most).
constexpr uint32_t kCoverWhiteRva = 0x09F361D0;
struct Cover {
    bool on = false;          // ours is on the renderer
    uint64_t obj = 0;         // the renderer it's on
    int32_t type = 0;         // the game's values, put back when it's off
    uint8_t temp = 0;
    uint64_t tex = 0;
    bool built = false;
    int rechecks = 0;
    double nextRecheck = 0;
    int state = 0;            // 0 not looked, 1 ready, -1 not this build
    uint64_t buf2 = 0;        // 1.3.3 (Nate's first try: nothing showed): the game's buffer in the xmas slot (+0x2B0)
    uint8_t layer = 0;        // and +0x808 (the built-up layer), put back when it's off
    float nearR = 32.f;       // and +0x3EC (32 m: Nate's 09e752a, "a giant circle of no snow around me")
    int lookNow = -1;         // the look written now
    double nextLog = 0;
    int logs = 0;
};
Cover g_cover;
int g_groundMode = 0;         // the Snow on the Ground row: 0 with the snow, 1 always, 2 never
// 1.3.3: how the cover looks. 0 Light: the xmas coverage's own thin look (as Dynamic Weather & Seasons sets it);
// 1 Full: the winter cover's buffer in the xmas slot (the draw binds +0x2B0 for the xmas types: winter's is at +0x2A0);
// 2 Deep: that, and the built-up layer drawn too (+0x808). Each is logged with the renderer's state, to see which shows.
int g_coverLook = 0;  // 1.3.3: Light first (Nate on Full: "its just a giant circle around me")
// 1.3.3 (Nate: "make it an option if the players want to wait ... if they want it instant thats fine aswell"): 0 the snow
// builds up over about a minute (the snow level eased up, a notice says so), 1 it's there at once
int g_snowBuild = 0;
// 1.3.3 (Nate on 09e752a: snow on the ground, "but theres a giant circle of no snow around me"): the renderer keeps a
// second distance of 32 m at +0x3EC beside its draw limit, and the log put the hole there. Fill In sets it to 0, so
// the cover reaches your feet; the Game's Way keeps the 32 m. Logged both ways, to see which the hole follows.
int g_snowNear = 0;
double g_coverOffAt = 0;      // when the cover goes off, once it's stayed unwanted (0: not going off)
bool g_buildSaid = false;

uint8_t* coverBase() { return g_testImage ? g_testImage : static_cast<uint8_t*>(getGameBase()); }

bool coverCodeOk() {
    if (g_cover.state) return g_cover.state > 0;
    if (g_testImage) return (g_cover.state = 1), true;
    if (!snowOk()) { g_cover.state = -1; return false; }
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    for (const CodeSig& c : kSnowCode) {
        uint8_t got[24] = {};
        if (!readMem(reinterpret_cast<uint64_t>(base) + c.rva, got, c.n) || memcmp(got, c.b, c.n) != 0) {
            util::log("weather: snow on the ground off: code at 0x%X isn't what 1.0.2.1 has", c.rva);
            g_cover.state = -1;
            return false;
        }
    }
    g_cover.state = 1;
    return true;
}

void coverRecheck(uint64_t obj) {
    float x = 0.f;
    if (readMem(obj + 0x3F0, &x, 4) && x == x) {
        x += 100.f;
        memcpy(reinterpret_cast<void*>(obj + 0x3F0), &x, 4);
    }
}

// 1.3.3 (Nate's screenshot from the air: snow everywhere but a sharp-edged bare circle about 200 m around the camera,
// roofs and trees in it bare too): the cover's own distances. Each of the renderer's eight items has a fade (start,
// end); the draw's constant buffers (+0x2A0..+0x2B0) are made from them at boot. Fill In looks for those fades in the
// items and in the memory the three buffers point at, and sets them to start at your feet (0 to 1 m); the Game's Way
// and off put them back. Every place found is logged, so the next log says whether the circle follows them.
struct FadeHit { uint64_t at; float orig[2]; };
FadeHit g_fadeHits[24];
// 1.3.3 snow tests (Nate on eca2e43: "switching between thick far away and even moves it closer and farther"). The
// look switch swaps which buffer the draw binds, so the circle's size is in the buffers. Their data (field 3, 0x70 bytes:
// terrain then props, 13 numbers each) holds each fade as a scale and a bias, 1/(end-start) and -start/(end-start):
// winter's 0.0333 and -6 is 180-210 m, the third set's -4.3264 is 129.8-159.8 m (the items' own). Snow grows with the
// distance: saturate(distance * scale + bias). Scale 0 and bias 1 is full snow from your feet.
// Test A: that written in the buffers' data (it shows if the game sends it to the card when it draws).
// Test B: that, and in every copy of the buffers' data found in the memory shared with the card (searched once, on a
// thread). Both logged; off puts every number back.
uint64_t g_cbArea[8] = {};
int g_cbCount = 0;
struct CbHit { uint64_t at; float was; };
std::vector<CbHit> g_cbHits;
bool g_test1 = false, g_test2 = false;  // Test A, Test B
bool g_feetOn = true;  // Snow at Your Feet (1.3.5: on unless the file snow_feet.off is there), read when the page is made
bool g_test1On = false;
uint8_t g_cbData[3][0x70] = {};  // the three buffers' data as the game made it
uint64_t g_cbObj[3] = {}, g_cbPtr[3] = {}, g_cbGpu[3] = {};
std::mutex g_scanMx;
std::vector<std::pair<uint64_t, int>> g_scanHits;  // where a copy is, and which buffer's
std::atomic<int> g_scanState{0};                   // 0 not searched, 1 searching, 2 done
std::string g_scanSaid;
int g_fadeCount = 0;
uint64_t g_fadeObj = 0;
bool g_fadeOn = false;

bool memWritable(uint64_t p) {
    MEMORY_BASIC_INFORMATION mi;
    return VirtualQuery(reinterpret_cast<void*>(p), &mi, sizeof mi) && mi.State == MEM_COMMIT &&
           !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) && (mi.Protect & 0xCC);
}

void fadeAdd(uint64_t at, const float* v) {
    for (int i = 0; i < g_fadeCount; ++i) if (g_fadeHits[i].at == at) return;
    if (g_fadeCount >= 24 || !memWritable(at)) return;
    g_fadeHits[g_fadeCount].at = at;
    g_fadeHits[g_fadeCount].orig[0] = v[0];
    g_fadeHits[g_fadeCount].orig[1] = v[1];
    ++g_fadeCount;
}

void snowTest1(bool on);
void snowTests();
void fadeProbe(uint64_t obj) {
    g_fadeCount = 0;
    g_cbCount = 0;
    g_fadeOn = false;
    g_fadeObj = obj;
    uint64_t items = 0;
    uint16_t count = 0;
    FallenItem it[8];
    if (!readMem(obj + kItemsOff, &items, 8) || !readMem(obj + kCountOff, &count, 2) || count != 8 || !readMem(items, it, sizeof it))
        return util::log("weather: snow on the ground: fades: the items can't be read (%u at %llX)", unsigned(count), (unsigned long long)items);
    float pairs[8][2];
    int np = 0;
    for (int i = 0; i < 8; ++i) {
        util::log("weather: snow on the ground: item %d (season %d, %s): fade %.1f-%.1f, intensity %.2f, threshold %.2f, wrap %.2f", i,
                  it[i].season, it[i].channel ? "props" : "terrain", it[i].fadeStart, it[i].fadeEnd, it[i].intensity, it[i].threshold, it[i].wrap);
        if (it[i].fadeStart > 0.5f && it[i].fadeEnd >= it[i].fadeStart && it[i].fadeEnd < 1e5f) {
            pairs[np][0] = it[i].fadeStart; pairs[np][1] = it[i].fadeEnd; ++np;
            fadeAdd(items + i * sizeof(FallenItem) + offsetof(FallenItem, fadeStart), &it[i].fadeStart);
        }
    }
    const int inItems = g_fadeCount;
    for (int b = 0; b < 3; ++b) {
        uint64_t buf = 0, q[16] = {};
        if (!readMem(obj + kBufOff + 8 * b, &buf, 8) || !buf || !readMem(buf, q, sizeof q)) continue;
        g_cbObj[b] = buf, g_cbPtr[b] = q[3], g_cbGpu[b] = q[4];
        if (!readMem(q[3], g_cbData[b], 0x70)) memset(g_cbData[b], 0, 0x70);
        util::log("weather: snow on the ground: buffer %d at %llX: %llX %llX %llX %llX %llX %llX %llX %llX", b, (unsigned long long)buf,
                  (unsigned long long)q[0], (unsigned long long)q[1], (unsigned long long)q[2], (unsigned long long)q[3],
                  (unsigned long long)q[4], (unsigned long long)q[5], (unsigned long long)q[6], (unsigned long long)q[7]);
        // 1.3.3 test: what the draw's buffer holds (fields 3 and 4 look like its data: a copy in memory and maybe the
        // GPU's own, written straight from here), logged as numbers, and kept for Snow Test 1
        for (int f = 3; f <= 4; ++f) {
            float v[32];
            const uint64_t at = q[f];
            if (at < 0x10000 || at > 0x7FFFFFFFFFFFull || !readMem(at, v, sizeof v)) {
                util::log("weather: snow test: buffer %d field %d (%llX) can't be read", b, f, (unsigned long long)at);
                continue;
            }
            std::string line;
            for (float x : v) line += util::fmt(" %g", double(x));
            util::log("weather: snow test: buffer %d field %d at %llX%s:%s", b, f, (unsigned long long)at, memWritable(at) ? "" : " (read-only)", line.c_str());
            bool have = false;
            for (int k = 0; k < g_cbCount; ++k) have = have || g_cbArea[k] == at;
            if (!have && g_cbCount < 8) g_cbArea[g_cbCount++] = at;
        }
        uint64_t look[17] = {buf};
        for (int k = 0; k < 16; ++k) look[k + 1] = q[k];
        for (uint64_t at : look) {
            if (at < 0x10000 || at > 0x7FFFFFFFFFFFull || (at & 3)) continue;
            for (uint64_t chunk = at; chunk < at + 0x1000; chunk += 0x100) {
                float f[64];
                if (!readMem(chunk, f, sizeof f)) break;
                for (int j = 0; j + 1 < 64; ++j)
                    for (int k = 0; k < np; ++k)
                        if (f[j] == pairs[k][0] && f[j + 1] == pairs[k][1]) fadeAdd(chunk + 4 * j, &f[j]);
            }
        }
    }
    util::log("weather: snow on the ground: fades found: %d in the items, %d in the draw's buffers", inItems, g_fadeCount - inItems);
    if (g_test1On) { g_cbHits.clear(); g_test1On = false; }  // a new renderer: the tests again on its buffers
    { std::lock_guard<std::mutex> lk(g_scanMx); g_scanHits.clear(); }
    if (g_scanState == 2) g_scanState = 0;
    if (g_test1 || g_test2) snowTests();
    for (int i = inItems; i < g_fadeCount; ++i)
        util::log("weather: snow on the ground: fade in a buffer at %llX: %.1f-%.1f", (unsigned long long)g_fadeHits[i].at,
                  g_fadeHits[i].orig[0], g_fadeHits[i].orig[1]);
}

// Fill In: the fades from your feet (on), or the game's back (off), where the renderer is still the one probed.
void fadeSet(uint64_t obj, bool on) {
    if (obj != g_fadeObj || on == g_fadeOn) return;
    const float atFeet[2] = {0.f, 1.f};
    int done = 0;
    for (int i = 0; i < g_fadeCount; ++i) {
        float cur[2];
        if (!readMem(g_fadeHits[i].at, cur, 8) || !memWritable(g_fadeHits[i].at)) continue;
        memcpy(reinterpret_cast<void*>(g_fadeHits[i].at), on ? atFeet : g_fadeHits[i].orig, 8);
        ++done;
    }
    g_fadeOn = on;
    util::log("weather: snow on the ground: fades %s (%d of %d places)", on ? "from your feet (Fill In)" : "the game's own back", done, g_fadeCount);
}

#if defined(_WIN32) && defined(_MSC_VER)
bool rpm(uint64_t at, void* out, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &got) && got == n;
}
bool wpm(uint64_t at, const void* v, size_t n) {
    SIZE_T put = 0;
    return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), v, n, &put) && put == n;
}
#else  // the simulator
bool rpm(uint64_t at, void* out, size_t n) { return readMem(at, out, n); }
bool wpm(uint64_t at, const void* v, size_t n) {
    if (!memWritable(at)) return false;
    memcpy(reinterpret_cast<void*>(at), v, n);
    return true;
}
#endif

// One copy of buffer b's data at `at`: its fades set to full snow from your feet (only real fades: a bias of -9999 is a
// set that never snows, left as it is).
void cbPatch(uint64_t at, int b) {
    for (int item = 0; item < 2; ++item) {
        const int k = item * 13 + 1;
        float sb[2];
        if (!rpm(at + 4 * k, sb, 8) || !(sb[1] > -1000.f) || sb[0] == 0.f) continue;
        const float full[2] = {0.f, 1.f};
        if (!wpm(at + 4 * k, full, 8)) continue;
        g_cbHits.push_back({at + 4 * k, sb[0]});
        g_cbHits.push_back({at + 4 * k + 4, sb[1]});
        util::log("weather: snow test: buffer %d's %s fade at %llX: scale %g, bias %g -> 0, 1 (%.1f-%.1f m -> from your feet)", b,
                  item ? "props" : "terrain", (unsigned long long)at, double(sb[0]), double(sb[1]), double(-sb[1] / sb[0]),
                  double((1.f - sb[1]) / sb[0]));
    }
}

// Test B's search: every copy of the three buffers' data in memory shared with the card (write-combined or mapped), and
// near the buffers' own objects. On its own thread, reading with ReadProcessMemory (a region can go away meanwhile).
void cbScan() {
#if defined(_WIN32) && defined(_MSC_VER)
    uint8_t sig[3][0x70];
    memcpy(sig, g_cbData, sizeof sig);
    bool have[3] = {};
    for (int b = 0; b < 3; ++b)
        for (int i = 0; i < 0x70; ++i) have[b] = have[b] || sig[b][i];
    std::vector<std::pair<uint64_t, int>> hits;
    auto look = [&](uint64_t at, const uint8_t* bytes, size_t n) {
        for (size_t i = 0; i + 0x70 <= n; i += 4)
            for (int b = 0; b < 3; ++b)
                if (have[b] && memcmp(bytes + i, sig[b], 0x70) == 0) {
                    const uint64_t where = at + i;
                    if (where != g_cbPtr[b] && hits.size() < 64) hits.push_back({where, b});
                }
    };
    // near the objects: what their first 0x100 bytes point at, two steps out
    std::vector<uint64_t> todo, seen;
    for (int b = 0; b < 3; ++b) todo.push_back(g_cbObj[b]), todo.push_back(g_cbGpu[b]);
    for (int depth = 0; depth < 2; ++depth) {
        std::vector<uint64_t> next;
        for (uint64_t p : todo) {
            if (p < 0x10000 || p > 0x7FFFFFFFFFFFull || std::find(seen.begin(), seen.end(), p) != seen.end()) continue;
            seen.push_back(p);
            uint8_t buf[0x400];
            if (!rpm(p, buf, sizeof buf)) continue;
            look(p, buf, sizeof buf);
            for (int k = 0; k < 32; ++k) next.push_back(reinterpret_cast<uint64_t*>(buf)[k]);
        }
        todo.swap(next);
    }
    const size_t nearHits = hits.size();
    // memory shared with the card
    uint64_t at = 0x10000, scanned = 0;
    int regions = 0;
    std::vector<uint8_t> chunk(1 << 20);
    MEMORY_BASIC_INFORMATION mi;
    while (at < 0x7FFFFFFF0000ull && scanned < (3ull << 30) && VirtualQuery(reinterpret_cast<void*>(at), &mi, sizeof mi)) {
        const uint64_t base = uint64_t(mi.BaseAddress), size = mi.RegionSize;
        const bool shared = mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
                            ((mi.Protect & PAGE_WRITECOMBINE) || mi.Type == MEM_MAPPED) && (mi.Protect & 0xCC);
        if (shared && size <= (512ull << 20)) {
            ++regions;
            for (uint64_t off = 0; off < size; off += chunk.size() - 0x70) {
                const size_t n = size_t(std::min<uint64_t>(chunk.size(), size - off));
                if (n < 0x70 || !rpm(base + off, chunk.data(), n)) break;
                look(base + off, chunk.data(), n);
                scanned += n;
                if (off + n >= size) break;
            }
        }
        at = base + size;
    }
    std::lock_guard<std::mutex> lk(g_scanMx);
    g_scanHits = hits;
    g_scanSaid = util::fmt("%zu near the buffers, %zu in %d shared regions (%.0f MB looked at)", nearHits, hits.size() - nearHits, regions,
                           double(scanned) / 1048576.0);
    g_scanState = 2;
#else
    std::lock_guard<std::mutex> lk(g_scanMx);
    g_scanSaid = "not in the simulator";
    g_scanState = 2;
#endif
}

void snowTest1(bool on) {  // Test A (and B's first half)
    if (on == g_test1On) return;
    if (!on) {
        int back = 0;
        for (const CbHit& h : g_cbHits) back += wpm(h.at, &h.was, 4) ? 1 : 0;
        util::log("weather: snow test off: %d numbers put back", back);
        g_cbHits.clear();
        g_test1On = false;
        return;
    }
    g_cbHits.clear();
    for (int b = 0; b < 3; ++b)
        if (g_cbPtr[b]) cbPatch(g_cbPtr[b], b);
    if (g_test2) {
        std::lock_guard<std::mutex> lk(g_scanMx);
        for (const auto& h : g_scanHits) cbPatch(h.first, h.second);
        util::log("weather: snow test B: %zu copies of the buffers changed too", g_scanHits.size());
    }
    util::log("weather: snow test on: %zu numbers changed", g_cbHits.size());
    if (g_cbHits.empty()) util::notify("The snow test found nothing to change (it's in the log)");
    g_test1On = true;
}

// The two rows: A alone, or B (A and the copies, once the search is done).
// ---- 1.3.3: snow from your feet, made where the game makes its own (Nate on 9d3036c: "Still a circle"; the game code
// logged in that build, read with a disassembler):
//   0x5778780 makes the snow renderer: allocates it, stores it at image+0x92E32C8, then jumps to its set-up 0x5780C90.
//   The set-up reads fallensnow.xml into the items, sorts them by season, then calls 0x5782540, which packs each
//   season's terrain and props items into static data (image+0x9165040 winter, +0x9165120 spring, +0x91650B0 the third
//   set; 13 floats each, the fade as scale 1/(end-start) at +4 and bias -start/(end-start) at +8, props at +0x34), and
//   then makes the three buffers from that data with 0xAD0AD0 (2 elements of 0x34 bytes, flags 0x108, 0x2D), into
//   renderer +0x2A0, +0x2A8, +0x2B0. The card gets the data then and never again: changing it later shows nothing
//   (Tests A and B), while putting another buffer in the slot shows at once (Snow Cover's switch).
// So: a hook on 0x5782540 (put in as the plugin loads, the bytes there checked first). After the game's own packing, two
// more buffers are made the game's way from a copy of winter's and the third set's data with scale 0 and bias 1: snow
// from your feet. The game's own buffers are made as always. Snow Around You picks: Fill In puts ours in the slot the
// draw reads, the Game's Way the game's. If the renderer was already made when the hook went in, ours are made the
// same way the first time Fill In needs them.
constexpr uint32_t kPackRva = 0x05782540, kMakeCbRva = 0x00AD0AD0;
constexpr uint32_t kPackedRva[3] = {0x09165040, 0x09165120, 0x091650B0};  // the data of +0x2A0, +0x2A8, +0x2B0
const uint8_t kPackHead[16] = {0x48, 0x8B, 0x0D, 0x41, 0x2C, 0x9E, 0x03, 0x48, 0x85, 0xC9, 0x0F, 0x84, 0x49, 0x01, 0x00, 0x00};
const CodeSig kFeetCode[] = {
    {0x05780D5C, 5, {0xE8, 0xDF, 0x17, 0x00, 0x00}},  // the set-up's call of the packing
    {0x05780DB9, 5, {0xE8, 0x12, 0xFD, 0x34, 0xFB}},  // and of the buffers' making (0xAD0AD0)
    {0x05780D82, 10, {0xB9, 0x02, 0x00, 0x00, 0x00, 0xBA, 0x34, 0x00, 0x00, 0x00}},  // mov ecx, 2; mov edx, 0x34
    {0x057787A5, 7, {0x48, 0x89, 0x35, 0x1C, 0xAB, 0xB6, 0x03}},  // the renderer stored, before its set-up
};
struct Feet {
    std::atomic<int> hook{0};    // 0 not yet, 1 in, -1 not (why says)
    std::atomic<int> fired{0};   // times the game's packing ran through the hook
    std::atomic<bool> tooLate{false};
    double hookAfter = 0;
    uint64_t buf[3] = {};        // ours: [0] winter's, [2] the third set's, from your feet
    float was[3][4] = {};        // the game's scale and bias (terrain, props) they were made from
    int faults = 0;
    bool liveTried = false;
    char why[160] = {};
    std::string gateSaid;    // 2.0.0 beta 22: our own gate, where the ViceHook that's there hooks nothing: what it found
    bool safetyOff = false;  // 1.3.5: turned off at this start (the last one didn't get past starting)
} g_feet;
alignas(16) uint8_t g_feetData[3][0x70];
alignas(16) uint8_t g_feetDesc[3][0x40];
#if defined(_WIN32) && defined(_MSC_VER)
using PackFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
using MakeCbFn = void* (*)(int, int, uint64_t, void*, uint32_t, uint8_t, uint8_t, uint8_t, uint64_t);
PackFn g_packOrig = nullptr;

// One buffer from your feet, made from buffer b's packed data, as the set-up makes the game's (no C++ objects here: the
// fault guard around it).
void* makeFeetRaw(int b, uint64_t base) {
    memcpy(g_feetData[b], reinterpret_cast<const void*>(base + kPackedRva[b]), 0x68);
    float* f = reinterpret_cast<float*>(g_feetData[b]);
    g_feet.was[b][0] = f[1], g_feet.was[b][1] = f[2], g_feet.was[b][2] = f[14], g_feet.was[b][3] = f[15];
    for (int item = 0; item < 2; ++item) {
        const int k = item * 13 + 1;
        if (f[k] > 0.f && f[k + 1] > -1000.f) f[k] = 0.f, f[k + 1] = 1.f;
    }
    memset(g_feetDesc[b], 0, sizeof g_feetDesc[b]);
    void* data = g_feetData[b];
    const uint64_t size = 0x68;
    memcpy(g_feetDesc[b], &data, 8);
    memcpy(g_feetDesc[b] + 8, &size, 8);
    return reinterpret_cast<MakeCbFn>(base + kMakeCbRva)(2, 0x34, 0, g_feetDesc[b], 0x108, 0, 0x2D, 0, 0);
}
bool makeFeet(uint64_t base) {
    bool ok = true;
    for (int b : {0, 2}) {
        void* r = nullptr;
        __try {
            r = makeFeetRaw(b, base);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            r = nullptr;
            ++g_feet.faults;
        }
        g_feet.buf[b] = uint64_t(r);
        ok = ok && r;
    }
    return ok;
}
uint64_t packDetour(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    const uint64_t r = g_packOrig(a, b, c, d);
    makeFeet(uint64_t(getGameImage(nullptr)));
    ++g_feet.fired;
    return r;
}

// 2.0.0 beta 22: the ViceHook that comes with VISE before 1.1 says no to every hook. It is VISE's when it has this export, and once it
// knows the game's image (asked for before) its answer stands: after kFeetAsks of them our own gate goes in
// (gatehook.h). It's one instruction that is written over, in one go, so no thread of the starting game has to be held for it.
constexpr int kFeetAsks = 60;
gatehook::Hook g_feetGate{kPackRva, reinterpret_cast<void (*)(void*)>(&packDetour), reinterpret_cast<void (**)(void*)>(&g_packOrig), "the snow's distances"};
void feetGateOut() { gatehook::takeOut(g_feetGate); }
bool feetGateIn(uint64_t base) {
    if (!util::onPluginUnload(&feetGateOut)) return g_feet.gateSaid = "nothing would take it out again", false;
    g_feetGate.notes = &g_feet.gateSaid;
    std::string why;
    if (!gatehook::put(g_feetGate, base, &why)) return g_feet.gateSaid += "; " + why, false;
    gatehook::on(g_feetGate, true);
    g_feetGate.notes = nullptr;  // the log is there by the time it's taken out
    return true;
}

DWORD WINAPI feetHookMain(LPVOID) {
    const ULONGLONG t0 = GetTickCount64();
    // 1.3.5 (Nate, Dec 23: on by default, once it worked in his game on 1.3.4): on unless the player turned it off
    // (snow_feet.off beside the plugin). A safety: snow_feet.starting is written before the hook goes in and deleted
    // once the game has run for 20 s (bootReport). Found at the next start, that start never got that far (the game
    // closed while starting), so it's turned off and the player is told once.
    const std::wstring dir = util::dataDir();
    if (GetFileAttributesW((dir + L"snow_feet.off").c_str()) != INVALID_FILE_ATTRIBUTES) {
        snprintf(g_feet.why, sizeof g_feet.why, "off (Snow Settings > Snow at Your Feet)");
        g_feet.hook = -1;
        return 0;
    }
    if (GetFileAttributesW((dir + L"snow_feet.starting").c_str()) != INVALID_FILE_ATTRIBUTES) {
        if (FILE* h = _wfopen((dir + L"snow_feet.off").c_str(), L"wb")) fclose(h);
        DeleteFileW((dir + L"snow_feet.starting").c_str());
        DeleteFileW((dir + L"snow_feet.on").c_str());
        snprintf(g_feet.why, sizeof g_feet.why, "turned off: the game closed while starting last time, with it on");
        g_feet.safetyOff = true;
        g_feet.hook = -1;
        return 0;
    }
    if (FILE* h = _wfopen((dir + L"snow_feet.starting").c_str(), L"wb")) fclose(h);
    uint64_t base = 0;
    while (GetTickCount64() - t0 < 120000) {  // the game image and ViceHook, up to 2 minutes
        base = uint64_t(getGameImage(nullptr));
        if (base) break;
        Sleep(5);
    }
    if (!base) { snprintf(g_feet.why, sizeof g_feet.why, "the game image never showed up"); g_feet.hook = -1; return 0; }
    for (const CodeSig& c : kFeetCode) {
        uint8_t got[24] = {};
        if (!rpm(base + c.rva, got, c.n) || memcmp(got, c.b, c.n) != 0) {
            snprintf(g_feet.why, sizeof g_feet.why, "the code at 0x%X isn't what 1.0.2.1 has", c.rva);
            g_feet.hook = -1;
            return 0;
        }
    }
    HMODULE me = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&feetHookMain), &me);
    const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    const bool vises = vh && GetProcAddress(vh, "vise_compat_vicehook_init");
    for (int asks = 1; GetTickCount64() - t0 < 120000; ++asks) {
        uint64_t obj = 0;
        rpm(base + kSnowObjRva, &obj, 8);
        const int id = hookInstall(me, reinterpret_cast<void*>(base + kPackRva), reinterpret_cast<void*>(&packDetour),
                                   reinterpret_cast<void**>(&g_packOrig), kPackHead, sizeof kPackHead);
        if (id > 0 || (vises && asks == kFeetAsks && feetGateIn(base))) {
            uint64_t objNow = 0;
            rpm(base + kSnowObjRva, &objNow, 8);
            g_feet.tooLate = obj != 0 || (objNow != 0 && g_feet.fired == 0);
            g_feet.hookAfter = double(GetTickCount64() - t0) / 1000.0;
            g_feet.hook = 1;
            return 0;
        }
        if (vises && asks >= kFeetAsks) break;
        Sleep(2);  // ViceHook may not have started yet
    }
    snprintf(g_feet.why, sizeof g_feet.why, vises ? "VISE's ViceHook didn't take it, nor did our own gate" : "ViceHook didn't take the hook in 2 minutes");
    g_feet.hook = -1;
    return 0;
}
#else  // the simulator
bool makeFeet(uint64_t) { return false; }
#endif

void bootWatchStart() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (HANDLE h = CreateThread(nullptr, 0, feetHookMain, nullptr, 0, nullptr)) CloseHandle(h);
#endif
}

// Ours, when the hook came too late (the renderer made before it): made the first time Fill In needs them, on the
// script thread, from the packed data the game left (checked to still be its fades first).
void feetLive() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (g_feet.liveTried || g_feet.buf[0] || g_feet.buf[2] || g_feet.hook != 1 || !g_feet.tooLate) return;
    g_feet.liveTried = true;
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    float w[3] = {};
    if (!rpm(base + kPackedRva[0], w, sizeof w) || !(w[1] > 0.001f && w[1] < 10.f && w[2] < 0.f && w[2] > -1000.f)) {
        util::log("weather: snow from your feet: the game's packed data isn't its fades now (%g %g %g): not made", double(w[0]), double(w[1]),
                  double(w[2]));
        return;
    }
    util::log("weather: snow from your feet: the game made its snow before the hook went in: making ours now");
    const bool ok = makeFeet(base);
    util::log("weather: snow from your feet: made now: %s (winter's %llX, the third set's %llX, %d faults)", ok ? "ok" : "NOT made",
              (unsigned long long)g_feet.buf[0], (unsigned long long)g_feet.buf[2], g_feet.faults);
#endif
}

// What the hook did, once the game runs.
void bootReport() {
    static bool saidHook = false;
    static int saidFired = 0;
#if defined(_WIN32) && defined(_MSC_VER)
    // 1.3.5: the game got this far: the start with Snow at Your Feet on went fine (the safety's marker goes). The
    // player is told once when the safety turned it off.
    static double firstTick = -1;
    static bool markerGone = false, toldOff = false;
    const double now = util::now();
    if (firstTick < 0) firstTick = now;
    if (!markerGone && now - firstTick > 20) {
        markerGone = true;
        DeleteFileW((util::dataDir() + L"snow_feet.starting").c_str());
    }
    if (g_feet.safetyOff && !toldOff && now - firstTick > 8) {
        toldOff = true;
        util::notify("Snow at Your Feet was turned off: the game closed while starting last time, with it on. You can turn it on "
                     "again in Weather > Snow Settings.");
    }
#endif
    if (!saidHook && g_feet.hook != 0) {
        saidHook = true;
        if (!g_feet.gateSaid.empty()) util::log("weather: snow from your feet: our own gate: %s", g_feet.gateSaid.c_str());
        if (g_feet.hook < 0) util::log("weather: snow from your feet: no hook (%s)", g_feet.why);
        else util::log("weather: snow from your feet: hook on the game's packing in, %.3f s after the plugin loaded%s", g_feet.hookAfter,
                       g_feet.tooLate ? " (the renderer was already made: ours will be made when Fill In needs them)" : "");
    }
    if (g_feet.fired != saidFired) {
        saidFired = g_feet.fired;
        util::log("weather: snow from your feet: the game packed its snow (%d): ours made: winter's %llX (from its scale %g bias %g, props "
                  "%g %g), the third set's %llX (from %g %g, %g %g), %d faults", saidFired, (unsigned long long)g_feet.buf[0],
                  double(g_feet.was[0][0]), double(g_feet.was[0][1]), double(g_feet.was[0][2]), double(g_feet.was[0][3]),
                  (unsigned long long)g_feet.buf[2], double(g_feet.was[2][0]), double(g_feet.was[2][1]), double(g_feet.was[2][2]),
                  double(g_feet.was[2][3]), g_feet.faults);
    }
}

void snowTests() {
    if (g_test2 && g_scanState == 0 && g_cbPtr[0]) {
        g_scanState = 1;
        util::toast("Snow Test B: looking for the snow's settings in the card's memory...");
        std::thread([] { cbScan(); }).detach();
    }
    const bool want = g_test1 || (g_test2 && g_scanState == 2);
    if (g_test1On && want) snowTest1(false);  // again, with or without the copies
    snowTest1(want);
}

// On (want) or off, kept every half second by tick: a load or a new renderer is followed.
void coverKeep(bool want, double now) {
    if (!want && !g_cover.on) return;
    if (!coverCodeOk()) return;
    uint8_t* base = coverBase();
    if (!base) return;
    uint64_t obj = 0, white = 0;
    uint8_t probe[0x850];
    const bool ready = readMem(reinterpret_cast<uint64_t>(base) + kSnowObjRva, &obj, 8) && obj &&
                       readMem(reinterpret_cast<uint64_t>(base) + kCoverWhiteRva, &white, 8) && white && readMem(obj, probe, sizeof probe);
    const uint64_t slot = reinterpret_cast<uint64_t>(base) + kCoverRva;
    if (!want) {  // the game's own back, where the renderer is still the one we changed
        if (ready && obj == g_cover.obj) {
            memcpy(reinterpret_cast<void*>(obj + 0x220), &g_cover.type, 4);
            memcpy(reinterpret_cast<void*>(obj + 0x810), &g_cover.temp, 1);
            if (g_cover.buf2) memcpy(reinterpret_cast<void*>(obj + 0x2B0), &g_cover.buf2, 8);
            memcpy(reinterpret_cast<void*>(obj + 0x808), &g_cover.layer, 1);
            memcpy(reinterpret_cast<void*>(obj + 0x3EC), &g_cover.nearR, 4);
            fadeSet(obj, false);
            snowTest1(false);
            g_test1 = g_test2 = false;
            coverRecheck(obj);
        }
        g_cover.lookNow = -1;
        uint64_t cur = 0;
        if (ready && readMem(slot, &cur, 8) && cur == white) memcpy(reinterpret_cast<void*>(slot), &g_cover.tex, 8);
        g_cover.on = false;
        g_cover.obj = 0;
        util::log("weather: snow on the ground off (the game's own values back)");
        return;
    }
    if (!ready) return;  // not in the world yet
    if (obj != g_cover.obj) {  // the first time, or a new world: the game's values to put back later
        memcpy(&g_cover.type, probe + 0x220, 4);
        memcpy(&g_cover.temp, probe + 0x810, 1);
        memcpy(&g_cover.buf2, probe + 0x2B0, 8);
        memcpy(&g_cover.layer, probe + 0x808, 1);
        memcpy(&g_cover.nearR, probe + 0x3EC, 4);
        if (!(g_cover.nearR >= 0.f && g_cover.nearR < 10000.f)) g_cover.nearR = 32.f;
        g_cover.lookNow = -1;
        g_cover.logs = 0;
        g_cover.nextLog = 0;
        readMem(slot, &g_cover.tex, 8);
        if (g_cover.tex == white) g_cover.tex = 0;
        g_cover.obj = obj;
        fadeProbe(obj);
        g_cover.built = false;
        g_cover.rechecks = 0;
        g_cover.nextRecheck = 0;
        util::log("weather: snow on the ground: renderer %llX (type %d, temperature %u, coverage %llX -> white %llX)",
                  (unsigned long long)obj, g_cover.type, unsigned(g_cover.temp), (unsigned long long)g_cover.tex,
                  (unsigned long long)white);
    }
    const bool first = !g_cover.on;
    int32_t type;
    uint8_t temp;
    uint64_t cur;
    memcpy(&type, probe + 0x220, 4);
    memcpy(&temp, probe + 0x810, 1);
    if (type != 2) { type = 2; memcpy(reinterpret_cast<void*>(obj + 0x220), &type, 4); }
    if (temp != 1) { temp = 1; memcpy(reinterpret_cast<void*>(obj + 0x810), &temp, 1); }
    if (readMem(slot, &cur, 8) && cur != white) memcpy(reinterpret_cast<void*>(slot), &white, 8);
    {   // the look: the winter cover's buffer (Full, Deep) and the built-up layer (Deep), or the game's
        uint64_t winter = 0, want2 = g_cover.buf2, have2 = 0;
        memcpy(&winter, probe + 0x2A0, 8);
        if (g_coverLook >= 1 && winter) want2 = winter;
        if (g_snowNear == 0) {  // Fill In: our buffers from your feet, the same look
            feetLive();
            const uint64_t mine = g_coverLook >= 1 ? g_feet.buf[0] : g_feet.buf[2];
            if (mine) want2 = mine;
        }
        memcpy(&have2, probe + 0x2B0, 8);
        if (want2 && have2 != want2) memcpy(reinterpret_cast<void*>(obj + 0x2B0), &want2, 8);
        const float nearWant = g_snowNear == 0 ? 0.f : g_cover.nearR;
        float nearHave = 0.f;
        memcpy(&nearHave, probe + 0x3EC, 4);
        if (nearHave != nearWant) {
            memcpy(reinterpret_cast<void*>(obj + 0x3EC), &nearWant, 4);
            util::log("weather: snow on the ground: near distance %.1f -> %.1f (%s)", nearHave, nearWant, g_snowNear == 0 ? "Fill In" : "the Game's Way");
        }
        const uint8_t layer = g_cover.layer;  // 1.3.3: Deep (the built-up layer) took out: Nate, "deep doesnt work"
        if (probe[0x808] != layer) memcpy(reinterpret_cast<void*>(obj + 0x808), &layer, 1);
        if (g_cover.lookNow != g_coverLook) {
            if (g_cover.on) coverRecheck(obj);
            util::log("weather: snow on the ground: look %s%s (buffer %llX in the xmas slot, the game's %llX, winter's %llX; built-up layer %u)",
                      g_coverLook == 0 ? "Light" : "Full", want2 == g_feet.buf[0] || want2 == g_feet.buf[2] ? ", from your feet" : "", (unsigned long long)want2,
                      (unsigned long long)g_cover.buf2, (unsigned long long)winter, unsigned(layer));
            g_cover.lookNow = g_coverLook;
        }
    }
    fadeSet(obj, g_snowNear == 0);
    g_cover.on = true;
    if (first) coverRecheck(obj);
    if (now >= g_cover.nextLog && g_cover.logs < 12) {  // what the renderer does with it (Nate's first try: nothing showed)
        float lim[2] = {}, block[10] = {}, spot[3] = {};
        uint32_t b218 = 0;
        readMem(obj + 0x3E8, lim, 8);
        readMem(obj + 0x3F0, spot, 12);
        readMem(obj + 0x218, &b218, 4);
        readMem(reinterpret_cast<uint64_t>(base) + 0x091651B8, block, sizeof block);
        util::log("weather: snow on the ground: state: built %u, type %d, temperature %u, layer %u, draw limit %.1f / %.1f, spot %.1f %.1f %.1f, "
                  "per-frame %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f, snow level %.2f", b218, type, unsigned(temp), unsigned(probe[0x808]),
                  lim[0], lim[1], spot[0], spot[1], spot[2], block[0], block[1], block[2], block[3], block[4], block[5], block[6], block[7],
                  block[8], block[9], g_snowLevel ? *g_snowLevel : -99.f);
        g_cover.nextLog = now + (g_cover.logs < 4 ? 3.0 : 30.0);
        ++g_cover.logs;
    }
    uint32_t built = 0;
    readMem(obj + 0x218, &built, 4);
    if (built) {
        if (!g_cover.built) util::log("weather: snow on the ground: cover built (%d re-checks)", g_cover.rechecks);
        g_cover.built = true;
        g_cover.rechecks = 0;
    } else {
        if (g_cover.built) { g_cover.built = false; g_cover.rechecks = 0; g_cover.nextRecheck = 0; }
        if (g_cover.rechecks < 120 && now >= g_cover.nextRecheck) {
            coverRecheck(obj);
            ++g_cover.rechecks;
            g_cover.nextRecheck = now + 1.0;
            if (g_cover.rechecks == 120) util::log("weather: snow on the ground: the cover didn't build in 2 minutes");
        }
    }
}

bool coverWanted() {
    if (kGroundBuiltIn) return false;  // lab builds have the 0.13.0 rows
    return g_groundMode == 1 || (g_groundMode == 0 && g_snow > 0);
}

// ---- 1.3.3: the game's own snowfall (the snow fraction of the weather's precipitation and the lit draw pass of the
// weather particles; facts from Dynamic Weather & Seasons, our own code) ----
constexpr uint32_t kPrecipRva = 0x09E6FFD0, kDrawPassRva = 0x09E6FEC1;
int g_fallNative = 0;           // the Falling Snow row: 0 white flakes (the hail module), 1 the game's snowfall
struct Fall { bool on = false; float frac = -1.f; uint8_t pass = 0; } g_fall;
void snowfallKeep(double, bool changed) {
    const bool want = !kGroundBuiltIn && g_fallNative == 1 && g_snow > 0 && snowOk();
    uint8_t* base = coverBase();
    if (!base || (!want && !g_fall.on)) return;
    const uint64_t frac = reinterpret_cast<uint64_t>(base) + kPrecipRva + 8, pass = reinterpret_cast<uint64_t>(base) + kDrawPassRva;
    float f = 0.f;
    uint8_t p = 0;
    if (!readMem(frac, &f, 4) || !readMem(pass, &p, 1)) return;
    if (!want) {
        memcpy(reinterpret_cast<void*>(frac), &g_fall.frac, 4);
        memcpy(reinterpret_cast<void*>(pass), &g_fall.pass, 1);
        g_fall.on = false;
        util::log("weather: the game's snowfall off (its own values back)");
        return;
    }
    if (!g_fall.on) {
        g_fall.frac = f, g_fall.pass = p, g_fall.on = true;
        util::log("weather: the game's snowfall on (snow fraction %.2f -> 1, draw pass %u -> 1)", f, unsigned(p));
    }
    const float one = 1.f;
    const uint8_t lit = 1;
    if (f != one) memcpy(reinterpret_cast<void*>(frac), &one, 4);
    if (p != lit) memcpy(reinterpret_cast<void*>(pass), &lit, 1);
    if (changed) {
        // the hail module's flakes only with White Flakes
        if (g_snow > 0) tcSet("w_mod_misc_hail", want ? 0.f : kSnowLevels[g_snow].hail);
    }
}

std::string nameOf(uint32_t h) {
    if (!h) return "-";
    for (const Type& t : kTypes)
        if (util::joaat(t.id) == h) return t.group >= 2 ? std::string(t.label) + " (" + kGroupNames[t.group] + ")" : t.label;
    char buf[16];
    snprintf(buf, sizeof buf, "0x%08X", h);
    return buf;
}

std::string displayNameOf(uint32_t h) {
    if (!h) return "-";
    for (const Type& t : kTypes)
        if (util::joaat(t.id) == h) {
            std::string out = i18n::tr(t.label);
            if (t.group >= 2) out += " (" + i18n::tr(kGroupNames[t.group]) + ")";
            return out;
        }
    char buf[16];
    snprintf(buf, sizeof buf, "0x%08X", h);
    return buf;
}

int indexOf(const char* id) {
    for (int i = 0; i < kTypeCount; ++i)
        if (!strcmp(kTypes[i].id, id)) return i;
    return -1;
}
}  // namespace

// Weather I goes on and is held (tick). A pick of yours comes in by apply, a scene's by applyName, Snow's sky by snowOn.
static void put(int i) {
    if (i < 0 || i >= kTypeCount) return;
    freshEnd();
    const uint32_t before = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME(), beforePrev = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME();
    const int forcedBefore = weatherfix::sky().forced;
    if (g_cur < 0) g_gameHash = before;  // the game's own weather, to hand back to later
    g_cur = i;
    g_hash = util::joaat(kTypes[i].id);
    g_seen = 0;
    g_reapplied = 0;
    force(true);
    if (g_keep) setFrozen(true);
    const uint32_t prev = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), next = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    if (prev == next && next) g_seen = next;
    const weatherfix::Sky sky = weatherfix::sky();
    const bool refused = next != g_hash && next == before && prev == beforePrev && (!sky.known || sky.forced == forcedBefore);  // nothing moved
    util::log("weather: %s (%s 0x%08X): game now 0x%08X -> 0x%08X%s", kTypes[i].label, kTypes[i].id, g_hash, prev, next,
              next == g_hash ? "" : refused ? " (NOT TAKEN: not a loaded weather type)" : " (remapped)");
    if (refused) {
        const std::string msg = util::fmt(i18n::tr("%s isn't a weather this game has loaded").c_str(), displayNameOf(g_hash).c_str());
        util::notify("%s", msg.c_str());
    }
    for (size_t r = 0; r < g_main.size(); ++r)
        if (g_main[r] == i) g_sel = int(r);
    Hold& H = g_hold;  // whatever held it before, this one is newer
    H.who = Has::Us, H.refused = refused, H.idx = refused ? -1 : sky.forced;
    H.putAt = H.from = util::now(), H.quick = 0, H.waitTill = 0, H.next = 0, H.said = false, H.turnNext = H.putAt + kFreshEvery;
    if (g_tcHash) tcApply(0.5f);  // a weather change can drop the script modifier
}

void apply(int i) {
    if (i < 0 || i >= kTypeCount) return;
    put(i);
    if (g_hold.refused) return;
    g_own = i;
    g_overSnow = g_snow > 0;
    if (g_snow) g_beforeSnow = i;  // Snow off leaves this one, not the one from before it
    changed();
}

// The weather back to the game's (not rain, wind or snow).
void releaseWeather() {
    freshEnd();
    g_keep = false;
    g_cur = -1;
    setFrozen(false);
    MISC::CLEAR_OVERRIDE_WEATHER();
    MISC::CLEAR_WEATHER_TYPE_PERSIST();
    // A forced weather that isn't in the cycle stays persistent after the clear (the cycle stays stopped). Setting a
    // weather that is in the cycle the cycle's way (now, not persistent) ends it: the game's own weather from before
    // the engine took over, or else the one the clear moved to.
    for (uint32_t h : {g_gameHash, MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME()}) {
        if (!forcedPersist()) break;
        if (h && game::nativeOk(kSetWeather)) vh::invoke<void>(kSetWeather, h, 1, 0, 0, 0.0f, 0, 0);
    }
    if (forcedPersist()) {  // still: a random weather of the cycle, then that one the cycle's way
        MISC::SET_RANDOM_WEATHER_TYPE(FALSE, FALSE);
        const uint32_t h = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
        if (h && game::nativeOk(kSetWeather)) vh::invoke<void>(kSetWeather, h, 1, 0, 0, 0.0f, 0, 0);
    }
    g_gameHash = 0;
}

// Snow on the Ground: what Snow and the list ask for, the snow level eased to it (tick), the look of the game's own
// fallen snow, and winter held where the look can't be set.
int groundWanted() {
    if (!kGroundBuiltIn) return 0;
    return g_groundSel > 0 ? std::min(g_groundSel - 1, kGroundCount - 1) : kSnowLevels[g_snow].ground;
}

void groundUpdate() {
    if (!kGroundBuiltIn) {  // a release build: the snow level (snow on cars) at once, and the snow on the ground (tick)
        g_groundNow = 0;
        const bool cover = coverWanted();
        g_levelTarget = g_snow ? kSnowLevels[g_snow].level : cover ? 0.8f : -0.01f;
        if (g_levelTarget < 0.f || g_snowBuild == 1 || g_levelNow > g_levelTarget) {  // off, instant, or less snow: at once
            g_levelNow = g_levelTarget;
            setSnowLevel(g_levelNow);
        } else if (g_levelNow < 0.f) {
            g_levelNow = 0.f;  // from nothing: tick eases it up
            setSnowLevel(0.f);
        }
        if (cover && !g_cover.on && g_snowBuild == 0 && !g_buildSaid) {
            g_buildSaid = true;
            util::toast("%s", i18n::tr("Snow is settling: it builds up over about a minute").c_str());
        }
        if (!cover) g_buildSaid = false;
        // 1.3.3 (Nate's 09e752a log: the cover off and built again while he went through the rows): off only once it's
        // stayed unwanted for 1.5 s (tick), so passing over Never or Off on the way to another pick keeps what settled
        if (cover) { g_coverOffAt = 0; coverKeep(true, util::now()); }
        else if (g_cover.on && !g_coverOffAt) g_coverOffAt = util::now() + 1.5;
        return;
    }
    const int g = groundWanted();
    if (g > 0) fallenReady();
    if (g != g_groundNow) util::log("weather: snow on the ground: %s -> %s (renderer %s)", kGround[g_groundNow].name, kGround[g].name,
                                    g_fallenState == 1 ? "ready" : g_fallenState < 0 ? g_fallenWhy.c_str() : "not made yet");
    g_groundNow = g;
    g_levelTarget = kGround[g].level;
    if (g <= 0 && g_levelNow >= 0.f) { g_levelNow = -0.01f; setSnowLevel(-0.01f); }
    fallenApply(g);
    const bool hold = g > 0 && g_fallenState == -1;
    if (hold != g_winterHeld) {
        g_winterHeld = hold;
        weatherfix::holdSeason(hold ? 0 : -1);
    }
}

void snowOff() {
    g_snowSel = 0;
    if (!g_snow) return;
    g_snow = 0;
    groundUpdate();
    tcClear();
    if (g_wind) { g_wind = 0; MISC::SET_WIND_SPEED(-1.0f); }
    if (g_beforeSnow >= 0) put(g_beforeSnow);
    else releaseWeather();
    g_beforeSnow = -1;
}

void snowOn(int level) {
    if (level <= 0 || level >= kSnowCount) return snowOff();
    const SnowLevel& s = kSnowLevels[level];
    if (!g_snow) g_beforeSnow = g_cur;
    if (g_rain) g_rain = 0;  // one script modifier: the snow's
    g_snow = g_snowSel = level;
    const int w = indexOf(s.weather);
    if (w >= 0 && g_cur != w) put(w);
    g_overSnow = false;
    tcSet("w_mod_misc_hail", g_fallNative == 1 && !kGroundBuiltIn ? 0.f : s.hail);  // 1.3.3: no hail flakes with the game's snowfall
    groundUpdate();
    if (!snowOk()) util::log("weather: snow without the snow level (not 1.0.2.1)");
    if (s.wind >= 0.f) { g_wind = 5; MISC::SET_WIND_SPEED(s.wind); }
    else if (g_wind == 5) { g_wind = 0; MISC::SET_WIND_SPEED(-1.0f); }
}

void setRain(int i) {
    if (i < 0 || i >= int(sizeof kRainMods / sizeof kRainMods[0])) return;
    if (g_snow) snowOff();
    g_rain = i;
    if (kRainMods[i]) tcSet(kRainMods[i], 1.f);
    else tcClear();
}

void backToNormal() {
    if (g_snow) snowOff();
    if (g_groundSel || g_groundNow || g_groundMode == 1 || g_cover.on) { g_groundSel = 0; if (g_groundMode == 1) g_groundMode = 0; groundUpdate(); }
    tcClear();
    releaseWeather();
    g_rain = g_wind = 0;
    g_own = -1, g_overSnow = false;
    MISC::SET_RAIN(-1.0f);  // up to 0.9.1 the Rain list set this; hand it back too
    MISC::SET_WIND_SPEED(-1.0f);
    util::log("weather: back to the game's (persistent now 0x%08X, next 0x%08X)", forcedPersist(),
              MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME());
}

bool applyName(const std::string& name) {
    for (int i = 0; i < kTypeCount; ++i)
        if (util::lower(name) == kTypes[i].id || util::lower(name) == util::lower(kTypes[i].label)) { put(i); return true; }  // held, but the next start has your own pick
    util::log("weather: no weather type \"%s\"", name.c_str());
    return false;
}

void logState(const char* tag) {
    uint32_t persist = 0, other = 0;
    if (game::nativeOk(kForced)) vh::invoke<void>(kForced, &persist, &other);
    util::log("weather %s: 0x%08X -> 0x%08X (%s), persistent 0x%08X, other 0x%08X, wind %.1f, snow %.2f (override %.2f), "
              "timecycle modifier %d (ours %d)", tag,
              MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME(),
              nameOf(MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME()).c_str(), persist, other, MISC::GET_WIND_SPEED(),
              MISC::GET_SNOW_LEVEL(), snowOk() ? *g_snowLevel : -99.f, GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX(), g_tcIndex);
}

void snowLevelLab(float v) { setSnowLevel(v); }

void snowLab(float v) {
    if (v < 0.f) return snowOff();
    int best = 1;
    auto lv = [](int i) { return kGroundBuiltIn ? kGround[kSnowLevels[i].ground].level : kSnowLevels[i].level; };
    for (int i = 1; i < kSnowCount; ++i)
        if (std::fabs(lv(i) - v) < std::fabs(lv(best) - v)) best = i;
    snowOn(best);
}

// Lab `wdump`: the weather types the running game has loaded, the remap table, and the data of the weather now
// shown as floats, to match against weather.xml's <WeatherTypeDatas>.
void dumpTypes() {
    if (!snowOk()) return util::log("weather dump: not on 1.0.2.1");
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t count = 0, rcount = 0;
    uint64_t arr = 0, rarr = 0;
    if (!readMem(base + kTypeCountRva, &count, 4) || !readMem(base + kTypeArrayRva, &arr, 8) || count > 1000)
        return util::log("weather dump: type table unreadable (count %u)", count);
    readMem(base + kRemapCountRva, &rcount, 4);
    readMem(base + kRemapArrayRva, &rarr, 8);
    util::log("weather dump: %u types at 0x%llX, %u remaps", count, (unsigned long long)arr, rcount);
    for (uint32_t i = 0; i < rcount && i < 64; ++i) {
        uint32_t pair[2] = {};
        if (readMem(rarr + i * 8ull, pair, 8)) util::log("weather dump: remap %s -> %s", nameOf(pair[0]).c_str(), nameOf(pair[1]).c_str());
    }
    const uint32_t shown = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    std::string line;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t e[0x38] = {};
        if (!readMem(arr + i * 0x38ull, e, sizeof e)) break;
        uint32_t h;
        uint64_t dat;
        memcpy(&h, e, 4);
        memcpy(&dat, e + 0x28, 8);
        line += util::fmt("%u:%s ", i, nameOf(h).c_str());
        if (line.size() > 400) { util::log("weather dump: types %s", line.c_str()); line.clear(); }
        if (h == shown) {
            float f[128] = {};
            if (!readMem(dat, f, sizeof f)) { util::log("weather dump: %s data unreadable", nameOf(h).c_str()); continue; }
            for (int k = 0; k < 128; k += 16) {
                std::string row;
                for (int j = k; j < k + 16; ++j) row += util::fmt(" %g", f[j]);
                util::log("weather dump: %s data +0x%03X:%s", nameOf(h).c_str(), k * 4, row.c_str());
            }
        }
    }
    if (!line.empty()) util::log("weather dump: types %s", line.c_str());
}

bool owned() { return g_cur >= 0 || g_keep || g_snow; }
// 1.3.3: the weather picked here (its id), for a Director scene: "" the game's own
std::string current() { return g_cur >= 0 && g_cur < kTypeCount ? kTypes[g_cur].id : std::string(); }

void reset() {
    if (g_cur >= 0 || g_keep || g_rain || g_wind || g_snow || g_tcHash || g_groundSel || g_groundNow || g_cover.on) backToNormal();
}

// Lab (0.13.0): the fallen snow settings, one field of them, and Snow on the Ground by number.
void fallenLab() {
    fallenReady();
    if (g_fallenState != 1) return util::log("weather lab: snow renderer not ready (%s)", g_fallenWhy.c_str());
    const char* const seasons[] = {"winter", "spring", "third", "fall"};
    for (int i = 0; i < 8; ++i) {
        const FallenItem& f = g_fallen[i];
        util::log("weather lab: fallen %d (%s %s): intensity %.2f wrap %.2f spec %.2f rough %.2f bump %.3f sharp %.3f nblend %.3f "
                  "fade %.0f-%.0f noise %.0f/%.0f threshold %.2f noiseOff %d extra %.2f", i, seasons[f.season & 3],
                  f.channel ? "props" : "terrain", f.intensity, f.wrap, f.specInt, f.roughness, f.bumpScale, f.sharpness, f.normalBlend,
                  f.fadeStart, f.fadeEnd, f.noise1, f.noise2, f.threshold, f.noiseOff, f.extra);
    }
    float limits[2];
    memcpy(limits, g_snowObj + 0x3E8, 8);
    util::log("weather lab: renderer %p: coverage type %d (game's %d), enabled %u, draw limit %.1f / stream limit %.1f, buffers "
              "%llX %llX %llX (game's %llX %llX %llX), flags 808-811 %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X, txd %llX",
              g_snowObj, objAt<int32_t>(kTypeOff), g_typeOrig, unsigned(objAt<uint8_t>(kEnabledOff)), limits[0], limits[1],
              (unsigned long long)objAt<uint64_t>(kBufOff), (unsigned long long)objAt<uint64_t>(kBufOff + 8),
              (unsigned long long)objAt<uint64_t>(kBufOff + 16), (unsigned long long)g_bufOrig[0], (unsigned long long)g_bufOrig[1],
              (unsigned long long)g_bufOrig[2], g_snowObj[0x808], g_snowObj[0x809], g_snowObj[0x80A], g_snowObj[0x80B], g_snowObj[0x80C],
              g_snowObj[0x80D], g_snowObj[0x80E], g_snowObj[0x80F], g_snowObj[0x810], g_snowObj[0x811], (unsigned long long)objAt<uint64_t>(0x840));
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    float frame[36] = {};
    if (base && readMem(reinterpret_cast<uint64_t>(base) + 0x091651B8, frame, sizeof frame))
        util::log("weather lab: per-frame block: %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f", frame[0], frame[1], frame[2],
                  frame[3], frame[4], frame[5], frame[6], frame[7], frame[8], frame[9]);
    uint64_t cover[3] = {};
    if (base && readMem(reinterpret_cast<uint64_t>(base) + kCoverRva, &cover[0], 8) &&
        readMem(reinterpret_cast<uint64_t>(base) + kWhiteTexRva, &cover[1], 8) && readMem(reinterpret_cast<uint64_t>(base) + 0x0A958670, &cover[2], 8))
        util::log("weather lab: coverage texture %llX (the 1x1 white %llX, the black default %llX; game's %llX, ours %s)",
                  (unsigned long long)cover[0], (unsigned long long)cover[1], (unsigned long long)cover[2], (unsigned long long)g_coverOrig,
                  g_coverSet ? "in" : "not in");
    util::log("weather lab: snow level %.2f (target %.2f), game snow level %.2f, season %s", g_levelNow, g_levelTarget,
              MISC::GET_SNOW_LEVEL(), g_winterHeld ? "held at winter" : "the game's");
}

void fallenSetLab(const std::string& which, const std::string& field, float v) {
    fallenReady();
    if (g_fallenState != 1) return util::log("weather lab: wfset: snow renderer not ready (%s)", g_fallenWhy.c_str());
    if (field == "type") {  // wfset - type N [reinit]: the coverage type; `wfset reinit type N` also runs the game's set-up
        objSet<int32_t>(kTypeOff, int32_t(v));
        g_fallenChanged = true;
#if defined(_WIN32) && defined(_MSC_VER)
        if (which == "reinit" && !g_testSnowObj) {  // the game's own set-up for the type (0x3A07550): textures, streaming
            using Fn = void(__fastcall*)(void*);
            reinterpret_cast<Fn>(static_cast<uint8_t*>(getGameBase()) + 0x03A07550)(g_snowObj);
        }
#endif
        return util::log("weather lab: coverage type %d%s", int32_t(v), which == "reinit" ? " (set up by the game)" : "");
    }
    if (field == "byte" || field == "float") {  // wfset OFFSET byte|float VALUE: one field of the renderer (hex offset)
        const int off = int(strtol(which.c_str(), nullptr, 16));
        if (off < 0 || off > 0x84C) return util::log("weather lab: wfset: offset 0..84C");
        if (field == "byte") objSet<uint8_t>(off, uint8_t(v));
        else objSet<float>(off, v);
        g_fallenChanged = true;
        return util::log("weather lab: renderer +0x%X = %g", off, v);
    }
    if (field == "buf") {  // wfset SLOT buf FROM: the draw's buffer SLOT (0..2) made the game's buffer FROM (0..2)
        const int slot = atoi(which.c_str()), from = int(v);
        if (slot < 0 || slot > 2 || from < 0 || from > 2) return util::log("weather lab: wfset: slot and buffer 0..2");
        objSet<uint64_t>(kBufOff + 8 * slot, g_bufOrig[from]);
        g_fallenChanged = true;
        return util::log("weather lab: buffer slot %d = the game's buffer %d", slot, from);
    }
    static const char* const names[] = {"intensity", "wrap", "spec", "rough", "bump", "sharp", "nblend", "fadestart", "fadeend",
                                        "noise1", "noise2", "threshold", "noiseoff"};
    int f = -1;
    for (int i = 0; i < 13; ++i) if (field == names[i]) f = i;
    if (f < 0) return util::log("weather lab: wfset: no field %s", field.c_str());
    for (int i = 0; i < 8; ++i) {
        if (which != "all" && atoi(which.c_str()) != i) continue;
        if (f == 12) g_fallen[i].noiseOff = int32_t(v);
        else reinterpret_cast<float*>(&g_fallen[i])[f] = v;
    }
    g_fallenChanged = true;
    util::log("weather lab: fallen %s %s = %.3f", which.c_str(), field.c_str(), v);
}

void groundLab(int g) {
    g_groundSel = g <= 0 ? 1 : std::min(g, kGroundCount - 1) + 1;
    groundUpdate();
}

// Simulator only: a renderer standing in for the game's (its eight items, three buffers, coverage type).
void testFallen(void* obj) {
    g_testSnowObj = obj;
    g_snowObj = nullptr;
    g_fallen = nullptr;
    g_fallenState = 0;
}
void testSnowImage(void* image) { g_testImage = static_cast<uint8_t*>(image); g_coverSet = false; }
int testGroundState() { return g_fallenState; }
void testCover(bool want, double now) { coverKeep(want, now); }
void bootWatch() { bootWatchStart(); }
float testSnowLevelNow() { return g_levelNow; }

// DllMain detach: the game's own fallen snow look and snow level back (memory only, no natives).
void shutdown() {
    if (g_fallenChanged && g_fallenState == 1 && g_snowObj && fallenShape(g_fallen)) {
        memcpy(g_fallen, g_fallenOrig, sizeof g_fallenOrig);
        for (int i = 0; i < 3; ++i) objSet<uint64_t>(kBufOff + 8 * i, g_bufOrig[i]);
        objSet<int32_t>(kTypeOff, g_typeOrig);
        objSet<uint8_t>(0x808, g_flagsOrig[0]);
        objSet<uint8_t>(0x810, g_flagsOrig[1]);
        coverApply(false);
    }
    g_fallenChanged = false;
    if (g_cover.on) coverKeep(false, 0);
    if (g_fall.on) { const int was = g_fallNative; g_fallNative = 0; snowfallKeep(0, false); g_fallNative = was; }
    if (g_snowState > 0 && g_snowLevel && g_levelNow >= 0.f) *g_snowLevel = -0.01f;
}

void addItems(int menu) {
    // The other groups' submenus first (ui::create can move the menus).
    int sub[7] = {};
    for (int g = 1; g <= 6; ++g) {
        sub[g] = ui::create(kGroupNames[g]);
        for (int i = 0; i < kTypeCount; ++i) {
            if (kTypes[i].group != g) continue;
            const std::string desc = util::fmt(i18n::tr("%s weather (%s).").c_str(), i18n::tr(kGroupNames[g]).c_str(), kTypes[i].id);
            ui::get(sub[g]).action(kTypes[i].label, desc,
                                   [i] { apply(i); })
                .val([i] { return g_cur == i ? i18n::tr("On") : std::string(); });
        }
    }
    const int more = ui::create("More Weather Types");
    const int snowSet = kGroundBuiltIn ? -1 : ui::create("Snow Settings", "weather_snow");  // 1.3.3: off the Weather page
    for (int g = 1; g <= 6; ++g) ui::get(more).link(kGroupNames[g], sub[g], kGroupDesc[g]);

    std::vector<std::string> names, snowNames;
    g_main.clear();
    for (int i = 0; i < kTypeCount; ++i)
        if (kTypes[i].group == 0) { g_main.push_back(i); names.push_back(kTypes[i].label); }
    for (int i = 0; i < kSnowCount; ++i) snowNames.push_back(kSnowLevels[i].name);  // Whiteout in lab builds only
    ui::get(menu)
        .list("Weather", &g_sel, names, "Sets the weather at once, clouds and all. It stays until you pick another, also after a restart. Missions can have their own.",
              [] { if (g_sel >= 0 && g_sel < int(g_main.size())) apply(g_main[size_t(g_sel)]); })
        .link("More Weather Types", more, "Every other weather type of the game: classic, seasonal and mission weathers.")
        .toggle("Keep on Missions", &g_keep,
                "Off: missions have their own weather, and yours is back after them. On: yours stays on missions too.",
                [] {
                    freshEnd();
                    setFrozen(g_keep);
                    g_hold.quick = 0, g_hold.waitTill = 0;
                    if (g_keep && g_cur < 0) apply(g_main.empty() ? 0 : g_main[size_t(g_sel)]);
                    changed();
                })
        .list("Rain", &g_rain, std::vector<std::string>(std::begin(kRainNames), std::end(kRainNames)),
              "Rain on top of any weather. Weather Decides hands it back. Rain and Snow take turns.",
              [] { setRain(g_rain); changed(); })
        .exp()
        .list("Wind", &g_wind, std::vector<std::string>(std::begin(kWindNames), std::end(kWindNames)),
              "Wind speed: trees, flags, waves. Weather Decides hands it back.",
              [] { MISC::SET_WIND_SPEED(kWind[g_wind]); changed(); });
    ui::Menu& m = ui::get(menu);
    if (!kGroundBuiltIn) {  // a release build: Snow and Snow Day as 0.12.1 had them
        static const std::vector<std::string> groundModes = {"With the Snow", "Always", "Never"};
        m.list("Snow", &g_snowSel, snowNames,
               "Falling snow (white flakes) with snow settling on the ground, roofs and cars. Off restores the weather.",
               [] { if (g_snowSel) snowOn(g_snowSel); else snowOff(); changed(); })
            .exp()
            .list("Snow on the Ground", &g_groundMode, groundModes,
                  "The game's own snow cover. With the Snow: while Snow is on. Always: on any weather, even sunny. "
                  "It can take a few seconds to settle.",
                  [] { groundUpdate(); changed(); })
            .exp()
            .markNew("1.3.3");
        static const std::vector<std::string> builds = {"Gradually", "Instantly"};
        static const std::vector<std::string> nearWays = {"Fill In", "Game's Way"};
        static const std::vector<std::string> coverLooks = {"Even", "Thick Far Away"};
        static const std::vector<std::string> fallWays = {"White Flakes", "The Game's Snowfall"};
        ui::get(snowSet)
            .list("Snow Builds Up", &g_snowBuild, builds,
                  "Gradually: the snow settles on the ground, roofs and cars over about a minute. Instantly: it's all there at once.",
                  [] { groundUpdate(); changed(); })
            .list("Snow Around You", &g_snowNear, nearWays,
                  "Fill In: with Snow at Your Feet on, snow right up to you. The Game's Way: the game's own, with a bare circle around you.",
                  [] { if (g_cover.on) coverKeep(true, util::now()); changed(); })
            .list("Snow Cover", &g_coverLook, coverLooks,
                  "Even: the game's own thin cover. Thick Far Away: its winter cover, thicker in the distance.", [] { if (g_cover.on) coverKeep(true, util::now()); changed(); })
            .list("Falling Snow", &g_fallNative, fallWays,
                  "White Flakes: the hail effect, white day and night. The Game's Snowfall: its own snow particles (they can look "
                  "dark in shade and at night), which may also settle on the ground near you.", [] { snowfallKeep(util::now(), true); changed(); });
        g_feetOn = !util::fileExists(util::dataDir() + L"snow_feet.off");  // 1.3.5: on unless turned off
        ui::get(snowSet).toggle("Snow at Your Feet", &g_feetOn, "Snow right up to you, with Snow Around You on Fill In (no bare "
                                "circle). It works while the game starts, so restart the game after changing it. If the game "
                                "ever closes while starting with it on, it turns itself off.", [] {
            const std::wstring off = util::dataDir() + L"snow_feet.off";
            if (g_feetOn) {
                DeleteFileW(off.c_str());
            } else {
                if (FILE* h = _wfopen(off.c_str(), L"wb")) fclose(h);
                DeleteFileW((util::dataDir() + L"snow_feet.on").c_str());
            }
            util::log("weather: Snow at Your Feet %s (from the next start)", g_feetOn ? "on" : "off");
            util::toast("Restart the game for this to take effect");
        }).noSave();
        ui::Menu& m2 = ui::get(menu);
        m2.link("Snow Settings", snowSet, "How the snow builds up, whether it reaches your feet, and how thick it looks.")
            .markNew("1.3.3")
            .action("Snow Day", "Heavy snow, straight away, settling on everything.", [] { snowOn(4); changed(); })
            .exp()
            .action("White Christmas", "Light flurries with snow on the ground everywhere.", [] {
                g_groundMode = 0;
                snowOn(1);
                changed();
            })
            .exp()
            .markNew("1.3.3");
    } else {
    m.list("Snow", &g_snowSel, snowNames,
              "Falling snow (the game's white hail flakes) on a snowy sky, with snow on the ground and cars. "
              "Whiteout adds a gale. Off restores the weather.",
              [] { if (g_snowSel) snowOn(g_snowSel); else snowOff(); })
        .exp()
        .list("Snow on the Ground", &g_groundSel, std::vector<std::string>(std::begin(kGroundPicks), std::end(kGroundPicks)),
              "The game's snow cover on the ground, roofs, trees and cars. Follow the Snow matches the Snow row; "
              "Deep and Extreme reach farther. Builds up over a few seconds.",
              [] { groundUpdate(); })
        .exp()
        .markNew("0.13.0")
        .action("Snow Day", "Heavy snow, straight away, deep on the ground.", [] { snowOn(4); })
        .exp()
        .action("White Christmas", "A blanket of snow on everything to the horizon under light flurries.", [] {
            g_groundSel = 5;  // Extreme
            snowOn(1);
        })
        .exp()
        .markNew("0.13.0")
        .info("Snow Cover Settings", "Whether the engine has found the game's snow cover settings (looked for the "
              "first time snow settles).", [] {
            if (g_fallenState == 0 && g_groundNow <= 0) return i18n::tr("Not looked for yet");
            fallenReady();
            if (g_fallenState == 1) return i18n::tr(g_fallenChanged ? "Found: snow cover on" : "Found");
            if (g_fallenState < 0) return snowOk() ? i18n::tr("Not found: winter season used") : i18n::tr("1.0.2.1 only");
            return i18n::tr("Not made yet");
        });
    }
    m.action("Lightning Strike", "A lightning flash and thunder, now.", [] { MISC::FORCE_LIGHTNING_FLASH(); })
        .action("Back to Normal Weather", "Hands the weather, rain, wind and snow back to the game.", [] { backToNormal(); changed(); })
        .info("Current Weather", "What the sky does now. When a mission or another mod has the weather, yours waits and comes back after.", [] {
            const uint32_t prev = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), next = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
            const std::string is = prev == next ? displayNameOf(next) : displayNameOf(prev) + " -> " + displayNameOf(next);
            if (g_cur < 0 || g_hold.refused || g_hold.who == Has::Us) return is;
            return is + (g_hold.who == Has::Story ? i18n::tr(" (the mission's)") : i18n::tr(" (another mod's)"));
        });
}

// ---- 2.0.0 beta 31: what you picked, for the next start (weather.ini) ----
static std::wstring keptPath() { return util::stateDir() + L"weather.ini"; }
static void save() {
    util::Ini f;
    f.set("weather", g_own >= 0 ? kTypes[g_own].id : "");
    f.seti("on_missions", g_keep), f.seti("rain", g_rain), f.seti("wind", g_wind), f.seti("snow", g_snow), f.seti("over_snow", g_snow && g_overSnow);
    f.seti("snow_ground", g_groundMode), f.seti("snow_build", g_snowBuild), f.seti("snow_near", g_snowNear), f.seti("snow_cover", g_coverLook), f.seti("snow_fall", g_fallNative);
    f.saveSoon(keptPath(), "# Outfit & Body Manager: the weather you picked, put on again when the game starts. Back to Normal Weather empties it.");
}
static void restore() {
    util::Ini f;
    if (!f.load(keptPath())) return;
    const auto one = [&f](const char* key, int count) { const int v = f.geti(key, 0); return v > 0 && v < count ? v : 0; };
    if (!kGroundBuiltIn) g_groundMode = one("snow_ground", 3), g_snowBuild = one("snow_build", 2), g_snowNear = one("snow_near", 2), g_coverLook = one("snow_cover", 2), g_fallNative = one("snow_fall", 2);
    const int w = indexOf(f.get("weather").c_str()), snow = one("snow", kSnowCount), rain = one("rain", int(sizeof kRainMods / sizeof kRainMods[0])),
              wind = one("wind", int(sizeof kWind / sizeof kWind[0]));
    const bool keep = one("on_missions", 2) == 1, over = one("over_snow", 2) == 1;
    if (w < 0 && !snow && !rain && !wind && !g_groundMode) return;
    util::log("weather: back as you left it: %s%s, rain %d, wind %d, snow %d, snow on the ground %d", w < 0 ? "the game's own" : kTypes[w].label, keep ? ", on missions too" : "", rain, wind, snow, g_groundMode);
    g_keep = keep && (w >= 0 || snow);
    if (w >= 0) apply(w);
    if (rain) setRain(rain);
    if (wind) g_wind = wind, MISC::SET_WIND_SPEED(kWind[wind]);
    if (snow) {
        snowOn(snow);
        if (over && w >= 0) apply(w);
    } else if (g_groundMode) groundUpdate();
    g_saveAt = 0;  // as the file has it
    if (g_own >= 0) util::toast(i18n::tr("Your weather is back: %s").c_str(), displayNameOf(util::joaat(kTypes[g_own].id)).c_str());
}
// The first moment you're in the world this session, and what a load may have taken.
static void arrive(double now) {
    if (awayNow() || !game::exists(game::me()) || !MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME()) { g_arrive = -1; return; }
    if (g_arrive < 0) g_arrive = now;
    if (g_arrive == 0 || now - g_arrive < 1.0) return;
    g_arrive = 0;
    if (!g_started) {
        g_started = true;
        if (!session::on() && !g_saveAt && !owned()) restore();
        return;
    }
    const float wind = g_snow && kSnowLevels[g_snow].wind >= 0.f ? kSnowLevels[g_snow].wind : g_wind ? kWind[g_wind] : -1.f;
    if (wind >= 0.f) MISC::SET_WIND_SPEED(wind);
}

// Ours goes on again, as it was. CLOUDS: it's been gone for a while, so they change over at once too.
static void putBack(double now, bool clouds, uint32_t prev, uint32_t next, const char* why) {
    Hold& H = g_hold;
    force(clouds);
    if (g_keep) setFrozen(true);
    if (++g_reapplied <= 20 || g_reapplied % 100 == 0)
        util::log("weather: kept %s: the game had 0x%08X -> 0x%08X (%s, after %.1f s), put back (%d)", kTypes[g_cur].label, prev, next, why, std::max(0.0, now - H.from), g_reapplied);
    if (const int idx = weatherfix::sky().forced; idx >= 0) H.idx = idx;
    H.quick = now - H.putAt < kMoments ? H.quick + 1 : 1;
    H.who = Has::Us, H.putAt = H.from = now, H.turnNext = now + kFreshEvery, H.freeAt = -1e9;
    g_tcCheck = now;  // the change can drop Rain's or Snow's module: looked at in this frame
}
static void waitFor(double now, Has who, double secs, bool say) {
    Hold& H = g_hold;
    if (H.who != who || say)
        util::log("weather: %s waits: %s", kTypes[g_cur].label, who == Has::Story ? "a mission, an activity or a cutscene has its own" : secs > 0 ? "something changes it back each time" : "another weather was set, not by this menu");
    H.who = who, H.quick = 0, H.freeAt = -1e9, H.waitTill = secs > 0 ? now + secs : 0;
    if (!say || H.said) return;
    H.said = true;
    util::notify("Another mod keeps changing the weather back, so yours has to wait. Turn off the weather in that mod and yours comes back.");
}
static void hold(double now) {
    Hold& H = g_hold;
    if (g_cur < 0 || H.refused) return;
    const weatherfix::Sky sky = weatherfix::sky();
    const uint32_t prev = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), next = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    if (!next) return;
    if (!g_seen && prev == next && (sky.known ? sky.forced >= 0 && sky.forced == H.idx : now - H.putAt < 1.0)) g_seen = next;
    const uint32_t want = g_seen ? g_seen : g_hash;
    const bool shown = prev == want && next == want, story = storyHasIt();
    if (story) H.storyAt = now;
    if (shown && sky.known && sky.forced >= 0 && H.idx < 0) H.idx = sky.forced;
    if (shown && (!sky.known || (sky.forced >= 0 && sky.forced == H.idx) || now - H.putAt < 0.3 || H.quick >= 3)) {
        if (now - H.from > kMoments) H.quick = 0;
        if (H.who != Has::Us) util::log("weather: %s is on again", kTypes[g_cur].label), H.who = Has::Us, H.from = now;
        if (!story) freshTick(now, sky);
        else freshEnd();
        return;
    }
    // Not ours any more: let go, or somebody else's.
    freshEnd();
    if (H.who == Has::Us && H.lostAt < H.from) H.lostAt = now;
    const uint32_t forced = sky.known ? 0 : forcedPersist();
    const bool theirs = sky.known ? sky.forced >= 0 && sky.forced != H.idx : forced && forced != want;
    if (now < H.next) return;
    if (story) {
        if (!g_keep) { if (H.who != Has::Story) waitFor(now, Has::Story, 0, false); return; }
        if (H.who == Has::Story) return;  // it set its own again and again: left to it
        if (H.quick >= 8) return waitFor(now, Has::Story, 0, false);
        H.next = now + 0.5;
        return putBack(now, false, prev, next, "a mission");
    }
    if (awayNow() && !(H.who == Has::Other && theirs)) {  // a load, a switch: back before you see it, however often it's set meanwhile
        H.next = now + 0.5;
        putBack(now, true, prev, next, "a loading screen");
        H.quick = 0;
        return;
    }
    const bool after = H.who == Has::Story || (now - H.storyAt < 15.0 && H.who == Has::Us && theirs && H.quick < 3);
    if (after) {
        if (now - std::max(H.storyAt, H.lostAt) >= kAfterStory) putBack(now, true, prev, next, "the mission is over");
        return;
    }
    if (H.who == Has::Other) {
        if (H.waitTill > 0 ? now < H.waitTill : theirs) { H.freeAt = -1e9; return; }
        if (H.freeAt < 0) H.freeAt = now;
        if (now - H.freeAt < kFreeFor && H.waitTill <= 0) return;
        H.waitTill = 0;
        return putBack(now, true, prev, next, "free again");
    }
    if (theirs) {
        const bool atOnce = now - H.putAt < kMoments;
        if (!g_keep || H.quick >= 3) return waitFor(now, Has::Other, 0, atOnce);
        H.next = now + 0.5;  // Keep on Missions is on: yours goes first, as long as nobody insists
        return putBack(now, false, prev, next, "another weather was set");
    }
    if (H.quick >= 8) return waitFor(now, Has::Other, kStandoff, true);
    const double stood = now - H.from;
    if (stood >= kStood) {
        ++H.letGo;
        if (H.fresh) {
            if (++H.letGoFresh >= 3) H.fresh = false, H.freshNo = true, util::log("weather: freshening it doesn't help here: it's only put back from now on");
        } else if (!H.freshNo) {
            H.fresh = true;
            util::log("weather: something let go of it after %.1f s (the runner's or a mod's fix for stuck weather): freshened every %.0f s from now on", stood, kFreshEvery);
        }
    }
    if (H.quick) H.next = now + 0.25;
    putBack(now, false, prev, next, "let go");
}
#ifdef OBM_TEST
void testAnew() {  // the game started again
    g_cur = g_own = g_beforeSnow = -1, g_keep = g_overSnow = g_started = false, g_rain = g_wind = g_snow = g_snowSel = g_sel = 0, g_hash = g_seen = 0, g_tcHash = 0, g_tcIndex = -1;
    g_groundMode = g_snowBuild = g_snowNear = g_coverLook = g_fallNative = 0, g_saveAt = 0, g_arrive = -1, g_hold = Hold{};
}
int testIndex(const char* id) { return indexOf(id); }
void testKeep(bool on) { g_keep = on, setFrozen(on); }
void testChanged() { changed(); }
int testSnow() { return g_snow; }
#endif

// World tick, every frame. With a weather picked, whether it's still on (hold: a few reads), and every 2 s while a Rain or Snow module is
// ours (one read): each puts back what the game or a script took away.
void tick(double now) {
    bootReport();
    if (g_scanState == 2 && g_test2 && !g_scanSaid.empty()) {  // Test B's search is done: the copies changed too
        std::string said;
        { std::lock_guard<std::mutex> lk(g_scanMx); said.swap(g_scanSaid); }
        util::log("weather: snow test B: search done: %s", said.c_str());
        util::toast("Snow Test B is on. Switch Snow Cover once and back, then look at your feet.");
        snowTests();
    }
    // Snow on the Ground: the search's result, the snow level eased to its target (it builds up), the look kept.
    static double s_last = now;
    const double dt = std::min(0.25, std::max(0.0, now - s_last));
    s_last = now;
    if (g_groundNow > 0 && g_fallenState == 0 && now >= g_groundCheck) groundUpdate();  // the renderer made since
    if (g_groundNow > 0 && snowOk() && g_levelNow != g_levelTarget) {
        if (g_levelNow < 0.f) g_levelNow = 0.f;
        g_levelNow = std::min(g_levelTarget, g_levelNow + float(dt) * 0.12f);  // about 8 s to cover the ground
        if (g_levelNow > g_levelTarget) g_levelNow = g_levelTarget;
        *g_snowLevel = g_levelNow;
    }
    if (!kGroundBuiltIn && g_levelNow >= 0.f && g_levelNow < g_levelTarget && snowOk()) {  // 1.3.3: Gradually: about a minute
        g_levelNow = std::min(g_levelTarget, g_levelNow + float(dt) / 60.f);
        *g_snowLevel = g_levelNow;
    }
    if (!kGroundBuiltIn && (g_fall.on || (g_fallNative == 1 && g_snow > 0))) {  // 1.3.3: the game's snowfall, kept
        static double s_fallNext = 0;
        if (now >= s_fallNext) s_fallNext = now + 0.5, snowfallKeep(now, false);
    }
    if (!kGroundBuiltIn && (g_cover.on || coverWanted()) && now >= g_groundCheck) {  // 1.3.3: kept twice a second
        g_groundCheck = now + 0.5;
        const bool want = coverWanted();
        if (want) g_coverOffAt = 0;
        if (want || (g_coverOffAt && now >= g_coverOffAt)) {
            coverKeep(want, now);
            if (!want) g_coverOffAt = 0;
        }
    }
    if (g_groundNow > 0 && now >= g_groundCheck) {
        g_groundCheck = now + 3.0;
        if (g_fallenState == 1) fallenApply(g_groundNow);           // kept (a load can put the game's type back)
        if (snowOk() && *g_snowLevel != g_levelNow) *g_snowLevel = g_levelNow;
        if (g_winterHeld) weatherfix::holdSeason(0);                // a loaded save put another season back
    }
    arrive(now);
    hold(now);
    if (g_saveAt > 0 && now >= g_saveAt) g_saveAt = 0, save();
    if (g_tcHash && now >= g_tcCheck) {
        g_tcCheck = now + 2.0;
        const int idx = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
        if (idx != g_tcIndex) {
            tcApply(0.5f);
            if (++g_tcReapplied <= 10 || g_tcReapplied % 100 == 0)
                util::log("weather: timecycle module 0x%08X put back (was index %d, now %d)", g_tcHash, idx, g_tcIndex);
        }
    }
}
}  // namespace weather
