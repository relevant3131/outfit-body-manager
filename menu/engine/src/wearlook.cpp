// Engine - Wear Their Look (0.11.0): look like any character while staying Jason or Lucia.
//
// Becoming another ped (game::setPlayerModel) moves control into a ped of that model, and the story only knows Jason and
// Lucia: missions, the phone, shops, the character swap, the accessory quick menu (a bandana up and down), the cash and
// BuckMe on screen all belong to their persistent records (#41). So the way to "be" a character and keep all of that is
// the other way round: stay Jason or Lucia, and wear the character's look. This is what the Protagonist Swap Mod
// (github.com/Sweet-Victory/protagonist-swap-mod, GPL-3.0; "a lead stays who they are and is dressed in another
// character's look") does. This file is the engine's own code, without its hooks:
//  * the look: one of the character model's own looks (outfit:<model>#look=N, the Character Looks data), built for that
//    model and put on Jason or Lucia whole (head, hair, body and clothes) by the game's own whole-look dressing
//    (looks::wearFrom, the routines Character Looks already uses, signature-checked and under SEH);
//  * keeping it: the game dresses Jason or Lucia again on its own (a cutscene, a safe house, a respawn, a load, a
//    wardrobe change). A watcher looks at the character once a second, and when the parts that make them who they are
//    (head, body, hair: metaped::bodyPart / hair) aren't the look's any more, puts the look back. No game code is
//    patched, so nothing here can break the game's own dressing; the price is that the game's look can show for a moment.
//    If the game keeps undoing it (more than 5 times in a minute, a scripted outfit), the watcher pauses and says so.
//  * the right body (Match Body): a look is made for its model's skeleton, and on the other lead's body it stretches (a
//    man's look on Lucia). Each model's body comes from the game's own ped data (ped_bodies.inc), and a woman's look is
//    worn by Lucia, a man's by Jason, switching you to them first through the game's character swap (game::switchLead).
//  * per character: Jason and Lucia each keep their own (wear_look.ini), and it comes back after a load.
// Who you are doesn't change, so the voice, fighting, health, stamina, phone, missions and money are Jason's or Lucia's.
//  * the way back (0.11.0): taking a look off isn't one dressing, and it must leave nothing of the look and add nothing.
//    The game keeps its own outfit for a lead, and one it put together while they wore someone's look holds that look
//    (the Protagonist Swap Mod's notes: "a save made as another character keeps that character's clothes as the
//    protagonist's outfit"), so it dresses them in it again a moment later. And the lead's "own look 0" isn't them
//    either: it's a default with its own hair and clothes. So Restore never puts a default look on. It works by item:
//      - the look's pieces, exactly: read once off a hidden ped of the look's model wearing that look (as Saved NPCs
//        learns looks), kept in wear_look.ini;
//      - the lead's base: the body pieces a hidden ped of their own model has (shared ones are never taken off);
//      - their wardrobe: what it says they wear.
//    Restore clears the outfit the game holds for them (kept for Restore Story Outfit), has the game build them afresh
//    from their story record, dresses them from their wardrobe, then takes off every piece still on them that is the
//    look's and not their base or their wardrobe's, checks it again, watches them 6 s (the game can put pieces back),
//    and rebuilds once more if a piece of the look's head or body stays. What they wear at the end is kept as them
//    (<lead>_self) and logged. A guard then looks at a lead who has worn a look once a second while they wear none:
//    a piece of the look back on them (a load of a save made in it, a safe house) comes off again. Every step and every
//    piece is in ViceHook.log ("way back: ...").
#include "svi_engine.h"
#include "fornow.h"

#include <algorithm>
#include <cstring>

// 0.14.0: the look written as the outfits the game keeps for the lead (holdInRecord). Checked in game on 19 Dec (Vodka,
// an early-chapter save): every look held after its second round, and the way back built Jason clean. On in every build;
// /DSVI_NO_LOOK_RECORD builds without it.
#ifndef SVI_NO_LOOK_RECORD
#define SVI_RECORD_ON 1
#else
#define SVI_RECORD_ON 0
#endif

namespace wearlook {
namespace {
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr double kEvery = 1.0;            // seconds between looks at the character (0.11.1: was 0.5)
constexpr double kAgainAfter = 3.0;       // at least this long between two put-backs
constexpr int kMostPerMinute = 5;         // more put-backs than this in a minute: the game is fighting it (pause)
constexpr double kAfterControl = 4.0;     // seconds in control before a saved look goes on (after a load)
// The guard (0.11.1, #116 #119 #123). It used to read every piece on the lead twice a second, and the whole wardrobe
// inventory of both leads every 5 s, for as long as a look had ever been worn; and a piece it couldn't take off (one the
// lead's own record has, a tattoo or make-up the look shares) sent it into rebuilding the lead again and again, each
// build a stall of its own. Now: one read a second, the wardrobe only asked when a piece of the look is really there,
// and a piece the game puts back after every fix is left alone, for good (kept in wear_look.ini as <lead>_settled).
constexpr double kGuardEvery = 1.0;       // seconds between the guard's looks at a lead wearing no look
constexpr int kSameAgain = 3;             // the same pieces back this many times, each soon after a fix: the game's (or the lead's own): left alone
constexpr double kSameWithin = 60.0;      // "soon": back within this long of the last fix (a save loaded much later is a new relapse, not this)
constexpr double kRetryHidden = 600.0;    // a hidden ped's read that failed is tried again after this long (and at once on your own Restore)
constexpr int kGuardMost = 4;             // more fixes than this in kGuardWindow: paused (kept) until Restore, and said
constexpr double kGuardWindow = 300.0;
constexpr double kSelfSaveEvery = 30.0;   // what they wear without the look, written at most this often

struct State { uint64_t model = 0; int look = 0; bool on = false; };
State g_st[2];                      // 0 Lucia, 1 Jason
std::vector<uint64_t> g_expect[2];  // the look's head / body / hair pieces, as they were once it went on
uint64_t g_expectHead[2] = {0, 0};  // 0.13.1: the look's own head among them (0: it brought none)
std::map<uint64_t, uint32_t> g_defCat;  // a watched piece's category, for the log when the look comes off
bool isHeadCat(uint32_t c) { return c == 0x378AD10Cu || c == 0xC43CD230u || c == 0x61326BC9u; }
// 0.13.1: the pieces on p by what they are (each one's item hash; its definition only when it has no item). The watcher
// knew a look by the definitions' addresses, and the game reuses them: in game (16 Dec) Sexyy Red's head and Cs Mandy's
// were both at ...34D02900, and after a dressing the lead's own face could sit where the look's had been. Then the look
// read as on over Lucia's own face, or a new look had nothing of its own to watch (the report on Lucia: her face back,
// the NPC's clothes left, Wear Their Look quiet). Items don't move.
bool ids(const Ped& p, std::vector<metaped::Component>* out) {
    out->clear();
    std::vector<metaped::Worn> v;
    if (!game::exists(p) || !metaped::worn(p, &v, nullptr)) return false;
    for (const metaped::Worn& x : v) out->push_back({x.cat, x.item ? uint64_t(x.item) : x.def});
    return true;
}
bool g_watching[2];                 // the look went on this session (g_expect is its pieces; empty: nothing of its own to watch)
bool g_paused[2] = {false, false};
bool g_keep = true;                 // Keep It On (the watcher)
bool g_match = true;                // Match Body: a woman's look on Lucia, a man's on Jason (switching first)
int g_mode = 0;                     // Model Changer > Mode: 0 Wear Their Look, 1 Become Them
bool g_loaded = false;
double g_offFrom = -1e9;  // 1.3.9: the screen was last black
double g_next = 0, g_lastApply = 0, g_winStart = 0, g_controlSince = 0;
int g_winCount = 0;
// 1.3.3 (Nate: "when i died and came back my body reset"): when the lead last died. The death and the respawn redress
// them several times; none of those counts toward pausing the look, and a pause from then is lifted.
double g_diedAt = -1e9;
Ped g_lastMe;
bool g_applying = false;
// 0.14.0 (Lucia's own face back over a look, reported since 0.11.1 on Vodka and LarpCity): every head / body / hair piece
// of a look seen on the lead as it landed, by look, for the session. The game puts Lucia's own face and body back a
// moment after a look lands (in game: from the end of the prison part), and each put-back learned the look again from
// what was still on her: the pieces watched went 38 -> 12 -> 0 (0.11.1, 0.12.1), or the look's head was taken for the
// last look's and dropped (0.13.1: "0 head/body/hair pieces kept watch on, no head of its own"). With nothing left to
// watch the look read as on over her own face, and the watcher stopped: the NPC's clothes on Lucia's face and body.
// Now what a look is known by is kept once seen, and a landing adds to it, never takes from it.
struct Learned { std::vector<uint64_t> pieces; uint64_t head = 0; };
std::map<uint64_t, Learned> g_learned;  // by look (lookKey)
uint64_t lookKey(uint64_t model, int look) { return model ^ (uint64_t(uint32_t(look) + 1) * 0x9E3779B97F4A7C15ull); }
// For ViceHook.log: when the look last went on, and how long it stayed on the last times it came off.
double g_landedAt[2] = {0, 0};
std::vector<double> g_lasted[2];
#ifdef SVI_LAB
// Lab builds: the lead's head / body / hair read every 0.1 s for 12 s after the look goes on (labSample).
double g_sampleUntil[2] = {0, 0}, g_sampleNext = 0;
std::vector<metaped::Component> g_sampleLast[2];
std::set<uint64_t> g_labCompared;  // looks whose own record (a hidden ped) was compared with what landed
#endif

// The way back, per lead (0 Lucia, 1 Jason): see the file's notes.
struct Back {
    bool guard = false;               // they've worn a look: watched while they wear none
    std::vector<uint32_t> donor;      // every piece of the look last worn (read off a hidden ped of its model)
    uint64_t donorModel = 0;          // the look those pieces are of: its model and look number
    int donorLook = -1;
    std::vector<uint32_t> base;       // body pieces every ped of the lead's own model has: never taken off
    std::vector<metaped::Worn> self;  // what they wore when last seen with nothing of the look on them (the guard puts this back)
    double selfSaved = -1e9;
    bool selfDirty = false;           // `self` changed since it was last written
    std::vector<metaped::Worn> before;  // every piece on them just before their first look went on: what Restore puts back exactly,
                                        // and pieces that are always theirs (a piece the look shares with them is never taken off)
    bool restored = false;              // Restore has put them back in `before` once: from then on it's them as last seen clean
    std::vector<uint32_t> wardrobe;   // what their wardrobe says they wear (read when a piece of the look is seen, not on a timer)
    double wardrobeAt = -1e9;
    bool wardrobeOk = false;          // the last read worked
    int bad = 0;                      // samples in a row with a piece of the look on them
    int fixes = 0;                    // the guard's put-backs in the current window (kGuardWindow)
    double winStart = 0;
    bool paused = false;
    bool learning = false;              // the look's pieces are being read
    double learnedAt = -1e9;            // when that was last asked (asked again after kRetryHidden if it found nothing)
    std::vector<uint32_t> chosen;     // clothes, accessories and hair you put on since (an outfit): never the look's to take off
    // 0.11.1: pieces the guard fixed kSameAgain times and the game put straight back (the lead's own record has them, or a
    // scripted outfit): never acted on by the guard again (Restore Original Character still takes them off). Cleared
    // when a new look goes on.
    std::vector<uint32_t> settled;
    std::vector<uint32_t> lastFixed;  // the pieces the guard's last fix was for
    int sameAgain = 0;                // times in a row those same pieces came back soon after a fix
    double lastFixAt = -1e9;          // when the guard's last fix finished
    int fixFailedInRow = 0;           // the guard's fixes in a row that didn't hold even at the time (restoreLead false)
    uint64_t cleanSig = 0;            // what they wore when the guard last found them clean (nothing to do while it holds)
    double baseTriedAt = -1e9;        // their own model's hidden ped last asked (a failure isn't retried on every fix)
    uint64_t donorTried = 0;          // the look whose hidden ped was last asked (model ^ look), and when
    double donorTriedAt = -1e9;
};
Back g_back[2];
// 0.14.0: a look was written as the outfits the game keeps for lead w (holdInRecord), and their own head and body haven't
// been written back yet (ownRecordBack). Kept in wear_look.ini (<lead>_record): the game keeps those outfits in its saves.
bool g_record[2] = {false, false};
// 0.13.1: your changes to a look (Wardrobe pieces put on over it, pieces of it taken off), per lead. They go back on
// every time the look does (a load, the watcher's put-back, the repair), kept in wear_look.ini (<lead>_add / _off), and
// are dropped when another look goes on. Pieces put on are kept by the item you picked (its pack in the key's top half).
struct Custom { std::vector<metaped::Worn> add; std::vector<uint32_t> off; };
Custom g_custom[2];
// 1.4.1 (Nate, 25 Dec, on what another mod puts on: "it onyl temporary saves when you exit their menu. unless of course you save
// it as an out fit or character in our menu"): clothes that were on, neither the look's nor put on with this menu, when what the
// lead wore was written as the outfit the game holds for them (wardrobe::keepInSave writes all of it, and the game dresses them
// from that). Never taken for a pick of yours, and once they're gone they're off the look like anything taken off, so the game's
// outfit doesn't bring them back. Kept in wear_look.ini (<lead>_passing): that outfit is in the game's saves.
std::vector<uint32_t> g_passing[2];
// 2.0.0 beta 27: what wear_look.ini holds of g_custom: without what somebody else put on, with what that took the place of (fornow.h)
bool has(const std::vector<uint32_t>& v, uint32_t x);  // below
int ofLook(int w, uint32_t item);
Custom g_file[2];
double g_passRead[2] = {-1e9, -1e9};
void passedOff(int w, const std::vector<metaped::Worn>& on);
std::vector<metaped::Worn> passingOf(int w, const std::vector<metaped::Worn>& on);
bool placeHeld(int w, const std::vector<metaped::Worn>& on, const metaped::Worn& x);
bool g_selfSaid[2] = {false, false};  // 1.3.9: selfBefore said what to give back
int g_changes = 0;  // 1.3.9: how often something of ours changed what goes with a look (changes)
std::vector<outside::Instead> g_instead[2];  // 1.3.9: the look's shared pieces that another mod turns the lead back for, and what's on instead
double g_backNext = 0;
bool g_rebuildRefused = false;  // the last restoreLead's fresh build was refused (dead, no record): not the record's doing

const char* whoName(int w) { return w == 1 ? "Jason" : "Lucia"; }
// 1.3.9: a piece that isn't a part of the person: clothes, accessories, tattoos, makeup, nail jobs. Never the head, body, its
// shape, the skin, hair, beard, brows or a colour, which a look has to bring, nor a piece nobody has a name for.
bool notThePerson(const metaped::Worn& x) {
    if (wardrobe::clothing(x.item, x.cat) || wardrobe::loosePiece(x.item, x.cat)) return true;
    return wardrobe::selfPiece(x.item, x.cat) && !wardrobe::naturalPiece(x.item, x.cat) && !metaped::hair(x.cat) && haircolour::placeKind(x.cat) < 0;
}
std::wstring path() { return util::stateDir() + L"wear_look.ini"; }
void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(path());
    for (int w = 0; w < 2; ++w) {
        const std::string k = w ? "jason" : "lucia";
        g_st[w].model = strtoull(ini.get(k + "_model").c_str(), nullptr, 16);
        g_st[w].look = ini.geti(k + "_look", 0);
        g_st[w].on = g_st[w].model && ini.geti(k + "_on", 0) != 0;
    }
    g_keep = ini.geti("keep", 1) != 0;
    g_match = ini.geti("match", 1) != 0;
    g_mode = ini.geti("mode", 0) == 1 ? 1 : 0;
    auto pieces = [&ini](const std::string& k) {  // item:category[:key lo:key hi:gender],...
        std::vector<metaped::Worn> v;
        for (const std::string& x : util::split(ini.get(k), ',')) {
            const std::vector<std::string> f = util::split(util::trim(x), ':');
            if (f.size() < 2) continue;
            metaped::Worn piece;
            piece.item = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
            piece.cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
            if (f.size() >= 5) {
                piece.key.lo = strtoull(f[2].c_str(), nullptr, 16);
                piece.key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16));
                piece.key.gender = atoi(f[4].c_str());
                piece.keyAt = piece.key.lo ? 0 : -1;
            }
            if (piece.item) v.push_back(piece);
        }
        return v;
    };
    auto items = [&ini](const std::string& k) {
        std::vector<uint32_t> v;
        for (const std::string& x : util::split(ini.get(k), ','))
            if (const uint32_t i = uint32_t(strtoul(util::trim(x).c_str(), nullptr, 16))) v.push_back(i);
        return v;
    };
    for (int w = 0; w < 2; ++w) {
        const std::string k = w ? "jason" : "lucia";
        // A lead with a look saved (on or off) has worn one: files from before the guard count.
        g_back[w].guard = ini.geti(k + "_guard", g_st[w].model ? 1 : 0) != 0;
        // Only an exact list counts (with the look it's of). An earlier build's guess (no _donor_look) is dropped.
        g_back[w].donorModel = strtoull(ini.get(k + "_donor_model").c_str(), nullptr, 16);
        g_back[w].donorLook = ini.geti(k + "_donor_look", -1);
        g_back[w].donor = g_back[w].donorModel && g_back[w].donorLook >= 0 ? items(k + "_donor") : std::vector<uint32_t>{};
        if (g_back[w].donor.empty()) g_back[w].donorModel = 0, g_back[w].donorLook = -1;
        g_back[w].base = items(k + "_base");
        g_back[w].before = pieces(k + "_before");
        g_back[w].restored = ini.geti(k + "_restored", 0) != 0;
        g_back[w].paused = ini.geti(k + "_paused", 0) != 0;
        g_record[w] = ini.geti(k + "_record", 0) != 0;
        g_back[w].self = pieces(k + "_self");
        g_back[w].chosen = items(k + "_chosen");
        g_back[w].settled = items(k + "_settled");
        g_custom[w].add = pieces(k + "_add");
        g_custom[w].off = items(k + "_off");
        g_file[w] = g_custom[w];
        g_passing[w] = items(k + "_passing");
    }
}
std::string snapList(const std::vector<metaped::Worn>& v) {
    std::string snap;
    for (const metaped::Worn& x : v)
        snap += (snap.empty() ? "" : ",") + util::fmt("%08X:%08X", x.item, x.cat) +
                (x.keyAt >= 0 ? util::fmt(":%016llX:%08X:%d", (unsigned long long)x.key.lo, x.key.hi, x.key.gender) : std::string());
    return snap;
}
void save() {
    util::Ini ini;
    for (int w = 0; w < 2; ++w) {
        const std::string k = w ? "jason" : "lucia";
        ini.set(k + "_model", g_st[w].model ? util::fmt("%016llX", (unsigned long long)g_st[w].model) : "");
        ini.seti(k + "_look", g_st[w].look);
        ini.seti(k + "_on", g_st[w].on ? 1 : 0);
    }
    ini.seti("keep", g_keep ? 1 : 0);
    ini.seti("match", g_match ? 1 : 0);
    ini.seti("mode", g_mode);
    auto list = [](const std::vector<uint32_t>& v) {
        std::string out;
        for (uint32_t i : v) out += (out.empty() ? "" : ",") + util::fmt("%08X", i);
        return out;
    };
    for (int w = 0; w < 2; ++w) {
        const std::string k = w ? "jason" : "lucia";
        ini.seti(k + "_guard", g_back[w].guard ? 1 : 0);
        ini.seti(k + "_record", g_record[w] ? 1 : 0);
        ini.set(k + "_donor", list(g_back[w].donor));
        ini.set(k + "_donor_model", g_back[w].donorModel ? util::fmt("%016llX", (unsigned long long)g_back[w].donorModel) : "");
        ini.seti(k + "_donor_look", g_back[w].donorLook);
        ini.set(k + "_base", list(g_back[w].base));
        ini.set(k + "_before", snapList(g_back[w].before));
        ini.seti(k + "_restored", g_back[w].restored ? 1 : 0);
        ini.seti(k + "_paused", g_back[w].paused ? 1 : 0);
        ini.set(k + "_self", snapList(g_back[w].self));
        ini.set(k + "_chosen", list(g_back[w].chosen));
        ini.set(k + "_settled", list(g_back[w].settled));
        const fornow::Marks& m = fornow::of(w);
        Custom& f = g_file[w];
        f.add = fornow::kept(m, g_custom[w].add, f.add);
        std::vector<uint32_t> off;
        for (uint32_t it : g_custom[w].off) if (!m.away.count(it) || has(f.off, it)) off.push_back(it);
        f.off = off;
        std::vector<uint32_t> passing = g_passing[w];
        for (const metaped::Worn& x : g_custom[w].add)  // the game's outfit for them can hold it (keepInSave): gone after a restart, not picked again
            if (fornow::isLoose(m, x) && wardrobe::garment(x) && ofLook(w, x.item) != 1 && !has(passing, x.item)) passing.push_back(x.item);
        ini.set(k + "_add", snapList(f.add));
        ini.set(k + "_off", list(f.off));
        ini.set(k + "_passing", list(passing));
    }
    ini.save(path(), "# SolaceVI: Wear Their Look (Model Changer). Jason and Lucia each wear a character's look and stay themselves.\n");
}
// 1 Jason, 0 Lucia, -1 neither (a model you became, an NPC you play as).
int who(const Ped& p) {
    // SolaceVI (1.1.0): the record and the ped's model (game::leadOfPed). Lucia was asked first here, so
    // when the game gave Jason and Lucia one ped after a load, Lucia's look went onto Jason.
    return game::leadOfPed(p);
}
std::string modelLabel(uint64_t model) { return models::prettyName(peds::nameOf(model)); }

// The body each human model is built on, from the game's ped data (tools/re/gen_ped_bodies.py).
struct BodyRow { uint32_t hash; char body; int scale; };
const BodyRow kBodies[] = {
#include "ped_bodies.inc"
};
}  // namespace
char bodyOf(uint64_t model) {
    const models::Model* m = models::find(models::PEDS, model);
    if (!m || m->category.rfind("Animals", 0) == 0) return 0;  // an animal has no human body (crr_..._m_00 isn't a man)
    const uint32_t h = util::joaat(m->name.c_str());
    const BodyRow* end = kBodies + sizeof(kBodies) / sizeof(kBodies[0]);
    const BodyRow* r = std::lower_bound(kBodies, end, h, [](const BodyRow& a, uint32_t v) { return a.hash < v; });
    if (r != end && r->hash == h) return r->body;
    // Not in the game's data of this build: the name's sex part (a_f_y_..., ig_..._m_00), when it has one.
    const std::string n = util::lower(m->name);
    if (n.find("_f_") != std::string::npos) return 'f';
    if (n.find("_m_") != std::string::npos) return 'm';
    return 0;
}
char grownBody(uint64_t model) {  // by the ped data alone: a name says nothing about a child
    const models::Model* m = models::find(models::PEDS, model);
    if (!m || m->category.rfind("Animals", 0) == 0) return 0;
    const uint32_t h = util::joaat(m->name.c_str());
    const BodyRow* end = kBodies + sizeof(kBodies) / sizeof(kBodies[0]);
    const BodyRow* r = std::lower_bound(kBodies, end, h, [](const BodyRow& a, uint32_t v) { return a.hash < v; });
    return r != end && r->hash == h && strchr("mfMFb", r->body) ? r->body : 0;
}
namespace {
// Which lead a body's look fits: 0 Lucia, 1 Jason, -1 either / not known (a child, a model not in the data).
int leadFor(char body) { return body == 'f' || body == 'F' ? 0 : body == 'm' || body == 'M' || body == 'b' ? 1 : -1; }

// Worker fiber: remember the parts that say whose look it is: the head, body and hair pieces the dressing brought that
// weren't on before (clothes aren't among them, so taking clothes off isn't "the game put its look back"). Collected over
// the moments the look takes to land and settle, so a look that lands in steps, or that the game undoes at once, is
// still known by its own pieces.
// `old`: when another look was on (a switch of looks, Wear Again), its watched pieces. 0.13.1, in game: switching from
// Sexyy Red to Cs Mandy, the first read still showed Sexyy Red's pieces and they were taken for Mandy's (her head
// included), so the next check found "the look" off and the put-back had nothing left to watch. Now an outgoing look's
// piece counts only if it's still on once the new look has settled (a piece the two share; the same look again).
void remember(int w, const Ped& p, const std::vector<metaped::Component>& before, const std::vector<uint64_t>& old = {}) {
    auto isOld = [&old](uint64_t d) { return std::find(old.begin(), old.end(), d) != old.end(); };
    auto had = [&before, &isOld](uint64_t d) {
        return !isOld(d) && std::any_of(before.begin(), before.end(), [d](const metaped::Component& c) { return c.def == d; });
    };
    std::vector<uint64_t> got;
    uint64_t head = 0;
    auto collect = [&](const std::vector<metaped::Component>& look) {
        for (const metaped::Component& c : look) {
            if (g_defCat.size() > 2000) g_defCat.clear();
            g_defCat[c.def] = c.cat;
            if ((metaped::bodyPart(c.cat) || metaped::hair(c.cat)) && !had(c.def) && std::find(got.begin(), got.end(), c.def) == got.end()) {
                got.push_back(c.def);
                if (isHeadCat(c.cat) && !head) head = c.def;
            }
        }
    };
    std::vector<metaped::Component> last, now;
    ids(p, &last);
    collect(last);
    for (int i = 0, still = 0; i < 20 && still < 3; ++i) {
        WAIT(200);
        if (!game::exists(p) || !ids(p, &now)) break;
        collect(now);
        still = metaped::differs(last, now) ? 0 : still + 1;
        last = now;
    }
    auto inLast = [&last](uint64_t d) { return std::any_of(last.begin(), last.end(), [d](const metaped::Component& c) { return c.def == d; }); };
    got.erase(std::remove_if(got.begin(), got.end(), [&](uint64_t d) { return isOld(d) && !inLast(d); }), got.end());
    if (head && isOld(head) && !inLast(head)) {  // the outgoing look's head: the new one's, if it brought one
        head = 0;
        for (const metaped::Component& c : last)
            if (isHeadCat(c.cat) && std::find(got.begin(), got.end(), c.def) != got.end()) head = c.def;
    }
    g_expect[w] = got;  // empty: the look matches what they had (nothing to watch; the watcher leaves it be)
    // 0.13.1: the look's own head, when it brought one: the face is what a look is seen by. A report on Lucia (0.11.1 and
    // 0.12.1 logs: every look put back once 2.5 s after it went on, then 12 of 25-40 pieces watched) had her own face back
    // over the NPC's clothes while most watched pieces were still there, so "more than half" said the look was on.
    g_expectHead[w] = head;
    const bool headNow = !head || std::any_of(last.begin(), last.end(), [head](const metaped::Component& c) { return c.def == head; });
    if (!headNow) util::log("wear look: %s: the look's head %08X came and went again while it landed (the game put theirs back)", whoName(w), uint32_t(head));
}
// Is the look still on? More than half of its head / body / hair pieces are (a piece the two looks share doesn't keep a
// replaced head "on").
bool showing(int w, const Ped& p) {
    if (!g_watching[w]) return false;  // not put on this session yet (a load): put it on
    if (g_expect[w].empty()) return true;  // the look brought no head / body / hair of its own: nothing to tell it by
    std::vector<metaped::Component> now;
    if (!ids(p, &now)) return true;  // can't tell now (loading): don't act
    auto on = [&now](uint64_t d) { return std::any_of(now.begin(), now.end(), [d](const metaped::Component& c) { return c.def == d; }); };
    if (g_expectHead[w] && !on(g_expectHead[w])) return false;  // 0.13.1: their own face back is the look off
    size_t present = 0;
    for (uint64_t d : g_expect[w])
        if (on(d)) ++present;
    return present * 2 > g_expect[w].size();
}
// 0.13.1: what came off when the look is found off, for ViceHook.log: the watched pieces gone (by category), and what's in
// those categories now. Said at most once a minute per lead.
void sayWhatWent(int w, const Ped& p) {
#ifndef SVI_LAB  // lab builds: every time
    static double last[2] = {-1e9, -1e9};
    if (util::now() - last[w] < 60.0) return;
    last[w] = util::now();
#endif
    std::vector<metaped::Component> now;
    if (!ids(p, &now)) return;
    std::string gone, inPlace;
    int n = 0;
    std::vector<uint32_t> cats;
    for (uint64_t d : g_expect[w]) {
        if (std::any_of(now.begin(), now.end(), [d](const metaped::Component& c) { return c.def == d; })) continue;
        ++n;
        const auto it = g_defCat.find(d);
        const uint32_t cat = it != g_defCat.end() ? it->second : 0;
        gone += util::fmt(" %s:%08X%s", cat ? metaped::name(cat).c_str() : "?", uint32_t(d), d == g_expectHead[w] ? "(head)" : "");
        if (cat && std::find(cats.begin(), cats.end(), cat) == cats.end()) cats.push_back(cat);
    }
    for (const metaped::Component& c : now)
        if (std::find(cats.begin(), cats.end(), c.cat) != cats.end()) inPlace += util::fmt(" %s:%08X", metaped::name(c.cat).c_str(), uint32_t(c.def));
    util::log("wear look: %s's look came off: %d of %zu watched pieces gone:%s; in their place:%s", whoName(w), n, g_expect[w].size(),
              gone.c_str(), inPlace.empty() ? " nothing" : inPlace.c_str());
}
bool has(const std::vector<uint32_t>& v, uint32_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }
// Every piece on p, by item (and its category). False when it can't be read now (loading, a rebuild).
bool piecesOn(const Ped& p, std::vector<metaped::Worn>* out) {
    out->clear();
    if (!game::exists(p) || !metaped::worn(p, out, nullptr)) return false;
    out->erase(std::remove_if(out->begin(), out->end(), [](const metaped::Worn& x) { return !x.item; }), out->end());
    return !out->empty();
}
std::vector<uint32_t> itemsOf(const std::vector<metaped::Worn>& v, bool bodyOnly = false) {
    std::vector<uint32_t> out;
    for (const metaped::Worn& x : v)
        if ((!bodyOnly || metaped::bodyPart(x.cat)) && !has(out, x.item)) out.push_back(x.item);
    return out;
}
std::string named(const std::vector<metaped::Worn>& v) {
    std::string out;
    for (const metaped::Worn& x : v) out += (out.empty() ? "" : " ") + metaped::name(x.cat) + util::fmt(":%08X", x.item);
    return out.empty() ? "none" : out;
}
// Worker fiber: every piece a hidden ped of `model` wears in look `look` (-1: as the game makes it): made 25 m under you,
// invisible, frozen, without collision, deleted again. The way Saved NPCs learns a model's looks (wardrobe.cpp).
// 1.3.1 (Nate's log, 21:43: Lucia "in Cs Mandy's look 0, 16 of 16 pieces on", and on screen still herself, her own
// face, hair and clothes; from then on the game refused every piece for her): the look was put on her the same frame the
// hidden ped of Mandy that brought its files in was deleted, and her build never finished. So the hidden ped of the look
// she wears stays (the anchor: invisible, frozen, under her) for as long as she wears it, and its files with it.
// SolaceVI 1.3.1 (Twizz and Nate: after a load, Lucia only clothes, eyes and mouth, Jason bald, and both
// empty in the pictures at the bottom right, until they were played): a lead whose look is written as the outfits the
// game keeps for them is built from them after a load, the look's head and body with them, and those are another
// model's, whose files nothing asked for. So each lead in a look has an anchor, whether they're played or not.
Ped g_anchor[2];
uint64_t g_anchorModel[2] = {0, 0};
int g_anchorLook[2] = {-1, -1};  // 1.3.9: the look it wears, so a second read of the same one uses it
int g_anchorMoves = 0;
bool g_hasAnchor[2] = {false, false};
double g_anchorMoved = 0, g_anchorTried[2] = {-1e9, -1e9};
constexpr float kAnchorFar = 30.f;  // m from its place under you before it's moved along
int g_keepFor = -1;  // hiddenPieces: the lead the hidden ped it makes is kept for (-1: deleted as usual)
void dropAnchor(int i, const char* why) {
    if (!g_hasAnchor[i]) return;
    g_hasAnchor[i] = false;
    Ped gone = g_anchor[i];
    if (game::exists(gone)) game::deleteEntity(gone);
    util::log("wear look: the hidden ped of 0x%016llX kept for %s's look deleted (%s)", (unsigned long long)g_anchorModel[i], i ? "Jason" : "Lucia", why);
    g_anchorModel[i] = 0;
}
bool anchored(int i, uint64_t model) { return g_hasAnchor[i] && g_anchorModel[i] == model && game::exists(g_anchor[i]); }
// 1.3.9: every look read off a hidden ped, for the session: a save put on again, or its pieces' keys, need no ped then.
std::map<std::pair<uint64_t, int>, std::vector<metaped::Worn>> g_seenLooks;
bool makeHidden(uint64_t model, Ped* out) {
    const Ped me = game::me();
    Vector3 pos = game::coords(me);
    pos.z -= 25.f;
    game::loadModel(model, 6000);
    Ped h;
    const bool made = game::createHelperPed(model, pos, game::heading(me), &h);
    game::releaseModel(model);
    if (!made || !game::exists(h)) { util::log("way back: no hidden ped of 0x%016llX could be made", (unsigned long long)model); return false; }
    util::log("way back: hidden ped of 0x%016llX made: its body's key gender %d (the lead's %d)", (unsigned long long)model,
              metaped::bodyGender(h), metaped::bodyGender(me));  // 1.3.1: which looks carry the other gender (see wardrobe.cpp)
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(h, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
    ENTITY::SET_ENTITY_COLLISION(h, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(h, TRUE);
    game::teleport(h, pos);
    ENTITY::FREEZE_ENTITY_POSITION(h, TRUE);
    *out = h;
    return true;
}
bool hiddenPieces(uint64_t model, int look, std::vector<metaped::Worn>* out, const std::function<void(const Ped&)>* also = nullptr, int keep = -1) {
    out->clear();
    // 1.3.9 (Nate's log, 24 Dec, 03:02:14 to 03:02:22: after a load the hidden ped of the look was made and kept, then made
    // again a second later for the same look, and the first one deleted): the one kept wears that very look, and what it
    // wears was read already
    if (keep >= 0 && keep <= 1 && look >= 0 && !also && anchored(keep, model) && g_anchorLook[keep] == look)
        if (const auto seen = g_seenLooks.find({model, look}); seen != g_seenLooks.end() && !seen->second.empty()) {
            *out = seen->second;
            util::log("way back: the hidden ped of 0x%016llX (look %d) is there already for %s's look: used again", (unsigned long long)model, look, keep ? "Jason" : "Lucia");
            return true;
        }
    Ped h;
    if (!makeHidden(model, &h)) return false;
    std::vector<metaped::Worn> now;
    for (int i = 0; i < 40 && !piecesOn(h, &now); ++i) WAIT(50);  // built a moment after it's made
    bool ok = !now.empty();
    if (ok && look >= 0) {
        const std::vector<uint32_t> before = itemsOf(now);
        std::string why;
        ok = looks::wear(h, look, &why) == looks::Result::Done;
        ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
        // the look lands a frame or two later: wait for the pieces to change (it may be the look it was made in), then hold
        for (const double until = util::now() + 0.75; ok && itemsOf(now) == before && util::now() < until;) { WAIT(0); piecesOn(h, &now); }
        WAIT(100);
        piecesOn(h, &now);
        if (!ok) util::log("way back: look %d of 0x%016llX didn't go on the hidden ped: %s", look, (unsigned long long)model, why.c_str());
    }
    if (ok) *out = now;
    if (ok && look >= 0) g_seenLooks[{model, look}] = now;
    // Deleted only once its build has landed (IS_PED_READY_TO_RENDER, up to 2 s): a ped deleted while the game still builds
    // its look can take the game down with it.
    for (int i = 0; i < 40 && game::exists(h) && !vh::invoke<BOOL>(0x273014C35F437051ull, h); ++i) WAIT(50);
    if (ok && also && *also && game::exists(h)) (*also)(h);  // 1.1.0: Face & Body Swap reads its body too
    WAIT(100);
    if (keep >= 0 && keep <= 1 && ok && game::exists(h)) {
        dropAnchor(keep, "another look's kept now");
        g_anchor[keep] = h, g_anchorModel[keep] = model, g_anchorLook[keep] = look, g_hasAnchor[keep] = true;
        util::log("way back: the hidden ped of 0x%016llX (look %d) read and kept while %s wears the look", (unsigned long long)model, look, keep ? "Jason" : "Lucia");
        return !out->empty();
    }
    Ped gone = h;
    game::deleteEntity(gone);
    util::log("way back: the hidden ped of 0x%016llX (look %d) read and deleted", (unsigned long long)model, look);
    return ok && !out->empty();
}
// 1.3.9 (Nate's log, 24 Dec, 22:11:02 to 22:11:16: 16 hidden peds made, read and deleted, one a look, 14 s): worker, looks
// of one model read one after another off a single hidden ped, until DONE says it has seen enough. What was read is kept.
std::map<std::pair<uint64_t, int>, uint32_t> g_seenHeads;  // 1.3.9: looks known by their head alone (read no further)
int lookThrough(uint64_t model, const std::vector<int>& looks, const std::function<bool(int, const std::vector<metaped::Worn>&)>& done, int keep, uint32_t head) {
    Ped h;
    int read = 0, wears = -1;  // wears: the look on the hidden ped, when done said yes to it
    const double t0 = util::now();
    int others = 0;
    for (int look : looks) {
        if (head && util::now() - t0 > 8.0) break;
        if (const auto it = g_seenHeads.find({model, look}); head && it != g_seenHeads.end() && it->second != head) continue;
        const auto seen = g_seenLooks.find({model, look});
        if (seen != g_seenLooks.end()) {
            if (done(look, seen->second)) break;
            continue;
        }
        std::vector<metaped::Worn> now;
        if (!game::exists(h)) {
            if (read || !makeHidden(model, &h)) break;  // gone in the middle: the rest isn't chased
            for (int i = 0; i < 40 && !piecesOn(h, &now); ++i) WAIT(50);
        }
        piecesOn(h, &now);
        const std::vector<uint32_t> before = itemsOf(now);
        std::string why;
        if (looks::wear(h, look, &why) != looks::Result::Done) {
            util::log("wear look: look %d of 0x%016llX didn't go on the hidden ped: %s", look, (unsigned long long)model, why.c_str());
            continue;
        }
        ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
        for (const double until = util::now() + 0.75; itemsOf(now) == before && util::now() < until;) { WAIT(0); piecesOn(h, &now); }
        if (head) {  // 1.3.9: only a look with that head is wanted: another's isn't waited for any longer than to know it
            WAIT(33);
            piecesOn(h, &now);
            uint32_t is = 0;
            for (const metaped::Worn& x : now) if (isHeadCat(x.cat)) is = x.item;
            if (is && is != head && itemsOf(now) != before) {
                for (int i = 0; i < 40 && game::exists(h) && !vh::invoke<BOOL>(0x273014C35F437051ull, h); ++i) WAIT(0);
                g_seenHeads[{model, look}] = is, ++others;
                continue;
            }
        }
        WAIT(100);
        piecesOn(h, &now);
        // the next look (or the ped's end) only once this one has landed, as in hiddenPieces
        for (int i = 0; i < 40 && game::exists(h) && !vh::invoke<BOOL>(0x273014C35F437051ull, h); ++i) WAIT(50);
        if (now.empty()) continue;
        ++read;
        g_seenLooks[{model, look}] = now;
        if (done(look, now)) { wears = look; break; }
    }
    if (game::exists(h) && wears >= 0 && (keep == 0 || keep == 1)) {
        dropAnchor(keep, "another look's kept now");
        g_anchor[keep] = h, g_anchorModel[keep] = model, g_anchorLook[keep] = wears, g_hasAnchor[keep] = true;
    } else if (game::exists(h)) {
        WAIT(100);
        Ped gone = h;
        game::deleteEntity(gone);
    }
    if (read || others) util::log("wear look: %d looks of 0x%016llX read off one hidden ped in %.1f s%s", read, (unsigned long long)model, util::now() - t0,
                                  others ? util::fmt(" (%d more had another head)", others).c_str() : "");
    return read;
}
// Worker fiber: what's known for lead w, filled in where it isn't: the worn look's pieces (exact) and their base.
void know(int w, const Ped& p) {
    Back& b = g_back[w];
    const State& st = g_st[w];
    // Each hidden ped is a ped built and deleted (a stall of its own): one that found nothing is asked again after
    // kRetryHidden, or at once on your own Restore or Revert (0.11.1: it was tried again on every guard fix too).
    const uint64_t lookKey = st.model ^ (uint64_t(uint32_t(st.look) + 1) * 0x9E3779B97F4A7C15ull);
    const double t = util::now();
    if (st.model && (b.donor.empty() || b.donorModel != st.model || b.donorLook != st.look) &&
        (b.donorTried != lookKey || t - b.donorTriedAt > kRetryHidden)) {
        b.donorTried = lookKey;
        b.donorTriedAt = t;
        std::vector<metaped::Worn> v;
        if (hiddenPieces(st.model, st.look, &v)) {
            b.donor = itemsOf(v);
            b.donorModel = st.model;
            b.donorLook = st.look;
            b.cleanSig = 0;  // checked again against the pieces just learned
            util::log("way back: %s's look %d is %zu pieces: %s", modelLabel(st.model).c_str(), st.look, v.size(), named(v).c_str());
            save();
        }
    }
    if (b.base.empty() && t - b.baseTriedAt > kRetryHidden && game::exists(p)) {
        b.baseTriedAt = t;
        std::vector<metaped::Worn> v;
        if (hiddenPieces(game::modelOf(p), -1, &v)) {
            b.base = itemsOf(v, true);
            b.cleanSig = 0;
            util::log("way back: %s's model has %zu body pieces of its own", whoName(w), b.base.size());
            save();
        }
    }
}
const std::vector<uint32_t>& wardrobeOf(int w, bool fresh) {
    Back& b = g_back[w];
    if (fresh || util::now() - b.wardrobeAt > 5.0) {
        b.wardrobe = wardrobe::wornItems(&b.wardrobeOk);
        b.wardrobeAt = util::now();
    }
    return b.wardrobe;
}
// A piece the way back can do something about: clothing, accessories and hair (off by item), and the head and body (a
// fresh build). Tattoos, make-up and skin detail of the categories the engine has no name for come with the game's dressing
// and a build doesn't change them (diffBefore: "never worth a build"); counted here they sent the guard into rebuilding
// the lead for a piece no build removes (0.11.1).
bool countable(uint32_t cat) { return metaped::listable(cat) || metaped::bodyPart(cat); }
bool wasBefore(const Back& b, uint32_t item) {
    return std::any_of(b.before.begin(), b.before.end(), [item](const metaped::Worn& y) { return y.item == item; });
}
// The look's pieces among `on` that aren't theirs, before their wardrobe is asked: not their base, not what they wore
// before the look, not chosen since. For the guard (its checks and its own fixes) also only what it can do something
// about (countable) and not what it left alone (settled); your own Restore and Revert still try everything, as before.
void lookPieces(const Back& b, const std::vector<metaped::Worn>& on, std::vector<metaped::Worn>* out, bool guard) {
    out->clear();
    for (const metaped::Worn& x : on)
        if (has(b.donor, x.item) && !has(b.base, x.item) && !has(b.chosen, x.item) && !wasBefore(b, x.item) &&
            !(guard && (!countable(x.cat) || has(b.settled, x.item))))
            out->push_back(x);
}
// What's on p (lead w) that is the look's and not theirs: a piece of the look's that isn't their base, their wardrobe's or
// one they wore before the look went on. -1: nothing known to check by (the look's pieces not read yet), or the
// ped unreadable now; else how many, listed in *left. The wardrobe (a walk of the whole inventory) is only read when
// a piece of the look is there to check against it.
int leftOver(int w, const Ped& p, std::vector<metaped::Worn>* left, bool freshWardrobe = false, bool guard = false) {
    left->clear();
    const Back& b = g_back[w];
    if (b.donor.empty()) return -1;  // (an exact list from a hidden ped, or one Restore worked out for itself just now)
    std::vector<metaped::Worn> on;
    if (!piecesOn(p, &on)) return -1;
    lookPieces(b, on, left, guard);
    if (left->empty()) return 0;
    const std::vector<uint32_t>& mine = wardrobeOf(w, freshWardrobe);
    left->erase(std::remove_if(left->begin(), left->end(), [&mine](const metaped::Worn& x) { return has(mine, x.item); }), left->end());
    return int(left->size());
}
bool g_byPiece = false;   // the way back put on or took off a piece by itself (0.13.1: then the look is built again whole)
// Worker fiber: the look's pieces off lead w (on p): clothes, accessories and hair one by one, by item. False when a piece
// of the look's head or body is among them (it can't just come off: they need building again).
bool takeOffPieces(int w, const Ped& p, const std::vector<metaped::Worn>& left) {
    bool body = false;
    for (const metaped::Worn& x : left) {
        if (metaped::bodyPart(x.cat)) { body = true; continue; }
        std::string why;
        if (!metaped::removeItem(p, x.item, &why))
            util::log("way back: %s: %s:%08X wouldn't come off: %s", whoName(w), metaped::name(x.cat).c_str(), x.item, why.c_str());
        else g_byPiece = true;
    }
    return !body;
}
// How lead w (on p) differs from what they wore before their first look (g_back[w].before): pieces to take off (not worn
// then: clothes, accessories, hair), pieces to put back (worn then), and head or body pieces that differ (those only a
// fresh build can change). False when the ped can't be read now.
// body: a head or body piece differs (a fresh build's job); other: a piece of a category with no name differs (tattoos,
// makeup, skin detail: the game's dressing brings them, a build doesn't change them, and they're never worth a build).
// missingBody: body parts a build doesn't decide (nails, eyes, teeth, lashes, colouring) worn then and not now: put back
// by their key like clothes. A nail job applied with the engine isn't in the story record, so no build ever gives it back:
// counted as "the head or body differs" it failed every Restore and sent the guard into rebuilding the lead every half
// second, every session (#116, nathanielpj90-ctrl: 15 fps and 675 hitches). One of those on them that isn't what they
// wore is the build's (their record's): never worth a build either, unless it's the look's own (`b`: its pieces, less
// the ones every ped of their model has).
struct Diff {
    std::string bodyWhy;  // 1.3.8: which piece made "the head or body differs" (Nate's way back said it with her own head and body on)
    std::vector<metaped::Worn> extra, missing, missingBody;
    bool body = false, other = false;
    bool kept = false;  // a body part the build gave them stays (it's the build's, or theirs wouldn't go back on): never redressed for
    bool empty() const { return extra.empty() && missing.empty() && missingBody.empty() && !body && !other; }
};
bool diffBefore(const std::vector<metaped::Worn>& want, const Ped& p, Diff* d, const Back* b = nullptr) {
    *d = Diff{};
    std::vector<metaped::Worn> on;
    if (!piecesOn(p, &on)) return false;
    auto in = [](const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; }); };
    // A piece of a category that isn't clothing, an accessory or hair (the body, and the categories the engine has no name
    // for: tattoos, makeup, skin detail) comes with the build and the game's dressing, not one by one: in game
    // (2026-12-11) eight of them "didn't go back on" by key, 4 s of loads, and the next dressing brought them all.
    auto why = [d](const char* w, const metaped::Worn& x) {
        if (d->bodyWhy.size() < 200) d->bodyWhy += util::fmt("%s%s %s:%08X", d->bodyWhy.empty() ? "" : ", ", w, metaped::name(x.cat).c_str(), x.item);
    };
    for (const metaped::Worn& x : on) {
        if (in(want, x.item)) continue;
        if (metaped::buildPart(x.cat)) d->body = true, why("on, not theirs:", x);
        else if (metaped::bodyPart(x.cat)) {
            const bool look = b && has(b->donor, x.item) && !has(b->base, x.item);  // the look's: a build takes it
            (look ? d->body : d->kept) = true;
            if (look) why("the look's", x);
        }
        else if (!metaped::listable(x.cat)) d->other = true;
        else d->extra.push_back(x);
    }
    for (const metaped::Worn& x : want) {
        if (in(on, x.item)) continue;
        if (metaped::buildPart(x.cat)) d->body = true, why("theirs, missing:", x);
        else if (metaped::bodyPart(x.cat)) d->missingBody.push_back(x);
        else if (!metaped::listable(x.cat)) d->other = true;
        else d->missing.push_back(x);
    }
    return true;
}
// Worker fiber: lead w (on p) made to wear exactly what they wore before their first look, piece by piece: extra pieces
// off by item, missing ones back on by their own key (loaded first). True when only the head or body (if anything)
// still differs; *d says what's left.
bool g_saidKept = false;  // said once per way back (each dressing checks again)
bool hasItem(const std::vector<metaped::Worn>& v, uint32_t item);
bool exact(int w, const std::vector<metaped::Worn>& want, const Ped& p, Diff* d) {
    // A piece that didn't go on isn't tried again (each try waits for its files). One that went on and was then replaced
    // is: 0.13.1, in game, Jason's T-shirt went back on, the game put the one of the outfit it keeps for him in its place,
    // that one came off in the next pass, and his own was never put back: he was left without a shirt.
    std::vector<uint32_t> tried;
    const Back* look = &g_back[w];
    auto untried = [&tried](std::vector<metaped::Worn>& v) {
        v.erase(std::remove_if(v.begin(), v.end(), [&tried](const metaped::Worn& x) { return std::find(tried.begin(), tried.end(), x.item) != tried.end(); }),
                v.end());
    };
    // 2.0.2: and what the look brought in a place metaped::listable doesn't know (a bra, glasses, a bracelet on the left wrist):
    // it isn't counted with the rest (the game's dressing brings some of those by itself), so it stayed on them. Off once.
    std::vector<metaped::Worn> on;
    if (piecesOn(p, &on)) {
        std::vector<metaped::Worn> loose;
        for (const metaped::Worn& x : on)
            if (wardrobe::loosePiece(x.item, x.cat) && !hasItem(want, x.item) && metaped::removeItem(p, x.item, nullptr)) loose.push_back(x);
        if (!loose.empty()) g_byPiece = true, util::log("way back: %s: not theirs, off: %s", whoName(w), named(loose).c_str());
    }
    std::vector<uint32_t> offLast;  // what the last pass took off
    bool keptHere = false;
    for (int pass = 1; pass <= 3; ++pass) {
        if (!diffBefore(want, p, d, look)) return false;
        untried(d->missing);
        untried(d->missingBody);
        if (d->extra.empty() && d->missing.empty() && d->missingBody.empty()) break;
        util::log("way back: %s against what they wore (pass %d): off %s; back on %s%s%s", whoName(w), pass,
                  named(d->extra).c_str(), named(d->missing).c_str(), d->missingBody.empty() ? "" : "; body parts back on ",
                  d->missingBody.empty() ? "" : named(d->missingBody).c_str());
        for (const metaped::Worn& x : d->extra) metaped::removeItem(p, x.item, nullptr);
        if (!d->extra.empty()) g_byPiece = true;
        // 0.13.1: the same pieces back after they came off: the game fills them from the outfit it keeps for the lead
        // (a story outfit: the necklace and top that wouldn't come off in "Can't remove Lucia's clothes"). Written, in
        // this frame, without them, there's nothing to fill them from (wardrobe.cpp, keepOffForGood).
        const bool again = std::any_of(d->extra.begin(), d->extra.end(), [&offLast](const metaped::Worn& x) { return has(offLast, x.item); });
        if (again && !keptHere) {
            std::string why;
            keptHere = true;
            const bool kept = wardrobe::keepInSave(p, w == 1 ? kJason : kLucia, &why);
            util::log("way back: %s: the game put %s back after it came off (the outfit it keeps for them): %s", whoName(w), named(d->extra).c_str(),
                      kept ? "kept outfit written without them" : ("kept outfit not written: " + why).c_str());
        }
        offLast = itemsOf(d->extra);
        std::vector<metaped::Worn> back = d->missing;
        back.insert(back.end(), d->missingBody.begin(), d->missingBody.end());
        for (const metaped::Worn& x : back) {
            metaped::PieceKey k = x.key;
            if (x.keyAt < 0 && !metaped::pieceKey(p, x.item, &k)) {
                tried.push_back(x.item);
                util::log("way back: %s:%08X has no key for this body: it can't go back on by itself", metaped::name(x.cat).c_str(), x.item);
                continue;
            }
            for (int i = 0; i < 40 && metaped::pieceLoaded(k) == 0; ++i) {
                if (i % 10 == 0) wardrobe::askPiece(k);
                WAIT(50);
            }
            if (!metaped::wearPiece(p, k)) {
                tried.push_back(x.item);
                util::log("way back: %s:%08X didn't go back on", metaped::name(x.cat).c_str(), x.item);
            } else {
                g_byPiece = true;
            }
        }
        WAIT(300);
    }
    // Only clothing, accessories and hair count against the result: a head or body differing is d->body (a fresh build's
    // job). A body part they wore that wouldn't go back on (not in their story record, and no key for it on this body) is
    // left as the build made it, and said: no build gives it back, so it never fails the way back.
    if (!diffBefore(want, p, d, look)) return false;
    d->missing.erase(std::remove_if(d->missing.begin(), d->missing.end(),
                                    [](const metaped::Worn& x) { return !(metaped::listable(x.cat) || metaped::hair(x.cat)); }),
                     d->missing.end());
    if (!d->missingBody.empty()) {
        if (!g_saidKept)
            util::log("way back: %s: %s didn't go back on and no build brings them (not in their story record): left as built",
                      whoName(w), named(d->missingBody).c_str());
        g_saidKept = true;
        d->missingBody.clear();
        d->kept = true;
    }
    return d->extra.empty() && d->missing.empty();
}

// 0.13.1, in game: after Restore Original Character Jason's own trousers went back on piece by piece over the build of
// the game's outfit (shorts), and his body showed through them. The game decides what of the body its clothes hide only
// when it builds a whole look (the same as clothes on a look, wearlook::bake), so after the way back puts pieces on or
// off by itself, the lead is built again as a whole from what they wear (metaped::rebuild), and anything the build drops
// goes back on by its key. Worker fiber.
void buildWhole(int w, const Ped& p, const std::vector<metaped::Worn>& target) {
    std::vector<metaped::Worn> before, after;
    std::vector<metaped::Component> pre, now;
    if (!piecesOn(p, &before) || !metaped::look(p, &pre, nullptr)) return;
    std::string why;
    if (!metaped::rebuild(p, &why)) return util::log("way back: %s not built again as a whole: %s", whoName(w), why.c_str());
    const double t0 = util::now();
    for (int still = 0; still < 4 && util::now() - t0 < 4.0;) {  // the build lands a moment later, then the look is still for 0.6 s
        WAIT(150);
        if (!game::exists(p) || !metaped::look(p, &now, nullptr)) continue;
        still = metaped::differs(pre, now) || util::now() - t0 < 0.3 ? 0 : still + 1;
        pre = now;
    }
    if (!piecesOn(p, &after)) return;
    std::vector<metaped::Worn> gone;
    for (const metaped::Worn& x : before)
        if (std::none_of(after.begin(), after.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) gone.push_back(x);
    util::log("way back: %s built again as a whole after pieces changed one by one: %zu pieces before, %zu after%s%s", whoName(w), before.size(),
              after.size(), gone.empty() ? "" : "; dropped ", gone.empty() ? "" : named(gone).c_str());
    if (!gone.empty() && !target.empty()) {
        Diff d;
        exact(w, target, p, &d);  // what the build dropped, back on by its key
    }
}

// Worker fiber: lead w exactly as before their look, nothing of it left and nothing added. The game's held outfit
// cleared, built afresh from their story record (`rebuild`), dressed from their wardrobe; then piece by piece:
//   - what they wore before their first look known (g_back[w].before, taken when it went on): exactly that, every piece
//     (extra off, missing back on), and a fresh build again if the head or body differs;
//   - not known (a look worn before this build): every piece of the look (read off a hidden ped) that isn't their base
//     or their wardrobe's comes off.
// Then watched `watchSeconds` (the game can put pieces back). True when it holds; what they wear is kept as them.
// `toTarget` false (an outfit goes on next): only the look comes off; what they wore before isn't put back.
// 0.14.0, worker fiber: lead w's own head and body written back into the outfits the game keeps for them, before they're
// built afresh from their story record. While a look was written there (holdInRecord), the build gave them the look's
// head and body, and nothing put theirs back (the second lab log of 19 Dec: "The game keeps dressing Lucia in that look",
// and a restore point taken with the look's head). Their own model's look 0 has their head and body (in game: Lucia's
// 144E6EE3, 492EEE75, 07D27AF3); its hair and clothes are the wardrobe's and the way back's to put right after the build.
struct OwnLook { bool tried = false, read = false; std::vector<uint32_t> items; uint32_t head = 0; std::vector<uint32_t> clothes; };  // clothes: 1.3.9
std::map<uint64_t, OwnLook> g_ownLooks;  // by look (lookKey), for the session
bool holdInRecord(int w, const Ped& p, const State& st, const OwnLook& o, int rounds, bool back = false);
// 0.14.0 (third lab log, 19 Dec): written as soon as their own head showed, the game's fill a moment later (read before
// the write: the look) had put the look's head back, and that was written: Lucia came back with the look's head and body
// over and over. Now the same rounds as the look's: their own look 0 on, the whole of their own head and body seen
// steady, written, and watched for a second; on again if the game filled the look back in.
bool ownRecordBack(int w, const Ped& p) {
    if (!g_record[w]) return true;
    if (!game::exists(p)) return false;
    State st;
    st.model = game::modelOf(p);
    st.look = 0;
    OwnLook o;
    std::vector<metaped::Worn> v;
    const bool hidden = hiddenPieces(st.model, 0, &v);  // never ownLook(): that one sets the look's pieces for the way back
    if (!hidden) v = g_back[w].before;                   // failing that, what they wore before their first look
    std::string list;
    for (const metaped::Worn& x : v) {
        if (!metaped::bodyPart(x.cat)) continue;  // head and body only: hair is the wardrobe's
        o.items.push_back(x.item);
        if (isHeadCat(x.cat) && !o.head) o.head = x.item;
        list += util::fmt(" %s:%08X", metaped::name(x.cat).c_str(), x.item);
    }
    o.tried = true;
    o.read = o.head != 0 && o.items.size() >= 3;
    util::log("way back: %s's own head and body (%s): %zu pieces:%s", whoName(w), hidden ? "their model's look 0, a hidden ped" : "as before the look",
              o.items.size(), list.c_str());
    if (!o.read) {
        util::log("way back: %s's own head and body couldn't be read: the outfits the game keeps for them aren't written back", whoName(w));
        return false;
    }
    const bool kept = holdInRecord(w, p, st, o, 4, true);
    util::log("way back: %s's own head and body (head %08X) written back as the outfits the game keeps for them: %s", whoName(w), o.head,
              kept ? "ok" : "FAILED (the game kept the look's)");
    if (kept) { g_record[w] = false; save(); }
    return kept;
}

bool restoreLead(int w, Ped p, bool rebuild, double watchSeconds, const char* why, bool toTarget = true) {
    struct NotKept { NotKept() { wardrobe::recordHeld(false); } ~NotKept() { wardrobe::recordHeld(true); } } notKept;
    g_rebuildRefused = false;
    g_saidKept = false;
    g_byPiece = false;
    know(w, p);
    Back& b = g_back[w];
    std::vector<metaped::Worn> now, left;
    piecesOn(p, &now);
    util::log("way back: %s (%s): on them now: %s", whoName(w), why, named(now).c_str());
    // What they're put back in, piece for piece: what they wore before their first look (Restore); else, when they're built
    // afresh (which drops what the wardrobe doesn't hold), what they wore when last seen without the look. A guard
    // put-back that needs no fresh build only takes the look's pieces off: what else they wear now is theirs.
    const bool first = !b.before.empty() && !b.restored;
    std::vector<metaped::Worn> target = !toTarget ? std::vector<metaped::Worn>{} : first ? b.before : rebuild ? b.self : std::vector<metaped::Worn>{};
    // never a piece the guard left alone (it's the look's): an earlier build could have kept one as them
    target.erase(std::remove_if(target.begin(), target.end(), [&b](const metaped::Worn& x) { return has(b.settled, x.item); }), target.end());
    if (!target.empty()) util::log("way back: %s %s: %s", whoName(w), first ? "before the look" : "as last seen without the look", named(target).c_str());
    // The look's pieces couldn't be read off a hidden ped: worked out here, for this Restore only (never kept: a guess
    // could take a piece of theirs for the look's). What's on them that the target doesn't have, or failing that, what
    // isn't their wardrobe's or base.
    const bool guessed = b.donor.empty();
    if (guessed) {
        const std::vector<uint32_t>& mine = wardrobeOf(w, true);
        for (const metaped::Worn& x : now) {
            const bool theirs = !target.empty() ? std::any_of(target.begin(), target.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })
                                                : has(mine, x.item) || has(b.base, x.item);
            if (!theirs && !has(b.donor, x.item)) b.donor.push_back(x.item);
        }
        util::log("way back: the look's pieces worked out from what's on them (no hidden ped): %s", named(now).c_str());
    }
    struct Forget { Back& b; bool on; ~Forget() { if (on) { b.donor.clear(); b.donorModel = 0; b.donorLook = -1; } } } forget{b, guessed};
    const uint32_t lead = w ? kJason : kLucia;
    const bool guard = std::string(why) == "the guard";  // the guard's own put-backs: one build (it comes again if needed)
    auto clean = [&](Diff* d) {  // true when nothing of the look is on them and (with a target) they wear exactly that
        p = game::me();
        if (!target.empty()) return exact(w, target, p, d) && !d->body;
        int n = leftOver(w, p, &left, true, guard);
        for (int pass = 0; pass < 3 && n > 0; ++pass) {
            if (!takeOffPieces(w, p, left)) break;
            WAIT(400);
            n = leftOver(w, p, &left, false, guard);
        }
        d->body = n > 0;
        d->extra = left;
        return n == 0;
    };
    Diff d;
    bool ok = false;
    // 1.3.9 (Nate's log, 25 Dec 22:10:07 to 22:10:19: two builds and six dressings, then "isn't back as they were": what was kept
    // as Jason before the look had the head of someone he'd been swapped with then): the head the story record builds is
    // theirs. When what was kept has another, the person is as they were built, and only the clothes are as kept.
    bool looked = false;
    auto theirOwn = [&]() -> bool {
        if (looked || !rebuild || target.empty()) return false;
        looked = true;
        const Ped q = game::me();
        std::vector<metaped::Worn> on, own;
        auto headOf = [](const std::vector<metaped::Worn>& v) {
            for (const metaped::Worn& x : v) if (isHeadCat(x.cat)) return x.item;
            return 0u;
        };
        if (!piecesOn(q, &on) || !headOf(on) || headOf(on) == headOf(target)) return false;
        const auto seen = g_seenLooks.find({game::modelOf(q), 0});
        if (seen != g_seenLooks.end()) own = seen->second;
        else hiddenPieces(game::modelOf(q), 0, &own);
        if (headOf(own) != headOf(on)) return false;
        auto person = [](const metaped::Worn& x) { return !metaped::listable(x.cat) || metaped::hair(x.cat); };
        std::vector<metaped::Worn> v;
        for (const metaped::Worn& x : on) if (person(x)) v.push_back(x);
        for (const metaped::Worn& x : target) if (!person(x)) v.push_back(x);
        util::log("way back: %s: what was kept from before the look had someone else's head (%08X): their own (%08X) stays, with the clothes from then", whoName(w), headOf(target), headOf(on));
        target = v;
        if (first) b.before = v;
        return true;
    };
    // One fresh build, then dressing in place: the game can give the new ped the outfit it composed for the look a moment
    // later (in game, 2026-12-11: override 51181400 after each build, the head or body of the look with it), so the
    // outfit it holds is cleared and they're dressed from their wardrobe again, in place (no second build, nothing seen),
    // up to three times. A second build only when that doesn't do it.
    if (g_record[w] && rebuild) ownRecordBack(w, game::me());  // 0.14.0: else the build gives them the look's head and body
    for (int round = 1; round <= (guard ? 1 : 2) && !ok; ++round) {
        wardrobe::clearHeldOutfit();  // the outfit the game holds for them (it can hold the look): kept for Restore Story Outfit
        if (rebuild) {
            const bool rebuilt = game::rebuildStoryCharacter(lead);
            util::log("way back: %s built afresh from their story record: %s", whoName(w), rebuilt ? "ok" : "FAILED");
            if (!rebuilt) { g_rebuildRefused = true; break; }  // another try would build them again from wherever this one left control
        }
        for (int dress = 1; dress <= (guard ? 2 : 3) && !ok; ++dress) {
            WAIT(dress == 1 ? 150 : 300);
            wardrobe::clearHeldOutfit();
            const bool dressed = wardrobe::dressFromWardrobe(false);
            WAIT(250);
            ok = clean(&d);
            if (!ok && d.body && theirOwn()) ok = clean(&d);
            util::log("way back: %s, build %d, dressing %d (wardrobe %s): %s", whoName(w), round, dress, dressed ? "dressed" : "not dressed",
                      ok ? (d.other ? "clean but for tattoos, makeup or skin detail" : d.kept ? "clean but for body parts the build gives them" : "clean")
                         : (d.body ? ("the head or body differs (" + d.bodyWhy + ")").c_str() : ("left: " + named(d.extra) + "; missing: " + named(d.missing)).c_str()));
            if (ok && d.other && dress < (guard ? 2 : 3)) { ok = false; continue; }  // those come with the next dressing
            if (!ok && !d.body) break;  // clothes the game won't change: dressing again won't either
        }
        if (toTarget && !rebuild && target.empty()) target = b.self;  // built afresh from now on: back to them as last seen clean
        if (!ok && !d.body && rebuild) break;  // only clothes differ after a fresh build: a second one gives the same
        rebuild = true;  // a further round builds them afresh
    }
    // Watch: the game can put pieces back a moment later (the "flash").
    for (double t = 0; ok && t < watchSeconds; t += 0.5) {
        WAIT(500);
        if (who(game::me()) != w) return true;  // a switch or a cutscene took control: the guard carries on
        Diff now2;
        const bool off = !target.empty() ? (diffBefore(target, game::me(), &now2, &b) && (now2.body || !now2.extra.empty() || !now2.missing.empty())) : leftOver(w, game::me(), &left, false, guard) > 0;
        if (off) {
            util::log("way back: the game changed %s again after %.1f s: %s", whoName(w), t + 0.5,
                      !target.empty() ? ("off " + named(now2.extra) + "; back on " + named(now2.missing) + (now2.body ? "; head or body" : "")).c_str() : named(left).c_str());
            ok = clean(&d);
            for (int again = 0; again < 2 && !ok && d.body; ++again) {  // a head or body of the look's again: dressed in place
                wardrobe::clearHeldOutfit();
                wardrobe::dressFromWardrobe(false);
                WAIT(300);
                ok = clean(&d);
            }
            if (!ok && d.body) {  // still: one more fresh build
                wardrobe::clearHeldOutfit();
                game::rebuildStoryCharacter(lead);
                wardrobe::dressFromWardrobe(false);
                WAIT(300);
                ok = clean(&d);
            }
        }
    }
    if (g_byPiece && !d.body && who(game::me()) == w) buildWhole(w, game::me(), target);  // 0.13.1: the body hidden under them again
    if (ok && failsafe::health(game::me(), w) == 0) {  // 0.12.0 (#149): "clean" with no head or body: repaired, never kept so
        util::log("way back: %s has no head or body after the way back: the failsafe repairs them", whoName(w));
        failsafe::repair(w, game::me());
        ok = failsafe::health(game::me(), w) != 0;
    }
    piecesOn(game::me(), &now);
    if (!ok) {
        util::log("way back: %s isn't back as they were: %s; they wear %s", whoName(w),
                  d.body ? ("the head or body differs (" + d.bodyWhy + ")").c_str() : ("left: " + named(d.extra) + "; missing: " + named(d.missing)).c_str(), named(now).c_str());
        return false;
    }
    b.self = now;
    b.self.erase(std::remove_if(b.self.begin(), b.self.end(), [&b](const metaped::Worn& x) { return has(b.settled, x.item); }), b.self.end());
    b.selfDirty = false;
    save();
    util::log("way back: %s is back exactly as %s: they wear %s", whoName(w), !target.empty() ? "they were" : "they are without the look's pieces",
              named(now).c_str());
    // 0.13.1: and kept as the outfits the game holds for them, so a save made from now on loads them as themselves
    wardrobe::keepInSave(game::me(), w == 1 ? kJason : kLucia);
    return true;
}

// Your changes to the look still on p: a piece put on that's gone again (another one took its place) isn't put back.
void pruneCustom(int w, const Ped& p) {
    std::vector<metaped::Worn> on;
    if (!piecesOn(p, &on)) return;
    Custom& c = g_custom[w];
    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [&](const metaped::Worn& x) {  // 1.4.1: unless one that's only on for now is in its place
                    return std::none_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return y.item == x.item || y.item == uint32_t(x.key.lo); }) && !placeHeld(w, on, x);
                }), c.add.end());
}
// 0.13.1, worker fiber: clothes on a look. The game hides the parts of the body that clothes cover when it builds a look, not
// when a piece is added to it or taken off, so a change to a look's clothes left the body built for the old ones (in game,
// 16 Dec: hoodies over Sexyy Red's look, parts of her body invisible). So after the change the look is built again as a whole
// from everything the ped wears now (metaped::rebuild: the game's own copy of the ped, its own build), and the result is
// checked: every piece that was on is still on, and the head is. The watched head / body / hair pieces of the look are
// known again by their categories (a build makes new ones). False when it didn't hold (why says).
// 1.3.9 (Nate's log, 25 Dec 22:22:33: a build in a car thrown away and the whole look put on again, for the eyes and the brow
// colour of the person he'd been before this one): a small part of a person that's neither the look's, nor yours, nor on for
// another mod's sake, in a place the look has its own piece for. It isn't worth keeping.
bool leftOverPart(int w, const metaped::Worn& x) {
    if (w < 0 || !g_st[w].on || !x.item || metaped::buildPart(x.cat) || !(metaped::bodyPart(x.cat) || outside::sharedKind(x.cat)) || metaped::hair(x.cat)) return false;
    const auto its = g_seenLooks.find({g_st[w].model, g_st[w].look});
    if (its == g_seenLooks.end()) return false;
    bool place = false;
    for (const metaped::Worn& y : its->second) {
        if (y.item == x.item) return false;
        place = place || y.cat == x.cat;
    }
    return place && std::none_of(g_custom[w].add.begin(), g_custom[w].add.end(), [&x](const metaped::Worn& y) { return y.item == x.item || uint32_t(y.key.lo) == x.item; }) &&
           std::none_of(g_instead[w].begin(), g_instead[w].end(), [&x](const outside::Instead& i) { return i.with.item == x.item; });
}
// 1.3.9 (Nate, 25 Dec 23:32: "why is he spawning constantly"): the look on by the game's own call brings its shared pieces with
// it, and shows them a frame or two later. With no wait for that, after a build that failed, a lash colour stayed on that another
// mod builds Jason again for; ours put the outfit back on, that build failed too, and so on, every 9 s. So every call goes this way.
void sharedOff(int w, const Ped& p) {
    if (w < 0 || g_instead[w].empty()) return;
    std::set<uint32_t> seen;
    for (const double until = util::now() + 0.5;;) {
        std::vector<metaped::Worn> on;
        if (piecesOn(p, &on))
            for (const metaped::Worn& x : on)
                if (std::any_of(g_instead[w].begin(), g_instead[w].end(), [&x](const outside::Instead& i) { return i.item == x.item; })) seen.insert(x.item);
        outside::replaceOn(p, g_instead[w]);
        if (seen.size() >= g_instead[w].size() || util::now() >= until || !game::exists(p)) return;
        WAIT(0);
    }
}
looks::Result lookCall(int w, const Ped& p, const State& st, std::string* why) {
    const looks::Result r = looks::wearFrom(p, st.model, st.look, why);
    if (r == looks::Result::Done) sharedOff(w, p);
    return r;
}
bool bakeInner(int w, const Ped& p, std::string* why) {
    std::vector<metaped::Worn> before, after;
    std::vector<metaped::Component> pre, now, last;
    if (!metaped::look(p, &pre, nullptr)) { if (why) *why = "its look can't be read now"; return false; }
    std::vector<uint32_t> cats;  // the categories of the look's watched pieces
    {
        std::vector<metaped::Component> preIds;
        ids(p, &preIds);
        for (uint64_t d : g_expect[w])
            for (const metaped::Component& c : preIds)
                if (c.def == d && !has(cats, c.cat)) cats.push_back(c.cat);
    }
    auto quiet = [&](int polls) {  // the look unchanged for 0.6 s
        std::vector<metaped::Component> a, b;
        if (!metaped::look(p, &a, nullptr)) return false;
        for (int i = 0, still = 0; i < polls; ++i) {
            WAIT(150);
            if (!game::exists(p) || !metaped::look(p, &b, nullptr)) return false;
            still = metaped::differs(a, b) ? 0 : still + 1;
            a = b;
            if (still >= 4) return true;
        }
        return false;
    };
    wardrobe::askFullDetail(p);  // 1.4.1: in by the time the build is done
    quiet(20);  // the change that was just made has landed
    // 1.3.9: read only now. Something just taken off still shows for a frame or two: read before the wait it counted as worn, and
    // the build that rightly left it out as one that lost it (Nate's log, 23:32:18: "gone: CA00E972", a hair colour taken off)
    if (!piecesOn(p, &before)) { if (why) *why = "what the ped wears can't be read now"; return false; }
    if (!metaped::rebuild(p, why)) return false;
    const double t0 = util::now();
    for (int i = 0; i < 40 && util::now() - t0 < 3.0; ++i) {  // it lands a moment later
        WAIT(100);
        if (!game::exists(p) || !metaped::look(p, &now, nullptr)) continue;
        if (metaped::differs(pre, now) && util::now() - t0 > 0.3) break;
    }
    quiet(20);
    if (!game::exists(p) || !metaped::look(p, &now, nullptr) || !piecesOn(p, &after)) { if (why) *why = "its look can't be read after the build"; return false; }
    // 1.3.9 (Nate's log on 8a58e04, 00:44:33 and 00:45:23: 44 -> 32 and 45 -> 30, "gone" a jacket, undies and rings that
    // were never part of the look or of the clothes kept with it): what the game filled in from the outfit it keeps for them
    // isn't counted. Only what's meant to be there is: the clothes kept with the look, and the head, body and hair.
    std::string gone, filled, old;
    std::vector<metaped::Worn> dropped;  // 1.3.9: of the meant ones, those that aren't a part of the body
    int lostBody = 0;
    for (const metaped::Worn& x : before) {
        if (std::any_of(after.begin(), after.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) continue;
        const bool meant = metaped::bodyPart(x.cat) || metaped::hair(x.cat) ||
                           std::any_of(g_custom[w].add.begin(), g_custom[w].add.end(), [&x](const metaped::Worn& y) { return y.item == x.item; });
        if (has(g_custom[w].off, x.item) || std::any_of(g_instead[w].begin(), g_instead[w].end(), [&x](const outside::Instead& i) { return i.item == x.item; })) {
            filled += util::fmt(" %08X(taken off)", x.item);
            continue;
        }
        if (leftOverPart(w, x)) { old += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str()); continue; }
        (meant ? gone : filled) += util::fmt(" %08X", x.item);
        if (!meant) continue;
        if (wardrobe::bodyPiece(x.item, x.cat) && !wardrobe::overBody(before, x) && haircolour::placeKind(x.cat) < 0) { ++lostBody; continue; }
        metaped::Worn y = x;  // 1.3.9: worn by no key it knows (a jacket and glasses, 23:32:09): by the one it would go on with
        if ((y.keyAt >= 0 && y.key.lo) || metaped::pieceKey(p, y.item, &y.key, nullptr)) y.keyAt = 0;
        else y.keyAt = -1;
        dropped.push_back(y);
    }
    if (!filled.empty()) util::log("wear look: %s: not counted (the game's own fill-ins, not the look's or kept with it):%s", whoName(w), filled.c_str());
    if (!old.empty()) util::log("wear look: %s: left over from someone they were before, not put back:%s", whoName(w), old.c_str());
    const bool head = std::any_of(now.begin(), now.end(), [](const metaped::Component& c) { return c.cat == 0x378AD10Cu || c.cat == 0xC43CD230u || c.cat == 0x61326BC9u; });
    util::log("wear look: %s: the look built again as a whole: %zu pieces before, %zu after, %zu -> %zu components%s%s", whoName(w), before.size(), after.size(),
              pre.size(), now.size(), gone.empty() ? "" : ", gone:", gone.c_str());
    // 1.3.9 (Nate: "some torsos do not show in hoodies"; his log, 03:33:07: the build held but for a hair colour, EC21F1BD, and
    // was thrown away for it: the look was put on again and the clothes laid over a body built for the old ones). The body the
    // build made is the right one for these clothes, so a colour, a hairstyle or a garment it left out goes back on by its key,
    // and the build only counts as failed when one won't, or when a part of the body is missing.
    if (!dropped.empty() && !lostBody && head) {
        std::stable_sort(dropped.begin(), dropped.end(), [](const metaped::Worn& a, const metaped::Worn& b) { return wardrobe::putRank(a.cat) < wardrobe::putRank(b.cat); });
        std::string stillGone;
        std::vector<metaped::Worn> yours;  // 1.3.9: of those, what's kept with the look: tried the way it was put on
        for (const metaped::Worn& x : dropped) {
            bool on = false;
            if (x.keyAt >= 0) wardrobe::kitsFirst(p, {x.key}, 1.5), wardrobe::askPiece(x.key);  // 2.0.0 beta 12
            for (int i = 0; x.keyAt >= 0 && i < 20 && game::exists(p) && !(on = metaped::pieceLoaded(x.key) != 0 && metaped::wearPiece(p, x.key)); ++i) WAIT(100);
            if (!on) {
                const auto mine = std::find_if(g_custom[w].add.begin(), g_custom[w].add.end(), [&x](const metaped::Worn& y) { return y.item == x.item; });
                if (mine != g_custom[w].add.end()) yours.push_back(*mine);
                else stillGone += util::fmt(" %08X", x.item);
                continue;
            }
            for (const metaped::Worn& y : after)  // what the game filled that place with instead
                if (y.item && y.cat == x.cat && y.item != x.item && std::none_of(before.begin(), before.end(), [&y](const metaped::Worn& z) { return z.item == y.item; }))
                    metaped::removeItem(p, y.item, nullptr);
        }
        util::log("wear look: %s: %zu pieces the build left out put back on it by their key%s%s", whoName(w), dropped.size(),
                  stillGone.empty() ? "" : ", still gone:", stillGone.c_str());
        gone = stillGone;
        // 1.3.9: the body the build made is right, so a garment that won't go back on is no reason to put the whole look on again
        // from scratch (which wouldn't bring it either)
        if (!yours.empty()) {
            const int n = wardrobe::dressOverLook(p, yours, {});
            util::log("wear look: %s: %zu of your pieces the build left out tried piece by piece over it: %d on", whoName(w), yours.size(), n);
        }
        WAIT(0);
        if (!game::exists(p) || !metaped::look(p, &now, nullptr)) { if (why) *why = "its look can't be read after the build"; return false; }
    }
    if (!gone.empty() || !head) {
        if (why) *why = gone.empty() ? "the build left the look without a head" : "the build dropped pieces of the look";
        return false;
    }
    std::vector<metaped::Component> nowIds;
    if (ids(p, &nowIds)) now = nowIds;  // watched by what they are, not where (see ids)
    g_expect[w].clear();
    g_expectHead[w] = 0;
    for (const metaped::Component& c : now) {
        g_defCat[c.def] = c.cat;
        if (isHeadCat(c.cat) && has(cats, c.cat)) g_expectHead[w] = c.def;
    }
    for (const metaped::Component& c : now)
        if ((metaped::bodyPart(c.cat) || metaped::hair(c.cat)) && has(cats, c.cat) && std::find(g_expect[w].begin(), g_expect[w].end(), c.def) == g_expect[w].end())
            g_expect[w].push_back(c.def);
    // 1.3.2: the build draws the hair after its colour (Nate: the colour lost after every change and load)
    if (wardrobe::redrawHairColour(p) > 0) {  // its colour is a new piece now: watched as that
        static constexpr uint32_t kHairColour = 0x83BC550Au;
        std::vector<metaped::Component> ids2;
        if (ids(p, &ids2)) {
            const bool watched = std::any_of(g_expect[w].begin(), g_expect[w].end(), [](uint64_t d) {
                const auto it = g_defCat.find(d);
                return it != g_defCat.end() && it->second == kHairColour;
            });
            g_expect[w].erase(std::remove_if(g_expect[w].begin(), g_expect[w].end(), [](uint64_t d) {
                                  const auto it = g_defCat.find(d);
                                  return it != g_defCat.end() && it->second == kHairColour;
                              }), g_expect[w].end());
            for (const metaped::Component& c : ids2) {
                g_defCat[c.def] = c.cat;
                if (watched && c.cat == kHairColour) g_expect[w].push_back(c.def);
            }
        }
    }
    return true;
}
bool coversAny(const Custom& c) {
    return std::any_of(c.add.begin(), c.add.end(), [](const metaped::Worn& x) { return x.cat && metaped::covers(x.cat); });
}
// Worker fiber: put character w's look on p. quiet: the watcher's put-backs (logged, not announced).
// 0.13.1 (#238 by xFireFox27): a mask, glasses or hat picked on the game's weapon wheel, or clothes from the game's own
// wardrobe, while a look is on. The game dresses the lead in their own outfit for it, with the piece picked, and the look
// went back on without it. Now, each time the game has dressed the lead (just before the look goes back on), what they
// wear is compared with what the game dressed them in the last time: a piece that's new is the one picked, and becomes a
// change to the look (as if put on in the engine's Wardrobe: back on with it, kept in wear_look.ini); one of yours that the
// game's dressing no longer has was taken off (the wheel's "none"), and comes off the look. A piece the look itself left
// on (a dressing that only put the head back) is never taken for one picked. Not during a mission (its outfit isn't a
// choice), and not when many pieces changed at once (a whole outfit the game put on: a scripted one).
std::vector<metaped::Worn> g_gameDress[2], g_lookDress[2];
bool g_gameDressSeen[2] = {false, false};
constexpr size_t kCarryMost = 6;
// 1.3.9 (Hanna: jewellery taken off keeps coming back on the ped). What you took off a look is on its `off` list, and each
// build of ours leaves it off. The game dresses the lead by itself too: while it writes a save, and in a load, a sleep or a
// switch, from the outfit it keeps for them, which can still have it. With the look's head on after that, nothing saw it.
// Those that are on again on purpose (put on in a shop, by the game's wardrobe) are known from before, and stay.
std::vector<uint32_t> g_offOn[2];  // on the list, but on: seen in play, or just before a save
bool g_offCheck[2] = {false, false};  // the game had the screen: look again
double g_offRead[2] = {-1e9, -1e9};
double g_offSaving = -1e9;  // a save was let go: what comes on until it's written (20 s at most) isn't on purpose
std::vector<uint32_t> offButOn(int w, const Ped& p, std::vector<metaped::Worn>* on) {
    std::vector<uint32_t> v;
    if (g_custom[w].off.empty() || !piecesOn(p, on)) return v;
    for (const metaped::Worn& x : *on)
        if (x.item && has(g_custom[w].off, x.item)) v.push_back(x.item);
    return v;
}
std::vector<metaped::Worn> listableOn(const Ped& p) {
    std::vector<metaped::Worn> v;
    if (!piecesOn(p, &v)) return {};
    v.erase(std::remove_if(v.begin(), v.end(), [](const metaped::Worn& x) { return metaped::bodyPart(x.cat) || metaped::hair(x.cat) || !metaped::listable(x.cat); }), v.end());  // the look's hair is how it's known
    return v;
}
bool hasItem(const std::vector<metaped::Worn>& v, uint32_t item) {
    return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; });
}
// 1.4.1: put on with this menu (kept with the look), or the look's own: 1; neither: 0; the look's clothes aren't known: -1.
int belongs(int w, uint32_t item) {
    for (const metaped::Worn& y : g_custom[w].add) if (y.item == item || uint32_t(y.key.lo) == item) return 1;
    for (const outside::Instead& i : g_instead[w]) if (i.with.item == item) return 1;
    return ofLook(w, item);
}
int ofLook(int w, uint32_t item) {  // the look's own
    if (lookHas(g_st[w].model, g_st[w].look, item)) return 1;
    const auto o = g_ownLooks.find(lookKey(g_st[w].model, g_st[w].look));
    if (o == g_ownLooks.end() || !o->second.read) return -1;
    return has(o->second.items, item) || has(o->second.clothes, item);
}
// Of what's on, the clothes and accessories that are on only for now (see g_passing).
std::vector<metaped::Worn> passingOf(int w, const std::vector<metaped::Worn>& on) {
    std::vector<metaped::Worn> v;
    if (w < 0 || !g_st[w].on) return v;
    for (const metaped::Worn& x : on)
        if (x.item && notThePerson(x) && wardrobe::garment(x) && belongs(w, x.item) == 0 &&
            (has(g_passing[w], x.item) || (!hasItem(g_lookDress[w], x.item) && !hasItem(g_gameDress[w], x.item)))) v.push_back(x);
    return v;
}
// x isn't on: is one that's only on for now in its place, and nothing of yours? Then x isn't gone for good.
bool placeHeld(int w, const std::vector<metaped::Worn>& on, const metaped::Worn& x) {
    if (!x.item || !wardrobe::garment(x)) return false;
    auto same = [&x](const metaped::Worn& y) { return y.item != x.item && (y.cat == x.cat || (wardrobe::covers(y.item, y.cat) & wardrobe::covers(x.item, x.cat))); };
    const std::vector<metaped::Worn> now = passingOf(w, on);
    if (std::none_of(now.begin(), now.end(), same)) return false;
    return std::none_of(on.begin(), on.end(), [&](const metaped::Worn& y) { return y.item && same(y) && hasItem(g_custom[w].add, y.item); });
}
void passedOff(int w, const std::vector<metaped::Worn>& on) {
    std::string list;
    for (uint32_t it : g_passing[w])
        if (!hasItem(on, it) && !has(g_custom[w].off, it) && belongs(w, it) == 0) g_custom[w].off.push_back(it), list += util::fmt(" %08X", it);
    if (list.empty()) return;
    save();
    util::log("wear look: %s: only on for now (not put on with this menu, not saved), and gone: they stay off:%s", whoName(w), list.c_str());
}
void carryOver(int w, const Ped& p, bool redressed) {
    const std::vector<metaped::Worn> now = listableOn(p);
    if (now.empty()) return;  // can't be read now: nothing learned, nothing changed
    if (redressed && g_gameDressSeen[w]) {
        std::vector<metaped::Worn> added, gone;
        for (const metaped::Worn& x : now)
            if (!hasItem(g_gameDress[w], x.item) && !hasItem(g_lookDress[w], x.item) && !has(g_passing[w], x.item) &&
                (!has(g_custom[w].off, x.item) || has(g_offOn[w], x.item))) added.push_back(x);  // 1.3.9: never one you took off
        for (const metaped::Worn& x : g_gameDress[w])
            if (!hasItem(now, x.item)) gone.push_back(x);
        Custom& c = g_custom[w];
        // only one of yours can be taken off this way: a piece of your changes
        gone.erase(std::remove_if(gone.begin(), gone.end(), [&c](const metaped::Worn& x) { return !hasItem(c.add, x.item); }), gone.end());
        if (!added.empty() || !gone.empty()) {
            if (weatherfix::missionNow() == 1 || added.size() + gone.size() > kCarryMost) {
                util::log("wear look: the game dressed %s with %zu pieces changed (%s): %s, not taken as picked", whoName(w), added.size() + gone.size(),
                          named(added).c_str(), weatherfix::missionNow() == 1 ? "a mission" : "a whole outfit");
            } else {
                for (const metaped::Worn& x : gone)
                    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }), c.add.end());
                for (const metaped::Worn& x : added) {
                    // a new one of a kind takes the place of yours (a mask for a mask)
                    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat || y.item == x.item; }), c.add.end());
                    c.off.erase(std::remove(c.off.begin(), c.off.end(), x.item), c.off.end());
                    c.add.push_back(x);
                }
                save();
                util::log("wear look: %s: picked in the game (weapon wheel or wardrobe): on %s; off %s: kept with %s's look", whoName(w),
                          named(added).c_str(), named(gone).c_str(), modelLabel(g_st[w].model).c_str());
            }
        }
    }
    g_gameDress[w] = now;
    // 1.4.1: less what's off the look or only on for now: missing from the game's next dressing, it isn't one you took off there
    g_gameDress[w].erase(std::remove_if(g_gameDress[w].begin(), g_gameDress[w].end(), [w](const metaped::Worn& x) { return has(g_custom[w].off, x.item) || has(g_passing[w], x.item); }), g_gameDress[w].end());
    g_gameDressSeen[w] = true;
}

// 0.14.0: the look's head / body / hair pieces seen at this landing added to what earlier landings of the same look saw
// (g_learned), and the watch set made from all of them: a put-back while the game holds the lead's own face can't shrink
// it. Never one of the lead's own pieces from before their first look (their face coming back is what the watcher is
// there for), nor a piece of the look you took off (your changes).
void keepLearned(int w, const State& st) {
    Learned& L = g_learned[lookKey(st.model, st.look)];
    std::vector<uint32_t> own;
    for (const metaped::Worn& x : g_back[w].before)
        if (metaped::bodyPart(x.cat) || metaped::hair(x.cat)) own.push_back(x.item);
    auto lead = [&own](uint64_t d) { return d <= 0xFFFFFFFFull && has(own, uint32_t(d)); };
    auto in = [](const std::vector<uint64_t>& v, uint64_t d) { return std::find(v.begin(), v.end(), d) != v.end(); };
    const size_t sawNow = g_expect[w].size();
    const uint64_t headNow = g_expectHead[w];
    for (uint64_t d : g_expect[w])
        if (!lead(d) && !in(L.pieces, d)) L.pieces.push_back(d);
    if (headNow && !lead(headNow)) L.head = headNow;
    std::vector<uint64_t> watch;
    for (uint64_t d : L.pieces)
        if (!(d <= 0xFFFFFFFFull && has(g_custom[w].off, uint32_t(d)))) watch.push_back(d);
    const uint64_t head = L.head && in(watch, L.head) ? L.head : 0;
    if (watch.size() != sawNow || head != headNow)
        util::log("wear look: %s: %zu head/body/hair pieces seen as the look landed now%s; %zu known for it this session%s: all of them watched", whoName(w),
                  sawNow, headNow ? "" : " (no head among them)", watch.size(), head ? util::fmt(", its head %08X", uint32_t(head)).c_str() : ", no head of its own");
    g_expect[w] = watch;
    g_expectHead[w] = head;
}
#ifdef SVI_LAB
// Lab builds, once per look a session (worker fiber): the look's own head / body / hair pieces, read off a hidden ped of
// its model, against what was seen landing on the lead. A piece in the record that never showed on them is one the game
// didn't let on (or put back before the first read).
void labCompare(int w, const State& st) {
    const uint64_t k = lookKey(st.model, st.look);
    if (g_labCompared.count(k)) return;
    g_labCompared.insert(k);
    std::vector<metaped::Worn> v;
    if (!hiddenPieces(st.model, st.look, &v)) {
        util::log("wear look [lab]: %s's look %d: its own record couldn't be read (no hidden ped)", modelLabel(st.model).c_str(), st.look);
        return;
    }
    const Learned& L = g_learned[k];
    std::vector<uint32_t> own;
    for (const metaped::Worn& x : g_back[w].before) own.push_back(x.item);
    std::string never, shared, extra;
    size_t n = 0;
    std::vector<uint32_t> rec;
    for (const metaped::Worn& x : v) {
        if (!(metaped::bodyPart(x.cat) || metaped::hair(x.cat))) continue;
        ++n;
        rec.push_back(x.item);
        if (has(own, x.item)) shared += util::fmt(" %s:%08X", metaped::name(x.cat).c_str(), x.item);
        else if (std::find(L.pieces.begin(), L.pieces.end(), uint64_t(x.item)) == L.pieces.end())
            never += util::fmt(" %s:%08X", metaped::name(x.cat).c_str(), x.item);
    }
    for (uint64_t d : L.pieces)
        if (d > 0xFFFFFFFFull || !has(rec, uint32_t(d))) extra += util::fmt(" %08X", uint32_t(d));
    util::log("wear look [lab]: %s's look %d by its own record (a hidden ped of its model): %zu head/body/hair pieces; seen on %s: %zu; "
              "never seen on %s:%s; the same as %s's own:%s; seen on %s but not in the record:%s",
              modelLabel(st.model).c_str(), st.look, n, whoName(w), L.pieces.size(), whoName(w), never.empty() ? " none" : never.c_str(), whoName(w),
              shared.empty() ? " none" : shared.c_str(), whoName(w), extra.empty() ? " none" : extra.c_str());
}
// Lab builds: for 12 s after the look goes on, the lead's head / body / hair read every 0.1 s, and each change logged with
// its time from the landing: when the game puts its own pieces back, which ones, and what was going on.
void labSample(double now) {
    if (now < g_sampleNext || (now > g_sampleUntil[0] && now > g_sampleUntil[1])) return;
    g_sampleNext = now + 0.1;
    const Ped me = game::me();
    const int w = who(me);
    if (w < 0 || now > g_sampleUntil[w]) return;
    std::vector<metaped::Component> cur;
    if (!ids(me, &cur)) return;
    auto mine = [](uint32_t c) { return metaped::bodyPart(c) || metaped::hair(c); };
    std::vector<uint32_t> own;
    for (const metaped::Worn& x : g_back[w].before) own.push_back(x.item);
    auto tag = [&](uint64_t d) {
        if (d == g_expectHead[w]) return " (the look's head)";
        if (d <= 0xFFFFFFFFull && has(own, uint32_t(d))) return " (theirs)";
        return "";
    };
    std::map<uint32_t, uint64_t> was, is;
    for (const metaped::Component& c : g_sampleLast[w]) if (mine(c.cat)) was.emplace(c.cat, c.def);
    for (const metaped::Component& c : cur) if (mine(c.cat)) is.emplace(c.cat, c.def);
    std::string ch;
    for (const auto& kv : is) {
        const auto it = was.find(kv.first);
        if (it == was.end()) ch += util::fmt(" %s:+%08X%s", metaped::name(kv.first).c_str(), uint32_t(kv.second), tag(kv.second));
        else if (it->second != kv.second)
            ch += util::fmt(" %s:%08X->%08X%s", metaped::name(kv.first).c_str(), uint32_t(it->second), uint32_t(kv.second), tag(kv.second));
    }
    for (const auto& kv : was)
        if (!is.count(kv.first)) ch += util::fmt(" %s:-%08X", metaped::name(kv.first).c_str(), uint32_t(kv.second));
    g_sampleLast[w] = cur;
    if (ch.empty()) return;
    util::log("wear look [lab]: %s +%.2f s after the look went on:%s (a SolaceVI job running %d, mission %d, screen faded %d, in a vehicle %d)", whoName(w),
              now - g_landedAt[w], ch.c_str(), jobs::busy() ? 1 : 0, weatherfix::missionNow(), CAM::IS_SCREEN_FADED_OUT() ? 1 : 0,
              PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) ? 1 : 0);
}
#endif

// 0.14.0 (in game, the lab logs of 19 Dec: Lucia on LarpCity, after the prison part): every look, of every model,
// outside missions, came off 0.1 to 0.3 s after it landed: the game fills her head, body, hair and face back in from the
// outfits it keeps for her (the same fill as "Can't remove Lucia's clothes", which the way back answers with keepInSave).
// A put-back can't win that. So once the whole look shows, it's written as those outfits (wardrobe::keepInSave), and the
// game's fills are the look from then on. Two things the second lab log taught:
//  * written only when the whole look is on, by the look's own pieces (a hidden ped of its model, ownLook): written
//    while only its head was on, the game kept the new head on the last look's body and filled that in over and over;
//  * the fill that comes right after a landing is the one the game read before the write (the last look, or the lead's
//    own): so the look goes on again once it's written, and that fill is the look. Up to `rounds` times.
// The way back writes the lead's own head and body into those outfits first (ownRecordBack), and the failsafe too.
// Worker fiber: the look's own head / body / hair pieces (once a session per look: a hidden ped, about a second).
const OwnLook& ownLook(int w, const State& st) {
    OwnLook& o = g_ownLooks[lookKey(st.model, st.look)];
    if (o.tried) return o;
    o.tried = true;
    std::vector<metaped::Worn> v;
    if (!hiddenPieces(st.model, st.look, &v, nullptr, w)) {
        util::log("wear look: %s's look %d: its own pieces couldn't be read (no hidden ped)", modelLabel(st.model).c_str(), st.look);
        return o;
    }
    Back& b = g_back[w];  // the way back reads the same hidden ped: it's known now
    b.donor = itemsOf(v);
    b.donorModel = st.model;
    b.donorLook = st.look;
    b.cleanSig = 0;
    std::string list;
    for (const metaped::Worn& x : v) {
        if (x.item && notThePerson(x)) o.clothes.push_back(x.item);  // 1.3.9: tattoos and makeup too, see clothesGone
        if (!(wardrobe::bodyPiece(x.item, x.cat) || metaped::hair(x.cat))) continue;
        o.items.push_back(x.item);
        if (isHeadCat(x.cat) && !o.head) o.head = x.item;
        list += util::fmt(" %s:%08X", metaped::name(x.cat).c_str(), x.item);
    }
    o.read = o.head != 0 && o.items.size() >= 3;
    util::log("wear look: %s's look %d by its own record (a hidden ped of its model): %zu head/body/hair pieces:%s%s", modelLabel(st.model).c_str(), st.look,
              o.items.size(), list.c_str(), o.read ? "" : " (too few, or no head: not written as the outfits the game keeps)");
    return o;
}
// How many of the look's own pieces are on p (-1: can't read them now); *head: its head is.
int ownOn(const Ped& p, const OwnLook& o, bool* head) {
    std::vector<metaped::Component> now;
    *head = false;
    if (!game::exists(p) || !ids(p, &now)) return -1;
    int n = 0;
    const int w = who(p);
    for (uint32_t it : o.items)
        if (std::any_of(now.begin(), now.end(), [it](const metaped::Component& c) { return c.def == uint64_t(it); }) ||
            (w >= 0 && std::any_of(g_instead[w].begin(), g_instead[w].end(), [it](const outside::Instead& i) { return i.item == it; }))) {
            ++n;
            if (it == o.head) *head = true;
        }
    return n;
}
// Worker fiber, right after the look was asked for. True: written, and it held for a second.
bool holdInRecord(int w, const Ped& p, const State& st, const OwnLook& o, int rounds, bool back) {
    if (weatherfix::missionNow() == 1) {
        util::log("%s: %s: a mission runs: %s isn't written as the outfits the game keeps for them", back ? "way back" : "wear look", whoName(w),
                  back ? "their own head and body" : "the look");
        return false;
    }
    if (!o.read) return false;
    const uint32_t lead = w == 1 ? kJason : kLucia;
    // "the whole look": its head, and all but a few of its pieces (some never go on a lead's body: in game, a brow or hair
    // of the record that never showed on Lucia)
    const int need = std::max(3, int(o.items.size()) - 2);
    const double t0 = util::now();
    for (int round = 1; round <= rounds; ++round) {
        if (round > 1 || back) {
            std::string why;
            const looks::Result r = looks::wearFrom(p, st.model, st.look, &why);
            if (r != looks::Result::Done) {
                util::log("%s: %s: %s didn't go on again (round %d): %s", back ? "way back" : "wear look", whoName(w), back ? "their own look" : "the look", round, why.c_str());
                return false;
            }
            if (!back) sharedOff(w, p);
        }
        // the whole look on, three reads in a row (up to 2 s)
        int steady = 0, n = 0, last = -2;
        bool head = false;
        for (const double until = util::now() + 2.0; steady < 3 && util::now() < until;) {
            if (!back) outside::replaceOn(p, g_instead[w]);
            n = ownOn(p, o, &head);
            steady = (head && n >= need && n == last) ? steady + 1 : (head && n >= need ? 1 : 0);
            last = n;
            if (steady < 3) WAIT(0);
        }
        if (steady < 3) {
            util::log("%s: %s: round %d: the whole look didn't show within 2 s (%d of %zu pieces, its head %s): not written", back ? "way back" : "wear look", whoName(w), round,
                      std::max(n, 0), o.items.size(), head ? "on" : "off");
            continue;
        }
        std::string why;
        const bool kept = wardrobe::keepInSave(p, lead, &why);
        if (!kept) {
            util::log("wear look: %s: round %d: the look couldn't be written as the outfits the game keeps for them: %s", whoName(w), round, why.c_str());
            return false;
        }
        if (!back && !g_record[w]) { g_record[w] = true; save(); }
        // the game's next fill: the look now, or (read before the write) the last one: watched for a second
        bool held = true;
        for (const double until = util::now() + 1.0; util::now() < until;) {
            WAIT(100);
            n = ownOn(p, o, &head);
            if (n >= 0 && (!head || n < need)) { held = false; break; }
        }
        util::log("%s: %s: round %d: %s written as the outfits the game keeps for them (%d of %zu pieces on), %.2f s after it was asked for: %s",
                  back ? "way back" : "wear look", whoName(w), round, back ? "their own head and body" : "the look", n, o.items.size(), util::now() - t0,
                  held ? "it held" : "the game filled in another look: on again");
        if (held) return true;
    }
    util::log("%s: %s: didn't hold after %d rounds", back ? "way back" : "wear look", whoName(w), rounds);
    return false;
}

// 2.0.2 (Hanna's log, 31 Dec 17:41:01: a ped's own trousers under the skirt she had saved over them): putting one on, the game itself
// takes off what it goes in place of, unless another mod has switched that rule off ("Wear anything together"), and then the look
// brought its own back with it each time it went on. So: the look's own garments that weren't worn with it when it was last seen and
// that something of yours covers the place of, off it. What was worn together then, by whoever's choice, stays together.
void underYours(int w) {
    const fornow::Marks& m = fornow::of(w);
    const auto its = g_seenLooks.find({g_st[w].model, g_st[w].look});
    if (!m.ready || m.known.empty() || its == g_seenLooks.end()) return;
    Custom& c = g_custom[w];
    std::string list;
    for (const metaped::Worn& x : its->second) {
        const unsigned part = x.item ? wardrobe::covering(x) : 0u;
        if (!part || has(c.off, x.item) || hasItem(c.add, x.item) || m.known.count(x.item) || m.away.count(x.item) || m.loose.count(x.item)) continue;
        if (std::none_of(c.add.begin(), c.add.end(), [&](const metaped::Worn& y) { return (wardrobe::covering(y) & part) != 0 && (m.known.count(y.item) || m.away.count(y.item)); })) continue;
        c.off.push_back(x.item), list += util::fmt(" %08X", x.item);
    }
    if (!list.empty()) util::log("wear look: %s: the look's own clothes that yours are worn in place of, off it:%s", whoName(w), list.c_str());
}

bool apply(int w, const Ped& p, bool quiet) {
    g_applying = true;
    std::string why;
    const State st = g_st[w];
    // What they wore before, so the pieces the look shares with it aren't watched. Not when a look of theirs is already on
    // (another outfit of the same character, Wear Again): every piece is then the look's.
    std::vector<metaped::Component> before;
    const bool own = !g_watching[w] || !showing(w, p);  // the game dressed them (or the look isn't on yet)
    const std::vector<uint64_t> old = own ? std::vector<uint64_t>{} : g_expect[w];  // another look on now (a switch)
    ids(p, &before);
    if (own) carryOver(w, p, quiet && g_watching[w]);  // 0.13.1 (#238): what was picked in the game, kept with the look
    wardrobe::askFor(p, g_custom[w].add);  // 1.3.9: in by the time the look is on: nobody stands there undressed for them
#if SVI_RECORD_ON
    const OwnLook& ownRec = ownLook(w, st);  // 0.14.0: once a session per look (a hidden ped)
#endif
    passedOff(w, {});  // 1.4.1: the look goes on whole: what was only on for now is over
    if (!anchored(w, st.model)) {  // 1.3.1: its files held by a ped of its model
        std::vector<metaped::Worn> tmp;
        hiddenPieces(st.model, st.look, &tmp, nullptr, w);
    }
    // 1.3.9 (Nate's log, 25 Dec 22:07:37: another mod built Jason afresh 1.1 s after a look landed, for two colours in it that
    // half the game's people share): a near one goes on instead, the moment the look is on, so there's nothing to turn back
    g_instead[w].clear();
    if (const auto its = g_seenLooks.find({st.model, st.look}); its != g_seenLooks.end()) {
        outside::read();
        g_instead[w] = outside::instead(w, p, its->second);
        for (const outside::Instead& i : g_instead[w]) if (!has(g_custom[w].off, i.item)) g_custom[w].off.push_back(i.item);
    }
    underYours(w);
    ++g_changes;
    const looks::Result r = lookCall(w, p, st, &why);
    g_lastApply = util::now();
    if (r == looks::Result::Done) {
        // 1.3.1: her build finished? (IS_PED_READY_TO_RENDER, up to 3 s): logged, so a look that never shows is seen
        const double r0 = util::now();
        bool ready = false;
        for (int i = 0; i < 60 && !(ready = vh::invoke<BOOL>(0x273014C35F437051ull, p) != FALSE); ++i) WAIT(50);
        util::log("wear look: %s's build with %s's look %s after %.2f s", whoName(w), modelLabel(st.model).c_str(), ready ? "finished" : "NOT finished", util::now() - r0);
#if SVI_RECORD_ON
        holdInRecord(w, p, st, ownRec, quiet ? 2 : 3);  // the game's next fill is the look, not the lead's own
#endif
        remember(w, p, before, old);
        keepLearned(w, st);  // 0.14.0: what's known of this look from earlier landings stays watched
#if SVI_RECORD_ON
        if (ownRec.read) {  // and by its own record, when it's been read: exact (what landed can hold the last look's pieces)
            g_expect[w].clear();
            for (uint32_t it : ownRec.items)
                if (!has(g_custom[w].off, it)) g_expect[w].push_back(uint64_t(it));
            g_expectHead[w] = ownRec.head;
        }
#endif
        // 0.13.1: your changes to it on again (and the body layers you keep off): one pass, after it's landed
        const Custom& c = g_custom[w];
        std::vector<metaped::Component> pre;
        ids(p, &pre);
        int changed = wardrobe::dressOverLook(p, c.add, c.off);
        if (!c.add.empty() || !c.off.empty())
            util::log("wear look: %s's changes to the look on again: %zu put on, %zu taken off, %d done", whoName(w), c.add.size(), c.off.size(), changed);
#if SVI_RECORD_ON
        if (changed && g_record[w] && weatherfix::missionNow() != 1) wardrobe::keepInSave(p, w == 1 ? kJason : kLucia);  // with your changes
#endif
        if (changed) {
            // The look's head / body / hair pieces your changes took the place of (a hat over the hair) aren't "the game
            // put its own look back". Only a few can be: when more went (in game, 16 Dec: 17 of 27, Lucia's own face back
            // on Sexyy Red's look), the game filled their places from the lead's own record; the look goes on again,
            // with what you put on over it but nothing taken off it.
            std::vector<metaped::Component> post;
            if (ids(p, &post)) {
                auto in = [](const std::vector<metaped::Component>& v, uint64_t d) {
                    return std::any_of(v.begin(), v.end(), [d](const metaped::Component& x) { return x.def == d; });
                };
                std::vector<uint64_t> gone;
                bool head = false;  // a head never goes with a change of yours (a hat, a mask go over it)
                for (uint64_t d : g_expect[w])
                    if (in(pre, d) && !in(post, d)) {
                        gone.push_back(d);
                        for (const metaped::Component& x : pre)
                            if (x.def == d && (x.cat == 0x378AD10Cu || x.cat == 0xC43CD230u || x.cat == 0x61326BC9u)) head = true;
                    }
                if (gone.size() <= 2 && !head) {
                    g_expect[w].erase(std::remove_if(g_expect[w].begin(), g_expect[w].end(), [&gone](uint64_t d) {
                                          return std::find(gone.begin(), gone.end(), d) != gone.end();
                                      }), g_expect[w].end());
                } else {
                    util::log("wear look: %s: %zu of the look's head, body and hair pieces went with your changes (the game filled them "
                              "from their own record): the look on again, with nothing taken off it", whoName(w), gone.size());
                    lookCall(w, p, st, &why);
                    std::vector<uint32_t> marks;  // 1.3.9: but a tattoo or makeup you took off never took the head with it
                    std::vector<metaped::Worn> its;
                    if (piecesOn(p, &its))
                        for (const metaped::Worn& x : its)
                            if (x.item && has(c.off, x.item) && notThePerson(x) && !wardrobe::clothing(x.item, x.cat)) marks.push_back(x.item);
                    changed = wardrobe::dressOverLook(p, c.add, marks);
                }
            }
        }
        // 0.13.1: changes to its clothes: the look built again as a whole, so the body is hidden under what's worn now
        outside::replaceOn(p, g_instead[w]);
        const bool offToo = std::any_of(g_custom[w].off.begin(), g_custom[w].off.end(), [w](uint32_t it) {  // (a colour for a colour is no change to the body)
            return std::none_of(g_instead[w].begin(), g_instead[w].end(), [it](const outside::Instead& i) { return i.item == it; });
        });
        if (coversAny(g_custom[w]) || offToo) {
            std::string bw;
            if (!bakeInner(w, p, &bw)) {
                // SolaceVI 1.3.1 (Nate: "i said no restrictions why did it revert my entire outfit ... it
                // literally worked"): the clothes are never dropped. The look goes on again with them, piece by piece.
                util::log("wear look: %s: the look wouldn't build with your clothes as a whole (%s): they stay on, piece by piece", whoName(w), bw.c_str());
                lookCall(w, p, st, &why);
                wardrobe::dressOverLook(p, g_custom[w].add, g_custom[w].off);
                save();
            }
            // 1.3.9: and what you took off this look is off after the build too
            std::vector<metaped::Worn> on;
            if (!g_custom[w].off.empty() && piecesOn(p, &on)) {
                int again = 0;
                for (const metaped::Worn& x : on)
                    if (x.item && has(g_custom[w].off, x.item) && (notThePerson(x) || wardrobe::overBody(on, x)) && metaped::removeItem(p, x.item, nullptr)) ++again;
                if (again) util::log("wear look: %s: %d pieces taken off this look came back with the build: off again", whoName(w), again);
            }
            if (game::exists(p)) wardrobe::fullDetail(p, "after the look's build");  // 1.4.1
        }
        g_back[w].guard = true;  // the look's own pieces are read when it's taken off (know)
        g_back[w].paused = false;
        save();
        g_lookDress[w] = listableOn(p);  // what the look left on (never taken for a piece picked in the game)
        g_watching[w] = true;
        g_applying = false;
        g_landedAt[w] = util::now();
#ifdef SVI_LAB
        g_sampleUntil[w] = g_landedAt[w] + 12.0;
        ids(p, &g_sampleLast[w]);
        util::log("wear look [lab]: %s: the head / body / hair read every 0.1 s for 12 s from now", whoName(w));
#endif
        util::log("wear look: %s in %s's look %d (%zu head/body/hair pieces kept watch on, %s)%s", whoName(w), modelLabel(st.model).c_str(), st.look,
                  g_expect[w].size(), g_expectHead[w] ? util::fmt("its head %08X", uint32_t(g_expectHead[w])).c_str() : "no head of its own",
                  quiet ? ", put back" : "");
#ifdef SVI_LAB
        labCompare(w, st);
#endif
        return true;
    }
    g_applying = false;
    util::log("wear look: %s in %s's look %d: %s (%s)", whoName(w), modelLabel(st.model).c_str(), st.look, looks::text(r), why.c_str());
    if (!quiet) util::notify("Wear Their Look: %s's look didn't go on: %s", modelLabel(st.model).c_str(), std::string(why).c_str());
    return false;
}
}  // namespace

int* mode() { load(); return &g_mode; }
bool* keep() { load(); return &g_keep; }
bool* match() { load(); return &g_match; }
void saveSettings() { save(); }

bool active() {
    load();
    const int w = who(game::me());
    return w >= 0 && g_st[w].on;
}
std::string status() {
    load();
    const int w = who(game::basePed());
    if (w < 0) return std::string("-");
    if (!g_st[w].on) return util::fmt("%s as themselves", std::string(whoName(w)).c_str());
    return util::fmt("%s as %s", std::string(whoName(w)).c_str(), modelLabel(g_st[w].model).c_str()) +
           (g_paused[w] ? " " + std::string("(paused)") : std::string());
}
uint64_t model() { load(); const int w = who(game::basePed()); return w >= 0 && g_st[w].on ? g_st[w].model : 0; }
int look() { load(); const int w = who(game::basePed()); return w >= 0 ? g_st[w].look : 0; }

// Wear look `index` of `model` (worker fiber). Called with you as anyone: a model you became is left first (you go back
// to your story character, then wear the look). False: the model has no look to wear, or it's not a person (the caller
// then becomes the model instead, and says why).
int start(uint64_t model, int index, std::string* why) {
    load();
    failsafe::beforeChange("Wear Their Look");  // 0.12.0: the lead's restore point, before their first change of the session
    if (game::transformed() && !game::restoreOriginal()) { if (why) *why = std::string("couldn't go back to your story character first"); return 0; }
    Ped me = game::me();
    int w = who(me);
    if (w < 0) { if (why) *why = std::string("you aren't Jason or Lucia right now"); return 0; }
    std::string lw;
    const int n = looks::countOf(me, model, &lw);
    if (n <= 0) { if (why) *why = n < 0 ? lw : std::string("it has no look of its own in the game's outfit data"); return 0; }

    // Match Body: the lead whose body the look was made for wears it.
    const char body = bodyOf(model);
    const int fits = leadFor(body);
    bool switched = false;
    const int wasLead = w;  // who you were before Match Body swapped you (Revert and Restore Original Character swap back)
    if (g_match && fits >= 0 && fits != w) {
        std::string sw;
        if (!game::switchLead(fits == 1, &sw)) {
            util::notify("%s's look is made for %s's body, and SolaceVI couldn't switch you to %s: %s. Try again on foot "
                                  "in free roam, or turn Match Body off (Model Changer > Wear Their Look) to wear it as %s",
                         modelLabel(model).c_str(), std::string(whoName(fits)).c_str(), std::string(whoName(fits)).c_str(), sw.c_str(), std::string(whoName(w)).c_str());
            return -1;
        }
        switched = true;
        me = game::me();
        w = who(me);
        if (w != fits) { util::notify("%s", "The character switch didn't finish: pick the character again"); return -1; }
        game::noteSwap(wasLead);  // 0.12.0: remembered, so it can be undone (a save made now loads you as the other lead)
    }

    // What they wear now, before their first look: Restore puts exactly this back. Not taken while a look (or a piece of
    // the last one) is on them: a second look keeps the snapshot of the first.
    if (!g_st[w].on) {
        std::vector<metaped::Worn> now, left;
        if (piecesOn(me, &now) && (g_back[w].donor.empty() || leftOver(w, me, &left, true) == 0)) {
            g_back[w].before = now;
            g_back[w].restored = false;
            g_back[w].chosen.clear();  // `before` holds what's theirs now
            util::log("way back: %s before the look: %s", whoName(w), named(now).c_str());
        }
    }
    const State before = g_st[w];
    g_st[w] = {model, std::max(0, std::min(index, n - 1)), true};
    const bool sameLook = before.model == model && before.look == g_st[w].look;
    const Custom keptCustom = g_custom[w];
    if (!sameLook) g_custom[w] = Custom{};  // 0.13.1: your changes were to the last look
    g_paused[w] = false, outside::picked(w);
    g_winCount = 0;
    if (!apply(w, me, false)) {
        g_st[w] = before;
        g_custom[w] = keptCustom;
        if (switched) {  // you're the other lead now: say so, and don't become the model instead
            util::notify("You're %s now, but the game didn't put %s's look on: try again", std::string(whoName(w)).c_str(), modelLabel(model).c_str());
            return -1;
        }
        if (why) *why = std::string("the game didn't put the look on");
        return 0;
    }
    // A new look: what the guard learned to leave alone was about the last one.
    g_back[w].settled.clear();
    g_back[w].lastFixed.clear();
    g_back[w].sameAgain = 0;
    g_back[w].cleanSig = 0;
    save();
    if (switched) {
        util::notify("Switched to %s: %s's look is made for %s's body", std::string(whoName(w)).c_str(), modelLabel(model).c_str(), std::string(whoName(w)).c_str());
        if (game::swappedFrom() == wasLead)
            util::notify("Revert to Yourself or Restore Original Character switches you back to %s. Swap back before saving if this part of the story is %s's",
                         std::string(whoName(wasLead)).c_str(), std::string(whoName(wasLead)).c_str());
    }
    util::notify("%s now looks like %s (look %d). Still %s to the game: missions, phone, shops and money work. Revert: Model Changer > Wear Their Look",
                 std::string(whoName(w)).c_str(), modelLabel(model).c_str(), g_st[w].look, std::string(whoName(w)).c_str());
    if (body == 'k' || body == 'i')
        util::notify("%s's look is made for a child's body: on %s it can look stretched", modelLabel(model).c_str(), std::string(whoName(w)).c_str());
    else if (body == 'M' || body == 'F' || body == 'b')
        util::notify("%s's look is made for a bigger body: on %s some of it can look off", modelLabel(model).c_str(), std::string(whoName(w)).c_str());
    else if (fits >= 0 && fits != w)
        util::notify("Match Body is off: %s's look is made for %s's body, so on %s it can look stretched",
                     modelLabel(model).c_str(), std::string(whoName(fits)).c_str(), std::string(whoName(w)).c_str());
    ui::refresh();
    return 1;
}

// Another of the character's looks (dir +1 / -1), as a job.
void nextLook(int dir) {
    load();
    const int w = who(game::me());
    if (w < 0 || !g_st[w].on) return util::notify("%s", "Wear a character's look first (Model Changer > Choose a Model)");
    jobs::post("Changing the look", [w, dir] {
        const Ped me = game::me();
        const int n = looks::countOf(me, g_st[w].model);
        if (n <= 0) return util::notify("%s", "This character's looks can't be read right now");
        g_st[w].look = ((g_st[w].look + dir) % n + n) % n;
        g_paused[w] = false, outside::picked(w);
        g_custom[w] = Custom{};  // 0.13.1: your changes were to the last look
        if (apply(w, me, false)) {
            save();
            util::notify("%s: look %d of %d", modelLabel(g_st[w].model).c_str(), g_st[w].look, n);
        }
        ui::refresh();
    });
}

// 0.12.0, worker fiber: back into the lead Match Body swapped you from, saying what happened (Revert to Yourself and
// Restore Original Character). False only when there was a swap to undo and the game refused it now.
bool swapBackSaying() {
    const int from = game::swappedFrom();
    if (from < 0) return true;
    std::string why;
    const int r = game::swapBack(&why);
    if (r > 0)
        util::notify("Back to %s: Match Body had switched you to %s for a look", std::string(whoName(from)).c_str(),
                     std::string(whoName(1 - from)).c_str());
    else if (r < 0)
        util::notify("Couldn't switch you back to %s: %s. Press Restore Original Character again on foot, outside a vehicle or mission",
                     std::string(whoName(from)).c_str(), why.c_str());
    return r >= 0;
}

// Back to yourself (a job): Jason's or Lucia's own look, then the clothes their wardrobe says they wear; and back into the
// lead Match Body swapped you from (0.12.0).
void revert() {
    load();
    const int w = who(game::me());
    if (w < 0) return util::notify("%s", "Revert works as Jason or Lucia: Restore Original Character first");
    if (!g_st[w].on) {
        // 0.12.0: the look is off already, but Match Body left you in the other lead: swap back
        if (game::swappedFrom() >= 0 && game::swappedFrom() != w) {
            jobs::post("Back to your own look", [] { swapBackSaying(); ui::refresh(); });
            return;
        }
        return util::notify("%s already looks like themselves", std::string(whoName(w)).c_str());
    }
    g_st[w].on = false;
    g_paused[w] = false, outside::picked(w);
    g_expect[w].clear();
    g_watching[w] = false;
    save();
    g_back[w].guard = true;
    g_back[w].paused = false;
    g_back[w].sameAgain = 0;
    g_back[w].lastFixed.clear();
    g_back[w].cleanSig = 0;
    g_back[w].fixFailedInRow = 0;
    g_back[w].donorTriedAt = g_back[w].baseTriedAt = -1e9;
    g_back[w].learning = false;
    save();
    jobs::post("Back to your own look", [w] {
        const bool ok = restoreLead(w, game::me(), true, 1.5, "Revert");
        if (ok) { g_back[w].restored = true; g_back[w].settled.clear(); save(); }
        if (ok) util::notify("%s looks like themselves again", std::string(whoName(w)).c_str());
        if (ok) swapBackSaying();  // 0.12.0: and back into the lead Match Body swapped you from
        if (!ok) util::notify("%s isn't fully back as themselves yet. Press Restore Original Character again, or load a save", std::string(whoName(w)).c_str());
        ui::refresh();
    });
}

bool anyOn() {
    load();
    return g_st[0].on || g_st[1].on;
}
bool anyWorn() {
    load();
    return anyOn() || g_back[0].guard || g_back[1].guard;
}

// Restore Original Character (worker fiber, waits). A worn look is kept on purpose, across loads and restarts (Keep It
// On), so the ped you see after a restart can be Jason or Lucia in someone's look: the game says they're your own
// character, and Restore used to stop there ("You're already your own character"). Now both leads' saved looks are
// switched off (neither comes back after a load or a swap) and the lead you are goes back to themselves with nothing of
// the look left and nothing added (restoreLead). 0: nothing to do (no look ever worn, or nothing of it on you); 1: done;
// -1: a piece of the look stayed (said). `whoOut` gets the lead you are ("" when neither).
// An outfit went on you (the wardrobe's outfits, 0.11.0): its clothes, accessories and hair are yours, so the guard never
// takes one off as the last look's (a jacket the look had too). Not while a look is on (the outfit is worn in it).
void chose(const Ped& p) {
    load();
    const int w = who(p);
    if (w < 0 || g_st[w].on) return;
    std::vector<metaped::Worn> on;
    if (!piecesOn(p, &on)) return;
    Back& b = g_back[w];
    size_t added = 0;
    for (const metaped::Worn& x : on)
        if ((metaped::listable(x.cat) || metaped::hair(x.cat)) && !has(b.chosen, x.item)) b.chosen.push_back(x.item), ++added;
    if (b.chosen.size() > 400) b.chosen.erase(b.chosen.begin(), b.chosen.end() - 400);
    if (added) save();
}
// 2.0.0 beta 28 (Hanna's log, 29 Dec 20:47:33: "pieces of the look they wore are on Lucia again: hair:5FACFC93", and the outfit she had just
// put on was taken off her again: its hair is the hair of her ped too): these were put on by you, piece by piece, over no look: hair, its
// color, makeup and nails as well as clothes. A head or a body never is.
void choseThese(const Ped& p, const std::vector<metaped::Worn>& these) {
    load();
    const int w = who(p);
    if (w < 0 || g_st[w].on) return;
    Back& b = g_back[w];
    size_t added = 0;
    for (const metaped::Worn& x : these)
        for (uint32_t it : {x.item, uint32_t(x.key.lo)})  // a piece is worn under its own number or its key's
            if (it && !metaped::buildPart(x.cat) && has(b.donor, it) && !has(b.chosen, it)) b.chosen.push_back(it), ++added;
    if (b.chosen.size() > 400) b.chosen.erase(b.chosen.begin(), b.chosen.end() - 400);
    if (!added) return;
    save();
    util::log("way back: %zu pieces of the look %s wore were put on by you now: they stay", added, whoName(w));
}
int takeOff(std::string* whoOut, bool forOutfit) {
    load();
    if (!anyWorn()) return 0;
    const Ped me = game::me();
    const int w = who(me);
    const bool wasOn = w >= 0 ? g_st[w].on : anyOn();  // 1.3.4: the look of the lead you play (the other's stays)
    if (whoOut) *whoOut = w >= 0 ? whoName(w) : "";
    // Nothing of the look on them: they're themselves. Asked only once this way back has put them back at least once (or
    // knows what they wore before the look): a lead last "restored" by an earlier build can wear what that build put on
    // (its default look's hair and clothes), which isn't the look's, so the first Restore always builds them afresh.
    if (!wasOn && w >= 0 && (forOutfit || g_back[w].restored || !g_back[w].before.empty())) {
        know(w, me);
        std::vector<metaped::Worn> left;
        if (leftOver(w, me, &left, true) == 0) return 0;
    }
    for (int i = 0; i < 2; ++i) {
        // 1.3.4 (Ednight's log, 20:35:15: an Undo of Jason's swap also switched off the Mandy look Lucia had carried from the
        // game save): only the lead you play has their look taken off. The other keeps theirs (neither lead: both).
        if (w >= 0 && i != w) {
            if (g_st[i].on) util::log("way back: %s's saved look (%s) stays on (not the lead you play)", whoName(i), modelLabel(g_st[i].model).c_str());
            continue;
        }
        if (g_st[i].on) util::log("way back: %s's saved look (%s) switched off by %s", whoName(i), modelLabel(g_st[i].model).c_str(),
                                  forOutfit ? "an outfit" : "Restore Original Character");
        g_st[i].on = false;
        g_paused[i] = false;
        g_expect[i].clear();
        g_watching[i] = false;
        g_back[i].paused = false;
        g_back[i].fixes = 0;
        g_back[i].bad = 0;
        g_back[i].sameAgain = 0;
        g_back[i].lastFixed.clear();
        g_back[i].cleanSig = 0;
        g_back[i].fixFailedInRow = 0;
        g_back[i].donorTriedAt = g_back[i].baseTriedAt = -1e9;  // your own Restore asks a hidden ped again at once
        g_back[i].learning = false;
    }
    save();
    if (w < 0) return wasOn ? 1 : 0;  // you're neither lead: the saved looks are off, the guard sees to them later
    g_back[w].guard = true;
    // An outfit going on next (forOutfit): the look off and nothing more (the outfit is what they'll wear), not watched.
    const bool ok = forOutfit ? restoreLead(w, me, true, 0.0, "an outfit", false) : restoreLead(w, me, true, 1.5, "Restore Original Character");
    if (ok) {  // put back once: later wardrobe changes are theirs (the snapshot only protects their pieces now)
        g_back[w].restored = true;
        if (!forOutfit) g_back[w].settled.clear();  // your own Restore worked: the guard watches everything again
        save();
    }
    if (!ok)
        util::notify("%s isn't fully back as themselves yet. Press Restore Original Character again, or load a save", std::string(whoName(w)).c_str());
    ui::refresh();
    return ok ? 1 : -1;
}

// What they wear, as one number: the same items in any order give the same number (0 never comes back).
uint64_t outfitSig(const std::vector<metaped::Worn>& on) {
    std::vector<uint32_t> v = itemsOf(on);
    std::sort(v.begin(), v.end());
    uint64_t h = 1469598103934665603ull;
    for (uint32_t i : v) { h ^= i; h *= 1099511628211ull; }
    return h ? h : 1;
}
bool sameItems(const std::vector<metaped::Worn>& a, const std::vector<metaped::Worn>& b) {
    std::vector<uint32_t> x = itemsOf(a), y = itemsOf(b);
    std::sort(x.begin(), x.end());
    std::sort(y.begin(), y.end());
    return x == y;
}

// The guard (UI fiber, from tick): a lead who has worn a look and wears none now is looked at once a second; a piece of
// the look on them two looks in a row and it comes off (a job): clothes and hair by item, a head or body by building them
// afresh. 0.11.1 (#116 #119 #123): what it costs while nothing happens is one read of the pieces on them a second. What
// they wore when last found clean is remembered, and while it's still that, nothing else is done; their wardrobe (a walk
// of the inventory) is only read when a piece of the look is really on them. The same pieces back after kSameAgain fixes
// are left alone for good (settled: the game, or the lead's own record, keeps them), and more than kGuardMost fixes in
// five minutes pause it until your own Restore, Revert or the next look (kept in wear_look.ini); both are said.
bool (*g_guardHold)() = nullptr;  // SolaceVI 1.2.0 (setGuardHold)
void backTick(double now) {
    if (now < g_backNext) return;
    g_backNext = now + kGuardEvery;
    for (Back& d : g_back)  // what each lead wears without the look, written when it's been a while (whatever happens below)
        if (d.selfDirty && now - d.selfSaved > kSelfSaveEvery) {
            for (Back& e : g_back) e.selfDirty = false, e.selfSaved = now;  // one write holds both
            save();
            break;
        }
    const Ped me = game::me();
    const int w = who(me);
    if (w < 0 || g_st[w].on || !g_back[w].guard || g_back[w].paused || g_applying || jobs::busy()) return;
    if (g_guardHold && g_guardHold()) {  // SolaceVI 1.2.0: a swap is on: its pieces are wanted (setGuardHold)
        g_back[w].bad = 0;
        return;
    }
    if (now - g_controlSince < kAfterControl || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    Back& b = g_back[w];
    {   // A look of the lead's own model (Jason in one of Jason's looks): its pieces are their own head and body, nothing of
        // another model's to take off, and guarding them rebuilt the lead every few seconds, on every save, until the pause
        // (#124, GoodSmarts). The guard is dropped (wearing another model's look turns it on again).
        const uint64_t own = game::modelOf(me), worn = b.donorModel ? b.donorModel : g_st[w].model;
        if (own && worn == own) {
            util::log("way back: %s's look was of their own model: nothing to guard", whoName(w));
            b.guard = false;
            b.donor.clear(), b.donorModel = 0, b.donorLook = -1;
            save();
            return;
        }
    }
    if (b.donor.empty() && g_st[w].model && (!b.learning || now - b.learnedAt > kRetryHidden)) {
        // The look's pieces not read yet (a look worn before this build, or the other lead): read as a job (again after
        // kRetryHidden if that found nothing).
        b.learning = true;
        b.learnedAt = now;
        b.donorTriedAt = b.baseTriedAt = -1e9;  // this ask is itself held back by learnedAt: the read goes ahead
        jobs::post("Back to your own look", [w, me] { if (game::me() == me) know(w, me); });
        return;
    }
    std::vector<metaped::Worn> on, left;
    if (b.donor.empty()) { b.bad = 0; return; }  // nothing to check by
    const bool timed = perflog::on();  // perf_log: which part of the guard's look costs what
    double t0 = timed ? util::now() : 0;
    const bool read = piecesOn(me, &on);
    if (timed) perflog::add("wearlook: way back, reading the pieces", (util::now() - t0) * 1000.0);
    if (!read) { b.bad = 0; return; }  // unreadable now (loading)
    const uint64_t sig = outfitSig(on);
    if (sig == b.cleanSig) { b.bad = 0; return; }  // what they wore when last found clean: nothing changed
    if (timed) t0 = util::now();
    lookPieces(b, on, &left, true);
    if (timed) perflog::add("wearlook: way back, the look's pieces", (util::now() - t0) * 1000.0);
    if (!left.empty()) {  // a piece of the look on them: their wardrobe has the last word (read at most every 5 s)
        if (timed) t0 = util::now();
        const std::vector<uint32_t>& mine = wardrobeOf(w, false);
        if (timed) perflog::add("wearlook: way back, the wardrobe", (util::now() - t0) * 1000.0);
        if (b.wardrobeOk) {
            left.erase(std::remove_if(left.begin(), left.end(), [&mine](const metaped::Worn& x) { return has(mine, x.item); }), left.end());
        } else {
            // It couldn't be read: clothes are never taken off on a guess (asked again in 5 s); a head or body piece of the
            // look still is, as the wardrobe never holds those.
            left.erase(std::remove_if(left.begin(), left.end(), [](const metaped::Worn& x) { return !metaped::bodyPart(x.cat); }), left.end());
            if (left.empty()) { b.bad = 0; return; }  // not known to be clean: checked again next time
        }
    }
    if (left.empty()) {
        // nothing of the look on them: this is them now (a wardrobe change included), what the guard puts back. Never with
        // a piece it left alone: that one is the look's, and Restore would put it back on them.
        b.bad = 0;
        b.cleanSig = sig;
        if (failsafe::health(me, w) == 0) return;  // 0.12.0 (#149): no head or body is never kept as them (failsafe.cpp)
        std::vector<metaped::Worn> them = on;
        them.erase(std::remove_if(them.begin(), them.end(), [&b](const metaped::Worn& x) { return has(b.settled, x.item); }), them.end());
        if (!sameItems(them, b.self)) {
            b.self = them;
            b.selfDirty = true;
            if (now - b.selfSaved > kSelfSaveEvery) { b.selfDirty = false; b.selfSaved = now; save(); }
        }
        return;
    }
    if (++b.bad < 2) return;
    b.bad = 0;
    std::vector<uint32_t> items = itemsOf(left);
    std::sort(items.begin(), items.end());
    // The same pieces back soon after the last fix (within kSameWithin of it finishing) count toward leaving them alone; a
    // relapse much later (a save made in the look, loaded again) starts the count over and is fixed as usual.
    if (items == b.lastFixed && now - b.lastFixAt < kSameWithin) ++b.sameAgain;
    else b.lastFixed = items, b.sameAgain = 0;
    bool bodyIn = false;
    for (const metaped::Worn& x : left) bodyIn |= metaped::bodyPart(x.cat);
    // A head or body is only left alone when the fixes didn't hold even at the time (the lead's own record builds it): one
    // that came off and came back is fought, and the pause below caps what that costs.
    if (b.sameAgain >= kSameAgain && (!bodyIn || b.fixFailedInRow >= 2)) {  // straight back every time: the game's, not something to fight
        for (uint32_t i : items)
            if (!has(b.settled, i)) b.settled.push_back(i);
        if (b.settled.size() > 400) b.settled.erase(b.settled.begin(), b.settled.end() - 400);
        b.sameAgain = 0;
        b.lastFixed.clear();
        save();
        util::log("way back: the game put the same pieces of the look back on %s after %d fixes: left alone from now on (%s)", whoName(w),
                  kSameAgain, named(left).c_str());
        util::notify("The game keeps dressing %s in a look they wore: press Restore Original Character outside a mission or cutscene",
                     std::string(whoName(w)).c_str());
        return;
    }
    if (now - b.winStart > kGuardWindow) b.winStart = now, b.fixes = 0;
    if (++b.fixes > kGuardMost) {
        // Paused until you press Restore Original Character or Revert, or wear a look: kept in wear_look.ini, so a restart
        // doesn't start the same fixes over every session (#116: 15 fps in every session from a pause that didn't last).
        b.paused = true;
        save();
        util::log("way back: the game put the look's pieces back on %s %d times in %.0f minutes: paused (%s); until Restore Original Character",
                  whoName(w), b.fixes - 1, kGuardWindow / 60.0, named(left).c_str());
        util::notify("The game keeps dressing %s in a look they wore: press Restore Original Character outside a mission or cutscene",
                     std::string(whoName(w)).c_str());
        return;
    }
    const bool body = bodyIn;
    util::log("way back: pieces of the look they wore are on %s again: %s", whoName(w), named(left).c_str());
    jobs::post("Back to your own look", [w, me, body] {
        if (game::me() != me) return;
        const bool held = restoreLead(w, me, body, 2.0, "the guard");
        Back& g = g_back[w];
        g.lastFixAt = util::now();
        // a fix that didn't hold although the lead was built afresh: their record (or the game) builds it back. A build
        // that was refused (dead, no record) says nothing about that.
        if (held) g.fixFailedInRow = 0;
        else if (!g_rebuildRefused) ++g.fixFailedInRow;
    });
}

// UI fiber, every frame (cheap: a look at the character once a second while a look is worn).
void tick(double now) {
    load();
#ifdef SVI_LAB
    labSample(now);
#endif
    if (now < g_next) return;
    g_next = now + kEvery;
    const Ped me = game::me();
    const int w = who(me);
    if (me != g_lastMe) { g_lastMe = me; g_controlSince = now; g_offCheck[0] = g_offCheck[1] = true; }  // a new ped (a load, a switch): give the game a moment
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) g_offCheck[0] = g_offCheck[1] = true, g_offFrom = now;
    const bool timed = perflog::on();
    double t0 = timed ? util::now() : 0;
    for (int i = 0; i < 2; ++i) {  // 1.3.1: each lead's look: its hidden ped kept while it's worn (played or not), under you
        const bool wanted = g_st[i].on && g_st[i].model;
        if (g_hasAnchor[i] && (!wanted || g_st[i].model != g_anchorModel[i]) && !g_applying && !jobs::busy()) dropAnchor(i, "the look is off");
        if (wanted && !anchored(i, g_st[i].model) && !g_applying && !jobs::busy() && now - g_anchorTried[i] > 15.0 && game::exists(me) &&
            !CAM::IS_SCREEN_FADED_OUT()) {
            g_anchorTried[i] = now;
            const uint64_t model = g_st[i].model;
            const int look = g_st[i].look;
            jobs::post("Loading the face you wear", [i, model, look] {
                if (anchored(i, model)) return;
                std::vector<metaped::Worn> tmp;
                util::log("wear look: %s's look of 0x%016llX has no hidden ped holding its files (a load): one made", i ? "Jason" : "Lucia", (unsigned long long)model);
                hiddenPieces(model, look, &tmp, nullptr, i);
            });
        }
    }
    if (now - g_anchorMoved > 5.0) {
        g_anchorMoved = now;
        Vector3 pos = game::coords(me);
        pos.z -= 25.f;
        for (int i = 0; i < 2; ++i)
            // 1.3.9 (Nate: things around the map load slowly): only once you've gone somewhere. It was put there again every
            // 5 s with you standing still, and a ped put somewhere can have the game look at what's to be loaded around it.
            if (g_hasAnchor[i] && game::exists(g_anchor[i]) && game::dist(game::coords(g_anchor[i]), pos) > kAnchorFar) game::teleport(g_anchor[i], pos), ++g_anchorMoves;
    }
    if (session::on()) return;  // 1.4.1: ZexM's server dresses them: nothing goes back on by itself
    backTick(now);  // the way back: a lead who wears no look kept in their own
    if (timed) perflog::add("wearlook: the way back", (util::now() - t0) * 1000.0);
    if (w >= 0 && game::exists(me) && ENTITY::IS_ENTITY_DEAD(me)) {  // dead: the game's death flow has them; the look waits
        if (now - g_diedAt > 30.0) util::log("wear look: %s died: the look goes back on once they're back", whoName(w));
        g_diedAt = now;
        if (g_paused[w]) util::log("wear look: %s's look un-paused (a death)", whoName(w));
        g_paused[w] = false;
        g_winCount = 0;
        return;
    }
    if (w < 0 || !g_st[w].on || !g_keep || g_paused[w] || g_applying || jobs::busy()) return;
    if (outside::settled(w)) return;  // 1.3.9: another mod turned them back twice: left till something is picked
    if (outside::waiting(w)) return;  // 1.3.9: another mod is at work on them: the look goes back on once it's done
    if (now - g_controlSince < kAfterControl || now - g_lastApply < kAgainAfter) return;
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    if (timed) t0 = util::now();
    const bool shown = showing(w, me);
    if (timed) perflog::add("wearlook: is the look on", (util::now() - t0) * 1000.0);
    if (shown) {
        if (!g_offCheck[w] && now - g_offSaving >= 25.0 && weatherfix::missionNow() != 1) wardrobe::sharpTick(me, now);  // 1.4.1
        // 1.4.1: gone while you play (not while the game writes a save or had the screen): it stays off
        if (!g_passing[w].empty() && !g_offCheck[w] && now - g_passRead[w] >= 3.0 && now - g_offSaving >= 25.0 && weatherfix::missionNow() != 1) {
            g_passRead[w] = now;
            std::vector<metaped::Worn> on;
            if (piecesOn(me, &on) && !on.empty()) passedOff(w, on);
        }
        if (g_custom[w].off.empty()) { g_offOn[w].clear(), g_offCheck[w] = false; return; }
        if (g_offCheck[w] ? now - g_offFrom < kAgainAfter || weatherfix::missionNow() == 1 : now - g_offRead[w] < 3.0 || now - g_offSaving < 25.0) return;
        g_offRead[w] = now;
        std::vector<metaped::Worn> on;
        const std::vector<uint32_t> back = offButOn(w, me, &on);
        const bool check = g_offCheck[w];
        g_offCheck[w] = false;
        if (!check) { g_offOn[w] = back; return; }  // in play: on purpose
        if (std::all_of(back.begin(), back.end(), [w](uint32_t it) { return has(g_offOn[w], it); })) return;
        jobs::post("Checking your character", [me, w] {
            bool cover = false;
            if (game::me() == me && stayOff(me, "the game had the screen", &cover) && cover) bake(me);
        });
        return;
    }
    g_offCheck[w] = false;  // the look goes on again: it leaves them off itself
    if (g_watching[w]) {
        sayWhatWent(w, me);  // 0.13.1: what the game put back, for the log
        // 0.14.0: every time, one line: how long it stayed on, whether its head went, and what was going on
        const double lasted = now - g_landedAt[w];
        g_lasted[w].push_back(lasted);
        if (g_lasted[w].size() > 8) g_lasted[w].erase(g_lasted[w].begin());
        std::vector<metaped::Component> cur;
        const bool read = ids(me, &cur);
        const bool headOn = read && std::any_of(cur.begin(), cur.end(), [w](const metaped::Component& c) { return c.def == g_expectHead[w]; });
        util::log("wear look: %s's look found off %.1f s after it went on (%s; mission %d, screen faded %d, in a vehicle %d)", whoName(w), lasted,
                  !g_expectHead[w] ? "it has no head of its own" : !read ? "can't read them now" : headOn ? "its head still on" : "its head gone",
                  weatherfix::missionNow(), CAM::IS_SCREEN_FADED_OUT() ? 1 : 0, PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) ? 1 : 0);
    }
    // The game dressed them again (or the look was never put on this session): put it back.
    if (now - g_winStart > 60.0) g_winStart = now, g_winCount = 0;
    if (now - g_diedAt < 60.0) g_winCount = 0;  // the respawn's redressing isn't the game fighting the look
    if (++g_winCount > kMostPerMinute) {
        g_paused[w] = true;
        std::string lasted;
        for (double s : g_lasted[w]) lasted += util::fmt(" %.1f", s);
        util::log("wear look: the game put %s's own look back %d times in a minute: paused (it stayed on%s s the last times)", whoName(w), g_winCount - 1,
                  lasted.empty() ? " ?" : lasted.c_str());
        util::notify("Wear Their Look paused: the game keeps dressing %s itself (a mission outfit?). Wear Again in Model Changer > Wear Their Look",
                     std::string(whoName(w)).c_str());
        return;
    }
    const bool first = !g_watching[w];
    jobs::post("Putting the look back", [w, me, first] {
        if (game::me() != me) return;
        apply(w, me, !first);
    });
}

// Wear Again: the watcher un-paused and the look put on now.
void again() {
    load();
    const int w = who(game::me());
    if (w < 0 || !g_st[w].on) return util::notify("%s", "Wear a character's look first (Model Changer > Choose a Model)");
    g_paused[w] = false, outside::picked(w);
    g_winCount = 0;
    jobs::post("Putting the look back", [w] { apply(w, game::me(), false); ui::refresh(); });
}

// The restore failsafe (failsafe.cpp, 0.12.0): is a look on p; the looks stood down while it restores a lead; and what it
// restored kept as them, so the guard never puts back a look without a head or body.
int lookLeft(const Ped& p) {
    load();
    const int w = who(p);
    if (w < 0) return -1;
    if (g_st[w].on) return 1;
    std::vector<metaped::Worn> left;
    return leftOver(w, p, &left, false, true) > 0 ? 1 : 0;
}
void setGuardHold(bool (*hold)()) { g_guardHold = hold; }
void standDown(int only) {  // only (2.0.0 beta 9): that lead. Restoring Jason took Lucia's look off too, and she was built afresh at the next switch (log, 27 Dec 17:29:13 and 17:32:37)
    load();
    for (int i = 0; i < 2; ++i) {
        if (only >= 0 && i != only) continue;
        if (g_st[i].on) util::log("way back: %s's saved look (%s) switched off by the restore failsafe", whoName(i), modelLabel(g_st[i].model).c_str());
        g_st[i].on = false;
        g_paused[i] = false;
        g_expect[i].clear();
        g_watching[i] = false;
        Back& b = g_back[i];
        b.paused = false;
        b.fixes = b.bad = b.sameAgain = b.fixFailedInRow = 0;
        b.lastFixed.clear();
        b.cleanSig = 0;
        b.learning = false;
    }
    save();
}
// 0.13.1: the failsafe's automatic repair stands the looks down (standDown) and asks for them back after: the look you
// chose is kept, on a lead whose head and body are whole again.
int onMask() {
    load();
    return (g_st[0].on ? 1 : 0) | (g_st[1].on ? 2 : 0);
}
void resume(int mask) {
    load();
    bool any = false;
    for (int i = 0; i < 2; ++i) {
        if (!(mask & (1 << i)) || g_st[i].on || !g_st[i].model) continue;
        g_st[i].on = true;
        g_paused[i] = false;
        any = true;
        util::log("wear look: %s's look (%s) on again after the repair: it goes back on in a moment", whoName(i), modelLabel(g_st[i].model).c_str());
    }
    if (!any) return;
    g_winCount = 0;
    save();
}
void adopt(int w, const std::vector<metaped::Worn>& pieces) {
    load();
    if (w < 0 || w > 1 || pieces.empty()) return;
    Back& b = g_back[w];
    b.settled.clear();  // what the guard left alone was about a look that's gone now
    b.before = b.self = pieces;
    b.restored = true;
    b.selfDirty = false;
    b.selfSaved = util::now();
    b.cleanSig = 0;
    b.chosen.clear();
    save();
    util::log("way back: %s's clean look is the restore failsafe's now (%zu pieces)", whoName(w), pieces.size());
}

// 0.13.1: the Wardrobe on a lead in a look (wardrobe.cpp: wearOnPed / takeOffPed / Take Off Everything, worker fiber).
// A piece put on or taken off is a change to the look, kept and put back with it. Not while the look itself goes on.
void pieceOn(const Ped& p, const metaped::Worn& x) {
    load();
    const int w = who(p);
    if (w >= 0 && !g_st[w].on && !g_applying) return choseThese(p, {x});  // no look on: theirs now, whoever's look had it too
    if (w < 0 || !g_st[w].on || g_applying || !x.item) return;
    Custom& c = g_custom[w];
    c.off.erase(std::remove(c.off.begin(), c.off.end(), x.item), c.off.end());
    c.off.erase(std::remove(c.off.begin(), c.off.end(), uint32_t(x.key.lo)), c.off.end());
    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }), c.add.end());
    c.add.push_back(x);
    g_passing[w].erase(std::remove_if(g_passing[w].begin(), g_passing[w].end(), [&x](uint32_t it) { return it == x.item || it == uint32_t(x.key.lo); }), g_passing[w].end());
    ++g_changes;
    pruneCustom(w, p);
    save();
    util::log("wear look: %s: %08X put on over %s's look (kept with it: %zu on, %zu off)", whoName(w), x.item, modelLabel(g_st[w].model).c_str(), c.add.size(), c.off.size());
}
// SolaceVI 1.3.1: the game's own wardrobe dressed the lead in a whole outfit over their look: of the
// clothes kept with the look, only `clothes` stay (the rest would come back on the next build).
void keepOnly(const Ped& p, const std::vector<uint32_t>& clothes) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on) return;
    Custom& c = g_custom[w];
    const size_t had = c.add.size();
    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [&clothes](const metaped::Worn& y) {
                    return wardrobe::clothing(y.item, y.cat) && std::find(clothes.begin(), clothes.end(), y.item) == clothes.end();
                }), c.add.end());
    save();
    util::log("wear look: %s: %zu kept clothes dropped for the wardrobe's outfit (%zu kept with the look now)", whoName(w), had - c.add.size(), c.add.size());
}
void pieceOff(const Ped& p, uint32_t item) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on || g_applying || !item) return;
    Custom& c = g_custom[w];
    const size_t had = c.add.size();
    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [item](const metaped::Worn& y) { return y.item == item || uint32_t(y.key.lo) == item; }), c.add.end());
    // 1.3.9 (Nate: "my tattoo keep reappeariong when i remove and save it"): a save going on keeps everything worn with the
    // look (keepWorn), the look's own tattoo too; taken off after that it only left that list, and the look brought it back
    // the next time it went on. So it's off the look as well, whichever list it was in.
    (void)had;
    if (!has(c.off, item)) c.off.push_back(item);
    ++g_changes;
    save();
    util::log("wear look: %s: %08X taken off %s's look (kept with it: %zu on, %zu off)", whoName(w), item, modelLabel(g_st[w].model).c_str(), c.add.size(), c.off.size());
}
// 1.3.9 (Nate's log, 24 Dec 03:41 UTC: hair picked, and the hat, glasses, shoes and jewellery of the person he had cloned were
// back on over his own outfit): the look's own clothes that weren't worn just now are off it, however they came off (by
// another mod, by the game, under a piece put on). So the look going on again never brings any of them back.
void clothesGone(int w, const std::vector<metaped::Worn>& was, const std::vector<uint32_t>& looks) {
    Custom& c = g_custom[w];
    std::string list;
    for (uint32_t it : looks) {
        auto same = [it](const metaped::Worn& x) { return x.item == it || uint32_t(x.key.lo) == it; };
        if (std::any_of(was.begin(), was.end(), same) || std::any_of(c.add.begin(), c.add.end(), same) || has(c.off, it)) continue;
        // 1.4.1: nor with one that's only on for now in its place: once that's over the look has its own again, and nobody is bare
        if (const auto its = g_seenLooks.find({g_st[w].model, g_st[w].look}); its != g_seenLooks.end()) {
            const auto x = std::find_if(its->second.begin(), its->second.end(), same);
            if (x != its->second.end() && placeHeld(w, was, *x)) continue;
        }
        c.off.push_back(it);
        list += util::fmt(" %08X", it);
    }
    if (!list.empty()) util::log("wear look: %s: clothes of the look that aren't worn any more, kept off it:%s", whoName(w), list.c_str());
}
// 0.13.1, worker fiber: a clothes change on the lead's look was just made (wardrobe.cpp): the look built again as a whole.
// False when the build didn't hold: the look is back as the game makes it, the clothes dropped, and it says so.
// 1.3.9: what a build filled in from the outfit the game keeps for them and that wasn't on just before (never the body, hair
// or a colour) comes off again. rebuildKeeping did this; a hair pick or a garment taken off builds without it, and that way a
// tattoo taken off was back after the next hair pick.
int fillInsOff(int w, const Ped& p, const std::vector<metaped::Worn>& was, const std::vector<uint32_t>& bought) {
    std::vector<metaped::Worn> now;
    if (!game::exists(p) || !piecesOn(p, &now)) return 0;
    int n = 0;
    std::string list;
    for (const metaped::Worn& x : now) {
        if (!x.item || has(bought, x.item) || !(notThePerson(x) || wardrobe::overBody(now, x)) || std::any_of(was.begin(), was.end(), [&x](const metaped::Worn& y) { return y.item == x.item || uint32_t(y.key.lo) == x.item; })) continue;
        if (metaped::removeItem(p, x.item, nullptr)) ++n, list += util::fmt(" %08X", x.item);
    }
    if (n) util::log("wear look: %s: %d pieces that weren't on before the build taken off again:%s", whoName(w), n, list.c_str());
    return n;
}
bool bake(const Ped& p) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on || g_applying) return true;
    g_applying = true;
    ++g_changes;
    std::string why;
    const uint64_t object = metaped::pedObject(p);
    for (int i = 0; i < 3; ++i) WAIT(0);  // 1.3.9: what was just taken off still shows for a frame or two
    std::vector<metaped::Worn> was;  // what they wear now, the change made: what they should wear after this too
    const bool read = piecesOn(p, &was) && !was.empty();
    if (read) passedOff(w, was);  // 1.4.1
    std::vector<metaped::Worn> passing = read ? passingOf(w, was) : std::vector<metaped::Worn>{};
    wardrobe::keyAll(p, &passing);
    if (read)
        if (const auto o = g_ownLooks.find(lookKey(g_st[w].model, g_st[w].look)); o != g_ownLooks.end() && o->second.read) clothesGone(w, was, o->second.clothes);
    const wardrobe::Listed listed = wardrobe::listedNow(w);
    const bool ok = bakeInner(w, p, &why);
    if (ok) sharedOff(w, p);
    // 1.4.2 (Nate's log, 26 Dec 17:54:15: a tattoo bought while the look was being built, taken off at the end of it as a fill-in)
    std::vector<uint32_t> bought;
    if (read && game::exists(p) && metaped::pedObject(p) == object)
        for (uint32_t it : wardrobe::meanwhile(p, was, listed).picked)
            if (wardrobe::isTattoo(it)) bought.push_back(it);
    if (!bought.empty()) {
        std::string list;
        for (uint32_t it : bought) list += util::fmt(" %08X", it);
        util::log("wear look: %s: bought in the game while the look was built, so it stays:%s", whoName(w), list.c_str());
    }
    if (ok && read) fillInsOff(w, p, was, bought);
    tattoosKept(p, bought, {});
    if (ok) wardrobe::fullDetail(p, "after the build");  // 1.4.1
    if (!ok && (!game::exists(p) || metaped::pedObject(p) != object)) {  // 1.3.9: nothing to save there: another ped by now
        util::log("wear look: %s: built again by something else in the middle of it (%s): left to it", whoName(w), why.c_str());
        g_lastApply = util::now();
        g_applying = false;
        return false;
    }
    if (!ok) {
        // SolaceVI 1.3.1 (Nate, a Camila Fuentes outfit over Valentina's face: "it literally worked"): the
        // clothes are never dropped and nothing is said. The look goes on again with every change, piece by piece.
        util::log("wear look: %s: the look wouldn't build with that change as a whole (%s): the clothes stay on, piece by piece", whoName(w), why.c_str());
        const State st = g_st[w];
        std::string wf;
        lookCall(w, p, st, &wf);  // 1.3.9: not a second with a piece another mod turns them back for
        if (std::vector<metaped::Worn> back; read && piecesOn(p, &back)) {  // 1.3.9: of the clothes the look brought, only those worn before stay
            std::vector<uint32_t> clothes;
            for (const metaped::Worn& x : back)
                if (x.item && notThePerson(x)) clothes.push_back(x.item);
            clothesGone(w, was, clothes);
        }
        std::vector<metaped::Worn> all = g_custom[w].add;  // 1.4.1: and those that are only on for now, on again as they were
        for (const metaped::Worn& x : passing) {
            all.erase(std::remove_if(all.begin(), all.end(), [&](const metaped::Worn& y) { return !hasItem(was, y.item) && !hasItem(was, uint32_t(y.key.lo)) && y.cat == x.cat; }), all.end());
            all.push_back(x);
        }
        std::vector<uint32_t> off = g_custom[w].off;
        off.erase(std::remove_if(off.begin(), off.end(), [&passing](uint32_t it) { return hasItem(passing, it); }), off.end());
        wardrobe::dressOverLook(p, all, off);
        if (read) fillInsOff(w, p, was, bought);
        save();
    }
    g_lastApply = util::now();
    g_applying = false;
    return ok;
}
// 1.3.9, for the log's speed lines: the hidden peds kept, and how often one was moved along
int changes() { return g_changes; }
double landedAt() { return std::max(g_landedAt[0], g_landedAt[1]); }  // when a look last went on
int hiddenKept(int* moves) {
    if (moves) *moves = g_anchorMoves;
    return int(g_hasAnchor[0]) + int(g_hasAnchor[1]);
}
// 0.13.1: lead p wears a look of Wear Their Look; and whether the look is being put on now (its own dressing runs).
bool lookOn(const Ped& p) {
    load();
    const int w = who(p);
    return w >= 0 && g_st[w].on;
}
bool shown(const Ped& p) {  // beta 25: and it's really on them, not only meant to be
    load();
    const int w = who(p);
    return w >= 0 && g_st[w].on && showing(w, p);
}
bool applying() { return g_applying; }
// 0.14.0: the failsafe, before it builds lead w afresh: their own head and body written back first (ownRecordBack)
void recordBack(int w) {
    load();
    const Ped me = game::me();
    if (g_record[w] && who(me) == w) ownRecordBack(w, me);
}
bool recordHolds(const Ped& p) {
    load();
    const int w = who(p);
    return w >= 0 && g_record[w];
}
bool customized() {
    load();
    const int w = who(game::me());
    return w >= 0 && g_st[w].on && (!g_custom[w].add.empty() || !g_custom[w].off.empty());
}
// Put Clothes Back on a lead in a look: your changes dropped, the look put on again as the game makes it.
void resetLook() {
    load();
    const int w = who(game::me());
    if (w < 0 || !g_st[w].on) return;
    g_custom[w] = Custom{};
    save();
    util::log("wear look: %s's changes to %s's look dropped", whoName(w), modelLabel(g_st[w].model).c_str());
    g_paused[w] = false;
    g_winCount = 0;
    jobs::post("Putting the look back", [w] {
        if (apply(w, game::me(), true))
            util::notify("%s is back in %s's look as it was", std::string(whoName(w)).c_str(), modelLabel(g_st[w].model).c_str());
        ui::refresh();
    });
}

// The simulator: forget what was loaded (a new session).
void testReset() { fornow::of(0) = fornow::of(1) = fornow::Marks{}, g_file[0] = g_file[1] = Custom{}, g_passing[0].clear(), g_passing[1].clear(), g_passRead[0] = g_passRead[1] = -1e9, g_offOn[0].clear(), g_offOn[1].clear(), g_offCheck[0] = g_offCheck[1] = false, g_offRead[0] = g_offRead[1] = g_offFrom = g_offSaving = -1e9; g_seenLooks.clear(); g_seenHeads.clear(); g_instead[0].clear(), g_instead[1].clear(), g_selfSaid[0] = g_selfSaid[1] = false; g_hasAnchor[0] = g_hasAnchor[1] = false; g_ownLooks.clear(); g_anchorTried[0] = g_anchorTried[1] = -1e9; g_custom[0] = g_custom[1] = Custom{}; for (Back& b : g_back) b = Back{}; g_loaded = false; g_st[0] = g_st[1] = State{}; g_expect[0].clear(); g_expect[1].clear(); g_expectHead[0] = g_expectHead[1] = 0; g_learned.clear(); g_lasted[0].clear(); g_lasted[1].clear(); g_watching[0] = g_watching[1] = false; g_paused[0] = g_paused[1] = false; }
// SolaceVI (vendored change, 1.1.0): Face & Body Swap reads a model's pieces off a hidden ped, puts a look
// on quietly (no Match Body, no notices: the caller says what happened) and records its own changes over it.
bool piecesOfModel(uint64_t model, int look, std::vector<metaped::Worn>* out, std::function<void(const Ped&)> also) { return hiddenPieces(model, look, out, &also); }
void selfBefore(const Ped& p, const std::vector<metaped::Worn>& self) {
    load();
    const int w = who(p);
    if (w < 0 || g_st[w].on || self.empty()) return;
    Back& b = g_back[w];
    std::vector<metaped::Worn> left;
    lookPieces(b, self, &left, false);
    if (std::any_of(left.begin(), left.end(), [](const metaped::Worn& x) { return metaped::buildPart(x.cat); })) return;  // a head or body of the last look: not them
    b.before = self;
    b.restored = false;
    b.chosen.clear();
    g_selfSaid[w] = true;
    save();
}
void selfKept(const Ped& p) {  // it's known already, and what's on now isn't them
    load();
    if (const int w = who(p); w >= 0 && !g_st[w].on && !g_back[w].before.empty()) g_selfSaid[w] = true;
}
uint32_t headBefore(const Ped& p) {
    load();
    const int w = who(p);
    if (w >= 0)
        for (const metaped::Worn& x : g_back[w].before)
            if (isHeadCat(x.cat)) return x.item;
    return 0;
}
bool putOnAgain() {
    load();
    const Ped me = game::me();
    const int w = who(me);
    if (w < 0 || !g_st[w].on) return false;
    g_paused[w] = false, g_winCount = 0, g_watching[w] = false;  // nothing they wear now was picked by anyone
    return apply(w, me, true);
}
int wearQuiet(uint64_t model, int index, std::string* why) {
    load();
    failsafe::beforeChange("Face & Body Swap");
    const Ped me = game::me();
    const int w = who(me);
    if (w < 0) { if (why) *why = "you aren't Jason or Lucia right now"; return 0; }
    std::string lw;
    const int n = looks::countOf(me, model, &lw);
    if (n <= 0) { if (why) *why = n < 0 ? lw : "they have no look of their own in the game's outfit data"; return 0; }
    if (!g_st[w].on && g_selfSaid[w]) g_selfSaid[w] = false;  // 1.3.9: said by the swap (selfBefore): what's on now can be someone else already
    else if (!g_st[w].on) {  // what they wear now, for the way back (as start does)
        std::vector<metaped::Worn> now, left;
        if (piecesOn(me, &now) && (g_back[w].donor.empty() || leftOver(w, me, &left, true) == 0)) {
            g_back[w].before = now;
            g_back[w].restored = false;
            g_back[w].chosen.clear();
        }
    }
    const State before = g_st[w];
    const Custom kept = g_custom[w];
    g_st[w] = {model, std::max(0, std::min(index, n - 1)), true};
    g_custom[w] = Custom{};
    g_paused[w] = false;
    g_winCount = 0;
    if (!apply(w, me, true)) {
        g_st[w] = before;
        g_custom[w] = kept;
        if (why) *why = "the game didn't put the look on";
        return 0;
    }
    g_back[w].settled.clear();
    g_back[w].lastFixed.clear();
    g_back[w].sameAgain = 0;
    g_back[w].cleanSig = 0;
    save();
    return 1;
}
// 1.3.9 (Nate: "when spawning a saved ped or outfit it seems to respawn peds a few times"): from the look on them straight
// to another one, as Wear Their Look goes from look to look, with no way back to themselves in between (a fresh build of
// Jason or Lucia, dressed in their own clothes, that nobody asked to see). Worker. False: it isn't on; the caller takes the
// last look off first, as before.
bool wearStraight(uint64_t model, int index, std::string* why) {
    load();
    const Ped me = game::me();
    const int w = who(me);
    if (w < 0 || !g_st[w].on) return false;
    const State last = g_st[w];
    if (wearQuiet(model, index, why) != 1) return false;
    const auto now = g_ownLooks.find(lookKey(g_st[w].model, g_st[w].look)), was = g_ownLooks.find(lookKey(last.model, last.look));
    const Ped p = game::me();
    bool head = false;
    if (now != g_ownLooks.end() && now->second.read) {
        for (int i = 0; i < 20 && !head; ++i) {
            ownOn(p, now->second, &head);
            if (!head) WAIT(50);
        }
        if (!head) {
            if (why) *why = "its head didn't show over the last look";
            return false;
        }
        // what only the last person had (a beard, a brow piece) in a place this one fills with nothing of theirs
        int gone = 0;
        std::vector<metaped::Worn> on;
        if (was != g_ownLooks.end() && was->second.read && piecesOn(p, &on))
            for (const metaped::Worn& x : on)
                if (x.item && has(was->second.items, x.item) && !has(now->second.items, x.item) && !metaped::buildPart(x.cat) && metaped::removeItem(p, x.item, nullptr)) ++gone;
        if (gone) util::log("wear look: %s: %d pieces of the last look's person taken off", whoName(w), gone);
    }
    util::log("wear look: %s straight from %s's look %d to %s's look %d", whoName(w), modelLabel(last.model).c_str(), last.look, modelLabel(model).c_str(), g_st[w].look);
    return true;
}
int eachLook(uint64_t model, int from, int count, const std::function<bool(int, const Ped&, const std::vector<metaped::Worn>&)>& seen, std::string* why) {
    Ped h;
    if (!makeHidden(model, &h)) return -1;
    auto landed = [&h] { for (int i = 0; i < 40 && game::exists(h) && !vh::invoke<BOOL>(0x273014C35F437051ull, h); ++i) WAIT(50); };
    std::vector<metaped::Worn> now, again;
    for (int i = 0; i < 40 && !piecesOn(h, &now); ++i) WAIT(50);
    int next = from;
    if (count <= 0) {  // no looks of their own: the one the game makes them in
        landed();
        if (piecesOn(h, &now)) seen(0, h, now), next = 1;
    }
    for (; next < count && game::exists(h);) {
        piecesOn(h, &now);
        const std::vector<uint32_t> before = itemsOf(now);
        std::string no;
        const looks::Result r = looks::wear(h, next, &no);
        if (r == looks::Result::Faulted) { if (why) *why = no; next = -2; break; }
        if (r != looks::Result::Done) {
            util::log("wear look: look %d of 0x%016llX didn't go on the hidden ped: %s", next, (unsigned long long)model, no.c_str());
            if (!game::exists(h)) break;
            now.clear();
        } else {
            ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
            for (const double until = util::now() + 0.75; itemsOf(now) == before && util::now() < until;) { WAIT(0); piecesOn(h, &now); }
            landed();
            for (int i = 0; i < 10; ++i) {  // all of it: the same twice in a row
                again = now;
                WAIT(33);
                if (piecesOn(h, &now) && itemsOf(now) == itemsOf(again)) break;
            }
            if (!game::exists(h)) break;
        }
        const bool more = seen(next, h, now);
        ++next;
        if (!more) break;
    }
    if (game::exists(h)) {
        landed();  // deleted only once its build has landed, as in hiddenPieces
        WAIT(100);
        Ped gone = h;
        game::deleteEntity(gone);
    }
    return next;
}
int readLooks(uint64_t model, const std::vector<int>& looks, const std::function<bool(int, const std::vector<metaped::Worn>&)>& done, int keep, uint32_t head) { return lookThrough(model, looks, done, keep, head); }
bool brings(const Ped& p, uint32_t item) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on || has(g_custom[w].off, item)) return false;
    const auto o = g_ownLooks.find(lookKey(g_st[w].model, g_st[w].look));
    return (o != g_ownLooks.end() && (has(o->second.items, item) || has(o->second.clothes, item))) || lookHas(g_st[w].model, g_st[w].look, item);
}
bool leftOver(const Ped& p, const metaped::Worn& x) { load(); return leftOverPart(who(p), x); }
bool tookOff(const Ped& p, uint32_t item) { load(); const int w = who(p); return w >= 0 && g_st[w].on && has(g_custom[w].off, item); }
// 1.4.1: the key a piece kept with p's look was put on by (a worn piece's own record often holds none)
bool keptKey(const Ped& p, uint32_t item, metaped::PieceKey* k) {
    load();
    const int w = who(p);
    if (w < 0 || !item || !g_st[w].on) return false;
    for (const metaped::Worn& x : g_custom[w].add)
        if ((x.item == item || uint32_t(x.key.lo) == item) && x.keyAt >= 0 && uint32_t(x.key.lo) == item) return *k = x.key, true;
    return false;
}
bool lookHas(uint64_t model, int look, uint32_t item) {
    const auto it = g_seenLooks.find({model, look});
    return it != g_seenLooks.end() && std::any_of(it->second.begin(), it->second.end(), [item](const metaped::Worn& x) { return x.item == item; });
}
// SolaceVI 1.3.1 (Nate's logs, 20:19 to 22:17): Lucia took clothes over Mandy's look only when she had
// been built by the game with Mandy's look already the outfit it keeps for her (loaded from a save that held it); put on
// in a session, over her own build, the look showed and every piece after it was refused. So, worker: the lead built
// afresh from their story record with the look written as the outfits the game keeps for them (the build a load does),
// its hidden ped holding its files; the look put on again if the build didn't bring it. True when they're in the look.
bool rebuildInLook(std::string* why) {
    load();
    const Ped me = game::me();
    const int w = who(me);
    if (w < 0 || !g_st[w].on) { if (why) *why = "no look of Wear Their Look on"; return false; }
    if (weatherfix::missionNow() == 1) { if (why) *why = "a mission runs"; return false; }
    const State st = g_st[w];
    const uint32_t lead = w == 1 ? kJason : kLucia;
    const double t0 = util::now();
    g_applying = true;
    if (!anchored(w, st.model)) {
        std::vector<metaped::Worn> tmp;
        hiddenPieces(st.model, st.look, &tmp, nullptr, w);
    }
    std::string kw;
    const bool kept = wardrobe::keepInSave(me, lead, &kw);
    const bool built = kept && game::rebuildStoryCharacter(lead);
    Ped p = game::me();
    for (int i = 0; i < 40 && !(game::exists(p) && vh::invoke<BOOL>(0x273014C35F437051ull, p)); ++i) { WAIT(50); p = game::me(); }
    const OwnLook& o = ownLook(w, st);
    bool head = false;
    int n = o.read ? ownOn(p, o, &head) : -1;
    if (built && o.read && (!head || n < std::max(3, int(o.items.size()) - 2))) {
        std::string wf;
        lookCall(w, p, st, &wf);
        for (int i = 0; i < 20; ++i) { WAIT(50); n = ownOn(p, o, &head); if (head) break; }
        wardrobe::keepInSave(p, lead);
    }
    g_lastApply = util::now();
    g_applying = false;
    util::log("wear look: %s built afresh with %s's look as the outfit the game keeps for them (as a load does): written %s, built %s, the look's head %s, %d of its pieces on (%.2f s)",
              whoName(w), modelLabel(st.model).c_str(), kept ? "ok" : kw.c_str(), built ? "ok" : "FAILED", head ? "on" : "NOT on", n, util::now() - t0);
    if (!built && why) *why = kept ? "the game didn't build them afresh" : kw;
    return built && head;
}
// 1.3.9: all of these are worn over the look now: kept with it, so its next time on (a load, a build that fails) has them.
void keepWorn(const Ped& p, const std::vector<metaped::Worn>& on) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on) return;
    ++g_changes;
    Custom& c = g_custom[w];
    for (const metaped::Worn& x : on) {
        if (!x.item || std::any_of(g_instead[w].begin(), g_instead[w].end(), [&x](const outside::Instead& i) { return i.item == x.item; })) continue;
        c.off.erase(std::remove(c.off.begin(), c.off.end(), x.item), c.off.end());
        if (std::none_of(c.add.begin(), c.add.end(), [&x](const metaped::Worn& y) { return y.item == x.item || (y.key.lo && uint32_t(y.key.lo) == x.item); })) c.add.push_back(x);
        g_passing[w].erase(std::remove(g_passing[w].begin(), g_passing[w].end(), x.item), g_passing[w].end());
    }
    save();
}
// 1.4.1: what's on only for now (see g_passing), as items; noted, just before all of what they wear is written as the outfit the
// game holds; and saved as an outfit or a character by you, so kept with the look like a piece put on with this menu.
std::vector<uint32_t> passingNow(const Ped& p) {
    load();
    const int w = who(p);
    std::vector<metaped::Worn> on;
    if (w < 0 || !g_st[w].on || !piecesOn(p, &on)) return {};
    return itemsOf(passingOf(w, on));
}
void notePassing(const Ped& p) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on || g_applying || !showing(w, p)) return;
    std::string list;
    for (uint32_t it : passingNow(p))
        if (!has(g_passing[w], it)) g_passing[w].push_back(it), list += util::fmt(" %08X", it);
    if (list.empty()) return;
    save();
    util::log("wear look: %s: on, but not put on with this menu and not saved, so only for now:%s", whoName(w), list.c_str());
}
void savedNow(const Ped& p) {
    load();
    const int w = who(p);
    std::vector<metaped::Worn> on;
    if (w < 0 || !g_st[w].on || g_applying || !piecesOn(p, &on)) return;
    std::vector<metaped::Worn> now = passingOf(w, on);
    wardrobe::keyAll(p, &now);
    now.erase(std::remove_if(now.begin(), now.end(), [](const metaped::Worn& x) { return x.keyAt < 0; }), now.end());  // no way to put it back
    if (now.empty()) return;
    keepWorn(p, now);
    std::string list;
    for (const metaped::Worn& x : now) list += util::fmt(" %08X", x.item);
    util::log("wear look: %s: saved by you, so kept with the look from now on:%s", whoName(w), list.c_str());
}
void writeAgain() { load(); save(); }
void afterSave() { g_offSaving = -1e9; }
void beforeSave(const Ped& p) {  // 1.3.9: a save of the game's is let go
    const int w = who(p);
    std::vector<metaped::Worn> on;
    if (w >= 0 && g_st[w].on && !g_passing[w].empty() && piecesOn(p, &on) && !on.empty()) passedOff(w, on);  // 1.4.1
    if (w >= 0 && g_st[w].on) g_offOn[w] = offButOn(w, p, &on), g_offSaving = util::now();
}
bool looksOwn(const Ped& p, uint32_t item) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on) return false;
    if (lookHas(g_st[w].model, g_st[w].look, item)) return true;
    const auto o = g_ownLooks.find(lookKey(g_st[w].model, g_st[w].look));
    return o == g_ownLooks.end() || !o->second.read || has(o->second.items, item) || has(o->second.clothes, item);  // not known: taken for one
}
void pickedAgain(const Ped& p, const std::vector<uint32_t>& items) {
    const int w = who(p);
    if (w < 0 || !g_st[w].on) return;
    std::vector<uint32_t>& off = g_custom[w].off;
    const size_t had = off.size();
    off.erase(std::remove_if(off.begin(), off.end(), [&items](uint32_t it) { return has(items, it); }), off.end());
    if (off.size() != had) save();
}
// 1.4.2 (Nate, 26 Dec: "tattoos are still not saving"): a tattoo bought in the game stays with the look like one put on with this
// menu, so the next build has it. Not counted as a change of yours (changes()): the check after a save still has the rest to see to.
bool keptWith(const Ped& p, uint32_t item) {
    load();
    const int w = who(p);
    return w >= 0 && g_st[w].on && hasItem(g_custom[w].add, item);
}
void tattoosKept(const Ped& p, const std::vector<uint32_t>& on, const std::vector<uint32_t>& off) {
    load();
    const int w = who(p);
    std::vector<metaped::Worn> now, keep;
    if (w < 0 || !g_st[w].on || (on.empty() && off.empty()) || !piecesOn(p, &now)) return;
    for (const metaped::Worn& x : now)
        if (x.item && has(on, x.item) && !hasItem(g_custom[w].add, x.item)) keep.push_back(x);
    wardrobe::keyAll(p, &keep);
    Custom& c = g_custom[w];
    std::string list;
    for (const metaped::Worn& x : keep) {
        c.off.erase(std::remove(c.off.begin(), c.off.end(), x.item), c.off.end());
        c.add.push_back(x), list += util::fmt(" %08X%s", x.item, x.keyAt < 0 ? "(no key)" : "");
    }
    for (uint32_t it : off) {
        const size_t had = c.add.size();
        c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [it](const metaped::Worn& y) { return y.item == it || uint32_t(y.key.lo) == it; }), c.add.end());
        if (c.add.size() != had || !has(c.off, it)) list += util::fmt(" -%08X", it);
        if (!has(c.off, it)) c.off.push_back(it);
    }
    if (list.empty()) return;
    save();
    util::log("wear look: %s: tattoos of the game's own parlor kept with the look (- taken off there):%s (%zu on, %zu off)", whoName(w), list.c_str(), c.add.size(), c.off.size());
}
int stayOff(const Ped& p, const char* when, bool* cover) {
    const int w = who(p);
    if (cover) *cover = false;
    if (w < 0 || !g_st[w].on || g_applying || !game::exists(p)) return 0;
    std::vector<metaped::Worn> on;
    const std::vector<uint32_t> back = offButOn(w, p, &on);
    int n = 0;
    std::string list;
    for (const metaped::Worn& x : on) {
        if (!x.item || !has(back, x.item) || has(g_offOn[w], x.item) || hasItem(g_custom[w].add, x.item) || !(notThePerson(x) || wardrobe::overBody(on, x))) continue;
        if (!metaped::removeItem(p, x.item, nullptr)) continue;
        ++n, list += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
        if (cover && metaped::covers(x.cat)) *cover = true;
    }
    if (n) util::log("wear look: %s: %d pieces you had taken off were on again after %s: off again:%s", whoName(w), n, when, list.c_str());
    return n;
}
void setChanges(const Ped& p, const std::vector<metaped::Worn>& add, const std::vector<uint32_t>& off) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on) return;
    ++g_changes;
    Custom next{add, off};
    std::vector<metaped::Worn> on;
    piecesOn(p, &on);
    for (uint32_t it : g_custom[w].off) {  // 1.3.9: a piece of this look taken off earlier stays off it (a load forgot it)
        auto same = [it](const metaped::Worn& x) { return x.item == it || uint32_t(x.key.lo) == it; };
        if (!has(next.off, it) && std::none_of(add.begin(), add.end(), same) && std::none_of(on.begin(), on.end(), same)) next.off.push_back(it);
    }
    g_custom[w] = next;
    for (const metaped::Worn& x : add) g_passing[w].erase(std::remove(g_passing[w].begin(), g_passing[w].end(), x.item), g_passing[w].end());  // 1.4.1
    save();
}
uint64_t lookModel(const Ped& p) {
    load();
    const int w = who(p);
    return w >= 0 && g_st[w].on ? g_st[w].model : 0;
}
}  // namespace wearlook
