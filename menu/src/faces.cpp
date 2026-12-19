// Outfit & Body Manager - Face Swap (Wardrobe) and Body Swap (Body Shape), 1.1.0: another character's face, or body, on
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
// change can be undone (30 steps per character this session). A face and a body from two different people can be mixed
// when at least one of them goes on directly. Only adults of your character's sex are listed.
#include "obm_engine.h"
#include "faces.h"
#include "omui.h"

#include <algorithm>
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
bool ofKind(int k, uint32_t c) { return k == FACE ? isFace(c) : isBody(c); }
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
bool keyed(const Worn& x) { return x.keyAt >= 0 && (x.key.lo || x.key.hi); }
bool hasItem(const std::vector<Worn>& v, uint32_t item) {
    return std::any_of(v.begin(), v.end(), [item](const Worn& x) { return x.item == item; });
}
std::vector<Worn> keyedOf(int k, const std::vector<Worn>& v) {
    std::vector<Worn> out;
    for (const Worn& x : v)
        if (ofKind(k, x.cat) && keyed(x)) out.push_back(x);
    return out;
}

// ---- State -------------------------------------------------------------------------------------------------------------
struct Part {
    uint64_t model = 0;      // whose (0: the character's own)
    std::string id, name;    // the model's name ("cs_vicki", for codes) and how it's shown ("Vicki")
    std::vector<Worn> pieces;
    bool byLook = false;     // it came with their whole look (no keys for it)
    bool on() const { return model != 0; }
};
struct State { Part part[2]; };
struct Lead {
    State now;
    std::vector<Worn> mine;            // with a look of ours on: everything the character wore before it
    std::vector<Worn> own[2];          // their own face parts and body layers, before the first change
    std::vector<State> undo;
    bool paused = false;               // the game kept undoing it: not put back again until the next change
};
Lead g_lead[2];  // 0 Lucia, 1 Jason
struct Donor { bool read = false; std::vector<Worn> pieces; };  // a person's keyed face and body pieces
std::map<uint64_t, Donor> g_donor;
bool g_working = false;
double g_nextLook = 0, g_winStart = 0;
int g_winCount = 0;
int g_page[2] = {-1, -1}, g_pick = -1, g_list = -1;
int g_mode = FACE;       // what the people pages pick
std::string g_cat, g_search;
const char* whoName(int w) { return w == 1 ? "Jason" : "Lucia"; }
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

// ---- faces.ini ---------------------------------------------------------------------------------------------------------
std::wstring path() { return util::dataDir() + L"faces.ini"; }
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
        const Lead& L = g_lead[w];
        for (int k = 0; k < 2; ++k) {
            if (!L.own[k].empty()) ini.set(p + "own_" + thing(k), piecesText(L.own[k]));
            const Part& part = L.now.part[k];
            if (!part.on()) continue;
            const std::string q = p + thing(k) + ".";
            ini.set(q + "model", util::fmt("%016llX", (unsigned long long)part.model));
            ini.set(q + "id", part.id);
            ini.set(q + "name", part.name);
            ini.set(q + "pieces", piecesText(part.pieces));
            if (part.byLook) ini.set(q + "bylook", "1");
        }
        if (!L.mine.empty()) ini.set(p + "mine", piecesText(L.mine));
    }
    for (const auto& d : g_donor)
        if (d.second.read) ini.set(util::fmt("person.%016llX", (unsigned long long)d.first), d.second.pieces.empty() ? "-" : piecesText(d.second.pieces));
    ini.save(path(), "# Outfit & Body Manager: Face Swap and Body Swap. Another person's face or body on Jason and Lucia; their own (own_*);\n"
                     "# person.* what's known of each person picked (their keyed face and body pieces, - for none).\n");
}
void load() {
    util::Ini ini;
    if (!ini.load(path())) return;
    for (int w = 0; w < 2; ++w) {
        const std::string p = w == 1 ? "jason." : "lucia.";
        Lead& L = g_lead[w];
        for (int k = 0; k < 2; ++k) {
            L.own[k] = piecesFrom(ini.get(p + "own_" + thing(k)));
            Part& part = L.now.part[k];
            const std::string q = p + thing(k) + ".";
            part.model = strtoull(ini.get(q + "model").c_str(), nullptr, 16);
            part.id = ini.get(q + "id");
            part.name = ini.get(q + "name");
            part.pieces = piecesFrom(ini.get(q + "pieces"));
            part.byLook = ini.get(q + "bylook") == "1";
            if (!part.model || (part.pieces.empty() && !part.byLook)) part = Part{};
        }
        L.mine = piecesFrom(ini.get(p + "mine"));
    }
    for (const auto& kv : ini.kv)
        if (kv.first.rfind("person.", 0) == 0) {
            Donor& d = g_donor[strtoull(kv.first.c_str() + 7, nullptr, 16)];
            d.read = true;
            d.pieces = kv.second == "-" ? std::vector<Worn>{} : piecesFrom(kv.second);
        }
}

// ---- Putting pieces on (worker fiber) ----------------------------------------------------------------------------------
// Every piece of `want` that isn't on yet goes on: all asked for at once, each put on as soon as it's loaded (up to 5 s
// in all). A piece with no key of its own gets one built for this body (clothes from the catalog). How many didn't.
int wearBatch(const Ped& me, std::vector<Worn> want) {
    std::vector<Worn> on;
    metaped::worn(me, &on, nullptr);
    std::vector<Worn> todo;
    int failed = 0;
    for (Worn x : want) {
        if (hasItem(on, x.item) || std::any_of(todo.begin(), todo.end(), [&x](const Worn& y) { return y.item == x.item; })) continue;
        if (!keyed(x)) {
            metaped::PieceKey k;
            if (metaped::buildPart(x.cat) || !metaped::pieceKey(me, x.item, &k, nullptr)) { ++failed; continue; }
            x.key = k, x.keyAt = 0;
        }
        todo.push_back(x);
    }
    for (const Worn& x : todo) metaped::requestPiece(x.key, nullptr);
    std::vector<bool> done(todo.size(), false);
    size_t left = todo.size();
    for (int t = 0; left && t < 100; ++t) {
        for (size_t i = 0; i < todo.size(); ++i) {
            if (done[i]) continue;
            const int l = metaped::pieceLoaded(todo[i].key);
            if (l == 0 && t < 99) {
                if (t % 20 == 19) metaped::requestPiece(todo[i].key, nullptr);
                continue;
            }
            done[i] = true, --left;
            if (!metaped::wearPiece(me, todo[i].key)) ++failed, util::log("swap: %08X (%s) didn't go on", todo[i].item, metaped::name(todo[i].cat).c_str());
        }
        if (left) WAIT(50);
    }
    return failed;
}
// Worker: a person's keyed face and body pieces (read once, then from faces.ini). false: they couldn't be read.
bool donor(uint64_t model, Donor* out) {
    Donor& d = g_donor[model];
    if (!d.read) {
        std::vector<Worn> v;
        if (!wearlook::piecesOfModel(model, 0, &v) || keyedOf(FACE, v).empty()) wearlook::piecesOfModel(model, -1, &v);
        if (v.empty()) return false;
        d.read = true;
        for (const Worn& x : v)
            if ((isFace(x.cat) || isBody(x.cat)) && keyed(x)) d.pieces.push_back(x);
        save();
    }
    *out = d;
    return true;
}
// A part of a person by key, when the game keeps keys for it: the face needs its head, the body a body layer.
std::vector<Worn> directPart(int k, const Donor& d) {
    std::vector<Worn> v = keyedOf(k, d.pieces);
    const bool whole = std::any_of(v.begin(), v.end(), [k](const Worn& x) { return k == FACE ? isHead(x.cat) : place(x.cat) == "body"; });
    return whole ? v : std::vector<Worn>{};
}
// Worker: the character's own face parts and body layers, kept before the first change.
void knowOwn(int w, const Ped& me) {
    Lead& L = g_lead[w];
    if (!L.own[FACE].empty() && !L.own[BODY].empty()) return;
    if (L.now.part[FACE].on() || L.now.part[BODY].on() || wearlook::lookOn(me)) return;  // not themselves now
    std::vector<Worn> on;
    if (!metaped::worn(me, &on, nullptr)) return;
    for (int k = 0; k < 2; ++k)
        if (L.own[k].empty()) L.own[k] = keyedOf(k, on);
    if (directPart(FACE, Donor{true, L.own[FACE]}).empty() || directPart(BODY, Donor{true, L.own[BODY]}).empty()) {
        std::vector<Worn> v;  // a piece of theirs with no key on record: their model's own, off a hidden ped
        if (wearlook::piecesOfModel(game::modelOf(me), -1, &v))
            for (int k = 0; k < 2; ++k)
                for (const Worn& x : keyedOf(k, v))
                    if (!std::any_of(L.own[k].begin(), L.own[k].end(), [&x](const Worn& y) { return place(y.cat) == place(x.cat); }))
                        L.own[k].push_back(x);
    }
    util::log("swap: %s's own face (%zu pieces) and body (%zu) kept", whoName(w), L.own[FACE].size(), L.own[BODY].size());
    save();
}

// Worker: lead w made to look like `s` (a face and a body: a person's, or their own) in one pass. false: said why.
bool compose(int w, const State& s) {
    Lead& L = g_lead[w];
    Ped me = game::me();
    const Part &face = s.part[FACE], &body = s.part[BODY];
    if (face.byLook && body.byLook && face.model != body.model)
        return util::notify("%s's face and %s's body can't be mixed: both come only with their whole look. Pick one of them from "
                            "someone else, or both from the same person.", face.name.c_str(), body.name.c_str()), false;
    const uint64_t lookWanted = face.byLook ? face.model : body.byLook ? body.model : 0;
    const bool oursWas = (L.now.part[FACE].byLook || L.now.part[BODY].byLook) && wearlook::lookOn(me);
    const uint64_t lookNow = oursWas ? wearlook::lookModel(me) : 0;
    // What's the character's apart from any look of ours: their clothes, hair, accessories, own face and body.
    std::vector<Worn> mine = L.mine;
    if (!oursWas) metaped::worn(me, &mine, nullptr);
    std::string why;
    if (lookWanted != lookNow) {
        if (oursWas && wearlook::takeOff(nullptr, false) < 0) return false;  // it said why
        if (lookWanted) {
            if (wearlook::wearQuiet(lookWanted, 0, &why) != 1) {
                util::notify("Couldn't put on %s's %s: %s.", (face.byLook ? face : body).name.c_str(), face.byLook ? "face" : "body", why.c_str());
                if (oursWas) L.now = State{}, L.mine.clear(), save();  // back to themselves (the look came off)
                return false;
            }
            for (int i = 0; i < 60 && wearlook::applying(); ++i) WAIT(50);
        }
        me = game::me();
    }
    // What should be on: each part as asked (a look's own stays as it came), and with a look everything else of theirs.
    std::vector<Worn> want;
    bool keep[2] = {false, false};  // the look's own face parts / body layers stay
    for (int k = 0; k < 2; ++k) {
        const Part& p = s.part[k];
        if (p.on() && p.byLook) keep[k] = true;
        else if (p.on()) want.insert(want.end(), p.pieces.begin(), p.pieces.end());
        else if (lookWanted || L.now.part[k].on()) {  // their own back (over a look, or after a person's)
            std::vector<Worn> own = L.now.part[k].on() ? L.own[k] : keyedOf(k, mine);  // what's on may be a person's
            if (directPart(k, Donor{true, own}).empty()) own = L.own[k];
            want.insert(want.end(), own.begin(), own.end());
        }
    }
    if (lookWanted)
        for (const Worn& x : mine)
            if (!isFace(x.cat) && !isBody(x.cat)) want.push_back(x);  // clothes, hair, accessories, nails, tattoos
    const int failed = wearBatch(me, want);
    WAIT(150);
    // What comes off: in a place something of `want` took (one head, one body), and with a look every piece of theirs
    // that isn't asked for. Never a place left bare: the head or body only goes once the new one is on.
    std::vector<Worn> on;
    metaped::worn(me, &on, nullptr);
    std::vector<uint32_t> off;
    for (const Worn& y : on) {
        if (hasItem(want, y.item)) continue;
        const bool face = isFace(y.cat), bdy = isBody(y.cat);
        if ((face && keep[FACE]) || (bdy && keep[BODY])) continue;
        const std::string pl = place(y.cat);
        const bool replaced = std::any_of(want.begin(), want.end(), [&](const Worn& x) { return place(x.cat) == pl && hasItem(on, x.item); });
        if (replaced || (lookWanted && !face && !bdy)) off.push_back(y.item);
    }
    for (uint32_t it : off) metaped::removeItem(me, it, nullptr);
    if (lookWanted) {  // kept with the look: the game builds it this way again
        std::vector<Worn> add;
        for (const Worn& x : want)
            if (hasItem(on, x.item)) add.push_back(x);
        wearlook::setChanges(me, add, off);
    }
    WAIT(150);
    metaped::worn(me, &on, nullptr);
    std::string missing;
    for (int k = 0; k < 2; ++k)
        for (const Worn& x : want)
            if (ofKind(k, x.cat) && !hasItem(on, x.item)) missing = thing(k);
    if (!lookWanted) L.mine.clear();
    else L.mine = mine;
    if (!missing.empty()) {
        util::log("swap: %s's %s didn't go on as asked (%d pieces failed)", whoName(w), missing.c_str(), failed);
        L.now = s;
        save();
        return util::notify("The %s didn't fully go on. Try again, or Undo.", missing.c_str()), false;
    }
    if (failed) util::log("swap: %d of %s's clothes didn't go back on over the look", failed, whoName(w));
    if (!lookWanted && wearlook::lookOn(me) && oursWas) wearlook::setChanges(me, {}, {});
    L.now = s;
    L.paused = false;
    save();
    return true;
}

// ---- What the rows do -------------------------------------------------------------------------------------------------
// UI fiber: Jason or Lucia in their own body, and not in a character's look of someone else's doing. -1: said why.
int leadNow() {
    const Ped me = game::me();
    const int w = game::lead();
    if (w < 0 || !game::exists(me)) return util::notify("Face and Body Swap work on Jason or Lucia. Go back to your story character first."), -1;
    if (game::leadOfModel(game::modelOf(me)) != w) return util::notify("Face and Body Swap work on %s in their own body.", whoName(w)), -1;
    const Lead& L = g_lead[w];
    if (wearlook::lookOn(me) && !L.now.part[FACE].byLook && !L.now.part[BODY].byLook)
        return util::notify("Take off the character look first (Wardrobe > Character Looks), then swap."), -1;
    if (g_working || jobs::busy()) return util::notify("One moment: the last change is still going on."), -1;
    return w;
}
void run(const char* label, std::function<void(int w)> fn) {
    const int w = leadNow();
    if (w < 0) return;
    g_working = true;
    if (!jobs::post(label, [w, fn] {
            const Ped me = game::me();
            if (game::exists(me) && game::lead() == w) {
                failsafe::beforeChange("Face & Body Swap");
                knowOwn(w, me);
                fn(w);
            }
            g_working = false;
            ui::refresh();
        }))
        g_working = false;
}
// Worker: lead w to `s`, with an Undo step. true: done.
bool change(int w, const State& s) {
    Lead& L = g_lead[w];
    const State was = L.now;
    if (!compose(w, s)) return false;
    L.undo.push_back(was);
    if (L.undo.size() > 30) L.undo.erase(L.undo.begin());
    return true;
}
// Worker: a person's face or body as a part (direct, or through their look). false: said why.
bool partOf(int w, int k, uint64_t model, Part* out) {
    const models::Model* m = models::find(models::PEDS, model);
    const std::string name = m ? personName(m->name) : "them";
    if (sexOf(model) != sexOfLead(w))
        return util::notify("%s's %s is made for another body, so it can't go on %s.", name.c_str(), thing(k), whoName(w)), false;
    Donor d;
    if (!donor(model, &d)) return util::notify("Couldn't read %s's %s: the game didn't make them. Try again.", name.c_str(), thing(k)), false;
    Part p;
    p.model = model, p.id = m ? m->name : "", p.name = name;
    p.pieces = directPart(k, d);
    p.byLook = p.pieces.empty();
    const int g = metaped::bodyGender(game::me());
    for (const Worn& x : p.pieces)
        if (g >= 0 && x.key.gender >= 0 && x.key.gender != g)
            return util::notify("%s's %s is made for another body, so it can't go on %s.", name.c_str(), thing(k), whoName(w)), false;
    *out = p;
    return true;
}
void choose(int k, uint64_t model) {
    run(k == FACE ? "Changing the face" : "Changing the body", [k, model](int w) {
        State s = g_lead[w].now;
        Part p;
        if (!partOf(w, k, model, &p)) return;
        s.part[k] = p;
        if (change(w, s))
            util::toast(k == FACE ? "%s has %s's face. Your body, hair and clothes stayed." : "%s has %s's body. Your face, hair and clothes stayed.",
                        whoName(w), p.name.c_str());
    });
}
void backToOwn(int k) {
    run(k == FACE ? "Back to your own face" : "Back to your own body", [k](int w) {
        State s = g_lead[w].now;
        if (!s.part[k].on()) return util::toast("%s already has their own %s.", whoName(w), thing(k));
        s.part[k] = Part{};
        if (change(w, s)) util::toast("%s's own %s is back.", whoName(w), thing(k));
    });
}
void undo() {
    const int w = game::lead();
    if (w < 0 || g_lead[w].undo.empty()) return util::toast("Nothing to undo.");
    run("Undo", [](int w) {
        Lead& L = g_lead[w];
        if (L.undo.empty()) return;
        const State s = L.undo.back();
        if (compose(w, s)) {
            L.undo.pop_back();
            util::toast("Undone.");
        }
    });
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
void pickPage(ui::Menu& m) {
    m.title = g_mode == FACE ? "Choose a Face" : "Choose a Body";
    const int sex = sexOfLead(game::lead());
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
    const int sex = sexOfLead(game::lead());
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
    for (const auto& r : rows) {
        const uint64_t key = r.second;
        m.action(r.first, g_mode == FACE ? "Select: only the face changes." : "Select: only the body changes.", [key] { choose(g_mode, key); });
    }
    if (rows.empty()) m.info("Nobody found", q.empty() ? "No one here fits your character." : "Try part of the name.");
}
void swapPage(ui::Menu& m, int k) {
    const int w = game::lead();
    if (w < 0) return void(m.info("Play as Jason or Lucia", "Go back to your story character first."));
    const Lead& L = g_lead[w];
    const Part& p = L.now.part[k];
    m.link(k == FACE ? "Choose a Face" : "Choose a Body", g_pick,
           k == FACE ? "Pick anyone in the game. Only the face changes: body, hair and clothes stay yours."
                     : "Pick anyone in the game. Only the body changes: face, hair and clothes stay yours.",
           [k] { g_mode = k; })
        .val([w, k] { return g_lead[w].now.part[k].on() ? g_lead[w].now.part[k].name : std::string("Your own"); });
    if (p.on()) m.action(k == FACE ? "Back to My Own Face" : "Back to My Own Body", util::fmt("%s's own %s back.", whoName(w), thing(k)), [k] { backToOwn(k); });
    if (!L.undo.empty()) m.action("Undo", "Steps back one change.", [] { undo(); });
    if (L.paused) m.info("Paused", "The game kept putting it back the way it was. Pick it again to try once more.");
    m.info("Saved with Body Types", "My Body Types and share codes keep the face and body you swapped.");
}
std::string summary(int k) {
    const int w = game::lead();
    return w < 0 || !g_lead[w].now.part[k].on() ? std::string() : g_lead[w].now.part[k].name;
}
}  // namespace

void init() {
    load();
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
std::string faceSummary() { return summary(FACE); }
std::string bodySummary() { return summary(BODY); }

void toShape(json::Value* shape) {
    const int w = game::lead();
    if (w < 0 || !shape) return;
    for (int k = 0; k < 2; ++k)
        shape->set(k == FACE ? "face_of" : "body_of", json::Value::string(g_lead[w].now.part[k].on() ? g_lead[w].now.part[k].id : ""));
}
void fromShape(const json::Value& shape) {
    const json::Value *f = shape.get("face_of"), *b = shape.get("body_of");
    if (!f && !b) return;  // saved before Face and Body Swap: left as it is
    const int w = game::lead();
    if (w < 0) return;
    State want = g_lead[w].now;
    uint64_t models[2] = {0, 0};
    bool asked[2] = {false, false};
    for (int k = 0; k < 2; ++k) {
        const json::Value* v = k == FACE ? f : b;
        if (!v || v->type != json::Value::String) continue;
        asked[k] = true;
        if (v->str.empty()) continue;
        const models::Model* m = modelByName(v->str);
        if (!m) return util::notify("This body type uses someone (%s) this game doesn't have.", v->str.c_str());
        models[k] = m->key;
    }
    bool same = true;
    for (int k = 0; k < 2; ++k) same = same && (!asked[k] || want.part[k].model == models[k]);
    if (same) return;
    run("Changing the face and body", [asked0 = asked[0], asked1 = asked[1], m0 = models[0], m1 = models[1]](int w) {
        State s = g_lead[w].now;
        const bool asked[2] = {asked0, asked1};
        const uint64_t models[2] = {m0, m1};
        for (int k = 0; k < 2; ++k) {
            if (!asked[k] || s.part[k].model == models[k]) continue;
            if (!models[k]) { s.part[k] = Part{}; continue; }
            Part p;
            if (!partOf(w, k, models[k], &p)) return;
            s.part[k] = p;
        }
        if (change(w, s)) util::toast("Face and body from the body type are on.");
    });
}

// UI fiber, every frame: every 4 s, the face and body you swapped still on? The game builds Jason and Lucia again at times
// (a cutscene, a shop, a reload); a swap by key is then put back (one through a look is kept by the look itself). At most
// 6 times a minute, then paused until the next change.
void tick(double now) {
    if (now < g_nextLook) return;
    g_nextLook = now + 4.0;
    const int w = game::lead();
    if (w < 0) return;
    Lead& L = g_lead[w];
    if ((!L.now.part[FACE].on() && !L.now.part[BODY].on()) || L.paused || g_working || jobs::busy()) return;
    const Ped me = game::me();
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || game::leadOfModel(game::modelOf(me)) != w || wearlook::applying()) return;
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    const bool byLook = L.now.part[FACE].byLook || L.now.part[BODY].byLook;
    if (byLook) {  // the look keeps itself on; taken off some other way (Restore Character...): they're themselves again
        if (!wearlook::lookOn(me)) {
            for (int k = 0; k < 2; ++k) L.now.part[k] = Part{};
            L.mine.clear();
            save();
            util::log("swap: %s's look came off another way: face and body are their own again", whoName(w));
        }
        return;
    }
    std::vector<Worn> on;
    if (!metaped::worn(me, &on, nullptr) || on.empty()) return;
    bool missing = false;
    for (int k = 0; k < 2; ++k)
        for (const Worn& x : L.now.part[k].pieces) missing = missing || !hasItem(on, x.item);
    if (!missing) return;
    if (now - g_winStart > 60.0) g_winStart = now, g_winCount = 0;
    if (++g_winCount > 6) {
        L.paused = true;
        util::log("swap: the game put %s's own face or body back %d times in a minute: paused", whoName(w), g_winCount - 1);
        return util::notify("Face and Body Swap paused: the game keeps putting %s back. Pick it again to try once more.", whoName(w));
    }
    g_working = true;
    if (!jobs::post("Putting the swap back", [w] {
            if (game::lead() == w) compose(w, g_lead[w].now);
            g_working = false;
        }))
        g_working = false;
}
}  // namespace faces
