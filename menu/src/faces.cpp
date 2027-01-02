// SolaceVI - Face Swap (Wardrobe) and Body Swap (Body Shape), 1.1.0: another character's face, or body, on
// Jason or Lucia, picked from every person in the game's ped list, with Undo and a way back to their own. Our own code,
// on the engine's MetaPed calls.
//
// A person's pieces are read once off a hidden ped of their model (wearlook::piecesOfModel) and remembered in faces.ini,
// so the second time is instant. Then one of two ways, whichever the game allows for that person:
//   - Direct: their face parts (head, eyes, teeth, lashes, brows, make-up) or body layers (basetops / basebottoms,
//     bodyuppers / bodylowers, fullbody, skintone) carry the 12-byte keys the game builds them from: they go on by key
//     in place of yours. Nothing else changes.
//   - Through their look: many story characters' heads and bodies only come with their whole look. Their look goes on
//     (wearlook::wearQuiet: one build, no notices), then everything of yours that isn't what you asked for goes straight
//     back over it in one pass: your clothes, hair and accessories, and your own body (Face Swap) or your own face (Body
//     Swap). Their other pieces come off. What was put back is recorded with the look (wearlook::setChanges), so it holds
//     when the game builds the character again.
// Every piece goes on in one batch: all of them asked for at once, then put on as soon as they're loaded (no piece waits
// for the one before). Your own face and body are kept before the first change, for Back to My Own Face / Body; every
// change can be undone (30 steps per character this session). Only adults of your character's sex are listed.
//
// Every body swap also takes the person's shape: their body controls (chest, hips, belly, legs, arms, back) are read off
// them and set as Body Shape's values (not their size or hip height: those bent the knees). Your sliders from before
// come back with your own body. A face swap brings their skin tone, unless a swapped body brings its own.
// A body that only comes with their whole look, when that can't be (a face from someone else's whole look, or your own
// face has no key to go back on over it): it's matched on your own body instead (their shape and skin tone).
// Your hair, its colour and strands are kept by key and put back after every change. Nearest Person takes the face or
// body of the person you aim at, else the nearest one (25 m), exactly as they are. While a change runs, a card says
// what's going on (omui::working), so a few seconds' wait never looks like the game hung. The person under the menu's
// selection is read ahead (once you stay on them for a moment), so picking them is quick.
#include "svi_engine.h"
#include "fornow.h"
#include "faces.h"
#include "library.h"
#include "director.h"
#include "omversion.h"
#include "omui.h"

#include <algorithm>
#include <utility>
#include <set>
#include <iterator>
#include <cmath>
#include <map>

namespace faces {
namespace {
using metaped::Worn;
enum Kind { FACE = 0, BODY = 1 };

// ---- What's face and what's body ---------------------------------------------------------------------------------------
constexpr uint32_t kHeads[] = {0x378AD10Cu, 0xC43CD230u, 0x61326BC9u};  // heads (alt, proxy)
constexpr uint32_t kFace[] = {
    0x378AD10Cu, 0xC43CD230u, 0x61326BC9u,  // heads
    0xEA24B45Eu, 0x87BBF6B1u, 0x53A7715Fu,  // eyes
    0x96EDAE5Cu, 0x5CA211D2u, 0xC348277Eu,  // teeth
    0xDE72533Bu, 0x9FA9B61Du, 0xDD786BF7u,  // eyelashes
    0xF87BA513u, 0xEE602204u, 0x123AA1ABu,  // eyecaps
    0x7C50AD43u, 0xBC5D1108u, 0x83A664E7u, 0xBB5A1E47u,  // brows, browscolor, lashes, lashescolor
    0x9F7CE58Fu, 0x8CBFFD53u, 0x424F80A0u,  // make-up: lipstick, eyeshadow, eyeliner
};
constexpr uint32_t kBody[] = {
    0x34596CE1u, 0x4E347DC1u, 0xB094E700u, 0x6EDE472Eu, 0x05DCC7A8u, 0x121D2B2Bu,  // basetops, basebottoms (alt, proxy)
    0x3817131Du, 0x44925BFDu, 0xCFDFF07Du, 0x4B894C48u, 0x71D870ADu, 0xA684DF51u,  // bodyuppers, bodylowers (alt, proxy)
    0xAC82AD6Bu, 0x20AAFA4Du, 0x5E03C64Bu,                                        // fullbody (alt, proxy)
    0x2B7F9BC8u,                                                                  // skintone
};
template <size_t N> bool in(const uint32_t (&a)[N], uint32_t c) { return std::find(std::begin(a), std::end(a), c) != std::end(a); }
bool isHead(uint32_t c) { return in(kHeads, c); }
bool isFace(uint32_t c) { return in(kFace, c); }
bool isBody(uint32_t c) { return in(kBody, c); }
// Where a piece sits. The head is one place (heads, altheads, proxyheads) and so is the body (every body layer: a story
// model's bodyuppers take the place of Lucia's basetops); the rest by their category without alt / proxy.
std::string place(uint32_t c) {
    if (isHead(c)) return "head";
    if (isBody(c) && c != 0x2B7F9BC8u) return "body";
    std::string n = metaped::name(c);
    for (const char* pre : {"proxy", "alt"})
        if (n.rfind(pre, 0) == 0 && n.size() > strlen(pre)) n = n.substr(strlen(pre));
    return n;
}
// 1.3.9: of a piece: clothes the game files with the body's layers (tight shorts, some tops) are clothes, not the person.
bool isBody(const Worn& x) { return isBody(x.cat) && !wardrobe::baseClothes(x.item, x.cat); }
bool ofKind(int k, const Worn& x) { return k == FACE ? isFace(x.cat) : isBody(x); }
std::string place(const Worn& x) { return wardrobe::baseClothes(x.item, x.cat) ? "clothes " + metaped::name(x.cat) : place(x.cat); }
bool keyed(const Worn& x) { return x.keyAt >= 0 && (x.key.lo || x.key.hi); }
bool hasItem(const std::vector<Worn>& v, uint32_t item) {
    return std::any_of(v.begin(), v.end(), [item](const Worn& x) { return x.item == item; });
}
std::vector<Worn> keyedOf(int k, const std::vector<Worn>& v) {
    std::vector<Worn> out;
    for (const Worn& x : v)
        if (ofKind(k, x) && keyed(x)) out.push_back(x);
    return out;
}

constexpr uint32_t kSkin = 0x2B7F9BC8u;
bool hairish(uint32_t c) {  // hair and beards, hair colour, hair strands; 1.3.9: what comes with a hairstyle (headbands, pins: hairaccs)
    return c == 0x5438003Cu || c == 0x01ED8E42u || c == 0xFEC4EFEAu || metaped::hair(c) || c == 0x83BC550Au || c == 0x38B84C7Du || c == 0xCDECC238u || c == 0x3C31D8BFu;
}
std::string bodyStr(const bodyshape::PedBody& b) {
    std::string out = util::fmt("size=%g", double(b.size));
    for (const auto& c : b.controls) out += util::fmt(";%08X=%g", c.first, double(c.second));
    return out;
}
bodyshape::PedBody bodyFrom(const std::string& text) {
    bodyshape::PedBody b;
    for (const std::string& kv : util::split(text, ';')) {
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = kv.substr(0, eq);
        const float v = strtof(kv.c_str() + eq + 1, nullptr);
        if (!std::isfinite(v)) continue;
        if (k == "size") b.size = v;
        else if (const uint32_t id = uint32_t(strtoul(k.c_str(), nullptr, 16))) b.controls[id] = v;
    }
    return b;
}

// What a body type keeps besides the face and body swaps and the sliders: everything that isn't clothes. Hair, its
// colour and strands, beards, brows, lashes, make-up, nails, tattoos. Not the face's geometry (head, eyes, teeth: that's
// Face Swap) or the body layers and skin (Body Swap), and not clothing or accessories.
constexpr uint32_t kFaceShape[] = {0xEA24B45Eu, 0x87BBF6B1u, 0x53A7715Fu, 0x96EDAE5Cu, 0x5CA211D2u, 0xC348277Eu,
                                   0xDE72533Bu, 0x9FA9B61Du, 0xDD786BF7u, 0xF87BA513u, 0xEE602204u, 0x123AA1ABu};
bool styleCat(uint32_t c) {
    if (metaped::listable(c) && !metaped::hair(c)) return false;  // clothes and accessories
    return !isHead(c) && !isBody(c) && !in(kFaceShape, c);
}
std::string styleText(const Worn& x) {
    return util::fmt("%08X:%08X:%016llX:%08X:%d", x.item, x.cat, (unsigned long long)x.key.lo, x.key.hi, x.key.gender);
}
bool styleFrom(const std::string& t, Worn* x, bool layer = false) {  // layer (1.3.9): of Body Layers: any place, and maybe no key
    const std::vector<std::string> f = util::split(t, ':');
    if (f.size() != 5 || f[0].size() != 8 || f[1].size() != 8 || f[2].size() != 16 || f[3].size() != 8) return false;
    *x = Worn{};
    x->item = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
    x->cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
    x->key.lo = strtoull(f[2].c_str(), nullptr, 16);
    x->key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16));
    x->key.gender = atoi(f[4].c_str());
    x->keyAt = x->key.lo ? 0 : -1;
    return x->item && (layer || (x->key.lo && styleCat(x->cat)));
}

// ---- State -------------------------------------------------------------------------------------------------------------
struct Part {
    uint64_t model = 0;      // whose (0: the character's own)
    std::string id, name;    // the model's name ("cs_vicki", for codes) and how it's shown ("Vicki")
    std::vector<Worn> pieces;
    bool byLook = false;     // it came with their whole look (no keys for it)
    int look = 0;            // 1.3.1: which of their model's looks (a person in the street wears one of many)
    bool matched = false;    // a body matched on your own body (Body Shape's sliders) with their skin tone: pieces
    std::vector<Worn> skin;  // their keyed skin tone, if any (for a match)
    std::string shape;       // their body controls (bodyStr of a PedBody): every body swap takes them on as Body Shape values
    std::string prev;        // a body swap: your Body Shape sliders from before (back with your own body)
    // 1.3.9 (Nate: "body edits not saving", "breasts and butt are changing and i didn't change them"): the Body Shape
    // sliders this body has with your own edits on top of its shape (an Undo step); empty: its shape as it came.
    std::string sliders;
    bool fresh = false;      // 1.3.9: picked just now (not saved): it comes with its own shape, also over the same person
    bool inferred = false;   // 1.1.1: read back from an outfit + body's clothes list (not saved): skipped when it's already on
    bool on() const { return model != 0; }
};
struct State {
    Part part[2];
    std::vector<Worn> worn;  // 1.3.9, an Undo step of a clone or Full Swap: everything that was on
};
struct Lead {
    State now;
    std::vector<Worn> mine;            // with a look of ours on: everything the character wore before it
    std::vector<Worn> own[2];          // their own face parts and body layers, before the first change
    std::vector<State> undo, undoOther;  // undoOther (beta 23): the other look's steps (their own, or their ped's)
    int undoAt = 0;                      // whose `undo` is: 0 their own look's, 1 the ped's
    bool paused = false;               // the game kept undoing it: not put back again until the next change
    std::map<uint32_t, Worn> hairKeys; // the keys of their hair, its colour and strands, by item (put back after a change)
    std::vector<Worn> hairWant;        // their hair as it was before the last change (held for a while after it)
    double hairUntil = 0, hairNext = 0;
    int hairFixes = 0;
    bool dropOnLoad = false;           // Keep My Swaps on Load is off: back to themselves once they're played
    bool ownFromGame = false;          // 1.1.3: own[] read off a fresh ped of their own model (the game's), not what was on
    std::vector<Worn> oldOwn[2];       // 1.1.3: what an older version kept as their own (compared once, then dropped)
    // 1.2.0: the swap's pieces that went on, the last time it was put on. Only these are put back when they go missing:
    // one that never went on (the game refused it) was put on again every few seconds, so the swap was put on over and
    // over and every Wardrobe change waited behind it (Nate: Valentina's face, then nothing worked). Empty: not put on
    // this session yet (after a load), so every piece counts.
    std::vector<uint32_t> placed;
    // 1.2.1: with a face or body that comes with someone's whole look on, what the game's own wardrobe (at a safehouse) says
    // they wear, as last seen. The game kept dressing them in the look's outfit over a change made there (Twizz, as Jason
    // with Pooch's face: "u go to ur wardrobe u cant switch outfits"), so a change there is put on the look.
    std::vector<uint32_t> wardBase;
    uint64_t wardLook = 0;
    // 1.3.2 (Abu: "i saved the game and load back. now the clothes and the hair color changed"): what they wore last
    // (clothes, hair and its colour, makeup), seen while nothing was changing; put back after a load brings them back
    // in something else. Kept in faces.ini.
    std::vector<Worn> dressed;
    std::vector<Worn> dressedFile;  // 2.0.0 beta 27: as faces.ini has it: without what somebody else put on (fornow.h)
    std::vector<Worn> replacedWas;  // as the session found it
    std::vector<Worn> replaced;     // those of them that something else had taken the place of: a load that brings that along (a store's clothes) keeps it
    bool reDress = false;
    double reDressFrom = 0;
};
Lead g_lead[2];  // 0 Lucia, 1 Jason
struct Donor {  // a person's keyed face and body pieces, and their body controls and size
    bool read = false;
    std::vector<Worn> pieces;
    bool bodyRead = false;
    bodyshape::PedBody body;
};
std::map<uint64_t, Donor> g_donor;
bool g_working = false;
bool g_keepPending = false;  // a swap goes back on over an outfit that just went on
bool g_keepOnLoad = true;
// 2.0.0 beta 5 (Nate: "a clean or reliable way we could make it so we aren't neither jason or lucia"): all of somebody (Full Swap, a clone,
// a saved character with somebody's body) makes you a ped of theirs, whoever you were; off, or on a mission, it only changes how
// Jason or Lucia looks, as up to beta 4. (real_ped.inc)
// beta 23 (Nate: "i think as just the 2 protagonist is fine"): off for good, with no switch: you're always Jason or Lucia, each with a look
// of their own and a ped's (library.cpp, two_looks.inc). What it was made of still serves a ZexM server's ped.
bool g_realOn = false;
// Face Swap > Apply Their Skin Tone: a swapped face brings its skin tone (else yours stays). 1.2.0: off by default: the
// face's skin tone didn't match the body (Nate)
bool g_faceSkin = false;
// 1.3.0, Ready-Made Outfits' switches (on top of each of its pages): what comes with an outfit besides its clothes.
bool g_rmHair = false, g_rmJewellery = true, g_rmHats = true, g_rmShoes = true, g_rmBags = true;
// 1.2.0: Body Swap > Apply Their Skin Tone (on by default, as since 1.1.0): a swapped body brings its skin tone. Off,
// the skin follows the face (yours, or a swapped face's), so the neck and the body match (Nate: they didn't).
bool g_bodySkin = true;
Ped g_lastPed;
int g_lastLead = -2;
double g_fastUntil = 0;
double g_nextLook = 0, g_winStart = 0;
int g_winCount = 0;
int g_page[2] = {-1, -1}, g_pick = -1, g_list = -1;
int g_spList = -1;                // 2.0.0: the new menu's people page (swap_new.inc)
std::vector<uint64_t> g_rowKeys;  // the people page's rows, in order
bool g_prefetching = false;
int g_prefRow = -1;
double g_prefSince = 0, g_prefNext = 0;
int g_mode = FACE;       // what the people pages pick
std::string g_cat, g_search;
const char* whoName(int w) { return w == 1 ? "Jason" : "Lucia"; }
const char* whoKey(int w) { return w == 1 ? "jason" : "lucia"; }  // Body Shape's name for lead w
const char* thing(int k) { return k == FACE ? "face" : "body"; }

// ---- Names -------------------------------------------------------------------------------------------------------------
// "cs_valentina" -> "Valentina", "a_f_y_aa_nightlife_sexy_mixed_mid_00" -> "Nightlife Sexy Mixed Mid".
std::string personName(const std::string& model) {
    std::vector<std::string> parts = util::split(util::lower(model), '_');
    size_t i = 0;
    if (!parts.empty() && (parts[0] == "cs" || parts[0] == "csc" || parts[0] == "ig")) i = 1;
    else
        while (i < parts.size() && i < 4 && parts[i].size() <= 2 && parts.size() - i > 1) ++i;
    size_t end = parts.size();
    while (end > i + 1 && !parts[end - 1].empty() && parts[end - 1].find_first_not_of("0123456789") == std::string::npos) --end;
    std::string out;
    for (size_t k = i; k < end; ++k) {
        if (parts[k].empty()) continue;
        if (!out.empty()) out += ' ';
        out += char(toupper((unsigned char)parts[k][0]));
        out += parts[k].substr(1);
    }
    return out.empty() ? models::prettyName(model) : out;
}
const models::Model* modelByName(const std::string& name) {
    const std::string n = util::lower(name);
    for (const models::Model& m : models::list(models::PEDS))
        if (util::lower(m.name) == n) return &m;
    return nullptr;
}
// The body of a model: 1 woman, 0 man, -1 a child, a baby or unknown (never listed).
int sexOf(uint64_t key) {
    const char b = wearlook::bodyOf(key);
    if (b == 'f' || b == 'F') return 1;
    if (b == 'm' || b == 'M' || b == 'b') return 0;
    return -1;
}
int sexOfLead(int w) { return w == 1 ? 0 : w == 0 ? 1 : -1; }
bool realFits(uint64_t model, bool say);  // real_ped.inc
bool safeFits(uint64_t model);
void becomeOwn(uint64_t model);
struct Near;
void nearestOwn(const Near* them = nullptr);
int sexNow() { return session::ownPed() ? (PED::IS_PED_MALE(game::me()) ? 0 : 1) : sexOfLead(game::lead()); }  // 1.4.1: whose clothes fit you
std::string modelText(uint64_t key) { return util::fmt("0x%016llx", (unsigned long long)key); }  // someone not in the list

// ---- faces.ini ---------------------------------------------------------------------------------------------------------
std::wstring path() { return util::stateDir() + L"faces.ini"; }
std::string piecesText(const std::vector<Worn>& v) {
    std::string out;
    for (const Worn& x : v)
        out += util::fmt("%s%08X:%08X:%016llX:%08X:%d:%d", out.empty() ? "" : ";", x.item, x.cat, (unsigned long long)x.key.lo, x.key.hi,
                         x.key.gender, x.keyAt >= 0 ? 1 : 0);
    return out;
}
std::vector<Worn> piecesFrom(const std::string& text) {
    std::vector<Worn> out;
    for (const std::string& tok : util::split(text, ';')) {
        const std::vector<std::string> f = util::split(tok, ':');
        if (f.size() < 5) continue;
        Worn x;
        x.item = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
        x.cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
        x.key.lo = strtoull(f[2].c_str(), nullptr, 16);
        x.key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16));
        x.key.gender = atoi(f[4].c_str());
        x.keyAt = f.size() < 6 || f[5] == "1" ? 0 : -1;
        if (x.item) out.push_back(x);
    }
    return out;
}
void save() {
    util::Ini ini;
    for (int w = 0; w < 2; ++w) {
        const std::string p = w == 1 ? "jason." : "lucia.";
        Lead& L = g_lead[w];
        for (int k = 0; k < 2; ++k) {
            if (!L.own[k].empty()) ini.set(p + "own_" + thing(k), piecesText(L.own[k]));
            if (k == 0 && L.ownFromGame) ini.set(p + "own_from", "game");
            const Part& part = L.now.part[k];
            if (!part.on()) continue;
            const std::string q = p + thing(k) + ".";
            ini.set(q + "model", util::fmt("%016llX", (unsigned long long)part.model));
            ini.set(q + "id", part.id);
            ini.set(q + "name", part.name);
            ini.set(q + "pieces", piecesText(part.pieces));
            if (part.byLook) ini.set(q + "bylook", "1");
            if (part.look > 0) ini.set(q + "look", std::to_string(part.look));
            if (part.matched) ini.set(q + "matched", "1");
            if (!part.skin.empty()) ini.set(q + "skin", piecesText(part.skin));
            if (!part.shape.empty()) ini.set(q + "shape", part.shape);
            if (!part.prev.empty()) ini.set(q + "prev", part.prev);
        }
        if (!L.mine.empty()) ini.set(p + "mine", piecesText(L.mine));
        if (L.dressedFile = fornow::kept(fornow::of(w), L.dressed, L.dressedFile); !L.dressedFile.empty()) ini.set(p + "dressed", piecesText(L.dressedFile));
        if (const fornow::Marks& m = fornow::of(w); m.ready) {
            L.replaced.clear();
            for (const Worn& x : L.dressedFile) if (fornow::isAway(m, x)) L.replaced.push_back(x);
        }
        if (!L.replaced.empty()) ini.set(p + "replaced", piecesText(L.replaced));
        std::vector<Worn> hair;
        for (const auto& h : L.hairKeys) hair.push_back(h.second);
        if (!hair.empty()) ini.set(p + "hair", piecesText(hair));
    }
    if (!g_keepOnLoad) ini.set("keep_on_load", "0");
    ini.set("face_skin2", g_faceSkin ? "1" : "0");
    if (!g_bodySkin) ini.set("body_skin", "0");
    ini.set("ready_with", util::fmt("%d%d%d%d%d", g_rmHair, g_rmJewellery, g_rmHats, g_rmShoes, g_rmBags));
    for (const auto& d : g_donor) {
        if (d.second.read) ini.set(util::fmt("person.%016llX", (unsigned long long)d.first), d.second.pieces.empty() ? "-" : piecesText(d.second.pieces));
        if (d.second.bodyRead) ini.set(util::fmt("personbody.%016llX", (unsigned long long)d.first), bodyStr(d.second.body));
    }
    ini.save(path(), "# SolaceVI: Face Swap and Body Swap. Another person's face or body on Jason and Lucia; their own (own_*);\n"
                     "# person.* what's known of each person picked (their keyed face and body pieces, - for none), personbody.* their\n"
                     "# body controls and size.\n");
}
void load() {
    util::Ini ini;
    if (!ini.load(path())) return;
    g_keepOnLoad = ini.get("keep_on_load") != "0";
    g_faceSkin = ini.get("face_skin2") == "1";  // 1.2.0: a new key, so the new default (off) holds for everyone
    g_bodySkin = ini.get("body_skin") != "0";
    if (const std::string r = ini.get("ready_with"); r.size() == 5)
        g_rmHair = r[0] == '1', g_rmJewellery = r[1] == '1', g_rmHats = r[2] == '1', g_rmShoes = r[3] == '1', g_rmBags = r[4] == '1';
    for (int w = 0; w < 2; ++w) {
        const std::string p = w == 1 ? "jason." : "lucia.";
        Lead& L = g_lead[w];
        for (int k = 0; k < 2; ++k) {
            // 1.1.3: an own face and body kept before this version were read off the character as they were then, which
            // could be someone else's (players got Mandy or Valentina back from Default Lucia): read again from the game.
            L.ownFromGame = ini.get(p + "own_from") == "game";
            L.own[k] = L.ownFromGame ? piecesFrom(ini.get(p + "own_" + thing(k))) : std::vector<Worn>{};
            L.oldOwn[k] = L.ownFromGame ? std::vector<Worn>{} : piecesFrom(ini.get(p + "own_" + thing(k)));
            Part& part = L.now.part[k];
            const std::string q = p + thing(k) + ".";
            part.model = strtoull(ini.get(q + "model").c_str(), nullptr, 16);
            part.id = ini.get(q + "id");
            part.name = ini.get(q + "name");
            part.pieces = piecesFrom(ini.get(q + "pieces"));
            part.byLook = ini.get(q + "bylook") == "1";
            part.look = std::max(0, atoi(ini.get(q + "look").c_str()));
            part.matched = ini.get(q + "matched") == "1";
            part.skin = piecesFrom(ini.get(q + "skin"));
            part.shape = ini.get(q + "shape");
            part.prev = ini.get(q + "prev");
            if (!part.model || (part.pieces.empty() && !part.byLook && !part.matched)) part = Part{};
        }
        L.mine = piecesFrom(ini.get(p + "mine"));
        L.dressed = L.dressedFile = piecesFrom(ini.get(p + "dressed"));
        L.replaced = L.replacedWas = piecesFrom(ini.get(p + "replaced"));
        for (const Worn& x : piecesFrom(ini.get(p + "hair"))) L.hairKeys[x.item] = x;
    }
    for (const auto& kv : ini.kv)
        if (kv.first.rfind("person.", 0) == 0) {
            Donor& d = g_donor[strtoull(kv.first.c_str() + 7, nullptr, 16)];
            d.read = true;
            d.pieces = kv.second == "-" ? std::vector<Worn>{} : piecesFrom(kv.second);
        } else if (kv.first.rfind("personbody.", 0) == 0) {
            Donor& d = g_donor[strtoull(kv.first.c_str() + 11, nullptr, 16)];
            d.bodyRead = true;
            d.body = bodyFrom(kv.second);
        }
}

// ---- Putting pieces on (worker fiber) ----------------------------------------------------------------------------------
std::string g_title;  // the working card's title while a change runs
void step(const std::string& what) {
    if (!g_title.empty()) omui::working(g_title, what);
}
// Every piece of `want` that isn't on yet goes on: all asked for at once, each put on the frame it's loaded (up to 5 s
// in all). A piece with no key of its own gets one built for this body (clothes from the catalog). How many didn't.
// 1.2.0: a key that asks for every LOD of the piece, as the game's own StreamAndEquipItem does (key byte 10). Without
// it a head went on in its lowest detail first and its real shape streamed in by itself, about 30 s later (Nate: the
// face looked like the person only after half a minute).
metaped::PieceKey everyLod(metaped::PieceKey k) {
    k.hi = (k.hi & ~0x00FF0000u) | 0x000F0000u;
    return k;
}
bool goesOnBefore(const Worn& a, const Worn& b) { return wardrobe::putRank(a.cat) < wardrobe::putRank(b.cat); }  // hair, the rest, headbands, colours
int wearBatch(const Ped& me, std::vector<Worn> want) {
    stall::at("putting pieces on by their keys");
    std::stable_sort(want.begin(), want.end(), goesOnBefore);
    std::vector<Worn> on;
    metaped::worn(me, &on, nullptr);
    std::vector<Worn> todo;
    int failed = 0;
    const int myGender = metaped::bodyGender(me);
    for (Worn x : want) {
        if (hasItem(on, x.item) || std::any_of(todo.begin(), todo.end(), [&x](const Worn& y) { return y.item == x.item; })) continue;
        // 1.2.0: a piece keyed for another body (a person in the street: their head, eyes and teeth keyed for their own
        // body) is keyed again for this one, as the Wardrobe keys a piece. Worn as it was, its eyes and teeth sat where
        // their body has them, not Lucia's (Nate: "eyeballs out my head"); a story character's are keyed for hers already.
        if (keyed(x) && myGender >= 0 && x.key.gender >= 0 && x.key.gender != myGender) {
            metaped::PieceKey k;
            if (metaped::pieceKey(me, x.item, &k, nullptr, uint32_t(x.key.lo >> 32)) || metaped::pieceKey(me, x.item, &k, nullptr)) {
                util::log("swap: %08X (%s) keyed for this body (it was for body %d, this is %d)", x.item, metaped::name(x.cat).c_str(), x.key.gender, myGender);
                x.key = k, x.keyAt = 0;
            }
        }
        if (!keyed(x)) {
            metaped::PieceKey k;
            if (metaped::buildPart(x.cat) || !metaped::pieceKey(me, x.item, &k, nullptr)) {
                ++failed;
                util::log("swap: %08X (%s) has no key, so it can't go back on", x.item, metaped::name(x.cat).c_str());
                continue;
            }
            x.key = k, x.keyAt = 0;
        }
        x.key = everyLod(x.key);
        todo.push_back(x);
    }
    {   // 2.0.0 beta 12 (Nate, 28 Dec: Andy's pigtails on a saved character never loaded): the kits their pieces come from first
        std::vector<metaped::PieceKey> keys;
        for (const Worn& x : todo) keys.push_back(x.key);
        wardrobe::kitsFirst(me, keys, 2.5);
    }
    for (const Worn& x : todo) wardrobe::askPiece(x.key);
    std::vector<bool> done(todo.size(), false);
    size_t left = todo.size();
    const double start = util::now();
    for (double nextAsk = start + 1.0; left;) {
        const bool last = util::now() - start > 3.0;  // 1.2.0: 3 s, not 5 (a face swap took too long)
        for (size_t i = 0; i < todo.size(); ++i) {
            if (done[i]) continue;
            // one whose kit didn't come in was waited for already: not again here
            if (metaped::pieceLoaded(todo[i].key) == 0 && !last && (util::now() - start < 0.3 || wardrobe::mayAskPiece(todo[i].key))) continue;
            done[i] = true, --left;
            if (!wardrobe::mayAskPiece(todo[i].key) || !metaped::wearPiece(me, todo[i].key)) {
                ++failed, wardrobe::countRefusal();
                util::log("swap: %08X (%s) didn't go on", todo[i].item, metaped::name(todo[i].cat).c_str());
            }
        }
        if (!left) break;
        if (util::now() > nextAsk) {  // asked again once a second, in case a request was dropped
            nextAsk = util::now() + 1.0;
            for (size_t i = 0; i < todo.size(); ++i)
                if (!done[i]) wardrobe::askPiece(todo[i].key);
        }
        WAIT(0);
    }
    // 1.3.9: they go on as they load, so a headband can be on before its hair, which takes it off: looked at once more
    for (size_t i = 0; i < todo.size(); ++i) {
        if (!done[i] || wardrobe::putRank(todo[i].cat) != 2 || hasItem(on, todo[i].item)) continue;
        std::vector<Worn> now;
        if (metaped::worn(me, &now, nullptr) && !hasItem(now, todo[i].item) && metaped::wearPiece(me, todo[i].key))
            util::log("swap: %08X (a headband or pin) put on again after the hair", todo[i].item);
    }
    // 1.3.1 (Nate: "still no hair color"): a hair colour put on before the hair it colours is lost when the hair goes on
    // (the colour went on first in his log, the curls a frame later): every colour once more, after everything else.
    for (size_t i = 0; i < todo.size(); ++i)
        if (done[i] && metaped::name(todo[i].cat) == "haircolor" && hasItem(on, todo[i].item) == false) metaped::wearPiece(me, todo[i].key);
    return failed;
}
// Worker: a person's keyed face and body pieces and their body (read once off a hidden ped, then from faces.ini).
// false: they couldn't be read.
bool donor(uint64_t model, Donor* out, bool needBody = false) {
    Donor& d = g_donor[model];
    if (!d.read || (needBody && !d.bodyRead)) {
        const models::Model* m = models::find(models::PEDS, model);
        step(util::fmt("Getting %s ready (only the first time)", m ? personName(m->name).c_str() : "them"));
        std::vector<Worn> v;
        bodyshape::PedBody b;
        bool gotBody = false;
        const std::function<void(const Ped&)> readBody = [&](const Ped& h) { gotBody = bodyshape::readPedBody(h, &b) || gotBody; };
        if (!wearlook::piecesOfModel(model, 0, &v, readBody) || keyedOf(FACE, v).empty()) wearlook::piecesOfModel(model, -1, &v, readBody);
        if (v.empty()) return false;
        d.read = true;
        d.pieces.clear();
        for (const Worn& x : v)
            if ((isFace(x.cat) || isBody(x)) && keyed(x)) d.pieces.push_back(x);
        d.bodyRead = true;
        d.body = gotBody ? b : bodyshape::PedBody{};
        save();
    }
    *out = d;
    return true;
}
// Worker: what a ped in the world has on them, exactly as they are (Nearest Person). 1.1.4: a piece whose record holds
// no key gets one from the game's key builder for that ped's own body, so their own face and body are what's taken (an
// ambient ped's pieces often have no key on record, and the swap then took a fresh ped of the model instead: a random
// face and build, not theirs). STYLE (1.3.9: all of it, not the hair alone): hair and its colour, beard, brows, make-up, nails,
// tattoos, when asked for; one the game has no key for is in it without.
bool liveDonor(const Ped& p, Donor* out, std::vector<Worn>* style = nullptr) {
    *out = Donor{};
    std::vector<Worn> v;
    if (!game::exists(p) || !metaped::worn(p, &v, nullptr)) return false;
    out->read = true;
    int built = 0, none = 0;
    for (Worn x : v) {
        const bool part = isFace(x.cat) || isBody(x);
        if (!x.item || !(part || (style && styleCat(x.cat)))) continue;
        if (!keyed(x)) {
            metaped::PieceKey pk;
            if (!metaped::pieceKey(p, x.item, &pk, nullptr)) {
                ++none;
                if (style && styleCat(x.cat)) style->push_back(x);
                continue;
            }
            x.key = pk, x.keyAt = 0, ++built;
        }
        if (part) out->pieces.push_back(x);
        if (style && styleCat(x.cat)) style->push_back(x);  // lipstick is the face's and make-up both
    }
    out->bodyRead = bodyshape::readPedBody(p, &out->body);
    util::log("swap: read a ped as they are: %zu face and body pieces (%d keyed by the game's key builder, %d with no key)%s",
              out->pieces.size(), built, none, style ? util::fmt(", %zu of hair, make-up, tattoos and the like", style->size()).c_str() : "");
    return true;
}
// A part of a person by key, when the game keeps keys for it: the face needs its head, the body a body layer.
std::vector<Worn> directPart(int k, const Donor& d) {
    std::vector<Worn> v = keyedOf(k, d.pieces);
    const bool whole = std::any_of(v.begin(), v.end(), [k](const Worn& x) { return k == FACE ? isHead(x.cat) : place(x) == "body"; });
    return whole ? v : std::vector<Worn>{};
}
Donor ownDonor(const std::vector<Worn>& v) {
    Donor d;
    d.read = true, d.pieces = v;
    return d;
}
// Worker: the keys of the character's hair, its colour and strands, from what they wear now (and their model's own).
void learnHair(Lead& L, const std::vector<Worn>& on) {
    for (const Worn& x : on)
        if (hairish(x.cat) && keyed(x)) L.hairKeys[x.item] = x;
}
// Their hair pieces, each with its key where one is known.
std::vector<Worn> hairOf(const Lead& L, const std::vector<Worn>& on) {
    std::vector<Worn> out;
    for (Worn x : on) {
        if (!hairish(x.cat)) continue;
        if (!keyed(x)) {
            const auto k = L.hairKeys.find(x.item);
            if (k != L.hairKeys.end()) x = k->second;
        }
        out.push_back(x);
    }
    return out;
}
bool sameKey(const Worn& a, const Worn& b) { return a.key.lo == b.key.lo && a.key.hi == b.key.hi; }
// Worker: their hair back as `want` had it: a hair piece, colour or strand the change brought comes off, one it took (or
// put back in another colour) goes on again by its key. How many pieces it changed.
int fixHair(const Ped& me, const std::vector<Worn>& want, const char* when) {
    if (want.empty()) return 0;
    std::vector<Worn> on;
    if (!metaped::worn(me, &on, nullptr)) return 0;
    std::vector<Worn> put;
    std::vector<uint32_t> off;
    for (const Worn& x : want) {
        const auto it = std::find_if(on.begin(), on.end(), [&x](const Worn& y) { return y.item == x.item; });
        if (it == on.end() || (keyed(x) && keyed(*it) && !sameKey(x, *it))) {
            Worn y = x;
            metaped::PieceKey k;
            if (!keyed(y) && metaped::pieceKey(me, y.item, &k, nullptr)) y.key = k, y.keyAt = 0;  // 1.3.8: the game's key builder, now
            if (keyed(y)) put.push_back(y);
            else util::log("swap: hair piece %08X (%s) is gone and has no key to put it back", x.item, metaped::name(x.cat).c_str());
            if (it != on.end()) off.push_back(it->item);  // the same piece in another colour
        }
    }
    for (const Worn& y : on)
        if (hairish(y.cat) && !hasItem(want, y.item) && std::find(off.begin(), off.end(), y.item) == off.end()) off.push_back(y.item);
    if (put.empty() && off.empty()) return 0;
    std::vector<metaped::PieceKey> keys;
    for (const Worn& x : put) keys.push_back(x.key);
    wardrobe::kitsFirst(me, keys, 2.5);  // 2.0.0 beta 12
    for (uint32_t it : off) metaped::removeItem(me, it, nullptr);
    for (const Worn& x : put) wardrobe::askPiece(x.key);
    for (const double until = util::now() + 3.0; util::now() < until;) {
        bool all = true;
        for (const Worn& x : put) all = all && metaped::pieceLoaded(x.key) != 0;
        if (all) break;
        WAIT(0);
    }
    std::stable_sort(put.begin(), put.end(), goesOnBefore);
    for (const Worn& x : put) metaped::wearPiece(me, x.key);
    std::vector<Worn> after;  // 1.3.9: a headband that stayed on while the hair changed is taken off by the new hair
    if (metaped::worn(me, &after, nullptr))
        for (const Worn& x : want)
            if (wardrobe::putRank(x.cat) == 2 && keyed(x) && !hasItem(after, x.item)) metaped::wearPiece(me, x.key);
    std::string what;
    for (uint32_t it : off) what += util::fmt(" -%08X", it);
    for (const Worn& x : put) what += util::fmt(" +%08X", x.item);
    util::log("swap: hair put back as it was (%s):%s", when, what.c_str());
    return int(put.size() + off.size());
}
}  // namespace
// 1.3.9 (Nate: "hair color and style should be tied to outfit saves"), worker: the hair saved with an outfit on `me`, in place
// of the hair on now: the style, what sits in it, and the colours; with no style in the save, its colours only. Beards and
// brows stay. A style the game refuses leaves the hair as it was (never bald). true: it wears what was saved.
// Worker, 1.3.9: a piece just taken off is still read as worn for a frame or two. Read in that moment, it was kept with the look
// again, and a build that rightly left it out counted as one that had lost it (Nate's log, 25 Dec 23:32:16, hair colour CA00E972).
void settleOff() { for (int i = 0; i < 3; ++i) WAIT(0); }
bool giveHair(const Ped& me, const std::vector<metaped::Worn>& saved, const std::string& name) {
    std::vector<Worn> on, want, colours;
    if (saved.empty() || !game::exists(me) || !metaped::worn(me, &on, nullptr)) return false;
    bool style = false;
    bool headColour = false;
    for (const Worn& x : saved) {
        if (wardrobe::hairColourPiece(x)) colours.push_back(x), headColour = headColour || wardrobe::headHair(x.item, x.cat);
        else style = true;
    }
    std::vector<Worn> before;
    for (const Worn& x : on)
        if (hairish(x.cat) || wardrobe::hairColourPiece(x)) before.push_back(x);
    int changed = 0;
    bool ok = true;
    if (style) {
        for (const Worn& x : before)  // a beard stays; the colours change below
            if (!wardrobe::headHair(x.item, x.cat) || wardrobe::hairColourPiece(x)) want.push_back(x);
        for (const Worn& x : saved)
            if (!wardrobe::hairColourPiece(x)) want.push_back(x);
        changed = fixHair(me, want, name.c_str());
        std::vector<Worn> now, missing;
        metaped::worn(me, &now, nullptr);
        for (const Worn& x : saved)
            if (metaped::hair(x.cat) && wardrobe::headHair(x.item, x.cat) && !wardrobe::hairColourPiece(x) && !hasItem(now, x.item)) missing.push_back(x);
        if (!missing.empty() && wearBatch(me, missing) > 0) {
            util::log("swap: %s: its hairstyle didn't go on (%zu pieces): the hair from before put back", name.c_str(), missing.size());
            fixHair(me, before, "the outfit's hairstyle was refused");
            ok = false;
        } else if (!headColour) {  // saved in the style's own colour: the one from the outfit before comes off
            for (const Worn& x : now)
                if (wardrobe::hairColourPiece(x) && wardrobe::headHair(x.item, x.cat) && metaped::removeItem(me, x.item, nullptr)) {
                    wearlook::pieceOff(me, x.item), ++changed;
                    util::log("swap: %s: saved with no hair colour: %08X taken off", name.c_str(), x.item);
                }
            settleOff();
        }
    }
    const int coloured = wardrobe::wearColours(me, colours, name);
    if (wearlook::lookOn(me)) {  // kept with the look, so its next build has this hair and not the one before
        std::vector<Worn> now;
        metaped::worn(me, &now, nullptr);
        for (const Worn& x : before)
            if (!hasItem(now, x.item)) wearlook::pieceOff(me, x.item);
        for (const Worn& x : now)
            if ((hairish(x.cat) || wardrobe::hairColourPiece(x)) && !hasItem(before, x.item)) wearlook::pieceOn(me, x);
    }
    if (changed) wardrobe::redrawHairColour(me);
    if (style || !colours.empty()) wardrobe::hairChangedNow();
    return ok && coloured == int(colours.size());
}
int giveSelf(const Ped& me, const std::vector<metaped::Worn>& saved, const std::string& name) {
    if (!game::exists(me)) return 0;
    wardrobe::layersWanted(me, saved);
    std::vector<Worn> on, put;
    metaped::worn(me, &on, nullptr);
    for (const Worn& x : wardrobe::selfFor(on, saved))
        if (!hasItem(on, x.item) && !(keyed(x) && hasItem(on, uint32_t(x.key.lo)))) put.push_back(x);
    const int failed = put.empty() ? 0 : wearBatch(me, put);
    if (wearlook::lookOn(me)) {
        std::vector<Worn> now;
        metaped::worn(me, &now, nullptr);
        for (const Worn& x : put)
            if (hasItem(now, x.item)) wearlook::pieceOn(me, x);
    }
    const int off = wardrobe::selfOff(me, saved, name);
    wardrobe::picksAs(me, on, saved, false, name);  // 1.3.9
    util::log("swap: %s: tattoos, makeup, facial hair and the like as saved: %zu in it, %zu put on, %d didn't go on, %d others off", name.c_str(), saved.size(), put.size(), failed, off);
    return int(put.size()) - failed + off;
}
namespace {
// 1.1.3: worker: lead w's own face, body and skin as the game makes them, read off a hidden ped of their own model (not
// off the character, who can be wearing someone else's face or look: players got Mandy or Valentina back from Default
// Lucia). Kept as their own. HAIR: their own hair and its colour, by key. false: the game didn't make the ped.
bool gameOwn(int w, const Ped& me, std::vector<Worn>* hair) {
    std::vector<Worn> v, f, b;
    if (!game::exists(me)) return false;
    // 1.3.2 (Nate's log, 02:18: Valentina's face put on by her look, and Lucia's own body never went back over it, so the
    // Baddie Zipped Hoodie showed Valentina's body piece, which has no belly under clothes): a fresh ped as the game makes
    // it holds no keys for its pieces (30 pieces, none keyed). The model's look 0 does (the way back reads it that way),
    // and a piece still without one gets the key the game builds for this body.
    bool read = false;
    for (int look : {-1, 0}) {
        v.clear();
        if (!wearlook::piecesOfModel(game::modelOf(me), look, &v)) continue;
        read = true;
        for (Worn& x : v)
            if (!keyed(x) && (isFace(x.cat) || isBody(x) || hairish(x.cat))) {
                metaped::PieceKey k;
                if (metaped::pieceKey(me, x.item, &k, nullptr)) x.key = k, x.keyAt = 0;
            }
        f = keyedOf(FACE, v), b = keyedOf(BODY, v);
        if (!directPart(FACE, ownDonor(f)).empty() && !directPart(BODY, ownDonor(b)).empty()) break;
        util::log("swap: %s's own face and body couldn't be read off a fresh ped in look %d (%zu pieces)", whoName(w), look, v.size());
        f.clear(), b.clear();
    }
    if (!read) return false;
    if (f.empty() || b.empty()) return false;
    Lead& L = g_lead[w];
    // A player an older version gave someone else's head or body as "their own" (Default Lucia came back as Mandy or
    // Valentina) is told once that it was a bug and it's fixed (1.1.x only).
    bool wrong = false;
    for (int k = 0; k < 2; ++k)
        for (const Worn& x : L.oldOwn[k])
            if ((k == FACE ? isHead(x.cat) : place(x) == "body") && !hasItem(k == FACE ? f : b, x.item)) wrong = true;
    if (wrong && (std::string(OM_VERSION).rfind("1.1.", 0) == 0 || std::string(OM_VERSION).rfind("1.2.", 0) == 0))
        util::notify("A bug had set Default %s to someone else's face or body. That's fixed: Default %s is %s again.", whoName(w), whoName(w), whoName(w));
    if (wrong) util::log("swap: %s's own face or body kept by an older version wasn't theirs: replaced with the game's", whoName(w));
    L.oldOwn[FACE].clear(), L.oldOwn[BODY].clear();
    L.own[FACE] = f, L.own[BODY] = b;
    L.ownFromGame = true;
    for (const Worn& x : v)
        if (hairish(x.cat) && keyed(x)) {
            L.hairKeys[x.item] = x;
            if (hair) hair->push_back(x);
        }
    util::log("swap: %s's own face (%zu pieces), body (%zu) and hair (%zu) read from the game", whoName(w), f.size(), b.size(),
              size_t(std::count_if(v.begin(), v.end(), [](const Worn& x) { return hairish(x.cat) && keyed(x); })));
    save();
    return true;
}
// Worker: the character's own face parts and body layers, kept before the first change (and their hair's keys).
void knowOwn(int w, const Ped& me) {
    Lead& L = g_lead[w];
    const bool themselves = !L.now.part[FACE].on() && !L.now.part[BODY].on() && !wearlook::lookOn(me);
    std::vector<Worn> on;
    if (themselves && metaped::worn(me, &on, nullptr)) learnHair(L, on);
    if (!L.own[FACE].empty() && !L.own[BODY].empty() && !L.hairKeys.empty()) return;
    if ((L.own[FACE].empty() || L.own[BODY].empty()) && gameOwn(w, me, nullptr)) return;  // 1.1.3: as the game makes them
    if (!themselves) return;
    for (int k = 0; k < 2; ++k)
        if (L.own[k].empty()) L.own[k] = keyedOf(k, on);
    const bool unkeyedHair = std::any_of(on.begin(), on.end(), [&L](const Worn& x) { return hairish(x.cat) && !keyed(x) && !L.hairKeys.count(x.item); });
    if (directPart(FACE, ownDonor(L.own[FACE])).empty() || directPart(BODY, ownDonor(L.own[BODY])).empty() || unkeyedHair) {
        std::vector<Worn> v;  // a piece of theirs with no key on record: their model's own, off a hidden ped
        if (wearlook::piecesOfModel(game::modelOf(me), -1, &v)) {
            for (int k = 0; k < 2; ++k)
                for (const Worn& x : keyedOf(k, v))
                    if (!std::any_of(L.own[k].begin(), L.own[k].end(), [&x](const Worn& y) { return place(y) == place(x); }))
                        L.own[k].push_back(x);
            for (const Worn& x : v)
                if (hairish(x.cat) && keyed(x) && !L.hairKeys.count(x.item)) L.hairKeys[x.item] = x;
        }
    }
    util::log("swap: %s's own face (%zu pieces), body (%zu) and hair keys (%zu) kept", whoName(w), L.own[FACE].size(), L.own[BODY].size(), L.hairKeys.size());
    save();
}
// The character's own face parts or body layers, for putting back: what's on (if it's theirs), else what was kept.
std::vector<Worn> ownPart(const Lead& L, int k, const std::vector<Worn>& mine) {
    std::vector<Worn> own = L.now.part[k].on() ? L.own[k] : keyedOf(k, mine);  // what's on may be a person's
    if (directPart(k, ownDonor(own)).empty()) own = L.own[k];
    return own;
}

// Worker: lead w made to look like `s` (a face and a body: a person's, or their own) in one pass. false: said why.
int g_composeFailed = 0;  // 1.3.8: pieces the last compose couldn't put on (no "stayed" tick then)
bool g_coreMissing = false;  // 1.3.8: the head or the body layers asked for aren't on (a swap that didn't happen)
bool g_noTakeBack = false;   // 1.3.8: loading a code or a saved character: no take-back on a first pass
// 1.3.9: the same person's body goes on again, not picked anew: the sliders (its shape and your edits on it) stay.
bool keepsSliders(const Part& was, const Part& body) {
    return was.on() && body.on() && !body.fresh && was.model == body.model && was.look == body.look && was.shape == body.shape;
}
bool g_ownHeadRefused = false;
bool g_whole = false;  // 1.3.9: Full Swap: the look's own clothes and hair stay (yours aren't put back over it)  // 1.3.9: a body by look, and your own head refused over it (the game keeps the look's head)
// 1.3.9 (Nate: "when spawning a saved ped or outfit it seems to respawn peds a few times and takes around 30 ish seconds",
// "it should only be focusing on the save you're selecting"): a save going on, while its jobs run. The clothes and hair on
// now aren't put back over the save's person only for its own to take their place a moment later, that person's own clothes
// stay where the save has them (a piece with no key comes no other way), and the look is built once, when all of it is on.
struct Loading {
    bool on = false;
    bool clothes = false;           // the next job puts the save's clothes on
    bool hair = false;              // the save has a hairstyle of its own
    bool again = false;             // the same look went on again already
    std::vector<uint32_t> items;    // what the save's clothes list has
    std::vector<uint32_t> keyless;  // of those, the ones it holds no key for
} g_loading;
int g_loadNow = 0;         // counts the saved people picked: an older one still waiting its turn isn't put on any more
int g_clothesNow = 0;      // and the ones with clothes, outfits too
bool g_buildOwed = false;  // a build of the look left for the end
// a piece the save's own clothes job sees to: puts on, leaves on or takes off
bool saveSeesTo(const Worn& x) {
    if (!g_loading.on) return false;
    if (g_loading.hair && hairish(x.cat) && wardrobe::headHair(x.item, x.cat)) return true;  // a beard isn't part of it
    if (!g_loading.clothes) return false;
    return std::find(g_loading.items.begin(), g_loading.items.end(), x.item) != g_loading.items.end() ||
           (wardrobe::clothing(x.item, x.cat) && !hairish(x.cat) && !wardrobe::selfPiece(x.item, x.cat));
}
void buildOwed(int w) {  // worker: the one build, when nothing after it builds
    if (!g_buildOwed) return;
    g_buildOwed = false;
    const Ped me = game::me();
    if (!game::exists(me) || !wearlook::lookOn(me)) return;
    step("Building the look");
    wardrobe::rebuildKeeping(me, util::fmt("%s's look after the save went on", whoName(w)).c_str());
}
bool compose(int w, const State& s) {
    Lead& L = g_lead[w];
    g_composeFailed = 0;
    g_coreMissing = false;
    g_ownHeadRefused = false;
    Ped me = game::me();
    const Part &face = s.part[FACE], &body = s.part[BODY];
    if (face.byLook && body.byLook && face.model != body.model)
        return util::notify("%s's face and %s's body can't both go on: each only comes with their whole look.", face.name.c_str(), body.name.c_str()), false;
    const uint64_t lookWanted = face.byLook ? face.model : body.byLook ? body.model : 0;
    const int lookIndex = face.byLook ? face.look : body.byLook ? body.look : 0;
    const bool oursWas = (L.now.part[FACE].byLook || L.now.part[BODY].byLook) && wearlook::lookOn(me);
    const uint64_t lookNow = oursWas ? wearlook::lookModel(me) : 0;
    const int lookIndexNow = oursWas ? wearlook::look() : 0;
    // What's the character's apart from any look of ours: their clothes, hair, accessories, own face and body.
    std::vector<Worn> mine = L.mine;
    if (!oursWas) {
        metaped::worn(me, &mine, nullptr);
        if (!L.now.part[FACE].on() && !L.now.part[BODY].on()) learnHair(L, mine);
    }
    // 1.3.9 (Nate's log, 25 Dec 22:10:07: "Jason before the look" had someone else's head): what Restore Original Character gives
    // back is them before any swap, never someone they'd been swapped with
    if (!oursWas && (s.part[FACE].on() || s.part[BODY].on())) {
        if (!L.now.part[FACE].on() && !L.now.part[BODY].on()) wearlook::selfBefore(me, mine);
        else {
            const std::vector<Worn> f = ownPart(L, FACE, mine), bd = ownPart(L, BODY, mine);
            const auto h = std::find_if(f.begin(), f.end(), [](const Worn& x) { return isHead(x.cat); });
            if (h != f.end() && wearlook::headBefore(me) != h->item) {
                std::vector<Worn> self;
                for (const Worn& x : mine) if (!isFace(x.cat) && !isBody(x)) self.push_back(x);
                self.insert(self.end(), f.begin(), f.end()), self.insert(self.end(), bd.begin(), bd.end());
                wearlook::selfBefore(me, self);
            } else if (lookWanted) wearlook::selfKept(me);
        }
    }
    outside::read();
    outside::ownPieces(w, L.own[FACE]);
    for (Worn& x : mine)  // hair with its key, where one is known (a look's own hair colour would stay otherwise)
        if (hairish(x.cat) && !keyed(x)) {
            const auto k = L.hairKeys.find(x.item);
            if (k != L.hairKeys.end()) x = k->second;
        }
    std::vector<Worn> hairWant = hairOf(L, mine);  // held as it is now, colour and all
    const bool itsHair = g_loading.on && g_loading.hair && lookWanted;  // 1.3.9: the save's own goes on instead
    if (itsHair) hairWant.clear();
    // 1.3.9: the same person is on already, but clothes of theirs that the save has (and no key for) were taken off since:
    // only their look brings those back
    bool lookAgain = false;
    if (g_loading.on && g_loading.clothes && !g_loading.again && lookWanted && lookWanted == lookNow && lookIndex == lookIndexNow) {
        std::vector<Worn> on;
        if (metaped::worn(me, &on, nullptr))
            for (uint32_t it : g_loading.keyless) lookAgain = lookAgain || (!hasItem(on, it) && wearlook::lookHas(lookWanted, lookIndex, it));
        if (lookAgain) util::log("swap: clothes of %s's look with no key aren't on any more: the look goes on again for them", s.part[FACE].on() ? face.name.c_str() : body.name.c_str());
        g_loading.again = true;
    }
    // beta 23: their body was on with your own face over it (or the other way round), and now it's all of them: only the look brings the
    // missing part, so it goes on again (Undo after Face, Back to mine left your own face on)
    if (lookWanted && lookWanted == lookNow && lookIndex == lookIndexNow)
        for (int k = 0; k < 2; ++k) lookAgain = lookAgain || (s.part[k].byLook && !L.now.part[k].byLook);
    // beta 25: another mod took it off a moment ago and is done: that's not on any more, whatever is written here
    if (!lookAgain && lookWanted && lookWanted == lookNow && lookIndex == lookIndexNow && util::now() - outside::struck(w) < 60.0 && !wearlook::shown(me)) {
        util::log("swap: %s's look isn't on %s since another mod built them: it goes on again", s.part[FACE].on() ? face.name.c_str() : body.name.c_str(), whoName(w));
        lookAgain = true;
    }
    std::string why;
    // 1.3.8 (Nate: "i tried getting her face and my hair disappeared"; his log: "4C940760 (hair) didn't go on", then "is
    // gone and has no key to put it back"): before a look goes on (it builds the head and hair anew), every piece of
    // your hair needs a way back on. One with no key yet is keyed by the game now; if one still has none, nothing changes.
    const bool newLook = lookWanted && (lookWanted != lookNow || lookIndex != lookIndexNow);
    if (newLook)
        for (Worn& x : hairWant) {
            if (keyed(x) || metaped::name(x.cat) != "hair") continue;
            metaped::PieceKey k;
            if (metaped::pieceKey(me, x.item, &k, nullptr)) {
                x.key = k, x.keyAt = 0;
                L.hairKeys[x.item] = x;
                continue;
            }
            util::log("swap: hair piece %08X has no key: the swap stops before anything changes", x.item);
            util::notify("Your hair couldn't be put back after this, so nothing was changed. Try another hairstyle first.");
            return false;
        }
    std::vector<uint32_t> leftOver;  // 1.3.9, straight from one person to the next with Full Swap: what you wore over the last one
    if (lookWanted != lookNow || (lookWanted && lookIndex != lookIndexNow) || lookAgain) {
        const Part& via = face.byLook ? face : body;
        bool straight = false;
        if ((g_loading.on || g_whole) && oursWas && lookWanted) {  // 1.3.9: from one saved person to another, not by way of your own
            step(util::fmt("Putting on %s", via.name.c_str()));
            std::vector<Worn> last, now;
            metaped::worn(me, &last, nullptr);
            straight = wearlook::wearStraight(lookWanted, lookIndex, &why);
            // Full Swap from the list: nothing you had on over the last person stays (a clone's and a save's own are seen to after)
            // and with either, no small part of them (eyes, a brow colour) the new person has their own of (Nate's log, 25 Dec 22:22:33)
            if (straight && metaped::worn(game::me(), &now, nullptr) &&
                std::any_of(now.begin(), now.end(), [&](const Worn& x) { return wearlook::lookHas(lookWanted, lookIndex, x.item); }))
                for (const Worn& x : now)
                    if (x.item && hasItem(last, x.item) && !wearlook::lookHas(lookWanted, lookIndex, x.item) &&
                        (wearlook::leftOver(game::me(), x) || (!g_loading.on && !isFace(x.cat) && !isBody(x)))) leftOver.push_back(x.item);
            if (!straight) util::log("swap: not straight from the last look (%s): that one comes off first", why.c_str());
        }
        // 1.3.9: nothing of the last person's or of yours is wanted after this (someone new, all of them, by their pieces' keys):
        // the last look comes off and no more; the clothes you had on under it aren't put back first only to go again
        const bool allNew = !lookWanted && (g_loading.on || g_whole) && face.on() && body.on();
        if (!straight && oursWas && wearlook::takeOff(nullptr, allNew) < 0) return false;  // it said why
        if (lookWanted && !straight) {
            step(util::fmt("Putting on %s's %s", via.name.c_str(), face.byLook ? "face" : "body"));
            if (wearlook::wearQuiet(lookWanted, lookIndex, &why) != 1) {
                util::notify("Couldn't put on %s's %s: %s.", via.name.c_str(), face.byLook ? "face" : "body", why.c_str());
                if (oursWas) L.now = State{}, L.mine.clear(), save();  // back to themselves (the look came off)
                return false;
            }
        }
        if (lookWanted) {
            for (int i = 0; i < 120 && wearlook::applying(); ++i) WAIT(0);
            for (int i = 0; i < 60 && wearlook::applying(); ++i) WAIT(50);
        }
        me = game::me();
    }
    // What should be on: each part as asked (a look's own stays as it came), and with a look everything else of theirs.
    step(lookWanted ? "Putting your own hair, clothes and the rest back" : "Swapping");
    // The skin tone: a swapped body's (1.2.0: unless Body Swap > Apply Their Skin Tone is off), else a swapped face's (the
    // face swap brings it), else your own.
    auto hasSkin = [](const std::vector<Worn>& v) { return std::any_of(v.begin(), v.end(), [](const Worn& x) { return x.cat == kSkin; }); };
    const bool bodySkin = g_bodySkin && body.on() && (body.byLook || hasSkin(body.pieces));
    const bool faceSkin = !bodySkin && g_faceSkin && face.on() && (face.byLook || hasSkin(face.pieces));
    // 1.3.8 (Nate: "applying her skintone didnt work"; his log said nothing about it either way)
    if (body.on() && g_bodySkin) util::log("swap: Apply Their Skin Tone on: %s", bodySkin ? (body.byLook ? "theirs comes with their look" : "their skin tone piece goes on") : "they have no skin tone piece to bring");
    else if (face.on() && g_faceSkin) util::log("swap: Apply Their Skin Tone (face) on: %s", faceSkin ? "theirs goes on" : "they have no skin tone piece to bring");
    std::vector<Worn> want;
    bool keep[2] = {false, false};  // the look's own face parts / body layers stay
    bool ownBack[2] = {false, false};  // 1.2.0: their own face / body goes back on now (after someone else's)
    for (int k = 0; k < 2; ++k) {
        const Part& p = s.part[k];
        // 1.3.8 (Nate's log, 23:07:59: a body swap from the person whose face he had, over that face's look: their body
        // layers "didn't go on" one by one, and the sizes went on anyway): their body is the look's own body already, so it
        // stays as the look built it, from a state the game made, not pieces put on over it
        const bool sameLook = k == BODY && p.on() && !p.byLook && face.on() && face.byLook && p.model && p.model == face.model;
        if (sameLook) util::log("swap: %s's body comes with their look, which is on for their face: kept as the look built it", p.name.c_str());
        if (p.on() && (p.byLook || sameLook)) keep[k] = true;
        else if (p.on() && p.matched) {  // your own body, their skin tone (if it has a key), their shape by the sliders
            for (const Worn& x : ownPart(L, k, mine))
                if (x.cat != kSkin || !(bodySkin || faceSkin)) want.push_back(x);
            for (const Worn& x : p.pieces)
                if (x.cat != kSkin || bodySkin) want.push_back(x);
        } else if (p.on()) {
            for (const Worn& x : p.pieces)
                if (!(x.cat == kSkin && (k == FACE ? (bodySkin || !g_faceSkin) : !bodySkin))) want.push_back(x);
        } else if (lookWanted || L.now.part[k].on()) {  // their own back (over a look, or after a person's)
            for (const Worn& x : ownPart(L, k, mine))
                if (!(x.cat == kSkin && (faceSkin || bodySkin))) want.push_back(x);
            ownBack[k] = !lookWanted;
        }
    }
    if (!faceSkin && !bodySkin)  // your own skin tone (back after a face that brought theirs)
        for (const Worn& x : ownPart(L, BODY, mine))
            if (x.cat == kSkin && !hasItem(want, x.item)) want.push_back(x);
    if (lookWanted && g_whole) {
        // 1.3.9 (Nate: "fully swap your model with ... whatever npc you choose on the list"): all of them, their clothes and
        // hair too; nothing of yours goes back over it (Undo and Back to My Own put you back)
    } else if (lookWanted) {
        for (const Worn& x : mine)
            if (!isFace(x.cat) && !isBody(x) && !saveSeesTo(x)) want.push_back(x);  // clothes, hair, accessories, nails, tattoos
    } else {
        const std::vector<Worn> hair = hairOf(L, mine);  // your hair, as it was (only goes on if something took it)
        want.insert(want.end(), hair.begin(), hair.end());
    }
    // 1.3.8 (Nate's log with only our mod, 23:29:43: their look written as the outfit the game keeps, 17 of 17, then 9 of
    // Lucia's own pieces refused one by one, 16 in the next swap): on that setup, while an outfit is written for the lead,
    // the game refuses any piece outside it. So over a look the outfit it keeps is let go while your own pieces go on, and
    // the whole of it (their face, your body, hair and clothes) is written again in one go after, the way the look held.
    const uint32_t leadCh = w == 1 ? 0x072B3FF4u : 0xD058819Fu;
    const uint32_t heldBefore = lookWanted ? wardrobe::heldOutfitOf(leadCh) : 0;
    if (heldBefore) wardrobe::setHeldOutfitOf(leadCh, 0);
    outside::replace(outside::instead(w, me, want), &want);  // 1.3.9: never a piece another mod turns them back for
    const int failed = wearBatch(me, want);
    if (heldBefore) {
        std::string kw;
        const bool kept = wardrobe::keepInSave(me, leadCh, &kw);
        util::log("swap: the outfit the game keeps (%08X) let go while your pieces went on (%d refused), then the whole look written again: %s",
                  heldBefore, failed, kept ? "ok" : kw.c_str());
        if (!kept) wardrobe::setHeldOutfitOf(leadCh, heldBefore);
    }
    // 1.3.9 (Nate's log on 8a58e04, Body Swap, 00:45:21: Lucia's own head and lash colour refused over the bartender's look,
    // so she had their head with her eyes and brows for 40 s, through two builds, before it was taken back): a body by its
    // look needs your own head back over it. When the game refuses it, nothing more is built: the swap is taken back now.
    if (lookWanted && body.byLook && !face.on() && failed > 0) {
        std::vector<Worn> nowOn;
        metaped::worn(me, &nowOn, nullptr);
        for (const Worn& x : want)
            if (isHead(x.cat) && !hasItem(nowOn, x.item)) {
                util::log("swap: your own head %08X refused over %s's look: their body can't go on this way, taken back now", x.item, body.name.c_str());
                g_ownHeadRefused = g_coreMissing = true;
                g_composeFailed = std::max(failed, 1);
                return true;
            }
    }
    WAIT(0);
    // What comes off: in a place something of `want` took (one head, one body), and with a look every piece of theirs
    // that isn't asked for. Never a place left bare: the head or body only goes once the new one is on.
    std::vector<Worn> on;
    metaped::worn(me, &on, nullptr);
    std::vector<uint32_t> off;
    for (uint32_t it : leftOver)
        if (hasItem(on, it)) off.push_back(it);
    // 1.2.0: once their own head (or body layer) is back on, nothing of someone else's face (or body) stays, in any place:
    // a person's eyes or teeth in a place their own face has nothing of its own were left on (the eyes stood out).
    bool ownOn[2] = {false, false};
    for (const Worn& x : want) {
        if (ownBack[FACE] && isHead(x.cat) && hasItem(on, x.item)) ownOn[FACE] = true;
        if (ownBack[BODY] && place(x) == "body" && hasItem(on, x.item)) ownOn[BODY] = true;
    }
    for (const Worn& y : on) {
        if (hasItem(want, y.item)) continue;
        // 1.2.0: one skin tone: the one asked for (a look's own skin tone goes when another one went on)
        if (y.cat == kSkin && std::any_of(want.begin(), want.end(), [&on](const Worn& x) { return x.cat == kSkin && hasItem(on, x.item); })) {
            off.push_back(y.item);
            continue;
        }
        const bool face = isFace(y.cat), bdy = isBody(y);
        if ((face && keep[FACE]) || (bdy && keep[BODY])) continue;
        const std::string pl = place(y);
        const bool replaced = std::any_of(want.begin(), want.end(), [&](const Worn& x) { return place(x) == pl && hasItem(on, x.item); });
        // (the head, eyes, teeth, lashes and eyecaps: make-up and brows they picked stay)
        const bool stray = (face && ownOn[FACE] && (isHead(y.cat) || in(kFaceShape, y.cat))) || (bdy && ownOn[BODY]);
        if (replaced || stray || (lookWanted && !face && !bdy && !g_whole && !saveSeesTo(y))) off.push_back(y.item);
    }
    for (uint32_t it : off) metaped::removeItem(me, it, nullptr);
    if (lookWanted) {  // kept with the look: the game builds it this way again
        std::vector<Worn> add;
        for (const Worn& x : want)
            if (hasItem(on, x.item)) add.push_back(x);
        wearlook::setChanges(me, add, off);
        // 1.3.4 (Ednight's picture and log, 20:34: a body type with Mandy's face and body on Jason in a mission, no torso or
        // arms): the look's own clothes came off piece by piece and Jason's shorts and shirt were refused on her body, so
        // the parts of the body the game had hidden under her clothes stayed hidden. The look is built again as a whole
        // with what's on now (the game decides again what clothes hide), as the Wardrobe does after a change over a look.
        // Not the build from the story record (a mission keeps that from running): this one runs in a mission too.
        if (g_loading.on) g_buildOwed = g_buildOwed || !g_whole || !off.empty() || !add.empty();  // 1.3.9: once, with everything of the save on (a clone in their look as it is needs none)
        else if (!off.empty() || !add.empty()) {
            step("Building the look with your clothes");
            wardrobe::rebuildKeeping(me, util::fmt("%s's look after the swap", whoName(w)).c_str());
            me = game::me();
        }
    }
    // a swapped body's shape (chest, hips, belly...): their body controls as Body Shape's values; your own sliders back
    // with your own body
    const Part& wasBody = L.now.part[BODY];
    // 1.3.8 (Nate's log: their body layers "didn't go on", then the sizes matched to hers at 100%): their sizes go on only
    // with their body. Body layers that didn't go on leave your own sizes as they are.
    bool bodyIn = true;
    // (not for a body matched on your own: there the sizes are the swap, on the body you have; Nate's Localsexy code at
    // 00:06 had its sizes left off by this check, twice)
    if (body.on() && !body.byLook && !body.matched) {
        std::vector<Worn> nowOn;
        metaped::worn(me, &nowOn, nullptr);
        for (const Worn& x : want)
            if (ofKind(BODY, x) && x.cat != kSkin && metaped::buildPart(x.cat) && !hasItem(nowOn, x.item)) bodyIn = false;
        if (!bodyIn) util::log("swap: %s's body layers didn't go on: their sizes left off too", whoName(w));
    }
    // 1.3.9: the same body put on again (a face change, a load, the game built them again) keeps the sliders as they are
    // now: matching it again undid every edit made since the swap
    if (body.on() && !body.shape.empty() && bodyIn) {
        if (!keepsSliders(wasBody, body)) {
            bodyshape::matchBody(bodyFrom(body.shape), whoKey(w));
            if (!g_loading.on) bodyshape::noFit(whoKey(w));  // 2.0.1: (a save brings its own)
        }
        else util::log("swap: %s's body stays on: the Body Shape sliders are left as they are", body.name.c_str());
        if (!body.sliders.empty()) bodyshape::setBodyText(body.sliders, whoKey(w));  // an Undo step's own edits
    } else if (wasBody.on() && !wasBody.prev.empty()) bodyshape::setBodyText(wasBody.prev, whoKey(w));
    // your hair as it was (colour and all), now and for a while after (the game can build it again in a moment)
    if (g_whole) hairWant.clear();  // 1.3.9: a full swap keeps their hair
    fixHair(me, hairWant, "after the swap");
    // 1.3.8: a hair the game refused to put back leaves you with the last hairstyle you picked, never with none
    if (!itsHair && !wardrobe::hairBackIfNone(me, "after the swap"))  // 1.3.9: a save's own hair is still to come
        util::notify("Your hair didn't go back on. Pick a hairstyle in the Wardrobe, or Undo.");
    L.hairWant = hairWant;
    L.hairUntil = util::now() + 20.0;
    L.hairFixes = 0;
    WAIT(0);
    metaped::worn(me, &on, nullptr);
    std::string missing;
    for (int k = 0; k < 2; ++k)
        for (const Worn& x : want)
            if (ofKind(k, x) && !hasItem(on, x.item)) {
                if (x.cat == kSkin) util::log("swap: the skin tone %08X didn't go on", x.item);
                else missing = thing(k);
                if (isHead(x.cat) || metaped::buildPart(x.cat)) g_coreMissing = true;
            }
    if (!lookWanted) L.mine.clear();
    else if (g_whole || (g_loading.on && g_loading.clothes)) L.mine = on;  // 1.3.9: what was on before isn't coming back (Undo has it)
    else L.mine = mine;
    L.placed.clear();
    for (int k = 0; k < 2; ++k)
        for (const Worn& x : want)
            if (ofKind(k, x) && x.cat != kSkin && hasItem(on, x.item)) L.placed.push_back(x.item);
    if (!missing.empty()) {
        // 1.2.0: kept as it is, nothing said and nothing put back by itself (Nate: "let players do what they want. and if
        // they fuck up theres the undo button"): Undo steps back to before it
        util::log("swap: %s's %s didn't fully go on as asked (%d pieces failed): kept, Undo steps back", whoName(w), missing.c_str(), failed);
        // 1.3.8: said by change(), after it's taken back
    }
    if (failed) util::log("swap: %d of %s's pieces didn't go back on", failed, whoName(w));
    g_composeFailed = failed;
    {  // Clothes of yours that didn't stay on. A piece can show a moment late, so it's looked for again (up to 1.5 s) and put
       // on once more before anything is said; and it's only said when the body changed (that's when clothes may not fit:
       // build 7 said it when an outfit + body went on the same body it was saved on).
        auto lostNow = [&mine](const std::vector<Worn>& now) {
            std::vector<Worn> out;
            for (const Worn& x : mine)
                if (metaped::listable(x.cat) && !metaped::hair(x.cat) && !hasItem(now, x.item)) out.push_back(x);
            return out;
        };
        const Part& wb0 = L.now.part[BODY];
        // 1.2.0: only when the body (or a look) changed: a face swap doesn't touch the clothes, and the wait made it slow
        const bool bodyMoved = !g_whole && !(g_loading.on && g_loading.clothes) &&  // 1.3.9: the save's own clothes come next; a full swap's are on (yours went back over them)
                               (lookWanted || oursWas || wb0.model != body.model || wb0.matched != body.matched);
        std::vector<Worn> lost = bodyMoved ? lostNow(on) : std::vector<Worn>{};
        for (const double until = util::now() + 1.5; !lost.empty() && util::now() < until;) {
            WAIT(100);
            metaped::worn(me, &on, nullptr);
            lost = lostNow(on);
        }
        if (!lost.empty()) {
            wearBatch(me, lost);
            WAIT(100);
            metaped::worn(me, &on, nullptr);
            lost = lostNow(on);
        }
        const Part& wb = L.now.part[BODY];
        const bool bodyChanged = wb.model != body.model || wb.matched != body.matched;
        if (!lost.empty()) {
            std::string what;
            for (const Worn& x : lost) what += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
            util::log("swap: %zu clothing pieces didn't stay on%s:%s", lost.size(), bodyChanged ? " (new body)" : " (same body: not said)", what.c_str());
        }
        // 1.2.0: nothing said (Nate: no limits, no errors): Undo puts them back
    }
    if (!lookWanted && wearlook::lookOn(me) && oursWas) wearlook::setChanges(me, {}, {});
    L.now = s;
    for (Part& p : L.now.part) p.fresh = false, p.sliders.clear();
    L.now.part[BODY].fresh = body.on() && !bodyIn;  // its layers didn't go on, so its shape hasn't either: it does once they do
    L.paused = false;
    save();
    return true;
}

// Worker: a body type's hair, make-up, brows, nails and tattoos on lead w, each in place of what's in its place now.
// Pieces made for the other body (Jason's beard on Lucia) are left out. How many went on.
}  // namespace
bool bodyHairCat(uint32_t cat);  // below
namespace {
void holdBodyHair(int w, const std::vector<Worn>& pieces);  // below
// whole (1.3.9, Nate: "should save exactly as what is on"): the save holds everything of that kind they had, so what it
// doesn't have comes off (another person's beard, tattoos or makeup stayed on).
int applyStyle(int w, std::vector<Worn> style, bool whole = false) {
    Lead& L = g_lead[w];
    Ped me = game::me();
    outside::replace(outside::instead(w, me, style), &style);
    const int g = metaped::bodyGender(me);
    // 1.3.9: a style or tattoo of the game's people picked with Both Genders on goes by the other body's key: it's this body's all
    // the same when the save was made on it (the rest of it has this body's keys), and not one from Jason's save on Lucia
    const bool onThis = std::any_of(style.begin(), style.end(), [g](const Worn& x) { return keyed(x) && x.key.gender == g && !wardrobe::peoplesPiece(x.item); });
    std::vector<Worn> want, stay;  // stay (1.3.9): worn when it was saved, with no key: never put on, never taken off
    for (const Worn& x : style)
        if (!keyed(x)) stay.push_back(x);
        else if (g < 0 || x.key.gender < 0 || x.key.gender == g || (onThis && wardrobe::peoplesPiece(x.item))) want.push_back(x);
        else util::log("swap: %08X (%s) of the body type is made for the other body: left out", x.item, metaped::name(x.cat).c_str());
    if (want.empty() && !whole) return 0;
    step("Putting on the hair, make-up and the rest");
    stall::at("putting on the hair, make-up and the rest");
    if (whole) wardrobe::layersWanted(me, want);
    std::vector<Worn> wasOn;
    metaped::worn(me, &wasOn, nullptr);
    int failed = wearBatch(me, want);
    if (failed > 0 && wearlook::lookOn(me)) {  // 1.3.1: refused over a look put on in this session: built afresh in it, as a load does
        std::string why;
        if (wearlook::rebuildInLook(&why)) {
            me = game::me();
            failed = wearBatch(me, want);
        } else {
            // 1.3.4 (Ednight's log, 20:34:05: "not built afresh in the look: a mission runs", then 33 of 39 pieces didn't go
            // on): in a mission the look is built again as a whole where it stands instead, and the pieces tried again
            util::log("swap: not built afresh in the look: %s: built as a whole where it stands instead", why.c_str());
            if (wearlook::bake(me)) {
                me = game::me();
                failed = wearBatch(me, want);
            }
        }
    }
    WAIT(0);
    std::vector<Worn> on;
    metaped::worn(me, &on, nullptr);
    for (const Worn& y : on) {  // what was in a place the body type's pieces took
        if (!styleCat(y.cat) || hasItem(want, y.item) || hasItem(stay, y.item)) continue;
        const std::string pl = place(y);
        if (std::any_of(want.begin(), want.end(), [&](const Worn& x) { return place(x) == pl && hasItem(on, x.item); }))
            metaped::removeItem(me, y.item, nullptr);
    }
    if (whole) {
        metaped::worn(me, &on, nullptr);
        bool style2 = false, colour = false;  // it has a hairstyle, and a colour for it
        std::vector<Worn> bodyHair;
        for (const Worn& x : want) {
            const bool head = wardrobe::headHair(x.item, x.cat), col = wardrobe::hairColourPiece(x);
            style2 = style2 || (head && !col && hasItem(on, x.item)), colour = colour || (head && col);
            if (bodyHairCat(x.cat)) bodyHair.push_back(x);
        }
        std::string off;
        for (const Worn& y : on) {
            if (!y.item || !styleCat(y.cat) || hasItem(want, y.item) || hasItem(stay, y.item) || std::any_of(want.begin(), want.end(), [&y](const Worn& x) { return keyed(x) && uint32_t(x.key.lo) == y.item; })) continue;
            const bool head = wardrobe::headHair(y.item, y.cat), col = wardrobe::hairColourPiece(y);
            if (!(head ? style2 && (!col || !colour) : col ? false : bodyHairCat(y.cat) || (wardrobe::selfPiece(y.item, y.cat) && !wardrobe::naturalPiece(y.item, y.cat)))) continue;
            const std::string pl = place(y);  // its own piece for that place was refused: what was there stays
            if (std::any_of(want.begin(), want.end(), [&](const Worn& x) { return place(x) == pl && !hasItem(on, x.item); })) continue;
            if (!metaped::removeItem(me, y.item, nullptr)) continue;
            off += util::fmt(" %08X(%s)", y.item, metaped::name(y.cat).c_str());
            wearlook::pieceOff(me, y.item);
        }
        util::log("swap: the body type is whole: what it doesn't have, off:%s", off.empty() ? " nothing" : off.c_str());
        holdBodyHair(w, bodyHair);  // the body hair watch keeps this one now
    }
    wardrobe::picksAs(me, wasOn, style, whole, "the body type");  // 1.3.9: brows, lashes, body hair and skin from the lists
    WAIT(0);
    metaped::worn(me, &on, nullptr);
    L.hairWant = hairOf(L, on);  // the hair held after a swap is this one now
    L.hairUntil = util::now() + 20.0;
    L.hairFixes = 0;
    if ((L.now.part[FACE].byLook || L.now.part[BODY].byLook) && wearlook::lookOn(me)) {  // kept with the look
        L.mine = on;
        for (Worn& x : L.mine)  // 2.0.3: by the save's own key: what's worn often says none, and one in no list of ours had no way back on
            if (const auto k = std::find_if(want.begin(), want.end(), [&x](const Worn& y) { return y.item == x.item; }); !keyed(x) && k != want.end()) x.key = k->key, x.keyAt = k->keyAt;
        compose(w, L.now);
        std::vector<Worn> face;  // 2.0.3: the save's own lipstick, eyeshadow and lashes too: compose leaves a face's to the look, and after a restart they were gone
        metaped::worn(me, &on, nullptr);
        for (const Worn& x : want) if (isFace(x.cat) && hasItem(on, x.item)) face.push_back(x);
        wearlook::keepWorn(me, face);
    }
    util::log("swap: the body type's hair, make-up and the rest on %s: %zu pieces, %d didn't go on", whoName(w), want.size(), failed);
    return int(want.size()) - failed;
}

// 1.1.1: worker: a person's own hair, its colour and strands, by key (read off a hidden ped of their model), for a code
// that names whose face it is but holds no hair (made by the 1.0.0 app). Empty: the game has no key for their hair.
std::vector<Worn> personHair(uint64_t model) {
    std::vector<Worn> v, out;
    const std::function<void(const Ped&)> keys = [&out](const Ped& h) {
        std::vector<Worn> on;
        if (!metaped::worn(h, &on, nullptr)) return;
        for (Worn x : on) {
            if (!x.item || !hairish(x.cat) || hasItem(out, x.item)) continue;
            if (!keyed(x)) {
                metaped::PieceKey pk;
                if (metaped::buildPart(x.cat) || !metaped::pieceKey(h, x.item, &pk, nullptr)) continue;
                x.key = pk, x.keyAt = 0;
            }
            out.push_back(x);
        }
    };
    if (!wearlook::piecesOfModel(model, 0, &v, keys)) wearlook::piecesOfModel(model, -1, &v, keys);
    for (const Worn& x : v)
        if (x.item && hairish(x.cat) && keyed(x) && !hasItem(out, x.item)) out.push_back(x);
    util::log("faces: %s's own hair: %zu pieces by key", modelText(model).c_str(), out.size());
    return out;
}

// ---- What the rows do -------------------------------------------------------------------------------------------------
// UI fiber: Jason or Lucia in their own body, and not in a character's look of someone else's doing. -1: said why.
int leadNow(bool waitTurn = false) {
    const Ped me = game::me();
    const int w = game::lead();
    if (session::ownPed()) return util::notify(session::on() ? "This only works on Jason or Lucia, and in ZexM you're neither." : "This only works on Jason or Lucia. Go back to them first."), -1;  // 1.4.1
    if (w < 0 || !game::exists(me)) return util::notify("Face and Body Swap work on Jason or Lucia. Go back to your story character first."), -1;
    if (game::leadOfModel(game::modelOf(me)) != w) return util::notify("Face and Body Swap work on %s in their own body.", whoName(w)), -1;
    // 1.2.0: a character look on them (not one of ours) no longer stops a swap or a code's face and body: it's taken off
    // first (run), so the code just works
    if (g_working && !waitTurn) return util::notify("One moment: the last swap is still going on."), -1;  // other jobs: it waits its turn
    return w;
}
// waitTurn: queued after a swap that's still going on (a body type put on while the last one, or the watcher, works)
// instead of refused.
// 1.3.9: another mod built the lead afresh over what was just picked (outside.cpp): how to do that again, whole, once it's
// done with them. Nothing set: the swap as it stands goes back on.
struct Redo {
    double from = -1e9, ended = -1e9;  // ended: when its job was done (-1e9 not yet)
    std::function<void()> fn;
};
Redo g_redo[2];
// beta 25: another mod built them again after what's going on now was picked, and all of it goes on (or their own look) once it's done.
bool goesOnAfter(int w) { return (w == 0 || w == 1) && g_redo[w].fn && outside::struck(w) >= g_redo[w].from; }
int g_redoDepth = 0;  // a save's own jobs run: the save says how
bool g_redoing = false;  // it goes on again after another mod: nobody picked it just now
std::vector<Worn> g_lastClothes[2];  // the clothes of the outfit put on last, while that's what was picked last
void redoIs(int w, std::function<void()> fn) {
    if (w >= 0 && !g_redoDepth) g_redo[w].fn = std::move(fn);
}
void run(const char* label, const std::string& title, std::function<void(int w)> fn, bool waitTurn = false) {
    const int w = leadNow(waitTurn);
    if (w < 0) return util::log("faces: \"%s\" not started (the notice says why)", label);
    if (!g_prefetching) library::lookBefore(w);  // beta 23
    if (!g_redoDepth) g_redo[w] = Redo{util::now(), -1e9, nullptr}, g_lastClothes[w].clear();
    if (!g_redoing) outside::picked(w);
    g_working = true;
    omui::working(title, g_prefetching ? "Getting ready" : "Starting");
    if (!jobs::post(label, [w, fn, title, what = std::string(label)] {
            const Ped me = game::me();
            g_title = title;
            if (game::exists(me) && game::lead() == w) {
                failsafe::beforeChange("Face & Body Swap");
                const Lead& L = g_lead[w];
                if (wearlook::lookOn(me) && !L.now.part[FACE].byLook && !L.now.part[BODY].byLook) {  // 1.2.0 (leadNow)
                    step("Taking the character look off");
                    wearlook::takeOff(nullptr, false);
                    util::log("faces: a character look was on: taken off first");
                }
                knowOwn(w, game::me());
                fn(w);
            } else {
                util::log("faces: \"%s\" skipped: the character changed before it started", what.c_str());
            }
            g_title.clear();
            omui::working("");
            g_working = false;
            g_redo[w].ended = util::now();
            ui::refresh();
        }))
        g_working = false, omui::working("");
}
// A face and a body that both only come with their whole look, from two different people: the body is matched on the
// character's own body instead (its shape by the sliders, its skin tone by key). Once that clash is gone (their face is
// their own again, or from someone whose face goes on by key), a matched body is their real one again.
// The same when a body only comes with their whole look and your own face has no key to go back on over it (the look's
// face would stay: build 4 swapped the face, not the body).
void resolveMix(int w, State& s) {
    const Lead& L = g_lead[w];
    const Part& f = s.part[FACE];
    Part& b = s.part[BODY];
    const Part& was = L.now.part[BODY];
    const bool ownFaceKnown = !directPart(FACE, ownDonor(L.own[FACE])).empty();
    const bool clash = b.on() && (b.byLook || b.matched) &&
                       ((f.on() && f.byLook && f.model != b.model) || (!f.on() && !ownFaceKnown));
    if (clash && !b.matched) b.matched = true, b.byLook = false, b.pieces = b.skin;
    else if (!clash && b.matched) b.matched = false, b.byLook = true, b.pieces.clear();
    // every body swap takes their shape by Body Shape's values: your sliders from before are kept for the way back
    if (b.on() && !b.shape.empty()) b.prev = was.on() && !was.prev.empty() ? was.prev : bodyshape::bodyText(whoKey(w));
    else b.prev.clear();
}
// Worker: lead w to `s`, with an Undo step. true: done.
bool change(int w, State s, bool withClothes = false) {
    Lead& L = g_lead[w];
    State was = L.now;
    if (Part& b = was.part[BODY]; b.on() && !b.shape.empty()) b.sliders = bodyshape::bodyText(whoKey(w));  // 1.3.9: Undo brings the edits back too
    std::vector<Worn> hairWas;
    if (withClothes) {  // 1.3.9: all of them changes: all of what's on now comes back with Undo
        metaped::worn(game::me(), &was.worn, nullptr);
        hairWas = hairOf(L, was.worn);
    }
    // 1.3.9: taken back, it's no save going on and nobody's whole look: your own things go back on, and it's built there and then
    auto takeBack = [&] {
        const bool whole = std::exchange(g_whole, false);
        const Loading loading = std::exchange(g_loading, Loading{});
        State s0 = was;
        if (!s0.worn.empty() && (s0.part[FACE].byLook || s0.part[BODY].byLook)) L.mine = std::move(s0.worn);
        s0.worn.clear();
        const bool ok = compose(w, s0);
        g_whole = whole, g_loading = loading, g_buildOwed = false;
        return ok;
    };
    // beta 23: a flip makes no steps, and a swap that makes them somebody else (or themselves again) is the other look from here on
    const auto isOther = [&] {
        if (library::flippingNow()) return true;
        const State& n = L.now;
        const bool person = n.part[FACE].model != was.part[FACE].model || n.part[BODY].model != was.part[BODY].model;
        return library::lookMoved(w, n.part[FACE].on() && n.part[BODY].on(), n.part[FACE].on() || n.part[BODY].on(), person);
    };
    resolveMix(w, s);
    if (!compose(w, s)) return false;  // 1.2.0: a part that only partly went on stays as it is: an Undo step like any change
    // 1.3.8 (Nate's logs with only our mod: a face swap with 9 of Lucia's own pieces refused, then a body swap stacked on
    // that broken Lucia, then a restore from it): a swap the game refused pieces of is taken back at once, so you're as
    // you were, and the next change starts from a whole character
    // only when the face or body asked for isn't there (its head, its body layers): a few small pieces refused (a lash,
    // a nail) leave a swap that worked (Nate's log on 5df2d13: 1 and 5 refused, "it worked")
    if (g_composeFailed > 0 && g_coreMissing && !g_noTakeBack) {
        const int refused = g_composeFailed;
        const bool back = takeBack();
        const bool whole = back && g_composeFailed == 0;
        util::log("swap: %d pieces refused: taken back to how %s was: %s", refused, whoName(w), whole ? "ok" : "NOT fully");
        g_composeFailed = refused;  // no tick
        // 1.3.9: their body came only with their head. It's tried once more as their shape and skin tone on your own body
        // (Body Swap's matched way), which keeps your head
        if (whole && g_ownHeadRefused && s.part[BODY].on() && !s.part[FACE].on() && !s.part[BODY].matched) {
            State m = s;
            Part& b = m.part[BODY];
            b.matched = true, b.byLook = false, b.pieces = b.skin;
            util::log("swap: %s's body tried again as their shape and skin tone on %s's own body", b.name.c_str(), whoName(w));
            if (compose(w, m) && g_composeFailed == 0) {
                if (!isOther()) {
                    L.undo.push_back(was);
                    if (L.undo.size() > 30) L.undo.erase(L.undo.begin());
                    library::noteSwap(w, withClothes, withClothes ? hairWas : L.hairWant);
                }
                util::notify("%s's body only comes with their head in the game, so you have their shape and skin tone on your own body.", b.name.c_str());
                return true;
            }
            const bool again = takeBack() && g_composeFailed == 0;
            util::log("swap: the matched body didn't fully go on either: taken back: %s", again ? "ok" : "NOT fully");
            g_composeFailed = refused;
            if (!again) return util::notify("The swap didn't go on and %s couldn't be put fully back. Don't save the game: load an earlier save.", whoName(w)), false;
        }
        if (whole) {
            util::notify("The swap didn't go on: the game refused %d pieces, so %s is back as before.", refused, whoName(w));
            return false;
        }
        util::notify("The swap didn't go on and %s couldn't be put fully back. Don't save the game: load an earlier save.", whoName(w));
        return false;
    }
    if (g_composeFailed > 0) util::log("swap: %d small pieces refused, the face and body asked for are on: kept", g_composeFailed), g_composeFailed = 0;
    if (isOther()) return true;
    L.undo.push_back(was);
    if (L.undo.size() > 30) L.undo.erase(L.undo.begin());
    library::noteSwap(w, withClothes, withClothes ? hairWas : L.hairWant);  // the hair held through the change: the hair from before it  // 1.2.0: one Undo step (a clone's clothes in it too)
    return true;
}
// Worker: a person's face or body as a part (direct, or through their look). `live`: a ped in the world, exactly as they
// are (Nearest Person). false: said why.
// 1.3.1: the look of `model` a ped in the world wears (the look whose head is the one on them), -1 not found. Only looks
// whose files are in are tried (the one they wear is among them), each read off a hidden ped (a second or so).
// 1.3.2: for a body too (Hannah's log: a body put on by key from a person in the street, then shirts with "no torso
// underneath or broken textures"), and the look picked by the most pieces in common (their head first for a face, their
// body layers for a body), from the looks whose files are in.
// 1.3.9 (Nate: "when cloning a ped it takes a little while"): all of them read off one hidden ped, which then stays as the one
// that holds the look's files (each had a ped of its own, about 0.9 s, and one more was made for the files).
// liveKeyless: what they wear that the game has no key for (a clone): only their look brings those, so the look with their
// head that has them is looked for, up to 3 looks further.
const std::vector<Worn>* liveKeyless = nullptr;
int lookOfLive(int w, const Ped& ped, uint64_t model, const Donor& live, int k = FACE) {
    uint32_t head = 0;
    std::vector<uint32_t> body;
    for (const Worn& x : live.pieces) {
        if (isHead(x.cat)) head = x.item;
        else if (isBody(x) && x.cat != kSkin) body.push_back(x.item);
    }
    if ((k == FACE && !head) || (k == BODY && body.empty() && !head) || !game::exists(ped)) return -1;
    std::vector<int> idx;
    if (!looks::loaded(ped, &idx) || idx.empty()) return -1;
    // 1.3.9 (Nate's log, 25 Dec 22:00:41: the first 12 of the looks near him read, 4.5 s, and not one was theirs): all of them,
    // each only as far as its head
    step("Finding the look they wear");
    int best = -1, bestScore = 0, since = 0;
    bool sure = false;
    wearlook::readLooks(model, idx, [&](int i, const std::vector<Worn>& v) {
        const bool headHit = head && hasItem(v, head);
        int hits = 0;
        for (uint32_t b : body) hits += hasItem(v, b) ? 1 : 0;
        int score = (headHit ? 10000 : 0) + hits * 100;
        size_t only = 0;
        if (k == FACE && headHit && liveKeyless)
            for (const Worn& x : *liveKeyless) only += hasItem(v, x.item) ? 1 : 0;
        if (score + int(only) > bestScore) bestScore = score + int(only), best = i;
        sure = headHit && (k == FACE || hits == int(body.size())) && (!liveKeyless || only == liveKeyless->size());
        if (bestScore >= 10000) ++since;
        return sure || since > 3;
    }, w, head);
    // a face: only the look with their head; a body: the one with most of their body layers
    return bestScore >= (k == FACE ? 10000 : 100) ? best : -1;
}
const Ped* liveLookPed = nullptr;  // set while partOf reads a ped in the world (lookOfLive)
bool partOf(int w, int k, uint64_t model, Part* out, const Donor* live = nullptr) {
    const models::Model* m = models::find(models::PEDS, model);
    const std::string name = m ? personName(m->name) : "them";
    // 1.2.0: anyone's face or body on anyone (Nate: "remove the limitation entirely"): Undo steps back
    if (!live && sexOf(model) != sexOfLead(w)) util::log("swap: %s's %s is made for another body: put on anyway", name.c_str(), thing(k));
    Donor d;
    if (live && !directPart(k, *live).empty()) d = *live;
    else if (live)  // 1.1.4: never a fresh ped of their model in their place: that's someone else's face and build
        return util::notify("Couldn't read this person's own %s exactly, so nothing changed. Try someone else, or pick them by "
                            "name in the list.", thing(k)), false;
    else if (!donor(model, &d, k == BODY)) return util::notify("Couldn't read %s's %s: the game didn't make them. Try again.", name.c_str(), thing(k)), false;
    if (live && live->bodyRead && (!live->body.controls.empty() || live->body.size > 0)) d.body = live->body, d.bodyRead = true;
    Part p;
    p.fresh = true;
    p.model = model, p.id = m ? m->name : "", p.name = name;
    p.pieces = directPart(k, d);
    p.byLook = p.pieces.empty();
    for (const Worn& x : d.pieces)
        if (x.cat == kSkin && keyed(x)) p.skin.push_back(x);
    if (k == FACE && !p.pieces.empty()) p.pieces.insert(p.pieces.end(), p.skin.begin(), p.skin.end());  // their skin tone with their face
    if (k == BODY && d.bodyRead && !d.body.controls.empty()) p.shape = bodyStr(d.body);
    // 1.3.1 (HannahMalviaFX: "when i clone the face it just changes the shape to look somewhat like them but on lucias
    // face. some faces makes the eyes like pop out"): a person in the street's head put on by its key is drawn with the
    // lead's own face on it. Their whole look, put on the way a story character's face is, is drawn as theirs: the look
    // of their model they wear is found (the one whose head is theirs) and that goes on.
    // 1.3.4 (Asgar06 on 1.3.3: "Body swap used to swap just the body; now it swaps the face as well. The swap is also very
    // unstable, takes really long"): a body from a person in the street went on with their whole look since 1.3.2 (their
    // head comes with a look), after reading up to 12 of their model's looks off hidden peds. A body goes on by its keys
    // again, as in 1.3.1; only a face (and Clone, which takes the face's look) looks for the look they wear.
    if (live && liveLookPed && k == FACE) {
        const int idx = lookOfLive(w, *liveLookPed, model, *live, k);
        if (idx >= 0) {
            p.byLook = true, p.look = idx, p.pieces.clear();
            util::log("swap: %s wears look %d of their model: their %s goes on with that look", name.c_str(), idx, thing(k));
        } else if (k == BODY) {
            // 1.3.2: their body layers on yours by key drew clothes with no torso under them: matched on your own body
            // instead (their shape by the sliders, their skin tone)
            p.matched = true, p.byLook = false, p.pieces = p.skin;
            util::log("swap: %s's look couldn't be found among their model's: their body is matched on yours (shape and skin)", name.c_str());
        } else util::log("swap: %s's look couldn't be found among their model's: their %s goes on by key", name.c_str(), thing(k));
    }
    *out = p;
    return true;
}
std::string titleOf(int k, int w, const std::string& name) {
    return util::fmt("Giving %s %s's %s", whoName(w), name.c_str(), thing(k));
}
void saidDone(int w, int k) {
    if (g_composeFailed > 0) return;  // 1.3.8: what didn't go on was said; no tick saying the rest stayed
    const State& s = g_lead[w].now;
    const Part& p = s.part[k];
    if (k == FACE) {
        util::toast("%s has %s's face. Body, hair and clothes stayed.", whoName(w), p.name.c_str());
        if (s.part[BODY].matched) util::toast("%s's body only comes with their whole look, so it's matched on your own body: shape and skin.", s.part[BODY].name.c_str());
    } else if (p.matched)
        util::toast("%s has %s's body, matched on your own as closely as it goes: their shape%s. Their real body only comes with "
                    "their whole look, face and all.", whoName(w), p.name.c_str(), p.skin.empty() ? "" : " and skin tone");
    else util::toast("%s has %s's body. Face, hair and clothes stayed.", whoName(w), p.name.c_str());
}
std::string g_outfitBefore;  // what you wore before the last copy (Put My Outfit Back)
std::string g_outfitWho;
// 1.3.9 (Nate: "an option to fully swap your model with the nearest npc or whatever npc you choose on the list and the
// player can just customize it from there"): all of them from the list, in their own look: face, body, skin, hair and
// clothes. Change anything after; Undo puts you back.
void chooseWhole(uint64_t model) {
    if (session::ownPed() || realNow()) return becomeOwn(model);
    if (!safeFits(model)) return;  // a mission: only somebody whose body is like yours
    const int w0 = game::lead();
    const models::Model* m = models::find(models::PEDS, model);
    const std::string name = m ? personName(m->name) : "them";
    if (w0 < 0) return;
    std::string who0, outfit, why;
    if (wardrobe::serviceCurrent(&who0, &outfit, &why)) g_outfitBefore = outfit, g_outfitWho = who0;
    run("Full swap", util::fmt("Turning %s into %s", whoName(w0), name.c_str()), [model, name](int w) {
        State s = g_lead[w].now;
        Part face, body;
        if (!partOf(w, FACE, model, &face) || !partOf(w, BODY, model, &body)) return;
        face.byLook = true, face.pieces.clear();
        body.byLook = true, body.look = face.look, body.pieces.clear(), body.matched = false;
        s.part[FACE] = face, s.part[BODY] = body;
        g_whole = true;
        const bool ok = change(w, s, true);
        g_whole = false;
        if (ok && g_composeFailed == 0) util::toast("%s is now %s, clothes and all. Change anything from here; Undo puts you back.", whoName(w), name.c_str());
    });
    redoIs(w0, [w0, model, name] {
        run("Full swap", util::fmt("Turning %s into %s", whoName(w0), name.c_str()), [model](int w) {
            const Part& f = g_lead[w].now.part[FACE];
            if (f.byLook && f.model == model) wearlook::putOnAgain();
        });
    });
}
void choose(int k, uint64_t model) {
    const int w0 = game::lead();
    const models::Model* m = models::find(models::PEDS, model);
    run(k == FACE ? "Changing the face" : "Changing the body", titleOf(k, w0, m ? personName(m->name) : "their"), [k, model](int w) {
        State s = g_lead[w].now;
        Part p;
        if (!partOf(w, k, model, &p)) return;
        s.part[k] = p;
        if (change(w, s)) saidDone(w, k);
    });
}
// ---- Nearest Person: the one you aim at, else the one in front of you, else the nearest of your character's sex ----
struct Near { Ped ped; uint64_t model = 0; float dist = 0; bool valid() const { return model != 0; } };
Near g_nearOf[2];  // of your body; anyone (2.0.0 beta 5)
double g_nearAtOf[2] = {-1, -1};
struct { void operator=(double v) { g_nearAtOf[0] = g_nearAtOf[1] = v; } } g_nearAt;
constexpr int kAnySex = 2;
bool fits(const Ped& p, int sex) {
    if (!game::exists(p) || ENTITY::IS_ENTITY_DEAD(p) || p == game::me()) return false;
    const uint64_t model = game::modelOf(p);
    if (!model || game::leadOfModel(model) >= 0) return false;
    // 1.1.4: anyone of the character's sex, also a model the list doesn't know (they were skipped, and someone further
    // away was picked); the sex by their body's key gender when the list can't tell
    const int s = sexOf(model);
    if (sex == kAnySex) return s >= 0 && wearlook::grownBody(model);
    if (s >= 0) return s == sex;
    const int g = metaped::bodyGender(p), mine = metaped::bodyGender(game::me());
    return g >= 0 && mine >= 0 && g == mine;
}
Near nearest(bool any = false) {  // any: men and women
    Near& g_near = g_nearOf[any];
    double& g_nearAt = g_nearAtOf[any];
    if (g_nearAt >= 0 && util::now() - g_nearAt < 0.5 && (!g_near.valid() || game::exists(g_near.ped))) return g_near;
    g_nearAt = util::now();
    g_near = Near{};
    const int sex = any ? kAnySex : sexNow();
    const Ped me = game::me();
    if (sex < 0 || !game::exists(me)) return g_near;
    int how = 0;
    Ped pick = game::aimedPed(&how, false);
    if (!fits(pick, sex) || game::dist(game::coords(pick), game::coords(me)) > 40.f) {
        // 1.1.4: the person in front of you (where the camera looks, within 15 m), not just the nearest: the nearest
        // could be behind you or across the street. The nearest within 25 m only when nobody is in front.
        pick = Ped{};
        const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), fwd = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
        const Vector3 at = game::coords(me);
        float best = 1e9f;
        Ped nearestFit;
        for (const Ped& p : game::nearbyPeds(25.f, 24)) {  // nearest first
            if (!fits(p, sex)) continue;
            if (!game::exists(nearestFit)) nearestFit = p;
            const Vector3 c = game::coords(p);
            const float d = game::dist(c, at);
            const float dx = c.x - cam.x, dy = c.y - cam.y, dz = c.z - cam.z, l = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (d > 15.f || !(l > 0.1f)) continue;
            const float cosA = (dx * fwd.x + dy * fwd.y + dz * fwd.z) / l;
            if (cosA < 0.82f) continue;  // more than about 35 degrees off where you look
            const float score = d * (2.f - cosA);  // near and straight ahead first
            if (score < best) best = score, pick = p;
        }
        if (!game::exists(pick)) pick = nearestFit;
    }
    if (game::exists(pick)) g_near = Near{pick, game::modelOf(pick), game::dist(game::coords(pick), game::coords(me))};
    return g_near;
}
std::string nearText(bool any = false) {
    const Near n = nearest(any);
    if (!n.valid()) return "Nobody close";
    const models::Model* m = models::find(models::PEDS, n.model);
    return util::fmt("%s, %.0f m", m ? personName(m->name).c_str() : "Someone", double(n.dist));
}
void chooseNearest(int k, const Near* who = nullptr) {  // who (2.0.0): someone picked a moment ago, not whoever is nearest now
    g_nearAt = -1;
    const Near n = who ? *who : nearest();
    if (!n.valid())
        return util::notify("Nobody close enough. Walk up to someone (within 25 m), or aim at them, and press Nearest Person again.");
    const models::Model* m = models::find(models::PEDS, n.model);
    const Ped ped = n.ped;
    const uint64_t model = n.model;
    run(k == FACE ? "Changing the face" : "Changing the body", titleOf(k, game::lead(), m ? personName(m->name) : "their"), [k, ped, model](int w) {
        if (!game::exists(ped)) return util::notify("They walked off before the swap started. Walk up to someone and try again.");
        step("Reading them as they are");
        Donor live;
        if (!liveDonor(ped, &live)) return util::notify("Couldn't read them. Walk up to someone else and try again.");
        State s = g_lead[w].now;
        Part p;
        liveLookPed = &ped;
        const bool got = partOf(w, k, model, &p, &live);
        liveLookPed = nullptr;
        if (!got) return;
        s.part[k] = p;
        if (change(w, s)) saidDone(w, k);
    });
}
// 1.1.4: the person in front of you (or the one you aim at) exactly as they are, on you: their face, body, skin tone,
// body shape, hair and its colour, and their clothes. Something to work from: change any of it after, Undo puts your
// face and body back, Put My Outfit Back your clothes.
void cloneNearest(const Near* them = nullptr) {
    if (session::ownPed() || realNow()) return nearestOwn(them);
    g_nearAt = -1;
    const Near n = them ? *them : nearest();
    if (!n.valid())
        return util::notify("Nobody close enough. Walk up to someone (within 25 m), or aim at them, and select Clone Nearest Person again.");
    if (leadNow() < 0) return;
    std::string who0, outfit, why;
    if (wardrobe::serviceCurrent(&who0, &outfit, &why)) g_outfitBefore = outfit, g_outfitWho = who0;
    const Ped ped = n.ped;
    const uint64_t model = n.model;
    const models::Model* m = models::find(models::PEDS, model);
    const std::string name = m ? personName(m->name) : "them";
    struct Who {  // them as they were read: they can walk off while it goes on, and it can be needed again
        bool read = false;
        State s;
        std::vector<Worn> style, clothes, keyless;
    };
    const auto who = std::make_shared<Who>();
    const auto go = [ped, model, name, who](int w, bool again) {
        if (again && !who->read) return;
        if (!again && !game::exists(ped)) return util::notify("They walked off before the clone started. Walk up to someone and try again.");
        // 1.3.9 (Nate: "when cloning a ped it takes a little while ... see if there is anything you can do to lower the time"):
        // their look goes on and stays, where your own hair and clothes went back over it (a build of its own) only for theirs
        // to take their place one by one (another two); then only what they wear otherwise than that look, all of it together,
        // and one build at the end, or none when they wore the look as it is. The way a saved character goes on.
        const double t0 = util::now();
        double last = t0;
        std::string took;  // for the log: how long each part was
        auto done = [&](const char* what) {
            const double t = util::now();
            took += util::fmt("%s%s %.1f s", took.empty() ? "" : ", ", what, t - last);
            last = t;
        };
        if (!again) {
            step("Reading them as they are");
            Donor live;
            if (!liveDonor(ped, &live, &who->style)) return util::notify("Couldn't read them. Walk up to someone else and try again.");
            who->clothes = wardrobe::clothesOf(ped);
            for (const Worn& x : who->clothes) {
                metaped::PieceKey pk;
                if (!keyed(x) && !wardrobe::buildKey(game::me(), x.item, &pk)) who->keyless.push_back(x);
            }
            done("reading them");
            State s = g_lead[w].now;
            Part face, body;
            liveLookPed = &ped, liveKeyless = &who->keyless;
            const bool got = partOf(w, FACE, model, &face, &live) && partOf(w, BODY, model, &body, &live);
            liveLookPed = nullptr, liveKeyless = nullptr;
            if (!got) return;
            done("finding their look");
            if (face.byLook) body.byLook = true, body.look = face.look, body.pieces.clear();  // 1.3.1: all of them, in their look
            s.part[FACE] = face, s.part[BODY] = body;
            who->s = s, who->read = true;
        }
        const State& s = who->s;
        const bool byLook = s.part[FACE].byLook;
        std::vector<Worn> style = who->style;
        const std::vector<Worn>&clothes = who->clothes, &keyless = who->keyless;
        outside::read();
        const std::vector<outside::Instead> nearOnes = outside::instead(w, game::me(), style);
        outside::replace(nearOnes, &style);
        struct Going {
            Going() { g_loading = Loading{}, g_loading.on = g_loading.clothes = g_loading.hair = g_whole = true, g_buildOwed = false; }
            ~Going() { g_loading = Loading{}, g_whole = g_buildOwed = false, wardrobe::loadingSave(false); }
        } going;
        for (const Worn& x : clothes) g_loading.items.push_back(x.item);
        for (const Worn& x : keyless) g_loading.keyless.push_back(x.item);
        if (again ? byLook ? !wearlook::putOnAgain() : !compose(w, s) : !change(w, s, true)) return;
        g_whole = false;
        done(byLook ? "their look on" : "their face and body on");
        if (outside::struck(w) >= t0) return util::log("swap: clone of %s: left there (%s): another mod built %s again in the middle of it", name.c_str(), took.c_str(), whoName(w));
        Ped me = game::me();
        std::vector<Worn> was, on;
        metaped::worn(me, &was, nullptr);
        // their hair, make-up, tattoos and the rest, where they aren't what the look brought
        const int g = metaped::bodyGender(me);
        for (Worn& x : style) {
            if (!keyed(x) || g < 0 || x.key.gender < 0 || x.key.gender == g) continue;
            metaped::PieceKey pk;  // keyed for their body: for this one, as wearBatch does; with none it's left as it is
            if (metaped::pieceKey(me, x.item, &pk, nullptr, uint32_t(x.key.lo >> 32)) || metaped::pieceKey(me, x.item, &pk, nullptr)) x.key = pk, x.keyAt = 0;
            else x.key = metaped::PieceKey{}, x.keyAt = -1;
        }
        const bool same = std::all_of(style.begin(), style.end(), [&](const Worn& x) {
            const auto it = std::find_if(was.begin(), was.end(), [&x](const Worn& y) { return y.item == x.item; });
            if (it != was.end() && std::any_of(nearOnes.begin(), nearOnes.end(), [&x](const outside::Instead& i) { return i.with.item == x.item; })) return true;  // on already, by its key
            return it == was.end() ? !keyed(x) : !keyed(x) || !keyed(*it) || (x.key.lo == it->key.lo && everyLod(x.key).hi == everyLod(it->key).hi);
        }) && std::none_of(was.begin(), was.end(), [&](const Worn& y) { return y.item && styleCat(y.cat) && !hasItem(style, y.item) && (hairish(y.cat) || !wardrobe::naturalPiece(y.item, y.cat)); });
        if (!same) applyStyle(w, style, true), done("hair, make-up and tattoos");
        me = game::me();
        if (std::none_of(style.begin(), style.end(), [](const Worn& x) { return hairish(x.cat); })) {  // they've no hair: nor has the clone
            metaped::worn(me, &on, nullptr);
            for (const Worn& y : on)
                if (y.item && hairish(y.cat) && metaped::removeItem(me, y.item, nullptr)) {
                    wearlook::pieceOff(me, y.item);
                    util::log("swap: %s has no hair: %08X (%s) off", name.c_str(), y.item, metaped::name(y.cat).c_str());
                }
        }
        step("Putting their clothes on");
        wardrobe::loadingSave(true);  // together, and built once below
        const int left = wardrobe::copyOutfit(clothes, name);
        wardrobe::loadingSave(false);
        done("clothes");
        me = game::me();
        metaped::worn(me, &on, nullptr);
        const bool changed = on.size() != was.size() || !std::all_of(on.begin(), on.end(), [&was](const Worn& x) { return hasItem(was, x.item); });
        if (changed || g_buildOwed || !wearlook::lookOn(me)) {
            step("Building the look");
            if (wearlook::lookOn(me)) {  // all of it kept with the look
                on.erase(std::remove_if(on.begin(), on.end(), [](const Worn& x) { return isFace(x.cat) || isBody(x); }), on.end());
                wearlook::keepWorn(me, on);
            }
            wardrobe::rebuildKeeping(me, util::fmt("clone of %s", name.c_str()).c_str());
            me = game::me();
            done("building");
        }
        g_buildOwed = false;
        if (std::any_of(style.begin(), style.end(), [](const Worn& x) { return metaped::name(x.cat) == "hair"; })) wardrobe::hairBackIfNone(me, "after the clone");  // refused: never with none
        metaped::worn(me, &on, nullptr);
        Lead& L = g_lead[w];
        learnHair(L, on);
        L.hairWant = hairOf(L, on);
        L.hairUntil = util::now() + 20.0;
        L.hairFixes = 0;
        if ((L.now.part[FACE].byLook || L.now.part[BODY].byLook) && wearlook::lookOn(me)) L.mine = on;
        std::string notOn;
        for (const std::vector<Worn>* v : {&clothes, static_cast<const std::vector<Worn>*>(&style)})
            for (const Worn& x : *v)
                if (!hasItem(on, x.item)) notOn += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
        util::log("swap: clone of %s: %.1f s in all: %s", name.c_str(), util::now() - t0, took.c_str());
        util::log("swap: clone of %s: %zu clothes and %zu of hair, make-up, tattoos and the like; not on:%s", name.c_str(), clothes.size(), style.size(), notOn.empty() ? " nothing" : notOn.c_str());
        if (left > 0) util::log("swap: clone of %s: %d of their clothing pieces didn't go on", name.c_str(), left);
        if (!again) util::toast("%s is a clone of %s. Undo puts you back.", whoName(w), name.c_str());
    };
    const std::string title = util::fmt("Cloning %s", name.c_str());
    run("Cloning someone", title, [go](int w) { go(w, false); });
    redoIs(game::lead(), [go, title] { run("Cloning someone", title, [go](int w) { go(w, true); }); });
}
// 1.2.0: after Back to My Own Face / Body, that part exactly as the game makes it: their own pieces from a fresh ped of
// their model, by key, every piece of someone else's in that part off (Nate: the eyes stayed wrong), and their own skin
// tone unless a swapped body (with Apply Their Skin Tone) still brings one (it didn't change back).
void ownPartExactly(int w, int k) {
    Lead& L = g_lead[w];
    const Ped me = game::me();
    if (!gameOwn(w, me, nullptr)) return;
    step(k == FACE ? "Putting their own eyes, teeth and skin back" : "Putting their own body and skin back");
    std::vector<Worn> want;
    for (const Worn& x : L.own[k])  // the face's head, eyes, teeth, lashes and eyecaps (make-up and brows they picked stay)
        if (k == BODY || isHead(x.cat) || in(kFaceShape, x.cat) || x.cat == kSkin) want.push_back(x);
    const Part& body = L.now.part[BODY];
    const bool theirSkin = body.on() && g_bodySkin;
    want.erase(std::remove_if(want.begin(), want.end(), [](const Worn& x) { return x.cat == kSkin; }), want.end());
    if (!theirSkin)
        for (const Worn& x : L.own[BODY])
            if (x.cat == kSkin) want.push_back(x);
    {  // the same piece in someone else's version (keyed for their body) comes off first, so theirs goes on
        std::vector<Worn> now;
        metaped::worn(me, &now, nullptr);
        for (const Worn& x : want)
            for (const Worn& y : now)
                if (y.item == x.item && keyed(x) && keyed(y) && !sameKey(x, y)) metaped::removeItem(me, y.item, nullptr);
    }
    wearBatch(me, want);
    WAIT(0);
    std::vector<Worn> on;
    metaped::worn(me, &on, nullptr);
    const bool partOn = std::any_of(want.begin(), want.end(), [&](const Worn& x) {
        return (k == FACE ? isHead(x.cat) : place(x) == "body") && hasItem(on, x.item);
    });
    const bool skinOn = std::any_of(want.begin(), want.end(), [&](const Worn& x) { return x.cat == kSkin && hasItem(on, x.item); });
    int gone = 0;
    for (const Worn& y : on) {
        if (hasItem(want, y.item)) continue;
        const bool shapePart = k == FACE ? isHead(y.cat) || in(kFaceShape, y.cat) : isBody(y);  // make-up and brows stay
        const bool other = y.cat == kSkin ? skinOn : partOn && shapePart;
        if (other) metaped::removeItem(me, y.item, nullptr), ++gone;
    }
    util::log("swap: %s's own %s as the game makes it: %zu pieces, %d of someone else's off", whoName(w), thing(k), want.size(), gone);
}
void backToOwn(int k) {
    const int w0 = game::lead();
    if (w0 >= 0 && library::lookSlot(w0) == 1 && !g_lead[w0].now.part[1 - k].on()) return library::flipLook();  // beta 23: nothing of the ped is left then: Jason or Lucia as they were left
    run(k == FACE ? "Back to your own face" : "Back to your own body", util::fmt("Giving %s their own %s back", whoName(w0), thing(k)), [k](int w) {
        State s = g_lead[w].now;
        if (!s.part[k].on()) return util::toast("%s already has their own %s.", whoName(w), thing(k));
        s.part[k] = Part{};
        if (!change(w, s)) return;
        if (!s.part[BODY].byLook && !s.part[FACE].byLook) ownPartExactly(w, k);  // over a look, the look's own stays
        util::toast("%s's own %s is back.", whoName(w), thing(k));
    });
}
void undo() { library::undoLast(); }  // 1.2.0: one Undo for every change (library.cpp)
}  // namespace
// 1.2.0: the swap step library::undoLast came to: the face and body before it (the 1.1.x Undo), and for a clone the
// clothes before it too
void undoSwap(const std::vector<metaped::Worn>& clothes, const std::vector<metaped::Worn>& hair) {
    run("Undo", "Undoing the last swap", [clothes, hair](int w) {
        Lead& L = g_lead[w];
        if (!L.undo.empty()) {
            State s = L.undo.back();
            if (!s.worn.empty()) L.mine = std::move(s.worn);  // 1.3.9: what was on before a clone, its own tattoos and clothes too
            s.worn.clear();
            if (!compose(w, s)) return util::toast("Couldn't undo the swap. Reset to Original Lucia / Jason puts your own back.");
            L.undo.pop_back();
        } else {
            util::log("undo: no swap step kept for %s (Reset to Original or a load cleared it)", whoName(w));
        }
        if (!hair.empty()) {  // 1.2.0: the hair from before the swap (a clone's or a code's hair went on after it)
            step("Putting your hair back");
            fixHair(game::me(), hair, "undo");
            L.hairWant = hair;
            L.hairUntil = util::now() + 8.0;
            L.hairFixes = 0;
        }
        if (!clothes.empty()) {
            step("Putting your clothes back");
            wardrobe::clothesBack(game::me(), clothes);
        }
        util::toast("Undone.");
    });
}
namespace {
// UI fiber, every frame: the person under the people page's selection is read ahead once you stay on them a moment
// (0.6 s), so picking them is quick. One at a time, and not while anything else runs.
void ownKeep();  // below: what ZexM had you as, for the way back
void prefetch(double now) {
    if (!ui::isOpen() || g_list < 0 || (ui::currentMenu() != g_list && ui::currentMenu() != g_spList) || g_working || g_prefetching || jobs::busy()) { g_prefRow = -1; return; }
    const int row = ui::selected();
    if (row != g_prefRow) { g_prefRow = row, g_prefSince = now; return; }
    if (row < 0 || row >= int(g_rowKeys.size()) || now - g_prefSince < 0.6 || now < g_prefNext) return;
    const uint64_t key = g_rowKeys[size_t(row)];
    const auto it = g_donor.find(key);
    if (it != g_donor.end() && it->second.read && it->second.bodyRead) return;
    const int w = game::lead();
    const Ped me = game::me();
    if (w < 0 || !game::exists(me) || game::leadOfModel(game::modelOf(me)) != w) return;
    g_prefNext = now + 1.5;
    g_prefetching = true;
    if (!jobs::post("Getting ready", [key] {
            Donor d;
            const std::string was = g_title;
            g_title.clear();  // no card for a read ahead
            if (donor(key, &d, true))  // 1.2.0: their face and body asked for already, so a pick goes on at once
                for (const Worn& x : d.pieces) wardrobe::askPiece(everyLod(x.key));  // (2.0.0 beta 12: not before its kit is in)
            g_title = was;
            g_prefetching = false;
        }))
        g_prefetching = false;
}

// ---- The pages ---------------------------------------------------------------------------------------------------------
bool listedCategory(const std::string& n) { return n.rfind("Animals", 0) != 0 && n.rfind("Player", 0) != 0; }
std::vector<std::string> categories(int sex) {
    std::vector<std::string> out;
    for (const models::Category& c : models::categories(models::PEDS)) {
        if (!listedCategory(c.name)) continue;
        for (int i : c.items) {
            const models::Model& m = models::list(models::PEDS)[size_t(i)];
            if (m.state >= 0 && sexOf(m.key) == sex) { out.push_back(c.name); break; }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        auto rank = [](const std::string& n) { return n == "Story Characters" ? 0 : n == "Celebrities & Cameos" ? 1 : n == "Story Missions" ? 2 : 3; };
        return rank(a) != rank(b) ? rank(a) < rank(b) : a < b;
    });
    return out;
}
void becomeOwn(uint64_t model);  // below: as a ZexM server's own ped
void pickPage(ui::Menu& m) {
    m.title = g_mode == FACE ? "Choose a Face" : g_mode == BODY ? "Choose a Body" : "Choose Someone";
    const int sex = sexNow();
    if (sex < 0) return void(m.info("Play as Jason or Lucia", "People are listed for the character you play."));
    m.action("Search by Name...", "Type part of a name: Valentina, Vicki, bartender...", [] {
        ui::textInput("Search people:", g_search, [](const std::string& s) {
            g_search = util::trim(s);
            g_cat.clear();
            if (!g_search.empty()) ui::push(g_list);
        });
    });
    for (const std::string& c : categories(sex)) m.link(c, g_list, "Everyone in this group.", [c] { g_cat = c, g_search.clear(); });
}
void listPage(ui::Menu& m) {
    m.title = g_search.empty() ? g_cat : "\"" + g_search + "\"";
    const int sex = sexNow();
    if (sex < 0) return void(m.info("Play as Jason or Lucia", "People are listed for the character you play."));
    const std::string q = util::lower(g_search);
    std::vector<std::pair<std::string, uint64_t>> rows;
    for (const models::Category& c : models::categories(models::PEDS)) {
        if ((q.empty() && c.name != g_cat) || !listedCategory(c.name)) continue;
        for (int i : c.items) {
            const models::Model& md = models::list(models::PEDS)[size_t(i)];
            if (md.state < 0 || sexOf(md.key) != sex) continue;
            const std::string shown = personName(md.name);
            if (!q.empty() && util::lower(shown).find(q) == std::string::npos && util::lower(md.name).find(q) == std::string::npos) continue;
            if (std::none_of(rows.begin(), rows.end(), [&md](const std::pair<std::string, uint64_t>& r) { return r.second == md.key; }))
                rows.emplace_back(shown, md.key);
        }
    }
    std::sort(rows.begin(), rows.end());
    // 1.3.9 (Nate's picture: "Bartenderdive" twice with nothing to tell them apart): people shown with the same name are
    // numbered (2, 3...) in a fixed order
    {
        std::map<std::string, int> seen;
        for (auto& r : rows) {
            const int n = ++seen[r.first];
            if (n > 1) r.first += util::fmt(" %d", n);
        }
    }
    g_rowKeys.clear();
    for (const auto& r : rows) g_rowKeys.push_back(r.second);
    for (const auto& r : rows) {
        const uint64_t key = r.second;
        m.action(r.first, g_mode == FACE ? "Select: only the face changes." : g_mode == BODY ? "Select: only the body changes."
                                                                          : "Select: all of them on you, clothes and hair too.",
                 [key] { if (g_mode == 2 || session::ownPed()) chooseWhole(key); else choose(g_mode, key); });
    }
    if (rows.empty()) m.info("Nobody found", q.empty() ? "No one here fits your character." : "Try part of the name.");
}
void swapPage(ui::Menu& m, int k) {
    const int w = game::lead();
    if (session::ownPed())
        return void(session::on() ? m.info("Not in ZexM", "A face or a body by itself only goes on Jason or Lucia. For a whole person, see MP Characters.")
                                  : m.info("Only on Jason or Lucia", "A face or a body by itself only goes on Jason or Lucia. You can be somebody else entirely with Full Swap."));
    if (w < 0) return void(m.info("Play as Jason or Lucia", "Go back to your story character first."));
    const Lead& L = g_lead[w];
    const Part& p = L.now.part[k];
    m.link(k == FACE ? "Choose a Face" : "Choose a Body", g_pick,
           k == FACE ? "Pick anyone in the game. Only the face changes: body, hair and clothes stay yours."
                     : "Pick anyone in the game. Only the body changes: face, hair and clothes stay yours.",
           [k] { g_mode = k; })
        .val([w, k] {
            const Part& q = g_lead[w].now.part[k];
            return q.on() ? q.name + (q.matched ? " (matched)" : "") : std::string("Your own");
        });
    m.action("Nearest Person", k == FACE ? "The person you aim at, else the one in front of you. Walk up to anyone in the world and take their face, exactly as it is."
                                         : "The person you aim at, else the one in front of you. Walk up to anyone in the world and take their body, exactly as it is.",
             [k] { chooseNearest(k); })
        .val([] { return nearText(); });
    if (k == BODY)
        m.toggle("Apply Their Skin Tone", &g_bodySkin, "On: the body you pick brings that person's skin tone. Off: the skin tone "
                 "follows your face, so if your neck and body don't match, turn this off.", [] {
            save();
            const int w = game::lead();
            if (w >= 0 && g_lead[w].now.part[BODY].on())
                run("Skin tone", util::fmt("Changing %s's skin tone", whoName(w)), [](int w) { change(w, g_lead[w].now); });
        });
    if (k == FACE)
        m.toggle("Apply Their Skin Tone", &g_faceSkin, "Off: your own skin tone stays, so the face matches your body. On: the face "
                 "you pick brings that person's skin tone (it may not match your body).", [] {
            save();
            const int w = game::lead();
            if (w >= 0 && g_lead[w].now.part[FACE].on())
                run("Skin tone", util::fmt("Changing %s's skin tone", whoName(w)), [](int w) { change(w, g_lead[w].now); });
        });
    m.action("Undo", "Steps back one change, any change: a swap, clothes, hair, body shape. Up to 30.", [] { undo(); })
        .val([] { return library::undoSteps() ? util::fmt("%zu", library::undoSteps()) : std::string("Nothing yet"); });
    if (p.on()) m.action(k == FACE ? "Back to My Own Face" : "Back to My Own Body", util::fmt("%s's own %s back.", whoName(w), thing(k)), [k] { backToOwn(k); });
    if (L.paused) m.info("Paused", "The game kept putting it back the way it was. Pick it again to try once more.");
    if (k == BODY && p.matched)
        m.info("Matched", util::fmt("%s's real body only comes with their whole look, face and all, so it's matched on your own: their "
                                    "shape and skin tone. Your own sliders come back with your own body.", p.name.c_str()));
}
std::string summary(int k) {
    const int w = game::lead();
    return w < 0 || !g_lead[w].now.part[k].on() ? std::string() : g_lead[w].now.part[k].name;
}
}  // namespace

// 1.3.9 (Hanna: a cloned person's tattoo she couldn't get rid of): a piece taken off Jason or Lucia in the Wardrobe that
// came with a swap or a clone leaves that swap's record too, so the next build, repair or way back doesn't put it on
// again, and saving the character again saves it without. One Undo step puts it back.
void pieceTakenOff(const Ped& p, uint32_t item) {
    const int w = game::leadOfPed(p);
    if (w != 0 && w != 1) return;
    Lead& L = g_lead[w];
    const State was = L.now;
    bool hit = false;
    auto drop = [&](std::vector<Worn>& v) {
        const size_t n = v.size();
        v.erase(std::remove_if(v.begin(), v.end(), [item](const Worn& x) { return x.item == item; }), v.end());
        hit |= v.size() != n;
    };
    for (Part& part : L.now.part) drop(part.pieces);
    const size_t mineWas = L.mine.size();
    drop(L.mine);
    if (!hit) return;
    if (L.now.part[FACE].pieces.size() != was.part[FACE].pieces.size() || L.now.part[BODY].pieces.size() != was.part[BODY].pieces.size()) {
        L.undo.push_back(was);
        if (L.undo.size() > 30) L.undo.erase(L.undo.begin());
    }
    save();
    util::log("swap: %08X taken off %s in the Wardrobe: off the swap's record too (%s)", item, whoName(w), L.mine.size() != mineWas ? "and what they wore under it" : "Undo puts it back");
}
void init() {
    wardrobe::setOnPieceOff(pieceTakenOff);
    load();
    for (int w = 0; w < 2; ++w)  // Keep My Swaps on Load off: each lead goes back to themselves once played
        g_lead[w].dropOnLoad = !g_keepOnLoad && (g_lead[w].now.part[FACE].on() || g_lead[w].now.part[BODY].on());
    for (int w = 0; w < 2; ++w)
        for (int k = 0; k < 2; ++k)
            if (g_lead[w].now.part[k].on()) util::log("swap: %s has %s's %s", whoName(w), g_lead[w].now.part[k].name.c_str(), thing(k));
}

int facePage() {
    if (g_pick < 0) {
        g_pick = ui::create("Choose a Face", "swap_pick");
        g_list = ui::create("People", "swap_list");
        ui::get(g_pick).remember = ui::get(g_list).remember = false;
        ui::get(g_pick).rebuild = [](ui::Menu& m) { pickPage(m); };
        ui::get(g_list).rebuild = [](ui::Menu& m) { listPage(m); };
    }
    if (g_page[FACE] < 0) {
        g_page[FACE] = ui::create("Face Swap", "face_swap");
        ui::get(g_page[FACE]).remember = false;
        ui::get(g_page[FACE]).rebuild = [](ui::Menu& m) { swapPage(m, FACE); };
    }
    return g_page[FACE];
}
int bodyPage() {
    facePage();  // the people pages
    if (g_page[BODY] < 0) {
        g_page[BODY] = ui::create("Body Swap", "body_swap");
        ui::get(g_page[BODY]).remember = false;
        ui::get(g_page[BODY]).rebuild = [](ui::Menu& m) { swapPage(m, BODY); };
    }
    return g_page[BODY];
}
int g_outfitPage = -1;
void outfitRows(ui::Menu& m);
int outfitPage() {
    if (g_outfitPage < 0) {
        g_outfitPage = ui::create("Copy Someone's Outfit", "copy_outfit");
        ui::get(g_outfitPage).remember = false;
        ui::get(g_outfitPage).rebuild = [](ui::Menu& m) { outfitRows(m); };
    }
    return g_outfitPage;
}
std::string faceSummary() { return summary(FACE); }
void swapIds(std::string* face, std::string* body) {
    const int w = game::lead();
    if (session::story()) {  // 2.0.0 beta 5: all of somebody
        const uint64_t model = game::modelOf(game::me());
        const models::Model* m = models::find(models::PEDS, model);
        *face = *body = m ? m->name : modelText(model);
        return;
    }
    for (int k = 0; k < 2; ++k) {
        std::string& out = *(k == FACE ? face : body);
        const Part& p = g_lead[w >= 0 ? w : 0].now.part[k];
        out = w >= 0 && p.on() ? (!p.id.empty() ? p.id : modelText(p.model)) : "";  // never "" for someone not in the list
    }
}
std::string personNow() {
    const int w = game::lead();
    if (session::story()) return pedName();
    if (w < 0) return "";
    const State& s = g_lead[w].now;
    return s.part[BODY].on() ? s.part[BODY].name : s.part[FACE].on() ? s.part[FACE].name : "";
}
std::string nameOfId(const std::string& id) {
    if (id.empty()) return "";
    if (id.size() > 2 && id[0] == '0' && id[1] == 'x') {  // someone who isn't in the list (Nearest Person)
        const models::Model* m = models::find(models::PEDS, strtoull(id.c_str() + 2, nullptr, 16));
        return m ? personName(m->name) : "someone else";
    }
    return personName(id);
}
std::string bodySummary() { return summary(BODY); }

// 1.1.1: a swapped face or body travels whole in a body type and its share code ("face_part" / "body_part"): whose it
// is (the model's key, so people who aren't in the list work too), the exact pieces, skin tone and body controls. Someone
// else's game puts that same face or body on without having to make the person first (1.1.0 codes carried only the
// model's name: a person from Nearest Person who isn't in the list came over as nobody, and anyone else had to be made
// again, so the face could come out different or not at all).
uint64_t modelFromText(const std::string& t) {
    if (t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) return strtoull(t.c_str() + 2, nullptr, 16);
    const models::Model* m = modelByName(t);
    return m ? m->key : 0;
}
json::Value partJson(const Part& p) {
    json::Value v = json::Value::object();
    v.set("model", json::Value::string(modelText(p.model)));
    v.set("id", json::Value::string(p.id));
    v.set("name", json::Value::string(p.name));
    v.set("pieces", json::Value::string(piecesText(p.pieces)));
    if (!p.skin.empty()) v.set("skin", json::Value::string(piecesText(p.skin)));
    if (!p.shape.empty()) v.set("shape", json::Value::string(p.shape));
    if (p.byLook) v.set("bylook", json::Value::boolean(true));
    if (p.byLook && p.look > 0) v.set("look", json::Value::number(p.look));  // 1.3.1 (older versions read look 0)
    if (p.matched) v.set("matched", json::Value::boolean(true));
    return v;
}
// A part from a body type or code, as Face / Body Swap would have made it. false: not one that can go on this character.
bool partFrom(int w, int k, const json::Value* v, Part* out, bool any = false) {  // any (1.4.1): whoever it goes on
    if (!v || v->type != json::Value::Object) return false;
    Part p;
    p.model = modelFromText(v->s("model"));
    if (!p.model) return false;
    const models::Model* m = models::find(models::PEDS, p.model);
    p.id = m ? m->name : v->s("id");
    p.name = v->s("name");
    if (p.name.empty() || p.name.size() > 64) p.name = m ? personName(m->name) : "them";
    p.pieces = piecesFrom(v->s("pieces"));
    p.skin = piecesFrom(v->s("skin"));
    p.shape = v->s("shape");
    p.byLook = v->flag("bylook");
    p.look = std::max(0, std::min(255, int(v->n("look", 0))));
    p.matched = v->flag("matched");
    p.inferred = v->flag("inferred");
    p.fresh = true;
    if (p.pieces.empty() && !p.byLook && !p.matched) return false;
    if (any) return *out = p, true;
    if (sexOf(p.model) >= 0 && sexOf(p.model) != sexOfLead(w)) return false;
    const int g = metaped::bodyGender(game::me());
    for (const Worn& x : p.pieces)
        if (g >= 0 && x.key.gender >= 0 && x.key.gender != g) return false;
    (void)k;
    *out = p;
    return true;
}
// 1.1.1: an outfit + body that holds no face or body swap (saved before they were recorded, or while wearing someone's
// look) still has that person's face and body pieces, by key, in its clothes list ("=item:category:key:..."), and a
// "wear:<model>:<look>" when it was saved in their look. Those go into SHAPE as the face and body to put on (and the
// clothes then go on over them, without the face and body pieces the wardrobe can't put on: "except 22 pieces the game
// wouldn't change"). false: the list has no face or body of anyone.
bool partsFromOutfit(const std::string& list, json::Value* shape) {
    std::vector<Worn> pieces;
    uint64_t model = 0;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.rfind("wear:", 0) == 0) {
            const std::vector<std::string> f = util::split(t.substr(5), ':');
            if (!f.empty()) model = strtoull(f[0].c_str(), nullptr, 16);
            continue;
        }
        if (t.size() < 2 || t[0] != '=') continue;
        const std::vector<std::string> f = util::split(t.substr(1), ':');
        if (f.size() < 5) continue;  // only pieces with their key can go on as a face or body
        Worn x;
        x.item = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
        x.cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
        x.key.lo = strtoull(f[2].c_str(), nullptr, 16);
        x.key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16));
        x.key.gender = atoi(f[4].c_str());
        x.keyAt = x.key.lo ? 0 : -1;
        if (x.item && keyed(x) && (isFace(x.cat) || isBody(x))) pieces.push_back(x);
    }
    const Donor d = ownDonor(pieces);
    const models::Model* m = model ? models::find(models::PEDS, model) : nullptr;
    if (!model) model = 0xFFFFFFFF00000001ull;  // nobody's model is known: the pieces are what's put on
    bool any = false;
    for (int k = 0; k < 2; ++k) {
        Part p;
        p.model = model, p.id = m ? m->name : "", p.name = m ? personName(m->name) : "the saved person";
        p.pieces = directPart(k, d);
        if (p.pieces.empty()) continue;
        if (k == FACE)
            for (const Worn& x : pieces)
                if (x.cat == kSkin && !hasItem(p.pieces, x.item)) p.pieces.push_back(x);
        json::Value v = partJson(p);
        v.set("inferred", json::Value::boolean(true));
        shape->set(k == FACE ? "face_of" : "body_of", json::Value::string(!p.id.empty() ? p.id : modelText(p.model)));
        shape->set(k == FACE ? "face_part" : "body_part", std::move(v));
        any = true;
    }
    util::log("faces: the clothes list holds %zu face and body pieces by key%s: %s", pieces.size(),
              m ? util::fmt(" (in %s's look)", personName(m->name).c_str()).c_str() : "", any ? "they go on as the face and body" : "no whole face or body");
    return any;
}
// 1.1.1: a body type or outfit + body whose code was made by the 1.0.0 desktop app holds no face or body at all: that app
// left out everything it didn't know (whose face and body, the hair and make-up). Its name still says whose they were:
// the menu names a save after who you look like ("Valentina Look 1", "Valentina Body 1"). That person's face goes on, on
// the character's own body. false: the name isn't one the menu gave, or nobody of the character's sex is called that.
bool namedAfterPed(const std::string& name) {  // 2.0.0 beta 28: "Valentina Look 1", as the menu names a save after who you look like
    const std::vector<std::string> words = util::split(util::trim(name), ' ');
    if (words.size() < 3 || words.back().empty() || words.back().find_first_not_of("0123456789") != std::string::npos) return false;
    const std::string& kind = words[words.size() - 2];
    if (kind != "Look" && kind != "Body" && kind != "Outfit") return false;
    std::string who;
    for (size_t i = 0; i + 2 < words.size(); ++i) who += (who.empty() ? "" : " ") + words[i];
    if (who == "Lucia" || who == "Jason") return false;
    for (const models::Model& m : models::list(models::PEDS)) if (personName(m.name) == who && game::leadOfModel(m.key) < 0) return true;
    return false;
}
bool partsFromName(const std::string& name, json::Value* shape) {
    std::vector<std::string> words = util::split(util::trim(name), ' ');
    if (words.size() < 3) return false;
    const std::string& n = words.back();
    if (n.empty() || n.find_first_not_of("0123456789") != std::string::npos) return false;
    const std::string kind = words[words.size() - 2];
    if (kind != "Look" && kind != "Body") return false;
    std::string who;
    for (size_t i = 0; i + 2 < words.size(); ++i) who += (who.empty() ? "" : " ") + words[i];
    if (who == "Lucia" || who == "Jason") return false;  // a save named after the character itself: their own face and body
    const int sex = sexOfLead(game::lead());
    const models::Model* best = nullptr;
    for (const models::Model& m : models::list(models::PEDS)) {
        if (personName(m.name) != who || game::leadOfModel(m.key) >= 0 || (sex >= 0 && sexOf(m.key) != sex)) continue;
        const bool story = m.name.rfind("cs_", 0) == 0;
        if (!best || (story && best->name.rfind("cs_", 0) != 0)) best = &m;
    }
    util::log("faces: \"%s\" holds no face or body (made by the 1.0.0 app): by its name, %s's face on the character's own body", name.c_str(),
              best ? best->name.c_str() : "nobody");
    if (!best) return false;
    // Only the face: nothing in such a code says the body was swapped too, and its clothes were saved on the body it was
    // worn on. Taking the person's body as well (f493308) put a face-only save's clothes on a body they weren't made for:
    // "didn't fit this body", and Vicki's whole body on a save that had only her face.
    shape->set("face_of", json::Value::string(best->name));
    shape->set("body_of", json::Value::string(""));
    // The hair and its colour come with the face, as in the save (Nate, Dec 20: "the hair and the hair color and the
    // skintone should change with bodys just like the face"): that person's own, as nothing else says which. The skin tone
    // comes with the face already (Apply Their Skin Tone). An outfit + body whose clothes list holds the hair it was saved
    // with puts that hair on instead (library.cpp).
    if (!shape->get("style")) shape->set("hair_of", json::Value::string(best->name));
    return true;
}
std::vector<std::string> g_notHeld;  // 1.3.9: what the last save couldn't hold, by name
std::vector<std::string> notHeld() { return std::move(g_notHeld); }
void toShape(json::Value* shape) {
    const int w = game::lead();
    g_notHeld.clear();
    if (w < 0 || !shape) return;
    {  // everything that isn't clothes: hair, its colour, make-up, brows, nails, tattoos (by key, for this body)
        const Ped me = game::me();
        std::vector<Worn> on;
        json::Value style = json::Value::array();
        std::string noKey;
        json::Value kept = json::Value::array();  // 1.3.9: worn, but with no key to put it on by: left on when it's there
        const bool read = metaped::worn(me, &on, nullptr) && !on.empty();
        std::stable_partition(on.begin(), on.end(), [](const Worn& x) { return wardrobe::keptPiece(x.item); });  // 1.3.9: what was picked first (64 at most)
        if (read)
            for (Worn x : on) {
                if (!x.item || !styleCat(x.cat)) continue;
                if (style.arr.size() >= 64) { noKey += util::fmt(" %08X(more than 64)", x.item); continue; }
                if (!keyed(x)) {
                    const auto k = g_lead[w].hairKeys.find(x.item);
                    metaped::PieceKey pk;
                    if (k != g_lead[w].hairKeys.end()) x = k->second;
                    else if (!metaped::buildPart(x.cat) && metaped::pieceKey(me, x.item, &pk, nullptr)) x.key = pk, x.keyAt = 0;
                    else {  // no key to put it back on by
                        noKey += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
                        if (kept.arr.size() < 64) kept.arr.push_back(json::Value::string(util::fmt("%08X:%08X", x.item, x.cat)));
                        if (wardrobe::selfPiece(x.item, x.cat) && !wardrobe::naturalPiece(x.item, x.cat) && !wearlook::brings(me, x.item)) g_notHeld.push_back(wardrobe::displayName(x.item));
                        continue;
                    }
                }
                style.arr.push_back(json::Value::string(styleText(x)));
            }
        json::Value picked = json::Value::array();  // 1.3.9: of those, the brows, lashes, body hair and skin put on from a list
        for (const Worn& x : on)
            if (wardrobe::isPicked(x.item) && picked.arr.size() < 64) picked.arr.push_back(json::Value::string(util::fmt("%08X", x.item)));
        if (!picked.arr.empty()) shape->set("picked", std::move(picked));
        shape->set("style", std::move(style));
        if (!kept.arr.empty()) shape->set("no_key", std::move(kept));
        if (read) shape->set("whole", json::Value::boolean(true));  // 1.3.9: everything of that kind is in it (see applyStyle)
        if (!noKey.empty()) util::log("faces: not in the save (the game has no key for them):%s", noKey.c_str());
    }
    for (int k = 0; k < 2; ++k) {
        const Part& p = g_lead[w].now.part[k];
        shape->set(k == FACE ? "face_of" : "body_of", json::Value::string(!p.on() ? "" : !p.id.empty() ? p.id : modelText(p.model)));
        if (p.on()) shape->set(k == FACE ? "face_part" : "body_part", partJson(p));
    }
    // A face or a body that comes with somebody's whole look is in the save as that look's number, which only this game can use. The menu on a
    // VI:MP server can't, and there the game picks one of the person's faces at random. So which face and body pieces they are is in it too.
    // Nothing in this menu reads it.
    if (g_lead[w].now.part[FACE].byLook || g_lead[w].now.part[BODY].byLook) {
        std::vector<Worn> on;
        json::Value seen = json::Value::array();
        if (metaped::worn(game::me(), &on, nullptr))
            for (const Worn& x : on)
                if (x.item && (isFace(x.cat) ? g_lead[w].now.part[FACE].byLook : isBody(x) && g_lead[w].now.part[BODY].byLook) && seen.arr.size() < 64) seen.arr.push_back(json::Value::string(styleText(x)));
        if (!seen.arr.empty()) shape->set("look_pieces", std::move(seen));
    }
    {   // 1.3.9 (Nate: "character is everything visible on the character"): Body Layers taken off, and the ones on that the
        // style above has no place for (lashes)
        std::vector<Worn> off, on;
        wardrobe::layersNow(game::me(), &off, &on);
        json::Value offs = json::Value::array(), ons = json::Value::array();
        for (const Worn& x : off)
            if (offs.arr.size() < 64) offs.arr.push_back(json::Value::string(styleText(x)));
        for (const Worn& x : on)
            if (!styleCat(x.cat) && keyed(x) && ons.arr.size() < 64) ons.arr.push_back(json::Value::string(styleText(x)));
        if (!off.empty() || !on.empty()) shape->set("layers_off", std::move(offs));  // also when none is: then none is after a load
        if (!ons.arr.empty()) shape->set("layers_on", std::move(ons));
    }
    const Part& b = g_lead[w].now.part[BODY];
    // 1.3.9 (Nate: "body edits not saving on some peds", breast size, muscle, thighs): "body" and "size" are the sliders as
    // they are now, their shape and your edits on it. Up to 1.3.8 the sliders from before the swap were written there, so
    // an edit made after a body swap was in no save. Those (what your own body goes back to) are in "own_body" now.
    // Older versions put "body" and "size" on last, so they show the right body from a new save or code too.
    if (b.on() && !b.prev.empty()) shape->set("own_body", json::Value::string(b.prev));
    if (b.on()) shape->set("size_worn", json::Value::boolean(true));  // their size as it was on, not stopped at 97 or 100 (sizeFromSwap)
}
// 1.3.9: SHAPE with the sliders of TEXT (bodyText's) as its "body" and "size".
void setSliders(json::Value* shape, const std::string& text) {
    json::Value body = json::Value::object(), fit = json::Value::object();
    double size = 100;
    for (const std::string& kv : util::split(text, ';')) {
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = kv.substr(0, eq);
        const double v = strtod(kv.c_str() + eq + 1, nullptr);
        if (key == "size") size = v;
        else if (key.rfind("fit_", 0) == 0) fit.set(key.substr(4), json::Value::number(v));
        else body.set(key, json::Value::number(v));
    }
    shape->set("body", std::move(body));
    shape->set("fit", std::move(fit));
    shape->set("size", json::Value::number(size));
}
// 1.3.9: the sliders a save starts with, before its body goes on: your own from before the swap, so Back to My Own Body
// finds them. The save's own when it holds no swapped body.
json::Value shapeBefore(const json::Value& shape) {
    json::Value v = shape;
    if (const std::string own = shape.s("own_body"); !own.empty() && !shape.s("body_of").empty()) setSliders(&v, own);
    return v;
}
// 1.3.9: whether a save's own sliders go on once its body is on. With a swapped body from 1.3.8 or older they don't: that
// save's "body" holds the sliders from before the swap, and putting those over the person's shape (since 1.3.3) is what
// changed the breasts and butt of saved peds; the shape saved with their body stays instead.
bool slidersGoOnAfter(const json::Value& shape, bool swappedBodyNow) {
    if (shape.s("body_of").empty()) return swappedBodyNow;
    if (!shape.s("own_body").empty()) return true;
    const json::Value* part = shape.get("body_part");
    return part && part->type == json::Value::Object && part->s("shape").empty();
}
// 1.3.9 (Nate, 25 Dec: "my legs are bent too"): a swapped body saved before its height was matched holds 97% (somebody shorter) or
// 100% (somebody taller), where the menu stopped then. Put back after the swap it had Jason 5% larger than the man he was, on
// bent knees. The size their body has now stays; saved again, it's in the save.
bool sizeFromSwap(const json::Value& shape) {
    const json::Value* z = shape.get("size");
    const double size = z && z->type == json::Value::Number ? z->num : 100;
    return !shape.s("body_of").empty() && !shape.flag("size_worn", false) && (std::fabs(size - 97) < 0.05 || std::fabs(size - 100) < 0.05);
}
std::vector<Worn> outfitPieces(const std::string& list, bool withHair);  // below
void fromShape(const json::Value& shape, const std::string* clothes) {
    const json::Value *f = shape.get("face_of"), *b = shape.get("body_of");
    std::vector<Worn> style;
    for (const json::Value& v : shape.list("style")) {
        Worn x;
        if (v.type == json::Value::String && styleFrom(v.str, &x) && style.size() < 64) style.push_back(x);
    }
    for (const json::Value& v : shape.list("picked"))  // 1.3.9
        for (Worn& x : style) if (v.type == json::Value::String && x.item == uint32_t(strtoul(v.str.c_str(), nullptr, 16))) x.picked = true;
    for (const json::Value& v : shape.list("no_key")) {  // 1.3.9
        const std::vector<std::string> t = v.type == json::Value::String ? util::split(v.str, ':') : std::vector<std::string>{};
        if (t.size() != 2) continue;
        Worn x;
        x.item = uint32_t(strtoul(t[0].c_str(), nullptr, 16)), x.cat = uint32_t(strtoul(t[1].c_str(), nullptr, 16)), x.keyAt = -1;
        if (x.item && style.size() < 128) style.push_back(x);
    }
    Loading loading;  // 1.3.9
    loading.on = true;
    if (clothes) {
        const std::vector<Worn> pieces = outfitPieces(*clothes, true);
        loading.clothes = !pieces.empty();
        for (const Worn& x : pieces) {
            loading.items.push_back(x.item);
            if (!keyed(x) && !wardrobe::isCatalog(x.item)) loading.keyless.push_back(x.item);
        }
        for (const Worn& x : pieces) loading.hair = loading.hair || (keyed(x) && metaped::hair(x.cat) && wardrobe::headHair(x.item, x.cat) && !wardrobe::hairColourPiece(x));
    }
    for (const Worn& x : style) loading.hair = loading.hair || (keyed(x) && metaped::hair(x.cat) && wardrobe::headHair(x.item, x.cat) && !wardrobe::hairColourPiece(x));
    const bool whole = shape.flag("whole");
    const uint64_t hairOfModel = style.empty() && !whole && !shape.s("hair_of").empty() ? modelFromText(shape.s("hair_of")) : 0;
    const int w = game::lead();
    util::log("faces: a body type goes on: lead %d, face_of %s, body_of %s, face_part %s, body_part %s, %d style pieces", w,
              f ? ("\"" + f->str + "\"").c_str() : "none", b ? ("\"" + b->str + "\"").c_str() : "none", shape.get("face_part") ? "yes" : "no",
              shape.get("body_part") ? "yes" : "no", int(style.size()));
    if (w < 0) return util::log("faces: not playing Jason or Lucia: face and body left as they are");
    if (!f && !b) {  // saved before Face and Body Swap: face and body left as they are
        if (!style.empty()) run("Hair and make-up", util::fmt("Putting the hair and make-up on %s", whoName(w)), [style, whole](int w) { applyStyle(w, style, whole); });
        return;
    }
    uint64_t models[2] = {0, 0};
    bool asked[2] = {false, false};
    bool ready[2] = {false, false};
    Part parts[2];
    for (int k = 0; k < 2; ++k) {
        const json::Value* v = k == FACE ? f : b;
        if (!v || v->type != json::Value::String) continue;
        asked[k] = true;
        if (v->str.empty()) continue;
        if (partFrom(w, k, shape.get(k == FACE ? "face_part" : "body_part"), &parts[k])) {  // 1.1.1: the face or body itself
            ready[k] = true;
            models[k] = parts[k].model;
            continue;
        }
        models[k] = modelFromText(v->str);
        util::log("faces: %s \"%s\" -> model %s", thing(k), v->str.c_str(), models[k] ? modelText(models[k]).c_str() : "not in this game");
        if (!models[k]) {
            asked[k] = false;  // someone this game doesn't have: the rest still goes on
            util::notify("This look uses someone (%s) this game doesn't have, so that %s stays as it is.", v->str.c_str(), thing(k));
        }
    }
    Part& mb = g_lead[w].now.part[BODY];
    if (mb.on() && !mb.shape.empty() && (!asked[BODY] || mb.model == models[BODY])) {  // the body type's sliders just went on: the ones to come back to
        mb.prev = bodyshape::bodyText(whoKey(w));
        if (!mb.fresh) bodyshape::matchBody(bodyFrom(mb.shape), whoKey(w));  // (beta 5.1: not the shape of a body that never went on: Hanna's log, 17:34:10)
        save();
    }
    const int load = ++g_loadNow;
    // 1.1.1: always put the face and body on, also when the saved state already names the same people. That state can say
    // "Valentina's face" while the character shows their own (the game rebuilt them, or putting it back was paused), and
    // 1.1.0 then did nothing at all: only the clothes of an outfit + body went on.
    run("Changing the face and body", util::fmt("Putting on the face and body for %s", whoName(w)), [asked0 = asked[0], asked1 = asked[1], m0 = models[0], m1 = models[1],
                                                                                                       r0 = ready[0], r1 = ready[1], p0 = parts[0], p1 = parts[1], style, whole,
                                                                                                       hairOfModel, loading, load](int w) {
        if (load != g_loadNow) return util::log("faces: left out: another save was picked after it");
        g_loading = loading;
        struct Done { ~Done() { if (!g_loading.clothes) g_loading = Loading{}; } } done;  // with clothes: until those are on
        const double began = util::now();
        State s = g_lead[w].now;
        const bool asked[2] = {asked0, asked1}, ready[2] = {r0, r1};
        const uint64_t models[2] = {m0, m1};
        const Part given[2] = {p0, p1};
        bool changed = false;
        for (int k = 0; k < 2; ++k) {
            if (!asked[k]) continue;
            // 1.3.9: the same person in another of their looks, or with another shape, isn't "already on"
            const bool other = ready[k] && !given[k].inferred && s.part[k].model == models[k] && models[k] &&
                               (((given[k].byLook || s.part[k].byLook) && given[k].look != s.part[k].look) || given[k].shape != s.part[k].shape);
            if (s.part[k].model == models[k] && !other) {
                util::log("faces: %s: already %s in the saved state: put on again", thing(k), models[k] ? s.part[k].name.c_str() : "their own");
                continue;
            }
            changed = true;
            if (!models[k]) { s.part[k] = Part{}; util::log("faces: %s: back to their own", thing(k)); continue; }
            if (ready[k] && given[k].inferred) {  // read back from the clothes list: only when it isn't what's on now
                std::vector<Worn> on;
                metaped::worn(game::me(), &on, nullptr);
                const bool allOn = std::all_of(given[k].pieces.begin(), given[k].pieces.end(), [&on](const Worn& x) { return hasItem(on, x.item); });
                if (allOn) {
                    util::log("faces: %s: the saved %s pieces are the ones on now: nothing to swap", thing(k), thing(k));
                    continue;
                }
            }
            if (ready[k]) {  // as it was saved: nobody has to be made
                s.part[k] = given[k];
                util::log("faces: %s: %s from the code (%d pieces%s%s)", thing(k), given[k].name.c_str(), int(given[k].pieces.size()),
                          given[k].byLook ? ", by look" : "", given[k].matched ? ", matched" : "");
                continue;
            }
            Part p;
            if (!partOf(w, k, models[k], &p) && !partOf(w, k, models[k], &p)) {  // a 1.1.0 code: made again (twice at most)
                util::log("faces: %s: couldn't make %s to take theirs", thing(k), modelText(models[k]).c_str());
                return;
            }
            util::log("faces: %s: %s made again (%d pieces%s)", thing(k), p.name.c_str(), int(p.pieces.size()), p.byLook ? ", by look" : "");
            s.part[k] = p;
        }
        Lead& L = g_lead[w];
        L.paused = false;
        g_noTakeBack = true;  // 1.3.8: a load is judged when it's finished (its fresh build puts on what a first pass missed)
        const bool ok = changed ? change(w, s) : compose(w, s);
        g_noTakeBack = false;
        if (outside::struck(w) >= began && goesOnAfter(w))  // beta 25: ours and theirs went on piece by piece over each other: all of it goes on once it's done
            return util::log("faces: another mod built %s again in the middle of it: the rest waits until it's done", whoName(w));
        util::log("faces: face and body %s", ok ? "on" : "didn't go on (see the notice)");
        if (ok) util::toast("The saved face and body are on%s.", L.now.part[BODY].matched ? " (the body matched on yours)" : "");
        if (!style.empty() || whole) applyStyle(w, style, whole);
        else if (hairOfModel) {  // 1.1.1: no hair in the save: the hair of the person whose face it is
            const std::vector<Worn> hair = personHair(hairOfModel);
            if (hair.empty()) util::log("faces: no hair by key for %s: the hair stays as it is", modelText(hairOfModel).c_str());
            else applyStyle(w, hair);
        }
        if (!g_loading.clothes) {
            if (g_loading.hair) wardrobe::hairBackIfNone(game::me(), "after the save");  // its hair refused: never with none
            buildOwed(w);
        }
    }, true);
}
// 1.3.9: after everything of a save was asked for: whatever happened on the way, the look is built and nothing stays "loading".
void layersFrom(const json::Value& shape, const std::string& name) {
    if (!shape.get("layers_off")) return;  // saved before: the layers stay as they are
    std::vector<Worn> off, on;
    for (const json::Value& v : shape.list("layers_off"))
        if (Worn x; v.type == json::Value::String && styleFrom(v.str, &x, true) && off.size() < 64) off.push_back(x);
    for (const json::Value& v : shape.list("layers_on"))
        if (Worn x; v.type == json::Value::String && styleFrom(v.str, &x, true) && on.size() < 64) on.push_back(x);
    jobs::post("Body layers", [off, on, name, w = game::lead(), load = g_loadNow] {
        if (load == g_loadNow && game::lead() == w) wardrobe::layersAs(game::me(), off, on, name);
    });
}
void loadDone() {
    jobs::post("Finishing the save", [load = g_loadNow] {
        if (load != g_loadNow) return;  // a newer one is on its way
        const int w = game::lead();
        g_loading = Loading{};
        if (w >= 0) buildOwed(w);
        g_buildOwed = false;
    });
}

// UI fiber, every frame: every 4 s, the face and body you swapped still on? The game builds Jason and Lucia again at times
// (a cutscene, a shop, a reload); a swap by key is then put back (one through a look is kept by the look itself). At most
// 6 times a minute, then paused until the next change.
// 1.2.1: the game's own wardrobe changed what a lead in a look wears (see Lead::wardBase): the change put on the look.
void followWardrobe(int w, const Ped& me, double now, const std::function<void(const char*, const std::string&, std::function<void()>)>& post) {
    Lead& L = g_lead[w];
    static double next[2] = {0, 0};
    if (now < next[w & 1] || failsafe::saveGoing()) return;  // 1.4.2: the check after a save first
    next[w & 1] = now + 2.0;
    bool ok = false;
    std::vector<uint32_t> items = wardrobe::wornItems(&ok);
    if (!ok) return;
    std::sort(items.begin(), items.end());
    wardrobe::listedSeen(now, items);
    static double waiting[2] = {-1, -1};  // 2.0.3: since when a piece is listed and not on them yet (below)
    const double since = waiting[w & 1];
    waiting[w & 1] = -1;
    const uint64_t look = wearlook::lookModel(me);
    if (look != L.wardLook || L.wardBase.empty()) {  // the first look at this look: what it holds now is the start
        L.wardBase = items, L.wardLook = look;
        // 1.4.1 (EdnightPT: can't change clothes at the car's wardrobe at times after a load): what's picked there before this line isn't seen
        util::log("swap: %s's wardrobe read for the first time in this look: %zu pieces; what's picked there from now on goes on the look", whoName(w), items.size());
        return;
    }
    if (items == L.wardBase) return;
    std::vector<uint32_t> on, off;
    std::set_difference(items.begin(), items.end(), L.wardBase.begin(), L.wardBase.end(), std::back_inserter(on));
    std::set_difference(L.wardBase.begin(), L.wardBase.end(), items.begin(), items.end(), std::back_inserter(off));
    const std::vector<uint32_t> before = L.wardBase;
    L.wardBase = items;
    {   // 1.4.2 (Nate's log, 26 Dec, 17:54:18 and :26: a tattoo bought, the one before it and four clothes taken off with it): tattoos by
        // themselves. The game marks only what it knows of, so what else changed in its list with them isn't a choice of clothes
        std::vector<uint32_t> inkOn, inkOff;
        for (uint32_t it : on) if (wardrobe::isTattoo(it) && !wardrobe::putOnLately(it, 60.0)) inkOn.push_back(it);
        for (uint32_t it : off) if (wardrobe::isTattoo(it)) inkOff.push_back(it);
        if (inkOn.empty() && !inkOff.empty()) {  // only one kept with the look that isn't on them any more is news
            std::vector<Worn> worn;
            metaped::worn(me, &worn, nullptr);
            inkOff.erase(std::remove_if(inkOff.begin(), inkOff.end(), [&](uint32_t it) { return worn.empty() || hasItem(worn, it) || !wearlook::keptWith(me, it); }), inkOff.end());
        }
        if (!inkOn.empty() || (!inkOff.empty() && on.empty())) {
            post("Your tattoos", util::fmt("Keeping %s's tattoos", whoName(w)), [inkOn, inkOff] { wardrobe::tattoosFollow(game::me(), inkOn, inkOff); });
            return;
        }
    }
    // 1.3.1 (Nate's log: a Camila Fuentes outfit from the menu, then "0 on, 5 off" and the look lost its head): a pick in
    // the game's wardrobe always puts something on. Pieces only marked off are our own changes showing there: left alone.
    if (on.empty()) {
        util::log("swap: %s's wardrobe shows %zu pieces off and none on (a change of ours): left alone", whoName(w), off.size());
        return;
    }
    {   // 1.3.1 (Nate's log, 21:51: a code put on, then the wardrobe listed its pieces as worn, and the follower took its
        // undies and jeans off as "not in the wardrobe's outfit"): when every piece the wardrobe now shows on is on them
        // already, the wardrobe is only catching up with what was put on: left alone.
        std::vector<Worn> worn;
        metaped::worn(me, &worn, nullptr);
        const auto wornNow = [&worn](uint32_t it) {
            return std::any_of(worn.begin(), worn.end(), [it](const Worn& x) { return x.item == it || uint32_t(x.key.lo) == it; });
        };
        const bool caughtUp = std::all_of(on.begin(), on.end(), wornNow);
        // 1.3.9: some on already and the rest picked here a moment ago (two picks in a row, seen in one look): ours too
        const bool ours = !caughtUp && std::any_of(on.begin(), on.end(), wornNow) &&
                          std::all_of(on.begin(), on.end(), [&](uint32_t it) { return wornNow(it) || wardrobe::putOnLately(it, 60.0); });
        if (caughtUp || ours) {
            util::log("swap: %s's wardrobe shows %zu pieces on that are on already%s, %zu off (it caught up with a change of ours): left alone", whoName(w), on.size(),
                      ours ? " or were picked here a moment ago" : "", off.size());
            return;
        }
    }
    // 1.3.9 (Nate's log, 03:27:20 to 03:27:28: Flicked Bob picked, then Wavy Side Part, and the first one came back over it):
    // the wardrobe shows a pick of ours a while after it went on, when another one has already taken its place
    if (std::all_of(on.begin(), on.end(), [](uint32_t it) { return wardrobe::putOnLately(it, 60.0); })) {
        util::log("swap: %s's wardrobe shows %zu pieces on that were picked here a moment ago (it caught up late): left alone", whoName(w), on.size());
        return;
    }
    // 2.0.3 (Hanna's log, 2 Jan 23:08:49.750: Clef Earbuds put on in the game's wheel, listed as worn, and on her 0.35 s later: looked at in
    // between, they were taken for a whole new outfit): one piece, or only hats, glasses and the like, gets a moment to land by itself
    if (wardrobe::smallChange(me, on)) {
        const double from = since < 0 ? now : since;
        if (now - from < 1.5) {
            waiting[w & 1] = from, L.wardBase = before, next[w & 1] = now + 0.5;
            return;
        }
    }
    std::string what;
    for (uint32_t it : on) what += util::fmt(" +%08X", it);
    for (uint32_t it : off) what += util::fmt(" -%08X", it);
    util::log("swap: %s's own wardrobe changed over the look: %zu on, %zu off: put on the look:%s", whoName(w), on.size(), off.size(), what.c_str());
    post("Your wardrobe's outfit", util::fmt("Putting %s's new outfit on", whoName(w)), [on, off, items] { wardrobe::lookFollowsWardrobe(game::me(), on, off, items); });
}
// 1.3.2: what lead w wears that a load can lose (clothes, hair and its colour, makeup), or a swap's face parts aside.
bool bodyHairCat(uint32_t cat);  // below
std::vector<Worn> dressOf(const std::vector<Worn>& on) {
    std::vector<Worn> v;
    for (const Worn& x : on) {
        if (x.item && !metaped::buildPart(x.cat) && !isBody(x) && wardrobe::keptPiece(x.item)) { v.push_back(x); continue; }  // 1.3.9: put on from the lists of what the game's people wear
        if (!x.item || metaped::buildPart(x.cat) || isFace(x.cat) || isBody(x) || bodyHairCat(x.cat)) continue;  // 1.3.3: body hair is the body's
        const std::string n = metaped::name(x.cat);
        if (metaped::listable(x.cat) || hairish(x.cat) || n.rfind("makeup", 0) == 0 || n == "browscolor") v.push_back(x);
    }
    return v;
}
bool sameItems(const std::vector<Worn>& a, const std::vector<Worn>& b) {
    if (a.size() != b.size()) return false;
    for (const Worn& x : a) if (!hasItem(b, x.item)) return false;
    return true;
}
// Keeps what lead w wears (every 5 s while nothing changes), and after a load puts it back if the game dressed them in
// something else. true: a job was posted (the tick stops here).
template <class Post>
bool dressTick(int w, const Ped& me, double now, bool swapped, Post post) {
    Lead& L = g_lead[w];
    if (!g_keepOnLoad || wearlook::lookOn(me) || weatherfix::missionNow() == 1) { L.reDress = false; return false; }
    if (L.reDress) {
        if (now - L.reDressFrom < 6.0) return false;  // the game, the swap and the restore failsafe first
        L.reDress = false;
        if (failsafe::broken()) return false;
        std::vector<Worn> on;
        if (!metaped::worn(me, &on, nullptr) || on.empty()) return false;
        const std::vector<Worn> now0 = dressOf(on);
        if (sameItems(now0, L.dressed)) return false;
        // 1.3.3 (Jamie Cross's log, 21:51:29: after a load Jason was stripped of 8 pieces, his chest hair among them, to
        // the 3 he had on when another mod's scene had undressed him): only what a load lost goes back on. Nothing the
        // game put on is taken off, so a look kept from a moment someone undressed them can't strip them.
        std::vector<Worn> lost, colours;
        const auto taken = [&](const Worn& x) {  // beta 27: something else had its place before the game was closed, and the game's save has something there
            return hasItem(L.replacedWas, x.item) && std::any_of(now0.begin(), now0.end(), [&](const Worn& y) {
                return !hasItem(L.dressed, y.item) && (y.cat == x.cat || (wardrobe::covers(y.item, y.cat) & wardrobe::covers(x.item, x.cat)) != 0);
            });
        };
        for (const Worn& x : L.dressed)
            if (!hasItem(now0, x.item) && !taken(x)) (metaped::name(x.cat) == "haircolor" ? colours : lost).push_back(x);
        if (lost.empty() && colours.empty()) return false;
        util::log("swap: %s came back from a load with %zu pieces they wore missing (%zu on now, %zu before): those put back", whoName(w),
                  lost.size() + colours.size(), now0.size(), L.dressed.size());
        post("Your outfit back", util::fmt("Putting %s's outfit back on", whoName(w)), [w, lost, colours] {
            const Ped me = game::me();
            if (!game::exists(me)) return;
            int failed = lost.empty() ? 0 : wearBatch(me, lost);
            if (!colours.empty()) failed += wearBatch(me, colours);  // hair colour after the hair
            util::log("swap: %s's pieces from before the load: %zu put back, %d didn't go on", whoName(w), lost.size() + colours.size(), failed);
        });
        return true;
    }
    static double nextAt = 0;
    if (now < nextAt || now < g_fastUntil) return false;
    nextAt = now + 5.0;
    if (failsafe::broken()) return false;
    std::vector<Worn> on;
    if (!metaped::worn(me, &on, nullptr) || on.empty()) return false;
    std::vector<Worn> d = dressOf(on);
    if (d.empty() || sameItems(d, L.dressed)) return false;
    L.dressed = std::move(d);
    save();
    return false;
}
// 1.3.3 (Jamie Cross: "body hair swap doesn't persist after the character sleeps"): the body hair put on, per lead, and
// when; after a fade (sleep, a load, a respawn) that took it off, it goes back on. Not after an Undo (no fade).
// 1.3.7 (Jamie Cross on 1.3.4: it came off "when the game changes the outfit", with no fade): it goes back on whenever it's
// found off and nothing of ours took it off. Something of ours did when a job of ours ran, or a menu row was pressed, in
// the 3 s before it was found off (an outfit, Undo, the Wardrobe, Back to My Own...): then it's forgotten, not put back.
std::vector<Worn> g_bodyHairOn[2];
double g_bodyHairAt[2] = {0, 0};
int g_bodyHairBack[2] = {0, 0};
double g_bodyHairGone[2] = {-1, -1};  // when it was first found off (it goes back on once it has stayed off 1.5 s)
double g_bodyHairPutAt[2] = {-100, -100};  // when our own putting back last ended (not counted as something of ours taking it off)
double g_menuPressAt = -100;          // the last menu row pressed (stopHairWatch)
constexpr int kBodyHairBackMost = 20; // times a session, per lead (a game that keeps taking it off isn't fought forever)
namespace {
void holdBodyHair(int w, const std::vector<Worn>& pieces) {  // 1.3.9: a body type's own body hair (none: nothing to keep)
    g_bodyHairOn[w] = pieces, g_bodyHairAt[w] = util::now(), g_bodyHairBack[w] = 0, g_bodyHairGone[w] = -1;
}
// 1.3.9: tattoos, makeup, brows, lashes, body hair and skin put on from the lists of what the game's people wear aren't in the
// game's wardrobe, so a change of clothes the game makes by itself leaves them out. The ones on are known (read again after each
// change made here, and after a load), and one that goes with nothing of ours at work goes back on, 20 times a session at most.
// true: a job was posted.
bool heldTick(int w, const Ped& me, double now, double busyAt, double fadeAt) {
    static std::vector<Worn> held[2];
    static double learnt[2] = {-1, -1}, goneAt[2] = {-1, -1}, putAt = -100;
    static int back[2] = {0, 0};
    if (wearlook::lookOn(me)) { held[w].clear(), learnt[w] = now; return false; }  // the look keeps them itself
    if (now - fadeAt < 8.0) return false;  // what a load lost is put back first (dressTick)
    const double changed = std::max(wardrobe::peoplesChangedAt(), fadeAt);
    const bool learn = learnt[w] < changed || learnt[w] < 0;
    if (!learn && held[w].empty()) return false;
    std::vector<Worn> on, mine;
    if (!metaped::worn(me, &on, nullptr) || on.empty()) return false;
    for (const Worn& x : on) if (keyed(x) && wardrobe::heldPiece(x.item)) mine.push_back(x);
    std::vector<Worn> gone;
    for (const Worn& x : held[w]) if (!hasItem(on, x.item)) gone.push_back(x);
    const bool ours = learn || (now - busyAt < 5.0 && busyAt - putAt > 1.0) || now - g_menuPressAt < 5.0;
    if (gone.empty() || ours || back[w] >= 20) {
        held[w] = mine, learnt[w] = now, goneAt[w] = -1;
        return false;
    }
    if (goneAt[w] < 0) { goneAt[w] = now; return false; }
    if (now - goneAt[w] < 1.5) return false;
    goneAt[w] = -1, ++back[w];
    util::log("swap: the game changed %s's clothes and %zu of their tattoos, makeup or skin details went: put back (%d of 20 this session)", whoName(w), gone.size(), back[w]);
    jobs::post("Putting your tattoos and makeup back", [w, gone] {
        const Ped p = game::me();
        if (game::lead() != w || !game::exists(p)) return;
        if (const int failed = wearBatch(p, gone)) util::log("swap: %d of %zu didn't go back on", failed, gone.size());
        putAt = util::now() + 0.5;
    });
    return true;
}
}  // namespace
void tick(double now) {
    prefetch(now);
    ownKeep();
    realTick(now);
    if (session::on()) return;  // 1.4.1: ZexM's server dresses them: nothing goes back on by itself
    // 1.3.2: a load fades the screen out and gives the lead a new ped while nothing of ours runs
    static double fadeAt = -100, busyAt = -100;
    if (CAM::IS_SCREEN_FADED_OUT()) fadeAt = now;
    if (jobs::busy() || g_working) busyAt = now;
    // Another ped played (the game loaded, a switch to the other lead, a reload): looked at every half second for a
    // while, so their swap is back on as quickly as the game allows.
    const Ped meNow = game::me();
    const int leadNowIs = game::lead();
    if (!(meNow == g_lastPed) || leadNowIs != g_lastLead) {  // the game can give both leads the same ped
        const bool newPed = !(meNow == g_lastPed);
        g_lastPed = meNow;
        g_lastLead = leadNowIs;
        g_fastUntil = now + 30.0;
        g_nextLook = std::min(g_nextLook, now + 0.5);
        g_winCount = 0;
        if (newPed && leadNowIs >= 0 && now - fadeAt < 60.0 && now - busyAt > 3.0 && !g_lead[leadNowIs].dressed.empty() && g_keepOnLoad)
            g_lead[leadNowIs].reDress = true, g_lead[leadNowIs].reDressFrom = now;
    }
    // 1.3.9: another mod is at work on the lead: nothing of ours goes on in the middle of it, and what was picked goes on whole
    // once it's done (it went back on piece by piece while the other one took it off, for 20 s)
    if (const int l = game::lead(); l >= 0) {
        if (outside::waiting(l)) return;
        // 1.3.9: built again after that, too: no third time (Nate: "why is he spawning constantly"). The clothes picked last go on,
        // as they are and with no build; the rest stays as the other mod left them
        if (!g_working && !jobs::busy() && outside::settledNow(l)) {
            if (library::pedTurnedBack(l)) return;  // beta 25: their own look goes on, all of it (a ped's sliders stayed on Lucia's own body)
            g_lead[l].paused = true;
            if (!g_lastClothes[l].empty())
                jobs::post("Your clothes", [l, clothes = g_lastClothes[l]] {
                    const Ped me = game::me();
                    if (game::lead() != l || !game::exists(me)) return;
                    std::vector<Worn> on, put;
                    metaped::worn(me, &on, nullptr);
                    for (const Worn& x : clothes)
                        if (!hasItem(on, x.item) && !(keyed(x) && hasItem(on, uint32_t(x.key.lo)))) put.push_back(x);
                    wardrobe::loadingSave(true);
                    const int left = put.empty() ? 0 : wardrobe::copyOnto(me, put, "the clothes you picked");
                    wardrobe::loadingSave(false);
                    util::log("swap: %s stays as the other mod left them, with the clothes picked last: %zu of %zu weren't on, %d didn't go on", whoName(l), put.size(), clothes.size(), std::max(left, 0));
                });
            util::notify("Another mod keeps changing %s back, so the menu stopped trying. Pick it again to try once more.", whoName(l));
            return;
        }
        if (!g_working && !jobs::busy() && outside::due(l)) {
            Lead& L = g_lead[l];
            L.paused = false, L.hairFixes = 0, g_winCount = 0;
            L.hairUntil = now + 20.0;
            const Redo r = g_redo[l];
            const bool about = r.from >= 0 && outside::struck(l) >= r.from && outside::struck(l) - std::max(r.ended, busyAt) < 20.0;
            const bool byLook = L.now.part[FACE].byLook || L.now.part[BODY].byLook;
            if (about && r.fn) {
                g_redoing = true;
                r.fn();
                g_redoing = false;
                g_redo[l].fn = r.fn;  // (another load of theirs, much later, should it come to that: outside.cpp says when it's enough)
                return;
            }
            if (about && (L.now.part[FACE].on() || L.now.part[BODY].on())) {
                g_redoing = true;
                run("Putting the swap back", util::fmt("Putting %s's face and body back on", whoName(l)), [byLook](int w) {
                    if (byLook) wearlook::putOnAgain();
                    compose(w, g_lead[w].now);
                });
                g_redoing = false;
                return;
            }
        }
    }
    if (now < g_nextLook) return;
    const int w = game::lead();
    const bool hairWatch = w >= 0 && now < g_lead[w].hairUntil;
    g_nextLook = now + (now < g_fastUntil ? 0.5 : hairWatch ? 1.0 : 4.0);
    if (w < 0) return;
    Lead& L = g_lead[w];
    static double diedAt = -1e9;
    {   // 1.3.3 (Nate: "when i died and came back my body reset"): a death and its respawn redress the lead several
        // times; none of it pauses the swap, and a pause from then is lifted, so it goes back on once they're back
        const Ped dead = game::me();
        if (game::exists(dead) && ENTITY::IS_ENTITY_DEAD(dead)) {
            if (now - diedAt > 30.0 && (L.now.part[FACE].on() || L.now.part[BODY].on()))
                util::log("swap: %s died: the face and body go back on once they're back", whoName(w));
            diedAt = now;
            L.paused = false;
            g_winCount = 0;
            g_fastUntil = now + 30.0;
            return;
        }
        if (now - diedAt < 60.0) g_winCount = 0;
    }
    if (L.paused || g_working || jobs::busy()) return;
    const Ped me = game::me();
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || game::leadOfModel(game::modelOf(me)) != w || wearlook::applying()) return;
    if (const Part& b = L.now.part[BODY]; !b.on() || !b.shape.empty())  // 1.3.9: 97% or 100% kept from before heights were matched
        if (bodyshape::sizeOfSwap(b.on() ? bodyFrom(b.shape).size : 0.f, whoKey(w))) util::log("swap: %s's height is that of the body they have on now", whoName(w));
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    if (!g_bodyHairOn[w].empty() && now - fadeAt > 3.0 && g_bodyHairBack[w] < kBodyHairBackMost) {
        std::vector<Worn> on;
        bool missing = false, read = metaped::worn(me, &on, nullptr) && !on.empty();
        if (read)
            for (const Worn& x : g_bodyHairOn[w]) missing = missing || !hasItem(on, x.item);
        if (!read) {
        } else if (!missing) {
            g_bodyHairGone[w] = -1;
            // 1.3.8 (a 1.3.7 log couldn't tell whether it stayed on through the game's change at 22:15:16): said once for
            // each change of clothes while it's kept
            static uint64_t lastSig[2] = {0, 0};
            uint64_t sig = 1;  // in any order
            for (const Worn& x : on) sig += (uint64_t(x.item) + 0x9E3779B97F4A7C15ull) * 0xBF58476D1CE4E5B9ull;
            if (lastSig[w] && sig != lastSig[w])
                util::log("body hair: %s's clothes changed and their body hair is still on (%zu pieces)", whoName(w), g_bodyHairOn[w].size());
            lastSig[w] = sig;
        } else if (g_bodyHairGone[w] < 0) {
            const bool ours = (now - busyAt < 3.0 && busyAt - g_bodyHairPutAt[w] > 1.0) || now - g_menuPressAt < 3.0;
            if (ours && fadeAt <= g_bodyHairAt[w]) {  // taken off by something of ours: they meant it
                util::log("body hair: %s's body hair came off with a change from the menu: forgotten, not put back", whoName(w));
                g_bodyHairOn[w].clear();
            } else {
                g_bodyHairGone[w] = now;
            }
        } else if (now - g_bodyHairGone[w] >= 1.5) {
            const bool afterFade = fadeAt > g_bodyHairAt[w];
            ++g_bodyHairBack[w];
            g_bodyHairGone[w] = -1;
            g_bodyHairAt[w] = now;
            util::log("body hair: %s's body hair was off after %s: put back (%d of %d this session)", whoName(w),
                      afterFade ? "a fade (sleep, load or respawn)" : "the game changed their clothes", g_bodyHairBack[w], kBodyHairBackMost);
            const std::vector<Worn> pieces = g_bodyHairOn[w];
            jobs::post("Putting your body hair back", [w, pieces] {
                const Ped p = game::me();
                if (game::lead() != w || !game::exists(p)) return;
                const int failed = wearBatch(p, pieces);
                if (wearlook::lookOn(p))
                    for (const Worn& x : pieces) wearlook::pieceOn(p, x);  // kept with the look, as when it went on
                if (failed) util::log("body hair: %d of %zu pieces didn't go back on", failed, pieces.size());
                g_bodyHairPutAt[w] = util::now() + 0.5;  // the job's own end (busy until it returns)
            });
            return;
        }
    }
    if (heldTick(w, me, now, busyAt, fadeAt)) return;
    const bool swapped = L.now.part[FACE].on() || L.now.part[BODY].on();
    auto post = [w](const char* label, const std::string& title, std::function<void()> fn) {
        g_working = true;
        omui::working(title, "");
        if (!jobs::post(label, [w, title, fn] {
                g_title = title;
                if (game::lead() == w) fn();
                g_title.clear();
                omui::working("");
                g_working = false;
                ui::refresh();
            }))
            g_working = false, omui::working("");
    };
    if (L.dropOnLoad) {  // Keep My Swaps on Load is off: they load as themselves
        L.dropOnLoad = false;
        if (!swapped) return;
        return post("Your own character", util::fmt("Loading %s as themselves", whoName(w)), [w] {
            Lead& L = g_lead[w];
            const Ped me = game::me();
            if ((L.now.part[FACE].byLook || L.now.part[BODY].byLook) && wearlook::lookOn(me)) wearlook::takeOff(nullptr, false);
            if (L.now.part[BODY].on() && !L.now.part[BODY].prev.empty()) bodyshape::setBodyText(L.now.part[BODY].prev, whoKey(w));
            L.now = State{};
            L.mine.clear();
            L.undo.clear();
            save();
            util::log("swap: %s loaded as themselves (Keep My Swaps on Load is off)", whoName(w));
        });
    }
    // 1.3.2 (Hannah's log: an outfit + body's hair colour put on, then taken off a second later as "the game changed it
    // after the swap"): a hair or colour the player picked, or an outfit put on, is the hair held from then on
    static double hairSeen = 0;
    if (wardrobe::hairChangedAt() > hairSeen) {
        hairSeen = wardrobe::hairChangedAt();
        std::vector<Worn> on;
        if (hairWatch && metaped::worn(me, &on, nullptr) && !on.empty()) {
            learnHair(L, on);
            L.hairWant = hairOf(L, on);
            util::log("swap: %s's hair changed by a pick or an outfit: that's the hair held now", whoName(w));
        }
    }
    if (hairWatch && !L.hairWant.empty() && L.hairFixes < 4) {  // the game built their hair again after the swap
        std::vector<Worn> on;
        bool differs = false;
        if (metaped::worn(me, &on, nullptr) && !on.empty()) {
            for (const Worn& x : L.hairWant) {
                const auto it = std::find_if(on.begin(), on.end(), [&x](const Worn& y) { return y.item == x.item; });
                differs = differs || (keyed(x) && (it == on.end() || (keyed(*it) && !sameKey(x, *it))));
            }
            for (const Worn& y : on) differs = differs || (hairish(y.cat) && !hasItem(L.hairWant, y.item));
        }
        if (differs) {
            ++L.hairFixes;
            return post("Your hair back", util::fmt("Putting %s's hair back as it was", whoName(w)), [w] {
                fixHair(game::me(), g_lead[w].hairWant, "the game changed it after the swap");
            });
        }
    }
    if (dressTick(w, me, now, swapped, post)) return;
    if (!swapped) return;
    const bool byLook = L.now.part[FACE].byLook || L.now.part[BODY].byLook;
    if (byLook) {  // the look keeps itself on (also after a load); taken off some other way (Restore Character...): themselves again
        if (!wearlook::lookOn(me) && !g_keepPending) {
            if (L.now.part[BODY].on() && !L.now.part[BODY].prev.empty()) bodyshape::setBodyText(L.now.part[BODY].prev, whoKey(w));
            for (int k = 0; k < 2; ++k) L.now.part[k] = Part{};
            L.mine.clear();
            save();
            util::log("swap: %s's look came off another way: face and body are their own again", whoName(w));
            return;
        }
        followWardrobe(w, me, now, post);
        return;
    }
    std::vector<Worn> on;
    if (!metaped::worn(me, &on, nullptr) || on.empty()) return;
    bool missing = false;
    if (!L.placed.empty())  // 1.2.0: only what went on last time (see Lead::placed)
        for (uint32_t item : L.placed) missing = missing || !hasItem(on, item);
    else
        for (int k = 0; k < 2; ++k)
            for (const Worn& x : L.now.part[k].pieces) missing = missing || (x.cat != kSkin && !hasItem(on, x.item));
    if (!missing) return;
    // 1.2.0: a Wardrobe pick over a swap goes on with no build now (wardrobe::setLiveWhen), so a swap piece missing here
    // is the game building them again (a load, Put Clothes Back, a mission): put back, as in 1.1.x.
    if (now - g_winStart > 60.0) g_winStart = now, g_winCount = 0;
    if (++g_winCount > 6) {
        L.paused = true;
        return util::log("swap: the game put %s's own face or body back %d times in a minute: paused", whoName(w), g_winCount - 1);
    }
    util::log("swap: %s's face or body isn't on (the game loaded or built them again): putting it back", whoName(w));
    post("Putting the swap back", util::fmt("Putting %s's face and body back on", whoName(w)), [w] { compose(w, g_lead[w].now); });
}

namespace { extern std::function<void()> g_afterBack; }  // real_ped.inc
// ---- beta 23, for the two looks (two_looks.inc) -------------------------------------------------------------------------------
bool someoneElse(int w) { return (w == 0 || w == 1) && g_lead[w].now.part[FACE].on() && g_lead[w].now.part[BODY].on(); }
double pressedAt() { return g_menuPressAt; }
bool dressedHas(int w, uint32_t item) { return hasItem(g_lead[w == 1].dressed, item); }
void writeAgain() { save(); }
bool lookHolds(int w) {  // the swap they have is on, whole: what's seen is what it should be
    const Lead& L = g_lead[w];
    const Ped me = game::me();
    if (g_working || L.paused || L.dropOnLoad || L.reDress) return false;
    if (L.now.part[FACE].byLook || L.now.part[BODY].byLook) return wearlook::shown(me);
    if (!L.now.part[FACE].on() && !L.now.part[BODY].on()) return true;
    std::vector<Worn> on;
    if (!metaped::worn(me, &on, nullptr) || on.empty()) return false;
    for (const Part& p : L.now.part)  // the head and the body: hair, make-up and the like may be others since
        for (const Worn& x : p.pieces)
            if ((isHead(x.cat) || metaped::buildPart(x.cat)) && !hasItem(on, x.item) && (L.placed.empty() || std::find(L.placed.begin(), L.placed.end(), x.item) != L.placed.end())) return false;
    return true;
}
void undoSlot(int w, int slot) {
    if (w != 0 && w != 1) return;
    Lead& L = g_lead[w];
    if (L.undoAt == slot) return;
    std::swap(L.undo, L.undoOther);
    L.undoAt = slot;
}
// Their own face and body, when no own look has been kept yet (a ped was on when this version came).
void ownPerson() {
    const int w0 = game::lead();
    if (w0 < 0) return;
    run("Back to themselves", util::fmt("Giving %s their own face and body back", whoName(w0)), [](int w) {
        if (!g_lead[w].now.part[FACE].on() && !g_lead[w].now.part[BODY].on()) return;
        if (change(w, State{})) for (int k = 0; k < 2; ++k) ownPartExactly(w, k);
    });
}
// A save made as a ped of your own (beta 5 to 22) that doesn't say how that person's body is shaped: it's read off them, and the
// sliders it was saved with, which counted from the ped's own body, are turned into Jason's or Lucia's.
// beta 25: read off the very look they were saved in. Beta 23 and 24 read the first look of that person's model, who can be built quite
// differently (hanna 4 is look 12: her body went on Lucia thinner than she is). What those filled in is done anew from the save itself,
// which is in it untouched; as soon as anything about a look is changed it's kept from what's seen, without this, so no change is lost.
std::set<uint64_t> g_lookTried;  // this session: it couldn't be read, so the first look's was taken
int savedLook(const json::Value& shape) {
    const json::Value* ped = shape.get("ped");
    return ped && ped->type == json::Value::Object ? std::max(0, std::min(255, int(ped->n("look", 0)))) : 0;
}
bool pedIncomplete(const json::Value& shape) {
    const json::Value *ped = shape.get("ped"), *part = shape.get("body_part");
    if (!ped || ped->type != json::Value::Object || shape.s("body_of").empty()) return false;
    if (shape.flag("ped_read")) {
        const int look = savedLook(shape), read = int(shape.n("ped_look", 0));
        return look > 0 && read != look && !g_lookTried.count(modelFromText(ped->s("look_of")));
    }
    return !part || part->type != json::Value::Object || part->s("shape").empty();
}
void pedComplete(const json::Value& shape, int lead, const std::string& name, std::function<void(const json::Value&)> then) {
    if (g_working) return util::toast("Still changing: try again in a moment.");
    g_working = true;
    omui::working("Getting " + name + " ready", "Reading their body");
    if (!jobs::post("Reading a person's body", [shape, lead, name, then] {
            json::Value all = shape;
            all.set("ped_read", json::Value::boolean(true));
            const json::Value ped = *shape.get("ped");
            Donor d;
            const uint64_t model = modelFromText(ped.s("look_of"));
            const int look = savedLook(shape);
            if (model && look > 0) {
                std::vector<Worn> v;
                wearlook::piecesOfModel(model, look, &v, [&](const Ped& h) { d.bodyRead = bodyshape::readPedBody(h, &d.body) || d.bodyRead; });
                if (!d.bodyRead || d.body.controls.empty()) d = Donor{}, g_lookTried.insert(model), util::log("two looks: \"%s\": the body of look %d couldn't be read: the first look's instead for now", name.c_str(), look);
                else all.set("ped_look", json::Value::number(look));
            }
            if (model && (d.bodyRead || donor(model, &d, true)) && d.bodyRead && !d.body.controls.empty()) {
                if (const json::Value* sliders = ped.get("sliders")) {
                    json::Value body = sliders->get("body") ? *sliders->get("body") : json::Value::object();
                    if (sliders->s("over") != "ped") body = bodyshape::slidersToPed(body, d.body, d.body, lead, true);  // beta 5 could save them twice
                    all.set("body", bodyshape::slidersToLead(body, d.body, lead));
                    for (const char* key : {"face", "fit", "bounce", "stand"}) if (const json::Value* v = sliders->get(key)) all.set(key, *v);
                    all.set("size", json::Value::number(bodyshape::sizeAcross(float(sliders->n("size", 100)), lead, d.body.size, false)));
                } else all.set("body", bodyshape::slidersToLead(json::Value::object(), d.body, lead));
                storyBody(&all, d.body, lead);
                if (const json::Value* sizes = ped.get("sizes")) all.set("sizes", *sizes);
                util::log("two looks: \"%s\" was saved as a ped of its own: its body (look %d) and sliders are %s's now%s", name.c_str(), int(all.n("ped_look", 0)), whoName(lead),
                          shape.flag("ped_read") ? ", again: they had been read off another look of theirs" : "");
            } else util::log("two looks: \"%s\": that person's body couldn't be read: the sliders stay as saved", name.c_str());
            omui::working("");
            g_working = false;
            g_afterBack = [then, all] { then(all); };
        }))
        g_working = false, omui::working("");
}
bool* keepOnLoad() { return &g_keepOnLoad; }
void saveStarts() {
    ++g_redoDepth;
    if (const int w = game::lead(); w >= 0) {
        g_lastClothes[w].clear();
        if (!g_redoing) outside::picked(w);
    }
}
void saveEnds(std::function<void()> fn) {
    if (--g_redoDepth) return;
    if (const int w = game::lead(); w >= 0) g_redo[w] = Redo{util::now(), util::now(), std::move(fn)};
}

// ---- Outfits and swaps -------------------------------------------------------------------------------------------------
bool bodySwappedNow() {
    const int w = game::lead();
    return w >= 0 && g_lead[w].now.part[BODY].on();
}
float wornSize(int lead) {
    if (lead != 0 && lead != 1) return 0.f;
    const Part& b = g_lead[lead].now.part[BODY];
    return b.on() && !b.fresh ? bodyFrom(b.shape).size : 0.f;  // (fresh: its layers didn't go on, so its size hasn't either)
}
bool swappedNow() {
    const int w = game::lead();
    return w >= 0 && (g_lead[w].now.part[FACE].on() || g_lead[w].now.part[BODY].on());
}
// A saved outfit's list without what belongs to the person, not the clothes: the look a swap put on (wear:) and the
// face and body pieces of its 1:1 list (=item:cat:...). Saved as Valentina, it put Valentina's look and head back on
// over the swap (build 8: "except 9 pieces the game wouldn't change", then the outfit fell apart).
std::string cleanOutfit(const std::string& list) {
    std::string out;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.empty() || t.rfind("wear:", 0) == 0) continue;
        if (t[0] == '=') {
            const std::vector<std::string> f = util::split(t.substr(1), ':');
            const uint32_t cat = f.size() >= 2 ? uint32_t(strtoul(f[1].c_str(), nullptr, 16)) : 0;
            if (isFace(cat) || (isBody(cat) && !wardrobe::baseClothes(uint32_t(strtoul(f[0].c_str(), nullptr, 16)), cat))) continue;
        }
        out += (out.empty() ? "" : ",") + t;
    }
    return out;
}
// 1.1.1: an outfit's list names the hair it was saved with (its 1:1 list).
bool listHasHair(const std::string& list) {
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.size() < 2 || t[0] != '=') continue;
        const std::vector<std::string> f = util::split(t.substr(1), ':');
        if (f.size() >= 2 && hairish(uint32_t(strtoul(f[1].c_str(), nullptr, 16)))) return true;
    }
    return false;
}
// The clothes of a saved outfit (its 1:1 list) on the character you play as they are now: swapped face and body, their
// look and all stay; only clothing and accessories change. Not the fresh build from the outfit (it undid the swap): the
// character is built again as it is now (rebuildKeeping), as since 1.3.3 for a character and since 1.3.6 for an outfit. false: the outfit has no 1:1 list (saved before 0.11.0), so it goes on the usual way.
int rmKind(uint32_t cat);  // below
bool makeupCat(uint32_t cat);  // below
// Worker: the places PIECES should have filled and that are empty now get back what was there BEFORE. 1.3.9 (Nate: "no
// pants on some (most) saved peds"): a place is the part of the body, not only the category (pants refused: the shorts,
// skirt or dress from before go back), and the legs are looked at after every outfit, also when the game said all went on.
int giveBack(const Ped& me, const std::string& name, const std::vector<Worn>& pieces, const std::vector<Worn>& before, bool someFailed) {
    std::vector<Worn> now, back;
    if (!game::exists(me) || !metaped::worn(me, &now, nullptr) || now.empty()) return 0;
    unsigned covered = 0, wanted = 0;
    std::string legs;
    for (const Worn& y : now) {
        covered |= wardrobe::covers(y.item, y.cat);
        if (y.item && (wardrobe::covers(y.item, y.cat) & 2)) legs += util::fmt(" %08X(%s)", y.item, metaped::name(y.cat).c_str());
    }
    for (const Worn& x : pieces) wanted |= wardrobe::covers(x.item, x.cat);
    const unsigned bare = wanted & ~covered;
    auto filled = [&now](uint32_t cat) { return std::any_of(now.begin(), now.end(), [cat](const Worn& y) { return y.cat == cat && y.item; }); };
    for (const Worn& b : before) {
        if (!b.item || hasItem(now, b.item) || hasItem(back, b.item) || isFace(b.cat) || isBody(b) || hairish(b.cat)) continue;
        const bool sameCat = someFailed && !filled(b.cat) && std::any_of(pieces.begin(), pieces.end(), [&b](const Worn& x) { return x.cat == b.cat; });
        if (sameCat || (wardrobe::covers(b.item, b.cat) & bare)) back.push_back(b);
    }
    util::log("swap: %s: legs covered by%s%s", name.c_str(), legs.empty() ? " NOTHING" : legs.c_str(), (wanted & 2) ? "" : " (the save has no pants, shorts, skirt or dress)");
    if (back.empty()) return 0;
    const int failed = wearBatch(me, back);
    if (wearlook::lookOn(me))
        for (const Worn& x : back) wearlook::pieceOn(me, x);
    util::log("swap: %s: %zu places the game left empty (pieces it refused on this body) given back what was there: %d didn't go on",
              name.c_str(), back.size(), failed);
    return int(back.size()) - failed;
}
std::vector<Worn> outfitPieces(const std::string& list, bool withHair) {
    std::vector<Worn> pieces;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.size() < 2 || t[0] != '=') continue;
        const std::vector<std::string> f = util::split(t.substr(1), ':');
        if (f.size() < 2) continue;
        Worn x;
        x.item = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
        x.cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
        if (f.size() >= 5) {
            x.key.lo = strtoull(f[2].c_str(), nullptr, 16);
            x.key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16));
            x.key.gender = atoi(f[4].c_str());
            x.keyAt = x.key.lo ? 0 : -1;
        }
        if (!x.item) continue;
        if (wardrobe::clothing(x.item, x.cat) || wardrobe::loosePiece(x.item, x.cat)) pieces.push_back(x);  // 1.3.9: grillz, anklets, towels too
        else if (withHair && hairish(x.cat)) pieces.push_back(x);  // 1.1.1: an outfit + body's hair and its colour, as saved
    }
    return pieces;
}
// Worker, 1.3.9: keys for the pieces of a save that hold none (1.3.8, Nate's Localsexy code: undies E690063B, bra B32AC97E and
// bracelet 07D6490B "no key"): a piece made for the person whose body or face it carries has no key for Lucia's body in the
// default pack, but they wear it by one. Not asked for a piece that's on already (Nate's log, 24 Dec, 22:11:02: 16 of her
// looks read, 14 s, for four pieces she had on). The look they were saved in comes first (1.3.9, Nate: "no pants on some
// (most) saved peds": one saved in look 23 had none, when only the first 16 were read); the others only for a piece the
// game itself has no key for. ALSO: those it does have one for too (it went on by that and didn't hold). How many were keyed.
int keysFromTheirLooks(int w, const Ped& me, std::vector<Worn>* pieces, const std::string& name, bool also) {
    const Lead& L = g_lead[w];
    std::vector<Worn> on;
    metaped::worn(me, &on, nullptr);
    auto lacks = [&](const Worn& x) { return !keyed(x) && !wardrobe::isCatalog(x.item) && !hasItem(on, x.item); };
    auto lost = [&](const Worn& x) {
        metaped::PieceKey k;
        return lacks(x) && (also || !wardrobe::buildKey(me, x.item, &k));
    };
    int found = 0, read = 0;
    std::set<uint64_t> seen;
    for (int k = 0; k < 2; ++k) {
        const Part& p = L.now.part[k];
        if (!p.on() || !p.model || !seen.insert(p.model).second) continue;
        const int count = std::max(0, looks::countOf(me, p.model, nullptr));
        std::vector<int> theirs, others;  // the look of theirs that's on (a face and a body can be from two), then the rest
        for (const Part& q : L.now.part)
            if (q.on() && q.model == p.model)
                if (const int look = q.byLook ? q.look : 0; look < count && std::find(theirs.begin(), theirs.end(), look) == theirs.end()) theirs.push_back(look);
        auto keyThem = [&](const std::vector<Worn>& v) {
            for (Worn& x : *pieces)
                if (lacks(x))
                    for (const Worn& y : v)
                        if (y.item == x.item && keyed(y)) { x.key = y.key, x.keyAt = 0, ++found; break; }
        };
        if (std::any_of(pieces->begin(), pieces->end(), lacks))
            read += wearlook::readLooks(p.model, theirs, [&](int, const std::vector<Worn>& v) { keyThem(v); return !std::any_of(pieces->begin(), pieces->end(), lacks); });
        if (!std::any_of(pieces->begin(), pieces->end(), lost)) continue;
        for (int i = 0; i < std::min(16, count); ++i)
            if (std::find(theirs.begin(), theirs.end(), i) == theirs.end()) others.push_back(i);
        read += wearlook::readLooks(p.model, others, [&](int, const std::vector<Worn>& v) { keyThem(v); return !std::any_of(pieces->begin(), pieces->end(), lost); });
    }
    const int still = int(std::count_if(pieces->begin(), pieces->end(), lacks));
    if (read || found || still)
        util::log("swap: %s: %d pieces with no key keyed from the looks of the person they came from (%d looks read, %d still without)", name.c_str(), found, read, still);
    return found;
}
bool wearOutfitOver(const std::string& list, const std::string& name, bool withHair) {
    const std::vector<Worn> pieces = outfitPieces(list, withHair);
    // 1.3.9 (Nate: "hair color and style should be tied to outfit saves"): an outfit saved with its hair brings it. One from
    // before 1.3.9 leaves the hair as it is, as it did.
    const std::vector<Worn> hairSaved = withHair ? std::vector<Worn>{} : wardrobe::savedHair(list);
    const bool self = !withHair && wardrobe::outfitHasSelf(list);
    const std::vector<Worn> selfSaved = self ? wardrobe::savedSelf(list) : std::vector<Worn>{};
    if (pieces.empty() && wardrobe::savedUnder(list).empty()) return false;
    const int w0 = game::lead();
    if (w0 < 0) return false;
    g_working = true;
    omui::working(util::fmt("Putting on %s", name.c_str()), "Over the face and body you have now");
    ++g_clothesNow;
    if (!jobs::post("Putting on an outfit", [pieces, list, name, withHair, hairSaved, self, selfSaved, w0, pick = g_clothesNow] {
            const int w = game::lead();
            Ped me = game::me();
            const double t0 = util::now();
            if (pick != g_clothesNow) {  // 1.3.9: only the save picked last
                util::log("swap: %s left out: another save was picked after it", name.c_str());
            } else if (w != w0) {  // beta 23: the game's character switch came in between: it was for the other one
                util::log("swap: %s left out: you switched characters before it went on", name.c_str());
            } else if (outside::waiting(w) && goesOnAfter(w)) {  // beta 25: not over what it's putting on them
                g_lastClothes[w].clear();
                for (const Worn& x : pieces) if (wardrobe::clothing(x.item, x.cat)) g_lastClothes[w].push_back(x);
                g_loading = Loading{};
                util::log("swap: %s waits: another mod is building %s again", name.c_str(), whoName(w));
            } else if (w >= 0 && game::exists(me)) {
                g_title = util::fmt("Putting on %s", name.c_str());
                const uint64_t object = metaped::pedObject(me);
                const int changesBefore = game::changes();
                g_lastClothes[w].clear();
                for (const Worn& x : pieces) if (wardrobe::clothing(x.item, x.cat)) g_lastClothes[w].push_back(x);
                std::vector<Worn> before;
                metaped::worn(me, &before, nullptr);
                wardrobe::keysAsHeld(me, &before);  // 2.0.0 beta 4.1: what goes back is what was on, in its own version
                const std::vector<uint32_t> forNow = wearlook::passingNow(me);  // 1.4.1: on, but not yours to keep (another mod's)
                std::vector<Worn> here = pieces;  // 2.0.1: those of a mod that isn't on this PC aren't tried (the menu says so once it's on)
                here.erase(std::remove_if(here.begin(), here.end(), wardrobe::notHere), here.end());
                std::vector<Worn> pieces2 = here;
                keysFromTheirLooks(w, me, &pieces2, name, false);
                wardrobe::loadingSave(true);  // 1.3.9: together, and built once at the end (rebuildKeeping below)
                struct Loaded { ~Loaded() { wardrobe::loadingSave(false); g_loading = Loading{}; } } loaded;
                int left = pieces2.empty() && !pieces.empty() ? 0 : wardrobe::copyOnto(me, pieces2, name);  // 1.3.1: refused pieces tried again in there
                // 2.0.3 (Hanna's log, 2 Jan 02:39:26: a saved character refused halfway, built afresh in there, then "something else built Lucia
                // again meanwhile"): the one built afresh is who the rest of this is about. The one before is gone, so the ped's own top stayed
                // on under the save, and nothing below was done.
                if (!game::exists(me) && game::lead() == w && outside::struck(w) < t0) me = game::me();
                Lead& L = g_lead[w];
                if (left > 0 && !wardrobe::lastCopyRolledBack() && keysFromTheirLooks(w, me, &pieces2, name, true)) {
                    std::vector<Worn> now;  // one the game had a key for, but it wouldn't go on by it: by theirs
                    metaped::worn(me, &now, nullptr);
                    for (size_t i = 0; i < pieces2.size(); ++i)
                        if (!keyed(here[i]) && keyed(pieces2[i]) && !hasItem(now, pieces2[i].item) && wardrobe::wearOwnKey(me, pieces2[i], name)) --left;
                    left = std::max(left, 0);
                }
                // 1.3.3 (Hanna: "no pants on some saved peds"; her log never came, so this is the likely cause): a piece of
                // the outfit the game refused on this body (pants saved on another body) left its place empty. Whatever
                // was there before the outfit goes back in each place the outfit should have filled and didn't.
                giveBack(me, name, pieces, before, left > 0 || here.size() < pieces.size());
                if (left >= 0) wardrobe::wearUnder(me, list, name);
                if (left >= 0 && !hairSaved.empty()) giveHair(me, hairSaved, name);  // before the build below, which draws it
                if (left >= 0 && self) giveSelf(me, selfSaved, name);
                if (withHair && g_loading.hair) wardrobe::hairBackIfNone(me, "after the save");  // 1.3.9: its hair refused: never with none
                // 1.3.3 (Hanna: "Unwanted Piercings and various other jewelry ... when spawning a saved outfit + body"): an
                // outfit + body is a whole look, so jewellery, piercings, hats, glasses and masks it doesn't have (left from
                // before, or brought by the face's look) come off. Clothes, shoes and bags it lacks stay (nobody is left bare).
                // 1.3.6 (a player: an outfit put on after Outfit + Body looked right, the same outfit alone didn't): the same
                // for an outfit from My Outfits. A whole outfit put on 1:1 without a swap takes off what it lacks and is built
                // again too; over a swap it only layered its clothes. The face, body, hair, makeup, tattoos and body sizes
                // stay as they are (this keeps what the build drops, and the sizes are put back on their own).
                if (left >= 0 && game::exists(me)) {
                    std::set<uint32_t> cats;
                    for (const Worn& x : pieces) cats.insert(x.cat);
                    std::vector<Worn> on;
                    int off = 0;
                    if (metaped::worn(me, &on, nullptr))
                        for (const Worn& x : on) {
                            if (!x.item || cats.count(x.cat) || !metaped::listable(x.cat) || hairish(x.cat) || isFace(x.cat) || isBody(x) ||
                                makeupCat(x.cat) || bodyHairCat(x.cat))
                                continue;
                            const int kind = rmKind(x.cat);
                            if (kind != 1 && kind != 2) continue;
                            if (metaped::removeItem(me, x.item, nullptr)) ++off, wearlook::pieceOff(me, x.item);
                            util::log("swap: %s: %08X (%s) isn't in it: taken off", name.c_str(), x.item, metaped::name(x.cat).c_str());
                        }
                    // 1.3.3 (Hanna: hair "only change color/refresh when you remove all clothing"; "some torsos do not show in
                    // sweaters"): what Take Off Everything did that this didn't: the look built again as a whole (the game hides
                    // the body under the clothes, and draws the hair with its colour, when it builds a look)
                    // 1.3.4 (Ednight: "load the my outfit + body but tattoos are gone"): the build could drop pieces put on
                    // by key (tattoos, makeup): they go back on after it
                    // 2.0.2 (Hanna, 31 Dec: "things i didnt have originally were on my ped"; her log: a bra of the ped she wears under the
                    // saved T-shirt, which only the game's own rule had taken off so far, and another mod can switch that rule off):
                    // the pieces in places outside those lists too. Every save since 0.11.0 has them, one saved as clothes only as well.
                    if (!pieces.empty()) off += wardrobe::selfOff(me, pieces, name, true);
                    if (off) settleOff();
                    wardrobe::onceMore(me, pieces2, name, "before the build");  // beta 28
                    if (wearlook::lookOn(me) && metaped::worn(me, &on, nullptr)) {  // 1.3.9: all of it kept with the look
                        on.erase(std::remove_if(on.begin(), on.end(), [](const Worn& x) { return isFace(x.cat) || isBody(x); }), on.end());
                        // 1.4.1: one that was on only for now and isn't in this save still is
                        on.erase(std::remove_if(on.begin(), on.end(), [&](const Worn& x) {
                                     return std::find(forNow.begin(), forNow.end(), x.item) != forNow.end() &&
                                            std::none_of(pieces.begin(), pieces.end(), [&x](const Worn& y) { return y.item == x.item || (keyed(y) && uint32_t(y.key.lo) == x.item); });
                                 }), on.end());
                        wearlook::keepWorn(me, on);
                    }
                    wardrobe::rebuildKeeping(me, name.c_str());
                    g_buildOwed = false;
                    wardrobe::onceMore(game::me(), pieces2, name, "in the build");  // beta 28
                    giveBack(game::me(), name, pieces, before, false);  // 1.3.9: the build can drop the pants too
                    if (off) util::log("swap: %s: %d accessories it doesn't have taken off", name.c_str(), off);
                    util::log("swap: %s: built again with %s (%s), %.1f s since the job started", name.c_str(), withHair ? "its hair" : "the hair on now",
                              withHair ? "a character" : "an outfit", util::now() - t0);
                }
                if (game::exists(game::me())) {  // beta 28: what you put on over no look is yours, also a piece the ped you wore has too
                    std::vector<Worn> yours = pieces2;
                    yours.insert(yours.end(), hairSaved.begin(), hairSaved.end());
                    yours.insert(yours.end(), selfSaved.begin(), selfSaved.end());
                    wearlook::choseThese(game::me(), yours);
                }
                if (withHair || !hairSaved.empty()) {  // the hair that just went on is the one held now (the swap's hair watch put the old one back)
                    std::vector<Worn> on;
                    metaped::worn(me, &on, nullptr);
                    learnHair(L, on);
                    L.hairWant = hairOf(L, on);
                    L.hairUntil = util::now() + 20.0;
                    L.hairFixes = 0;
                }
                if ((L.now.part[FACE].byLook || L.now.part[BODY].byLook) && wearlook::lookOn(me)) metaped::worn(me, &L.mine, nullptr);
                // 1.3.8 (Nate's log: boots 64897FFC "no key", then "0 didn't go on"): what didn't go on is counted on the
                // character there now, and said by name
                // 2.0.0 beta 4.1 (Nate's log, 27 Dec 16:41:40: "the game has no version of it for this body", and nothing had been
                // refused: another hat was on in its place): on is the very piece that was saved, and why it isn't is what happened
                std::string notOn;
                int notCount = 0;
                std::set<wardrobe::NotOn> whys;
                // 1.3.9 (his log, 23:32:20: "the game has no version of them for this body" for eight pieces that had just been
                // on): another mod built them again in the middle of this, so nothing on them now says what fits
                const bool cut = game::lead() != w || !game::exists(me) || outside::struck(w) >= t0 || (metaped::pedObject(game::me()) != object && game::changes() == changesBefore);
                if (cut) left = -2;
                if (left >= 0) {
                    const std::vector<Worn> now = [] { std::vector<Worn> v; metaped::worn(game::me(), &v, nullptr); return v; }();
                    for (const Worn& x : here)
                        if (metaped::name(x.cat) != "haircolor" && !wardrobe::isOnAsSaved(game::me(), now, x)) {
                            ++notCount;
                            const wardrobe::NotOn why = wardrobe::whyNot(game::me(), x);
                            whys.insert(why);
                            util::log("swap: %s: %08X (%s), saved %s, isn't on: %s", name.c_str(), x.item, metaped::name(x.cat).c_str(),
                                      keyed(x) ? util::fmt("in version %08X", uint32_t(x.key.lo >> 32)).c_str() : "without its version", wardrobe::whyNotText(why, false).c_str());
                            if (notCount <= 3) notOn += (notOn.empty() ? "" : ", ") + wardrobe::displayName(x.item, x.cat);
                        }
                    for (const Worn& x : hairSaved)  // 1.3.9: its hairstyle too
                        if (metaped::hair(x.cat) && !wardrobe::hairColourPiece(x) && !wardrobe::notHere(x) && !hasItem(now, x.item) && !(keyed(x) && hasItem(now, uint32_t(x.key.lo)))) {
                            ++notCount, whys.insert(wardrobe::whyNot(game::me(), x));
                            if (notCount <= 3) notOn += (notOn.empty() ? "" : ", ") + wardrobe::displayName(x.item, x.cat);
                        }
                    left = now.empty() ? std::max(left, notCount) : notCount;  // what's on now is the answer, however many tries it took
                }
                std::string unsure;  // an older save: the piece is known, which version of it isn't
                for (const Worn& x : pieces)
                    if (left == 0 && wardrobe::versionUnknown(x)) {
                        util::log("swap: %s: %08X (%s) was saved without its version", name.c_str(), x.item, metaped::name(x.cat).c_str());
                        if (unsure.empty()) unsure = wardrobe::displayName(x.item, x.cat);
                    }
                if (left == 0 && !unsure.empty())
                    util::notify("%s: %s. %s was saved without its exact version: if it looks different, put the right one on and save again", whoName(w), name.c_str(), unsure.c_str());
                else if (left == 0) util::toast("%s: %s", whoName(w), name.c_str());  // 1.2.0: no "didn't fit" (in the log below)
                else if (cut) util::log("swap: %s: cut off: something else built %s again meanwhile", name.c_str(), whoName(w));
                else if (left > 0)
                    util::notify("%s: %s, except %s%s (%s)", whoName(w), name.c_str(), notOn.c_str(), notCount > 3 ? util::fmt(" and %d more", notCount - 3).c_str() : "",
                                 whys.size() == 1 ? wardrobe::whyNotText(*whys.begin(), notCount > 1).c_str() : "why each one: ViceHook.log");
                util::log("swap: %s put on over the swap: %zu clothing pieces, %d didn't go on", name.c_str(), pieces.size(), left);
                g_title.clear();
            }
            omui::working("");
            g_working = false;
            ui::refresh();
        }))
        g_working = false, omui::working("");
    return true;
}

// An outfit just went on from My Outfits: it can carry the face and body it was saved in (and it takes a look off),
// so the face and body you swapped go back on over it, right after it.
void keepAfterOutfit() {
    const int w = game::lead();
    if (w < 0 || (!g_lead[w].now.part[FACE].on() && !g_lead[w].now.part[BODY].on())) return;
    g_keepPending = true;
    if (!jobs::post("Keeping your face and body", [w] {
            if (game::lead() == w) {
                g_title = util::fmt("Keeping %s's face and body", whoName(w));
                omui::working(g_title, "Over the outfit you put on");
                compose(w, g_lead[w].now);
                g_title.clear();
                omui::working("");
            }
            g_keepPending = false;
            ui::refresh();
        }))
        g_keepPending = false;
}
// Default Jason / Default Lucia (My Characters): their own face and body, every Body Shape slider at its start.
void backToDefault() {
    const int w0 = game::lead();
    if (w0 >= 0 && library::lookSlot(w0) == 1) return library::ownLookThen([] { backToDefault(); });  // beta 23: it's theirs that starts over, not the ped
    run("Your default body", util::fmt("Giving %s their default body", whoName(w0)), [](int w) {
        // 1.1.3: Jason or Lucia as the game makes them, whatever was on before: a look from Wear Their Look off, the swaps
        // off, and their own face, body, skin and hair from a fresh ped of their own model put on by key. Before, Default
        // put back what had been kept as "their own", which could be someone else's (Mandy, Valentina).
        Lead& L = g_lead[w];
        Ped me = game::me();
        if (wearlook::lookOn(me)) {
            step("Taking the look off");
            wearlook::takeOff(nullptr, false);
            me = game::me();
        }
        L.now.part[BODY].prev.clear();  // the sliders go to their start below, not to the ones from before a swap
        if (L.now.part[FACE].on() || L.now.part[BODY].on()) change(w, State{});
        std::vector<Worn> hair;
        if (gameOwn(w, me, &hair)) {
            step("Putting their own face, body and hair on");
            std::vector<Worn> want = L.own[FACE];
            want.insert(want.end(), L.own[BODY].begin(), L.own[BODY].end());
            want.insert(want.end(), hair.begin(), hair.end());
            const int failed = wearBatch(me, want);
            WAIT(0);
            std::vector<Worn> on;
            metaped::worn(me, &on, nullptr);
            // 1.2.0: once their own head and body are on, everything else of a face, a body or hair comes off, whatever place
            // it's in (a clone's eyes, teeth or body layers in a place their own has nothing of were left on before)
            const bool headOn = std::any_of(want.begin(), want.end(), [&](const Worn& x) { return isHead(x.cat) && hasItem(on, x.item); });
            const bool bodyOn = std::any_of(want.begin(), want.end(), [&](const Worn& x) { return place(x) == "body" && hasItem(on, x.item); });
            int gone = 0;
            for (const Worn& y : on) {
                if (!(isFace(y.cat) || isBody(y) || hairish(y.cat)) || hasItem(want, y.item)) continue;
                const std::string pl = place(y);
                const bool replaced = std::any_of(want.begin(), want.end(), [&](const Worn& x) { return place(x) == pl && hasItem(on, x.item); });
                const bool stray = (isFace(y.cat) && headOn) || (isBody(y) && bodyOn);
                if (replaced || stray) metaped::removeItem(me, y.item, nullptr), ++gone;
            }
            if (!headOn || !bodyOn) util::log("swap: %s's own %s didn't go on: what's there was left as it is", whoName(w), !headOn ? "head" : "body");
            util::log("swap: %d pieces of someone else's face, body or hair taken off", gone);
            WAIT(0);
            metaped::worn(me, &on, nullptr);
            L.mine = on;
            L.hairWant = hairOf(L, on);
            L.hairUntil = util::now() + 20.0;
            L.hairFixes = 0;
            util::log("swap: %s back to the game's own face, body and hair: %zu pieces, %d didn't go on", whoName(w), want.size(), failed);
        }
        haircolour::seenAs(w, 0, "");  // beta 28: a save that went on just before this had its hair in another color: not on this one
        L.now = State{};
        L.undo.clear();  // nothing to step back into: someone else's face or body isn't one Undo away any more
        L.paused = false;
        save();
        json::Value none = json::Value::object();
        std::string why;
        bodyshape::serviceSet(whoKey(w), none, &why);
        util::toast("%s is back to their default: their own face, body, skin and hair, every Body Shape slider at its start.", whoName(w));
    });
}

// ---- Copy Someone's Outfit (Wardrobe): the clothes of the person you aim at, else the nearest ----
void copyNearestOutfit(const Near* them = nullptr) {
    g_nearAt = -1;
    const Near n = them ? *them : nearest();
    if (!n.valid()) return util::notify("Nobody close enough. Walk up to someone (within 25 m), or aim at them, and select it again.");
    if (!session::ownPed() && leadNow() < 0) return;  // 1.4.1: ZexM's own ped too, piece by piece
    std::string who, outfit, why;
    if (wardrobe::serviceCurrent(&who, &outfit, &why)) g_outfitBefore = outfit, g_outfitWho = who;
    const Ped ped = n.ped;
    g_working = true;
    const models::Model* m = models::find(models::PEDS, n.model);
    const std::string name = m ? personName(m->name) : "them";
    omui::working(util::fmt("Copying %s's outfit", name.c_str()), "Their clothes and accessories, on you");
    if (!jobs::post("Copying an outfit", [ped, name] {
            const int w = game::lead();
            if (!game::exists(ped)) util::notify("They walked off. Walk up to someone and try again.");
            else {
                std::string label;
                const int left = wardrobe::copyOutfitOf(ped, &label);
                if (left == -2) util::notify("%s has no clothes to copy.", name.c_str());
                else if (left == 0) util::toast("You're wearing %s's outfit. Save it in %s to keep it; Put My Outfit Back undoes it.", name.c_str(), library::outfitsName());
                else if (left > 0) util::toast("You're wearing %s's outfit. Save it in %s to keep it; Put My Outfit Back undoes it.", name.c_str(), library::outfitsName());
                if (left >= 0 && w >= 0 && (g_lead[w].now.part[FACE].byLook || g_lead[w].now.part[BODY].byLook))
                    metaped::worn(game::me(), &g_lead[w].mine, nullptr);  // the clothes over a swap's look are these now
            }
            omui::working("");
            g_working = false;
            ui::refresh();
        }))
        g_working = false, omui::working("");
}
void outfitRows(ui::Menu& m) {
    m.action("Copy Nearest Person", "Walk up to anyone (or aim at them) and select: their clothes and accessories go on you. "
             "Your face, body and hair stay.", [] { copyNearestOutfit(); })
        .val([] { return nearText(); });
    if (!g_outfitBefore.empty())
        m.action("Put My Outfit Back", "What you wore before the last copy.", [] {
            std::string why;
            if (!wardrobe::serviceWear(g_outfitWho, g_outfitBefore, "your outfit", &why)) return util::notify("Couldn't put it back: %s", why.c_str());
            keepAfterOutfit();
        });
}
// ---- Ready-Made Outfits (1.3.0, Wardrobe): every look of everyone in the game, clothes only, on you ----
// A person's looks are their outfits (uniforms, costumes, a story character's mission clothes...). One is read off a
// hidden ped of theirs, as Face Swap reads a face, and only its clothes and accessories go on: your face, body and hair stay.
int g_rmPage = -1, g_rmList = -1, g_rmLooks = -1;
std::string g_rmCat, g_rmSearch, g_rmName;
bool g_rmEveryone = false;  // men's and women's outfits both listed (they may not fit)
uint64_t g_rmModel = 0;
std::map<uint64_t, int> g_rmCount;  // looks per person, read once (-1 unreadable, -2 being read)
bool rmFits(uint64_t key, int sex) { return g_rmEveryone || sexOf(key) == sex; }
// 1.3.1, Face & Body > Makeup > Makeup From Someone: the People list picks a person whose makeup goes on you (their
// lipstick, eyeshadow, eyeliner, blush...), not their outfits. The game won't give the catalog's makeup to Lucia or Jason
// (Nate's log: "the game wouldn't add 80s Pop Shimmer to Lucia's wardrobe", and it has no piece of its own to put on).
bool g_rmMakeup = false;
bool g_rmBodyHair = false;  // 1.3.2: the People list picks whose body hair goes on you (with g_rmMakeup: a person, not outfits)
int g_mkPick = -1, g_bhPick = -1, g_hsPick = -1;
bool g_rmHairOnly = false;  // 1.3.3 (Hanna: "all hair styles in the games data base"): the People list picks whose hairstyle goes on you
// 1.3.3 (Hanna: makeup "says they're not for the body selected for any npc not lucia"): the catalog's makeup is made for
// Jason's and Lucia's faces. For someone in the Director's scene, Makeup From Someone puts another person's makeup on
// them instead, made for their face by the game's key builder. game::exists(g_mkFor) is that person; else it's you.
Ped g_mkFor;
std::string g_mkForName;
int g_mkForSex = -1;  // 0 male, 1 female
bool mkForOther() { return game::exists(g_mkFor) && g_mkFor != game::me(); }
// 1.3.2 (Jamie Cross: "body hair from Kenton, Naked John, Nate Bozer, Vinny Capsik ... and keep it"): a person's body hair
// is the piece in the Chest Hair place (0x775184B7, the place Jason's own chest hair B2024167 fills).
// 1.3.2 (Nate's log: body hair found on nobody but Naked John; the places other men's pieces fill): body hair has
// categories of its own besides chest hair, found by hashing names against those places: bodyhair (A228CC57, on Nate
// Bozer, Moses Watkins and Mx Organizer), leghair (904BB7CE) and their colours (1A6F9D53, 926F8865); each with its alt and
// proxy copies. The engine's category names don't list them, so they're matched by hash here.
bool bodyHairCat(uint32_t cat) {
    static const uint32_t kHairOfBody[] = {
        0x775184B7u, 0x49EE9212u, 0xFB4967A8u,  // chesthair (alt, proxy)
        0xA228CC57u, 0x2B3F474Eu, 0x487DDE35u,  // bodyhair
        0x1A6F9D53u, 0xE0CEB27Cu, 0xD766E162u,  // bodyhaircolor
        0x904BB7CEu, 0x85960AFBu, 0xB3228FA4u,  // leghair
        0x926F8865u, 0x6465BA80u, 0xD91CEEDFu,  // leghaircolor
    };
    if (std::find(std::begin(kHairOfBody), std::end(kHairOfBody), cat) != std::end(kHairOfBody)) return true;
    const std::string n = util::lower(metaped::name(cat));
    return n.find("chesthair") != std::string::npos || n.find("bodyhair") != std::string::npos ||
           n.find("armhair") != std::string::npos || n.find("leghair") != std::string::npos;
}
void wearBodyHairOf(uint64_t model, const std::string& name);
// 1.3.3: someone's hairstyle (and its colour) on you, as Ready-Made Outfits puts it on with Apply Hairstyle: any person in
// the game, so every hairstyle the game's people wear, not only the Wardrobe's.
void wearHairOf(uint64_t model, const std::string& name) {
    if (leadNow() < 0) return;
    g_working = true;
    omui::working(util::fmt("Putting on %s's hairstyle", name.c_str()), "Your face, body and clothes stay");
    if (!jobs::post("Putting on someone's hairstyle", [model, name] {
            const int w = game::lead();
            const Ped me = game::me();
            std::vector<Worn> v, pieces;
            if (w >= 0 && game::exists(me)) {
                if (!wearlook::piecesOfModel(model, 0, &v)) wearlook::piecesOfModel(model, -1, &v);
                for (const Worn& x : v)
                    if (hairish(x.cat)) pieces.push_back(x);
                if (v.empty()) util::notify("%s couldn't be read just now. Try again in a moment.", name.c_str());
                else if (pieces.empty()) util::notify("%s has no hairstyle the game lists as hair. Try someone else.", name.c_str());
                else {
                    const int left = wardrobe::copyOnto(me, pieces, name);
                    if (left < 0 || left >= int(pieces.size())) util::notify("%s's hairstyle didn't go on. Try someone else.", name.c_str());
                    else {
                        Lead& L = g_lead[w];
                        std::vector<Worn> on;
                        metaped::worn(me, &on, nullptr);
                        learnHair(L, on);
                        L.hairWant = hairOf(L, on);
                        L.hairUntil = util::now() + 20.0;
                        L.hairFixes = 0;
                        util::toast("You have %s's hairstyle. Undo takes it off again.", name.c_str());
                    }
                    util::log("hairstyle: %s's (0x%016llX): %zu pieces, %d didn't go on", name.c_str(), (unsigned long long)model, pieces.size(), left);
                }
            }
            omui::working("");
            g_working = false;
            ui::refresh();
        }))
        g_working = false, omui::working("");
}
bool makeupCat(uint32_t cat) {
    const std::string n = util::lower(metaped::name(cat));
    return n.rfind("makeup", 0) == 0 || n.find("blush") != std::string::npos || n.find("lipstick") != std::string::npos ||
           n.find("eyeshadow") != std::string::npos || n.find("eyeliner") != std::string::npos;
}
// 2.0.0 beta 2: what the job does, on its own: the new menu's Put On does several of these in one job (putOnTicked).
void makeupWork(uint64_t model, const std::string& name, bool other, const Ped& target) {
    const Ped me = other ? target : game::me();
    std::vector<Worn> v, pieces;
    if (game::exists(me)) {
        if (!wearlook::piecesOfModel(model, 0, &v)) wearlook::piecesOfModel(model, -1, &v);
        // 1.3.2 (Nate: "it says vicki doesnt wear any makeup ... which is not true"): a story character's own makeup
        // has no key in its record, and was taken for none. It's counted now, and goes on by the key the game
        // builds for your body when there is one.
        int theirs = 0;
        for (Worn x : v) {
            if (!makeupCat(x.cat)) continue;
            ++theirs;
            if (!keyed(x)) {
                metaped::PieceKey k;
                if (!metaped::pieceKey(me, x.item, &k, nullptr)) continue;
                x.key = k, x.keyAt = 0;
            }
            pieces.push_back(x);
        }
        if (v.empty()) util::notify("%s couldn't be read just now. Try again in a moment.", name.c_str());
        else if (!theirs) util::notify("%s wears no makeup the game lists as makeup. Try someone else.", name.c_str());
        else if (pieces.empty()) {
            util::notify("%s's makeup is part of their own face, so the game only shows it with their face. Take their face too to get it.",
                         name.c_str());
            util::log("makeup: %s's %d makeup pieces have no key for your body", name.c_str(), theirs);
        } else {
            const int failed = wearBatch(me, pieces);
            if (!other && wearlook::lookOn(me))
                for (const Worn& x : pieces) wearlook::pieceOn(me, x);  // kept with the look
            if (failed < int(pieces.size())) {
                if (other) util::toast("%s is wearing %s's makeup", g_mkForName.c_str(), name.c_str());
                else util::toast("You're wearing %s's makeup", name.c_str());
            }
            else util::notify("%s's makeup didn't go on. Try someone else.", name.c_str());
            util::log("makeup: %s's makeup (0x%016llX): %zu pieces, %d didn't go on", name.c_str(), (unsigned long long)model, pieces.size(), failed);
        }
    }
}
void wearMakeupOf(uint64_t model, const std::string& name) {
    const bool other = mkForOther();
    if (!other && leadNow() < 0) return;
    const Ped target = other ? g_mkFor : Ped();
    g_working = true;
    omui::working(util::fmt("Putting on %s's makeup", name.c_str()), other ? util::fmt("On %s", g_mkForName.c_str()) : "Your face, hair and clothes stay");
    if (!jobs::post("Putting on someone's makeup", [model, name, other, target] {
            makeupWork(model, name, other, target);
            omui::working("");
            g_working = false;
            ui::refresh();
        }))
        g_working = false, omui::working("");
}
void bodyHairWork(uint64_t model, const std::string& name) {
    const Ped me = game::me();
    std::vector<Worn> v, pieces;
    if (game::exists(me)) {
        if (!wearlook::piecesOfModel(model, 0, &v)) wearlook::piecesOfModel(model, -1, &v);
        // 1.3.2 (Nate: "apparently nobody has body hair... which isnt true"): only their first look was read, and
        // body hair may come only with another one (shirtless, swimwear). Up to six of their looks are read now,
        // until one has it; the log lists the places their pieces fill, to find body hair kept elsewhere.
        auto hasHair = [](const std::vector<Worn>& w) { return std::any_of(w.begin(), w.end(), [](const Worn& x) { return bodyHairCat(x.cat); }); };
        if (!v.empty() && !hasHair(v)) {
            const int looks = std::min(6, looks::countOf(me, model));
            for (int l = 1; l < looks; ++l) {
                std::vector<Worn> w;
                if (wearlook::piecesOfModel(model, l, &w) && hasHair(w)) {
                    util::log("body hair: %s's body hair is in their look %d", name.c_str(), l);
                    v = w;
                    break;
                }
            }
            if (!hasHair(v)) {
                std::string places;
                for (const Worn& x : v) places += " " + metaped::name(x.cat);
                util::log("body hair: none found on %s in %d looks; their first look's places:%s", name.c_str(), std::max(1, looks), places.c_str());
            }
        }
        int theirs = 0;
        for (Worn x : v) {
            if (!bodyHairCat(x.cat)) continue;
            ++theirs;
            if (!keyed(x)) {
                metaped::PieceKey k;
                if (!metaped::pieceKey(me, x.item, &k, nullptr)) continue;
                x.key = k, x.keyAt = 0;
            }
            pieces.push_back(x);
        }
        if (v.empty()) util::notify("%s couldn't be read just now. Try again in a moment.", name.c_str());
        else if (!theirs) util::notify("%s has no body hair of their own. Try someone else.", name.c_str());
        else if (pieces.empty()) {
            util::notify("%s's body hair is made for their body only, so the game won't put it on yours. Try someone else.", name.c_str());
            util::log("body hair: %s's %d pieces have no key for your body", name.c_str(), theirs);
        } else {
            // their body hair replaces yours: what's in that place now comes off first
            std::vector<Worn> on;
            metaped::worn(me, &on, nullptr);
            for (const Worn& y : on)
                if (bodyHairCat(y.cat) && !hasItem(pieces, y.item)) metaped::removeItem(me, y.item, nullptr);
            const int failed = wearBatch(me, pieces);
            if (wearlook::lookOn(me))
                for (const Worn& x : pieces) wearlook::pieceOn(me, x);  // kept with the look
            if (failed < int(pieces.size()) && game::lead() >= 0) {
                g_bodyHairOn[game::lead()] = pieces;
                g_bodyHairAt[game::lead()] = util::now();
                g_bodyHairBack[game::lead()] = 0;
                g_bodyHairGone[game::lead()] = -1;
            }
            if (failed < int(pieces.size())) util::toast("You have %s's body hair", name.c_str());
            else util::notify("%s's body hair didn't go on. Try someone else.", name.c_str());
            util::log("body hair: %s's (0x%016llX): %zu pieces, %d didn't go on", name.c_str(), (unsigned long long)model, pieces.size(), failed);
        }
    }
}
void wearBodyHairOf(uint64_t model, const std::string& name) {
    if (leadNow() < 0) return;
    g_working = true;
    omui::working(util::fmt("Putting on %s's body hair", name.c_str()), "Your face, hair and clothes stay");
    if (!jobs::post("Putting on someone's body hair", [model, name] {
            bodyHairWork(model, name);
            omui::working("");
            g_working = false;
            ui::refresh();
        }))
        g_working = false, omui::working("");
}
// What kind of extra a piece is, by its category's name: 0 clothes (always), 1 jewellery, 2 hats, glasses and masks,
// 3 shoes, 4 bags and gear; hair (and its colour) by hairish().
int rmKind(uint32_t cat) {
    const std::string n = util::lower(metaped::name(cat));
    auto has = [&n](std::initializer_list<const char*> w) { return std::any_of(w.begin(), w.end(), [&n](const char* x) { return n.find(x) != std::string::npos; }); };
    if (has({"necklace", "earring", "bracelet", "ring", "watch", "piercing", "chain", "wrist", "anklet", "grill"})) return 1;
    if (has({"hat", "helmet", "glasses", "eyewear", "mask", "cap", "headphone", "earbud"})) return 2;
    if (has({"shoe", "boot", "sneaker", "sandal", "heel", "footwear"})) return 3;
    if (has({"bag", "backpack", "sling", "holster", "belt", "pouch"})) return 4;
    return 0;
}
bool rmWanted(const Worn& x) {
    if (hairish(x.cat)) return g_rmHair;
    if (!metaped::listable(x.cat)) return false;
    switch (rmKind(x.cat)) {
        case 1: return g_rmJewellery;
        case 2: return g_rmHats;
        case 3: return g_rmShoes;
        case 4: return g_rmBags;
        default: return true;
    }
}
void readySwitches(ui::Menu& m) {
    m.toggle("Apply Hairstyle & Hair Color", &g_rmHair, "On: their hairstyle and hair colour come with the outfit.", [] { save(); });
    m.toggle("Apply Jewellery", &g_rmJewellery, "Necklaces, earrings, bracelets, rings, watches and piercings.", [] { save(); });
    m.toggle("Apply Hats, Glasses & Masks", &g_rmHats, "Hats, helmets, glasses, masks and headphones.", [] { save(); });
    m.toggle("Apply Shoes", &g_rmShoes, "Their shoes and boots.", [] { save(); });
    m.toggle("Apply Bags & Gear", &g_rmBags, "Bags, backpacks, belts and holsters.", [] { save(); });
}
void readyPick(ui::Menu& m) {
    m.title = "Ready-Made Outfits";
    const int sex = sexNow();
    if (sex < 0) return void(m.info("Play as Jason or Lucia", "Outfits are listed for the character you play."));
    readySwitches(m);
    m.action("Search by Name...", "Type part of a name: police, chef, Cal, lifeguard...", [] {
        ui::textInput("Search outfits:", g_rmSearch, [](const std::string& s) {
            g_rmSearch = util::trim(s);
            g_rmCat.clear();
            g_rmMakeup = false;
            if (!g_rmSearch.empty()) ui::push(g_rmList);
        });
    });
    m.toggle("Show Everyone's Outfits", &g_rmEveryone, sex == 1 ? "On: men's outfits are listed too. They're made for a man's body, so some pieces may not fit Lucia."
                                                                : "On: women's outfits are listed too. They're made for a woman's body, so some pieces may not fit Jason.");
    std::vector<std::string> cats;
    for (const models::Category& c : models::categories(models::PEDS)) {
        if (!listedCategory(c.name)) continue;
        for (int i : c.items) {
            const models::Model& md = models::list(models::PEDS)[size_t(i)];
            if (md.state >= 0 && rmFits(md.key, sex)) { cats.push_back(c.name); break; }
        }
    }
    std::stable_sort(cats.begin(), cats.end(), [](const std::string& a, const std::string& b) {
        auto rank = [](const std::string& n) { return n == "Story Characters" ? 0 : n == "Celebrities & Cameos" ? 1 : n == "Story Missions" ? 2 : 3; };
        return rank(a) != rank(b) ? rank(a) < rank(b) : a < b;
    });
    for (const std::string& c : cats) m.link(c, g_rmList, "Everyone in this group, with their outfits.", [c] { g_rmCat = c, g_rmSearch.clear(), g_rmMakeup = false, g_rmBodyHair = false, g_rmHairOnly = false; });
}
void makeupPick(ui::Menu& m) {
    m.title = "Makeup From Someone";
    if (!mkForOther()) g_mkFor = Ped();
    const int sex = mkForOther() ? g_mkForSex : sexOfLead(game::lead());
    if (sex < 0) return void(m.info("Play as Jason or Lucia", "People are listed for the character you play."));
    m.action("Search by Name...", "Type part of a name: Valentina, Mandy, bartender...", [] {
        ui::textInput("Search people:", g_rmSearch, [](const std::string& s) {
            g_rmSearch = util::trim(s);
            g_rmCat.clear();
            g_rmMakeup = true, g_rmBodyHair = false, g_rmHairOnly = false;
            if (!g_rmSearch.empty()) ui::push(g_rmList);
        });
    });
    for (const std::string& c : categories(sex))
        m.link(c, g_rmList, "Everyone in this group. Select one: their makeup goes on you.", [c] { g_rmCat = c, g_rmSearch.clear(), g_rmMakeup = true, g_rmBodyHair = false, g_rmHairOnly = false; });
}
void bodyHairPick(ui::Menu& m) {
    m.title = "Body Hair From Someone";
    const int sex = sexOfLead(game::lead());
    if (sex < 0) return void(m.info("Play as Jason or Lucia", "People are listed for the character you play."));
    m.action("Search by Name...", "Type part of a name: Kenton, Nate Bozer, Vinny, John...", [] {
        ui::textInput("Search people:", g_rmSearch, [](const std::string& s) {
            g_rmSearch = util::trim(s);
            g_rmCat.clear();
            g_rmMakeup = g_rmBodyHair = true, g_rmHairOnly = false;
            if (!g_rmSearch.empty()) ui::push(g_rmList);
        });
    });
    for (const std::string& c : categories(sex))
        m.link(c, g_rmList, "Everyone in this group. Select one: their body hair goes on you.", [c] { g_rmCat = c, g_rmSearch.clear(), g_rmMakeup = g_rmBodyHair = true, g_rmHairOnly = false; });
}
void hairStylePick(ui::Menu& m) {
    m.title = "Hairstyle From Someone";
    const int sex = sexOfLead(game::lead());
    if (sex < 0) return void(m.info("Play as Jason or Lucia", "People are listed for the character you play."));
    m.action("Search by Name...", "Type part of a name: Valentina, Mandy, bartender...", [] {
        ui::textInput("Search people:", g_rmSearch, [](const std::string& s) {
            g_rmSearch = util::trim(s);
            g_rmCat.clear();
            g_rmMakeup = true, g_rmBodyHair = false, g_rmHairOnly = true;
            if (!g_rmSearch.empty()) ui::push(g_rmList);
        });
    });
    for (const std::string& c : categories(sex))
        m.link(c, g_rmList, "Everyone in this group. Select one: their hairstyle goes on you.",
               [c] { g_rmCat = c, g_rmSearch.clear(), g_rmMakeup = true, g_rmBodyHair = false, g_rmHairOnly = true; });
}
void readyCount(uint64_t model) {
    if (g_rmCount.count(model)) return;
    g_rmCount[model] = -2;
    if (!jobs::post("Reading their outfits", [model] {
            std::string why;
            const int n = looks::countOf(game::me(), model, &why);
            g_rmCount[model] = n;
            if (n < 0) util::log("ready-made outfits: 0x%016llX's looks couldn't be read: %s", (unsigned long long)model, why.c_str());
            ui::refresh();
        }))
        g_rmCount.erase(model);
}
void readyList(ui::Menu& m) {
    m.title = g_rmSearch.empty() ? g_rmCat : "\"" + g_rmSearch + "\"";
    const int sex = g_rmMakeup && !g_rmBodyHair && mkForOther() ? g_mkForSex : g_rmMakeup ? sexOfLead(game::lead()) : sexNow();
    if (sex < 0) return void(m.info("Play as Jason or Lucia", "Outfits are listed for the character you play."));
    if (!g_rmMakeup) m.section("What comes with it", "off: you keep yours"), readySwitches(m), m.section("People", "select one to see their outfits");
    const std::string q = util::lower(g_rmSearch);
    std::vector<std::pair<std::string, uint64_t>> rows;
    for (const models::Category& c : models::categories(models::PEDS)) {
        if ((q.empty() && c.name != g_rmCat) || !listedCategory(c.name)) continue;
        for (int i : c.items) {
            const models::Model& md = models::list(models::PEDS)[size_t(i)];
            if (md.state < 0 || !rmFits(md.key, sex)) continue;
            const std::string shown = personName(md.name);
            if (!q.empty() && util::lower(shown).find(q) == std::string::npos && util::lower(md.name).find(q) == std::string::npos) continue;
            if (std::none_of(rows.begin(), rows.end(), [&md](const std::pair<std::string, uint64_t>& r) { return r.second == md.key; }))
                rows.emplace_back(shown, md.key);
        }
    }
    std::sort(rows.begin(), rows.end());
    for (const auto& r : rows) {
        const uint64_t key = r.second;
        const std::string name = r.first;
        if (g_rmMakeup && g_rmHairOnly) {
            m.action(name, "Select: their hairstyle goes on you. Your face, body and clothes stay.", [key, name] { wearHairOf(key, name); });
            continue;
        }
        if (g_rmMakeup && g_rmBodyHair) {
            m.action(name, "Select: their body hair goes on you. Your face, hair and clothes stay.", [key, name] { wearBodyHairOf(key, name); });
            continue;
        }
        if (g_rmMakeup) {
            m.action(name, "Select: their makeup goes on you. Your face, hair and clothes stay.", [key, name] { wearMakeupOf(key, name); });
            continue;
        }
        m.link(name, g_rmLooks, "Their outfits. Only the clothes and accessories go on you.", [key, name] {
            g_rmModel = key, g_rmName = name;
            readyCount(key);
        });
    }
    if (rows.empty()) m.info("Nobody found", q.empty() ? "No one here fits your character." : "Try part of the name.");
}
void readyWork(uint64_t model, int look, const std::string& name) {
    const int w = game::lead();
    const Ped me = game::me();
    std::vector<Worn> v, pieces;
    if ((w < 0 && !session::ownPed()) || !game::exists(me)) {
    } else if (!wearlook::piecesOfModel(model, look, &v)) {
        util::notify("%s couldn't be read just now. Try it again in a moment.", name.c_str());
    } else {
        for (const Worn& x : v)
            if (rmWanted(x)) pieces.push_back(x);
        if (pieces.empty()) util::notify("%s has no clothes to put on.", name.c_str());
        else {
            g_title = util::fmt("Putting on %s", name.c_str());
            int left = w < 0 ? wardrobe::copyOutfit(pieces, name) : wardrobe::copyOnto(me, pieces, name);
            g_title.clear();
            // 1.3.8 (Nate's log: 1 on, 5 refused, a green tick): what's really on is counted before anything is said
            int wanted = 0;
            for (const Worn& x : pieces) wanted += metaped::name(x.cat) != "haircolor";
            const int onNow = left < 0 ? 0 : wardrobe::piecesWornNow(game::me(), pieces);  // the ped now: a fresh build makes a new one
            if (left >= 0) left = std::max(left, wanted - onNow);
            if (left < 0) util::notify("%s didn't go on. Try it again in a moment.", name.c_str());
            else if (wardrobe::lastCopyRolledBack())
                util::notify("%s didn't go on: the game refused %d of its %d pieces, so your clothes stay as they were.", name.c_str(), left, wanted);
            else {
                if (g_rmHair && w >= 0) {  // the hair that just went on is the one held now (the swap's hair watch put the old one back)
                    Lead& L = g_lead[w];
                    std::vector<Worn> on;
                    metaped::worn(me, &on, nullptr);
                    learnHair(L, on);
                    L.hairWant = hairOf(L, on);
                    L.hairUntil = util::now() + 20.0;
                    L.hairFixes = 0;
                }
                if (left > 0)
                    util::notify("You're wearing %s, except %d of its pieces the game wouldn't put on. Undo puts your outfit back.", name.c_str(), left);  // (as a ZexM server's own ped: Put My Outfit Back)
                else
                    util::toast("You're wearing %s. Save it in %s to keep it; Undo or Put My Outfit Back undoes it.", name.c_str(), library::outfitsName());
                if (w >= 0 && (g_lead[w].now.part[FACE].byLook || g_lead[w].now.part[BODY].byLook))
                    metaped::worn(me, &g_lead[w].mine, nullptr);  // the clothes over a swap's look are these now
            }
            util::log("ready-made outfits: %s (0x%016llX, look %d): %zu pieces, %d didn't go on", name.c_str(),
                      (unsigned long long)model, look, pieces.size(), left);
        }
    }
}
void wearReady(uint64_t model, int look, const std::string& name) {
    if (!session::ownPed() && leadNow() < 0) return;  // 1.4.1
    std::string who, outfit, why;
    if (wardrobe::serviceCurrent(&who, &outfit, &why)) g_outfitBefore = outfit, g_outfitWho = who;
    g_working = true;
    omui::working(util::fmt("Putting on %s", name.c_str()), "Its clothes and accessories, on you");
    if (!jobs::post("Putting on a ready-made outfit", [model, look, name] {
            readyWork(model, look, name);
            omui::working("");
            g_working = false;
            ui::refresh();
        }))
        g_working = false, omui::working("");
}
void readyLooks(ui::Menu& m) {
    m.title = g_rmName.empty() ? "Outfits" : g_rmName + "'s Outfits";
    const uint64_t model = g_rmModel;
    const std::string who = g_rmName.empty() ? "Their" : g_rmName + "'s";
    m.section("What comes with it", "off: you keep yours");
    readySwitches(m);
    m.section("Outfits", "select one to put it on");
    m.action("As They Come", "The outfit " + (g_rmName.empty() ? std::string("they") : g_rmName) + " wears when they show up in the world.",
             [model, who] { wearReady(model, -1, who + " outfit"); });
    const auto it = g_rmCount.find(model);
    const int n = it == g_rmCount.end() ? -2 : it->second;
    if (n == -2) m.info("Reading their outfits...", "A moment: the list fills in by itself.");
    else if (n < 0) m.info("Their other outfits couldn't be read", "As They Come still works. Back out and in to try again.");
    for (int i = 0; i < n; ++i)
        m.action(util::fmt("Outfit %d", i + 1), "Select: its clothes and accessories go on you. Your face, body and hair stay.",
                 [model, i, who] { wearReady(model, i, util::fmt("%s outfit %d", who.c_str(), i + 1)); });
    m.section("Put it back");
    if (!g_outfitBefore.empty())
        m.action("Put My Outfit Back", "What you wore before the last outfit you put on here or copied.", [] {
            std::string why;
            if (!wardrobe::serviceWear(g_outfitWho, g_outfitBefore, "your outfit", &why)) return util::notify("Couldn't put it back: %s", why.c_str());
            keepAfterOutfit();
        });
}
int readyPage();
// 1.3.3: Makeup From Someone for P (someone in the Director's scene; sex 0 male, 1 female), or for you (makeupForMe)
int makeupPageFor(const Ped& p, const std::string& name, int sex) {
    g_mkFor = p, g_mkForName = name, g_mkForSex = sex;
    return makeupPeoplePage();
}
void makeupForMe() { g_mkFor = Ped(); }
int makeupPeoplePage() {
    readyPage();
    if (g_mkPick < 0) {
        g_mkPick = ui::create("Makeup From Someone", "makeup_people");
        ui::get(g_mkPick).rebuild = [](ui::Menu& m) { makeupPick(m); };
    }
    return g_mkPick;
}
// 1.3.3 (Jamie Cross: "if you spawn a male npc and remove all clothing, they have the ken-doll effect, is there a way to
// enable their parts?"). A try, for an adult man in the Director's scene only: the body layers a nudist man of the
// street has and he lacks (not clothing, hair, head, eyes, teeth, makeup or body hair, and not the body itself), put on
// him keyed for his body. Which layer holds the anatomy isn't known yet; the log lists what was found and what went on,
// so a log tells us. Takes nothing off him.
int anatomyOn(const Ped& p, const std::string& who, std::string* why) {
    auto no = [why](const char* w) { if (why) *why = w; return -1; };
    if (!game::exists(p) || p == game::me()) return no("pick a man in your scene");
    const char b = wearlook::bodyOf(game::modelOf(p));
    if (b != 'm' && b != 'M' && b != 'b') return no("this is for grown men's bodies only");
    uint64_t src = 0;
    std::string srcName;
    for (const models::Model& md : models::list(models::PEDS))
        if (md.state >= 0 && md.name.rfind("a_m_", 0) == 0 && md.name.find("_nudist_nude_") != std::string::npos) { src = md.key, srcName = md.name; break; }
    if (!src) return no("no nudist man found in the game's people list");
    std::vector<Worn> v, on;
    if (!wearlook::piecesOfModel(src, 0, &v) && !wearlook::piecesOfModel(src, -1, &v)) return no("couldn't read a nudist man just now");
    metaped::worn(p, &on, nullptr);
    auto skip = [](uint32_t cat) {
        if (metaped::listable(cat) || metaped::buildPart(cat) || hairish(cat) || makeupCat(cat) || bodyHairCat(cat)) return true;
        const std::string n = util::lower(metaped::name(cat));
        for (const char* w : {"head", "eye", "teeth", "lash", "brow", "nail", "tattoo"})
            if (n.find(w) != std::string::npos) return true;
        return false;
    };
    std::string theirs, his, added;
    for (const Worn& x : v) theirs += " " + metaped::name(x.cat);
    for (const Worn& x : on) his += " " + metaped::name(x.cat);
    std::vector<Worn> pieces;
    for (Worn x : v) {
        if (skip(x.cat)) continue;
        if (std::any_of(on.begin(), on.end(), [&x](const Worn& y) { return y.cat == x.cat || y.item == x.item; })) continue;
        metaped::PieceKey k;
        if (!metaped::pieceKey(p, x.item, &k, nullptr)) continue;
        x.key = k, x.keyAt = 0;
        pieces.push_back(x);
        added += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
    }
    util::log("anatomy: %s (body %c); %s's places:%s; his:%s; to add:%s", who.c_str(), b, srcName.c_str(), theirs.c_str(), his.c_str(),
              added.empty() ? " none" : added.c_str());
    if (pieces.empty()) return no("nothing a nudist man has is missing on him (the log lists both)");
    const int failed = wearBatch(p, pieces);
    util::log("anatomy: %s: %zu layers tried, %d didn't go on", who.c_str(), pieces.size(), failed);
    return int(pieces.size()) - failed;
}
int hairStylePeoplePage() {
    if (g_hsPick < 0) {
        g_hsPick = ui::create("Hairstyle From Someone", "makeup_people");
        ui::get(g_hsPick).rebuild = [](ui::Menu& m) { hairStylePick(m); };
    }
    return g_hsPick;
}
int bodyHairPeoplePage() {
    readyPage();
    if (g_bhPick < 0) {
        g_bhPick = ui::create("Body Hair From Someone", "makeup_people");
        ui::get(g_bhPick).rebuild = [](ui::Menu& m) { bodyHairPick(m); };
    }
    return g_bhPick;
}
int readyPage() {
    if (g_rmPage < 0) {
        g_rmPage = ui::create("Ready-Made Outfits", "ready_outfits");
        g_rmList = ui::create("People", "ready_outfits_list");
        g_rmLooks = ui::create("Outfits", "ready_outfits_looks");
        ui::get(g_rmList).remember = ui::get(g_rmLooks).remember = false;
        ui::get(g_rmPage).rebuild = [](ui::Menu& m) { readyPick(m); };
        ui::get(g_rmList).rebuild = [](ui::Menu& m) { readyList(m); };
        ui::get(g_rmLooks).rebuild = [](ui::Menu& m) {
            if (g_rmCount.count(g_rmModel) && g_rmCount[g_rmModel] == -1) g_rmCount.erase(g_rmModel), readyCount(g_rmModel);
            readyLooks(m);
        };
    }
    return g_rmPage;
}
void saveSettings() { save(); }
// 1.2.0: Face & Body's own rows: the whole person near you, Undo, and back to your own (Restore Character has the last too).
void stopHairWatch() {  // every menu press (omui's setOnAction) and Undo's key
    for (Lead& L : g_lead) L.hairUntil = 0;
    g_menuPressAt = util::now();
}
void forgetSwaps(int w) {
    if (w != 0 && w != 1) return;
    Lead& L = g_lead[w];
    if (!L.now.part[FACE].on() && !L.now.part[BODY].on()) return;
    if (L.now.part[BODY].on() && !L.now.part[BODY].prev.empty()) bodyshape::setBodyText(L.now.part[BODY].prev, whoKey(w));
    L.now = State{};
    L.mine.clear();
    L.paused = false;
    L.hairWant.clear(), L.hairUntil = 0;  // beta 7: nor is the swap's hair put back for a while after
    save();
    util::log("swap: %s restored: the face and body swap forgotten", whoName(w));
}
int g_fullPage = -1;

int fullPage() {
    // 1.3.9: Full Swap, beside Face Swap and Body Swap: anyone from the list or the person near you, all of them
    if (g_fullPage < 0) {
        facePage();  // the people pages
        g_fullPage = ui::create("Full Swap", "full_swap");
        ui::get(g_fullPage).remember = false;
        ui::get(g_fullPage).rebuild = [](ui::Menu& p) {
            p.link("Choose Someone", g_pick, "Pick anyone in the game: their face, body, skin, hair and clothes on you. Change anything "
                   "from there; Undo puts you back.", [] { g_mode = 2; });
            p.action("Someone Near You", "The person in front of you (or the one you aim at), all of them, exactly as they are. Undo "
                     "puts all of it back.", [] { cloneNearest(); })
                .val([] { return nearText(realNow()); });
        };
    }
    return g_fullPage;
}
void cloneRow(ui::Menu& m) {
    m.link("Full Swap", fullPage(), "Become someone else entirely: face, body, skin, hair and clothes, from the list or the person "
           "near you. Customize from there.")
        .testing();  // 1.3.4: it takes the face too
}
// 1.3.4 (Nate, on Ednight's torso and arms missing after a body type and a save: "we need to make it easier"): one press
// that builds the character again as a whole where they stand, with everything kept (face and body swap, look, outfit,
// hair and its colour, tattoos, body shape). No save to load, nothing reset.
void fixRow(ui::Menu& m) {
    m.action("Fix Missing Body Parts", "Torso, arms or legs not showing under clothes, or hair in the wrong colour? Builds your "
             "character again where you stand. Everything stays: face and body swap, outfit, hair, tattoos and body shape.", [] {
        const int w = game::lead();
        if (w < 0) return util::notify("This is for Jason and Lucia: Restore Original Character first.");
        jobs::post("Fixing your character", [w] {
            const Ped me = game::me();
            if (!game::exists(me) || game::lead() != w) return;
            util::log("fix: Fix Missing Body Parts pressed for %s", whoName(w));
            const int back = wardrobe::rebuildKeeping(me, "Fix Missing Body Parts");
            if (failsafe::broken())
                util::notify("%s's head or body itself is missing, which this can't put back: use Reset to Original %s below.", whoName(w), whoName(w));
            else if (back < 0) util::notify("The game didn't build %s again just now. Try again in a moment, out of a car or cutscene.", whoName(w));
            else util::notify("%s built again, with everything kept.", whoName(w));
            ui::refresh();
        });
    });
}
void undoRow(ui::Menu& m) {
    m.action("Undo Last Change", "Steps back one change, any change: a swap, a clone, clothes, hair, body shape (up to 30). "
             "Also on " + omui::undoKeysText() + ", anywhere.", [] { undo(); })
        .val([] { return library::undoSteps() ? util::fmt("%zu", library::undoSteps()) : std::string("Nothing yet"); });
}
void resetRow(ui::Menu& m) {
    const int w = game::lead();
    const std::string who = w < 0 ? std::string("My Own") : std::string("Original ") + whoName(w);
    m.action("Reset to " + who, "Jason or Lucia exactly as the game makes them: their own face, body, skin and hair, any other "
             "person's face or body taken off, and every Body Shape slider back at its start. Your clothes stay.",
             [] { backToDefault(); })
        .saveAs("Reset to My Own");
}
std::string personLabel(const std::string& model) { return personName(model); }  // 1.3.2, the Director
// ---- 1.4.1: someone else on the ped a ZexM server gave you -------------------------------------------------------------
// Nate, on his own server: "outfits are loading but the body is still the previous spawned ped". The ped stays the one ZexM made
// and knows (its engine keeps hold of it, and hands it to the server): another one is never put in its place, and its model is
// ZexM's to change, in its own character screen. What goes on is a person's whole look (head, eyes, body, skin, hair, clothes),
// by the game's own look call, as it dresses any ped; then what a save has otherwise, by key. The ped's height and body sliders
// stay as they are. ZexM dresses its player again at each join, so nothing of this is put back by itself. Not tried in the game yet.
namespace {
struct OwnWas { Ped ped; uint64_t model = 0; int look = -1; std::vector<Worn> on; };  // what ZexM had them as, before our first change
struct OwnNow { Ped ped; uint64_t model = 0; int look = 0; std::string name; };       // who they are by us
OwnWas g_ownWas;
OwnNow g_ownNow;
bool ownWasHere() { return session::ownPed() && !g_ownWas.on.empty() && g_ownWas.ped == game::me() && g_ownWas.model == game::modelOf(game::me()); }
bool ownNowHere() { return ownWasHere() && g_ownNow.model && g_ownNow.ped == game::me(); }
const char* ownLog() { return session::on() ? "zexm" : "real ped"; }
std::string g_ownShown;  // 2.0.0 beta 5: what the next one who goes on is called: the save's name, else the person's
void ownKeep() {  // once per ped, before anything of ours is on (the menu runs only once ZexM is done loading you)
    static double next = 0;
    if (!session::ownPed() || !session::allowed() || ownWasHere() || jobs::busy() || util::now() < next) return;
    next = util::now() + 1.0;
    std::vector<Worn> on;
    const Ped me = game::me();
    if (metaped::worn(me, &on, nullptr) && !on.empty()) g_ownWas = OwnWas{me, game::modelOf(me), -1, on}, g_ownNow = OwnNow{};
}
struct OwnWant {
    uint64_t model = 0;         // whose whole look goes on first, and which of theirs
    int look = 0;
    std::string name;           // who that is ("" the ped's own)
    std::vector<Worn> parts;    // face and body pieces that go on over it, by key
    std::vector<Worn> style;    // hair, makeup, tattoos
    bool whole = false;         // the style is all of that kind: what it doesn't have comes off
};
uint32_t headOf(const std::vector<Worn>& v) {
    for (const Worn& x : v) if (isHead(x.cat) && x.item) return x.item;
    return 0;
}
// Worker: `want` on, each in place of what's in its place; whole: the rest of the hair, makeup and tattoos off. How many didn't go on.
// kept: the save's own face and body pieces, on already (beta 10: lipstick is filed with the face, and came off again as "not in the makeup").
int ownPieces(const Ped& me, const std::vector<Worn>& want, bool whole, const std::vector<Worn>& kept = {}) {
    const int failed = want.empty() ? 0 : wearBatch(me, want);
    WAIT(0);
    std::vector<Worn> on;
    metaped::worn(me, &on, nullptr);
    const bool hair = std::any_of(want.begin(), want.end(), [&on](const Worn& x) { return wardrobe::headHair(x.item, x.cat) && !wardrobe::hairColourPiece(x) && hasItem(on, x.item); });
    const bool colour = std::any_of(want.begin(), want.end(), [&on](const Worn& x) { return wardrobe::hairColourPiece(x) && hasItem(on, x.item); });
    for (const Worn& y : on) {
        if (!y.item || hasItem(want, y.item) || hasItem(kept, y.item)) continue;
        const std::string pl = place(y);
        bool off = std::any_of(want.begin(), want.end(), [&](const Worn& x) { return place(x) == pl && hasItem(on, x.item); });
        if (!off && whole && styleCat(y.cat)) {
            if (wardrobe::hairColourPiece(y)) off = colour;
            else if (wardrobe::headHair(y.item, y.cat)) off = hair;  // never left without any
            else off = bodyHairCat(y.cat) || (wardrobe::selfPiece(y.item, y.cat) && !wardrobe::naturalPiece(y.item, y.cat));
        }
        if (off) metaped::removeItem(me, y.item, nullptr);
    }
    return failed;
}
// Worker: 1 on, 0 it isn't (said why; what they had is back). quiet (2.0.0 beta 5): you're a ped of theirs already, so only the log says it.
int wearOwn(const OwnWant& w, bool quiet = false) {
    const Ped me = game::me();
    const auto say = [quiet](const std::string& t) { quiet ? util::log("real ped: %s", t.c_str()) : util::notify("%s", t.c_str()); return 0; };
    std::vector<Worn> was, theirs, on;
    if (!session::ownPed() || !session::allowed() || !metaped::worn(me, &was, nullptr) || was.empty()) return say("Your character can't be read just now. Try again in a moment.");
    const uint64_t mine = game::modelOf(me);
    if (!ownWasHere()) {
        g_ownWas = OwnWas{me, mine, -1, was};
        g_ownNow = OwnNow{};
    }
    const std::string who = w.name.empty() ? std::string("your own character") : w.name;
    bodyshape::PedBody size;
    bodyshape::readPedBody(me, &size);
    util::log("%s: %s goes on the ped you control (model 0x%016llX, body %d, size %.3f): look %d of 0x%016llX, %zu parts by key, %zu of hair, makeup and tattoos", ownLog(), who.c_str(),
              (unsigned long long)mine, metaped::bodyGender(me), double(size.size), w.look, (unsigned long long)w.model, w.parts.size(), w.style.size());
    step("Getting " + who + " ready");
    if (!wearlook::piecesOfModel(w.model, w.look, &theirs) || theirs.empty())
        return say("Couldn't get " + who + " ready: the game didn't make them. Try again in a moment.");
    looks::pinKit(w.model);
    if (!game::exists(me) || me != game::me()) return say("Your character changed before it started. Try again.");
    step("Putting " + who + " on");
    std::string why;
    const looks::Result r = looks::wearFrom(me, w.model, w.look, &why);
    if (r != looks::Result::Done) {
        util::log("%s: the look call said %s (%s)", ownLog(), looks::text(r), why.c_str());
        return say(who + " didn't go on: " + (why.empty() ? std::string(looks::text(r)) : why) + ".");
    }
    for (int i = 0; i < 60 && game::exists(me) && !vh::invoke<BOOL>(0x273014C35F437051ull, me); ++i) WAIT(50);  // IS_PED_READY_TO_RENDER
    const uint32_t head = headOf(theirs);
    bool shows = false;
    for (const double until = util::now() + 3.0; !shows && util::now() < until && game::exists(me);) {
        shows = metaped::worn(me, &on, nullptr) && (head ? hasItem(on, head) : std::any_of(on.begin(), on.end(), [&](const Worn& x) { return hasItem(theirs, x.item); }));
        if (!shows) WAIT(100);
    }
    size_t there = 0;
    for (const Worn& x : theirs) there += hasItem(on, x.item);
    util::log("%s: %s: %zu of the look's %zu pieces on, their head %08X %s", ownLog(), who.c_str(), there, theirs.size(), head, shows ? "on" : "NOT on");
    if (!shows) {
        std::vector<Worn> back = keyedOf(FACE, was);
        for (const Worn& x : was) if (!isFace(x.cat) && keyed(x)) back.push_back(x);
        ownPieces(me, back, false);
        return say("The game took " + who + ", but the face on you didn't change, so it's put back.");
    }
    for (const Worn& y : on)  // what was on before and isn't theirs
        if (y.item && hasItem(was, y.item) && !hasItem(theirs, y.item)) metaped::removeItem(me, y.item, nullptr);
    int failed = 0;
    if (!w.parts.empty()) step("Putting the rest on"), failed += ownPieces(me, w.parts, false);
    if (!w.style.empty() || w.whole) step("Putting on the hair, makeup and the rest"), failed += ownPieces(me, w.style, w.whole, w.parts);
    if (failed) util::log("%s: %s: %d pieces didn't go on", ownLog(), who.c_str(), failed);
    g_ownNow = OwnNow{me, w.model, w.look, w.name};
    return 1;
}
// Worker, after their clothes went on over it: built as a whole, so nothing of the body that other clothes hid stays hidden. A
// build that takes the face back is undone by putting the look on once more, and left at that.
void ownBuilt(const OwnWant& w, const std::function<void()>& clothes) {
    std::vector<Worn> on;
    const Ped me = game::me();
    if (!metaped::worn(me, &on, nullptr)) return;
    const uint32_t head = headOf(on);
    step("Building it as a whole");
    wardrobe::rebuildKeeping(me, w.name.empty() ? "your character" : w.name.c_str());
    if (metaped::worn(me, &on, nullptr) && (!head || hasItem(on, head))) return;
    util::log("%s: the build took head %08X off again: the look once more, without a build", ownLog(), head);
    if (wearOwn(w, !session::on())) clothes();
}
void watchOwn(const std::string& name) {
    std::vector<Worn> on;
    if (!metaped::worn(game::me(), &on, nullptr)) return;
    std::vector<uint32_t> want;
    for (const Worn& x : on) if (x.item) want.push_back(x.item);
    wardrobe::watchOwn(name, want);
}
void runOwn(const std::string& title, std::function<void()> fn) {
    if (g_working) return util::toast("Still changing: try again in a moment.");  // (another job, like a list being read: it waits its turn)
    g_working = true;
    omui::working(title, "Starting");
    if (!jobs::post(session::on() ? "Changing your ZexM character" : "Changing who you are", [title, fn] {
            g_title = title;
            if (session::ownPed() || !session::on()) fn();
            else util::notify("This works on the character a ZexM server gave you.");
            g_title.clear();
            omui::working("");
            g_working = false;
            ui::refresh();
        }))
        g_working = false, omui::working("");
}
#include "real_ped.inc"
void rememberOutfit() {
    std::string who, outfit, why;
    if (wardrobe::serviceCurrent(&who, &outfit, &why)) g_outfitBefore = outfit, g_outfitWho = who;
}
void becomeOwn(uint64_t model) {
    const models::Model* m = models::find(models::PEDS, model);
    const std::string name = m ? personName(m->name) : "them";
    if (pedForSex(model, name)) return;
    if (!session::on() && !realFits(model, true)) return;
    rememberOutfit();
    const Before before = whoBefore();
    runOwn("Turning you into " + name, [model, name, before] {
        OwnWant w;
        w.model = model, w.name = name;
        g_ownShown = name;
        if (!beThem(w, before)) return;
        watchOwn(name);
        saidBecame(name, 0);
    });
}
void nearestOwn(const Near* them) {
    g_nearAt = -1;
    const Near n = them ? *them : nearest(!session::on());
    if (!n.valid()) return util::notify("Nobody close enough. Walk up to someone (within 25 m), or aim at them, and select it again.");
    const models::Model* m = models::find(models::PEDS, n.model);
    const std::string name = m ? personName(m->name) : "them";
    if (!session::on() && !realFits(n.model, true)) return;
    rememberOutfit();
    const Before before = whoBefore();
    runOwn("Turning you into " + name, [ped = n.ped, model = n.model, name, before] {
        if (!game::exists(ped)) return util::notify("They walked off. Walk up to someone and try again.");
        step("Reading them as they are");
        Donor live;
        OwnWant w;
        if (!liveDonor(ped, &live, &w.style)) return util::notify("Couldn't read them. Walk up to someone else and try again.");
        const std::vector<Worn> clothes = wardrobe::clothesOf(ped);
        w.model = model, w.name = name, w.whole = true;
        w.look = lookOfLive(-1, ped, model, live, FACE);
        if (w.look < 0) w.look = 0, w.parts = live.pieces;
        g_ownShown = name;
        if (!beThem(w, before)) return;
        const auto dress = [clothes, name] { step("Putting their clothes on"); wardrobe::copyOutfit(clothes, name); };
        dress();
        ownBuilt(w, dress);
        watchOwn(name);
        saidBecame(name, 0);
    });
}
void backToOwnPed() {
    if (!ownWasHere()) return util::notify("You're the character ZexM gave you.");
    runOwn("Turning you back", [] {
        const OwnWas was = g_ownWas;
        OwnWant w;
        w.model = was.model, w.whole = true;
        for (const Worn& x : was.on) {
            if (isFace(x.cat) || isBody(x)) { if (keyed(x)) w.parts.push_back(x); }
            else if (styleCat(x.cat)) w.style.push_back(x);
        }
        // which of their model's looks they came in: the one with their head
        std::vector<int> idx;
        const int n = looks::countOf(game::me(), was.model);
        for (int i = 0; i < std::min(n, 60); ++i) idx.push_back(i);
        const uint32_t head = headOf(was.on);
        if (head && std::none_of(w.parts.begin(), w.parts.end(), [](const Worn& x) { return isHead(x.cat); }))
            wearlook::readLooks(was.model, idx, [&](int i, const std::vector<Worn>& v) { return hasItem(v, head) ? (w.look = i, true) : false; }, -1, head);
        if (!wearOwn(w)) return;
        std::vector<Worn> clothes;
        for (const Worn& x : was.on) if (wardrobe::clothing(x.item, x.cat)) clothes.push_back(x);
        const auto dress = [clothes] { step("Putting your clothes back"); wardrobe::copyOutfit(clothes, "your own clothes"); };
        dress();
        ownBuilt(w, dress);
        g_ownNow = OwnNow{};
        watchOwn("Your ZexM character");
        util::toast("Back to the character ZexM gave you. If anything is off, join again: ZexM dresses you anew.");
    });
}
// A save's own words for a piece: styleText, for any place.
void partsText(const char* key, const std::vector<Worn>& v, json::Value* shape) {
    json::Value a = json::Value::array();
    for (const Worn& x : v) if (a.arr.size() < 96) a.arr.push_back(json::Value::string(styleText(x)));
    shape->set(key, std::move(a));
}
}  // namespace
std::string ownName() { return session::story() ? pedName() : ownNowHere() ? g_ownNow.name : ""; }
// UI fiber: the person you are on a ZexM server, for a save: whose look is under it, and every piece of the face, body, hair,
// makeup and tattoos that's on, by key. What can't be put back by a save is named in g_notHeld.
bool ownToShape(json::Value* shape) {
    g_notHeld.clear();
    const Ped me = game::me();
    std::vector<Worn> on, parts, style, looksOwn;
    if (!session::ownPed() || !metaped::worn(me, &on, nullptr) || on.empty()) return false;
    const bool ours = ownNowHere();
    const uint64_t model = ours ? g_ownNow.model : game::modelOf(me);
    bool noHead = false;
    for (Worn x : on) {
        const bool part = isFace(x.cat) || isBody(x);
        if (!x.item || (!part && !styleCat(x.cat))) continue;
        metaped::PieceKey k;
        if (!keyed(x) && !(part && metaped::buildPart(x.cat)) && metaped::pieceKey(me, x.item, &k, nullptr)) x.key = k, x.keyAt = 0;
        if (!keyed(x)) {
            if (part) noHead = noHead || isHead(x.cat);  // it comes with the look
            else if (!ours && wardrobe::selfPiece(x.item, x.cat) && !wardrobe::naturalPiece(x.item, x.cat)) g_notHeld.push_back(wardrobe::displayName(x.item));
            continue;
        }
        (part ? parts : style).push_back(x);
    }
    if (noHead && !ours) g_notHeld.push_back("your exact face");
    shape->set("mp", json::Value::boolean(true));
    shape->set("who", json::Value::string(PED::IS_PED_MALE(me) ? "jason" : "lucia"));
    shape->set("look_of", json::Value::string(modelText(model)));
    shape->set("look", json::Value::number(ours ? g_ownNow.look : 0));
    shape->set("look_known", json::Value::boolean(ours));  // else the head has to be among the parts
    shape->set("look_name", json::Value::string(ours ? g_ownNow.name : ""));
    partsText("parts", parts, shape);
    partsText("style", style, shape);
    shape->set("whole", json::Value::boolean(true));
    if (session::story()) {  // 2.0.0 beta 5: and the sliders, which work on a ped of your own
        json::Value sliders;
        std::string why;
        if (bodyshape::serviceGet("ped", &sliders, &why)) sliders.set("who", json::Value::string("")), sliders.set("over", json::Value::string("ped")), shape->set("sliders", sliders);  // over (beta 5.1): counted from the ped's own body
        shape->set("sizes", json::Value::string(director::leadSizesText()));
    }
    util::log("%s: this character for a save: look %d of 0x%016llX, %zu face and body pieces and %zu of hair, makeup and tattoos by key; by name only: %zu", ownLog(), ours ? g_ownNow.look : 0,
              (unsigned long long)model, parts.size(), style.size(), g_notHeld.size());
    return true;
}
// 2.0.0 beta 5.1: the body of a ped's save, story safe: BODY is that person's shape, so it's matched on Jason or Lucia as Body Swap does.
void storyBody(json::Value* shape, const bodyshape::PedBody& body, int lead) {
    const json::Value* part = shape->get("body_part");
    if (!part || part->type != json::Value::Object) return;
    json::Value p = *part;
    p.set("shape", json::Value::string(bodyStr(body)));
    shape->set("body_part", p);
    const Part& now = g_lead[lead].now.part[BODY];
    shape->set("own_body", json::Value::string(now.on() && !now.prev.empty() ? now.prev : bodyshape::bodyText(whoKey(lead))));
    shape->set("size_worn", json::Value::boolean(true));
}
bool storyShape(json::Value* shape) {
    if (!shape->flag("mp")) return true;  // it came from story mode
    const uint64_t model = modelFromText(shape->s("look_of"));
    std::vector<Worn> pieces;
    for (const json::Value& v : shape->list("parts")) {
        Worn x;
        if (v.type == json::Value::String && styleFrom(v.str, &x, true) && keyed(x)) pieces.push_back(x);
    }
    const Donor d = ownDonor(pieces);
    const bool known = shape->flag("look_known");
    if (!model || (!known && directPart(FACE, d).empty())) return false;
    json::Value out = json::Value::object();
    out.set("who", json::Value::string(shape->s("who")));
    out.set("body", json::Value::object());
    out.set("size", json::Value::number(100));
    const bool lead = game::leadOfModel(model) >= 0;
    const models::Model* m = models::find(models::PEDS, model);
    for (int k = 0; k < 2; ++k) {
        Part p;
        p.model = model, p.id = m ? m->name : "", p.name = m ? personName(m->name) : "them", p.look = int(shape->n("look", 0));
        p.pieces = known ? std::vector<Worn>{} : directPart(k, d);
        p.byLook = p.pieces.empty();
        out.set(k == FACE ? "face_of" : "body_of", json::Value::string(lead ? "" : !p.id.empty() ? p.id : modelText(model)));
        if (!lead) out.set(k == FACE ? "face_part" : "body_part", partJson(p));
    }
    for (const char* key : {"style", "whole"}) if (const json::Value* v = shape->get(key)) out.set(key, *v);
    *shape = std::move(out);
    return true;
}
namespace {
// Worker: what a saved character puts on a ped of its person's own model (SHAPE: its "ped" when it was saved as one). Shared by the ped
// you become (ownFromShape) and a friend (friend_look.inc). It only reads the save.
int leadLook(const json::Value& shape, int its, Part p[2]) {  // a save made on Jason or Lucia: its face and body, and whose look goes on (-1: their own)
    for (int k = 0; k < 2; ++k) {
        if (partFrom(its == 0 ? 1 : 0, k, shape.get(k == FACE ? "face_part" : "body_part"), &p[k], true)) continue;
        const uint64_t of = modelFromText(shape.s(k == FACE ? "face_of" : "body_of"));  // a code from before the parts were in it
        if (of) p[k].model = of, p[k].byLook = true, p[k].name = nameOfId(shape.s(k == FACE ? "face_of" : "body_of"));
    }
    if (p[BODY].matched) p[BODY] = Part{};  // their own body, by its sliders
    const Part &f = p[FACE], &b = p[BODY];
    const auto known = [](const Part& q) { return q.on() && q.model < 0xFFFFFFFF00000000ull; };  // (partsFromOutfit: nobody's model is known, only the pieces)
    return f.byLook ? FACE : b.byLook ? BODY : known(f) && known(b) ? BODY : -1;
}
OwnWant wantOf(const json::Value& shape, const std::string& who, const std::string& name) {
    OwnWant w;
    for (const json::Value& v : shape.list("style")) {
        Worn x;
        if (v.type == json::Value::String && styleFrom(v.str, &x) && w.style.size() < 96) w.style.push_back(x);
    }
    w.whole = shape.flag("whole");
    const int its = who == "jason" ? 0 : who == "lucia" ? 1 : -1;
    if (shape.flag("mp")) {
        w.model = modelFromText(shape.s("look_of")), w.look = std::max(0, std::min(255, int(shape.n("look", 0)))), w.name = shape.s("look_name");
        for (const json::Value& v : shape.list("parts")) {
            Worn x;
            if (v.type == json::Value::String && styleFrom(v.str, &x, true) && keyed(x) && w.parts.size() < 96) w.parts.push_back(x);
        }
    } else {
        const uint64_t own = its < 0 ? 0 : game::leadBody(its == 0 ? 1 : 0);
        Part p[2];
        const int from = leadLook(shape, its, p);  // whose look goes on; the other's part over it
        w.model = from >= 0 ? p[from].model : own, w.look = from >= 0 ? p[from].look : 0;
        w.name = from >= 0 ? p[from].name : who == "jason" ? "Jason" : "Lucia";
        for (int k = 0; k < 2; ++k) {
            if (from >= 0 && p[k].on() && p[k].model == w.model) {  // beta 5.1: saved by its pieces: those, whichever of that person's looks they're from
                if (!session::on() && !p[k].byLook) w.parts.insert(w.parts.end(), p[k].pieces.begin(), p[k].pieces.end());
                continue;
            }
            if (k == from) continue;
            std::vector<Worn> v = p[k].pieces;
            Donor d;
            if (!p[k].on() && from >= 0 && own && donor(own, &d)) v = directPart(k, d);
            if (v.empty() && (p[k].on() || from >= 0)) util::log("zexm: \"%s\": its %s has no pieces of its own to go on by: the look's stays", name.c_str(), thing(k));
            w.parts.insert(w.parts.end(), v.begin(), v.end());
        }
    }
    return w;
}
}  // namespace
// UI fiber: a saved character (or only a face and body, dress empty) on that ped. dress: its clothes, on the worker.
void ownFromShape(const json::Value& saved, const std::string& who, const std::string& name, std::function<int()> given) {
    const json::Value* const ped = saved.get("ped");  // 2.0.0 beta 5: saved as a ped of your own: that has all of it
    const json::Value shape = ped && ped->type == json::Value::Object ? *ped : saved;
    const Before before = whoBefore();
    if (session::on() && pedForSave(shape, who, name, given)) return;
    runOwn("Putting on " + name, [shape, who, name, given, before] {
        std::function<int()> dress = given;
        OwnWant w = wantOf(shape, who, name);
        const int sex = sexNow();
        int its = who == "jason" ? 0 : who == "lucia" ? 1 : -1;
        if (const int s = sexOf(w.model); s >= 0) its = s;
        int clothes = 0;
        const bool other = sex >= 0 && its >= 0 && its != sex;
        if (!session::on()) {  // 2.0.0 beta 5: a ped of theirs, so whoever you were doesn't matter
            if (!realFits(w.model, true)) return;
        } else if (!w.model || other) {
            util::log("zexm: \"%s\": body %d on a ped of body %d: only the clothes", name.c_str(), its, sex);
            if (dress) clothes = dress(), step(""), watchOwn(name);
            return util::notify("\"%s\" is a %s, and your ZexM character is a %s, so %s. Change that in ZexM's own character screen first.", name.c_str(), its == 0 ? "man" : "woman",
                                sex == 0 ? "man" : "woman", dress ? "only the clothes went on" : "nothing changed");
        }
        if (!dress)  // only a face and body: what you wear stays (the look comes with clothes of its own)
            dress = [worn = other ? std::vector<Worn>{} : wardrobe::clothesOf(game::me())] { if (!worn.empty()) wardrobe::copyOutfit(worn, "your clothes"); return 0; };
        g_ownShown = name;
        if (!beThem(w, before)) return;
        {
            step("Putting the clothes on");
            clothes = dress();
            ownBuilt(w, [&] { step("Putting the clothes on"); clothes = dress(); });
        }
        slidersFrom(shape, w, its);
        watchOwn(name);
        if (!session::on()) return saidBecame(name, clothes);
        if (clothes > 0) util::notify("You're \"%s\" now, except %d of the clothing pieces that wouldn't go on. Your height stays as ZexM has it.", name.c_str(), clothes);
        else util::toast("You're \"%s\" now. Your height and body sliders stay as ZexM has them.", name.c_str());
    });
}
void ownRows(ui::Menu& m) {
    facePage();  // the people pages
    m.link("Choose a Ped", g_pick, "Anyone in the game who's a man or a woman like your ZexM character: face, body, skin, hair and clothes on you. "
           "Your height stays.", [] { g_mode = 2; });
    m.action("Someone Near You", "The person in front of you, or the one you aim at, exactly as they are.", [] { nearestOwn(); }).val([] { return nearText(!session::on()); });
    if (ownWasHere()) m.action("Back to My ZexM Character", "The face, body, hair and clothes ZexM gave you. Use it before you press Save in ZexM's own character screen (/perso).", [] { backToOwnPed(); });
}

#include "friend_look.inc"
#include "swap_new.inc"
std::string groupLabel(const std::string& category) { return groupName(category); }
#ifdef SVI_TEST
void testWhole(uint64_t model) { chooseWhole(model); }  // Full Swap > Choose Someone
void testAgain() { g_lead[0] = g_lead[1] = Lead{}, g_lastPed = Ped{}, load(); }  // the simulator: a new session, with what faces.ini has
void testPart(int k, uint64_t model) { choose(k ? BODY : FACE, model); }
void testBack(int k) { backToOwn(k); }
void testTake(uint64_t model, const std::string& what, const Ped* live) {  // the new menu's person page: these squares ticked, then Put On
    g_who = Who{};
    g_who.model = model, g_who.name = "Them";
    if (live) g_who.live = true, g_who.close.ped = *live, g_who.close.model = model;
    g_take = Take{};
    const auto has = [&what](const char* k) { return what.find(k) != std::string::npos; };
    g_take.all = has("all"), g_take.face = has("face"), g_take.body = has("body"), g_take.skin = has("skin"), g_take.makeup = has("makeup"), g_take.bodyHair = has("chest"), g_take.outfit = has("outfit");
    putOnTicked();
}
#endif
}  // namespace faces
