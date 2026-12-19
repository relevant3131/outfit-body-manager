// Outfit & Body Manager - stand-ins for the parts of the engine that this tool doesn't carry.
//
// The engine (menu/engine/) is the engine's own wardrobe, Body Shape, Character Looks, Wear Their Look and Restore
// Character code. Here and there it asks other parts of the engine about things this tool has no use for (bodyguards,
// the freecam, animals, weapons kept when you become another ped, addons, Spawn by Hash). Those parts aren't in the
// tool, so each question gets the answer it would get with that feature switched off.
#include "obm_engine.h"

HMODULE g_module = nullptr;  // OutfitBodyManager.asi (util::moduleDir: the mods folder)

namespace perflog {
bool on() { return false; }
void add(const char*, double) {}
}  // namespace perflog

namespace addons {
std::vector<std::string> dataLines(int) { return {}; }
void entitySpawned(int, uint64_t, const Entity&) {}
void playerModelChanged(uint64_t, uint64_t) {}
}  // namespace addons

namespace animals {
bool controlling() { return false; }
void becameAnimal(const Ped&) {}
}  // namespace animals

namespace freecam {
bool active() { return false; }
bool ghostOn() { return false; }
}  // namespace freecam

namespace bodyguards {
bool isBodyguard(const engine::Handle&) { return false; }
}  // namespace bodyguards

namespace instance {
bool otherCopyOwns() { return false; }  // one copy runs at a time (a hot reload unloads the old one first)
}  // namespace instance

namespace npc {
void select(const Ped&) {}
}  // namespace npc

namespace weather {
bool owned() { return false; }
}  // namespace weather

namespace player {
State& state() {
    static State s;  // nothing of the engine's Player page is on (not invisible, no god mode)
    return s;
}
}  // namespace player

namespace hashspawn {
int buildMenu() {
    static int id = -1;
    if (id < 0) {
        id = ui::create("Wear by Hash");
        ui::get(id).info("Not in this tool", "Wearing a piece by its hash isn't part of Outfit & Body Manager.");
    }
    return id;
}
void preset(int) {}
}  // namespace hashspawn

namespace peds {
std::string nameOf(uint64_t key) {
    const models::Model* m = models::find(models::PEDS, key);
    return m ? i18n::name("ped", m->name, models::prettyName(m->name)) : util::fmt("0x%016llX", (unsigned long long)key);
}
Ped clothingCandidate() { return Ped{}; }  // dressing other peds isn't part of the tool
bool isLookSaved(uint64_t, int) { return false; }
void toggleSavedLook(uint64_t, int) {}
}  // namespace peds

// Weapons: only used when you become another ped (your guns go with you). The tool never swaps you into another ped
// itself, so these say "nothing carried" and give nothing.
namespace weapons {
std::vector<uint32_t> carriedList(const Ped&) { return {}; }
bool giveTo(const Ped&, uint32_t) { return false; }
bool longGun(uint32_t) { return false; }
bool equip(const Ped&, uint32_t) { return false; }
bool clearGuns(const Ped&) { return true; }
}  // namespace weapons
