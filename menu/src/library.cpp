// SolaceVI - My Outfits, My Characters and its Bodies page: named outfits, whole characters (outfit and body
// together) and bodies on their own, saved, worn, renamed, replaced and deleted in game. The desktop app reads and writes
// the same files, so both always show the same:
//   mods\SolaceVI\library\outfits\<file>.json
//   mods\SolaceVI\library\bodies\<file>.json
//   mods\SolaceVI\library\both\<file>.json
// One file per item: {"type":"outfit","format":1,"name":..,"who":"jason"|"lucia","outfit":"<the 1:1 list>",
// "created":<unix time>}, {"type":"body",...,"shape":{<the Body Shape as JSON>}}, or {"type":"both",...,"outfit":..,
// "shape":{...}} (an outfit and a body shape saved together, put on together). A file's name never changes after
// it's made (renaming changes "name"), so the app and the game can't lose track of one.
//
// What is worn and the body shape are read and put on by the engine (wardrobe::serviceCurrent / serviceWear,
// bodyshape::serviceGet / serviceSet) in engine/.
#include "svi_engine.h"
#include "fornow.h"
#include "director.h"
#include "faces.h"
#include "library.h"
#include "lang.h"
#include "friend.h"
#include "walks.h"
#include "omui.h"
#include "omversion.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace library {
namespace {
// 1.4.1 (Nate, 26 Dec: "SP Characters, SP Outfits, MP Characters, MP Outfits"): what's saved for ZexM has lists and folders of its
// own (library\\mp), beside the story ones, whose files, folders and codes stay as they are. A kind of the same sort goes through
// the same code: outfits() and people().
enum Kind { OUTFITS = 0, BODIES = 1, BOTH = 2, MP_OUTFITS = 3, MP_BOTH = 4, KINDS = 5 };
bool outfits(int k) { return k == OUTFITS || k == MP_OUTFITS; }
bool people(int k) { return k == BOTH || k == MP_BOTH; }
bool mp(int k) { return k == MP_OUTFITS || k == MP_BOTH; }
struct Entry {
    std::string file;  // its file name, never changed
    std::string name;  // what it's called
    std::string who;   // "jason", "lucia" ("" for a body type made for anyone)
    std::string data;  // the outfit list (OUTFITS, BOTH), or the shape's JSON (BODIES)
    std::string shape; // BOTH: the shape's JSON
    std::string fit;   // 2.0.1, OUTFITS: the clothes fit it was saved with, as JSON ("fit" in the file); "" saved before that: it's left as it is
    long long created = 0;
    bool pinned = false; // 1.1.0: shown at the top of its list ("pinned" in the file, the app's too)
    std::string faceOf, bodyOf;  // 1.1.0, OUTFITS: whose face and body the character had when it was saved ("" their own)
    std::string copyOf;  // 1.4.1: the save in the other mode's list it was made from ("copy_of" in the file): its file name and when it was made
    std::string folder;  // 1.3.3 (Hanna: "folders we can put them in"): "folder" in the file (the app's too), "" none
    uint64_t mark = 0;   // 2.0.0: its data in one number, read with the file (on_, below)
};
// ---- Bodies (body types up to 1.3.8) -----------------------------------------------------------------------------------
// Saving a person is saving the whole character: My Characters lists those and nothing else. "maybe we should add back the
// body feature that only saves the body. but put it in the mycharacter category just in its own sub category": Bodies, one
// page further in, saves and lists face and body without the clothes. The files are the ones every version made
// (bodies\\), never moved or converted, so older versions and codes (BODY1-) keep working with them.
// The 1.3.9 test builds in between listed them among the characters; one made into a character there has "in_character" in
// its file, which nothing reads any more: it's on Bodies like the rest.
std::wstring g_dir[KINDS];
std::vector<Entry> g_lib[KINDS];
std::vector<std::pair<std::wstring, unsigned long long>> g_seen[KINDS];  // the folder as last read: name, write time ^ size
int g_page[KINDS] = {-1, -1, -1, -1, -1}, g_itemPage[KINDS] = {-1, -1, -1, -1, -1};
// 1.3.2 (Jamie: "save outfits as garment-only and not include hairstyles, beard etc."): My Outfits' Clothes Only switch
bool g_saveHair = true;     // 1.3.9 (Nate: "hair color and style should be tied to outfit saves"): a clothes-only outfit is saved with its hair
// 1.3.9 (Nate: "anything in wardrobe category should save what is currently being worn when the save button is clicked"): off
// unless turned on; it was on since 1.3.2. Kept in save_options.ini.
bool g_clothesOnly = false;
void saveOptions(bool read) {
    static bool done = false;
    util::Ini set;
    if (read) {
        if (done) return;
        done = true;
        if (!set.load(util::dataDir() + L"save_options.ini")) return;
        g_clothesOnly = set.get("clothes_only") == "1", g_saveHair = set.get("save_hair") != "0";
        return;
    }
    done = true;
    set.set("clothes_only", g_clothesOnly ? "1" : "0"), set.set("save_hair", g_saveHair ? "1" : "0");
    set.save(util::dataDir() + L"save_options.ini", "# SolaceVI: what SP Outfits saves\n");
}
std::string g_open[KINDS];  // the file the item page shows
std::string g_openFolder[KINDS];  // 1.3.3: the folder the folder page shows
int g_folderPage[KINDS] = {-1, -1, -1, -1, -1};
int g_palPage[KINDS] = {-1, -1, -1, -1, -1}, g_palFolder[KINDS] = {-1, -1, -1, -1, -1}, g_palSub[KINDS] = {-1, -1, -1, -1, -1};  // beta 32: the friend's (SP Outfits, SP Characters)
int g_palOutfit = -1;         // 2.0.3: one of those outfits, and how it goes on them
bool g_palHair = true;
const char* const kSorted[3] = {"Jason", "Lucia", "Peds"};  // beta 23, SP Characters; beta 28, SP Outfits too: see shelfOf
struct Shelf { int at = 1; std::string folder; bool byHand = false; };  // which of them, the player's own folder in it, and whether they chose it
bool sorts(int k) { return k == BOTH || k == OUTFITS; }
Shelf shelfOf(int k, const Entry& e);
std::string ownFolder(int k, const Entry& e) { return sorts(k) ? shelfOf(k, e).folder : e.folder; }
double g_scanAt = 0;

namespace on_ { void now(int k, const std::string& file); bool is(int k, const std::string& file); }  // 2.0.0, below: which saved ones are on you now
const char* typeOf(int k) { return outfits(k) ? "outfit" : k == BODIES ? "body" : "both"; }
const char* thing(int k) { return outfits(k) ? "outfit" : k == BODIES ? "body" : "character"; }
std::string whoName(const std::string& who) { return who == "jason" ? "Jason" : who == "lucia" ? "Lucia" : "Anyone"; }
std::string dateText(long long t) {
    if (t <= 0) return "";
    time_t tt = time_t(t);
    char b[32];
    strftime(b, sizeof b, "%b %d, %Y", localtime(&tt));
    return b;
}
std::string lowerStr(std::string s) { return util::lower(std::move(s)); }

// ---- Files -------------------------------------------------------------------------------------------------------------
bool readText(const std::wstring& path, std::string* out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    out->clear();
    char buf[16384];
    DWORD n = 0;
    while (ReadFile(h, buf, sizeof buf, &n, nullptr) && n > 0 && out->size() < 1024 * 1024) out->append(buf, n);
    CloseHandle(h);
    return true;
}
// Written to a temporary file and moved over the old one, so the app never reads half a file.
bool writeText(const std::wstring& path, const std::string& text) {
    const std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    const bool ok = WriteFile(h, text.data(), DWORD(text.size()), &w, nullptr) && w == text.size();
    CloseHandle(h);
    if (!ok) return DeleteFileW(tmp.c_str()), false;
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}
std::vector<std::pair<std::wstring, unsigned long long>> listJson(const std::wstring& dir) {
    std::vector<std::pair<std::wstring, unsigned long long>> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*.json").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
#ifndef SVI_COMPILE_CHECK  // (the Linux compile check's stand-in windows.h has no times or sizes)
        const unsigned long long t = (((unsigned long long)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime);
        out.emplace_back(fd.cFileName, t ^ fd.nFileSizeLow);
#else
        out.emplace_back(fd.cFileName, 0ull);
#endif
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}
bool readEntry(int k, const std::wstring& file, Entry* e) {
    std::string text;
    if (!readText(g_dir[k] + file, &text)) return false;
    json::Value v;
    if (!json::parse(text, &v) || v.type != json::Value::Object || v.s("type") != typeOf(k)) return false;
    e->file = util::toUtf8(file);
    e->name = v.s("name");
    e->who = v.s("who");
    e->created = (long long)v.n("created");
    e->pinned = v.flag("pinned");
    e->folder = v.s("folder");
    e->copyOf = v.s("copy_of");
    if (util::utf8Len(e->folder) > 32) e->folder = util::utf8Prefix(e->folder, 32);
    if (outfits(k)) e->faceOf = v.s("face_of"), e->bodyOf = v.s("body_of");
    if (const json::Value* fit = v.get("fit"); outfits(k) && fit && fit->type == json::Value::Object) e->fit = json::write(*fit, false);
    if (k != BODIES) e->data = v.s("outfit");
    if (!outfits(k)) {
        const json::Value* shape = v.get("shape");
        if (!shape || shape->type != json::Value::Object) return false;
        (k == BODIES ? e->data : e->shape) = json::write(*shape, false);
    }
    if (e->name.empty() || e->data.empty() || (people(k) && e->shape.empty())) return false;
    if (util::utf8Len(e->name) > 64) e->name = util::utf8Prefix(e->name, 64);
    e->mark = 1469598103934665603ull;
    for (const std::string* t : {&e->data, &e->shape})
        for (char c : *t + "|") e->mark = (e->mark ^ uint8_t(c)) * 1099511628211ull;
    return true;
}
// Read again when the folder changed (a new file, one changed or gone): from the app, or from the game.
bool rescan(int k, bool force = false) {
    auto now = listJson(g_dir[k]);
    if (!force && now == g_seen[k]) return false;
    g_seen[k] = now;
    std::vector<Entry> lib;
    for (const auto& f : now) {
        Entry e;
        if (readEntry(k, f.first, &e)) lib.push_back(std::move(e));
    }
    std::sort(lib.begin(), lib.end(), [](const Entry& a, const Entry& b) {
        if (a.pinned != b.pinned) return a.pinned;  // pinned ones first
        const std::string x = lowerStr(a.name), y = lowerStr(b.name);
        return x != y ? x < y : a.file < b.file;
    });
    g_lib[k] = std::move(lib);
    return true;
}
std::string slugOf(const std::string& name) {
    std::string s;
    for (unsigned char c : name) {
        if (isalnum(c)) s += char(tolower(c));
        else if (!s.empty() && s.back() != '-') s += '-';
        if (s.size() >= 40) break;
    }
    while (!s.empty() && s.back() == '-') s.pop_back();
    return s.empty() ? "item" : s;
}
std::string newFile(int k, const std::string& name) {
    const std::string base = slugOf(name);
    for (int n = 1; n < 10000; ++n) {
        const std::string f = n == 1 ? base + ".json" : util::fmt("%s-%d.json", base.c_str(), n);
        if (GetFileAttributesW((g_dir[k] + util::toWide(f)).c_str()) == INVALID_FILE_ATTRIBUTES) return f;
    }
    return util::fmt("%s-%lld.json", base.c_str(), (long long)time(nullptr));
}
bool nameTaken(int k, const std::string& name, const std::string& exceptFile = "") {
    for (const Entry& e : g_lib[k])
        if (e.file != exceptFile && lowerStr(e.name) == lowerStr(name)) return true;
    return false;
}
std::string nextName(int k, const std::string& who) {
    // 1.1.0: as someone else (a face or body swapped), named after them: "Valentina Outfit 1"
    const std::string as = faces::personNow();
    const std::string there = session::ownPed() && (mp(k) || session::story()) ? faces::ownName() : as;  // 1.4.1
    const std::string base = (!there.empty() ? there : mp(k) ? std::string("MP") : whoName(who)) + (outfits(k) ? " Outfit" : k == BODIES ? " Body" : " Look");
    for (int n = 1;; ++n) {
        const std::string s = util::fmt("%s %d", base.c_str(), n);
        if (!nameTaken(k, s)) return s;
    }
}
std::string cleanName(const std::string& in) {
    std::string out;
    for (unsigned char c : in)
        if (c >= 0x20 && c != 0x7F) out += char(c);
    out = util::trim(out);
    if (util::utf8Len(out) > 48) out = util::utf8Prefix(out, 48);
    return out;
}
bool writeEntry(int k, const Entry& e) {
    json::Value v = json::Value::object();
    v.set("type", json::Value::string(typeOf(k)));
    v.set("format", json::Value::number(1));
    v.set("name", json::Value::string(e.name));
    v.set("who", json::Value::string(e.who));
    if (k != BODIES) v.set("outfit", json::Value::string(e.data));
    if (!outfits(k)) {
        json::Value shape;
        if (!json::parse(k == BODIES ? e.data : e.shape, &shape)) return false;
        v.set("shape", std::move(shape));
    }
    v.set("created", json::Value::number(double(e.created)));
    if (e.pinned) v.set("pinned", json::Value::boolean(true));
    if (!e.copyOf.empty()) v.set("copy_of", json::Value::string(e.copyOf));
    if (!e.folder.empty()) v.set("folder", json::Value::string(e.folder));
    if (outfits(k) && !e.faceOf.empty()) v.set("face_of", json::Value::string(e.faceOf));
    if (outfits(k) && !e.bodyOf.empty()) v.set("body_of", json::Value::string(e.bodyOf));
    if (json::Value fit; outfits(k) && !e.fit.empty() && json::parse(e.fit, &fit)) v.set("fit", std::move(fit));
    v.set("saved_by", json::Value::string("game"));
    if (!writeText(g_dir[k] + util::toWide(e.file), json::write(v, true) + "\n")) return false;
    rescan(k, true);
    return true;
}
const Entry* byFile(int k, const std::string& file) {
    for (const Entry& e : g_lib[k])
        if (e.file == file) return &e;
    return nullptr;
}

// ---- What the pages do -------------------------------------------------------------------------------------------------
void keptNowOn(int k, const std::string& data);  // two_looks.inc
void goesOn(int k, const Entry& e);
bool zexmPed() { return session::on() && session::ownPed(); }  // the one a ZexM server gave you, not a ped of your own in story mode
// What the character wears (or their body) now. false: said why.
// BOTH: the outfit in data and the body shape in shapeOut, on the same character.
// 2.0.1 (Hanna, 31 Dec: "it should save them even if someone doesnt have them"): the pieces of the save that's on whose mod this PC doesn't
// have. What's saved now still holds them, each as the piece it is, but where something else was put on in their place (fornow.h). OVER: the
// save this one is written over; QUIET: a look kept by itself, which keeps them all.
std::vector<metaped::Worn> piecesOf(const std::string& data, const std::string& shape);  // two_looks.inc
std::vector<metaped::Worn> notHereOf(int k, const Entry& e);  // below
std::vector<metaped::Worn> g_stillIn;
void withMissing(int k, const Entry* over, bool quiet, std::string* data, json::Value* shape) {
    g_stillIn.clear();
    const int w = game::lead();
    if (session::on() || w < 0 || fornow::of(w).missing.empty()) return;
    const auto isHair = [](const metaped::Worn& x) { return wardrobe::headHair(x.item, x.cat) || metaped::name(x.cat) == "haircolor"; };
    const auto isSelf = [&](const metaped::Worn& x) { return !isHair(x) && wardrobe::selfPiece(x.item, x.cat); };
    fornow::Marks m = fornow::of(w);
    for (auto it = m.missing.begin(); it != m.missing.end();) {
        const metaped::Worn& x = it->second;
        const bool in = k == BODIES ? isHair(x) || isSelf(x) : !outfits(k) || (isHair(x) ? wardrobe::outfitHasHair(*data) : !isSelf(x) || wardrobe::outfitHasSelf(*data));
        if (in) ++it; else it = m.missing.erase(it);
    }
    std::set<uint32_t> by;
    if (quiet) for (const auto& x : m.missing) g_stillIn.push_back(x.second);
    else {
        std::vector<metaped::Worn> on, old;
        metaped::worn(game::me(), &on, nullptr);
        if (over) old = notHereOf(k, *over);
        g_stillIn = fornow::stillIn(m, on, [&old](const metaped::Worn& x) { return std::any_of(old.begin(), old.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }); }, &by);
    }
    if (g_stillIn.empty()) return;
    const auto itemOf = [](const std::string& t) {
        const size_t colon = t.find(':'), at = t[0] == '=' ? 1 : colon != std::string::npos && colon < 8 ? colon + 1 : 0;
        return uint32_t(strtoul(t.substr(at, 8).c_str(), nullptr, 16));
    };
    std::string names;
    if (k != BODIES) {
        std::vector<std::string> v;
        for (const std::string& raw : util::split(*data, ',')) if (const std::string t = util::trim(raw); !t.empty() && !by.count(itemOf(t))) v.push_back(t);
        for (const metaped::Worn& x : g_stillIn) {
            if (!outfits(k) && (isHair(x) || isSelf(x)) && faces::swappedNow()) continue;  // with the face and body, below
            const std::string t = (!outfits(k) || !(isHair(x) || isSelf(x)) ? "=" : isHair(x) ? "hair:" : "self:") + wardrobe::pieceToken(x);
            v.insert(t[0] == '=' ? std::find(v.begin(), v.end(), "under:worn") : v.end(), t);
        }
        data->clear();
        for (const std::string& t : v) *data += (data->empty() ? "" : ",") + t;
    }
    if (shape) {
        json::Value style = json::Value::array();
        for (const json::Value& t : shape->list("style")) if (!by.count(itemOf(t.str + ":"))) style.arr.push_back(t);
        for (metaped::Worn x : g_stillIn) {
            if (!isHair(x) && !isSelf(x)) continue;
            if (!x.key.lo) {  // an outfit names hair by its number alone, a character's list wants a key: the plain one for this body
                const int g = std::max(0, metaped::bodyGender(game::me()));
                x.key.lo = 0x44E21C9000000000ull | x.item, x.key.hi = 0xFF0F0401u | uint32_t(g << 4), x.key.gender = g, x.keyAt = 0;
            }
            style.arr.push_back(json::Value::string(wardrobe::pieceToken(x)));
        }
        if (!style.arr.empty() || shape->get("style")) shape->set("style", std::move(style));
    }
    for (const metaped::Worn& x : g_stillIn) names += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
    if (!quiet) util::log("library: %s: in it, though the mod they're from isn't on this PC:%s", thing(k), names.c_str());
}
bool capture(int k, std::string* who, std::string* data, std::string* shapeOut = nullptr, bool quiet = false, const Entry* over = nullptr) {  // quiet (beta 23): kept by itself, nothing said
    std::string why;
    if (!mp(k) && zexmPed())  // 1.4.1
        return util::notify("What you have on in ZexM is saved in MP Characters and MP Outfits. The SP lists are for story mode."), false;
    saveOptions(true);
    if (k != BODIES && !wardrobe::serviceCurrent(who, data, &why)) {
        if (quiet) return false;
        util::notify("Couldn't read what you're wearing: %s", why.c_str());
        return false;
    }
    uint32_t set = 0, facial = 0;
    haircolour::chosen(game::lead(), &set, &facial);
    if (k != BODIES) *data += util::fmt(",hairset:%08X:%08X", set, facial);  // 1.3.9: the hair is part of it (wardrobe::outfitHasHair)
    // 1.3.9: with no slider colour, the colour the hair is seen in (the list's colour can be worn and not drawn)
    const uint32_t seen = set ? 0 : haircolour::drawn(game::lead());
    if (k != BODIES && seen) *data += util::fmt(",hairdrawn:%08X", seen);
    if (outfits(k)) *data = wardrobe::clothesOnly(*data, !g_clothesOnly || g_saveHair, !g_clothesOnly);  // 1.3.2; 1.3.9: all the Wardrobe has on them
    if (k != BODIES && faces::swappedNow()) *data = faces::cleanOutfit(*data);  // 1.1.0: the clothes, not the swapped person
    // 1.3.9 (Nate: "the ONLY thing the saved outifts and character saves should know is what is visually being worn when saved")
    std::vector<std::string> missed;
    if (k != BODIES) *data = wardrobe::asWorn(*data, outfits(k) && wardrobe::outfitHasHair(*data), outfits(k) && wardrobe::outfitHasSelf(*data), &missed);
    if (!quiet && k != BODIES && wardrobe::outfitHasHair(*data)) {
        std::string pieces;
        for (const metaped::Worn& x : wardrobe::savedHair(*data)) pieces += util::fmt(" %08X", x.item);
        util::log("library: %s: saved with its hair: pieces%s, slider sets %08X %08X", thing(k), pieces.empty() ? " none" : pieces.c_str(), set, facial);
    }
    if (outfits(k) && wardrobe::outfitHasSelf(*data)) {
        std::string pieces;
        for (const metaped::Worn& x : wardrobe::savedSelf(*data)) pieces += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
        util::log("library: outfit: with what else the Wardrobe has on them:%s", pieces.empty() ? " nothing" : pieces.c_str());
    }
    if (k != BODIES && !quiet) {  // 1.3.9 (Nate: "no pants on some (most) saved peds"): what the save has for the legs, for the next log
        int n = 0;
        std::string legs;
        for (const std::string& raw : util::split(*data, ',')) {
            const std::string t = util::trim(raw);
            if (t.empty()) continue;
            ++n;
            const std::vector<std::string> f = util::split(t.substr(1), ':');
            if (t[0] != '=' || f.size() < 2) continue;
            const uint32_t cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
            if (wardrobe::covers(uint32_t(strtoul(f[0].c_str(), nullptr, 16)), cat) & 2) legs += " " + f[0] + "(" + metaped::name(cat) + (f.size() >= 5 ? ", with its key)" : ", no key)");
        }
        util::log("library: %s: %d pieces to save, legs covered by%s", thing(k), n, legs.empty() ? " NOTHING in the list" : legs.c_str());
    }
    auto tellMissed = [&missed, quiet] {  // never left out without a word
        if (missed.empty() || quiet) return;
        std::string names;
        for (size_t i = 0; i < missed.size() && i < 3; ++i) names += (i ? ", " : "") + missed[i];
        if (missed.size() > 3) names += util::fmt(" and %zu more", missed.size() - 3);
        util::notify("Saved without %s: the game gives no way to put %s back on.", names.c_str(), missed.size() == 1 ? "it" : "them");
    };
    if (outfits(k)) return withMissing(k, over, quiet, data, nullptr), tellMissed(), true;
    json::Value shape;
    if (session::ownPed()) {  // 1.4.1: MP Characters: whose look, and every piece on them
        shape = json::Value::object();
        if (!faces::ownToShape(&shape)) return util::notify("Your character can't be read just now. Try again in a moment."), false;
        for (const std::string& n : faces::notHeld()) if (std::find(missed.begin(), missed.end(), n) == missed.end()) missed.push_back(n);
        tellMissed();
        if (session::story() && !mp(k)) {  // 2.0.0 beta 5: all of it as "ped", and as much as Jason or Lucia can look like it, story safe
            const json::Value ped = shape;
            const std::string model = ped.s("look_of");
            if (!faces::storyShape(&shape)) {
                shape = json::Value::object();
                shape.set("who", json::Value::string(ped.s("who"))), shape.set("face_of", json::Value::string(model)), shape.set("body_of", json::Value::string(model));
            }
            if (const json::Value* sliders = ped.get("sliders")) {
                const int lead = ped.s("who") == "jason" ? 1 : 0;
                bodyshape::PedBody b;
                bodyshape::playedBody(&b);
                // beta 5.1: on Jason or Lucia these count from their own body, with that person's shape matched on it (and their own sliders
                // are what comes back after)
                if (const json::Value* body = sliders->get("body")) shape.set("body", bodyshape::slidersToLead(*body, b, lead));
                faces::storyBody(&shape, b, lead);
                for (const char* key : {"face", "fit", "bounce", "stand"}) if (const json::Value* v = sliders->get(key)) shape.set(key, *v);
                shape.set("size", json::Value::number(bodyshape::sizeAcross(float(sliders->n("size", 100)), lead, b.size, false)));
            }
            shape.set("ped", ped);
        }
        if (k == BODIES) *who = shape.s("who"), *data = json::write(shape, false);
        else if (shapeOut) *shapeOut = json::write(shape, false);
        return true;
    }
    if (!bodyshape::serviceGet("", &shape, &why)) {
        if (quiet) return false;
        util::notify("Couldn't read your body shape: %s", why.c_str());
        return false;
    }
    faces::toShape(&shape);  // 1.1.0: the face and body you swapped are part of the body
    for (const std::string& n : faces::notHeld()) missed.push_back(n);
    if (!quiet) {  // 1.3.9 (Nate: "character is everything visible on the character"): the whole save against every piece on them (a body: every
        // piece that isn't clothes, for the log; toShape has already named what it couldn't hold)
        const std::string all = *data + json::write(shape, false);
        std::vector<metaped::Worn> on;
        metaped::worn(game::me(), &on, nullptr);
        std::string own, left;
        for (const metaped::Worn& x : on) {
            if (!x.item || all.find(util::fmt("%08X", x.item)) != std::string::npos || wearlook::brings(game::me(), x.item)) continue;
            const std::string t = util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
            if (wardrobe::bodyPiece(x.item, x.cat)) { own += t; continue; }  // their own face or body: it's there without the save
            if (k == BODIES && wardrobe::clothing(x.item, x.cat)) continue;
            left += t;
            if (k == BODIES) continue;
            const std::string n = wardrobe::displayName(x.item);
            if (std::find(missed.begin(), missed.end(), n) == missed.end()) missed.push_back(n);
        }
        util::log("library: %s: %zu pieces on them, all %sin the save%s%s%s%s", thing(k), on.size(), k == BODIES ? "but the clothes " : "", left.empty() ? "" : " but:", left.c_str(), own.empty() ? "" : "; their own face and body, not written down:", own.c_str());
    }
    tellMissed();
    if (k == BODIES && seen) shape.set("hair_drawn", json::Value::string(util::fmt("%08X", seen)));  // 1.3.9
    if (k == BODIES) shape.set("hair_sets", json::Value::string(util::fmt("%08X:%08X", set, facial)));  // 1.3.9: its hair is part of it too
    // 1.3.4 (Ednight: "the body sizes resets too"): Body Part Sizes are part of the body type (older versions and the app
    // pass the key on as it is; a body type without it leaves the sizes you have)
    // 1.3.9: also when there are none, so that putting it on puts every size back to their own
    shape.set("sizes", json::Value::string(director::leadSizesText()));
    withMissing(k, over, quiet, data, &shape);
    if (k == BODIES) {
        *who = shape.s("who");
        *data = json::write(shape, false);
    } else if (shapeOut) {
        *shapeOut = json::write(shape, false);
    }
    return true;
}
void fitFrom(Entry* e) {  // the clothes fit that's on now, for an outfit (what it has stays where there are no sliders: ZexM)
    if (json::Value fit; bodyshape::clothesFit(&fit)) e->fit = json::write(fit, false);
}
// 1.3.9 (Nate: "save what is currently being worn when the save button is clicked"): pressed while a change is still going on
// (an outfit changing piece by piece, a colour picked a moment ago), the save waits for it, so it never holds half of it.
std::function<void()> g_waiting;
double g_waitUntil = 0;
bool changing() { return jobs::busy() || omui::workingShown() || wardrobe::pickPending(); }
void whenSettled(std::function<void()> save) {
    if (!changing()) return save();
    wardrobe::stopLooking();  // 1.4.1: it isn't on yet, so it isn't waited for
    g_waiting = std::move(save), g_waitUntil = util::now() + 60.0;
    util::log("library: a save waits for the change that's still going on");
    util::toast("Saving as soon as that's on...");
}
void waitingTick(double now) {
    if (!g_waiting || (changing() && now < g_waitUntil)) return;
    const auto save = std::move(g_waiting);
    g_waiting = nullptr;
    save();
}
bool saveNew(int k, const std::string& wanted) {
    std::string who, data, shape;
    if (!capture(k, &who, &data, &shape)) return false;
    std::string name = cleanName(wanted);
    rescan(k);
    if (name.empty()) name = nextName(k, who);
    if (nameTaken(k, name)) {
        util::notify("There's already a %s called \"%s\". Pick another name.", thing(k), name.c_str());
        return false;
    }
    Entry e;
    e.name = name, e.who = who, e.data = data, e.shape = shape, e.created = (long long)time(nullptr);
    if (outfits(k)) faces::swapIds(&e.faceOf, &e.bodyOf), fitFrom(&e);
    e.file = newFile(k, name);
    if (!writeEntry(k, e)) {
        util::notify("Couldn't write to the library folder (see ViceHook.log)");
        util::log("library: couldn't write %s", util::toUtf8(g_dir[k]).c_str());
        return false;
    }
    if (k != BODIES) wearlook::savedNow(game::me());  // 1.4.1: what another mod put on is yours now
    keptNowOn(k, e.data);
    on_::now(k, e.file);
    if (const int n = int(g_stillIn.size())) util::toast("Saved %s \"%s\". It still has what's missing here: %d.", thing(k), name.c_str(), n);
    else util::toast("Saved %s \"%s\"", thing(k), name.c_str());
    ui::refresh();
    return true;
}
// 1.1.0: an outfit saved on another body than the one you have now may not fit: the first select says so and the second
// (within 20 s) puts it on. The same body (a face swap or not) never asks.
std::string g_armedFile;
double g_armedUntil = 0;
std::string asText(const std::string& face, const std::string& body) {
    const std::string f = faces::nameOfId(face), b = faces::nameOfId(body);
    if (f.empty() && b.empty()) return "";
    if (f == b) return f + "'s face and body";
    if (b.empty()) return f + "'s face";
    if (f.empty()) return b + "'s body";
    return f + "'s face and " + b + "'s body";
}
bool fitsNow(const Entry& e) {
    std::string face, body;
    faces::swapIds(&face, &body);
    if (body == e.bodyOf) return true;  // only another body can make clothes not fit (a face never does)
    if (g_armedFile == e.file && util::now() < g_armedUntil) return g_armedFile.clear(), true;
    g_armedFile = e.file, g_armedUntil = util::now() + 20.0;
    const std::string who = whoName(e.who);
    const std::string bNow = faces::nameOfId(body), bThen = faces::nameOfId(e.bodyOf);
    util::toast("Heads up: \"%s\" was saved on %s, and you have %s now, so it may not fit. Select it again to put it on anyway.",
                e.name.c_str(), bThen.empty() ? (who + "'s own body").c_str() : (bThen + "'s body").c_str(),
                bNow.empty() ? (who + "'s own body").c_str() : (bNow + "'s body").c_str());
    ui::refresh();
    return false;
}
// 1.3.8 (Jamie Cross on 1.3.7: Pool Boy still can't go in the game's wardrobe; its pieces are in no clothing list the game
// keeps, so a load, sleep or respawn takes them off): Keep It On. One saved outfit or character per lead goes back on
// after a fade (sleep, a load, a respawn) when the character no longer wears it, never during a mission (a mission
// dresses them its own way). Kept in keep_on.ini (keep_on_jason / keep_on_lucia = kind:file), so a restart keeps it too.
// Putting on anything else from the menu ends it.
std::string g_keepOn[4];  // "k:file": Lucia, Jason; beta 23: and the same as their ped
bool g_keepPutting = false;  // the kept one going back on (not a change by the player)
bool g_keepRead = false;
int slotOf(int w);  // two_looks.inc: 1 with their ped's look on
bool flipping();
int pedSave(int k, const Entry& e);
int keepCell(int lead) { return lead + 2 * slotOf(lead); }
const char* keepKey(int cell) { static const char* const k[4] = {"keep_on_lucia", "keep_on_jason", "keep_on_lucia_ped", "keep_on_jason_ped"}; return k[cell]; }
void keepRead() {
    if (g_keepRead) return;
    g_keepRead = true;
    util::Ini set;
    if (!set.load(util::stateDir() + L"keep_on.ini")) return;
    for (int l = 0; l < 4; ++l) g_keepOn[l] = set.get(keepKey(l));
}
void keepWrite() {  // its own file: the menu's settings.ini is written later from a copy, which would undo this
    util::Ini set;
    for (int l = 0; l < 4; ++l) if (l < 2 || !g_keepOn[l].empty()) set.set(keepKey(l), g_keepOn[l]);
    set.save(util::stateDir() + L"keep_on.ini", "# SolaceVI: Keep It On (a saved outfit or character per lead, kind:file)\n");
}
std::string keepToken(int k, const std::string& file) { return util::fmt("%d:", k) + file; }
int leadOfWho(const std::string& who) { return who == "jason" ? 1 : who == "lucia" ? 0 : game::lead(); }
bool keptOn(int k, const Entry& e) {
    keepRead();
    const int l = leadOfWho(e.who);
    return (l == 0 || l == 1) && (g_keepOn[l] == keepToken(k, e.file) || g_keepOn[l + 2] == keepToken(k, e.file));
}
void setKeepOn(int k, const Entry& e, bool on) {
    keepRead();
    const int l = leadOfWho(e.who);
    if (l != 0 && l != 1) return;
    for (int c : {l, l + 2}) if (!on && g_keepOn[c] == keepToken(k, e.file)) g_keepOn[c].clear();
    if (on) g_keepOn[outfits(k) ? keepCell(l) : l + 2 * pedSave(k, e)] = keepToken(k, e.file);
    keepWrite();
    util::log("library: keep it on: %s for %s", on ? e.name.c_str() : "nothing", l ? "Jason" : "Lucia");
}
void putOn(int k, const Entry& e);
bool wantsPed(int k, const Entry& e);
namespace on_ { void now(int k, const std::string& file); }
}  // namespace
// 1.3.8: what a saved outfit's 1:1 list (=item:category:...) has of clothing that isn't on `on`: how many pieces are missing.
// versions (2.0.0 beta 4.1): and in the version it was saved in, on the character you play.
int keepMissing(const std::string& list, const std::vector<metaped::Worn>& on, bool versions) {
    int missing = 0;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.size() < 2 || t[0] != '=') continue;
        const std::vector<std::string> f = util::split(t.substr(1), ':');
        if (f.size() < 2) continue;
        const uint32_t item = uint32_t(strtoul(f[0].c_str(), nullptr, 16)), cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
        if (!item || !wardrobe::clothing(item, cat)) continue;
        metaped::Worn x;
        x.item = item, x.cat = cat;
        if (f.size() >= 5) x.key.lo = strtoull(f[2].c_str(), nullptr, 16), x.key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16)), x.key.gender = atoi(f[4].c_str()), x.keyAt = x.key.lo ? 0 : -1;
        if (wardrobe::notHere(x)) continue;  // 2.0.1: putting it on again won't help
        if (!std::any_of(on.begin(), on.end(), [item](const metaped::Worn& y) { return y.item == item; }) || (versions && !wardrobe::isOnAsSaved(game::me(), on, x))) ++missing;
    }
    return missing;
}
void undoLayers();  // 1.3.9, below: Body Layers from before a character, for Undo
void noteLook(std::function<void()> back);  // beta 23, below: an Undo step from one look to the other
void undoFit();             // 2.0.1, below: an outfit with a fit of its own is one step for Undo
void undoHair(bool self);  // 1.3.9, below: the hair (self: and tattoos, makeup...) from before an outfit with its own, for Undo
namespace {
void putOnNow(int k, const Entry& e);
// 2.0.1 (Hanna: "if they dont it will say you dont have all assets for this outift"): said once all that can go on is on. Which piece it is,
// is known; which mod it's from isn't: a save holds the piece's own number, and only that mod knows it.
std::vector<metaped::Worn> notHereOf(int k, const Entry& e) {
    std::vector<metaped::Worn> v;
    for (const metaped::Worn& x : piecesOf(k == BODIES ? "" : e.data, k == BODIES ? e.data : e.shape))
        if (wardrobe::notHere(x) && std::none_of(v.begin(), v.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) v.push_back(x);
    if (outfits(k))
        for (const auto& more : {wardrobe::savedHair(e.data), wardrobe::savedSelf(e.data)}) for (const metaped::Worn& x : more) if (wardrobe::notHere(x)) v.push_back(x);
    return v;
}
std::string missingNames(const std::vector<metaped::Worn>& gone) {
    std::string names;
    for (size_t i = 0; i < gone.size() && i < 3; ++i) names += (i ? ", " : "") + wardrobe::plainName(gone[i]);
    if (gone.size() > 3) names += util::fmt(" and %d more", int(gone.size()) - 3);
    return names;
}
std::string g_sayMissing;  // the save that was picked: said for it once, however often it's put on again to get it right
void tellNotHere(int k, const Entry& e) {
    if (g_sayMissing != e.file || e.file.empty()) return;
    jobs::post("Your clothes", [k, e] {
        if (g_sayMissing != e.file) return;
        g_sayMissing.clear();
        const std::vector<metaped::Worn> gone = notHereOf(k, e);
        if (gone.empty()) return;
        util::notify("You don't have all assets for \"%s\". Missing here: %d (%s). The save keeps what's missing, so it's back once you have the mod it's from.", e.name.c_str(), int(gone.size()),
                     missingNames(gone).c_str());
    });
}
// 2.0.1: the clothes fit an outfit was saved with, once its clothes are on.
void fitAgain(int k, const Entry& e) {
    json::Value fit;
    if (!outfits(k) || e.fit.empty() || !json::parse(e.fit, &fit)) return;
    undoFit();
    jobs::post("Your clothes", [fit, name = e.name, w = game::lead()] {
        if (game::lead() == w && bodyshape::setClothesFit(fit)) util::log("library: \"%s\": the clothes fit it was saved with: %s", name.c_str(), fit.obj.empty() ? "none" : json::write(fit, false).c_str());
    });
}
// 1.4.1: whether a saved character says whose face and body it has (SHAPE filled in from its clothes list or its name when it
// was made before 1.1.0). Without that nothing but its clothes and hair can go on in ZexM; in story mode such a save leaves the
// face and body as they are.
bool knowsWho(int k, const Entry& e, json::Value* shape) {
    if (!json::parse(k == BODIES ? e.data : e.shape, shape)) return false;
    if (shape->flag("mp") || shape->get("ped") || shape->get("face_of") || shape->get("body_of")) return true;
    return (k != BODIES && faces::partsFromOutfit(e.data, shape)) || (!shape->get("style") && faces::partsFromName(e.name, shape));
}
// 2.0.0 beta 5: a saved character or body that's somebody else altogether makes you them; Jason or Lucia with only a face, or with
// their own body, is put on Jason or Lucia.
bool wantsPed(int k, const Entry& e) {
    json::Value shape;
    return !outfits(k) && faces::realNow() && knowsWho(k, e, &shape) && faces::wholePerson(shape);
}
// 1.4.1 (Nate in ZexM: "when i tried spawning on of my characters it said i have to switch to lucia", then "outfits are loading but
// the body is still the previous spawned ped"): a ZexM server's player is neither Jason nor Lucia. An outfit goes on them piece
// by piece; a character with its whole person first: whose face and body it has is in the save (faces::ownFromShape).
void putOnOwn(int k, const Entry& e) {
    util::log("%s: putting %s \"%s\" (%s) on the ped you control", session::on() ? "zexm" : "real ped", thing(k), e.name.c_str(), whoName(e.who).c_str());
    std::string list = e.data;
    json::Value shape;
    const bool person = !outfits(k) && knowsWho(k, e, &shape);
    if (k == BODIES && !person) return util::notify("\"%s\" doesn't say whose face and body it is. Put it on once in story mode, and save it there again.", e.name.c_str());
    if (people(k) && !faces::listHasHair(list))  // saved with someone's face or body: the hair is with those
        for (const json::Value& v : shape.list("style")) list += ",=" + v.str;
    if (person) {
        std::function<int()> dress;
        if (k != BODIES) dress = [list, name = e.name] { return std::max(0, wardrobe::dressMe(list, name, nullptr)); };
        if (!session::on()) on_::now(k, e.file);
        return faces::ownFromShape(shape, e.who, e.name, dress);
    }
    if (!session::on()) on_::now(k, e.file);
    if (outfits(k) && (wardrobe::outfitHasHair(list) || wardrobe::outfitHasSelf(list))) undoHair(wardrobe::outfitHasSelf(list));  // 2.0.0 beta 10: Undo puts these back too, as on Jason and Lucia
    jobs::post("Your clothes", [k, name = e.name, data = list, who = whoName(e.who), lost = int(notHereOf(k, e).size())] {
        int asked = 0;
        const std::vector<uint32_t> hair = wardrobe::hairWorn(game::me());
        int left = wardrobe::dressMe(data, name, &asked);
        const int gone = lost;  // (2.0.1: not of the rest, they're said on their own)
        if (left > 0) left = std::max(0, left - gone);
        asked = std::max(0, asked - gone);
        // 2.0.0 beta 11: the outfit's hair and its colour are only drawn when the game builds them
        if (!session::on() && hair != wardrobe::hairWorn(game::me())) wardrobe::builtWhole(game::me(), name);
        util::log("%s: \"%s\": %d of %d pieces didn't go on", session::on() ? "zexm" : "real ped", name.c_str(), left, asked);
        if (left == -2) util::notify("\"%s\" has no clothes to put on.", name.c_str());
        else if (left > 0 && left >= asked) util::notify("\"%s\" didn't go on: it was saved on %s, and the game has too few of its pieces for this body.", name.c_str(), who.c_str());
        else if (people(k)) util::notify("\"%s\": only the clothes and hair are on. It's an old save that doesn't say whose face and body it has: put it on in story mode and save it again there.", name.c_str());
        else if (left > 0) util::notify("\"%s\": %d of its %d pieces are on. The rest wouldn't go on this body.", name.c_str(), asked - left, asked);
        else util::toast("\"%s\" is on.", name.c_str());
        ui::refresh();
    });
    fitAgain(k, e);
    tellNotHere(k, e);
}
// 1.4.1 (Nate: "see if we can spawn the ped from that character save as well so people can convert them to online peds", "or even if
// they have to go into SP to make them MP compatible thats ok", "add an option to convert all to MP and in the other one do convert
// all to SP"): a copy in the other mode's list. The save itself is only read, and one that has its copy there gets no second one.
int otherKind(int k) { return k == OUTFITS ? MP_OUTFITS : k == BOTH ? MP_BOTH : k == MP_OUTFITS ? OUTFITS : k == MP_BOTH ? BOTH : -1; }
std::string idOf(const Entry& e) { return util::fmt("%s@%lld", e.file.c_str(), e.created); }
const char* listName(int k) { return k == OUTFITS ? "SP Outfits" : k == BOTH ? "SP Characters" : k == MP_OUTFITS ? "MP Outfits" : "MP Characters"; }
enum class Copied { Done, There, Unknown, Failed };  // Unknown: whose face and body it has isn't in it
Copied copyOver(int k, const Entry& from) {
    const int to = otherKind(k);
    if (to < 0) return Copied::Failed;
    for (const Entry& x : g_lib[to])
        if (x.copyOf == idOf(from) || (!from.copyOf.empty() && from.copyOf == idOf(x))) return Copied::There;
    Entry e = from;
    if (people(k)) {
        json::Value shape;
        if (!knowsWho(k, e, &shape)) return Copied::Unknown;
        if (const json::Value* ped = shape.get("ped"); mp(to) && ped) { const json::Value all = *ped; shape = all; }  // 2.0.0 beta 5
        if (!mp(to) && !faces::storyShape(&shape)) return Copied::Unknown;
        e.shape = json::write(shape, false);
    }
    const std::string base = util::utf8Len(e.name) > 44 ? util::utf8Prefix(e.name, 44) : e.name;
    for (int n = 2; nameTaken(to, e.name); ++n) e.name = util::fmt("%s (%d)", base.c_str(), n);
    e.folder = ownFolder(k, from);  // beta 28: the MP lists have no Jason, Lucia and Peds
    e.pinned = false, e.copyOf = idOf(from), e.created = (long long)time(nullptr), e.file = newFile(to, e.name);
    if (!writeEntry(to, e)) return Copied::Failed;
    util::log("library: %s \"%s\" (%s) copied to %s as %s", thing(k), from.name.c_str(), from.file.c_str(), listName(to), e.file.c_str());
    return Copied::Done;
}
void convertOne(int k, const std::string& file) {
    const Entry* e = byFile(k, file);
    if (!e) return;
    const Entry from = *e;
    const char* to = listName(otherKind(k));
    rescan(otherKind(k));
    switch (copyOver(k, from)) {
        case Copied::Done: util::toast("\"%s\" is in %s now. This one stays as it is.", from.name.c_str(), to); break;
        case Copied::There: util::toast("\"%s\" is in %s already.", from.name.c_str(), to); break;
        case Copied::Unknown:
            if (mp(k)) util::notify("\"%s\" can't be converted: its exact face isn't in the save.", from.name.c_str());
            else util::notify("\"%s\" is an old save that doesn't say whose face and body it has. In story mode, put it on, check the face and body, and save it again. Then copy that one here.", from.name.c_str());
            break;
        case Copied::Failed: util::notify("Couldn't write to the library folder"); break;
    }
    ui::refresh();
}
void convertAll(int k) {
    const std::vector<Entry> all = g_lib[k];
    const char* to = listName(otherKind(k));
    int done = 0, there = 0, failed = 0;
    std::vector<std::string> unknown;
    rescan(otherKind(k));
    for (const Entry& e : all) switch (copyOver(k, e)) {
        case Copied::Done: ++done; break;
        case Copied::There: ++there; break;
        case Copied::Unknown: unknown.push_back(e.name); break;
        case Copied::Failed: ++failed; break;
    }
    std::string said = util::fmt("%d converted to %s", done, to);
    if (there) said += util::fmt(", %d there already", there);
    if (failed) said += util::fmt(", %d couldn't be written", failed);
    said += ".";
    if (!unknown.empty()) {
        std::string names;
        for (size_t i = 0; i < unknown.size() && i < 4; ++i) names += (i ? ", " : "") + unknown[i];
        if (unknown.size() > 4) names += util::fmt(" and %zu more", unknown.size() - 4);
        said += mp(k) ? " Not converted, their exact face isn't in the save: " + names + "." : " Need story mode first (put on, then save again): " + names + ".";
    }
    util::log("library: convert all: %s", said.c_str());
    if (unknown.empty() && !failed) util::toast("%s", said.c_str());
    else util::notify("%s", said.c_str());
    ui::refresh();
}
#include "two_looks.inc"
bool flipping() { return g_flip.on; }
void putOn(int k, const Entry& e) {
    if (!g_keepPutting) g_sayMissing = e.file;
    if (session::on() && session::ownPed()) return putOnOwn(k, e);
    if (wantsPed(k, e) || (session::story() && outfits(k))) return putOnOwn(k, e);  // 2.0.0 beta 5
    if (mp(k)) return util::notify("MP saves go on in ZexM, on a server you host yourself.");
    if (session::story()) return faces::backToLead([k, e] { if (!session::story()) putOn(k, e); });  // Jason's or Lucia's own: on them
    if (const int w = game::lead(); w >= 0 && !outfits(k)) {  // beta 23: a ped goes in the ped's place, Jason or Lucia in their own
        const int to = pedSave(k, e);
        if (people(k) && !e.who.empty() && e.who != leadKey(w))
            return util::notify(to ? "\"%s\" goes on %s. Switch to %s, then pick it again." : "\"%s\" is %s's: play as %s to put it on.", e.name.c_str(), whoName(e.who).c_str(), whoName(e.who).c_str());
        json::Value shape;
        if (to && !g_flip.on && json::parse(k == BODIES ? e.data : e.shape, &shape) && faces::pedIncomplete(shape)) {  // saved without the numbers of its body: read off that person first
            Entry full = e;
            return faces::pedComplete(shape, w, e.name, [k, full, w](const json::Value& all) {
                Entry x = full;
                (k == BODIES ? x.data : x.shape) = json::write(all, false);
                if (game::lead() == w) putOn(k, x);
            });
        }
        twoRead();
        if (to != slotOf(w)) {
            if (changing() || g_flip.on) return util::toast("Still changing: try again in a moment.");
            keepBefore(w);
            if (people(k)) return goLook(w, to, &e, true);
            if (!to) return goLook(w, 0, nullptr, true, [k, e] { putOn(k, e); });
        } else if (people(k)) keepBefore(w);
        if (to && people(k)) g_nextName = e.name;
    }
    faces::saveStarts();
    putOnNow(k, e);
    faces::saveEnds([k, e] { putOnNow(k, e); });
}
void putOnNow(int k, const Entry& e) {
    std::string why;
    {   // 1.3.8: anything else put on from the menu ends Keep It On for that lead (the kept one itself keeps it)
        keepRead();
        const int l = leadOfWho(e.who);
        const int c = l == 0 || l == 1 ? keepCell(l) : 0;
        if ((l == 0 || l == 1) && !g_keepOn[c].empty() && g_keepOn[c] != keepToken(k, e.file) && !g_keepPutting && !flipping()) {
            util::log("library: keep it on ended for %s: \"%s\" put on", l ? "Jason" : "Lucia", e.name.c_str());
            g_keepOn[c].clear();
            keepWrite();
        }
    }
    if (!flipping()) goesOn(k, e);
    util::log("library: putting on %s \"%s\" (%s, file %s)", thing(k), e.name.c_str(), whoName(e.who).c_str(), e.file.c_str());
    if (outfits(k) && !fitsNow(e)) return;
    json::Value shape;
    if (!outfits(k) && !json::parse(k == BODIES ? e.data : e.shape, &shape)) return util::notify("\"%s\" has no body this menu can read", e.name.c_str());
    if (k == BODIES && !shape.get("face_of") && !shape.get("body_of") && !shape.get("style")) faces::partsFromName(e.name, &shape);
    // The save's sliders go on twice: once before its body (Back to My Own Body finds your own), once after it, since a body
    // swap puts that person's shape on the sliders. 1.3.9 (Nate: "body edits not saving on some peds", "breasts and butt are
    // changing and i didn't change them"): a save from 1.3.8 or older holds the sliders from before the swap, so the
    // second time (new in 1.3.3) put Lucia's own shape back over the saved person's; see faces::slidersGoOnAfter.
    auto shapeAgain = [&shape, &e]() {
        if (!faces::slidersGoOnAfter(shape, faces::bodySwappedNow())) {
            if (!shape.s("body_of").empty()) util::log("library: \"%s\": the shape saved with its swapped body stays (its sliders are from before the swap)", e.name.c_str());
            return;
        }
        jobs::post("Your body shape", [shape, name = e.name, w = game::lead()] {
            if (game::lead() != w) return;  // beta 23: switched meanwhile: not on the other one
            std::string why2;
            json::Value now, set = shape;
            if (faces::sizeFromSwap(shape) && faces::bodySwappedNow() && bodyshape::serviceGet("", &now, &why2) && now.get("size")) {
                if (std::fabs(now.get("size")->num - (shape.get("size") ? shape.get("size")->num : 100)) > 0.05)
                    util::log("library: \"%s\": saved before heights were matched (%.0f%%): their own size stays, %.1f%%", name.c_str(), shape.get("size") ? shape.get("size")->num : 100.0, now.get("size")->num);
                set.set("size", *now.get("size"));
            }
            if (bodyshape::serviceSet("", set, &why2)) util::log("library: \"%s\": its Body Shape sliders put on again after the body swap", name.c_str());
            else util::log("library: \"%s\": its Body Shape sliders didn't go on again: %s", name.c_str(), why2.c_str());
        });
    };
    // 1.3.9: the slider colour it was saved with (or none), once everything else is on. A save from before has neither.
    auto colourAgain = [k, &shape, &e]() {
        uint32_t set = 0, facial = 0;
        const std::string sets = k == BODIES ? shape.s("hair_sets") : "";
        if (k == BODIES ? sets.empty() : !wardrobe::savedSets(e.data, &set, &facial)) return;
        if (k == BODIES) wardrobe::savedSets("hairset:" + sets, &set, &facial);
        const uint32_t seen = k == BODIES ? uint32_t(strtoul(shape.s("hair_drawn").c_str(), nullptr, 16)) : wardrobe::savedDrawn(e.data);
        jobs::post("Your hair colour", [lead = game::lead(), set, facial, seen, name = e.name] {
            if (game::lead() != lead) return;
            haircolour::choosePair(lead, set, facial, name.c_str());
            haircolour::seenAs(lead, set ? 0 : seen, name.c_str());
        });
    };
    if (k == BODIES) {
        if (!bodyshape::serviceSet("", faces::shapeBefore(shape), &why)) return util::notify("Couldn't apply the body: %s", why.c_str());
        faces::fromShape(shape);  // 1.1.0: and the face, body, hair and make-up it was saved with
        if (shape.get("sizes")) director::putLeadSizes(shape.s("sizes"));  // 1.3.4
        shapeAgain();
        colourAgain();
        undoLayers();
        faces::layersFrom(shape, e.name);
        on_::now(k, e.file);
        tellNotHere(k, e);
        return util::toast("\"%s\" is on: face and body. Your clothes stay.", e.name.c_str());
    }
    if (!e.who.empty() && e.who != (game::lead() == 1 ? "jason" : game::lead() == 0 ? "lucia" : ""))
        return util::notify("\"%s\" is %s's: play as %s to put it on.", e.name.c_str(), whoName(e.who).c_str(), whoName(e.who).c_str());
    // 1.1.0: with a swapped face or body (now, or the one the save brings), the clothes go on over it with no fresh build
    // of the character, and without the look, face and body pieces an outfit saved while swapped carries: a fresh build
    // put the old look and head back and undid the swap a second later (build 8).
    // 1.1.1: an outfit + body saved with no face or body swap in it (saved before they were recorded, or in someone's
    // look) has that person's face and body in its clothes list: they go on as the swap, the clothes over them.
    // Only when the save records nothing: "face_of": "" means it was saved with the character's own face, and that is
    // followed exactly (a guess never overrides what the save says).
    if (people(k) && !shape.get("face_of") && !shape.get("body_of")) faces::partsFromOutfit(e.data, &shape);
    // 1.1.1: a code made by the 1.0.0 app holds no face, body, hair or make-up at all (that app left them out). Its name
    // still says whose: "Valentina Look 1", "Valentina Body 1" (a save made before Face Swap has no swap keys either, but
    // the menu never named those after anyone).
    if (!outfits(k) && !shape.get("face_of") && !shape.get("body_of") && !shape.get("style")) faces::partsFromName(e.name, &shape);
    if (people(k) && faces::listHasHair(e.data)) {
        shape.set("hair_of", json::Value::string(""));  // its own hair, as saved, goes on with the clothes
        haircolour::gameOwn(game::lead());              // 1.3.3: and its own hair colour, not one of yours
    }
    const bool saveSwapped = outfits(k) ? !e.faceOf.empty() || !e.bodyOf.empty() : !shape.s("face_of").empty() || !shape.s("body_of").empty();
    const bool over = saveSwapped || faces::swappedNow();
    std::vector<metaped::Worn> onNow;
    metaped::worn(game::me(), &onNow, nullptr);
    const std::string held = wardrobe::olderList(e.data, onNow, e.name);  // 1.3.9: a save from before the tight shorts and tops were in saves
    const std::string list = over ? faces::cleanOutfit(held) : held;
    if (people(k)) {  // the body first (and its face and body swap), then the clothes over it
        if (!bodyshape::serviceSet("", faces::shapeBefore(shape), &why)) return util::notify("Couldn't apply the body: %s", why.c_str());
        faces::fromShape(shape, over ? &list : nullptr);
        if (shape.get("sizes")) director::putLeadSizes(shape.s("sizes"));  // 1.3.4
    }
    if (outfits(k) && (wardrobe::outfitHasHair(e.data) || wardrobe::outfitHasSelf(e.data))) undoHair(wardrobe::outfitHasSelf(e.data));  // 1.3.9
    if (over && faces::wearOutfitOver(list, e.name, people(k))) {
        if (people(k)) shapeAgain();
        fitAgain(k, e);
        colourAgain();
        if (people(k)) faces::loadDone(), undoLayers(), faces::layersFrom(shape, e.name);
        tellNotHere(k, e);
        return on_::now(k, e.file);
    }
    if (!wardrobe::serviceWear(e.who, list, e.name, &why)) return util::notify("Couldn't put it on: %s", why.c_str());
    faces::keepAfterOutfit();  // the face and body you swapped stay on over it (the wardrobe says "Changing into ..." itself)
    if (people(k)) shapeAgain();
    colourAgain();
    jobs::post("Your clothes", [held, name = e.name, w = game::lead()] {  // 1.3.9: a person's own tight clothes, which the wardrobe can't hold
        if (game::lead() == w && wardrobe::wearUnder(game::me(), held, name) > 0) wardrobe::rebuildKeeping(game::me(), name.c_str());
    });
    fitAgain(k, e);
    if (people(k)) faces::loadDone(), undoLayers(), faces::layersFrom(shape, e.name);
    tellNotHere(k, e);
    on_::now(k, e.file);
}
void openItem(int k, const std::string& file);
void replaceWithCurrent(int k, const std::string& file) {
    const Entry* old = byFile(k, file);
    if (!old) return;
    Entry e = *old;
    if (!capture(k, &e.who, &e.data, &e.shape, false, old)) return;
    if (outfits(k)) faces::swapIds(&e.faceOf, &e.bodyOf), fitFrom(&e);
    if (!writeEntry(k, e)) return util::notify("Couldn't write to the library folder");
    if (k != BODIES) wearlook::savedNow(game::me());  // 1.4.1
    keptNowOn(k, e.data);
    on_::now(k, file);
    if (const int n = int(g_stillIn.size())) util::toast("\"%s\" now holds what you have on, and still what's missing here: %d.", e.name.c_str(), n);
    else util::toast(k == BODIES ? "\"%s\" now holds the face and body you have on" : "\"%s\" now holds what you have on", e.name.c_str());
}
void renameTo(int k, const std::string& file, const std::string& wanted) {
    const Entry* old = byFile(k, file);
    if (!old) return;
    const std::string name = cleanName(wanted);
    if (name.empty() || name == old->name) return;
    if (nameTaken(k, name, file)) return util::notify("There's already a %s called \"%s\"", thing(k), name.c_str());
    Entry e = *old;
    e.name = name;
    if (!writeEntry(k, e)) return util::notify("Couldn't write to the library folder");
    util::toast("Renamed to \"%s\"", name.c_str());
    ui::refresh();
}
// 1.1.0: a copy under the next free name ("Beach Day (2)"), to change without losing the first.
void duplicate(int k, const std::string& file) {
    const Entry* old = byFile(k, file);
    if (!old) return;
    Entry e = *old;
    const std::string base = util::utf8Len(e.name) > 44 ? util::utf8Prefix(e.name, 44) : e.name;
    for (int n = 2;; ++n) {
        e.name = util::fmt("%s (%d)", base.c_str(), n);
        if (!nameTaken(k, e.name)) break;
    }
    e.pinned = false, e.copyOf.clear();
    e.created = (long long)time(nullptr);
    e.file = newFile(k, e.name);
    if (!writeEntry(k, e)) return util::notify("Couldn't write to the library folder");
    util::toast("Made a copy: \"%s\"", e.name.c_str());
    ui::refresh();
}
void togglePin(int k, const std::string& file) {
    const Entry* old = byFile(k, file);
    if (!old) return;
    Entry e = *old;
    e.pinned = !e.pinned;
    if (!writeEntry(k, e)) return util::notify("Couldn't write to the library folder");
    util::toast(e.pinned ? "\"%s\" pinned to the top" : "\"%s\" unpinned", e.name.c_str());
    ui::refresh();
}
void setFolder(int k, const std::string& file, const std::string& wanted) {
    const Entry* old = byFile(k, file);
    if (!old) return;
    std::string f = cleanName(wanted);
    if (sorts(k)) {  // beta 28: in the one it was moved to by hand it stays there
        const Shelf was = shelfOf(k, *old);
        Entry typed = *old;
        typed.folder = f;
        if (was.byHand && !shelfOf(k, typed).byHand) f = f.empty() ? kSorted[was.at] : std::string(kSorted[was.at]) + "/" + f;
    }
    if (util::utf8Len(f) > 32) f = util::utf8Prefix(f, 32);
    if (f == old->folder) return;
    Entry e = *old;
    e.folder = f;
    if (!writeEntry(k, e)) return util::notify("Couldn't write to the library folder");
    const std::string in = ownFolder(k, e);
    util::toast(in.empty() ? "\"%s\" taken out of its folder" : "\"%s\" moved to %s", e.name.c_str(), in.c_str());
    ui::refresh();
}
int g_shelf = 0;  // the row's, as the save has it
void setShelf(int k, const std::string& file, int to) {  // beta 28: by hand to Jason, Lucia or Peds; its own folder comes along
    const Entry* old = byFile(k, file);
    if (!old || to < 0 || to > 2) return;
    const Shelf was = shelfOf(k, *old);
    if (was.at == to) return;
    Entry e = *old;
    e.folder = was.folder.empty() ? kSorted[to] : util::trim(util::utf8Prefix(std::string(kSorted[to]) + "/" + was.folder, 32));  // 32: what the app keeps
    if (!writeEntry(k, e)) return util::notify("Couldn't write to the library folder");
    util::toast("\"%s\" is under %s now", e.name.c_str(), kSorted[to]);
    ui::refresh();
}
void deleteIt(int k, const std::string& file) {
    const Entry* e = byFile(k, file);
    if (!e) return;
    const std::string name = e->name;
    if (!DeleteFileW((g_dir[k] + util::toWide(file)).c_str())) return util::notify("Couldn't delete the file");
    rescan(k, true);
    util::toast("Deleted \"%s\"", name.c_str());
    ui::pop();  // the item's page: it's gone
}

// The confirm card and the name box take plain function pointers: the kind and file ride in a small heap note.
struct Note { int k; std::string file; };
void onRenameTyped(const std::string& s, void* ctx) {
    Note* n = static_cast<Note*>(ctx);
    renameTo(n->k, n->file, s);
    delete n;
}
void onNameTyped(const std::string& s, void* ctx) {
    const int k = int(reinterpret_cast<intptr_t>(ctx));
    whenSettled([k, s] { saveNew(k, s); });
}
void onFolderTyped(const std::string& s, void* ctx) {
    Note* n = static_cast<Note*>(ctx);
    setFolder(n->k, n->file, s);
    delete n;
}
void onDeleteYes(void* ctx) {
    Note* n = static_cast<Note*>(ctx);
    deleteIt(n->k, n->file);
    delete n;
}

void openItem(int k, const std::string& file) {
    g_open[k] = file;
    ui::push(g_itemPage[k]);
}

// 1.3.2 (Nate: "a seperate button to save it as an outfit in the players wardrobe"). Writing into an empty slot didn't
// show in game (Nate: slot 2 stayed empty): the wardrobe lists only outfits the game named, at its own save screen. So
// the save goes over a saved outfit the player made in the game and has on now: it keeps that outfit's name and place.
// g_slotKind / g_slotFile: the saved outfit to put on first (-1: what the character wears now).
int g_slotPage = -1, g_slotKind = -1;
uint32_t g_slotHash = 0;
std::string g_slotFile;
void onSlotYes(void*) {
    const int k = g_slotKind;
    const std::string file = g_slotFile;
    const uint32_t slot = g_slotHash;  // read before the outfit goes on: putting it on changes what the game thinks is worn
    if (!slot) return util::notify("Put on one of your saved outfits at a safehouse wardrobe first.");
    if (k >= 0)
        if (const Entry* x = byFile(k, file)) putOn(k, *x);  // its own jobs, ahead of the save below
    jobs::post("Saving to the game's wardrobe", [slot] {
        for (int i = 0; i < 20; ++i) WAIT(50);  // let the outfit's last pieces settle
        std::string why;
        if (wardrobe::saveIntoSlot(game::me(), slot, &why))
            util::toast("Saved over that saved outfit in the game's wardrobe. It keeps its name; open Saved Outfits at a safehouse wardrobe to wear it.");
        else util::notify("Couldn't save it in the game's wardrobe: %s.", why.c_str());
    });
}
// 1.3.2 (Nate: "theres no option to add it as a saved outfit to my wardrobe"): a new one, in the first free slot.
void onNewYes(void*) {
    const int k = g_slotKind;
    const std::string file = g_slotFile;
    if (k >= 0)
        if (const Entry* x = byFile(k, file)) putOn(k, *x);
    jobs::post("Saving to the game's wardrobe", [] {
        for (int i = 0; i < 20; ++i) WAIT(50);
        std::string why;
        const int n = wardrobe::saveAsNewOutfit(game::me(), &why);
        if (n >= 0) util::toast("Saved in the game's wardrobe as a new outfit (Outfit%s). Open Saved Outfits at a safehouse wardrobe to wear it.",
                                n ? util::fmt(" %d", n).c_str() : "");
        else util::notify("Couldn't save it in the game's wardrobe: %s.", why.c_str());
    });
}
// 1.3.3 (Jamie Cross: "out of wardrobe space now but I still have empty slots"): the game's saved-outfit slots as the
// game holds them, and the ones its wardrobe can't show given back. Outfits the wardrobe shows are never touched here.
int g_gameSlotsPage = -1;
std::vector<wardrobe::GameSlot> g_gameSlots;
std::string g_gameSlotsWhy;
bool g_gameSlotsRead = false;
void readGameSlots() {
    jobs::post("Reading the game's saved outfits", [] {
        g_gameSlots = wardrobe::gameSlots(game::me(), &g_gameSlotsWhy);
        g_gameSlotsRead = true;
        ui::refresh();
    });
}
const char* slotState(const wardrobe::GameSlot& g) {
    switch (g.state) {
        case 0: return "Empty";
        case 1: return "Shown";
        case 2: return "Named, no clothes";
        case 3: return "Clothes, no name";
        default: return "In the hidden slot";
    }
}
void clearSlots(std::vector<uint32_t> keys) {
    jobs::post("Giving back saved-outfit slots", [keys] {
        int ok = 0;
        std::string why;
        for (uint32_t k : keys)
            if (wardrobe::clearGameSlot(game::me(), k, &why)) ++ok;
        if (ok == int(keys.size())) util::toast("%d %s given back. Save as a New Outfit can use %s now.", ok, ok == 1 ? "slot" : "slots", ok == 1 ? "it" : "them");
        else util::notify("%d of %zu slots given back (%s).", ok, keys.size(), why.c_str());
        g_gameSlots = wardrobe::gameSlots(game::me(), &g_gameSlotsWhy);
        ui::refresh();
    });
}
void onClearOneYes(void* p) {
    const uint32_t key = uint32_t(reinterpret_cast<uintptr_t>(p));
    clearSlots({key});
}
void onClearAllYes(void*) {
    std::vector<uint32_t> keys;
    for (const auto& g : g_gameSlots)
        if (g.state >= 2 && !g.worn) keys.push_back(g.key);
    if (!keys.empty()) clearSlots(keys);
}
void gameSlotsPage(ui::Menu& m) {
    if (!g_gameSlotsRead) {
        m.info("Reading", "The game's saved outfits are being read.");
        return;
    }
    if (g_gameSlots.empty()) {
        m.info("Couldn't read them", g_gameSlotsWhy.empty() ? "Try again in a moment." : [] { std::string t = g_gameSlotsWhy; if (!t.empty() && t[0] >= 'a' && t[0] <= 'z') t[0] = char(t[0] - 32); return t; }() + ".");
        if (kits::usable())  // 1.3.8: a read again can't help when the game's code isn't one this menu knows
            m.action("Read Again", "Reads the game's saved outfits again.", [] { g_gameSlotsRead = false; readGameSlots(); ui::refresh(); });
        return;
    }
    int hidden = 0, used = 0;
    for (const auto& g : g_gameSlots) hidden += g.state >= 2 && !g.worn, used += g.state != 0;
    m.info("Saved Outfit Slots", "The game keeps eleven and its wardrobe lists ten. A slot with a name but no clothes, clothes but no name, "
           "or anything in the hidden slot takes room the wardrobe can't show.", [used] { return util::fmt("%d of 11 used", used); });
    if (hidden)
        m.action(util::fmt("Give Back %d %s Not Shown", hidden, hidden == 1 ? "Slot" : "Slots"), "Empties every slot the wardrobe can't "
                 "show, so new outfits can go there. Outfits the wardrobe shows and the one you wear stay as they are.", [hidden] {
            omui::confirm(util::fmt("Empty %d saved-outfit %s the game's wardrobe can't show? Outfits it shows stay.", hidden,
                                    hidden == 1 ? "slot" : "slots"), "Give Back", onClearAllYes, nullptr);
        });
    for (const auto& g : g_gameSlots) {
        std::string label = g.hidden ? "Slot 6 (hidden)" : util::fmt("Slot %d", g.n);
        std::string desc = std::string(slotState(g)) + (g.pieces ? util::fmt(", %d pieces", g.pieces) : std::string()) +
                           (g.ours ? ", saved by this menu" : "") + (g.worn ? ", worn now" : "") + ".";
        if (g.state >= 2 && !g.worn) {
            m.action(label, desc + " The wardrobe can't show it. Select to empty it.", [key = g.key, n = g.n] {
                omui::confirm(util::fmt("Empty saved-outfit slot %d? The wardrobe can't show what's in it.", n), "Empty", onClearOneYes,
                              reinterpret_cast<void*>(uintptr_t(key)));
            }).val([st = slotState(g)] { return std::string(st); });
        } else {
            m.info(label, desc, [st = slotState(g)] { return std::string(st); });
        }
    }
}
void slotPage(ui::Menu& m) {
    m.title = "Save to the Game's Wardrobe";
    g_slotHash = wardrobe::wornSavedSlot(game::me());
    m.action("Save as a New Outfit", "Adds it to the character's saved outfits in the game, in the first free one of the ten, named "
             "Outfit the way the game names its own. It's there at every safehouse wardrobe and stays in your save.", [] {
        omui::confirm("Add it to the game's wardrobe as a new saved outfit?", "Save", onNewYes, nullptr);
    }).markNew("1.3.2");
    if (g_slotHash)
        m.action("Replace the Saved Outfit I'm Wearing", "Saves it over the game-saved outfit the character has on now: its clothes are "
                 "replaced, its name stays.", [] {
            omui::confirm("Replace the game-saved outfit the character has on now? Its clothes are replaced; its name stays.", "Replace",
                          onSlotYes, nullptr);
        });
    m.link("Wardrobe Slots", g_gameSlotsPage, "Which of the game's saved-outfit slots are taken, and the ones its wardrobe can't show "
           "given back (after an outfit the game dropped).", [] { g_gameSlotsRead = false; readGameSlots(); }).markNew("1.3.3");
    m.info("Good to Know", "The game holds ten saved outfits for each character. Only the character's own clothes can go in one: "
           "someone else's pieces make the game drop the outfit. Hair and makeup aren't part of a saved outfit in the game.");
}
// One saved item's row: select puts it on, Right opens its options (rename, move to a folder, duplicate, delete).
void entryRow(ui::Menu& m, int k, const Entry& e) {
    const bool o = outfits(k), b = people(k);
    const std::string file = e.file;
    std::string desc = o ? "Select to put it on. Right: rename, move to a folder, copy or delete."
                     : b ? "Select to put on the whole character. Right: rename, move to a folder, copy or delete."
                         : "Select to put on this face and body: your clothes stay on. Right: rename, move to a folder, copy or delete.";
    if (o && !asText(e.faceOf, e.bodyOf).empty()) desc += " Saved with " + asText(e.faceOf, e.bodyOf) + ".";
    if (!e.who.empty() || e.created)
        desc += util::fmt(" %s%s%s.", e.who.empty() ? "" : (whoName(e.who) + "'s").c_str(), e.who.empty() || !e.created ? "" : ", ",
                          e.created ? ("saved " + dateText(e.created)).c_str() : "");
    if (omui::newMenu()) {  // 2.0.0: one short line (its key hint already says Right opens the options)
        desc = o ? "Select to wear " + e.name + ". Your character stays." : b && k == BOTH && pedSave(k, e) ? util::fmt("Select to be %s. Your own %s is kept.", e.name.c_str(), whoName(e.who).c_str()) : b ? "Select to put on " + e.name + ": face, body, hair and clothes." : "Select to put on " + e.name + ": face and body. Your clothes stay.";
        if (o && !asText(e.faceOf, e.bodyOf).empty()) desc += " Saved with " + asText(e.faceOf, e.bodyOf) + ".";
    }
    m.action(e.name, desc, [k, file] {
         if (const Entry* x = byFile(k, file)) putOn(k, *x);
     })
        .val([who = e.who, pin = e.pinned, file = e.file, o, ped = k == BOTH && pedSave(k, e) == 1] {
            if (o && file == g_armedFile && util::now() < g_armedUntil) return std::string("Select again to put it on");
            const std::string w = who.empty() ? std::string() : ped ? "On " + whoName(who) : whoName(who);
            return pin && !omui::newMenu() ? (w.empty() ? std::string("Pinned") : "Pinned  " + w) : w;
        })
        .right([k, file] { openItem(k, file); }, "Options").written();
    m.items.back().icon = e.pinned ? "pin" : o ? "hanger" : b ? "person" : "body";  // 2.0.0, the new menu: who it's for, or that it's on you
    m.items.back().worn = [k, file] { return on_::is(k, file); };
}
std::string palKey(const Entry& e) { return util::fmt("%s@%lld", e.file.c_str(), e.created); }  // (a save made later can get a deleted one's file name)
void palWear(const Entry& e) { pal::wearOutfit(e.file, e.name, e.who, e.data, pal::withHair(palKey(e))); }
// 2.0.3 (Hanna, 2 Jan 2027: "right on the d pad in my saved outfits should show more options like a check that says include hair. it should be
// ticked by default but an option to turn it off", "the saved outfits in friend category that is"). Kept for each outfit by itself.
void palOutfitPage(ui::Menu& m) {
    const Entry* e = byFile(OUTFITS, g_open[OUTFITS]);
    m.title = e ? e->name : "Outfit", m.asWritten = e;
    if (!e) return void(m.info("It's gone", "Deleted or renamed outside the game."));
    if (wardrobe::headHairOf(e->data).empty()) m.info("No Hair in It", "It was saved without hair, so theirs stays as it is.");
    else {
        g_palHair = pal::withHair(palKey(*e));
        m.toggle("Include Hair", &g_palHair, "On: this outfit's hairstyle and hair color go on them too. Off: they keep their hair.", [key = palKey(*e)] { pal::setWithHair(key, g_palHair); }).noSave();
    }
    m.action("Put It On Them", "Puts it on your friend. How you look doesn't change.", [file = e->file] { if (const Entry* x = byFile(OUTFITS, file)) palWear(*x); })
        .val([who = e->who] { return std::string(pal::wontFit(who)); });
    m.items.back().icon = "hanger";
    m.items.back().worn = [file = e->file] { return pal::wears(file); };
}
// 2.0.0 beta 32: the same row for the friend (friend.cpp): the character comes along, the outfit goes on them.
void friendRow(ui::Menu& m, int k, const Entry& e) {
    const bool o = outfits(k);
    m.action(e.name, o ? "Select to put it on them. How you look doesn't change." : "Select and they come along, as you saved them. One friend at a time.", [k, o, file = e.file] {
         const Entry* x = byFile(k, file);
         if (!x) return;
         if (o) return palWear(*x);
         PedSave s;
         if (!friendSave(x->file, &s)) return util::notify("\"%s\" doesn't say whose face and body it is, so nobody can be made from it. Put it on yourself once and save it again.", x->name.c_str());
         pal::pick(s);
     })
        .val([who = e.who, o] { return std::string(o ? pal::wontFit(who) : ""); }).written();
    if (o) m.right([file = e.file] { g_open[OUTFITS] = file, ui::push(g_palOutfit); }, "Options");
    m.items.back().icon = e.pinned ? "pin" : o ? "hanger" : "person";
    m.items.back().worn = [o, file = e.file] { return o ? pal::wears(file) : pal::isWith(file); };
}
// What page k shows is read again: My Characters also says how many bodies there are.
bool rescanPage(int k) {
    const bool own = rescan(k), bodies = k == BOTH && rescan(BODIES);
    return own || bodies;
}
// beta 23 (Nate: "in my characters it would say like a folder of jasons and folder of peds?"): the characters are in three folders the menu
// has by itself, by whose look they are. One of the player's own folders that's called the same as one of these is this one.
// beta 28 (Nate, 30 Dec: "can you add the jason lucia and peds category like you did on the character panel", "when creating a folder for your
// outfits and characters that folder should be in that category you made it in", "allow people to move it to jason lucia or peds"): SP Outfits
// has the three too, a player's own folder is a page inside the one its saves are in, and any save can be moved to another of the three.
// Where that's kept: the save's "folder", as before, so the app and older builds read the same file. "Beach" is a folder inside the one the
// save sorts itself into; "Peds" and "Peds/Beach" were chosen by hand, and that holds whatever the save says. No file is touched until then.
int sortsItself(int k, const Entry& e) {
    static std::map<std::string, int> known;  // asked for every save, on every page
    const std::string id = util::fmt("%d %016llX %s|%s|%s|", k, (unsigned long long)e.mark, e.who.c_str(), e.faceOf.c_str(), e.bodyOf.c_str()) + e.name;
    if (const auto it = known.find(id); it != known.end()) return it->second;
    const auto look = [&] {
        if (outfits(k) ? !e.faceOf.empty() && !e.bodyOf.empty() : pedSave(k, e) == 1) return 2;  // someone else's face and body, both
        json::Value shape;
        const bool says = outfits(k) ? !e.faceOf.empty() || !e.bodyOf.empty() : json::parse(e.shape, &shape) && (shape.get("face_of") || shape.get("body_of"));
        // from before that was in a save: worn in somebody's look, or called after them ("Valentina Look 1")
        if (!says && (("," + e.data).find(",wear:") != std::string::npos || faces::namedAfterPed(e.name))) return 2;
        if (!e.who.empty()) return e.who == "jason" ? 0 : 1;
        return lowerStr(e.name).find("jason") != std::string::npos ? 0 : 1;
    };
    return known[id] = look();
}
Shelf shelfOf(int k, const Entry& e) {
    const std::string f = lowerStr(e.folder);
    for (int g = 0; g < 3; ++g) {
        const std::string name = lowerStr(kSorted[g]);
        if (f == name) return {g, "", true};
        if (f.rfind(name + "/", 0) == 0) return {g, util::trim(e.folder.substr(name.size() + 1)), true};
    }
    return {sortsItself(k, e), e.folder, false};
}
// 2.0.0 beta 31 (Hanna, 30 Dec, a picture of the switch on Home: "remove this"): the two looks of the one you play are the first row of
// where they belong, My Lucia in Lucia and Lucia's Ped in Peds. AT: which of the three. Whose look that is (-1: none of theirs in there).
int lookIn(int k, int at) {
    const int w = game::lead();
    if (k != BOTH || session::on() || w < 0) return -1;
    return at == (w == 1 ? 0 : 1) ? 0 : at == 2 && !pedLookName(w).empty() ? 1 : -1;
}
void lookIsIn(ui::Menu& m, int look) {
    const int w = game::lead();
    const std::string them = pedLookName(w);
    m.section("Saves by itself");
    m.action(lookName(w, look), look ? util::fmt("Select to be %s, as you left them. Your own %s is kept.", them.c_str(), leadIs(w)) : util::fmt("Select to be your own %s, as you left them.%s", leadIs(w), them.empty() ? "" : " The ped is kept."),
             [w, look] { if (game::lead() == w && lookSlot(w) != look) flipLook(); else util::toast("You have that one on now."); });
    m.items.back().icon = "person";
    m.items.back().worn = [w, look] { return game::lead() == w && lookSlot(w) == look; };
    if (look && omui::newMenu()) m.items.back().sub = them;
    else if (look) m.val([them] { return them; });
}
std::string g_openSub[KINDS];  // the player's own folder that's open, in g_openFolder's one of the three
int g_subPage[KINDS] = {-1, -1, -1, -1, -1};
void row(ui::Menu& m, int k, const Entry& e, bool pal) { pal ? friendRow(m, k, e) : entryRow(m, k, e); }
void folderPage(ui::Menu& m, int k, bool pal = false) {
    rescanPage(k);
    m.title = g_openFolder[k], m.asWritten = !sorts(k);  // Jason, Lucia and Peds are ours
    int n = 0;
    if (!sorts(k)) {
        for (const Entry& e : g_lib[k]) if (e.folder == g_openFolder[k]) entryRow(m, k, e), ++n;
        if (!n) m.info("Empty", "Nothing is in this folder now.");
        return;
    }
    int at = 0;
    while (at < 2 && g_openFolder[k] != kSorted[at]) ++at;
    std::vector<std::pair<std::string, int>> own;  // the folders in here, and how many of here's are in each
    for (const Entry& e : g_lib[k]) {
        const Shelf s = shelfOf(k, e);
        if (s.at != at || s.folder.empty()) continue;
        const auto it = std::find_if(own.begin(), own.end(), [&s](const auto& o) { return o.first == s.folder; });
        if (it == own.end()) own.push_back({s.folder, 1});
        else ++it->second;
    }
    std::sort(own.begin(), own.end(), [](const auto& a, const auto& b) { return lowerStr(a.first) < lowerStr(b.first); });
    const int look = pal ? -1 : lookIn(k, at);
    if (look >= 0) lookIsIn(m, look);
    if (!own.empty()) m.section("Your folders");
    for (const auto& [name, count] : own)
        m.link(name, pal ? g_palSub[k] : g_subPage[k], pal ? util::fmt("A folder: %d saved here.", count) : util::fmt("A folder: %d saved here. Move one in or out with Right > Move to Folder.", count), [k, name = name] { g_openSub[k] = name; })
            .val([count = count] { return util::fmt("%d", count); }).written();
    if (!own.empty() || look >= 0) m.section(own.empty() ? "Saved by you" : "In no folder");
    for (const Entry& e : g_lib[k]) if (const Shelf s = shelfOf(k, e); s.at == at && s.folder.empty()) row(m, k, e, pal), ++n;
    if (!n) m.info("Empty", own.empty() ? "Nothing is in here now." : "Everything in here is in a folder.");
}
void subPage(ui::Menu& m, int k, bool pal = false) {
    rescanPage(k);
    m.title = g_openSub[k], m.asWritten = true;
    int n = 0;
    for (const Entry& e : g_lib[k]) if (const Shelf s = shelfOf(k, e); g_openFolder[k] == kSorted[s.at] && s.folder == g_openSub[k]) row(m, k, e, pal), ++n;
    if (!n) m.info("Empty", "Nothing is in this folder now.");
}
// Once, the first time My Characters opens with bodies saved: where they are now.
void sayBodiesMoved() {
    static bool said = false;
    const int n = int(g_lib[BODIES].size());
    if (said || !n) return;
    said = true;
    const std::wstring path = util::dataDir() + L"moved.ini";
    util::Ini set;
    set.load(path);
    if (set.geti("bodies_page_told", 0)) return;
    set.seti("bodies_page_told", 1);
    set.save(path, "# SolaceVI: what the menu has told you once\n");
    util::log("library: %d saved bodies are on SP Characters > Bodies (their files stay in library\\bodies)", n);
    util::toast("Your %s here in SP Characters, on the Bodies page. Nothing was deleted.", n == 1 ? "saved body is" : util::fmt("%d saved bodies are", n).c_str());
}
void sortedRows(ui::Menu& m, int k, bool pal = false) {  // beta 23: Jason, Lucia and Peds
    const bool o = outfits(k);
    for (int g = 0; g < 3; ++g) {
        const bool look = !pal && lookIn(k, g) >= 0;
        if (g_lib[k].empty() && !look) continue;
        const int n = look + int(std::count_if(g_lib[k].begin(), g_lib[k].end(), [k, g](const Entry& e) { return shelfOf(k, e).at == g; }));
        m.link(kSorted[g], pal ? g_palFolder[k] : g_folderPage[k], o ? g == 2 ? std::string("Outfits you saved on somebody else. Each one says who it goes on.") : util::fmt("Outfits you saved on %s.", kSorted[g])
               : g == 2 ? std::string("Everyone else you saved. Each one says who they go on.") : util::fmt("Every %s you saved.", kSorted[g]), [k, g] { g_openFolder[k] = kSorted[g]; })
            .val([n] { return util::fmt("%d", n); });
        m.items.back().icon = o ? "hanger" : "person";
    }
}
void friendPage(ui::Menu& m, int k) {  // 2.0.0 beta 32: who comes along, or what they wear
    rescanPage(k);
    const bool o = outfits(k);
    if (o && !pal::out().valid()) m.info("Pick Someone First", "An outfit goes on whoever is with you. Pick who comes along in Characters.");
    if (o && pal::out().valid()) {
        m.action("Their Own Clothes", "Back to how they came.", [] { pal::ownClothes(); });
        m.items.back().icon = "undo";
        m.items.back().worn = [] { return pal::wears(""); };
    }
    sortedRows(m, k, true);
    if (g_lib[k].empty()) m.info(o ? "No saved outfits yet" : "No saved characters yet", o ? "Save one in My Looks: it shows up here." : "Turn into someone with Swap, make them how you like, then save them in My Looks. They show up here.");
}
void listPage(ui::Menu& m, int k) {
    rescanPage(k);
    if (k == BOTH) sayBodiesMoved();
    saveOptions(true);
    g_slotKind = -1, g_slotFile.clear();  // from the list: what the character wears now
    const bool o = outfits(k), b = people(k);
    if (k == MP_BOTH && zexmPed()) {
        m.section("Become someone else", "on your own server");
        faces::ownRows(m);
    }
    if (mp(k) && !zexmPed())
        m.info("They Go On in ZexM", o ? "Put these on in ZexM, on a server you host yourself. What you save here in story mode is there too."
                                       : "Put these on in ZexM, on a server you host yourself. Save who you are in story mode here to be them there.");
    if (!mp(k) && zexmPed()) m.info("Saved in Story Mode", o ? "Select one to put it on here too. In ZexM, save in MP Outfits." : b ? "Select one to be them here too, but for their body sliders. In ZexM, save in MP Characters."
                                                                                                                       : "Select one to put it on here too, but for its body sliders.");
    else {
    m.section(o ? "Save what you have on" : b ? "Save who you are now" : "Save only your body", o || b ? "" : "clothes left out");
    m.action(o ? "Save My Outfit" : b ? "Save My Character" : "Save My Body",
             o ? "Everything you're wearing now, exactly: clothes, hair, tattoos and makeup, under the next free name (Jason Outfit 3). It goes on whichever character you have."
             : b ? "Your whole look, as a new character under the next free name (Lucia Look 2). Another outfit for someone here? Put them on, "
                   "change their clothes, then save."
                 : "Your face, body, skin, hair, makeup and tattoos as they are now, under the next free name (Lucia Body 2). Your clothes aren't saved.",
             [k] { whenSettled([k] { saveNew(k, ""); }); });
    m.action("Save As...", "The same, under a name you type (on the keyboard).",
             [k] { omui::askText(outfits(k) ? "Name this outfit" : k == BODIES ? "Name this body" : "Name this character", "",
                                 onNameTyped, reinterpret_cast<void*>(intptr_t(k))); });
    }
    if (k == OUTFITS && !session::ownPed())
        m.link("Save My Outfit to the Game's Wardrobe", g_slotPage, "Saves what the character wears now as one of their own "
               "saved outfits in the game: a new one, or over the game-saved outfit they have on.").markNew("1.3.2");
    if (k != BODIES && !g_lib[k].empty() && session::on()) {  // 1.4.1; 2.0.0 beta 34 (Nate: "remove copy to zexm ... for now"): only in ZexM itself
        m.section(mp(k) ? "Story mode" : "ZexM", "copies: these stay");
        m.action(mp(k) ? "Convert All to SP" : "Convert All to MP", util::fmt("Makes a copy of each one here in %s. The ones that have a copy there are passed by, so you can do it again any time.", listName(otherKind(k))),
                 [k] { convertAll(k); }).markNew("1.4.1");
    }
    const bool saves = mp(k) || !zexmPed();  // 1.4.1
    if (o && saves) m.section("What a save holds");
    if (o && saves)
        m.toggle("Clothes Only", &g_clothesOnly, "Off: an outfit is saved with everything the Wardrobe has on you: clothes, accessories, hair, facial hair, "
                 "makeup, nails and tattoos, exactly as worn. On: only the clothes and accessories.", [] { saveOptions(false); ui::refresh(); }).markNew("1.3.2");
    if (o && saves && g_clothesOnly)
        m.toggle("Save Hair", &g_saveHair, "On: the hairstyle and hair colour you have are saved with the outfit, and "
                 "change with it when you put it on. Off: your hair stays as it is.", [] { saveOptions(false); }).markNew("1.4.0");
    // 1.3.3 (Hanna: "folders we can put them in like Vmenu"): the folders first, then what's in none
    if (k == BOTH) {
        m.section("Only a body", "without the clothes");
        m.link("Bodies", g_page[BODIES], "Save or put on just a face and body: your clothes stay on. The body types you saved before are in here.")
            .val([] { return util::fmt("%zu", g_lib[BODIES].size()); });
        m.link("Walking Styles", walks::page(), "Walk like somebody else in the game. Jason, Lucia and your peds each keep their own.")  // 2.0.0 beta 10
            .val([] { std::string n; walkstyle::picked(&n); return n; });
        m.items.back().icon = "shoe";
    }
    m.section("Folders");
    if (sorts(k)) {
        sortedRows(m, k);
    } else {
        std::vector<std::string> folders;
        for (const Entry& e : g_lib[k])
            if (!e.folder.empty() && std::find(folders.begin(), folders.end(), e.folder) == folders.end()) folders.push_back(e.folder);
        std::sort(folders.begin(), folders.end(), [](const std::string& a, const std::string& b) { return lowerStr(a) < lowerStr(b); });
        for (const std::string& f : folders) {
            int n = 0;
            for (const Entry& e : g_lib[k]) n += e.folder == f ? 1 : 0;
            m.link(f, g_folderPage[k], util::fmt("A folder: %d saved here. Move one in or out with Right > Move to Folder.", n),
                   [k, f] { g_openFolder[k] = f; })
                .val([n] { return util::fmt("%d", n); }).written();
        }
        m.section(o ? "Your outfits" : b ? "Your characters" : "Your bodies", "select one to put it on");
        for (const Entry& e : g_lib[k])
            if (e.folder.empty()) entryRow(m, k, e);
    }
    if (g_lib[k].empty())
        m.info(o ? "No saved outfits yet" : b ? "No saved characters yet" : "No saved bodies yet",
               "Save one with the rows above, or import a share code in the desktop app: it shows up here straight away.");
    if (k == BOTH) m.section("The game's own", "back to how they came");
    if (k == BOTH)  // 1.1.0: each character's own face and body, always there (not a file: it can't be deleted)
        for (const char* who : {"lucia", "jason"}) {
            const std::string w = who, name = whoName(w);
            m.action("Default " + name, util::fmt("%s as the game made them: their own face, body, skin and hair, every Body Shape slider at "
                     "its start, and any look from someone else off. Your clothes stay. Always here, and can't be deleted.", name.c_str()), [w] {
                const int lead = game::lead();
                if (session::story())  // 2.0.0 beta 5
                    return faces::backToLead([w] { if (game::lead() == (w == "jason" ? 1 : 0)) faces::backToDefault(); else util::notify("You're %s. Default %s is %s's own body: play as %s to put it on.", w == "jason" ? "Lucia" : "Jason", whoName(w).c_str(), whoName(w).c_str(), whoName(w).c_str()); });
                if (zexmPed()) {  // 1.4.1: be them there
                    json::Value own = json::Value::object();
                    own.set("face_of", json::Value::string("")), own.set("body_of", json::Value::string(""));
                    return faces::ownFromShape(own, w, whoName(w), {});
                }
                if (lead != (w == "jason" ? 1 : 0))
                    return util::notify("Default %s is %s's own body: play as %s to put it on.", whoName(w).c_str(), whoName(w).c_str(), whoName(w).c_str());
                faces::backToDefault();
            }).val([] { return std::string("Built in"); });
            m.items.back().icon = "person";
        }
}
void itemPage(ui::Menu& m, int k) {
    const Entry* e = byFile(k, g_open[k]);
    if (!e) {
        m.title = outfits(k) ? "Outfit" : k == BODIES ? "Body" : "Character", m.asWritten = false;
        m.info("It's gone", "Deleted or renamed outside the game.");
        return;
    }
    m.title = e->name, m.asWritten = true;
    const std::string file = e->file;
    const bool o = outfits(k), b = people(k);
    const auto keepRow = [&] {
        if (k == BODIES || mp(k) || session::on() || session::story() || wantsPed(k, *e)) return;  // 1.4.1: nothing goes back on by itself in ZexM
        const bool kept = keptOn(k, *e);
        m.action(kept ? "Stop Keeping It On" : "Keep It On", kept
                     ? "It goes back on after sleeping, a load or a respawn now. Select to stop."
                     : "Puts it on, and puts it back on after sleeping, a load or a respawn, never during a mission. For outfits the "
                       "game's own wardrobe can't keep, like story and mission outfits. Putting on anything else ends it.",
                 [k, file] {
                     const Entry* x = byFile(k, file);
                     if (!x) return;
                     const bool now = !keptOn(k, *x);
                     if (now) putOn(k, *x);
                     setKeepOn(k, *x, now);
                     util::toast(now ? "\"%s\" stays on: it goes back on after sleeping, a load or a respawn." : "\"%s\" isn't kept on any more.", x->name.c_str());
                     ui::refresh();
                 }).markNew("1.3.8");
    };
    if (const std::vector<metaped::Worn> gone = notHereOf(k, *e); !gone.empty())  // 2.0.1
        m.info("You Don't Have All Assets", util::fmt("Missing here: %d (%s). They're from a mod you don't have. Everything else goes on, and the save keeps them.", int(gone.size()), missingNames(gone).c_str()));
    m.section("Use it");
    m.action(o ? "Wear" : "Put On",
             o ? "Put this outfit on, every piece exactly as saved." : b ? "Put on this whole character: face, body, hair and clothes."
                                                                       : "Put on this face and body. It was saved without clothes: yours stay on.",
             [k, file] { if (const Entry* x = byFile(k, file)) putOn(k, *x); });
    if (b && (k == BOTH || zexmPed()))  // a new outfit for someone saved: on, dressed, saved again beside this one
        m.action("Put On and Change Clothes", "Puts them on and opens the Wardrobe. Dress them, then use Save My Character: it's kept as a new "
                 "character, and this one stays as it is.", [k, file] {
            const Entry* x = byFile(k, file);
            if (!x) return;
            const bool theirs = x->who.empty() || zexmPed() || wantsPed(k, *x) || x->who == (game::lead() == 1 ? "jason" : game::lead() == 0 ? "lucia" : "");
            putOn(k, *x);  // for the other lead it says who to play as
            if (theirs && wardrobe::menuId() >= 0) ui::push(wardrobe::menuId());
        });
    keepRow();
    if (k != BODIES && session::on())  // 1.4.1
        m.action(mp(k) ? "Convert to SP" : "Convert to MP", o ? (mp(k) ? "Makes a copy in SP Outfits, for story mode. This one stays as it is." : "Makes a copy in MP Outfits, for ZexM. This one stays as it is.")
                 : mp(k) ? "Makes a copy in SP Characters, for story mode: face, body, hair and clothes. This one stays as it is."
                         : "Makes a copy in MP Characters, to be them in ZexM: face, body, hair and clothes. Body sliders only work in story mode. This one stays as it is.",
                 [k, file] { convertOne(k, file); }).markNew("1.4.1");
    if (!mp(k) && zexmPed()) {  // 1.4.1: a story save is only changed in story mode
        m.info("Saved in story mode", "Put it on or convert it to MP here. Change it in story mode.");
        return;
    }
    m.section("Change what it holds");
    m.action(o ? "Replace With What I Have On" : b ? "Replace With My Character Now" : "Replace With My Body Now",
             o ? "Saves what the character wears now under this name, instead of what it held."
             : b ? "Saves your whole look now (face, body, hair and clothes) under this name."
                 : "Saves the face, body, skin and hair you have now under this name, instead of what it held. Not your clothes.",
             [k, file] { whenSettled([k, file] { replaceWithCurrent(k, file); }); });
    if (outfits(k) && wardrobe::isClothesOnly(e->data) && !wardrobe::outfitHasSelf(e->data)) m.info("Clothes Only", wardrobe::outfitHasHair(e->data) ? "Saved without a beard, makeup or tattoos: those stay as they are when it goes on. Its hairstyle and hair colour go on with it."
                                                                                             : "Saved without hair, makeup or tattoos: those stay as they are when it goes on.");
    m.section("Keep your list tidy");
    m.action("Rename...", "A new name for it (typed on the keyboard).", [k, file] {
        const Entry* x = byFile(k, file);
        omui::askText("Rename", x ? x->name : "", onRenameTyped, new Note{k, file});
    });
    m.action(e->pinned ? "Unpin" : "Pin to Top", e->pinned ? "Back into its place in the list (A to Z)."
                                                          : "Keeps it at the top of the list, in game and in the desktop app.",
             [k, file] { togglePin(k, file); });
    if (sorts(k)) {  // beta 28
        g_shelf = shelfOf(k, *e).at;
        m.list("Keep It Under", &g_shelf, {kSorted[0], kSorted[1], kSorted[2]}, "Which of the three it's listed in. Only its place in your list changes, not what it puts on or who it goes on.",
               [k, file] { setShelf(k, file, g_shelf); }).noSave();
    }
    m.action("Move to Folder...", sorts(k) ? "Type a folder's name: a new one is made in the same place (Jason, Lucia or Peds), an old one takes it. Leave it empty to take it out of its folder."
                                           : "Type a folder's name: a new one is made, an old one takes it. Leave it empty to take it out of its folder.", [k, file] {
        const Entry* x = byFile(k, file);
        omui::askText("Folder", x ? ownFolder(k, *x) : "", onFolderTyped, new Note{k, file});
    }).val([k, file] { const Entry* x = byFile(k, file); const std::string f = x ? ownFolder(k, *x) : ""; return f.empty() ? std::string("None") : f; });
    m.action("Duplicate", "A copy under the next free name, to change without losing this one.", [k, file] { duplicate(k, file); });
    m.action("Delete", "Deletes it from the library (the desktop app's too). You're asked first.", [k, file] {
        const Entry* x = byFile(k, file);
        omui::confirm(util::fmt("Delete \"%s\"? This can't be undone.", x ? x->name.c_str() : ""), "Delete", onDeleteYes, new Note{k, file});
    });
    const bool slots = k != BODIES && !mp(k) && !session::ownPed();  // 1.4.1: that's Jason's and Lucia's
    if (slots) m.section("The game's own wardrobe", "at a safehouse");
    if (slots) {
        g_slotKind = k, g_slotFile = file;  // the slot page saves this one (put on first)
        m.link("Save as an Outfit in the Game's Wardrobe", g_slotPage, "Puts it on, then saves it as one of the character's own saved "
               "outfits in the game (a new one, or over the one they have on), so it's at every safehouse wardrobe.").markNew("1.3.2");
    }
    if (slots)  // 1.3.2 (Jamie: "Export to In-Game-Wardrobe")
        m.action("Add Its Pieces to the Game's Wardrobe", "Adds each of its clothes to the character's own wardrobe in the game, so they can be picked "
                 "at a safehouse. Hairstyles and hair colours have no place there. To save it as one outfit, use Save as an Outfit in the Game's Wardrobe.", [k, file] {
            const Entry* x = byFile(k, file);
            if (!x) return;
            if (!x->who.empty() && x->who != (game::lead() == 1 ? "jason" : game::lead() == 0 ? "lucia" : ""))
                return util::notify("\"%s\" is %s's: play as %s to add it to their wardrobe.", x->name.c_str(), whoName(x->who).c_str(), whoName(x->who).c_str());
            const std::string list = x->data, name = x->name;
            jobs::post("Adding to the game's wardrobe", [list, name] {
                int no = 0;
                const int n = wardrobe::addToGameWardrobe(list, &no);
                if (!n && !no) return util::notify("\"%s\" has no pieces from the game's clothing list (they're someone else's), so they can't go in the wardrobe one by one. Save as an Outfit in the Game's Wardrobe keeps them together as one saved outfit.", name.c_str());
                if (no) util::notify("\"%s\": %d pieces are in your wardrobe now; %d can't go in it (not in the game's clothing list).", name.c_str(), n, no);
                else util::toast("\"%s\": all %d pieces are in your wardrobe now.", name.c_str(), n);
            });
        }).markNew("1.3.2");
    m.section("About this save");
    if (!e->who.empty()) m.info("Character", "Who it was saved on.", [who = e->who] { return whoName(who); });
    if (e->created) m.info("Saved", "When it was first saved.", [t = e->created] { return dateText(t); });
    m.info("File", "Its file in the library folder (mods\\SolaceVI\\library).", [f = e->file] { return f; });
}
// 1.1.0: the Wardrobe's own Outfits page is gone (one outfits list). What its slots held (outfits.ini: jason_N, lucia_N,
// jason_original, lucia_original) moves into My Outfits once, as "Jason Outfit Slot 2" and so on; the slots stay in the
// file as they were. Done once (settings.ini slots_moved=1); one already in My Outfits isn't added twice.
void moveSlots() {
    util::Ini set;
    set.load(util::dataDir() + L"settings.ini");
    if (set.geti("slots_moved", 0)) return;
    util::Ini ini;
    int added = 0;
    if (ini.load(util::dataDir() + L"outfits.ini")) {
        rescan(OUTFITS, true);
        for (const auto& kv : ini.kv) {
            const std::string& key = kv.first;
            std::string who;
            if (key.rfind("jason_", 0) == 0) who = "jason";
            else if (key.rfind("lucia_", 0) == 0) who = "lucia";
            else continue;
            const std::string slot = key.substr(6);
            const bool original = slot == "original";
            if (!original && (slot.empty() || slot.find_first_not_of("0123456789") != std::string::npos)) continue;
            const std::string outfit = util::trim(kv.second);
            if (outfit.empty() || outfit.size() > 8000) continue;
            bool have = false;
            for (const Entry& x : g_lib[OUTFITS]) have = have || (x.who == who && x.data == outfit);
            if (have) continue;
            Entry e;
            e.who = who, e.data = outfit, e.created = (long long)time(nullptr);
            const std::string base = whoName(who) + (original ? " Original Outfit" : " Outfit Slot " + slot);
            e.name = base;
            for (int n = 2; nameTaken(OUTFITS, e.name); ++n) e.name = util::fmt("%s (%d)", base.c_str(), n);
            e.file = newFile(OUTFITS, e.name);
            if (writeEntry(OUTFITS, e)) ++added;
        }
    }
    set.seti("slots_moved", 1);
    set.save(util::dataDir() + L"settings.ini", nullptr);
    if (added) util::log("library: %d outfits from the Wardrobe's old Outfits slots moved into SP Outfits", added);
}
}  // namespace

void init() {
    const std::wstring base = util::dataDir() + L"library\\";
    CreateDirectoryW(base.c_str(), nullptr);
    g_dir[OUTFITS] = base + L"outfits\\";
    g_dir[BODIES] = base + L"bodies\\";
    g_dir[BOTH] = base + L"both\\";
    CreateDirectoryW((base + L"mp\\").c_str(), nullptr);  // 1.4.1: ZexM's
    g_dir[MP_OUTFITS] = base + L"mp\\outfits\\";
    g_dir[MP_BOTH] = base + L"mp\\characters\\";
    for (int k = 0; k < KINDS; ++k) {
        CreateDirectoryW(g_dir[k].c_str(), nullptr);
        rescan(k, true);
    }
    lang::setOwnNames([](const std::string& t) {
        for (const auto& lib : g_lib)
            for (const Entry& e : lib) if (e.name == t || e.folder == t) return true;
        return false;
    });
    moveSlots();
    util::log("library: %zu outfits, %zu bodies and %zu characters in %s; for ZexM %zu outfits and %zu characters", g_lib[OUTFITS].size(), g_lib[BODIES].size(),
              g_lib[BOTH].size(), util::toUtf8(base).c_str(), g_lib[MP_OUTFITS].size(), g_lib[MP_BOTH].size());
}

int outfitsPage() { return buildPages(), g_page[OUTFITS]; }
int bothPage() { return buildPages(), g_page[BOTH]; }
int mpOutfitsPage() { return buildPages(), g_page[MP_OUTFITS]; }
int mpBothPage() { return buildPages(), g_page[MP_BOTH]; }
int countMp(bool outfits) { return int(g_lib[outfits ? MP_OUTFITS : MP_BOTH].size()); }
const char* outfitsName() { return zexmPed() ? "MP Outfits" : "SP Outfits"; }
int bodiesPage() { return buildPages(), g_page[BODIES]; }
int count(bool outfits) { return int(g_lib[outfits ? OUTFITS : BODIES].size()); }
int countBoth() { return int(g_lib[BOTH].size()); }
std::vector<std::pair<std::string, std::string>> outfitList() {
    rescan(OUTFITS), rescan(BOTH);
    if (session::on()) rescan(MP_OUTFITS), rescan(MP_BOTH);  // 1.4.1
    std::vector<std::pair<std::string, std::string>> out;
    for (int k : {MP_OUTFITS, MP_BOTH, OUTFITS, BOTH})
        for (const Entry& e : g_lib[k]) if (!mp(k) || session::on()) out.emplace_back(e.name, e.data);
    return out;
}

bool friendSave(const std::string& file, PedSave* out) {
    const Entry* e = file.empty() ? nullptr : (rescan(BOTH), byFile(BOTH, file));
    if (!e) return false;
    json::Value shape;
    const bool person = knowsWho(BOTH, *e, &shape);
    if (!person && !json::parse(e->shape, &shape)) return false;
    if (!faces::friendModel(shape, e->who)) return false;
    *out = {e->file, e->name, e->who, e->data, person ? json::write(shape, false) : e->shape};  // whose face and body it is, when only its clothes list says so
    return true;
}
int friendOutfits() { return buildPages(), g_palPage[OUTFITS]; }
int friendCharacters() { return buildPages(), g_palPage[BOTH]; }

void buildPages() {
    if (g_page[0] >= 0) return;
    static const char* const kTitle[KINDS] = {"SP Outfits", "Bodies", "SP Characters", "MP Outfits", "MP Characters"};  // Bodies opens from SP Characters
    static const char* const kImage[KINDS] = {"my_outfits", "my_bodies", "my_both", "mp_outfits", "mp_both"};
    static const char* const kItem[KINDS] = {"Outfit", "Body", "Character", "MP Outfit", "MP Character"};
    for (int k = 0; k < KINDS; ++k) {
        g_itemPage[k] = ui::create(kItem[k]);
        ui::get(g_itemPage[k]).rebuild = [k](ui::Menu& m) { itemPage(m, k); };
        g_page[k] = ui::create(kTitle[k], kImage[k]);
        ui::get(g_page[k]).rebuild = [k](ui::Menu& m) { listPage(m, k); };
        g_folderPage[k] = ui::create("Folder", "folder");
        ui::get(g_folderPage[k]).rebuild = [k](ui::Menu& m) { folderPage(m, k); };
        g_subPage[k] = ui::create("Folder", "folder");
        ui::get(g_subPage[k]).rebuild = [k](ui::Menu& m) { subPage(m, k); };
        if (!sorts(k)) continue;
        g_palPage[k] = ui::create(kTitle[k], outfits(k) ? "friend_outfits" : "friend_both");
        ui::get(g_palPage[k]).rebuild = [k](ui::Menu& m) { friendPage(m, k); };
        g_palFolder[k] = ui::create("Folder", "folder");
        ui::get(g_palFolder[k]).rebuild = [k](ui::Menu& m) { folderPage(m, k, true); };
        g_palSub[k] = ui::create("Folder", "folder");
        ui::get(g_palSub[k]).rebuild = [k](ui::Menu& m) { subPage(m, k, true); };
    }
    g_palOutfit = ui::create("Outfit", "friend_outfits");
    ui::get(g_palOutfit).remember = false;
    ui::get(g_palOutfit).rebuild = [](ui::Menu& m) { palOutfitPage(m); };
    g_gameSlotsPage = ui::create("Wardrobe Slots", "game_slots");
    ui::get(g_gameSlotsPage).remember = false;
    ui::get(g_gameSlotsPage).rebuild = [](ui::Menu& m) { gameSlotsPage(m); };
    g_slotPage = ui::create("Save to the Game's Wardrobe");
    ui::get(g_slotPage).rebuild = [](ui::Menu& m) { slotPage(m); };
}

// ---- beta 23: two looks each (two_looks.inc) ---------------------------------------------------------------------------------
bool flippingNow() { return g_flip.on; }
int lookSlot(int w) { return twoRead(), slotOf(w); }
void lookBefore(int w) {
    keepBefore(w);
    if (!g_flip.on) g_watch.changed = true, g_watch.base = 0;  // whatever comes of it is a change of yours, kept once it stays
}
// Worker: lead W's face and body were just changed (not by a flip). true: that made it the other look, with an Undo step of its own.
bool lookMoved(int w, bool someoneElse, bool any, bool person) {
    if (w != 0 && w != 1) return false;
    twoRead();
    Two& T = g_two[w];
    const int on = T.on, to = !on && someoneElse ? 1 : on && !any ? 0 : on;
    const std::string called = std::exchange(g_nextName, std::string());
    g_watch.changed = true, g_watch.base = 0;
    if (to == on) {
        if (on && person) T.look[1] = Look{called, "", "", 0}, anotherNow(w), twoWrite();  // somebody new in the ped's place
        else if (on && !called.empty()) T.look[1].name = called;
        return false;
    }
    const Look was = T.look[to];
    T.look[to] = Look{to ? called : "", "", "", 0};
    T.on = to;
    anotherNow(w);
    twoWrite();
    faces::undoSlot(w, to);
    undoTo(w, on, to, was);
    util::log("two looks: %s: %s now", leadIs(w), to ? "somebody else's face and body: that's the ped's look" : "their own face and body: that's their own look");
    if (to) util::toast("Your own %s is kept as it was. Switch back in My Looks, Characters, %s.", leadIs(w), leadIs(w));
    return true;
}
void flipLook() {
    if (!canFlip()) return;
    const int w = game::lead(), to = 1 - lookSlot(w);
    if (to && !g_two[w].look[1].any()) {
        util::toast("%s has no ped yet. Pick someone, then take Everything.", leadIs(w));
        faces::swapFor("all");
        if (ui::isOpen()) ui::push(omui::newMenu() ? faces::swapPage() : faces::fullPage());
        return;
    }
    keepBefore(w);
    json::Value shape;
    if (to && json::parse(g_two[w].look[1].shape, &shape) && faces::pedIncomplete(shape))
        return faces::pedComplete(shape, w, g_two[w].look[1].name, [w](const json::Value& all) {
            json::Value was;
            if (!g_twoFound.empty() && json::parse(g_two[w].look[1].shape, &was) && was.flag("ped_read"))  // read again (beta 25): the one from before is kept
                util::writeFileSoon(util::stateDir() + L"two_looks.beta24.json", g_twoFound);
            Look& l = g_two[w].look[1];
            l.shape = json::write(all, false), l.fileShape = shapeKept(l.marks, l.shape, l.fileShape);
            if (game::lead() == w) goLook(w, 1, nullptr, false);
        });
    goLook(w, to, nullptr, false);
}
void ownLookThen(std::function<void()> then) {
    const int w = game::lead();
    if (lookSlot(w) == 0) { if (then) then(); return; }
    if (!canFlip()) return;
    keepBefore(w);
    goLook(w, 0, nullptr, false, std::move(then));
}
bool pedTurnedBack(int w) { return twoRead(), turnedBack(w); }
std::string pedLookName(int w) { return twoRead(), pedCalled(w); }
void lookRow(ui::Menu& m) {
    const int w = game::lead();
    if (session::on() || w < 0) return;
    const bool ped = lookSlot(w) == 1;
    const std::string them = pedLookName(w), mine = lookName(w, 0), its = lookName(w, 1);
    m.action(ped ? its : mine, ped ? util::fmt("You're %s now. Press to be your own %s again, as you left them.", them.c_str(), leadIs(w))
                             : them.empty() ? util::fmt("Press to pick someone %s can turn into. Your own %s stays as it is.", leadIs(w), leadIs(w))
                                            : util::fmt("Press to be %s. Your own %s stays as it is.", them.c_str(), leadIs(w)),
             [] { flipLook(); })
        .val([ped, them, mine] { return ped ? "Switch to " + mine : them.empty() ? std::string("Add a ped") : "Switch to " + them; })
        .saveAs("Switch Look");
    m.items.back().icon = "swap";
    m.items.back().sub = ped ? them : them.empty() ? "" : "Your own look";
}
#ifdef SVI_TEST
void testForget() { for (int k = 0; k < KINDS; ++k) g_lib[k].clear(), g_seen[k].clear(), g_openFolder[k].clear(), g_openSub[k].clear(), rescan(k, true); }  // the game started again
void testTwo(bool files) { fornow::of(0) = fornow::of(1) = fornow::Marks{}, g_hand = Hand{}, g_two[0] = g_two[1] = Two{}, g_twoRead = false, g_flip = Flip{}, g_twoNext = nullptr, g_nextName.clear(), g_watch = Watch{}, util::muteToasts(false); if (files) DeleteFileW(twoPath().c_str()); }
#endif

// Every frame: while one of our pages is open, the folder is looked at once a second (the app may have imported or
// renamed something), and the page follows.
// ---- 1.2.0: Undo, one step at a time ----------------------------------------------------------------------------------
// Nate: "let players do what they want. and if they fuck up theres the undo button. put the undo button everywhere."
// Each step is one kind of change, undone the way that kind is done, never the whole character dressed again (that
// looped and left Lucia undressed, test build e53f545):
//   a swap (face, body, clone, Reset): the swap before it back (faces::undoSwap), and for a clone the clothes too
//   the clothes: what was on before, back on piece by piece; what's new only comes off once all of it is back
//   the body shape: the sliders before it
// Clothes and the body shape are read once they've stayed the same for a moment after a change, whatever made it (a
// piece tried on, an outfit, a body type, a slider). Up to 30 steps for each of Jason and Lucia.
namespace {
namespace undo_ {
enum Kind { SWAP = 0, CLOTHES = 1, SHAPE = 2, WHO = 3 };  // WHO (2.0.0 beta 5): you became somebody: `also` is the way back
struct Step { int kind = CLOTHES; std::vector<metaped::Worn> clothes, hair; std::string shape; bool withClothes = false, withHair = false, self = false; uint32_t sets[2] = {0, 0};
              bool withLayers = false; std::vector<metaped::Worn> layersOff, layersOn;
              std::function<void()> also; };  // 2.0.0: what else its Undo puts back (undoAlso)  // 1.3.9: Body Layers from before a character went on
// 1.3.9: an outfit that brings its own hair is going on: the hair from before it, for that step
bool g_hairStep = false, g_selfStep = false;
std::vector<metaped::Worn> g_hairWas;
uint32_t g_setsWas[2] = {0, 0};
std::vector<Step> g_stack[5];  // Lucia, Jason, a ped of your own; beta 23: Lucia's ped, Jason's ped (each look has steps of its own)
int cell(int w) { return (w == 0 || w == 1) && slotOf(w) ? w + 3 : w; }
int whose() { return game::lead() >= 0 ? game::lead() : session::story() ? 2 : -1; }
const char* named(int w) { return w == 1 ? "Jason" : w == 0 ? "Lucia" : "your ped"; }
std::vector<metaped::Worn> g_clothes;  // what's on now (the last steady read)
std::string g_shape;
uint64_t g_clothesSig = 0, g_shapeSig = 0, g_sig = 0;
bool g_have = false, g_rebase = false;
bool g_afterLook = false;  // 2.0.0 beta 34: Undo was pressed with a piece on only for a look: once that's off
double g_sigSince = 0, g_next = 0;
Ped g_ped;
int g_lead = -2;
uint64_t mix(uint64_t h, uint64_t v) { h ^= v; h *= 1099511628211ull; return h; }
bool clothesNow(std::vector<metaped::Worn>* out, uint64_t* sig) {
    std::vector<metaped::Worn> on;
    if (!metaped::worn(game::me(), &on, nullptr) || on.empty()) return false;
    out->clear();
    std::vector<uint32_t> items;
    for (const metaped::Worn& x : on)
        if (wardrobe::clothing(x.item, x.cat)) out->push_back(x), items.push_back(x.item);
    std::sort(items.begin(), items.end());
    uint64_t h = 1469598103934665603ull;
    for (uint32_t i : items) h = mix(h, i);
    *sig = h ? h : 1;
    return true;
}
uint64_t shapeSigNow() {  // 2.0.1: all of it: an edit of only the fit or the face was no step, and undoing the next one took it along
    uint64_t h = 1469598103934665603ull;
    for (char c : bodyshape::shapeText()) h = mix(h, uint8_t(c));
    return h ? h : 1;
}
bool shapeNow(std::string* out) {
    json::Value v;
    std::string why;
    if (!bodyshape::serviceGet("", &v, &why)) return false;
    *out = json::write(v, false);
    return true;
}
bool quiet() {  // not now: nothing to read, or something is still changing them
    const Ped me = game::me();
    if (whose() < 0 || !game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)) return true;
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return true;
    if (game::lead() >= 0 && outside::waiting(game::lead())) return g_rebase = true;  // 1.3.9: another mod is changing them, and what you picked goes back on after: no steps of yours
    return jobs::busy() || omui::workingShown() || wearlook::applying();  // (busy too while a piece is on only for a look)
}
Step g_layersWas;  // 1.3.9: goes with the first step the character going on makes
double g_layersUntil = 0;
double g_fitUntil = 0;  // 2.0.1: an outfit with a clothes fit of its own is going on: that's part of its step
std::function<void()> g_also;
void push(int w, Step st) {
    st.also = std::move(g_also), g_also = nullptr;
    if (g_layersWas.withLayers && util::now() < g_layersUntil)
        st.withLayers = true, st.layersOff = g_layersWas.layersOff, st.layersOn = g_layersWas.layersOn;
    g_layersWas = Step{};
    g_stack[cell(w)].push_back(std::move(st));
    if (g_stack[cell(w)].size() > 30) g_stack[cell(w)].erase(g_stack[cell(w)].begin());
}
void tick(double now) {
    if (now < g_next) return;
    g_next = now + 0.75;
    const Ped me = game::me();
    const int w = whose();
    if (game::lead() >= 0) g_stack[2].clear();  // you're one of them again: what you did as somebody else stays with that one
    if (flipping()) { g_have = false, g_hairStep = false, g_layersWas = Step{}; return; }  // beta 23: the other look goes on
    if (!(me == g_ped) || cell(w) != g_lead) {  // a load, the other lead or the other look: no step across it
        g_ped = me, g_lead = cell(w);
        g_have = false, g_sig = 0, g_hairStep = false;
    }
    if (quiet()) { g_sigSince = now; return; }
    std::vector<metaped::Worn> clothes;
    uint64_t cs = 0;
    if (!clothesNow(&clothes, &cs)) return;
    const uint64_t ss = shapeSigNow(), sig = mix(cs, ss);
    if (sig != g_sig) { g_sig = sig, g_sigSince = now; return; }
    if (now - g_sigSince < 1.5) return;
    if (g_have && !g_rebase && !g_hairStep && cs == g_clothesSig && ss == g_shapeSig) {
        if (!g_layersWas.withLayers || now >= g_layersUntil) return;
        std::vector<metaped::Worn> off, on;  // a character that changed nothing but the Body Layers
        wardrobe::layersNow(me, &off, &on);
        auto items = [](const std::vector<metaped::Worn>& v) { std::vector<uint32_t> i; for (const metaped::Worn& x : v) i.push_back(x.item); std::sort(i.begin(), i.end()); return i; };
        if (items(off) == items(g_layersWas.layersOff)) { g_layersWas = Step{}; return; }
        Step st;
        st.kind = CLOTHES, st.clothes = g_clothes;
        push(w, st);
        util::log("undo: Body Layers changed: step %zu for %s", g_stack[cell(w)].size(), named(w));
        return;
    }
    std::string shape = g_shape;
    if ((!g_have || g_rebase || ss != g_shapeSig) && !shapeNow(&shape)) return;
    if (g_have && !g_rebase) {
        const bool fit = now < g_fitUntil && ss != g_shapeSig && (cs != g_clothesSig || g_hairStep);
        g_fitUntil = 0;
        if (cs != g_clothesSig || g_hairStep) {
            Step st;
            st.kind = CLOTHES, st.clothes = g_clothes;
            if (g_hairStep) st.withHair = true, st.self = g_selfStep, st.hair = g_hairWas, st.sets[0] = g_setsWas[0], st.sets[1] = g_setsWas[1];
            if (fit) st.shape = g_shape;
            push(w, st);
            util::log("undo: clothes changed: step %zu for %s", g_stack[cell(w)].size(), named(w));
        }
        if (!fit && ss != g_shapeSig && !g_shape.empty()) {
            Step st;
            st.kind = SHAPE, st.shape = g_shape;
            push(w, st);
            util::log("undo: body shape changed: step %zu for %s", g_stack[cell(w)].size(), named(w));
        }
    }
    g_clothes = clothes, g_clothesSig = cs, g_shape = shape, g_shapeSig = ss, g_have = true, g_rebase = false, g_hairStep = false;
}
}  // namespace undo_
}  // namespace

void undoHair(bool self) {
    using namespace undo_;
    std::vector<metaped::Worn> on;
    const int w = whose();
    if (w < 0 || !g_have || g_hairStep || !metaped::worn(game::me(), &on, nullptr)) return;
    g_hairWas.clear();
    for (metaped::Worn x : on)
        if (wardrobe::headHair(x.item, x.cat) || wardrobe::hairColourPiece(x) ||
            (self && (wardrobe::selfPiece(x.item, x.cat) || wardrobe::loosePiece(x.item, x.cat))))
            g_hairWas.push_back(x);
    if (w < 2) haircolour::chosen(w, &g_setsWas[0], &g_setsWas[1]);
    g_hairStep = self || !g_hairWas.empty(), g_selfStep = self;
}
void undoFit() { undo_::g_fitUntil = util::now() + 60.0; }
void undoAlso(std::function<void()> worker) { undo_::g_also = std::move(worker); }
void undoLayers() {
    using namespace undo_;
    g_layersWas = Step{};
    wardrobe::layersNow(game::me(), &g_layersWas.layersOff, &g_layersWas.layersOn);
    g_layersWas.withLayers = true, g_layersUntil = util::now() + 60.0;
}
void noteSwap(int w, bool withClothes, const std::vector<metaped::Worn>& hair) {
    using namespace undo_;
    if (w != 0 && w != 1) return;
    Step st;
    st.kind = SWAP, st.clothes = g_clothes, st.withClothes = withClothes && g_have, st.hair = hair;
    push(w, st);
    g_rebase = true;  // what the swap changed (a body's sliders, a clone's clothes) is part of this step
    util::log("undo: a swap: step %zu for %s", g_stack[cell(w)].size(), named(w));
}
void notePed(std::function<void()> back) {
    using namespace undo_;
    Step st;
    st.kind = WHO;
    g_also = std::move(back);
    push(2, st);
    g_rebase = true;
    util::log("undo: you became somebody else: step %zu", g_stack[2].size());
}
void noteLook(std::function<void()> back) {  // beta 23: a look of theirs moved to its own place (two_looks.inc)
    using namespace undo_;
    const int w = whose();
    if (w != 0 && w != 1) return;
    Step st;
    st.kind = WHO;
    g_also = std::move(back), g_layersWas = Step{}, g_hairStep = false;
    push(w, st);
    g_rebase = true;
    util::log("undo: from one look to the other: step %zu for %s", g_stack[cell(w)].size(), named(w));
}
size_t undoSteps() {
    const int w = undo_::whose();
    return w < 0 ? 0 : undo_::g_stack[undo_::cell(w)].size();
}
void undoLast() {
    using namespace undo_;
    const int w = whose();
    if (w < 0) return util::toast("Undo works as Jason or Lucia.");
    if (g_stack[cell(w)].empty()) return util::toast("Nothing to undo yet.");
    if (wardrobe::previewing()) return g_afterLook = true, wardrobe::previewStop();  // what's on for a look comes off first
    if (jobs::busy() || omui::workingShown()) return util::toast("Still changing: press Undo again in a moment.");
    const Step st = g_stack[cell(w)].back();
    g_stack[cell(w)].pop_back();
    g_rebase = true;  // where it ends is the current state, not a new step
    util::log("undo: back one step for %s (%s, %zu left)", named(w),
              st.kind == WHO ? "who you are" : st.kind == SWAP ? "a swap" : st.kind == CLOTHES ? "clothes" : "body shape", g_stack[cell(w)].size());
    if (st.kind == WHO) return st.also();
    struct Layers {  // after the rest of the step
        const Step& st;
        ~Layers() {
            if (st.also) jobs::post("Undo", st.also);
            if (st.withLayers) jobs::post("Undo", [off = st.layersOff, on = st.layersOn] {
                std::vector<metaped::Worn> back, now, was;  // only the ones the character took off: another person's aren't brought along
                wardrobe::layersNow(game::me(), &was, &now);
                for (const metaped::Worn& x : on)
                    if (std::any_of(was.begin(), was.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) back.push_back(x);
                wardrobe::layersAs(game::me(), off, back, "Undo");
            });
        }
    } layers{st};
    if (st.kind == SWAP) return faces::undoSwap(st.withClothes ? st.clothes : std::vector<metaped::Worn>{}, st.hair);
    if (st.kind == SHAPE) {
        json::Value v;
        std::string why;
        if (!json::parse(st.shape, &v) || !bodyshape::serviceSet("", v, &why)) return util::toast("Couldn't put the body shape back.");
        return util::toast("Undone: the body shape before.");
    }
    const std::vector<metaped::Worn> was = st.clothes;
    if (json::Value v; !st.shape.empty() && json::parse(st.shape, &v))
        if (const json::Value* fit = v.get("fit")) bodyshape::setClothesFit(*fit);
    jobs::post("Undo", [was, all = st.hair, withHair = st.withHair, self = st.self, set = st.sets[0], facial = st.sets[1], w] {
        const Ped me = game::me();
        if (!game::exists(me)) return;
        const std::vector<uint32_t> hairWas = wardrobe::hairWorn(me);
        const int left = wardrobe::clothesBack(me, was);
        if (withHair && whose() == w) {  // 1.3.9: the hair, tattoos, makeup... the outfit changed
            std::vector<metaped::Worn> hair, selves;
            for (const metaped::Worn& x : all) (wardrobe::headHair(x.item, x.cat) || wardrobe::hairColourPiece(x) ? hair : selves).push_back(x);
            if (self) faces::giveSelf(me, selves, "Undo");
            faces::giveHair(me, hair, "Undo");
            if (w < 2) haircolour::choosePair(w, set, facial, "Undo");
            else if (!session::on() && hairWas != wardrobe::hairWorn(me)) wardrobe::builtWhole(me, "Undo");  // 2.0.0 beta 11: drawn as it was
        }
        if (left > 0) util::toast("Undone, except %d piece%s that didn't go back on.", left, left == 1 ? "" : "s");
        else util::toast("Undone: the clothes before.");
    });
}

// ---- 2.0.0: which saved ones are on you now (the ticks and "On you" in My Looks) ------------------------------------------------
// Only what can be read off the character is said. An outfit is on when the clothes on you are its clothes, no piece more or less,
// and its hair, makeup and tattoos are there when it has them. A character or body is on while your face, body, hair, makeup
// and tattoos are as they were when it had gone on (or was saved): how that looked is kept in on_you.ini, since a save can't
// be compared with a body directly. A character with other clothes on is still that character.
namespace {
namespace on_ {
uint64_t mix(uint64_t h, uint64_t v) { h ^= v; h *= 1099511628211ull; return h; }
uint64_t of(const std::string& t) { uint64_t h = 1469598103934665603ull; for (char c : t) h = mix(h, uint8_t(c)); return h ? h : 1; }
uint64_t of(std::vector<uint32_t> v) { std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); uint64_t h = 1469598103934665603ull; for (uint32_t i : v) h = mix(h, i); return h ? h : 1; }
struct Seen { uint64_t clothes = 0, self = 0, look = 0; std::vector<uint32_t> items; bool any = false; };  // what's on: its clothes, the hair and makeup and such, and those with the face and body
struct Kept { uint64_t data = 0, clothes = 0, self = 0, look = 0; };
std::map<std::string, Kept> g_kept;  // "k:file": how it looked once it was on
bool g_read = false;
Seen g_now, g_last;
int g_lead = -1;
double g_at = -10, g_since = 0, g_asked = -10;
std::string g_on[KINDS];  // the file of the one that's on
std::string g_from;       // no saved outfit: the character these clothes are from
std::string g_lately[KINDS];
struct Pending { int k = -1, lead = -1; std::string file; double at = 0; } g_pending;
std::string token(int k, const std::string& file) { return util::fmt("%d:", k) + file; }
std::wstring path() { return util::dataDir() + L"on_you.ini"; }
void read() {
    if (g_read) return;
    g_read = true;
    util::Ini f;
    if (!f.load(path())) return;
    for (const auto& kv : f.kv) {
        const std::vector<std::string> v = util::split(kv.second, ' ');
        if (v.size() == 4) g_kept[kv.first] = {strtoull(v[0].c_str(), nullptr, 16), strtoull(v[1].c_str(), nullptr, 16), strtoull(v[2].c_str(), nullptr, 16), strtoull(v[3].c_str(), nullptr, 16)};
    }
}
void write() {
    util::Ini f;
    for (const auto& x : g_kept) {
        const int k = atoi(x.first.c_str());
        if (k < 0 || k >= KINDS || !byFile(k, x.first.substr(2))) continue;  // deleted since
        f.set(x.first, util::fmt("%llx %llx %llx %llx", (unsigned long long)x.second.data, (unsigned long long)x.second.clothes, (unsigned long long)x.second.self, (unsigned long long)x.second.look));
    }
    f.save(path(), "# SolaceVI: how a saved one looked once it was on (for the ticks in My Looks). Can be deleted any time.\n");
}
bool look(Seen* out) {
    std::vector<metaped::Worn> on;
    *out = Seen{};
    if (!metaped::worn(game::me(), &on, nullptr) || on.empty()) return false;
    std::vector<uint32_t> self;
    std::vector<uint32_t> clothes;
    for (const metaped::Worn& x : on) {
        out->items.push_back(x.item);
        if (wardrobe::clothing(x.item, x.cat)) clothes.push_back(x.item);
        else if (wardrobe::headHair(x.item, x.cat) || wardrobe::selfPiece(x.item, x.cat)) self.push_back(x.item);
    }
    std::string face, body;
    faces::swapIds(&face, &body);
    out->any = !clothes.empty();
    out->clothes = of(clothes), out->self = of(self), out->look = mix(mix(of(self), of(bodyshape::bodyText("", false))), of(face + "|" + body));
    return true;
}
// What a saved outfit list has: its clothes, and what else has to be on. false: a list with pieces that can't be read
struct List { uint64_t data = 0, clothes = 0; std::vector<uint32_t> also; bool ok = false; };
const List& listOf(int k, const Entry& e) {
    static std::map<std::string, List> all;
    List& l = all[token(k, e.file)];
    if (l.data == e.mark) return l;
    l = List{};
    l.data = e.mark, l.ok = true;
    std::vector<uint32_t> clothes;
    for (const std::string& raw : util::split(e.data, ',')) {
        const std::string t = util::trim(raw);
        auto starts = [&t](const char* w) { return t.rfind(w, 0) == 0; };
        if (t.empty() || starts("only:") || starts("hairset:") || starts("hairdrawn:") || starts("picked:") || t == "self:worn") continue;
        if (starts("wear:")) { l.ok = false; continue; }  // someone's whole look
        const size_t from = t[0] == '=' ? 1 : starts("hair:") || starts("self:") || starts("live:") ? 5 : starts("under:") ? 6 : 0;
        const std::vector<std::string> f = util::split(t.substr(from), ':');
        const uint32_t item = uint32_t(strtoul(f[0].c_str(), nullptr, 16)), cat = f.size() < 2 ? 0 : uint32_t(strtoul(f[1].c_str(), nullptr, 16));
        if (!item) { l.ok = false; continue; }
        if (wardrobe::clothing(item, cat)) clothes.push_back(item);
        else if (k == OUTFITS && (starts("hair:") || starts("self:"))) l.also.push_back(item);
    }
    l.ok = l.ok && !clothes.empty(), l.clothes = of(clothes);
    return l;
}
bool isOn(int k, const Entry& e) {
    if (g_lead != 2 && !e.who.empty() && e.who != (g_lead == 1 ? "jason" : g_lead == 0 ? "lucia" : "")) return false;
    const auto it = g_kept.find(token(k, e.file));
    const Kept* kept = it != g_kept.end() && it->second.data == e.mark ? &it->second : nullptr;
    if (k != OUTFITS) return kept && kept->look == g_now.look;
    const List& l = listOf(k, e);
    const bool self = !l.also.empty();
    if (kept && kept->clothes == g_now.clothes && (!self || kept->self == g_now.self)) return true;
    return l.ok && l.clothes == g_now.clothes && std::all_of(l.also.begin(), l.also.end(), [](uint32_t i) { return std::find(g_now.items.begin(), g_now.items.end(), i) != g_now.items.end(); });
}
void tick(double now) {
    const bool asked = now - g_asked < 2.0;
    if ((!asked && g_pending.k < 0) || (now - g_at < 0.5 && now >= g_at)) return;
    g_at = now;
    read();
    Seen s;
    const int lead = undo_::whose();
    if (lead < 0 || undo_::quiet() || !look(&s)) { g_since = now; return; }  // still changing: what was said stays until it's done
    if (lead != g_lead || s.clothes != g_last.clothes || s.look != g_last.look) g_since = now;
    g_last = s, g_now = s, g_lead = lead;
    if (g_pending.k >= 0 && (now - g_pending.at > 90 || lead != g_pending.lead)) g_pending.k = -1;
    if (g_pending.k >= 0 && now - g_since >= 1.5 && now - g_pending.at >= 1.5) {  // it has gone on, and nothing has changed since: that's how it looks
        const int k = g_pending.k;
        g_pending.k = -1;
        if (const Entry* e = byFile(k, g_pending.file)) {
            std::vector<metaped::Worn> on;
            metaped::worn(game::me(), &on, nullptr);
            std::string face, body;
            faces::swapIds(&face, &body);
            json::Value shape;
            const bool parsed = k != OUTFITS && json::parse(k == BODIES ? e->data : e->shape, &shape);
            const bool right = k == OUTFITS || k == MP_OUTFITS ? keepMissing(e->data, on, true) == 0 : parsed && shape.s("face_of") == face && shape.s("body_of") == body;
            if (right) g_kept[token(k, e->file)] = {e->mark, s.clothes, s.self, s.look}, g_lately[k] = e->file, write();
            else util::log("library: \"%s\" isn't on as it was saved, so it gets no tick", e->name.c_str());
        }
    }
    for (int k = 0; k < KINDS; ++k) {
        g_on[k].clear();
        for (const Entry& e : g_lib[k])
            if (isOn(k, e) && (g_on[k].empty() || e.file == g_lately[k])) g_on[k] = e.file;  // two the same: the one put on last
    }
    g_from.clear();
    if (g_on[OUTFITS].empty())
        for (const Entry& e : g_lib[BOTH]) {
            const List& l = listOf(BOTH, e);
            if (l.ok && l.clothes == g_now.clothes && (g_from.empty() || e.file == g_on[BOTH])) g_from = e.name;
        }
}
void now(int k, const std::string& file) { if (file.empty()) return; g_pending.k = k, g_pending.lead = faces::realNow() && !session::story() && byFile(k, file) && wantsPed(k, *byFile(k, file)) ? 2 : undo_::whose(), g_pending.file = file, g_pending.at = util::now(); }
bool is(int k, const std::string& file) { g_asked = util::now(); return !file.empty() && g_lead == undo_::whose() && g_on[k] == file; }
}  // namespace on_
}  // namespace
std::vector<std::pair<const char*, std::string>> onYou() {
    using namespace on_;
    g_asked = util::now();
    const int lead = undo_::whose();
    const std::string me = lead == 1 ? "Jason" : lead == 0 ? "Lucia" : session::ownPed() ? faces::ownName() : "";
    if (lead < 0) return {{"person", session::on() ? (me.empty() ? "Your ZexM character" : me) : "Play as Jason or Lucia"}};
    if (lead != g_lead) return {{"hanger", "..."}, {"person", me}};
    const Entry *o = byFile(OUTFITS, g_on[OUTFITS]), *c = byFile(BOTH, g_on[BOTH]), *b = byFile(BODIES, g_on[BODIES]);
    const std::string as = faces::personNow();
    return {{"hanger", o ? o->name : !g_now.any ? "No clothes" : !g_from.empty() ? g_from + "'s clothes" : "Not saved"},
            {"person", c ? c->name : b ? b->name : !as.empty() ? as : me}};
}

// 1.3.8: Keep It On, looked at every second: after a fade (and 5 s once it's gone), outside a mission, the kept outfit goes
// back on when pieces of it are missing.
void keepTick(double now) {
    static double fadeAt = -100, nextLook = 0;
    static bool pending = false;
    if (CAM::IS_SCREEN_FADED_OUT()) { fadeAt = now; pending = true; return; }
    if (!pending || now < nextLook || now - fadeAt < 5.0) return;
    nextLook = now + 1.0;
    keepRead();
    const int l = game::lead();
    if ((l != 0 && l != 1) || g_keepOn[keepCell(l)].empty()) { pending = false; return; }
    if (jobs::busy() || weatherfix::missionNow() == 1) return;  // later (a mission: once it is over)
    const Ped me = game::me();
    std::vector<metaped::Worn> on;
    if (!game::exists(me) || !metaped::worn(me, &on, nullptr) || on.empty()) return;
    pending = false;
    const std::string tok = g_keepOn[keepCell(l)];
    const size_t colon = tok.find(':');
    const int k = colon == std::string::npos ? -1 : atoi(tok.substr(0, colon).c_str());
    const Entry* e = (k == OUTFITS || people(k)) ? byFile(k, tok.substr(colon + 1)) : nullptr;
    if (e && wantsPed(k, *e)) return;  // 2.0.0 beta 5: nobody is turned into somebody else by itself
    if (!e) {
        util::log("library: keep it on: %s's kept outfit is gone from the library: ended", l ? "Jason" : "Lucia");
        g_keepOn[keepCell(l)].clear();
        return keepWrite();
    }
    const int missing = keepMissing(e->data, on);
    if (!missing) return;
    util::log("library: keep it on: \"%s\" put back on %s after a fade (%d pieces were off)", e->name.c_str(), l ? "Jason" : "Lucia", missing);
    g_keepPutting = true;
    putOn(k, *e);
    g_keepPutting = false;
}
void tick(double now) {
    twoTick(now);
    if (undo_::g_afterLook && !jobs::busy()) undo_::g_afterLook = false, undoLast();
    undo_::tick(now);
    if (!session::on()) keepTick(now);  // 1.4.1
    on_::tick(now);
    waitingTick(now);
    if (now - g_scanAt < 1.0) return;
    g_scanAt = now;
    const int cur = ui::currentMenu();
    for (int k = 0; k < KINDS; ++k)
        if (ui::isOpen() && cur >= 0 && (cur == g_page[k] || cur == g_itemPage[k]) && rescanPage(k)) ui::refresh();
}
}  // namespace library
