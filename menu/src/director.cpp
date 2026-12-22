// Outfit & Body Manager - the Director (1.3.2, Jamie Cross: "menus can spawn NPCs but they suck at dressing them, playing
// animations and placing them. If I want Jason and another character to drink at the bar, it's almost impossible to set
// up the scene"). Home > Director: add people to a scene, dress them in any saved outfit or one of their own looks, put
// them exactly where they go (a step at a time, turned, brought in front of you, frozen in place), and play one of the
// game's animation sets on them or on you.
//
// Animations: GTA VI plays its ambient animations through scenarios (a scenario info picks the clips), so the list is
// the game's scenario sets, each labelled from the clips it plays (scenarios_data.inc).
#include "director.h"

#include "faces.h"
#include "library.h"
#include "../engine/src/obm_engine.h"

#include <cmath>

namespace director {
namespace {
struct AnimEntry { uint32_t hash; uint8_t group; const char* name; };
#include "scenarios_data.inc"
const int kAnimCount = int(sizeof(kAnims) / sizeof(kAnims[0]));
const int kGroupCount = int(sizeof(kGroups) / sizeof(kGroups[0]));

struct Actor { Ped ped; uint64_t model = 0; std::string name; bool frozen = false; int look = 0; };
std::vector<Actor> g_cast;
int g_sel = 0;                  // 0 you, 1.. the cast
int g_root = -1, g_people = -1, g_peopleList = -1, g_anims = -1, g_animList = -1, g_outfits = -1;
std::string g_peopleCat, g_search;
int g_animGroup = 0;
bool g_atPosition = false;      // play the animation where they stand (off: the animation may move them into place)
float g_step = 0.25f;

const int kMaxCast = 12;

// 1.3.2 (Nate: "under the who option in director add all"): Who's last two choices are everyone in the scene, and
// everyone and you. Every row then works on each of them.
int everyoneIdx() { return int(g_cast.size()) + 1; }
int everyoneAndMeIdx() { return int(g_cast.size()) + 2; }
bool many() { return g_sel >= everyoneIdx(); }
Ped selected() {
    if (g_sel <= 0 || g_sel > int(g_cast.size())) return game::me();
    return g_cast[size_t(g_sel - 1)].ped;
}
std::string selectedName() {
    if (g_sel == everyoneIdx()) return "Everyone";
    if (g_sel == everyoneAndMeIdx()) return "Everyone and you";
    if (g_sel <= 0 || g_sel > int(g_cast.size())) return "You";
    return g_cast[size_t(g_sel - 1)].name;
}
struct Target { Ped ped; std::string name; int cast; };  // cast: index into g_cast, -1 you
std::vector<Target> targets() {
    std::vector<Target> v;
    if (many()) {
        if (g_sel == everyoneAndMeIdx()) v.push_back({game::me(), "You", -1});
        for (size_t i = 0; i < g_cast.size(); ++i) v.push_back({g_cast[i].ped, g_cast[i].name, int(i)});
    } else if (g_sel <= 0 || g_sel > int(g_cast.size())) v.push_back({game::me(), "You", -1});
    else v.push_back({g_cast[size_t(g_sel - 1)].ped, g_cast[size_t(g_sel - 1)].name, g_sel - 1});
    return v;
}
void prune() {
    for (size_t i = 0; i < g_cast.size();) {
        if (!game::exists(g_cast[i].ped)) g_cast.erase(g_cast.begin() + long(i));
        else ++i;
    }
    if (g_sel > everyoneAndMeIdx()) g_sel = int(g_cast.size());
}
// In front of you: `dist` metres ahead, facing you.
void inFront(float dist, Vector3* pos, float* heading) {
    const Ped me = game::me();
    const Vector3 c = game::coords(me);
    const float h = game::heading(me);  // radians
    // heading 0 faces +Y; positive turns left (counter-clockwise), as GTA's
    pos->x = c.x - std::sin(h) * dist;
    pos->y = c.y + std::cos(h) * dist;
    pos->z = c.z;
    *heading = h + 3.14159265f;
}
void move(float fwd, float side, float up) {
  for (const Target& t : targets()) {
    const Ped p = t.ped;
    if (!game::exists(p)) continue;
    Vector3 c = game::coords(p);
    const float h = game::heading(p);
    c.x += -std::sin(h) * fwd + std::cos(h) * side;
    c.y += std::cos(h) * fwd + std::sin(h) * side;
    c.z += up;
    game::teleport(p, c);
    ENTITY::SET_ENTITY_HEADING(p, h);
  }
}
void turn(float degrees) {
    for (const Target& t : targets())
        if (game::exists(t.ped)) ENTITY::SET_ENTITY_HEADING(t.ped, game::heading(t.ped) + degrees * 3.14159265f / 180.f);
}
void add(uint64_t model, const std::string& name) {
    prune();
    if (int(g_cast.size()) >= kMaxCast) return util::notify("The scene has %d people already. Remove one first.", kMaxCast);
    jobs::post("Adding to the scene", [model, name] {
        Vector3 pos;
        float h = 0;
        inFront(2.0f + 0.6f * float(g_cast.size() % 4), &pos, &h);
        Ped p;
        if (!game::createPed(model, pos, h, &p)) return util::notify("%s couldn't be made here. Try another person or another spot.", name.c_str());
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);  // they stay in the scene: no running off when something happens
        PED::SET_PED_KEEP_TASK(p, TRUE);
        TASK::TASK_STAND_STILL(p, -1);
        g_cast.push_back(Actor{p, model, name});
        g_sel = int(g_cast.size());
        util::toast("%s is in the scene", name.c_str());
        ui::refresh();
    });
}
void removeAll();
void removeSel() {
    prune();
    if (many()) return removeAll();
    if (g_sel <= 0) return util::notify("Pick someone in the scene first (Who: one of them, not You).");
    Actor a = g_cast[size_t(g_sel - 1)];
    game::deleteEntity(a.ped);
    g_cast.erase(g_cast.begin() + long(g_sel - 1));
    g_sel = std::min(g_sel, int(g_cast.size()));
    ui::refresh();
}
void removeAll() {
    for (Actor& a : g_cast) game::deleteEntity(a.ped);
    g_cast.clear();
    g_sel = 0;
    ui::refresh();
}
// A man's or a woman's body (by the model's body), for the animations made for one only. 'm' / 'f', 0 not known.
char sexOf(const Ped& p) {
    const char b = wearlook::bodyOf(game::modelOf(p));
    return b == 'm' || b == 'M' || b == 'b' ? 'm' : b == 'f' || b == 'F' ? 'f' : 0;
}
// 1.3.2 (Nate: "the twerk one played. the other sit ones didnt"): the at-position call's first flag after the duration is
// its "sitting scenario" flag (the same call in RAGE's other games: TASK_START_SCENARIO_AT_POSITION(ped, scenario, x, y, z,
// heading, duration, sittingScenario, teleport, ...)). Off, a seated set looks for a seat where they stand and does
// nothing without one; on, they sit right where they are. Sit and Lying Down sets go that way first.
void startOn(const Ped& p, uint32_t hash, bool atPosition, bool enter, bool seated = false) {
    TASK::CLEAR_PED_TASKS(p, TRUE, FALSE);
    if (atPosition)
        TASK::TASK_START_SCENARIO_AT_POSITION(p, hash, game::coords(p), game::heading(p), -1, seated ? TRUE : FALSE, TRUE, 0, -1.0f, FALSE);
    else
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, hash, -1, enter ? TRUE : FALSE, 0, -1.0f, FALSE);
}
bool playing(const Ped& p, uint32_t hash) {
    return PED::IS_PED_USING_SCENARIO_HASH(p, hash) || TASK::IS_PED_ACTIVE_IN_SCENARIO(p, FALSE) || PED::IS_PED_USING_ANY_SCENARIO(p, FALSE);
}
// 1.3.2 (Nate: "some animations dont work"): each animation is checked a moment after it starts; one that didn't start is
// tried the other way (where they stand / in place, then with no walk-in), and when nothing works you're told why it
// likely didn't (made for the other body, or it needs a seat, a wall or a prop where they stand), and the log says so.
void playOn(const Ped p, const std::string& who, uint32_t hash, const std::string& name, bool quiet, bool seated);
void play(uint32_t hash, const std::string& name, int group) {
    const bool seated = group == 1 || group == 3;  // Sit, Lying Down
    for (const Target& t : targets()) playOn(t.ped, t.name, hash, name, many(), seated);
}
void playOn(const Ped p, const std::string& who, uint32_t hash, const std::string& name, bool quiet, bool seated) {
    if (!game::exists(p)) return;
    const char sex = sexOf(p);
    const bool onlyF = name.find("(Female)") != std::string::npos, onlyM = name.find("(Male)") != std::string::npos;
    if ((onlyF && sex == 'm') || (onlyM && sex == 'f')) {
        util::log("director: %s (%08X) is made for a %s's body; %s has a %s's", name.c_str(), hash, onlyF ? "woman" : "man",
                  who.c_str(), sex == 'm' ? "man" : "woman");
        if (quiet) return;  // with everyone: the ones it's made for play it
        return util::notify("%s is only made for a %s. Pick one marked %s.", name.c_str(), onlyF ? "woman" : "man", sex == 'm' ? "(Male)" : "(Female)");
    }
    jobs::post("Starting an animation", [p, hash, name, who, seated] {
        // {at position, walk in, sit where they are}; a seated set first sits where they stand
        const bool plain[4][3] = {{g_atPosition, true, false}, {!g_atPosition, true, false}, {false, false, false}, {true, true, true}};
        const bool sit[4][3] = {{true, true, true}, {true, false, true}, {g_atPosition, true, false}, {false, false, false}};
        const auto& tries = seated ? sit : plain;
        const int count = seated ? 4 : 3;
        for (int t = 0; t < count; ++t) {
            if (!game::exists(p)) return;
            startOn(p, hash, tries[t][0], tries[t][1], tries[t][2]);
            for (int i = 0; i < 30 && !playing(p, hash); ++i) WAIT(50);
            if (playing(p, hash)) {
                util::log("director: %s plays %s (%08X), try %d (%s%s%s)", who.c_str(), name.c_str(), hash, t + 1,
                          tries[t][0] ? "where they stand" : "in place", tries[t][1] ? "" : ", no walk-in", tries[t][2] ? ", seated" : "");
                return util::toast("%s: %s", who.c_str(), name.c_str());
            }
        }
        const bool loaded = STREAMING::_HAS_SCENARIO_TYPE_LOADED(hash, FALSE) != FALSE;
        util::log("director: %s didn't start on %s (%08X) after every try; its files %s", name.c_str(), who.c_str(), hash,
                  loaded ? "are loaded (it most likely needs a seat, a wall, a counter or a prop right where they are)" : "aren't loaded");
        util::notify("%s didn't start on %s. It most likely needs something where they stand (a seat, a wall, a bar or a prop): "
                     "move them next to one and try again.", name.c_str(), who.c_str());
        if (p != game::me()) TASK::TASK_STAND_STILL(p, -1);
    });
}
void stopAnim() {
    for (const Target& t : targets()) {
        if (!game::exists(t.ped)) continue;
        TASK::CLEAR_PED_TASKS(t.ped, TRUE, FALSE);
        if (t.ped != game::me()) TASK::TASK_STAND_STILL(t.ped, -1);
    }
}

void rootPage(ui::Menu& m) {
    prune();
    std::vector<std::string> who = {"You"};
    for (const Actor& a : g_cast) who.push_back(a.name);
    who.push_back("Everyone in the Scene");
    who.push_back("Everyone and Me");
    m.info("Scene", "The people you added. Each stays where you put them until you remove them or leave the area.",
           [] { return util::fmt("%zu", g_cast.size()); });
    m.link("Add a Person", g_people, "Anyone in the game: pick a group, then a person. They appear in front of you, facing you.");
    m.list("Who", &g_sel, who, "Who the rows below work on: you, someone in the scene, everyone in the scene, or everyone and you.").noSave();
    m.items.back().rawOpts = true;
    m.link("Animation", g_anims, "Play one of the game's animations on them: sit, lean, drink, smoke, dance, work, talk on the phone...");
    m.action("Stop Animation", "They stop and stand.", [] { stopAnim(); });
    m.toggle("Play Where They Stand", &g_atPosition, "On: the animation plays exactly where they are. Off: the game may walk them a "
             "step to fit it (to sit on a stool, lean on the bar).");
    m.real("Step", &g_step, 0.05f, 2.0f, 0.05f, "%.2f m", "How far each Move row moves them.").noSave();
    m.action("Move Forward", "One step the way they face.", [] { move(g_step, 0, 0); });
    m.action("Move Back", "One step back.", [] { move(-g_step, 0, 0); });
    m.action("Move Left", "One step to their left.", [] { move(0, -g_step, 0); });
    m.action("Move Right", "One step to their right.", [] { move(0, g_step, 0); });
    m.action("Move Up", "Up a step (onto a stool, a step, a bar top).", [] { move(0, 0, g_step); });
    m.action("Move Down", "Down a step.", [] { move(0, 0, -g_step); });
    m.action("Turn Left", "15 degrees to the left.", [] { turn(15.f); });
    m.action("Turn Right", "15 degrees to the right.", [] { turn(-15.f); });
    m.action("Bring In Front of Me", "Puts them two metres in front of you, facing you (with everyone: side by side).", [] {
        const Ped me = game::me();
        int n = 0;
        for (const Target& t : targets()) {
            if (!game::exists(t.ped) || t.ped == me) continue;
            Vector3 pos;
            float h = 0;
            inFront(2.0f, &pos, &h);
            const float side = 0.8f * float((n + 1) / 2) * (n % 2 ? 1.f : -1.f);  // 0, right, left, further right...
            pos.x += std::cos(h) * side, pos.y += std::sin(h) * side;
            game::teleport(t.ped, pos);
            ENTITY::SET_ENTITY_HEADING(t.ped, h);
            ++n;
        }
    });
    m.action("Face Me", "Turns them toward you.", [] {
        const Ped me = game::me();
        for (const Target& t : targets()) {
            if (!game::exists(t.ped) || t.ped == me) continue;
            const Vector3 a = game::coords(t.ped), b = game::coords(me);
            ENTITY::SET_ENTITY_HEADING(t.ped, std::atan2(-(b.x - a.x), b.y - a.y));
        }
    });
    m.action("Face Where I Face", "Turns them the way you're facing.", [] {
        for (const Target& t : targets())
            if (game::exists(t.ped)) ENTITY::SET_ENTITY_HEADING(t.ped, game::heading(game::me()));
    });
    m.action("Hold Still / Let Go", "Freezes them exactly where they are (again to let them move).", [] {
        if (g_sel <= 0) return util::notify("You can't be frozen: pick someone in the scene.");
        for (const Target& t : targets()) {
            if (t.cast < 0 || !game::exists(t.ped)) continue;
            Actor& a = g_cast[size_t(t.cast)];
            a.frozen = !a.frozen;
            ENTITY::FREEZE_ENTITY_POSITION(t.ped, a.frozen ? TRUE : FALSE);
            if (!many()) util::toast("%s %s", a.name.c_str(), a.frozen ? "holds still" : "can move again");
        }
        if (many()) util::toast("Everyone in the scene held still or let go");
    });
    // 1.3.2 (Nate: "add clothing stuff in director aswell that applys to whoevers selected. but it cant be all"): the
    // Wardrobe's pages on the one person picked (for you: your own Wardrobe). Not with everyone picked.
    m.action("Clothing", "Every piece of clothing, hair and accessory, put on the one person picked in Who (not everyone at once).", [] {
        if (many()) return util::notify("Clothing works on one person at a time: pick them in Who.");
        const Ped p = selected();
        if (!game::exists(p)) return;
        if (p == game::me()) { if (wardrobe::menuId() >= 0) ui::push(wardrobe::menuId()); return; }
        wardrobe::pedClothingFor(p, selectedName());
        ui::push(wardrobe::pedClothingMenu());
    }).markNew("1.3.2");
    m.link("Dress in a Saved Outfit", g_outfits, "One of My Outfits on them: its clothes and accessories (their face, body and hair stay).");
    m.action("Next Look", "Their own next outfit, as the game dresses them.", [] {
        if (g_sel <= 0) return util::notify("Pick someone in the scene first.");
        for (const Target& t : targets()) {
            if (t.cast < 0) continue;
            Actor& a = g_cast[size_t(t.cast)];
            const Ped p = a.ped;
            const int idx = ++a.look;
            const bool quiet = many();
            jobs::post("Changing their look", [p, idx, quiet] {
                std::string why;
                const int n = looks::count(p, &why);
                if (n <= 0) { if (!quiet) util::notify("They have no other looks."); return; }
                looks::wear(p, idx % n, &why);
            });
        }
    });
    m.action("Remove This Person", "Takes them out of the scene (with everyone picked: everyone).", [] { removeSel(); });
    m.action("Remove Everyone", "Clears the scene.", [] { removeAll(); });
}
void peoplePage(ui::Menu& m) {
    m.action("Search by Name...", "Type part of a name: bartender, Cal, Boobie, police...", [] {
        ui::textInput("Search people:", g_search, [](const std::string& s) {
            g_search = util::trim(s);
            g_peopleCat.clear();
            if (!g_search.empty()) ui::push(g_peopleList);
        });
    });
    for (const models::Category& c : models::categories(models::PEDS))
        m.link(c.name, g_peopleList, "Everyone in this group.", [n = c.name] { g_peopleCat = n, g_search.clear(); });
}
void peopleList(ui::Menu& m) {
    m.title = g_search.empty() ? g_peopleCat : "\"" + g_search + "\"";
    const std::string q = util::lower(g_search);
    std::vector<std::pair<std::string, uint64_t>> rows;
    for (const models::Category& c : models::categories(models::PEDS)) {
        if (q.empty() && c.name != g_peopleCat) continue;
        for (int i : c.items) {
            const models::Model& md = models::list(models::PEDS)[size_t(i)];
            if (md.state < 0) continue;
            const std::string shown = faces::personLabel(md.name);
            if (!q.empty() && util::lower(shown).find(q) == std::string::npos && util::lower(md.name).find(q) == std::string::npos) continue;
            rows.emplace_back(shown, md.key);
        }
    }
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    for (const auto& r : rows)
        m.action(r.first, "Adds them to the scene, in front of you.", [key = r.second, name = r.first] { add(key, name); });
    if (rows.empty()) m.info("Nobody found", "Try part of the name.");
}
void animsPage(ui::Menu& m) {
    for (int g = 0; g < kGroupCount; ++g)
        m.link(kGroups[g], g_animList, "The animations in this group.", [g] { g_animGroup = g; });
}
void animList(ui::Menu& m) {
    m.title = g_animGroup >= 0 && g_animGroup < kGroupCount ? kGroups[g_animGroup] : "Animations";
    for (int i = 0; i < kAnimCount; ++i) {
        if (kAnims[i].group != g_animGroup) continue;
        m.action(kAnims[i].name, "Plays on who you picked (Who).", [h = kAnims[i].hash, n = std::string(kAnims[i].name), g = kAnims[i].group] { play(h, n, g); });
    }
}
void outfitsPage(ui::Menu& m) {
    const auto list = library::outfitList();
    if (list.empty()) return void(m.info("No saved outfits", "Save some in My Outfits first."));
    for (const auto& o : list)
        m.action(o.first, "Puts its clothes and accessories on who you picked.", [name = o.first, data = o.second] {
          for (const Target& t : targets()) {
            const Ped p = t.ped;
            if (!game::exists(p)) continue;
            if (p == game::me()) { if (!many()) util::notify("For yourself, use My Outfits > %s > Wear.", name.c_str()); continue; }
            jobs::post("Dressing them", [p, name, data] {
                const int left = wardrobe::dressPed(p, data);
                if (left == -2) util::notify("\"%s\" has no clothes to put on someone.", name.c_str());
                else if (left > 0) util::notify("\"%s\" on them: %d pieces didn't fit their body.", name.c_str(), left);
                else util::toast("They're wearing \"%s\"", name.c_str());
            });
          }
        });
}
}  // namespace

int page() {
    if (g_root >= 0) return g_root;
    g_root = ui::create("Director", "director");
    g_people = ui::create("Add a Person", "director_people");
    g_peopleList = ui::create("People", "director_people_list");
    g_anims = ui::create("Animation", "director_anims");
    g_animList = ui::create("Animations", "director_anim_list");
    g_outfits = ui::create("Dress in a Saved Outfit", "director_outfits");
    ui::get(g_peopleList).remember = ui::get(g_animList).remember = false;
    ui::get(g_root).rebuild = [](ui::Menu& m) { rootPage(m); };
    ui::get(g_people).rebuild = [](ui::Menu& m) { peoplePage(m); };
    ui::get(g_peopleList).rebuild = [](ui::Menu& m) { peopleList(m); };
    ui::get(g_anims).rebuild = [](ui::Menu& m) { animsPage(m); };
    ui::get(g_animList).rebuild = [](ui::Menu& m) { animList(m); };
    ui::get(g_outfits).rebuild = [](ui::Menu& m) { outfitsPage(m); };
    return g_root;
}

void shutdown() {
    // the scene's people are the game's mission entities: they're left to the game (it clears them when you leave)
    g_cast.clear();
}

}  // namespace director
