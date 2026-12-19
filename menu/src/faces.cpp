// Outfit & Body Manager - Face & Skin (1.1.0): another character's face, skin tone or both on Jason or Lucia, picked from
// every person in the game's ped list (the engine's peds list), with Undo and a way back to their own.
//
// How (our own code, on the engine's MetaPed calls):
//   - A person's pieces come from a hidden ped of their model (wearlook::piecesOfModel: made under you, invisible, read
//     and deleted), each with the 12-byte key the game builds it from. Read once per model per session.
//   - Face: their head (the heads category, alt and proxy too) goes on in place of yours, by its key
//     (metaped::wearPiece), and your old head comes off. Hair, brows, eyes, make-up, body and clothes stay yours.
//   - A person whose head the game keeps no key for (many story characters: their head only comes with their whole
//     look): their whole look goes on (the engine's Wear Their Look), then everything of yours but the head goes back
//     over it: your clothes, accessories and hair (wardrobe::copyOnto, recorded with the look so it holds after a
//     load), and your skin (your body layers by key). Match Skin to My Face then gives their skin back. Taking that face
//     off takes the whole look off (back to exactly what you wore before it).
//   - Skin: their body layers (basetops / basebottoms, or a story model's bodyuppers / bodylowers, and skintone) go on
//     in the places your body has, so the skin matches their face (Match Skin to My Face), or anyone's.
//   - Change All to This Person: their whole look on you (the engine's Wear Their Look), only when you pick it.
//   - Your own head and skin are read before the first change and kept (faces.ini), for Back to My Own Face / Skin;
//     every change can be undone (Undo, 30 steps per character this session).
//   - The game builds the character again now and then (a cutscene, a shop, a reload): the face and skin you set are put
//     back (looked at every 4 s, at most 6 times a minute, then paused until you change something).
// Only adults of your character's sex are listed (the game's ped data: m / f; children and people of unknown body never),
// and a head whose key is built for another body is refused.
#include "obm_engine.h"
#include "faces.h"
#include "omui.h"

#include <algorithm>
#include <map>

namespace faces {
namespace {
using metaped::Worn;

constexpr uint32_t kHeads[] = {0x378AD10Cu, 0xC43CD230u, 0x61326BC9u};  // heads, altheads, proxyheads
constexpr uint32_t kSkin[] = {
    0x34596CE1u, 0x4E347DC1u, 0xB094E700u, 0x6EDE472Eu, 0x05DCC7A8u, 0x121D2B2Bu,  // basetops, basebottoms (alt, proxy)
    0x3817131Du, 0x44925BFDu, 0xCFDFF07Du, 0x4B894C48u, 0x71D870ADu, 0xA684DF51u,  // bodyuppers, bodylowers (alt, proxy)
    0x2B7F9BC8u,                                                                  // skintone
};
bool headCat(uint32_t c) { return std::find(std::begin(kHeads), std::end(kHeads), c) != std::end(kHeads); }
bool skinCat(uint32_t c) { return std::find(std::begin(kSkin), std::end(kSkin), c) != std::end(kSkin); }
// Where a piece sits: its category without alt / proxy ("basetops").
std::string place(uint32_t c) {
    std::string n = metaped::name(c);
    for (const char* pre : {"proxy", "alt"})
        if (n.rfind(pre, 0) == 0 && n.size() > strlen(pre)) n = n.substr(strlen(pre));
    return n;
}
bool keyed(const Worn& x) { return x.keyAt >= 0 && (x.key.lo || x.key.hi); }
bool hasItem(const std::vector<Worn>& v, uint32_t item) {
    return std::any_of(v.begin(), v.end(), [item](const Worn& x) { return x.item == item; });
}

struct Part {
    uint64_t model = 0;  // whose (0: your own)
    std::string name;
    std::vector<Worn> pieces;
    bool byLook = false;           // face: through their whole look, with yours put back over it (no key for the head)
    std::vector<Worn> lookSkin;    // face by look: their own skin, for Match Skin to My Face
    bool on() const { return model != 0; }
};
struct State { Part face, skin; };
struct Lead {
    State now;
    std::vector<Worn> ownHead, ownSkin;  // as the character was before the first change
    std::vector<State> undo;
    bool paused = false;  // the game kept putting their own back: not put back again until the next change
};
Lead g_lead[2];  // 0 Lucia, 1 Jason
std::map<uint64_t, std::vector<Worn>> g_donor;  // a model's pieces, read this session
bool g_working = false;
double g_nextLook = 0, g_winStart = 0;
int g_winCount = 0;
int g_page = -1, g_pick = -1, g_list = -1;
int g_mode = 0;          // the picker: 0 a face, 1 a skin tone, 2 change all
std::string g_cat;       // the category the list shows ("" with a search)
std::string g_search;    // the list's search text
const char* whoName(int w) { return w == 1 ? "Jason" : "Lucia"; }

// ---- Names -------------------------------------------------------------------------------------------------------------
// "cs_valentina" -> "Valentina", "a_f_y_aa_nightlife_sexy_mixed_mid_00" -> "Nightlife Sexy Mixed Mid".
std::string personName(const std::string& model) {
    std::vector<std::string> parts = util::split(util::lower(model), '_');
    size_t i = 0;
    if (!parts.empty() && (parts[0] == "cs" || parts[0] == "csc" || parts[0] == "ig")) i = 1;
    else
        while (i < parts.size() && i < 4 && parts[i].size() <= 2 && parts.size() - i > 1) ++i;  // a / f / y / aa ...
    size_t end = parts.size();
    while (end > i + 1 && !parts[end - 1].empty() && parts[end - 1].find_first_not_of("0123456789") == std::string::npos) --end;  // _00
    std::string out;
    for (size_t k = i; k < end; ++k) {
        if (parts[k].empty()) continue;
        if (!out.empty()) out += ' ';
        out += char(toupper((unsigned char)parts[k][0]));
        out += parts[k].substr(1);
    }
    return out.empty() ? models::prettyName(model) : out;
}
std::string modelName(uint64_t key) {
    const models::Model* m = models::find(models::PEDS, key);
    return m ? personName(m->name) : util::fmt("0x%016llX", (unsigned long long)key);
}
// The body of a model: 1 woman, 0 man, -1 a child, a baby or unknown (never listed).
int sexOf(uint64_t key) {
    const char b = wearlook::bodyOf(key);
    if (b == 'f' || b == 'F') return 1;
    if (b == 'm' || b == 'M' || b == 'b') return 0;
    return -1;
}

// ---- faces.ini ---------------------------------------------------------------------------------------------------------
std::wstring path() { return util::dataDir() + L"faces.ini"; }
std::string piecesText(const std::vector<Worn>& v) {
    std::string out;
    for (const Worn& x : v)
        out += util::fmt("%s%08X:%08X:%016llX:%08X:%d", out.empty() ? "" : ";", x.item, x.cat, (unsigned long long)x.key.lo, x.key.hi, x.key.gender);
    return out;
}
std::vector<Worn> piecesFrom(const std::string& text) {
    std::vector<Worn> out;
    for (const std::string& tok : util::split(text, ';')) {
        const std::vector<std::string> f = util::split(tok, ':');
        if (f.size() != 5) continue;
        Worn x;
        x.item = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
        x.cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
        x.key.lo = strtoull(f[2].c_str(), nullptr, 16);
        x.key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16));
        x.key.gender = atoi(f[4].c_str());
        x.keyAt = 0;
        if (x.item && (x.key.lo || x.key.hi)) out.push_back(x);
    }
    return out;
}
void save() {
    util::Ini ini;
    for (int w = 0; w < 2; ++w) {
        const std::string p = w == 1 ? "jason." : "lucia.";
        const Lead& L = g_lead[w];
        if (!L.ownHead.empty()) ini.set(p + "own_head", piecesText(L.ownHead));
        if (!L.ownSkin.empty()) ini.set(p + "own_skin", piecesText(L.ownSkin));
        for (int s = 0; s < 2; ++s) {
            const Part& part = s ? L.now.skin : L.now.face;
            if (!part.on()) continue;
            const std::string k = p + (s ? "skin." : "face.");
            ini.set(k + "model", util::fmt("%016llX", (unsigned long long)part.model));
            ini.set(k + "name", part.name);
            ini.set(k + "pieces", piecesText(part.pieces));
            if (part.byLook) ini.set(k + "bylook", "1"), ini.set(k + "lookskin", piecesText(part.lookSkin));
        }
    }
    ini.save(path(), "# Outfit & Body Manager: Face & Skin. Another character's face or skin on Jason and Lucia, and their own (own_*).\n");
}
void load() {
    util::Ini ini;
    if (!ini.load(path())) return;
    for (int w = 0; w < 2; ++w) {
        const std::string p = w == 1 ? "jason." : "lucia.";
        Lead& L = g_lead[w];
        L.ownHead = piecesFrom(ini.get(p + "own_head"));
        L.ownSkin = piecesFrom(ini.get(p + "own_skin"));
        for (int s = 0; s < 2; ++s) {
            Part& part = s ? L.now.skin : L.now.face;
            const std::string k = p + (s ? "skin." : "face.");
            part.model = strtoull(ini.get(k + "model").c_str(), nullptr, 16);
            part.name = ini.get(k + "name");
            part.pieces = piecesFrom(ini.get(k + "pieces"));
            part.byLook = ini.get(k + "bylook") == "1";
            part.lookSkin = piecesFrom(ini.get(k + "lookskin"));
            if (part.pieces.empty() && !part.byLook) part = Part{};
            if (!part.model) part = Part{};
        }
    }
}

// ---- Putting pieces on (worker fiber) ----------------------------------------------------------------------------------
// The pieces in `want` on the ped, each in place of what's in its place now. false: why.
bool wearAll(const Ped& me, const std::vector<Worn>& want, std::string* why) {
    std::vector<Worn> on;
    if (!metaped::worn(me, &on, why)) return false;
    for (const Worn& x : want) {
        if (hasItem(on, x.item)) continue;
        metaped::PieceKey k = x.key;
        for (int i = 0; i < 100 && metaped::pieceLoaded(k) == 0; ++i) {
            if (i % 10 == 0) metaped::requestPiece(k, nullptr);
            WAIT(50);
        }
        if (!metaped::wearPiece(me, k)) {
            *why = "the game didn't take the piece (" + metaped::name(x.cat) + ")";
            return false;
        }
    }
    WAIT(400);
    // the piece that was there before, in each place a new one took
    if (metaped::worn(me, &on, nullptr))
        for (const Worn& y : on) {
            if (hasItem(want, y.item) || !(headCat(y.cat) || skinCat(y.cat))) continue;
            const std::string pl = place(y.cat);
            if (std::any_of(want.begin(), want.end(), [&pl](const Worn& x) { return place(x.cat) == pl; })) metaped::removeItem(me, y.item, nullptr);
        }
    WAIT(300);
    if (!metaped::worn(me, &on, why)) return false;
    for (const Worn& x : want)
        if (!hasItem(on, x.item)) {
            *why = "it didn't stay on (" + metaped::name(x.cat) + ")";
            return false;
        }
    return true;
}
// The pieces of `v` in head places, or (skin) in the body places the character has.
std::vector<Worn> headOf(const std::vector<Worn>& v) {
    std::vector<Worn> out;
    for (const Worn& x : v)
        if (headCat(x.cat) && keyed(x)) out.push_back(x);
    return out;
}
std::vector<Worn> skinOf(const std::vector<Worn>& v, const std::vector<Worn>& mine) {
    std::vector<Worn> out;
    for (const Worn& x : v) {
        if (!skinCat(x.cat) || !keyed(x)) continue;
        const std::string pl = place(x.cat);
        if (std::any_of(mine.begin(), mine.end(), [&pl](const Worn& y) { return skinCat(y.cat) && place(y.cat) == pl; })) out.push_back(x);
    }
    return out;
}
// Worker: a person's pieces (read once per session).
bool donor(uint64_t model, std::vector<Worn>* out, std::string* why) {
    auto it = g_donor.find(model);
    if (it != g_donor.end()) return *out = it->second, true;
    std::vector<Worn> v;
    if (!wearlook::piecesOfModel(model, 0, &v) || headOf(v).empty()) wearlook::piecesOfModel(model, -1, &v);
    if (v.empty()) {
        *why = "their look couldn't be read (the game didn't make them)";
        return false;
    }
    g_donor[model] = v;
    *out = v;
    return true;
}
// Worker: the character's own head and skin, kept before the first change.
void knowOwn(int w, const Ped& me) {
    Lead& L = g_lead[w];
    if (!L.ownHead.empty() && !L.ownSkin.empty()) return;
    std::vector<Worn> on;
    if (!metaped::worn(me, &on, nullptr)) return;
    if (L.ownHead.empty()) L.ownHead = headOf(on);
    if (L.ownSkin.empty()) L.ownSkin = skinOf(on, on);
    if (L.ownHead.empty() || L.ownSkin.empty()) {  // a piece of theirs with no key on record: their model's own, off a hidden ped
        std::vector<Worn> v;
        if (wearlook::piecesOfModel(game::modelOf(me), -1, &v)) {
            if (L.ownHead.empty()) L.ownHead = headOf(v);
            if (L.ownSkin.empty()) L.ownSkin = skinOf(v, on);
        }
    }
    util::log("face & skin: %s's own head (%zu pieces) and skin (%zu) kept", whoName(w), L.ownHead.size(), L.ownSkin.size());
    save();
}

// ---- What the rows do -------------------------------------------------------------------------------------------------
// UI fiber: Jason or Lucia in their own body, and not in a character's look. -1: said why.
int leadNow() {
    const Ped me = game::me();
    const int w = game::lead();
    if (w < 0 || !game::exists(me)) return util::notify("Face & Skin works on Jason or Lucia. Go back to your story character first."), -1;
    if (game::leadOfModel(game::modelOf(me)) != w) return util::notify("Face & Skin works on %s in their own body.", whoName(w)), -1;
    if (wearlook::lookOn(me) && !g_lead[w].now.face.byLook)
        return util::notify("Take off the whole look first: Back to Myself, on the Face & Skin page."), -1;
    if (g_working || jobs::busy()) return util::notify("One moment: another change is still going on."), -1;
    return w;
}
void run(const char* label, std::function<void(int w, const Ped& me)> fn) {
    const int w = leadNow();
    if (w < 0) return;
    g_working = true;
    if (!jobs::post(label, [w, fn] {
            const Ped me = game::me();
            if (game::exists(me) && game::lead() == w) {
                failsafe::beforeChange("Face & Skin");
                knowOwn(w, me);
                fn(w, me);
            }
            g_working = false;
            ui::refresh();
        }))
        g_working = false;
}
// Worker: the state `s` on the character (a face or skin of nobody: their own). false: said why, and put back as it was.
bool apply(int w, const Ped& me, const State& s, const char* what) {
    Lead& L = g_lead[w];
    std::vector<Worn> want;
    const std::vector<Worn>& f = s.face.on() ? s.face.pieces : L.ownHead;  // a face by look: its head is the look's (nothing here)
    want.insert(want.end(), f.begin(), f.end());
    const std::vector<Worn>& k = s.skin.on() ? s.skin.pieces : L.ownSkin;
    want.insert(want.end(), k.begin(), k.end());
    if (want.empty()) return util::notify("Couldn't change %s: their own head isn't known yet. Try again in a few seconds.", what), false;
    std::string why;
    if (!wearAll(me, want, &why)) {
        util::notify("Couldn't change %s: %s.", what, why.c_str());
        util::log("face & skin: %s for %s failed: %s; putting back what was there", what, whoName(w), why.c_str());
        std::string again;
        const std::vector<Worn>& f2 = L.now.face.on() ? L.now.face.pieces : L.ownHead;
        std::vector<Worn> back(f2.begin(), f2.end());
        const std::vector<Worn>& sk = L.now.skin.on() ? L.now.skin.pieces : L.ownSkin;
        back.insert(back.end(), sk.begin(), sk.end());
        if (!back.empty()) wearAll(me, back, &again);
        return false;
    }
    if (wearlook::lookOn(me) && s.face.byLook)  // over a look: kept with it, and the look built again once
        for (const Worn& x : want) wearlook::pieceOn(me, x);
    if (wearlook::lookOn(me) && s.face.byLook && !wearlook::bake(me)) return false;  // it said why
    L.now = s;
    L.paused = false;
    save();
    return true;
}
// Worker: a whole look of ours off (a face that came with it), back to exactly what was worn before it.
bool lookFaceOff(int w) {
    Lead& L = g_lead[w];
    if (!L.now.face.byLook) return true;
    const int r = wearlook::takeOff(nullptr, false);
    if (r < 0) return false;  // it said why
    L.now.face = Part{};
    if (L.now.skin.on() && L.now.skin.pieces.empty()) L.now.skin = Part{};
    save();
    WAIT(300);
    return true;
}
// Worker: their whole look on, then everything of yours but the head back over it (see the notes at the top).
bool faceByLook(int w, uint64_t model, const std::string& name) {
    Ped me = game::me();
    std::vector<Worn> before;
    std::string why;
    if (!metaped::worn(me, &before, &why)) return util::notify("Couldn't read %s: %s.", whoName(w), why.c_str()), false;
    const State was = g_lead[w].now;
    util::log("face & skin: %s keeps no key for %s's head: their whole look, then %s's own back over it but the head", name.c_str(), name.c_str(), whoName(w));
    const int r = wearlook::start(model, 0, &why);
    if (r != 1) return util::notify("Couldn't use %s's face%s%s.", name.c_str(), why.empty() ? "" : ": ", why.c_str()), false;
    for (int i = 0; i < 100 && wearlook::applying(); ++i) WAIT(100);
    WAIT(500);
    me = game::me();
    if (game::lead() != w) return util::notify("Couldn't use %s's face: the game switched characters.", name.c_str()), false;
    std::vector<Worn> theirs;
    metaped::worn(me, &theirs, nullptr);
    // yours back: clothes, accessories and hair (what they wear that you don't comes off), then your skin by key
    std::vector<Worn> mine;
    for (const Worn& x : before)
        if (!metaped::bodyPart(x.cat)) mine.push_back(x);
    const int clothes = wardrobe::copyOnto(me, mine, "your clothes");
    Lead& L = g_lead[w];
    State s = was;
    s.face = Part{model, name, {}, true, skinOf(theirs, theirs)};
    std::vector<Worn> skin;
    for (const Worn& x : before)
        if (skinCat(x.cat) && keyed(x)) skin.push_back(x);
    if (skin.empty()) skin = L.ownSkin;
    std::string skinWhy;
    bool skinOk = skin.empty() || wearAll(me, skin, &skinWhy);
    if (skinOk && !skin.empty()) {
        for (const Worn& x : skin) wearlook::pieceOn(me, x);
        skinOk = wearlook::bake(me);
    }
    s.skin = skinOk ? was.skin : Part{model, name, {}};  // their skin stayed on: shown as theirs
    L.now = s;
    L.paused = false;
    save();
    if (clothes < 0) return true;  // the face is on; the look wouldn't build with your clothes: it said so
    if (!skinOk) util::notify("%s has %s's face. Your skin couldn't go back over it, so the skin is theirs for now.", whoName(w), name.c_str());
    else util::toast("%s has %s's face, with their own clothes, hair and skin. Back to My Own Face takes it off.", whoName(w), name.c_str());
    return true;
}
void pushUndo(int w) {
    Lead& L = g_lead[w];
    L.undo.push_back(L.now);
    if (L.undo.size() > 30) L.undo.erase(L.undo.begin());
}
void popUndoFailed(int w) {
    Lead& L = g_lead[w];
    if (!L.undo.empty()) L.undo.pop_back();
}

void chooseFace(uint64_t model) {
    const std::string name = modelName(model);
    run("Changing the face", [model, name](int w, const Ped& me) {
        std::vector<Worn> v;
        std::string why;
        if (!donor(model, &v, &why)) return util::notify("Couldn't use %s's face: %s.", name.c_str(), why.c_str());
        if (g_lead[w].now.face.byLook && !lookFaceOff(w)) return;
        const std::vector<Worn> head = headOf(v);
        if (head.empty()) {  // the game keeps no key for their head: their whole look, then yours back but the head
            pushUndo(w);
            if (!faceByLook(w, model, name)) popUndoFailed(w);
            return;
        }
        const int g = metaped::bodyGender(me);
        if (g >= 0 && head[0].key.gender >= 0 && head[0].key.gender != g)
            return util::notify("%s's head is made for another body, so it can't go on %s.", name.c_str(), whoName(w));
        Lead& L = g_lead[w];
        State s = L.now;
        s.face = Part{model, name, head};
        pushUndo(w);
        if (apply(w, me, s, "the face")) util::toast("%s has %s's face. Undo or Back to My Own Face put it back.", whoName(w), name.c_str());
        else popUndoFailed(w);
    });
}
void chooseSkin(uint64_t model) {
    const std::string name = modelName(model);
    run("Changing the skin tone", [model, name](int w, const Ped& me) {
        std::vector<Worn> v, on;
        std::string why;
        if (!donor(model, &v, &why)) return util::notify("Couldn't use %s's skin tone: %s.", name.c_str(), why.c_str());
        if (!metaped::worn(me, &on, &why)) return util::notify("Couldn't read %s: %s.", whoName(w), why.c_str());
        const std::vector<Worn> skin = skinOf(v, on);
        if (skin.empty()) return util::notify("%s's skin is built another way than %s's body, so it can't be used.", name.c_str(), whoName(w));
        Lead& L = g_lead[w];
        State s = L.now;
        s.skin = Part{model, name, skin};
        pushUndo(w);
        if (apply(w, me, s, "the skin tone")) util::toast("%s has %s's skin tone.", whoName(w), name.c_str());
        else popUndoFailed(w);
    });
}
void matchSkin() {
    const int w = game::lead();
    if (w < 0 || !g_lead[w].now.face.on()) return util::notify("Pick a face first: then the skin can match it.");
    if (!g_lead[w].now.face.byLook) return chooseSkin(g_lead[w].now.face.model);
    run("Matching the skin", [](int w, const Ped& me) {
        Lead& L = g_lead[w];
        if (L.now.face.lookSkin.empty()) return util::notify("Couldn't match the skin: %s's skin wasn't readable.", L.now.face.name.c_str());
        State s = L.now;
        s.skin = Part{L.now.face.model, L.now.face.name, L.now.face.lookSkin};
        pushUndo(w);
        if (apply(w, me, s, "the skin tone")) util::toast("%s's skin matches the face now.", whoName(w));
        else popUndoFailed(w);
    });
}
void ownFace(bool face, bool skin) {
    run("Back to your own", [face, skin](int w, const Ped& me) {
        Lead& L = g_lead[w];
        if (face && L.now.face.byLook) {
            pushUndo(w);
            if (lookFaceOff(w)) util::toast("%s's own face back (and what they wore before it).", whoName(w));
            else popUndoFailed(w);
            if (!skin || !L.now.skin.on()) return;
        }
        State s = L.now;
        if (face) s.face = Part{};
        if (skin) s.skin = Part{};
        if (s.face.on() == L.now.face.on() && s.skin.on() == L.now.skin.on())
            return util::toast("%s already has their own %s.", whoName(w), face && skin ? "face and skin" : face ? "face" : "skin");
        pushUndo(w);
        if (apply(w, me, s, face && skin ? "the face and skin" : face ? "the face" : "the skin tone"))
            util::toast("%s's own %s back.", whoName(w), face && skin ? "face and skin" : face ? "face" : "skin tone");
        else popUndoFailed(w);
    });
}
void undo() {
    const int w = game::lead();
    if (w < 0 || g_lead[w].undo.empty()) return util::toast("Nothing to undo.");
    run("Undo", [](int w, const Ped& me) {
        Lead& L = g_lead[w];
        if (L.undo.empty()) return;
        const State s = L.undo.back();
        if (L.now.face.byLook && !(s.face.byLook && s.face.model == L.now.face.model)) {
            if (!lookFaceOff(w)) return;
            if (s.face.byLook) {  // back to another face that came with a look: put that one on again
                L.undo.pop_back();
                faceByLook(w, s.face.model, s.face.name);
                return;
            }
        }
        if (s.face.byLook && !L.now.face.byLook) {
            L.undo.pop_back();
            faceByLook(w, s.face.model, s.face.name);
            return;
        }
        if (apply(w, me, s, "back")) {
            L.undo.pop_back();
            util::toast("Undone. %s: %s face, %s skin.", whoName(w), s.face.on() ? (s.face.name + "'s").c_str() : "their own",
                        s.skin.on() ? (s.skin.name + "'s").c_str() : "their own");
        }
    });
}
void changeAll(uint64_t model) {
    const int w = leadNow();
    if (w < 0) return;
    const std::string name = modelName(model);
    if (g_lead[w].now.face.byLook) g_lead[w].now.face = Part{}, save();  // the whole look replaces the one the face came with
    g_working = true;
    if (!jobs::post("Changing into them", [model, name] {
            std::string why;
            const int r = wearlook::start(model, 0, &why);
            if (r == 1) util::toast("You look like %s now: face, body and clothes. Back to Myself takes it off.", name.c_str());
            else if (r == 0) util::notify("%s's whole look can't be put on you%s%s.", name.c_str(), why.empty() ? "" : ": ", why.c_str());
            g_working = false;
            ui::refresh();
        }))
        g_working = false;
}
void lookOff() {
    if (g_working || jobs::busy()) return util::notify("One moment: another change is still going on.");
    wearlook::revert();
    util::toast("Back to yourself: the whole look is coming off.");
}

// ---- The pages ---------------------------------------------------------------------------------------------------------
std::vector<std::string> categories(int sex) {
    std::vector<std::string> out;
    for (const models::Category& c : models::categories(models::PEDS)) {
        if (c.name.rfind("Animals", 0) == 0 || c.name.rfind("Player", 0) == 0) continue;
        bool any = false;
        for (int i : c.items) {
            const models::Model& m = models::list(models::PEDS)[size_t(i)];
            if (m.state >= 0 && sexOf(m.key) == sex) { any = true; break; }
        }
        if (any) out.push_back(c.name);
    }
    std::stable_sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        auto rank = [](const std::string& n) { return n == "Story Characters" ? 0 : n == "Celebrities & Cameos" ? 1 : n == "Story Missions" ? 2 : 3; };
        return rank(a) != rank(b) ? rank(a) < rank(b) : a < b;
    });
    return out;
}
int sexOfLead() {
    const int w = game::lead();
    return w == 1 ? 0 : w == 0 ? 1 : -1;
}
const char* modeTitle() { return g_mode == 0 ? "Choose a Face" : g_mode == 1 ? "Choose a Skin Tone" : "Change All to This Person"; }
void pickPage(ui::Menu& m) {
    m.title = modeTitle();
    const int sex = sexOfLead();
    if (sex < 0) return void(m.info("Play as Jason or Lucia", "Faces and skin tones are listed for the character you play."));
    m.action("Search by Name...", "Type part of a name (Valentina, Vicki, bartender...) to find someone in every group.", [] {
        ui::textInput("Search people:", g_search, [](const std::string& s) {
            g_search = util::trim(s);
            g_cat.clear();
            if (!g_search.empty()) ui::push(g_list);
        });
    });
    for (const std::string& c : categories(sex))
        m.link(c, g_list, util::fmt("Everyone in %s who can be used on %s.", c.c_str(), sex ? "Lucia" : "Jason"), [c] { g_cat = c, g_search.clear(); });
}
void listPage(ui::Menu& m) {
    m.title = g_search.empty() ? (g_cat.empty() ? std::string(modeTitle()) : g_cat) : "Search: " + g_search;
    const int sex = sexOfLead();
    if (sex < 0) return void(m.info("Play as Jason or Lucia", "Faces and skin tones are listed for the character you play."));
    const std::string q = util::lower(g_search);
    std::vector<std::pair<std::string, uint64_t>> rows;
    for (const models::Category& c : models::categories(models::PEDS)) {
        if (q.empty() && c.name != g_cat) continue;
        if (c.name.rfind("Animals", 0) == 0 || c.name.rfind("Player", 0) == 0) continue;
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
    const char* desc = g_mode == 0 ? "Select to give your character their face. Your hair, brows, body and clothes stay. Undo puts yours back."
                     : g_mode == 1 ? "Select to give your character their skin tone (face, body, arms and hands). Undo puts yours back."
                                   : "Select to look like them: face, body and clothes. Back to Myself takes it off.";
    for (const auto& r : rows) {
        const uint64_t key = r.second;
        m.action(r.first, desc, [key] {
            if (g_mode == 0) chooseFace(key);
            else if (g_mode == 1) chooseSkin(key);
            else changeAll(key);
        });
    }
    if (rows.empty()) m.info("Nobody found", q.empty() ? "No one here can be used on your character." : "Try part of the name, or another group.");
}
void mainPage(ui::Menu& m) {
    const Ped me = game::me();
    const int w = game::lead();
    if (w < 0) {
        m.info("Play as Jason or Lucia", "Face & Skin changes Jason or Lucia. Go back to your story character first.");
        return;
    }
    const Lead& L = g_lead[w];
    const bool look = game::exists(me) && wearlook::lookOn(me) && !L.now.face.byLook;
    if (look) {
        m.action("Back to Myself", "Takes off the whole look you put on with Change All to This Person.", [] { lookOff(); });
    } else {
        m.link("Choose a Face", g_pick, util::fmt("Pick anyone in the game: only %s's head and face change. Their hair, brows, body and clothes stay.",
                                                  whoName(w)),
               [] { g_mode = 0; })
            .val([w] { return g_lead[w].now.face.on() ? g_lead[w].now.face.name : std::string("Own"); });
        m.link("Choose a Skin Tone", g_pick, "Pick anyone in the game: their skin tone on your face, body, arms and hands.", [] { g_mode = 1; })
            .val([w] { return g_lead[w].now.skin.on() ? g_lead[w].now.skin.name : std::string("Own"); });
        if (L.now.face.on())
            m.action("Match Skin to My Face", util::fmt("%s's skin tone too, so the neck matches the face.", L.now.face.name.c_str()),
                     [] { matchSkin(); });
    }
    m.action("Undo", "Steps back one change (up to 30 this session).", [] { undo(); })
        .val([w] { return g_lead[w].undo.empty() ? std::string() : util::fmt("%zu", g_lead[w].undo.size()); });
    if (!look) {
        if (L.now.face.on()) m.action("Back to My Own Face", util::fmt("%s's own head and face back.", whoName(w)), [] { ownFace(true, false); });
        if (L.now.skin.on()) m.action("Back to My Own Skin", util::fmt("%s's own skin tone back.", whoName(w)), [] { ownFace(false, true); });
        m.link("Change All to This Person", g_pick, "Look like someone else completely: face, body and clothes. Only when you pick it here.",
               [] { g_mode = 2; });
    }
    if (L.paused)
        m.info("Paused", "The game kept putting the character's own face back, so it's not put on again until you change something.");
}
}  // namespace

void init() {
    load();
    for (int w = 0; w < 2; ++w)
        if (g_lead[w].now.face.on() || g_lead[w].now.skin.on())
            util::log("face & skin: %s: face %s, skin %s", whoName(w), g_lead[w].now.face.on() ? g_lead[w].now.face.name.c_str() : "own",
                      g_lead[w].now.skin.on() ? g_lead[w].now.skin.name.c_str() : "own");
}

int page() {
    if (g_page >= 0) return g_page;
    g_page = ui::create("Face & Skin", "face_skin");
    g_pick = ui::create("Choose a Face", "face_pick");
    g_list = ui::create("People", "face_list");
    ui::get(g_page).remember = false;
    ui::get(g_pick).remember = false;
    ui::get(g_list).remember = false;
    ui::get(g_page).rebuild = [](ui::Menu& m) { mainPage(m); };
    ui::get(g_pick).rebuild = [](ui::Menu& m) { pickPage(m); };
    ui::get(g_list).rebuild = [](ui::Menu& m) { listPage(m); };
    return g_page;
}

std::string summary() {
    const int w = game::lead();
    if (w < 0) return "";
    const Lead& L = g_lead[w];
    if (L.now.face.on() && L.now.skin.on() && L.now.skin.model == L.now.face.model) return L.now.face.name;
    if (L.now.face.on()) return L.now.face.name + (L.now.skin.on() ? " + skin" : "");
    return L.now.skin.on() ? L.now.skin.name + "'s skin" : "";
}

// UI fiber, every frame: every 4 s, the face and skin you set still on? The game builds Jason and Lucia again at times
// (a cutscene, a shop, a reload); then they're put back. At most 6 times a minute, then paused until the next change.
void tick(double now) {
    if (now < g_nextLook) return;
    g_nextLook = now + 4.0;
    const int w = game::lead();
    if (w < 0) return;
    Lead& L = g_lead[w];
    if ((!L.now.face.on() && !L.now.skin.on()) || L.paused || g_working || jobs::busy()) return;
    const Ped me = game::me();
    if (L.now.face.byLook) {  // the look keeps itself on (Wear Their Look); taken off some other way: forget the face
        if (game::exists(me) && !wearlook::lookOn(me) && !wearlook::applying()) {
            L.now.face = Part{};
            if (L.now.skin.on() && L.now.skin.pieces.empty()) L.now.skin = Part{};
            save();
        }
        return;
    }
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || game::leadOfModel(game::modelOf(me)) != w || wearlook::lookOn(me) ||
        wearlook::applying())
        return;
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    std::vector<Worn> on;
    if (!metaped::worn(me, &on, nullptr) || on.empty()) return;
    bool missing = false;
    for (const Part* p : {&L.now.face, &L.now.skin})
        if (p->on())
            for (const Worn& x : p->pieces) missing = missing || !hasItem(on, x.item);
    if (!missing) return;
    if (now - g_winStart > 60.0) g_winStart = now, g_winCount = 0;
    if (++g_winCount > 6) {
        L.paused = true;
        util::log("face & skin: the game put %s's own face back %d times in a minute: paused", whoName(w), g_winCount - 1);
        return util::notify("Face & Skin paused: the game keeps putting %s's own face back. Pick it again to try once more.", whoName(w));
    }
    util::log("face & skin: %s's face or skin was rebuilt by the game: putting it back", whoName(w));
    g_working = true;
    if (!jobs::post("Putting the face back", [w] {
            const Ped p = game::me();
            std::string why;
            const Lead& L = g_lead[w];
            std::vector<Worn> want;
            for (const Part* part : {&L.now.face, &L.now.skin})
                if (part->on()) want.insert(want.end(), part->pieces.begin(), part->pieces.end());
            if (game::exists(p) && game::lead() == w && !wearAll(p, want, &why)) util::log("face & skin: putting it back failed: %s", why.c_str());
            g_working = false;
        }))
        g_working = false;
}
}  // namespace faces
