// Engine - shared declarations for modules that still use the hook directly (core.h + the hook + game).
//
// Layout
//   util.cpp       strings, hashing (joaat, 64-bit model keys), paths, ini files, logging, notifications
//   game.cpp       the game: player, entities, 64-bit model natives, deletion, nearby scan, projection
//   jobs.cpp       a second script fiber that runs slow work (spawning, model loads) off the UI fiber
//   models.cpp     vehicle / ped model lists (data\vehicles.txt, data\peds.txt), validated in game
//   ui.cpp         theme, drawing, menu engine, input, text entry
//   player.cpp     Player
//   vehicles.cpp   Vehicle spawner + Vehicle options
//   metaped.cpp    The live look of a ped (MetaPed): clothes off the ped you control (issue #13)
//   looks.cpp      Character looks: a ped in one of its own model's looks (pull request #26)
//   trackers.cpp   No trackers on spawned vehicles (0.9.2): the tracker part taken off, or a tracker-free preset
//   peds.cpp       Peds: spawner, model changer, story characters (clothing is wardrobe.cpp)
//   npc.cpp        NPC inspector (director mode)
//   world.cpp      World, Time & Weather, Mission
//   freecam.cpp    Detached freecam, Ghost observer
//   noclip.cpp     Noclip (on foot and in vehicles)
//   firstperson.cpp First Person: the game's own first-person view (build 1.0.2.1)
//   weapons.cpp    Weapons: loadouts (presets, your own, a builder), give one, ammo, gun modes
//   carry.cpp      Weapon carry classes and limits (build 1.0.2.1)
//   bookmarks.cpp  Coordinate bookmarks, waypoint, undo last teleport
//   locations.cpp  1,400+ named places to teleport to (locations.txt)
//   bodyguards.cpp Bodyguards (on the engine: core.h + engine.h, no hook code)
//   speedometer.cpp Speedometer (on the engine)
//   visuals.cpp    Visuals: ESP, waypoint marker, crosshair, radar, info panel (on the engine)
//   aimassist.cpp  Weapons > Aim Assist: silent aim inside a circle round the crosshair (on the engine; #29)
//   engine_vicehook.cpp  engine.h on ViceHook; builds/ holds per-build numbers
//   favorites.cpp  Favorites: your own rows and pages of the menu (0.13.0; on the menu engine only)
//   search.cpp     Search All: the whole menu and things by name, as you type (0.13.0; on the menu engine only)
//   weatherfix.cpp Fix Game Weather: the game's own weather on 1.0.2.1 unstuck (0.13.0)
//   workshop.cpp   The Workshop (0.13.5): themes and addons from the project's website (net.cpp, wcrypto.cpp, json.cpp; workshop.h)
//   hud.cpp        HUD widgets (0.13.5): what addons draw on the screen (addon API 1.3), placed in Settings > HUD Widgets
//   pixtex.cpp     pictures from pixels on any ViceHook (0.13.5): from memory, or through PNG files createTexture loads
//   input.cpp      addons' hotkeys and input (0.13.5, addon API 1.3): Settings > Hotkeys > Addon Hotkeys, keys, pad, mouse
//   settings.cpp   Menu settings, diagnostics, about
//   main.cpp       DllMain, the two script fibers, the frame loop
#pragma once

#include <array>
#include <functional>
#include "core.h"
#include "gameimage.h"
#include <cstring>
#include <set>
#include <unordered_map>
#include "natives.h"  // ViceHook SDK: includes main.h, types.h, nativecaller.h
#include "../include/obm_api.h"

// Between the hook's types and the engine's: the same bytes, so a straight copy.
static_assert(sizeof(engine::Handle) == sizeof(Entity), "engine::Handle mirrors the hook's entity reference");
inline engine::Handle toHandle(const Entity& e) { return engine::Handle{e.a, e.b}; }
inline Entity toEntity(const engine::Handle& h) {
    Entity e;
    e.a = h.a;
    e.b = h.b;
    return e;
}
inline engine::Vec3 toVec3(const Vector3& v) { return engine::Vec3{v.x, v.y, v.z}; }
inline Vector3 toVector3(const engine::Vec3& v) {
    Vector3 r;
    r.x = v.x;
    r.y = v.y;
    r.z = v.z;
    return r;
}

// ============================================================================================
//  game
// ============================================================================================
namespace game {
Ped me();
bool changing();           // 1.3.9: a change of ours to the ped you are runs now (built afresh, another model)
int changes();             // and how many there were
int player();
Vehicle vehicle();         // the vehicle the player is using, or none
bool driverSeat();         // sitting in the driver's seat of a vehicle now (not getting in or out)
Entity mover();            // the vehicle when driving, else the player
bool exists(const Entity& e);
bool isPed(const Entity& e);
Vector3 coords(const Entity& e);
float heading(const Entity& e);               // radians in GTA VI
Vector3 offset(const Entity& e, float x, float y, float z);
void teleport(const Entity& e, Vector3 p);
float dist(Vector3 a, Vector3 b);
Vector3 vec(float x, float y, float z);

uint64_t modelOf(const Entity& e);            // full 64-bit key (the SDK wrapper drops the high half)
bool modelIsPed(uint64_t key);
bool modelIsVehicle(uint64_t key);
bool modelIsBoat(uint64_t key);
bool modelValid(uint64_t key);
bool loadModel(uint64_t key, int timeoutMs);  // waits: worker fiber only
void releaseModel(uint64_t key);
bool setPlayerModel(uint64_t key);            // waits: worker fiber only (creates the ped, takes control)
bool restoreOriginal(std::string* why = nullptr);  // waits: back to your story character, from any state (a restart, a reloaded save)
bool restorable();                            // there's a way back to try: you're a model or an NPC, or the engine can't tell
bool playAsNpc(const Ped& ped);               // waits: worker fiber only (control into an NPC already in the world)
bool playingAsNpc();                          // you're playing as such an NPC (it's left in the world afterwards)
const char* npcSwitchBlocked();               // why you can't switch into an NPC now; nullptr when you can
int lead();                                   // 1 you're Jason, 0 Lucia, -1 neither (a model, an NPC)
bool switchLead(bool toJason, std::string* why = nullptr);  // the character swap: control into the other lead (worker fiber)
int leadOfPed(const Ped& p);                  // 1.1.0: 1 Jason, 0 Lucia, -1 neither: the game's record and the ped's model agree
int leadOfModel(uint64_t key);                // 1 Jason's own body, 0 Lucia's, -1 neither (0.13.1, #177: "Become Jason" is a swap)
// The lead the engine swapped you away from by itself (0.12.0): Match Body puts a woman's look on Lucia and a man's on Jason,
// so wearing one can swap you, and a save made then loads you as the other lead. Kept in state.ini across game runs, and
// dropped as soon as you're that lead again by any way (the story's own switch, a swap, a reloaded save).
int swappedFrom();                            // 1 Jason, 0 Lucia, -1 the engine didn't swap you (or you're back)
void noteSwap(int from);                      // The engine just swapped you from lead `from` on its own (Match Body)
int homeLead();                               // the lead you'd be without that swap: swappedFrom(), else lead()
int swapBack(std::string* why = nullptr);     // worker fiber: undo that swap. 1 done, 0 nothing to undo, -1 couldn't (why)
const char* npcRefused(const Ped& ped);       // why this ped can't be played as; nullptr when it can
inline constexpr const char* kNpcInScene = "That ped is part of a story scene: Model Changer > Copy Nearest NPC copies them";  // npcRefused's answer for them
// Despawn and spawn a story character again so the ped is built from the wardrobe.
// If you are that character, control, position and seat come back to the new ped.
// Waits: worker fiber only.
bool rebuildStoryCharacter(uint32_t charHash);
bool transformed();                           // you're controlling another ped (a model change, or an NPC you took over)
// 2.0.0 beta 8, Solace Clothing Studio for a ped of your own: control is lent to Jason (1) or Lucia (0) for as long as the game's
// wardrobe screen needs one of them. Your ped isn't changed or made anew: it stands on the very spot of the one who has control, and
// goes on being shaped by its own sliders. lentBack: control is your ped's again, and the lead is where and how they were. Worker fiber.
bool lend(int male, std::string* why);
bool lentBack(std::string* why);
bool lent();
Ped lentPed();                                // your ped meanwhile (none when it isn't lent)
void lentShow(bool ped);                      // who's seen of the two: your ped, or nobody
// 2.0.0 beta 11: the game's wardrobe screen doesn't show whoever opened it: it hides them and dresses a copy it makes. Every copy given
// here stays out of sight, and your ped stands where the last one near you does. None: where the lead stands.
void lentCopy(const Ped& copy);
void lentStand(Vector3 off, bool glass);     // your ped that far from the copy's own place; glass: the copy is there but see-through, so the game goes on posing it
Ped lentStandsFor();                          // the copy your ped is in the place of (none: it's the lead)
void lentCopiesGone();                       // the screen closes and takes its copies away: nothing of ours touches them any more
std::string lentState();                      // who is where and seen or not, for the log
// 2.0.0 beta 20, the salon: whoever is in the picture stands or sits right there, wherever the copy is; and Jason or Lucia seen themselves in the
// place of the copy the game's page made of them (lentCopy takes it then too). off: as before.
void lentPlace(bool on, Vector3 at = {}, float heading = 0);
void selfShown(bool on);
bool selfIsShown();
Ped shaped();                                 // whose body the body sliders are for: your ped's also then, else the one you control
#ifdef OBM_TEST
void testLentReset();
#endif
Ped keeper();                                 // a ped of the story, whose inventory both wardrobes are in: you, or the lead behind you
uint64_t leadBody(int lead);  // 1.4.1: the model of Jason's (1) or Lucia's (0) own body
Ped basePed();                                // your story character, even while you're another ped
uint32_t originalCharacter();                 // its persistent-character hash when known (0 if not)
void transformTick(double now);               // UI fiber, every frame: visibility, hidden original, death

bool deleteEntity(Entity& e);                 // mission entity + DELETE_*; true if it is gone
bool spawnedByUs(const Entity& e);      // made by createPed / createVehicle this session (World's Clear Area clears these)
bool streetEntity(const Entity& e);           // the street's own (population types 1-5) or the engine's: not a mission's or a scene's
bool createVehicle(uint64_t key, Vector3 pos, float heading, Vehicle* out);  // worker fiber only (waits)
bool createPed(uint64_t key, Vector3 pos, float heading, Ped* out);          // worker fiber only (waits)
bool createHelperPed(uint64_t key, Vector3 pos, float heading, Ped* out);    // the same, addons not told (a ped the engine uses and deletes)
bool createObject(uint64_t key, Vector3 pos, Object* out);                    // worker fiber only (waits); 0.12.0, Spawn by Hash
bool groundZ(Vector3 at, float* z);
// What the last aimedPed() probe saw. `how` is the winner: 0 none, 1 free-aim, 2 lock-on, 3 cone.
struct AimInfo {
    BOOL free = FALSE;
    Entity freePed;
    BOOL lock = FALSE;
    Entity lockPed;
    BOOL cone = FALSE;
    Entity conePed;
    Entity nearestPed;
    float nearestDist = 60.f;                  // metres from the camera; cone range until a nearest ped is seen
    float nearestAngle = 0.f;                  // degrees from the camera's forward direction
    Entity ped;                                // the first valid ped in the chain
    int how = 0;
};
Entity aimedEntity();                          // what the player is free-aiming at (any entity)
Entity aimedPed(int* how, bool cone);          // a ped: free aim, then lock-on, then (cone) a narrow cone; #90
const AimInfo& lastAim();                      // diagnostics from the last aimedPed() probe
void trackAim(double now);                     // every frame: remembers the last live ped you aimed at
Ped recentAimedPed(double maxAge);             // the ped you're aiming at, or aimed at within maxAge seconds
std::vector<Ped> nearbyPeds(float radius, int max);
std::vector<Vehicle> nearbyVehicles(float radius, int max);
std::vector<Ped> pedsNear(const Ped& who, int max);           // that ped's own nearby list (not you, no players)
std::vector<Vehicle> vehiclesNear(const Ped& who, int max);   // the vehicles in that ped's nearby list (not yours)

// Camera maths. Rotation units of the camera natives are found out in game (see game.cpp).
bool worldToScreen(Vector3 w, float* sx, float* sy);
bool rotIsDegrees();                           // best current knowledge
bool rotUnitsKnown();                          // learnRotationUnits has decided (until then rotIsDegrees guesses degrees)
void learnRotationUnits();                     // call each frame while the gameplay camera renders
Vector3 rotToDir(Vector3 rot);                 // forward vector of a camera rotation (order 2)

bool nativeOk(uint64_t id);                    // nativeExists, cached
void giveWeaponSet(const Ped& p, int index);   // the game's cheat loadouts (synchronous)
extern const char* const kWeaponSetNames[];
extern const int kWeaponSetCount;
}  // namespace game

// ============================================================================================
//  feature modules: each builds its menu and runs per-frame work
// ============================================================================================
// Story-mode training levels, per-character locks, and menu. Runs on the UI fiber.
namespace trainingMenu {
int buildMenu();
void tick(double now);
void reset();
}
// Criminal Profile (criminal.cpp, 0.10.1, lixiangwuxian #35 and Gamen0ut #55): Jason's and Lucia's profile and score, with
// a lock. UI fiber (criminal::tick from the main loop).
namespace criminal {
bool supported();
std::string current(int who);   // 0 Jason, 1 Lucia: "Professional (0)", "" when unsupported
void tick(double now);
int buildMenu();
}  // namespace criminal
// Relationship (relationship.cpp, 0.10.1, Gamen0ut #57): Jason and Lucia's relationship, 0 to 100, with a lock. UI fiber.
namespace relation {
bool supported();       // can be set (game build 1.0.2.1, MSVC build)
float current();        // the game's value, -1 when it can't be read
std::string status();   // "69 (the story allows 22 to 69)"
void tick(double now);
int buildMenu();
}  // namespace relation
namespace player {
struct State {
    bool god = false, invisible = false, freeze = false, policeIgnore = false, everyoneIgnore = false;
    bool neverWanted = false, noRagdoll = false, stamina = false, focus = false;  // focus: Unlimited Focus (0.10.1)
    bool noVehicleEjection = false;  // never knocked off a motorcycle or bicycle (0.12.1, #161)
    bool regen = false;  // Fast Health Regeneration (0.11.0)
    bool superJump = false, jumpForward = false;  // Super Jump, and at 45 degrees the way you're heading (0.11.0)
    float jumpHeight = 5.0f;                      // metres a super jump reaches
    bool explosiveLanding = false;                // a super jump lands with a blast, bigger the higher it's set (0.12.1, #138)
    float runSpeed = 1.0f;
    bool indoorSprint = false;
    int wanted = 0;
};
void initIndoorSprint(HMODULE module);
void runBoost(const Ped& p, float mult, float dt);  // Run Speed, every frame (dt: seconds since the last call)
State& state();
bool isRidingBike(const Ped& p);  // includes bikes recognized by model when the native misses a seat
void applyOffs(const State& before);  // switch off, once, what was on in `before` but is off now
bool walletRecord(uint64_t guid[2], uint32_t* qty);  // story wallet (read only): its GUID and the cash it holds
int buildMenu(int wardrobeM, int modelChangerM, int animsM);  // the Player page; the other three are built first and linked from it
void tick(double now);
void reset();
// 0.13.1 (#177): into lead `want` (1 Jason, 0 Lucia) for real: from a model or an NPC back to your story character first,
// then the character swap. Worker fiber. 1 swapped (or brought back into them), 0 you're them already, -1 couldn't (why).
int swapTo(int want, std::string* why = nullptr);
void swapNotify(int want, int result, const std::string& why);  // what that swap says: done, already, or why not
}  // namespace player
// Story-mode cash through the game's own inventory code (wallet.cpp). Build 1.0.2.1 only: every call is
// signature-checked and guarded, and a fault switches it off for the session.
namespace wallet {
enum class Result { Ok, Unsupported, NoPlayer, NotReady, NoCashItem, Invalid, AtLimit, Faulted, NoOwnWallet, Refused, Unconfirmed, AccountFull, WouldLower };
enum class Bucket { Wallet, Bank, Stash };  // the game's three money containers; BuckMe is one of Bank / Stash (research\cash\NOTES.md)
constexpr int64_t kBuckMeCap = 999999999;  // the most the engine puts in BuckMe (VISE's cap); the game's own account limit, which grows with the story, applies first
constexpr int64_t kWalletCap = 20000;       // pocket cash is capped by the game at $20,000 per character; above it, shops reject purchases
const char* text(Result r);
bool supported(std::string* why = nullptr);
Result readBucket(Bucket bucket, int64_t* quantity, int* stacks = nullptr);  // the first stack's quantity (BuckMe = the first Bank stack) and how many stacks there are
Result balances(int64_t out[4]);  // the game's own getters: cash, bank, stash, total (for diagnosis)
Result read(int64_t* cash);                                              // the game's own cash getter
// Wallet: capped at kWalletCap (a larger amount is cut to it). Bank: the game's whole bank balance, up to kBuckMeCap; Set lowers other bank
// stacks (savings) if needed. Stash: the item's own quantity. These write the number: for BuckMe that only changes what the game shows, and
// the game refuses bank transactions until a reload, so the menu pays BuckMe in with creditBank / topUpBank instead (lab only here).
Result add(int64_t amount, int64_t* before = nullptr, int64_t* after = nullptr, Bucket bucket = Bucket::Wallet);  // amount > 0
Result set(int64_t value, int64_t* before = nullptr, int64_t* after = nullptr, Bucket bucket = Bucket::Wallet);   // value >= 1 (an emptied item may be removed)
// The cash of the character you control, in its own inventory (0.10.1): the game pays it in, as when the story pays you, so it
// works from $0 and for an NPC or model you're playing as that has a wallet of its own. Up to kWalletCap.
bool creditSupported(std::string* why = nullptr);
Result cashOf(const Ped& who, int64_t* cash);                                          // who: the ped you control
Result credit(const Ped& who, int64_t amount, int64_t* before = nullptr, int64_t* after = nullptr);  // worker fiber (waits for the game)
// BuckMe, paid in by the game's own transaction, as a deposit (0.12.0, issue #53; realKarasu's #98 with Storm's #125), so it can be
// spent, withdrawn and moved to family savings. Your story character's account (never a model's); the game's account limit, which
// grows with the story, applies (AccountFull, or less than asked). before / after: the game's bank balance. Worker fiber.
bool bankCreditSupported(std::string* why = nullptr);
Result creditBank(int64_t amount, int64_t* before = nullptr, int64_t* after = nullptr);
Result topUpBank(int64_t target, int64_t* before = nullptr, int64_t* after = nullptr);  // up to target, never down (WouldLower)
// A batch of items through the game's own transaction builder, the way a shop books a purchase (Wardrobe > Add All to
// Wardrobe; wallet.cpp addItems). 0 committed, 1 not ready, 2 no transaction, 3 nothing to commit, 4 fault.
int addItems(const Ped& who, const uint32_t* items, int count, int* kept, int* refused, bool quiet = false);  // quiet: no "+ piece" on the screen
// 2.0.0: one record out of the inventory by its id. 0 asked for (it's done on the game's own time), 1 refused, 4 a fault, below 0 not usable.
int removeItemAt(const Ped& who, uint32_t item, const uint64_t guid[2], bool loud = false);  // loud: it didn't go quietly, so with the game's message
bool removes();  // it can be asked for on this copy of the game
// 0.13.0 (weapon customization): one item into a slot of one owned item, through the same transaction: of the slots the
// game's own slot search offers for it, the one whose owner is `parent` (a gun's GUID) and, when given, of type `slot`.
// Each slot offered is logged ("wallet: slot"). 0 committed; 5 no such slot offered (*offered: how many were); the rest
// as addItems (-3 the simulator, -1 the build check or a fault, -2 no inventory, 1 not ready, 2 no transaction, 3 not
// committed, 4 a fault inside).
int addItemTo(const Ped& who, uint32_t item, const uint64_t parent[2], uint32_t slot, int* offered = nullptr);
// The game's add-item request with the parent and slot named (Maxello1's pull request #122, the Stash Bag example): the
// engine builds and submits its own transaction, with its own item and destination checks, under the inventory lock.
// 0 queued; 1 refused; -1 not this build / unavailable; -3 the simulator; 4 a fault inside.
int addItemAt(const Ped& who, uint32_t item, const uint64_t parent[2], uint32_t slot, int quantity = 1);
// 0.13.0: the owners the game's slot search offers for `item` in slots of type `slot` (0: any), as the inventory records
// write their GUIDs, and how many more each takes. How many were written (up to max); -1 not usable here.
struct SlotOwner { uint64_t guid[2]; uint32_t slot; int64_t fits; };
int slotOwners(const Ped& who, uint32_t item, uint32_t slot, SlotOwner* out, int max);
}  // namespace wallet
// Vehicle mod parts read through the game's own code (vehmods.cpp): research for the lab command `vmod`.
namespace vmods {
struct Info { uint64_t entity = 0, vehicle = 0; uint32_t ecs = 0; uint64_t comp = 0, compC1E = 0; };
bool inspect(const Entity& veh, Info* out);                       // false off build 1.0.2.1
bool slot(const Info& info, uint32_t slotHash, uint32_t* out);    // the item fitted in a slot (0: none); false without a mod component
uint32_t kit(const Info& info);                                   // its mod kit (fittedModKitHash), 0 if unknown
struct Part { uint64_t def = 0; uint32_t hash = 0; };             // a fitted item: the game's item def and its hash
bool parts(const Info& info, std::vector<Part>* out);             // the parts fitted now (false: can't be read)
bool addPart(const Info& info, uint64_t def);                     // the game's own add, no kit check (1.0.2.1 only)
// The slots a car has, and the parts it accepts in one (issue #128): the game's own lists (1.0.2.1 only; false: unreadable).
bool slotList(const Info& info, std::vector<uint32_t>* out);
bool slotParts(const Info& info, uint32_t slotHash, std::vector<uint32_t>* out);
// Every mod item of the game's catalog (0.11.1, the Mod Shop's Every Part in the Game): its hash, its definition and the
// slot its meta names (0 when it has none). Read once, under SEH; false: unreadable (off build 1.0.2.1).
struct CatalogItem { uint32_t hash = 0, slot = 0; uint64_t def = 0; };
bool catalog(std::vector<CatalogItem>* out);
// The simulator's stand-in for a car's mod component (tests/sim; not in the game build): off until a test turns it on.
void simReset(bool on, uint32_t kit);
void simSlot(uint32_t slot, const std::vector<uint32_t>& parts);  // the parts the game lists for a slot
bool simListed(uint32_t item);                                     // a part some slot lists (the fit native takes it)
void simCatalogItem(uint32_t hash, uint32_t slot);
void simHooks(void (*add)(uint64_t car, uint32_t item), std::vector<uint32_t> (*fitted)(uint64_t car));
// The item definitions with these hashes, from the game's mod item catalog (0 where none; false: unreadable).
bool findItems(const uint32_t* hashes, int n, uint64_t* out);
// The game's paint items (0.10.2, PR #23 by Marek-Codex): every mod item of the item database that is a paint, with
// the slot it goes in and its colour, read once from the game (1.0.2.1 only; empty elsewhere or if it can't be read).
struct PaintItem { uint32_t item = 0, slot = 0; uint8_t r = 0, g = 0, b = 0; };
const std::vector<PaintItem>& paints();
const PaintItem* nearestPaint(uint32_t slotHash, int r, int g, int b);  // the closest colour for that slot, or null
// The colour the game gives an item (its paint RGB native, 0xCC9674C536710C5C): false when it has none (not a colour).
bool itemColour(uint32_t item, uint8_t* r, uint8_t* g, uint8_t* b);
}  // namespace vmods
// Vehicle Mods (vehcustom.cpp, 0.10.2): live custom paint and nitrous through the game's own mod items.
namespace vcustom {
int buildMenu(const std::function<void(ui::Menu&)>& afterPaint = {});  // Vehicle Modifications; afterPaint adds rows after Paint
void tick(double now);
}  // namespace vcustom
// Mod Shop and Wheels & Tires (vehshop.cpp, 0.11.1, from Gamen0ut's #133): every slot of the vehicle you're in, every part
// the game lists for it, its other kits' parts and every part in the game; names from data\vehicle_parts.txt.
namespace vshop {
int buildMenu();   // Vehicle > Mod Shop
int wheelsMenu();  // Vehicle > Wheels & Tires
void tick(double now);
std::string slotName(uint32_t slot);
std::string partName(uint32_t item);
struct Kit { uint32_t kit = 0; std::string name; std::vector<uint32_t> presets; };
const std::vector<Kit>& kitsOf(const std::string& model);  // a model's mod kits (its own first) and their presets
std::vector<uint32_t> knownSlots();                        // every slot vehicle_parts.txt names
int64_t readSlot(const Vehicle& v, uint32_t slot);         // the item in a slot (0 empty, -1 unknown)
// The mod shop's fit: what's in the slot off, the item on (0: just off), checked 0.4 s later; anyPart: the game's add
// routine first (no kit check), as a part the car's kit doesn't list needs. Fits between beginBatch and endBatch are
// counted together ("Full Upgrade: 9 of 9 parts on").
void fit(const Vehicle& v, uint32_t slot, uint32_t item, bool anyPart);
void beginBatch(const std::string& what);
void endBatch();
void forgetCar();  // read the car's mod component again (after a preset changed its kit)
// Spawn by Hash (0.12.0): a part by its item hash.
uint32_t slotOf(uint32_t item);  // the slot the game puts it in (0: not a mod part, or unknown off build 1.0.2.1)
bool named(uint32_t item);       // vehicle_parts.txt names it
int fitByHash(uint32_t item);    // onto the vehicle you're in: 1 fitted (checked 0.4 s later), 0 not a part, -1 not in a vehicle
std::vector<std::pair<uint32_t, std::string>> findParts(const std::string& text, size_t most);  // by name: every word
}  // namespace vshop
// Saved Vehicles (vehsaved.cpp, 0.11.1): the vehicle you're in, 1:1 (model, kit, every slot's part, every part fitted),
// in the engine\vehicles_saved.ini; 10 slots, 10 more at a time up to 200.
namespace vsaved {
int buildMenu();
std::string usedText();  // "3 / 10"
}  // namespace vsaved
// Vehicle presets (vehpresets.cpp, 0.9.2): a police / taxi / news car is the plain model with one of the game's
// police (taxi, news) presets applied, which puts it on that kit with its parts and livery.
namespace vpresets {
struct Setup {
    std::string name;                 // what the menu calls it ("Police Lowline")
    uint32_t preset = 0;              // the preset to apply
    std::vector<uint32_t> presets;    // or the next of these each spawn (a model's police presets, or a captured car's kit)
    std::vector<uint32_t> items;      // a captured car's parts: the one of `presets` that gives these is used
    bool empty() const { return !preset && presets.empty(); }
};
bool supported();
std::vector<uint32_t> possible(const Vehicle& v);   // the presets of the car's current kit
std::vector<uint32_t> items(const Vehicle& v);      // the parts fitted now
bool apply(const Vehicle& v, uint32_t preset);
bool bodyless(uint32_t preset);                     // a police preset whose part list leaves the body out (0.10.0)
// apply(), and for a bodyless preset put back the parts it took off (the body): worker fiber (waits a few frames)
bool applyKeepingBody(const Vehicle& v, uint32_t preset);
uint32_t kitOf(const Vehicle& v);                   // its mod kit (logs), 0 if unknown
uint32_t matchParts(const Vehicle& v, const std::vector<uint32_t>& candidates, const std::vector<uint32_t>& parts);  // applies each in turn
std::string encode(const Setup& s);                 // vehicles.txt's 4th column
Setup decode(const std::string& text);
}  // namespace vpresets
// No trackers on spawned vehicles (trackers.cpp, 0.9.2): a tracker is a part from the car's factory preset. Every
// vehicle the engine makes is watched: the tracker is taken off with the game's own remove-part native and checked; a
// plain spawn that keeps it is put on one of its model's tracker-free presets. Non-blocking: UI fiber (vehicles::tick).
// Remove All Ammo / Refill All Ammo through the game's ammo records (ammo.cpp, 0.12.1, from Gamen0ut's #120 for #115):
// every gun the player carries to 0 / 0. Build 1.0.2.1 only; the first use searches for the weapon pool (worker fiber,
// a few seconds), later ones walk the pool found. The natives can't fill an emptied record again, so Refill All Ammo,
// Infinite Ammo and a give with full ammo fill the emptied ones through their records (refillAll / topUp: no search).
namespace ammo {
void removeAll();                          // UI fiber: a job that empties every gun you carry, and says how many
int refillAll();                           // the guns Remove All Ammo emptied, to full; how many. Any fiber
void topUp(const Ped& p, uint32_t weapon);  // that one, if Remove All Ammo emptied it and p is you. Any fiber
}  // namespace ammo
// Heat (heat.cpp, 0.11.0, from Gamen0ut's #62): the police search after a chase, in the police records in memory. The
// first option looks for the records on the worker fiber (a few seconds); the ones found are kept while they hold a
// heat, so the icon switches after it act at once. Game build 1.0.2.1 only. UI fiber.
namespace heat {
void clearHeat();            // the red stars: every record's heat level to 0 ("Heat cleared")
int clearNow(int* top);      // worker fiber: the same, at once; records cleared (*top: highest heat level), -1 not 1.0.2.1
void clearIdentification();  // the clothing, appearance and vehicle icons off
std::string levelText();     // the highest heat level in the records found ("-" none, "..." while looking)
bool* outfitIcon();          // the icon switches: off erases that part of the description (saved), on writes it back
bool* faceIcon();
bool* carIcon();
void iconsChanged();
void tick(double now);
#if !(defined(_WIN32) && defined(_MSC_VER))
void setTestMemory(const void* p, size_t n);  // simulator only: the memory the search goes through
#endif
}  // namespace heat
namespace vtrackers {
struct Look { bool known = false, fromItems = false; uint32_t item = 0; };  // known: the slot could be read (or a tracker was seen); item: 0 none
Look look(const Vehicle& v);
// fixedVersion: a police / captured version (its preset is kept: only the remove call). loud: notify how it went.
void watch(const Vehicle& v, bool fixedVersion, const std::string& label = std::string(), bool loud = false);
void tick(double now);
bool& enabled();                          // Vehicle Spawner > No Trackers (on by default)
std::string status(const Vehicle& v);     // "None", "Fitted", "?" (can't be read), "" (no vehicle)
bool presetHasTracker(uint32_t preset);
}  // namespace vtrackers
// No Key Needed (nokey.cpp, 0.10.1, Gamen0ut #54): spawned cars start without the Key Cloner (lock state 1, immobilizer
// bits cleared). UI fiber only (vehicles::tick, menu actions).
namespace vnokey {
bool supported();
bool unlock(const Vehicle& v);      // the car you're in, now (Vehicle > Fuel & Keys > Unlock (No Key))
void watch(const Vehicle& v);       // a new spawn: unlocked on the next tick, again 1 s and 4 s later
void tick(double now);
bool& enabled();                    // Vehicle Spawner > No Key Needed (on by default)
}  // namespace vnokey
// Fuel (fuel.cpp, 0.10.1, Gamen0ut #54): Refuel and Infinite Fuel for the vehicle you're in. UI fiber only.
namespace vfuel {
bool supported();
bool read(const Vehicle& v, float* capacity, float* level);
std::string status(const Vehicle& v);  // "73%", "?" (can't read), "" (no vehicle)
bool refuel(const Vehicle& v);
bool& infinite();                      // Vehicle > Fuel & Keys > Infinite Fuel
void tick(double now);
}  // namespace vfuel
// Police Siren (siren.cpp, 0.11.0, from Gamen0ut's #70; Vehicle > Vehicle Modifications): the four parts every police
// car's siren comes with, put on any car or motorbike with the game's own add routine; the horn then runs it, as in a
// police car. Build 1.0.2.1 only.
namespace siren {
bool supported();
void add(const Vehicle& v);  // posts a worker job: finds the parts once a session, adds the missing ones, tells you
}  // namespace siren
// Auto Drive (autodrive.cpp, 0.11.0, from akarakalp's #94): the vehicle you drive takes you to the waypoint, a saved
// location or a named place, or cruises around (Vehicle > Auto Drive).
namespace vautodrive {
int buildMenu();
void start();  // to the waypoint
void stop();
void reset();  // Turn Everything Off, Unload: stopped, quietly
void toggle();
bool active();
void tick(double now);  // UI fiber, every frame: the hotkey, and stops it on arrival or when you take over
}  // namespace vautodrive
namespace vehicles {
int buildSpawner();
int buildOptions();
void tick(double now);
std::string placementProbe(const std::string& model);  // lab vplace: model dimensions, the nearest road node, the spot a spawn would take
// Spawns a model as the Spawner does (its rules: Despawn Previous, Spawn Inside, No Trackers...), its version (setup:
// vehicles.txt's 4th column) on, then `then` on the new vehicle, on the worker fiber (Saved Vehicles, 0.11.1).
void spawnWith(uint64_t key, const std::string& label, const std::string& setup, std::function<void(const Vehicle&)> then);
uint32_t presetOf(const Vehicle& v);  // the preset the engine put on a vehicle (0: none it knows of)
void spawnKey(uint64_t key, const std::string& label);  // Spawn by Hash (0.12.0): as the Spawner spawns (its rules)
float baseHeight(const Entity& v);  // its origin's height above its wheels' base (the model's own size; 1 m when unknown)
void bodyBounds(const Vehicle& v, Vector3& lo, Vector3& hi);  // cached model-space box, typical car on failure
}  // namespace vehicles
namespace peds {
int buildMenu();      // Player > Model Changer (0.11.0; the Peds page before)
int spawnerMenu();    // Spawner > Ped Spawner (after buildMenu)
void tick(double now);  // UI fiber: the Restore Original Character hotkey, Phone Guard and the model notice (#41)
void spawnNamed(const std::string& nameOrKey);  // the Ped Spawner path: model name or 0x key
void spawnKey(uint64_t key, const std::string& label);   // Spawn by Hash (0.12.0): in front of you, as the Ped Spawner does
void becomeKey(uint64_t key, const std::string& label);  // Spawn by Hash: Model Changer's way (Wear Their Look or Become Them)
// The same ped in another outfit: the model whose name differs only in its trailing number
// (a_m_m_beach_00 -> a_m_m_beach_01). dir +1 / -1. Only models the game accepts are returned.
bool outfitVariant(uint64_t key, int dir, uint64_t* out, std::string* outName);
std::string nameOf(uint64_t key);  // model name if it's in the lists, else "0x..."
void playAs(const Ped& ped);       // Play as this NPC (a job): says why not, or who you are now
bool isLookSaved(uint64_t model, int index);     // Saved Character Looks (0.10.1, woxa99's pull request #20)
void toggleSavedLook(uint64_t model, int index); // star or unstar look `index` of a model (saved_character_looks.ini)
Ped clothingCandidate();                         // Select Nearest Ped: the person you face within 10 m, else the nearest within 40 m
}  // namespace peds
// The ped you become fights like your story character (asplayer.cpp, 0.11.0): its side, interaction personality, health
// and weapons go with control, and come back to an NPC you borrowed when control leaves it.
namespace asplayer {
struct Snapshot {
    bool valid = false;
    Ped from;
    uint32_t group = 0, home = 0, personality = 0, brawl = 0;
    int maxHealth = 0, health = 0;
    int ranks[16] = {};  // ePedAttribute ranks (asplayer.cpp kRanks)
    std::vector<uint32_t> weapons;
};
Snapshot capture(const Ped& you);                                        // before control moves
void apply(const Ped& np, const Snapshot& s, bool borrowed, bool animal);  // worker fiber, after
void keepOwn(const Ped& p);                                              // an NPC about to be borrowed: what is its own
void release(const Ped& p);                                              // control left a borrowed NPC
std::string compare();                                                   // the check: you now against the story character
bool* enabled();                                                         // Fight Like Your Character (Model Changer)
bool* copyFlags();                                                       // Copy Flags (EXP)
}  // namespace asplayer
namespace metaped { struct Worn; struct PieceKey; }  // below (the restore failsafe's declarations name them first)
// Wear Their Look (wearlook.cpp, 0.11.0): Jason or Lucia in another character's look, staying themselves to the game
// (missions, phone, shops, money); kept on by a watcher that puts it back when the game dresses them again.
namespace wearlook {
int* mode();                                          // Model Changer's choice: 0 Wear Their Look, 1 Become Them
bool* keep();                                         // Keep It On (the watcher)
void saveSettings();
bool active();                                        // the character you are wears a look now
int changes();                                        // 1.3.9: how often something of ours changed what goes with a look
double landedAt();                                    // and when a look last went on (0: none yet)
int hiddenKept(int* moves = nullptr);                 // 1.3.9: hidden peds kept for the looks worn; how often one was moved along
std::string status();                                 // "Jason as Cal", "Lucia as herself"...
uint64_t model();                                     // the model whose look your story character wears (0 none)
int look();
bool* match();                                        // Match Body: a woman's look on Lucia, a man's on Jason (switching first)
char bodyOf(uint64_t model);                          // the model's body: m, f, M / F (XXL), b (bodybuilder), k, i (child); 0 unknown
char grownBody(uint64_t model);                       // 1.4.1: the same for a grown person the game's ped data lists; 0 for a child, an animal or one it doesn't
// 1.4.1, worker: looks `from` to `count` - 1 of a model (count 0: as the game makes it), one after another on one hidden ped, until
// `seen` says stop. The first look not read (`count`, or 1 for a count of 0, at the end); -1 no hidden ped, -2 the look routines are off
int eachLook(uint64_t model, int from, int count, const std::function<bool(int look, const Ped& h, const std::vector<metaped::Worn>& on)>& seen, std::string* why);
int start(uint64_t model, int index, std::string* why);   // worker fiber; 1 worn, 0 can't be worn (why: become it instead),
                                                          // -1 refused and said why (the switch to the right lead failed)
void nextLook(int dir);
void revert();
bool swapBackSaying();                                // worker: back into the lead Match Body swapped you from (0.12.0); false: the game refused now
bool anyOn();                                         // a look is saved on for Jason or Lucia (it comes back after a load)
bool anyWorn();                                       // Jason or Lucia has worn a look (the way-back guard watches them)
void chose(const Ped& p);                                    // worker: an outfit went on p: its pieces are never the look's to take off
int takeOff(std::string* who = nullptr, bool forOutfit = false);  // worker fiber: Restore Original Character's part: 0 nothing to do,
                                                                // 1 done, -1 failed; forOutfit: only the look off (an outfit goes on next)
void again();
void tick(double now);
void testReset();
// The restore failsafe's side (failsafe.cpp, 0.12.0).
int lookLeft(const Ped& p);                           // 1: a look (or a piece of the last one) is on p, 0 none, -1 not Jason or Lucia
void standDown(int only = -1);                                // both leads' looks off and the guard's pause and counts cleared (a restore runs)
// Outfit & Body Manager 1.2.0: while this says yes (a face or body swap is on), the way-back guard leaves them alone: it
// took a swapped body for a look's leftovers and rebuilt the lead, and the swap went back on, over and over (Nate).
void setGuardHold(bool (*hold)());
bool looksOwn(const Ped& p, uint32_t item);           // 1.4.2: a piece of the look they wear, as it came
void pickedAgain(const Ped& p, const std::vector<uint32_t>& items);  // 1.4.2: put on again in the game: not off the look any more
void tattoosKept(const Ped& p, const std::vector<uint32_t>& on, const std::vector<uint32_t>& off);  // 1.4.2: bought in the game: kept with the look, or not any more
bool keptWith(const Ped& p, uint32_t item);           // 1.4.2: kept with the look they wear
int onMask();                                         // 0.13.1: the leads with a look saved on: bit 0 Lucia, bit 1 Jason
void resume(int mask);                                // 0.13.1: those looks on again after a repair (the watcher puts them back)
void adopt(int w, const std::vector<metaped::Worn>& pieces);  // lead w (1 Jason, 0 Lucia) is this now: their clean state (_before, _self)
// 0.13.1: the Wardrobe changes a look (worker fiber): kept with it and put back on whenever it goes on again.
void pieceOn(const Ped& p, const metaped::Worn& piece);       // a piece put on p over their look (item: the one picked; key: as it went on)
void keepOnly(const Ped& p, const std::vector<uint32_t>& clothes);  // OBM 1.3.1: only these clothes stay kept with the look
void pieceOff(const Ped& p, uint32_t item);                   // a piece taken off p (one put on over the look, or the look's own)
void beforeSave(const Ped& p);                               // 1.3.9: a save of the game's is let go: what's on now of what was taken off is on by choice
void afterSave();                                            // and it's written
int stayOff(const Ped& p, const char* when, bool* cover);    // 1.3.9: pieces taken off p's look that the game put on again come off (cover: one that hides the body)
bool customized();                                            // the lead you are wears a look you changed
bool lookOn(const Ped& p);                                    // lead p wears a look (0.13.1)
bool shown(const Ped& p);                                     // and it's really on them now (beta 25)
// Outfit & Body Manager (1.1.0): every piece a hidden ped of `model` wears in look `look` (-1: as the game builds it), with
// their keys; the ped is made 25 m under you, invisible, and deleted again. Worker fiber.
bool piecesOfModel(uint64_t model, int look, std::vector<metaped::Worn>* out, std::function<void(const Ped&)> also = {});  // also: the hidden ped, once built
int wearQuiet(uint64_t model, int index, std::string* why);  // worker: look `index` of model on you, no notices; 1 on, 0 not (why)
bool wearStraight(uint64_t model, int index, std::string* why);  // 1.3.9, worker: the same from another look, not by way of themselves (false: not on)
// 1.3.9, worker: these looks of a model, read off one hidden ped until done says so (how many had to be read). keep: lead
// 0 / 1 is about to wear the look done said yes to: the hidden ped stays, to hold its files, so no other is made for it
int readLooks(uint64_t model, const std::vector<int>& looks, const std::function<bool(int look, const std::vector<metaped::Worn>&)>& done, int keep = -1, uint32_t head = 0);  // head: only looks with that head (the others are passed by as soon as theirs is known)
void keepWorn(const Ped& p, const std::vector<metaped::Worn>& on);  // 1.3.9: these are worn over the look: kept with it
std::vector<uint32_t> passingNow(const Ped& p);  // 1.4.1: clothes on over the look that this menu didn't put on (another mod did): only on for now
void notePassing(const Ped& p);                  // 1.4.1: those are about to be written in the outfit the game holds: they don't come back from it
void savedNow(const Ped& p);                     // 1.4.1: what they wear was saved as an outfit or a character: those are kept too
bool lookHas(uint64_t model, int look, uint32_t item);  // 1.3.9: a look read this session has that piece
bool leftOver(const Ped& p, const metaped::Worn& x);  // 1.3.9: a small part of someone the lead was before the look that's on (eyes, a brow colour)
bool keptKey(const Ped& p, uint32_t item, metaped::PieceKey* k);  // 1.4.1: the key a piece kept with the look was put on by
bool tookOff(const Ped& p, uint32_t item);  // 1.3.9: a piece you took off the look that's on
bool brings(const Ped& p, uint32_t item);  // 1.3.9: the look on p comes with this piece (as far as it's been read)
bool putOnAgain();  // 1.3.9, worker: the look of the lead you play on again, whole (another mod had built them afresh)
bool onPicture(const Ped& copy);  // 2.0.0 beta 24, worker: the look that's on, on a copy the game made of the lead for a page of its own (nothing of the lead changes)
void selfBefore(const Ped& p, const std::vector<metaped::Worn>& self);  // 1.3.9: what lead p wore as themselves, before any swap of ours: what Restore Original Character gives back
void selfKept(const Ped& p);  // that's known already, and what's on now is someone they're swapped with
uint32_t headBefore(const Ped& p);  // the head in that (0 none)
bool rebuildInLook(std::string* why = nullptr);  // 1.3.1, worker: the lead built afresh with their look as the outfit kept for them (as a load does)
void setChanges(const Ped& p, const std::vector<metaped::Worn>& add, const std::vector<uint32_t>& off);  // kept with the look
uint64_t lookModel(const Ped& p);  // the model whose look lead p wears (0 none)
void recordBack(int w);                                       // 0.14.0: lead w's own head and body written back into what the game keeps for them (worker fiber)
bool recordHolds(const Ped& p);                               // 0.14.0: what the game keeps for lead p still holds a look
bool bake(const Ped& p);                    // worker fiber: a change to the look's clothes was made: the look built again as a whole (false: it didn't hold, the look is back as it was)
bool applying();                                              // the look is being put on now
void resetLook();                                             // your changes dropped, the look on again as the game makes it (a job)
}  // namespace wearlook
// Playing as an animal (animals.cpp, 0.10.0): attack, jump, call and bird flight for an animal you became (Model Changer or the Ped Spawner).
namespace animals {
void tick(double now);
bool controlling();               // the ped you control is an animal
bool on();                        // Animal Controls switched on
void attack();
void jump();
void sound();
void takeOff();                   // birds: take off, or land when in the air
void becameAnimal(const Ped& me); // worker fiber, after a model change: its animal weapon, a word about water
void rows(ui::Menu& m);           // the Animal Controls rows
}  // namespace animals
namespace npc       { int buildMenu(); void tick(double now); void drawHud(); void reset(); void select(const Ped& p); Ped selected(); void reloadScenarios(); }  // select / selected: the inspector's ped; reloadScenarios: addons came or went
// Weather (weather.cpp, 0.9.2): forced now and persistent; Keep also stops the game's weather update.
namespace weather   { void addItems(int menu); void apply(int i); bool applyName(const std::string& name); void logState(const char* tag); void snowLab(float v); void snowLevelLab(float v); void dumpTypes();
                      void backToNormal(); void reset(); void tick(double now);
                      bool owned();  // 0.13.0: the engine's own weather (a pick, Keep or Snow) is in force
                      std::string current();  // 1.3.3: the weather picked (its id), "" the game's own
                      void fallenLab(); void fallenSetLab(const std::string& which, const std::string& field, float v);
                      void groundLab(int g); void shutdown();
                      void testFallen(void* items); void testSnowImage(void* image); int testGroundState(); float testSnowLevelNow();
                      void testCover(bool want, double now); void bootWatch(); }
// Fix Game Weather (weatherfix.cpp, 0.13.0, EXP): the game's own weather on 1.0.2.1, unstuck (season from the story,
// weather left behind let go, timed weather ending properly). World > Time & Weather > Fix Game Weather.
namespace weatherfix { void addItems(int timeMenu); void tick(double now); bool on(); void logState(); void letGoNow(); void shutdown();
                       void testUseImage(void* base); void holdSeason(int rank);
                       int missionNow(); }  // 0.13.1: 1 a mission or activity runs, 0 none, -1 can't tell (not 1.0.2.1)
// No Restricted Areas (World > Restricted Areas, EXP): the neighbourhood's limits on you lifted (src/restricted.cpp)
namespace restricted { void addItems(int worldMenu); void tick(double now); void off(); void shutdown(bool processExit); }
namespace world     { int buildWorld(int timeM); int buildTime(); int buildMission(); void tick(double now); void reset(); void labArea(float r, uint32_t flags); }
namespace freecam {
int buildMenu();
void tick(double now, float dt);
void drawHud();
bool active();
void setActive(bool on);
void ghost(bool on);
bool ghostOn();
bool position(Vector3* out);  // camera position while active
void recoverAfterReload();
}  // namespace freecam
// Spooner (spooner.cpp, 0.12.0, by Kyuhl, pull request #106; first released as the Spooner addon): Menyoo-style placing
// of objects, vehicles and peds from a free camera.
namespace spooner {
int buildMenu();
void tick(double now, float dt);  // after freecam::tick
void drawHud();
bool active();
void off();                       // leave Spooner Mode now
void recoverAfterReload();
void shutdown();                  // DllMain detach: the game window's messages stop coming to us (no natives)
bool browserShown();              // 0.12.0: the object browser is open (Spooner Mode on, the menu closed)
}  // namespace spooner
// Noclip: fly you (or the vehicle you're in) through everything; really moves you (noclip.cpp).
namespace noclip {
void toggleRow(ui::Menu& m);  // Noclip, Noclip Speed, Noclip Transparency rows (Player menu)
void tick(double now, float dt);
void drawHud();
bool active();
void setActive(bool on);
void off();                   // switch off at once
void recoverAfterReload();
}  // namespace noclip
// First Person: the game's own first-person view (firstperson.cpp). Build 1.0.2.1 only, checked and guarded.
namespace firstperson {
bool supported(std::string* why = nullptr);
bool on();
void set(bool want);
int mode();                     // the game's current view: 0 third person, 2 first person, -1 unknown
std::string status();
void rows(ui::Menu& m);         // First Person, First Person In Vehicles, First Person View (Player menu)
void tick(double now);
void off();                     // switch off and put the game's camera back
void shutdown();                // DllMain detach: put the game back, nothing else
void lab(const std::string& sub);
}  // namespace firstperson
// Named places in Leonida from locations.txt: search, region, category, nearest; teleport, fix and calibrate (locations.cpp).
namespace locations {
void load();
int buildMenu();
int menuId();
bool teleportTo(const std::string& idOrName);  // the menu's teleport, by id (L1234) or exact name (lab, simulator)
std::vector<std::string> ids(const std::string& category);  // every id, or those of one category (lab tpcheck)
// lab tpcheck: teleport to each place of a category (part of its name, "" for all; or one id), stand 1.5 s, and log
// whether you landed and stayed on top. Worker fiber only. Returns the summary line.
std::string check(const std::string& category, int first, int count);
// Places whose name or area contains `query` (all when empty), nearest `from` first, at most `max` (Auto Drive).
struct Place { std::string name; Vector3 pos; };
std::vector<Place> find(const std::string& query, const Vector3& from, size_t max);
}  // namespace locations
namespace bookmarks {
int buildMenu();
void load();
void rememberSpot();  // call right before a teleport of the player: Undo Last Teleport comes back here
void undo();          // Undo Last Teleport
void forgetLastSpot();  // the teleport didn't happen after all (you were put back): drop its undo entry
std::vector<locations::Place> list();  // your saved spots, in order (Auto Drive)
void tickHotkeys();   // UI fiber, every frame: the Teleport to Waypoint and Undo Last Teleport hotkeys
}  // namespace bookmarks
// Teleports that land you safely (teleport.cpp): you're held still while the spot's collision streams in, put on the
// ground (or the water surface), and watched for a moment in case you sink through. Everything that crosses the map
// goes through here: Locations, Teleport to Waypoint, bookmarks, Go to Coordinates, Undo Last Teleport.
namespace teleport {
enum class Mode {
    Ground,  // find the ground under to.x, to.y (to.z, when above 1, is a hint of the height there)
    Exact,   // go to exactly `to` (a spot you stood on): held there until its collision has loaded
};
struct Request {
    Vector3 to{};
    Mode mode = Mode::Ground;
    std::string label;          // "Teleported to <label>"
    bool heading = false;       // face headingRad on arrival
    float headingRad = 0.f;
    bool remember = true;       // Undo Last Teleport comes back to where you were
    bool quiet = false;         // no "Teleported to" notification (the log line is still written)
    bool onSurface = false;     // Exact: to.z is a floor (a hotel's door, #84): the mover's own height above it is added
    bool street = false;        // Ground: a roof gives way to the street beside the building (a Locations place's pin, #84)
    bool streetBelow = false;   // street: a walkable roof (the safe spot is on it) is asked again from below; not on hills
};
struct Result {
    bool ok = false;     // landed (false: nothing solid there, you were put back where you started)
    bool water = false;  // on a water surface
    float ground = 0.f;  // the ground stood on (Exact: the spot's height; a roof that gave way: the street)
    float z = 0.f;       // where the entity was put
    int ms = 0;          // how long finding the ground took
};
bool go(const Request& r);  // posts the job; false (and says why) when it can't start
Result land(Request r);     // the job itself: worker fiber only (waits). lab tpcheck uses it directly
bool busy();
void tick(double now);      // UI fiber, every frame: the watch after a landing
}  // namespace teleport
// Hook-side callers (game.cpp, peds.cpp) pass the hook's entity type.
namespace bodyguards {
inline bool isBodyguard(const Entity& e) { return isBodyguard(toHandle(e)); }
}  // namespace bodyguards
namespace settingsm {
int buildMenu();
void load();
void save();
void rebindHotkey(ui::Hotkey h);        // press the new key for h (Esc: no key; Backspace cancels), as in Settings > Hotkeys
std::string hotkeyValue(ui::Hotkey h);  // "End", "F4 (auto) / RB+Left", "- / LB+Down", "-" (none)
void clearHotkey(ui::Hotkey h);         // its key back to automatic, no pad combo (Right on a hotkey row)
// 0.13.0: a feature's own hotkey row on its page ("Noclip Hotkey"): Enter picks the key or pad combo, Right clears it,
// its value the key in effect; the same hotkey as on Settings > Hotkeys.
void hotkeyRow(ui::Menu& m, ui::Hotkey h, const char* label);
// A key or pad combo a hotkey has, or ViceHook's reload or console key: who names it. For Key Bindings.
bool hotkeyUses(int vk, std::string* who);
bool hotkeyUsesPad(int combo, std::string* who);
}  // namespace settingsm
// ============================================================================================
//  Theme Studio (studio.cpp, 0.13.5): Settings > Appearance > Theme Studio. Your own copy of a theme, changed live from
//  the menu and kept in its own folder (themes\<name>\theme.ini), every key the themes have, Undo and Redo.
// ============================================================================================
namespace studio {
int buildMenu();          // its pages (Settings builds them); the Theme Studio page's id
void tick(double now);    // UI fiber, every frame (ui::tick): saving a second after the last change, Ctrl+Z / Ctrl+Y
void flush();             // writes a change still waiting (Unload the engine)
}  // namespace studio
// Key Bindings (keybinds.cpp, 0.11.0; Gamen0ut's #109): any key, a combination such as Alt+E, or two pad buttons run a
// menu row with the menu closed. UI fiber.
namespace keybinds {
void load();
int buildMenu();          // Settings > Key Bindings
void tick(double now);    // after ui::tick: this frame's keys and pad
// A binding has this key (with these modifiers; -1: with any) or this pad combo: who names it ("Alt+E runs God Mode").
// For the hotkeys and ViceHook's reload key, which can't share a key with a binding.
bool keyUsed(int vk, int mods, std::string* who);
bool padUsed(int combo, std::string* who);
int padCombos(int* out, int max);  // 0.13.0: the bindings' pad combos (for the combo guard, ui.cpp)
}  // namespace keybinds
// Remember Options (remember.cpp, 0.11.0, from Gamen0ut's #59): the menu's values kept in settings.ini and restored at the
// next start. UI fiber.
// The update check (updates.cpp, 0.11.0): the latest release's tag from the project's website, else GitHub, once a start on
// a background thread; the banner's version turns green (up to date) or red (an update is out, with a notification).
namespace updates {
enum class State { Unknown, UpToDate, Outdated };
bool& enabled();              // Settings > Advanced > Check for Updates (update_check)
void tick(double now);        // UI fiber: starts the check a few seconds in, reads its answer
void checkNow();              // check again (the row's action)
State state();
std::string latestText();     // "v0.12.0-alpha", or "" before an answer
std::string status();         // the row's value: "v0.10.2-alpha (up to date)", "checking...", "couldn't check"
bool newer(const std::string& a, const std::string& b);  // version a after b (tests)
bool valid(const std::string& tag);
}  // namespace updates
namespace remember {
bool& enabled();          // Settings > Remember Options
void setEnabled(bool on);
void load();              // settings.ini, before the menus are built
void snapshotDefaults();  // after the menus are built: every static row's value is its default
void changed();           // a row changed in the menu (ui.cpp): write soon
void eachKey(const std::function<void(const std::string&)>& fn);  // every saveable row's key (built pages): for checks
void pageBuilt(int id);   // a dynamic page built its rows (ui.cpp): the first build gives their defaults
void forget();            // Settings > Forget Remembered Options
int count();              // remembered options in settings.ini
void tick(double now);
}  // namespace remember
// Sandbox (sandbox.cpp, 0.12.0, by Gamen0ut, pull request #174; asked for in issue #126): Shockwave, Force Field, Gravity
// Inverter, Vehicle Gun, Car / Ped Rain, Meteor Shower, Ejector Seat, Tornado, Black Hole, Telekinesis, Fire Trail, Freeze /
// Gravity Gun, Chain Explosions, Zombie Mode, Super Punch, Dash, Ignition Touch, Ragdoll Gun, Money Gun, Earthquake,
// Low-Gravity Cars, Ground Slam. UI fiber.
namespace sandbox { int buildMenu(); void tick(double now); void reset(); void recoverAfterReload(); }
namespace selftest  { void tick(double now); }
namespace lab       { void tick(double now); }
namespace anims     { int buildMenu(); }  // scenario animations (animations.cpp)
namespace weapons  {
int buildMenu();
std::vector<uint32_t> carriedList(const Ped& p);  // the weapons on p's body (what its wheel shows)
bool giveTo(const Ped& p, uint32_t weapon);        // worker fiber: one weapon onto p's body (no swap, nothing thrown)
bool longGun(uint32_t weapon);                     // carried as a long gun (rifle, shotgun, SMG...), not a handgun
bool equip(const Ped& p, uint32_t weapon);         // worker fiber: into p's hands, waiting until it's there (false: it isn't)
bool clearGuns(const Ped& p);                      // worker fiber: every gun on p's body taken off (no drops); false: some stayed
void tick(double now);
std::string inventory(const Ped& p);
void testImpact(int mode);
std::string giveWithFit(uint32_t weapon, int mode);  // lab wfit: one give with an explicit landing mode (0 keep, 1 swap, 2 store)
std::string loadoutState();                         // lab loadout: what you carry, by kind and carry class
std::string catalogLab();                           // lab wcat: every catalog weapon, accepted or not, group, carry class (0.13.0)
std::string variantLab(uint32_t mod);               // lab wvar MOD: one unique variant, the gun then its part (0.13.0)
std::string carryState(const std::string& arg);     // lab carry [on|off]
// Spawn by Hash (0.12.0): any weapon by its hash.
bool valid(uint32_t weapon);                        // IS_WEAPON_VALID (never Unarmed)
std::string label(uint32_t weapon);                 // its name, "" when the engine's list doesn't have it
void giveMe(uint32_t weapon);                       // into your hands, as the Weapons page gives (posts the job)
std::vector<std::pair<uint32_t, std::string>> findWeapons(const std::string& text, size_t most);  // by name: every word
int variantsMenu();                                 // Give Weapons > Unique Variants (the Item Spawner links to it, 0.13.0)
int variantsOf(uint32_t gun, int* count);           // one gun's unique variants page, set to that gun (*count: how many)
}
// Item Spawner (items.cpp, 0.13.0, issue #17): every item of the kinds a story character keeps, from the game's item
// catalog, into your inventory; what you have, Missing Only, and the game's collection (EXP).
namespace items {
int buildMenu();
bool known(uint32_t item);                          // in the Item Spawner's list
std::string label(uint32_t item);                   // its name, "" when the list doesn't have it
std::string detail(uint32_t item);                  // its category (and card subject or animal)
void giveMe(uint32_t item);                         // into your inventory, as the Item Spawner gives (posts the job)
std::vector<std::pair<uint32_t, std::string>> findItems(const std::string& text, size_t most);  // by name: every word
std::string scanLab();                              // lab items: the collection's answer for every item, your records
std::string giveLab(uint32_t item, bool mark);      // lab igive HASH [mark]: worker fiber
extern std::function<bool(uint32_t item, int count, std::string* why)> simGive;  // the simulator's give (no game task there)
const int& testAmount();                            // the simulator: the Amount row's value
}
// A story character's inventory, walked (inventory.cpp, 0.13.0): the weapons page and the Item Spawner.
// Research (nativewatch.cpp, 1.3.2): Settings > Research > Record the Game's Natives: the natives game scripts call while it's
// on, the rare ones written to ViceHook.log when it's switched off (how the game saves an outfit into a wardrobe slot).
// Any Hair Colour (haircolour.cpp, 1.3.2): every colour set the game has, on any hair of Jason or Lucia (their own story
// hair too), and the nearest one to a mixed colour. Wardrobe > Hair & Body.
namespace facemesh {
// 1.3.3: the nose, lips and brows sliders, on the played character's own head model in the game's memory
void tick(double now);  // UI fiber, every frame (nothing while those sliders are all 0)
int searches();         // 1.3.9: how often the game's memory was searched for the lead's own head this session
#ifdef OBM_TEST
bool selfTest(std::string* why);
double testSearchGap(int missed);
#endif
}  // namespace facemesh
namespace haircolour {
bool supported();
void rows(ui::Menu& m);
void tick(double now);  // UI fiber, every frame
bool gameOwn(int lead);  // 1.3.3: Any Hair Colour back to the game's own for lead 0 Lucia / 1 Jason (true: one was on)
int placeKind(uint32_t place);  // 1.3.6: 0 the head's hair (and colour), 1 beard, brows, chest hair (and colour), -1 neither
// 1.3.8: a colour from the Wardrobe's colour lists went on for lead (t 0 the head's hair, 1 facial hair and brows): the
// sliders' colour for it is let go, so the last choice of the two is the one drawn (true: one was on)
bool pickerChose(int lead, int t);
// 1.3.9: the sliders' choice in a save: the two colour sets' names (hair, facial hair; 0 the game's own), and back again
void chosen(int lead, uint32_t* hair, uint32_t* facial);
void choosePair(int lead, uint32_t hair, uint32_t facial, const char* why);
// 1.3.9: the colour set the game draws on the head's hair now (0 unknown); and the one a save was drawn in, put on the hair
// two seconds after it went on if the game draws another by then (0: none, or let go of).
uint32_t drawn(int lead);
void seenAs(int lead, uint32_t set, const char* why);
// 2.0.0 beta 10, for hairfollow.cpp: a set drawn on p's head hair when no slider colour is (0: the game's own again), the sets the
// game itself gave that hair, and how far two sets are apart to the eye (about 2: just seen)
void follow(const Ped& p, uint32_t set);
uint32_t following(const Ped& p);
bool gameSets(const Ped& p, std::vector<uint32_t>* out);
double setsApart(uint32_t a, uint32_t b);
}  // namespace haircolour
// 2.0.0 beta 10: somebody else's way of walking on the one you play (walkstyle.cpp), kept for Jason, Lucia and each ped of your own apart
namespace walkstyle {
bool works();                                       // this copy of the game is known
uint32_t setFor(uint64_t model);                    // the name of that model's walk (0: none, or not known)
uint64_t picked(std::string* name);                 // whose walk the one you play has (0: their own)
bool on();                                          // it's on them this moment (not with a weapon out and the like)
void pick(uint64_t model, const std::string& name);  // 0: their own
void setPedOn(bool (*ped)(int lead));                // beta 23: does that lead have their ped's look on? It walks its own way
void tick(double now);
}  // namespace walkstyle
namespace hairfollow {  // 2.0.0 beta 10: a colour of the Wardrobe's list shows on every hairstyle
void tick(double now);
void built(const Ped& p, const std::vector<metaped::Worn>& on);  // worker: p was just built as a whole with these on
}  // namespace hairfollow
// Clothing Scan (clothes_scan.cpp): what the game's people wear, into a file to send. Only in test builds: the build says so
// (/DOBM_CLOTHES_SCAN, .github/workflows/ci.yml), so a release never has it.
#ifndef OBM_CLOTHES_SCAN
#define OBM_CLOTHES_SCAN 0
#endif
#if OBM_CLOTHES_SCAN
namespace clothesscan { int page(); bool on(); void set(bool want); void tick(double now); }
#endif
namespace research {
bool* on();
bool recording();
void tick(double now);  // UI fiber, every frame
}  // namespace research
namespace inv {
struct PartRec {
    alignas(16) uint8_t b[128] = {};
    uint32_t u32(int o) const { uint32_t v; memcpy(&v, b + o, 4); return v; }
    uint32_t item() const { return u32(0x10); }
    uint32_t slot() const { return u32(0x24); }
    uint32_t kids() const { return std::min<uint32_t>(u32(0x38), 8192); }
};
struct Found { uint64_t guid[2] = {}; uint32_t slot = 0, parentItem = 0; bool worn = false; };
bool recOf(int inv, const uint64_t guid[2], PartRec* r);                 // INVENTORY_GET_INVENTORY_ITEM
bool childOf(int inv, const uint64_t guid[2], uint32_t i, PartRec* r);   // its i-th child
bool rootOf(int inv, uint64_t root[2]);                                  // climbed to from the wardrobe (or the wallet)
bool characterNode(const Ped& p, int inv, uint64_t out[2]);              // the ped you are's own node (Jason, Lucia)
bool findUnder(int inv, const uint64_t from[2], uint32_t item, Found* out, uint32_t slot = 0, int* count = nullptr);
bool findMine(const Ped& p, int inv, uint32_t item, Found* out);         // anywhere under your character node
// How many of each item you have: under your character node, and the inventory's top level (memberships). False: not
// a story character, or the inventory can't be read. *nodes: records read.
bool counts(const Ped& p, std::unordered_map<uint32_t, int>* out, int* nodes = nullptr);
}  // namespace inv
// Vehicle pictures (vpreview.cpp, 0.13.0): the game's own picture of the selected vehicle, in a card beside the menu.
namespace vpreview {
void init();        // registers the card for vehicle rows
bool* enabled();    // Vehicle Spawner > Vehicle Pictures
void shutdown();    // DllMain detach: its thread stops (no natives)
}
// Weapon customization (weaponmods.cpp, 0.13.0): the parts on a gun Jason or Lucia owns, and parts fitted the game's way.
namespace wmods {
struct Part { uint32_t item = 0, slot = 0, owner = 0, rootSlot = 0; bool fitted = false; int depth = 0; uint64_t guid[2] = {}, parent[2] = {}; };
struct Gun { int inv = -1; uint32_t weapon = 0, slot = 0; uint64_t guid[2] = {}; std::vector<Part> parts; int copies = 0, copy = 0; std::string copyText; };
bool readGun(const Ped& p, uint32_t weapon, Gun* g, std::string* why = nullptr);  // why: "inventory" / "gun"
const Part* partIn(const Gun& g, uint32_t slot);                                   // what a slot holds (fitted first)
const Part* basePart(const Gun& g);                                                // its base part (parts hang under it)
std::string fit(const Ped& p, uint32_t weapon, uint32_t part, uint32_t slot, std::string* how = nullptr);  // worker fiber
void redraw(const Ped& p, uint32_t weapon);  // worker fiber: the gun, if in your hands, put away and drawn again (its new parts shown)
std::string takeOff(const Ped& p, uint32_t weapon, const uint64_t guid[2]);       // worker fiber
std::string treeLab();
std::string fitLab(uint32_t part, uint32_t slot);
int buildMenu();                     // Weapons > Customize Weapons
void tick(double now);               // No Spread / No Recoil (Gamen0ut's #242)
void shutdown();                     // DllMain detach: the game's spread and recoil values back (no natives)
bool* noSpread();
bool* noRecoil();
int* tunePct(int which);             // Gunplay: 0 Spread, 1 Bloom, 2 Bloom per Shot, 3 Recovery (percent of the game's)
void gunplayRows(ui::Menu& m);       // the Gunplay rows (Bullets & Gun Modes and Customize Weapons)
bool customizable(uint32_t weapon);  // it has parts or finishes in the catalog
// A weapon's setup 1:1 (0.13.0, Saved Loadouts and Saved Weapons): its base part (the standard one, or a unique variant's)
// and every part and finish slot of the catalog with what it holds (0: empty).
struct Kit { uint32_t weapon = 0, base = 0; std::vector<std::pair<uint32_t, uint32_t>> slots; };
bool readKit(const Ped& p, uint32_t weapon, Kit* out);           // false: not owned / not a story character
int applyKit(const Ped& p, const Kit& k, int* failed = nullptr);  // worker fiber: slots changed; *failed: not taken
std::string kitText(const Kit& k);                               // "3 parts, 2 finishes" for a row
std::string encodeKit(const Kit& k);                             // "WEAPON:BASE:slot=part,..." (hex)
bool decodeKit(const std::string& s, Kit* out);
extern std::function<bool(uint32_t part, const uint64_t parent[2], uint32_t slot)> simFit;  // the simulator's transaction
}  // namespace wmods
// Weapon carry limits and classes (carry.cpp): the game's 2 long guns / 2 handguns / 1 melee. Raising the limits is lab research only.
namespace carry {
constexpr int kMost = 50;  // the game's own ceiling for long guns and handguns
struct Limits { int inventory = 0, longGuns = 0, handguns = 0, third = 0; };
bool supported(std::string* why = nullptr);
bool read(const Ped& p, Limits* out);        // false: not build 1.0.2.1, not a character inventory, or no player
int weaponClass(uint32_t weapon);            // the game's carry class: 3 long gun, 2 handgun, 1 one-of-a-kind (melee), 0 not limited; -1 unknown
bool raise(const Ped& p, int to = kMost);    // only ever raises; true when all three are at least `to`
bool restore(const Ped& p);                  // back to 2 / 2 / 1 with plain writes (nothing carried is taken away)
}  // developer command file (lab.cpp)
// Clothing, hair and cosmetics of the story characters, through their inventory (wardrobe.cpp).
namespace wardrobe {
std::vector<uint32_t> nearPieces(uint32_t item, int gender);  // 1.3.9: the ones like it in the game's own lists (Dark Brown 2 for Dark Brown 1), nearest first
struct Owned { uint32_t item = 0, slot = 0; bool worn = false; uint64_t guid[2] = {}; };
struct Contents { int inv = -1; uint32_t characterSlot = 0; int male = -1; uint64_t wardrobe[2] = {}; std::vector<Owned> items; };
int inventoryOf(const Ped& p);                                        // -1: not a story character
// worker fiber: the character you are (Jason / Lucia) dressed from their wardrobe, in place (Wear Their Look > Revert).
// keepStory false: an outfit the game holds for them (a mission outfit, or one it composed while they wore someone's look)
// is cleared first (kept for Restore Story Outfit), so the game's next dressing is the wardrobe too.
bool dressFromWardrobe(bool keepStory = true);
std::vector<uint32_t> wornItems(bool* ok = nullptr);  // what the wardrobe of the lead you are says they wear (items); *ok: it could be read
size_t pinCount();                  // 1.3.9: kits kept loaded for pieces picked from the lists (at most 24)
uint32_t heldOutfit();              // the outfit the game holds for the lead you are now (0 none)
void clearHeldOutfit();             // the outfit the game holds for the lead you are cleared (kept for Restore Story Outfit)
// 0.13.1: what p shows now kept as the outfits the game holds for story character `character` (Jason 0x072B3FF4, Lucia
// 0xD058819F), which it dresses them from after a load (#159's Keep In Save). Worker fiber; false: not kept (said in why).
bool keepInSave(const Ped& p, uint32_t character, std::string* why = nullptr);
// 1.3.2: what p (Jason or Lucia) wears now saved as one of the game's saved outfits, in wardrobe slot n (1 to 10, the
// wardrobe's order); whatever that slot held is replaced. Worker fiber.
bool saveToGameSlot(const Ped& p, int n, std::string* why = nullptr);
uint32_t savedSlot(int n);
bool saveIntoSlot(const Ped& p, uint32_t slot, std::string* why = nullptr);  // the same, into the slot with that hash
uint32_t wornSavedSlot(const Ped& p);
// 1.3.2: p's clothes as a new saved outfit in the game's wardrobe, in its first free slot, named "Outfit" and numbered
// the way the game numbers its own. The number given (0 the first), -1 when not saved (why says why). Worker fiber.
int saveAsNewOutfit(const Ped& p, std::string* why = nullptr);
// 1.3.3 (Jamie Cross): -1 when p wears pieces that aren't the character's own (the game would drop the saved outfit and
// keep its slot taken; why says which), else how many catalogue pieces were put in their inventory first. Worker fiber.
int readyForGameSave(const Ped& p, std::string* why = nullptr);
// 1.3.8: Story and Mission Outfits (Try), 1.3.7, is gone: in a 1.3.7 log the game refused every Pool Boy piece (the give
// dropped each one and the booking found no slot for it), so pieces outside the game's clothing lists can't be owned.
// 1.3.3: the 11 saved-outfit slots (n 1-11, 6 the one the wardrobe never lists). state: 0 empty, 1 an outfit the wardrobe
// shows, 2 a name with no clothes, 3 clothes with no name, 4 something in the never-listed slot. ours: this menu saved it.
struct GameSlot { int n = 0; uint32_t key = 0, label = 0, number = 0; int pieces = 0, state = 0; bool worn = false, hidden = false, ours = false; };
std::vector<GameSlot> gameSlots(const Ped& p, std::string* why = nullptr);  // worker fiber; empty: not read
bool clearGameSlot(const Ped& p, uint32_t key, std::string* why = nullptr);  // worker: a slot the wardrobe can't show, emptied  // 1.3.2: the game's saved outfit p wears now (its slot), 0 none
void askFor(const Ped& p, const std::vector<metaped::Worn>& pieces);  // 1.3.9, worker: their files, all together, so they're in by the time they go on
int dressOverLook(const Ped& p, const std::vector<metaped::Worn>& add, const std::vector<uint32_t>& off);  // worker: 0.13.1, changes to a look on again
uint32_t heldOutfitOf(uint32_t character);                   // _GET_PERSCHAR_OUTFIT: the outfit the game holds for them (0 none)
void setHeldOutfitOf(uint32_t character, uint32_t outfit);   // _SET_PERSCHAR_OUTFIT
void stayUndressedOff(const char* why);  // Stay Undressed off (Restore dresses them as they were)
void recordHeld(bool on);           // off while a look comes off: the outfit the game holds then isn't kept as a story outfit
bool load(const Ped& p, Contents* out, std::string* why, int who = -1); // what a story character owns and wears (who: 1 Jason, 0 Lucia)
int equip(int inv, const uint64_t guid[2], bool on, uint32_t reason = 0);                  // put on / take off an owned item
// 2.0.0, Solace Clothing Studio (studio.cpp): the shops' clothes for a lead's shelves, and what was picked there put on them.
struct StudioItem { uint32_t id = 0; uint16_t cat = 0, name = 0; std::string kind; bool found = false; };  // found: no shop sells it (a reward, a story piece, never for sale)
bool studioItem(uint32_t id, StudioItem* out);        // false: no piece of the shops' lists
std::vector<StudioItem> studioItems(bool male);       // every garment and accessory of theirs
struct ShapeCount { std::vector<uint32_t> items; size_t rows = 0, kept = 0, listed = 0, found = 0, nameless = 0, all = 0; };
ShapeCount testShapes();
bool studioBookable(uint32_t id);                     // the wardrobe has a place for it
// 2.0.0 beta 20, Solace Hair Salon and Solace Tattoo Parlor (salon.cpp): the pieces of our own Hair and Tattoos lists, and one of them on somebody,
// the way those lists put it on. slot: where the game says it goes (0: not known).
struct SalonPiece { uint32_t id = 0, pack = 0; std::string list, group, label; uint32_t slot = 0; };
std::vector<SalonPiece> salonPieces(bool ink, bool male);
std::vector<uint32_t> salonPacked();              // 2.0.0 beta 24: those of them only people have, for both, sorted
std::string salonLabel(uint32_t id);
int buildMenu();
void tick(double now);
void testWear(uint32_t id);  // lab: the menu's wear path
// Spawn by Hash (0.12.0): any piece by its item hash.
void stopLooking();                            // 1.4.1: the search for somebody who wears a picked piece ends now (you save, say); nothing has changed by then
int scanKind(const metaped::Worn& x);         // 1.4.1: 1 a garment or accessory, 0 in a place nothing is known of, -1 the body, hair, colours, makeup, tattoos, skin
int listed(uint32_t item, uint32_t pack);     // 1.4.1: 2 in our lists (its other items too), 1 only in another variant, 0 not at all
#if OBM_CLOTHES_SCAN
std::set<uint32_t> nobodys();                 // the pieces of our lists nobody is known to wear
int whoWears(uint64_t model, std::set<uint32_t>* left, std::vector<uint32_t>* found);  // worker: those of `left` the game knows while model's kit is in; -1 its kit can't be asked for
#endif
int itemKind(uint32_t id);                    // 1 catalog piece, 2 Extra Pieces, 0 unknown to the engine (the game may still have it)
std::string itemLabel(uint32_t id);           // its name, "" when the engine doesn't know it
std::string itemGroup(uint32_t id);           // its category ("Eyewear"), "" when unknown
void wearItem(const Ped& p, uint32_t id);     // Jason / Lucia you control: their wardrobe; anyone else: their live look (posts the job)
void takeOffItem(const Ped& p, uint32_t id);  // the same, off
std::vector<std::pair<uint32_t, std::string>> findItems(const std::string& text, size_t most);  // by name: every word
bool isStoryCharacter(const Ped& p);      // p is Jason or Lucia (the Wardrobe's own test)
void wearOn(const Ped& p, uint32_t id);   // one catalog piece onto any ped's live look (posts the job)
void testRemove(uint32_t id);  // the menu's take-off path (simulator)
// Clothing for any ped (0.10.0, GitHub issue #1): the Ped Clothing page, and whose clothes it changes.
int pedClothingMenu();
int menuId();  // 1.3.2: the Wardrobe page buildMenu made (-1 before)
void pedClothingFor(const Ped& p, const std::string& who);  // who: shown name ("" = the model's name)
// The live pages' jobs on a given ped (lab, simulator): each posts a job, like the rows.
void testPedWear(const Ped& p, uint32_t id);
void testPedTakeOff(const Ped& p, uint32_t id);
void testPedStrip(const Ped& p);
void testWearTheirs(const Ped& p);
void testPedRestore(const Ped& p);
void testPedKeep(const Ped& p, bool on);
bool testPedSaveOutfit(const Ped& p, int slot);
std::string testPedOutfitValue(const Ped& p, int slot);  // outfit slot `slot` as saved in outfits.ini ("" none)
void testSelfWearOutfit(int slot);                        // Wear Outfit on you, from the Wardrobe as a model
void testPedWearOutfit(const Ped& p, int slot);
void testDressLikeMe(const Ped& p);
int testPedState(const Ped& p, int what);  // 0 saved pieces (-1 none), 1 pieces the engine put on, 2 peds with state
void testPedLook(const Ped& p, int index);  // Character Looks: look `index` of its model on the ped (posts the job)
// Saved NPCs (Peds, 0.10.1): people saved with their model and exact outfit, the Outfits way, in the engine\saved_npcs.ini.
constexpr int kSavedNpcs = 20;                             // slots at first; Add More Slots adds 10 (0.11.0)
int savedNpcSlots();                                       // how many slots there are now (saved_npcs.ini count)
void addSavedNpcSlots();                                   // 10 more, up to 200
bool saveNpc(const Ped& p, int slot, std::string* what);  // worker fiber (waits); slot 1..savedNpcSlots(); what: who and what was saved, or why not
uint64_t savedNpcModel(int slot);                          // 0: the slot is empty
std::string savedNpcSummary(int slot);                     // "Name: 12 pieces", "" when empty
std::string savedNpcLabel(int slot);                       // "Name, look 12" for the row's value, "" when empty
void dressSavedNpc(const Ped& p, int slot);                // worker fiber: p (of the slot's model) in the saved outfit
void becomeSavedNpc(int slot);                             // worker fiber: you become the slot's model, in its outfit
bool clearSavedNpc(int slot);                              // empties the slot (false: saved_npcs.ini couldn't be written)
void wearCharacterLook(const Ped& p, int index);  // worker fiber: look `index` of p's model on p (Character Looks)
void becomeInLook(uint64_t model, int index);     // worker fiber: you become `model`, in its look `index`
void becomeCopyOf(const Ped p);                            // worker fiber: you become a copy of p (its model and outfit); p stays
int testPedLastLook(const Ped& p);          // the look the engine last put on it (-1 none since)
std::string testStoryOutfit();                         // what Save Current As Outfit saves for Jason / Lucia
void testApplyStoryList(const std::string& list);      // Wear Outfit with that list (posts the job)
void testRestoreStoryOutfit();                         // Restore Story Outfit (posts the job)
// The restore failsafe's side (failsafe.cpp, 0.12.0).
bool buildKey(const Ped& p, uint32_t item, metaped::PieceKey* k);  // a key for a piece whose record holds none (the Wardrobe's key builder)
bool wearExactly(const Ped& p, const std::vector<metaped::Worn>& want, const std::string& who, std::vector<metaped::Worn>* left);  // worker: 1:1
}
// The live look of any ped through the game's MetaPed code (metaped.cpp, 0.9.2, issue #13): its component categories,
// and clothes off the ped you control. Build 1.0.2.1 only: signature-checked, every call guarded, off after a fault.
namespace metaped {
struct StripResult {
    bool ok = false;                  // the removal ran (or there was nothing to remove)
    bool base = false;                // the ped has both body layers (basetops, basebottoms): clothing can come off
    bool baseKept = true;             // and they're still there afterwards
    bool bodyAssumed = false;         // no body layers listed, but the caller knows the body is there (a story character)
    std::vector<uint32_t> seen;       // every category the ped had before (for the log)
    std::vector<uint32_t> requested;  // the categories sent for removal
    std::vector<uint32_t> removed;    // gone at the last look (about 4 s later)
    std::vector<uint32_t> returned;   // back again at the last look
    std::vector<uint32_t> leftOn;     // clothing left on a ped with no body under it
    std::string why;                  // when !ok
};
struct Component { uint32_t cat = 0; uint64_t def = 0; };  // a category, and which piece fills it (its definition)
bool supported(std::string* why = nullptr);
bool read(const Ped& p, std::vector<uint32_t>* categories, std::string* why = nullptr);  // the ped's component categories now
bool look(const Ped& p, std::vector<Component>* components, std::string* why = nullptr);  // and which piece is in each
bool differs(const std::vector<Component>& a, const std::vector<Component>& b);          // a piece came, went or changed
std::vector<uint32_t> cats(const std::vector<Component>& components);
int clothing(const std::vector<uint32_t>& categories);  // clothing and accessory categories in it (what Take Off Everything takes)
bool canDress(std::string* why = nullptr);
// The game dresses p in these items, in place, as one look (none: in its own record of its look); asynchronous.
bool dress(const Ped& p, const std::vector<uint32_t>& items, std::string* why = nullptr);
// 0.13.1: the look p wears now built again as a whole, so the game hides the body under the clothes it wears now; asynchronous.
bool rebuild(const Ped& p, std::string* why = nullptr);
bool remove(const Ped& p, const std::vector<uint32_t>& categories, std::string* why = nullptr);
StripResult plan(const std::vector<uint32_t>& categories, bool bodyKnown = false);  // what would come off (requested, base, leftOn): no game calls
StripResult strip(const Ped& p, bool bodyKnown = false);              // worker fiber (waits ~4 s): every clothing category off, then checked
// One piece onto any ped (0.10.0, GitHub issue #1): the game's 12-byte item key for that ped's body, loaded, then put on.
struct PieceKey { uint64_t lo = 0; uint32_t hi = 0; int gender = -1; };
bool canWear(std::string* why = nullptr);
// pack 0: the item's default pack (0x44E21C90); another pack keeps a piece from the game's own packs.
bool pieceKey(const Ped& p, uint32_t item, PieceKey* out, std::string* why = nullptr, uint32_t pack = 0);  // false: no such piece for this body
// Every piece on the ped: its item and category, and its key when the game's record of it holds a valid one (keyAt >= 0).
struct Worn { uint32_t item = 0, cat = 0; uint64_t def = 0; PieceKey key; int keyAt = -1; bool picked = false; };  // picked (1.3.9): of a save: put on from a list, not what they came with
bool worn(const Ped& p, std::vector<Worn>* out, std::string* why = nullptr);
// The raw bytes behind every piece (lab `mped raw`, 0.12.1): the component's entry (0x28 bytes), the record the entry points to
// (0x60 bytes) and the piece's definition (0x60 bytes). For pieces whose record holds no key `worn` can read.
struct RawPiece { uint32_t item = 0, cat = 0; uint64_t def = 0, rec = 0; uint8_t entry[0x28] = {}; uint8_t record[0x60] = {}; uint8_t definition[0x60] = {}; bool haveRecord = false, haveDef = false; };
std::string rawDiff(const RawPiece& a, const RawPiece& b);  // 1.4.1, for the log: which bytes of the entry and record differ (the first 8)
bool rawPieces(const Ped& p, std::vector<RawPiece>* out, std::string* why = nullptr);
uint64_t buildMark(const Ped& p);  // 1.3.9: the look on p as the game holds it now, as one number (0 can't be read): the same, not built again
bool removeItem(const Ped& p, uint32_t item, std::string* why = nullptr);  // one piece off by its item (RemoveMetaPedItem), any ped
int bodyGender(const Ped& p);              // the gender value the game builds this body's item keys with (-1 unknown)
uint64_t pedObject(const Ped& p);          // the ped's object (CPed*) from its reference; 0 when unknown (Body Shape)
bool buildPart(uint32_t category);         // of the body parts, the ones only a fresh build changes: head, body layers, full body (0.11.1)
bool bodyPart(uint32_t category);          // body layers, head, eyes, teeth, lashes, nails, a story model's skin tone and make-up: never listed or taken off
bool hair(uint32_t category);              // hair and beards (a ped's own hair may have no key: only replaced, never just taken off)
bool listable(uint32_t category);          // clothing, accessories, hair and beards: a piece in it can be listed and taken off without baring the body
unsigned coverage(uint32_t category);      // 1.3.9: what a garment covers: 1 the top, 2 the legs, 4 the feet, 8 a layer over a top; 0 none
bool covers(uint32_t category);            // clothing that covers the body (only taken off a ped with a body under it)
int itemFits(uint32_t item, int gender);   // 1: the item has a version for that body (the game's key builder), 0 no, -1 unknown
int pieceLoaded(const PieceKey& k);                                  // 1 loaded, 0 not yet, -1 unavailable
bool requestPiece(const PieceKey& k, std::string* why = nullptr);    // ask the game to load it (nothing waits in the game)
// 1.3.2: the content tag a piece needs switched on (clothes made for another body); off again at unload.
void allowPiece(uint32_t item, uint32_t variant = 0);
void tagsOff();
bool tagsReady();  // 1.3.8: our own unlock of other bodies' pieces can run (checked once, logged once)
#if !(defined(_WIN32) && defined(_MSC_VER))
// 1.3.8, the simulator as a game with no other mod loaded: a tagged piece has no key until its content tag is switched on;
// clearing simTagsOn is the game refilling the switched-on set from the played body's own pieces
extern std::set<uint32_t> simTagged, simTagsOn;
extern int simTagSwitches;
extern bool simOn;
#endif
bool wearPiece(const Ped& p, const PieceKey& k);                     // a loaded piece on, through the game's script command
bool wearPieceAs(const Ped& p, const PieceKey& k, bool last);       // 1.3.1: the same, the command's last flag given
void removePiece(const Ped& p, uint32_t item);                       // an item off, through the game's script command
bool hasBody(const std::vector<uint32_t>& categories);               // both body layers (basetops + basebottoms, or a story model's bodyuppers + bodylowers)
std::string name(uint32_t category);          // "tshirts", or the hash
std::string list(const std::vector<uint32_t>& categories);
}  // namespace metaped

// 1.3.9: what a piece outside the Wardrobe's lists is (a tattoo and where on the body, makeup, a skin detail, the body's
// shape), from its place's name. places.cpp. For showing only: nothing else decides by it.
namespace places {
enum class Kind { Tattoo = 1, Makeup, Brows, Nails, Skin, Item, Shape, Body };
struct Place { std::string key, label; Kind kind; };
const Place* find(uint32_t category);  // null: a place no name is known for
inline bool ofTheBody(uint32_t category) { const Place* p = find(category); return p && (p->kind == Kind::Shape || p->kind == Kind::Body); }
}  // namespace places

// 1.3.2: what a catalog piece (a wardrobe kit) is made of, the game's own pieces (item, variant), read from a scratch
// outfit; empty when the game won't say. Worker or UI fiber (natives). kits.cpp.
namespace kits {
std::vector<std::pair<uint32_t, uint32_t>> expand(uint32_t item, uint32_t variant = 0, bool say = true);
std::vector<std::pair<uint32_t, uint32_t>> wornBy(const Ped& p);  // 1.4.1: what p wears as the game holds it (item, variant), whoever put it on
int itemCount(uint32_t collection);  // how many pieces an outfit collection holds (no collection: 0), -1 unreadable
bool usable();  // 1.3.8: the outfit pool can be read in this game (false: the code isn't one this menu knows, for the session)
bool hooked();  // 1.3.8: it's read through another module's hook (changes to the saved outfits wait for a proven read)
}
// Restore Character (Failsafe) (failsafe.cpp, 0.12.0; #149, discussion #140, #101): a restore point per lead, taken when
// a session starts and before its first change, only from a whole look (a head and a body), kept in restore_point.ini;
// and a restore from it that works when the character is invisible and nothing else brings them back.
// Reset the engine (reset.cpp, 0.12.0, issue #101 by tomycrosound): Settings > Reset the engine: every setting back to its
// default (the settings files moved to the engine\backup, the engine reloaded) and Jason and Lucia back as they were.
namespace resetobm {
int buildMenu();
void testArmReset();  // the simulator: forget a first press and a running reset
}  // namespace resetobm
namespace failsafe {
void tick(double now);                    // UI fiber, every frame: a look every few seconds until each lead's point is taken, then nothing
void beforeChange(const char* what);      // any fiber: a change to the lead you play is about to happen (the first one is kept before)
int health(const Ped& p, int w);          // lead w (1 Jason, 0 Lucia) on p: 1 head and body there, 0 missing, -1 can't tell now
bool broken();                            // the lead you play has no head or no body
void repair(int w, const Ped& p);         // worker: the head and body back on (by key, else their own look 0), bounded
bool restoreNow(int w, bool golden);      // worker: the whole restore here, in the current job (w -1: the lead you play)
void restore(int w, bool golden);         // posts the restore (one at a time)
void restoreBoth();
bool havePoint(int w);                    // a restore point is kept for lead w (1 Jason, 0 Lucia)
int restoreBothNow(bool golden);          // worker: both leads back (golden: their first good points first), ending on the one you play (or Match Body swapped you from); how many
bool* repairAuto();                       // 0.13.1: Repair Automatically (a lead found without a head or body is restored, no button)
bool savesHeld();                         // 0.13.1: the game's saves wait now (a lead isn't themselves)
bool studioHold();                        // 2.0.0, worker: the game's saves are held for the studio now (false: they can't be)
bool saveRuns();                          // 2.0.0: one is being written
void holdPauseSaves(const char* why);     // 2.0.0, every frame: the pause menu's Save too, where ViceHook can
bool pauseSavesHeld();                   // 2.0.0 beta 5: that works here, and saves are held while you're somebody else
bool saveGoing();                         // 1.4.2: one was let go with a look on, and the check after it is still to come
void testAuto(bool on);                   // the simulator: Repair Automatically on or off for a test
void testHoldModel(bool on);              // the simulator: Hold Saves While a Model on or off (0.13.1)
void saveCurrent();                       // Save Current As Restore Point
int buildMenu();                          // the page (made once; Model Changer and the Wardrobe link to it)
void testReset();                         // the simulator: a new session
// Outfit & Body Manager 1.2.0: while this says yes (a face or body swap is on), Repair Automatically leaves the
// character as it is (a swapped body read as "no body" and the restore point went on over it, mid try-on).
void setHold(bool (*holdRepair)());
// 1.2.0: called at the start of every restore (w: the lead restored), so a face or body swap is forgotten, not put back
void setOnRestore(void (*onRestore)(int w));
std::string goldenWhen(int w);            // 1.2.0: lead w's first good point, as Restore Character shows it ("none yet")
}  // namespace failsafe
// Body Shape (bodyshape.cpp, 0.10.0, Wardrobe > Body Shape): Jason's and Lucia's body sliders, size, face shape, clothes
// fit and bounce. From the Modmee Character Editor by Modmee (with its author's permission), built on the research of
// KLVS and Z-ROX; the body controls' names from SixNG by holdmysocks. Build 1.0.2.1 only, every call guarded.
namespace bodyshape {
int buildMenu();                       // the Body Shape page (linked from the Wardrobe)
int faceMenu();                        // 1.3.3: its Face Shape page (-1 before buildMenu)
float meshFace(int lead, const char* key);  // 1.3.3: a nose / lips / brows slider of the lead (1 Jason, 0 Lucia), -1 .. 1
bool supported(std::string* why = nullptr);
void tick(double now);                 // UI fiber, every frame: holds what is set (nothing when nothing is)
void off();                            // Unload the engine: the character's own body back, settings saved
void resetAll();                       // Reset the engine: both characters' own body, size, face, fit and bounce (saved)
int patchHeld(uint64_t at, const uint8_t* bytes, size_t n);  // 2.0.0 beta 18, Windows: code written over while the other threads are held. How many; -2: one is in it, nothing done; else below 0
int hookChainSelfTest(std::string* out);  // 1.3.3, Windows: the pose hook chained with another mod's, run (tests/hookchain); 0 ok
void shutdown(bool processExit);       // DllMain detach: our pose callbacks off (no game calls; waits unless the game is exiting)
void simSet(bool on, int who);         // the simulator only: the menu acts as if the game were there (who 0 Jason, 1 Lucia)
// 2.0.0 beta 19: the pose of one person on another from the waist up, every frame while it's wanted (UI fiber). weight 0: only looked at;
// hook: it's going to be used. False: it can't be said, or done (why).
struct Borrowed {
    struct Hands { float hip = 0; Vector3 left{}, right{}; } theirs, yours;
    unsigned seen = 0, done = 0;         // times the game posed them, and you with it
    int faults = 0;
    std::string why;
};
bool borrowPose(const Ped& from, const Ped& to, float weight, bool hook, Borrowed* s);
void borrowOver();
#ifdef OBM_TEST
extern std::function<bool(const Ped&, const Ped&, float, Borrowed*)> simBorrow;
#endif
void standAside();                     // 1.4.1, UI fiber: nothing of ours in the pose while tick doesn't run; the next tick sets it again
}  // namespace bodyshape
// 1.3.9 (outside.cpp): another mod that looks after the lead too, and turns them back into themselves
namespace outside {
struct Instead { uint32_t item, cat; metaped::Worn with; };  // with.item 0: left off
bool sharedKind(uint32_t cat);                    // lashes, brows and the colours: the kinds many people share
void read(bool now = false);                      // what other mods' own records of worn looks say (read, never written)
bool watched(int w);                              // beta 25: read anew: one of them may still turn lead w back (no record of it: it may)
bool minds(int w, uint32_t item, uint32_t cat);   // a piece one of them turns lead w back for
void ownPieces(int w, const std::vector<metaped::Worn>& own);  // the lead's own face pieces, with their keys
std::vector<Instead> instead(int w, const Ped& me, const std::vector<metaped::Worn>& pieces);  // worker: what goes on instead of those among them
void replace(const std::vector<Instead>& with, std::vector<metaped::Worn>* pieces);            // in a list about to go on
bool replaceOn(const Ped& p, const std::vector<Instead>& with);                                 // worker: on the ped
void tick(double now, bool swapOn, bool working);  // UI fiber, every frame
bool waiting(int w);                               // it's still at it: nothing of ours goes on
double struck(int w);                              // when it last built them again
bool due(int w);                                   // it's done: what was asked for goes on again (once true)
bool settled(int w);                               // it turned them back after that too: nothing more goes on until something is picked
bool settledNow(int w);                            // once true, when it's done with them after that
void picked(int w);                                // something was picked for lead w: from the start again
}  // namespace outside

// Character looks (looks.cpp, 0.10.0, pull request #26 by dschmidt10): any ped in one of its own model's looks
// (outfit:<model>#look=N), including looks the game never picks at random (cs_mandy's look 1). Build 1.0.2.1 only:
// signature-checked, every call guarded, off after a fault.
namespace looks {
enum class Result { Done, Unsupported, NoPed, NoLooks, NoSuchLook, NotLoaded, Refused, Faulted };
const char* text(Result r);
bool supported(std::string* why = nullptr);
// The ids of the looks of p's model, in the game's order (look 0 first); read once per model. Empty: none of its own.
bool list(const Ped& p, std::vector<uint32_t>* ids, std::string* why = nullptr);
int count(const Ped& p, std::string* why = nullptr);                // how many; -1 when they can't be read
Result wear(const Ped& p, int index, std::string* why = nullptr);  // worker fiber: waits (up to ~8 s) until it's on
// Wear Their Look (0.11.0): look `index` of another model's (donor) put on p, who stays the same ped (Jason or Lucia).
Result wearFrom(const Ped& p, uint64_t donor, int index, std::string* why = nullptr);  // worker fiber
// 1.3.1: look `index` of donor's files asked for again for p (as wearFrom does); 1 they're in, 0 not yet, -1 can't tell
int keepIn(const Ped& p, uint64_t donor, int index, std::string* why = nullptr);
int countOf(const Ped& p, uint64_t donor, std::string* why = nullptr);                // the donor's looks; -1 unreadable
// The looks of p's model whose files are in now (worn by a ped near you, or put on lately): the ones worth trying first.
bool loaded(const Ped& p, std::vector<int>* indices, std::string* why = nullptr);
// Kit pins (0.12.0): ask for look 0 of ped model `model`, which registers that model's kit with the game (as a ped of it
// does), so the clothing items the kit defines can be loaded by key (RE: 0x02795A70 / 0x027A35B0). 1 asked, 0 the model
// has no look or isn't in the game's model list, -1 unavailable. Asked again every few seconds to keep the kit registered.
int pinKit(uint64_t model, std::string* why = nullptr);
#if !(defined(_WIN32) && defined(_MSC_VER))
extern std::set<uint64_t> simPinned;               // simulator: models asked for (the test registers their items)
extern std::function<void(uint64_t)> simPin;
#endif
}  // namespace looks
// One the engine per game (instance.cpp): copies of the engine in the same game elect one that runs; the others wait.
// Addons (addons.cpp, 0.10.0, pull request #30 by NaVAWU): other plugins that add pages to the menu through
// include\obm_api.h.
namespace addons {
struct Module {
    ObmAddonInfoFn info;
    ObmAddonInitFn init;
    ObmAddonShutdownFn shutdown;  // may be null
    uint64_t base;                     // module base address: one addon per module
    std::string file;
    const ObmAddonManifestV1* manifest = nullptr;  // (API 1.3) its static manifest, if it exports one
    const char (*reqs)[OBM_MAX_REQUIRE] = nullptr;  // (API 1.3) its OBM_ADDON_REQUIRES lines, if it exports them
};
int buildMenu();                         // the Addons page
int settingsMenu();                      // Settings > Advanced > Addon Settings (after buildMenu)
int known();                             // addons the engine knows of (loaded, or switched off): the main menu lists Addons then
bool load(const Module& m);              // UI fiber: info, then init; false if the addon was rejected
void tick(double now, float dt);         // UI fiber, every frame: the addons' tick functions
void reap(const std::vector<uint64_t>& present);  // addons whose module is no longer loaded are switched off
void scanBegin();                        // (API 1.3) the module scan starts: addons it finds start together at its end
void scanEnd();                          // ... it ended: they start, what they require first (dependencies)
#ifdef _WIN32
void found(HMODULE m, const std::wstring& path);  // the module scan: loads m if it exports obm_api_init
#endif
void shutdown();                         // The engine is unloading: call every addon's shutdown
void entitySpawned(int kind, uint64_t model, const Entity& e);  // a ped (OBM_ENTITY_PED) or vehicle the engine created; any fiber
void playerModelChanged(uint64_t from, uint64_t to);          // any fiber
std::vector<std::string> dataLines(int kind);                  // lines of active addons: 0 vehicles, 1 peds, 2 scenarios, 3 locations
std::vector<std::pair<std::string, std::string>> themeSources();  // active addons: {id, name}
void event(uint32_t type);                                       // an event without data (OBM_EVENT_*); any fiber
void teleported(Vector3 at, bool water);                         // any fiber
void readSettings(const util::Ini& ini);   // settings.ini: addons_enabled, addon_job_cap, addon_disabled
void writeSettings(util::Ini& ini);
// The Workshop (0.13.5): the addons the engine knows (running, switched off or failed; not one whose file is gone).
struct Loaded {
    std::string id, name, version, file;
    bool running = false;
};
std::vector<Loaded> loaded();
void switchOff(const std::string& id, const std::string& why);  // a version taken off the Workshop: off, and saved as off
void forgetSwitch(const std::string& id);                       // a fresh Workshop install starts switched on
void stopForRemoval(const std::string& id);                     // its shutdown runs and it stops (not saved as off)
void updateReady(const std::string& id, const std::string& version);  // OBM_EVENT_ADDON_UPDATE_READY
}  // namespace addons
// 1.4.1 (session.cpp): a game that ZexM, the multiplayer, runs. All of it says "story mode" when its engine isn't there.
namespace session {
struct Link { std::array<uint8_t, 16> la{}, ra{}; uint16_t lp = 0, rp = 0; uint32_t pid = 0; };  // one end of a TCP connection
std::vector<uint32_t> localEnds(const std::vector<Link>& all, uint32_t pid);
void start();           // UI fiber, once, before anything reads what the menu remembers
bool tick(double now);  // UI fiber, every frame: true, the menu's other parts run
bool on();              // ZexM runs this game: nothing goes back on by itself
bool allowed();         // story mode, or your own server on this PC once ZexM is done loading you
bool arriving();        // your own server, and ZexM isn't done loading you: nothing of ours runs
bool ownPed();          // you control a ped that's neither Jason nor Lucia: the one of your ZexM server, or story()
bool story();           // 2.0.0 beta 5: story mode, and you became somebody else (game::setPlayerModel): the leads are left as they are
bool late();            // its engine came after the menu had started
#ifdef OBM_TEST
void testEngine(bool here, const std::vector<Link>& links);
void testWalks(bool on);
void testReset();
#endif
}  // namespace session
namespace instance {
bool claim();                // OBM 1.3.9, any thread (DllMain too): this copy runs the game when no other does
bool waitForTurn();          // UI fiber, before anything else: returns once this copy runs the game (WAITs meanwhile); false: it had to wait
bool heartbeat(double now);  // UI fiber, every frame: false when another copy took the game over (then wait again)
bool owner();                // this copy runs the game
bool otherCopyOwns();        // any thread: another copy runs the game now (a hot reload's new copy)
void rescan();               // UI fiber: look for new plugins now
void release();              // DllMain detach: give the game back
std::string status();        // Diagnostics
}  // namespace instance
// 2.0.0 beta 25 (stall.cpp): when the game stands still, where it stands, in the log.
namespace stall {
void frame();                    // UI fiber, every frame
void at(const char* what);       // any fiber: what is being done now (a literal; "" nothing)
void shutdown();                 // DllMain too
#ifdef OBM_TEST
const char* testAt();
#endif
}  // namespace stall
// Entity creation: the engine's own path (finds the game's TLS slot itself), then ViceHook's spawn* as fallback.
// Spawn by Hash (hashspawn.cpp, 0.12.0, Spawner > Spawn by Hash): anything the game has by its hash or name: vehicles,
// peds (spawn or become), objects, clothing (wear), vehicle parts (fit), weapons (give), vehicle presets (apply).
namespace hashspawn {
enum { kAuto = 0, kVehicle, kPed, kObject, kClothing, kPart, kWeapon, kPreset, kItem };  // kItem: 0.13.0
int buildMenu();          // the page (created once; other pages link to it)
void preset(int kind);    // a link's Type ("Wear by Hash": kClothing)
// The simulator.
std::string testParse(const std::string& s);  // "0x8AB4E6C3", "0x...16", "name:banshee", "bad", "empty"
void testSet(const std::string& text, int kind);
int testFoundKind();
std::string testFoundLabel();
std::string testFoundWhy();
size_t testResults();
size_t testRecent();
size_t testObjects();
}  // namespace hashspawn
namespace vspawn {
bool knownImage(uint32_t build, uint32_t size);  // 1.4.1: the game in memory is the 1.0.2.1 whose addresses the menu knows
std::string imageText();                           // and what it is, for the log
bool vehicle(uint64_t key, Vector3 pos, float heading, Vehicle* out, std::string* why);
bool ped(uint64_t key, Vector3 pos, float heading, Ped* out, std::string* why);
bool object(uint64_t key, Vector3 pos, Object* out, std::string* why);  // 0.12.0: a prop (Spawn by Hash)
bool giveItem(const Ped& p, uint32_t item, int count, std::string* why);
bool giveItemRaw(const Ped& p, uint32_t item, uint64_t c3, uint64_t c4, uint64_t c5, std::string* why);              // waits: worker fiber only
bool giveItemRawTo(const Ped& p, const uint64_t parent[2], uint32_t item, uint64_t c3, uint64_t c4, uint64_t c5, std::string* why);  // the same, the block's GUID set
// 0.13.0: `quantity` of an item (mode 1: exactly that many); landing 0 add, 1 swap, 2 store; parent {0,0}: the ped.
bool giveQuantity(const Ped& p, const uint64_t parent[2], uint32_t item, int quantity, uint64_t landing, std::string* why);
int slot();
std::string status();  // Diagnostics (0.13.1): vehicles yes / lent / NO, peds ..., objects ...
// 0.13.1: the last vehicle / ped / object create was given up on while the game still had it (it may land later:
// don't ask again), how many such are waiting, and the per-frame watch that removes what they make when they land.
bool lastTimedOut();
size_t pendingLate();
void tickLate(double now);  // every frame
size_t lateCount();         // 1.3.9: creates given up on that the game may still finish
}
// ============================================================================================
//  HUD widgets (hud.cpp, 0.13.5): what addons draw on the screen (addon API 1.3), each in a box the player places in
//  Settings > HUD Widgets. owner is the addon's record (addons.cpp); every call is on the UI fiber.
// ============================================================================================
namespace hud {
using Handle = uint32_t;
struct Desc {
    std::string id, name, desc;
    float w = 100, h = 100;   // units: 1 = a pixel of a 1080-pixel-tall window at 100%
    int anchor = 0;           // OBM_ANCHOR_*
    float x = 0, y = 0;       // offset from the anchor, units
    float scale = 1, hz = 0;  // first size; draws a second (0: every frame)
    uint32_t flags = 0;       // OBM_HUD_*
};
// Calls the addon's draw function for one frame; false if it faulted (its drawing is dropped).
using DrawFn = std::function<bool(const ObmHudFrameV1&)>;
Handle create(void* owner, const std::string& ownerId, const std::string& ownerName, const Desc& d, DrawFn draw);  // 0: the id is taken
bool remove(void* owner, Handle h);
void removeAll(void* owner);          // the addon stopped: its widgets, pictures and fonts go
int count(void* owner);
bool setVisible(void* owner, Handle h, bool visible);
bool setSize(void* owner, Handle h, float w, float hgt);
bool redraw(void* owner, Handle h);
bool info(void* owner, Handle h, ObmHudInfoV1* out);
// Drawing, in units: only while one of owner's widgets draws (recording(owner)); elsewhere they do nothing.
bool recording(void* owner);
void rect(float x, float y, float w, float h, uint32_t color);
void boxStyled(float x, float y, float w, float h, const ObmBoxStyleV1* style);
void line(float x0, float y0, float x1, float y1, float width, uint32_t color);
void lines(const float* xy, uint32_t n, float width, uint32_t color, bool closed);
void poly(const float* xy, uint32_t n, uint32_t color);
void circle(float cx, float cy, float r, float width, uint32_t color);
void arc(float cx, float cy, float r, float width, float startDeg, float endDeg, uint32_t color);
void textSimple(float x, float y, const char* utf8, float size, uint32_t color, uint32_t flags);
void textStyled(float x, float y, const char* utf8, const ObmTextStyleV1* style);
float measure(const char* utf8, const ObmTextStyleV1* style, float* outHeight);  // anywhere
void image(uint32_t tex, float x, float y, float w, float h, float opacity, uint32_t glow);  // glow 0: a plain picture
void clipBegin(float x, float y, float w, float h, float radius);
void clipEnd();
bool worldToUnits(const float xyz[3], float out[2]);
// Pictures and fonts (handles from 1; fonts from 256), owned by the addon that made them.
uint32_t textureLoad(void* owner, const std::wstring& path);
uint32_t textureCreate(void* owner, uint32_t w, uint32_t h, const uint32_t* rgba);
int textureUpdate(void* owner, uint32_t tex, uint32_t w, uint32_t h, const uint32_t* rgba);
int textureSize(void* owner, uint32_t tex, uint32_t out[2]);
int textureRelease(void* owner, uint32_t tex);
int textureCount(void* owner);
uint32_t fontLoad(void* owner, const std::wstring& dir);
void draw(double now);               // every frame, before the menu: each widget drawn (when due) and shown
int buildMenu();                     // Settings > HUD Widgets
int menu();
void readSettings(const util::Ini& ini);  // hud_enabled, hud_scale, hud_widget.<addon>.<widget>
void writeSettings(util::Ini& ini);
std::vector<std::string> testDrawn();  // the simulator: "<addon>/<widget>" of each widget on screen
int pointIn(void* owner, Handle h, float fx, float fy, float* ux, float* uy);  // 1 in it, 0 not, -1 not shown, -2 not owner's
}  // namespace hud

// pixtex.cpp (0.13.5): a picture from pixels in memory (premultiplied BGRA, 0xAARRGGBB) on any ViceHook: its
// createTextureFromPixels where it has one, else a PNG file in the engine\cache\pictures loaded with createTexture.
// update may hand back another id (the picture's other file): use the one it returns. -1 on failure.
namespace pixtex {
bool fromMemory();  // ViceHook takes the pixels itself
int create(const uint32_t* bgra, int w, int h);
int update(int id, const uint32_t* bgra, int w, int h);
}  // namespace pixtex

// input.cpp (0.13.5, addon API 1.3): addons' hotkeys (register_hotkey), listed and rebound in Settings > Hotkeys >
// Addon Hotkeys and kept in settings.ini (addon_hotkey.<addon>.<id>), and the input addons read and keep from the game.
namespace input {
struct HotkeyDesc {
    std::string id, name, desc;
    int key = 0, mods = 0, pad = 0;
    uint32_t flags = 0;
};
using HotkeyFn = std::function<void(uint32_t hotkey, uint32_t event)>;  // OBM_HOTKEY_DOWN / UP / REPEATED
uint32_t hotkeyAdd(void* owner, const std::string& ownerId, const std::string& ownerName, const HotkeyDesc& d, HotkeyFn fn);
bool hotkeyRemove(void* owner, uint32_t h);
void removeAll(void* owner);         // its hotkeys, and any input it was keeping from the game
int hotkeyCount(void* owner);
bool hotkeyMine(void* owner, uint32_t h);
uint32_t hotkeyState(void* owner, uint32_t h);  // OBM_INPUT_* this frame
bool hotkeySetEnabled(void* owner, uint32_t h, bool on);
struct HotkeyNow { int key = 0, mods = 0, pad = 0; bool enabled = true; std::string keyText, padText; };
bool hotkeyInfo(void* owner, uint32_t h, HotkeyNow* out);
std::string hotkeyName(uint32_t h);  // its label ("" when gone)
std::string hotkeyHelp(uint32_t h);  // its row's help line
void rebind(uint32_t h);             // press a key (or two pad buttons) for it: its rows in Settings and on the addon's page
std::string valueText(uint32_t h);   // its row's value: "Ctrl+F6 / RB+Left", "-"
void toDefault(uint32_t h);          // Right on its row: the addon's own key and combo
// The engine's own hotkeys and Key Bindings ask these before taking a key or a pad combo (mods -1: with any modifiers).
bool keyUsed(int vk, int mods, std::string* who);
bool padUsed(int combo, std::string* who);
int padCombos(int* out, int max);
// Reading input (this frame) and keeping it from the game.
uint32_t keyState(int vk);
int modifiers();
std::string typed();                 // starts collecting on the first call
bool pad(ObmPadStateV1* out);
bool mouse(ObmMouseStateV1* out);
uint32_t capture(void* owner, uint32_t what);  // OBM_CAPTURE_*: those that took
bool blockKey(int vk);
bool keyboardCaptured();             // an addon keeps the keyboard this frame (Key Bindings pause)
std::string inputName(int key, int mods, int pad);
void tick(double now);               // after the menu: this frame's input, then the hotkeys that were pressed
int menu();                          // Settings > Hotkeys > Addon Hotkeys
void readSettings(const util::Ini& ini);
void writeSettings(util::Ini& ini);
}  // namespace input

#include "workshop.h"  // the Workshop (0.13.5): wcrypto, json, net and workshop
// Services for addons (0.14.1, answered in addons.cpp): what Jason or Lucia wears and their body shape, read and set by
// other plugins (obm.wardrobe.current / .wear, obm.bodyshape.get / .set). UI fiber.
namespace wardrobe {
// Outfit & Body Manager 1.2.0: while this says yes (a face or body swap is on), a Wardrobe pick goes on (or off) the
// character as they are, with no build of their look from the wardrobe (a build put their own head back over the swap).
void setLiveWhen(bool (*liveOnly)());
void setShownName(std::string (*fn)());  // 1.3.9: who the lead you are looks like now ("": themselves), for what is said on screen
bool serviceCurrent(std::string* who, std::string* outfit, std::string* why);  // who: "jason" / "lucia"; outfit: 1:1 list
bool serviceWear(const std::string& who, const std::string& outfit, const std::string& name, std::string* why);
// 2.0.0, Solace Clothing Studio (studio.cpp).
// What a visit changes. wore, wears: on the body before and after it. before, after: what the wardrobe has marked as worn. picks: picked
// there; goes: what they came in with that makes room for one; stays: all the rest of their clothes.
struct StudioChange { std::vector<metaped::Worn> picks, goes, stays; };
StudioChange studioChange(const std::vector<metaped::Worn>& wore, const std::vector<metaped::Worn>& wears, const std::vector<uint32_t>& before, const std::vector<uint32_t>& after);
int studioWear(const Ped& me, const std::vector<metaped::Worn>& wore, const std::vector<metaped::Worn>& wears, const std::vector<uint32_t>& before, const std::vector<uint32_t>& after, bool onlyShow = false);  // worker: dresses them so; how many didn't go on
// 2.0.0 beta 15, worker: a piece on for a look, the way a pick of the Wardrobe goes on (its kit, its version for this body, its parts), with
// nothing noted and nothing said. What went on for it, with the keys the game has it on by; empty: it didn't.
std::vector<metaped::Worn> studioTry(const Ped& me, uint32_t item, const metaped::Worn* was = nullptr, std::function<bool()> left = nullptr);
int studioAhead(const Ped& me, const std::vector<uint32_t>& items);  // asked for, not put on: how many
bool studioRoom(const std::vector<metaped::Worn>& pick, const metaped::Worn& was);  // does it take that one's place?
// 2.0.0 beta 20, the salon (worker fiber). salonBare: what's in the way comes off (hats and masks; for tattoos all clothes, with underwear on), what
// came off. salonAs: as they were, piece by piece; how many aren't. salonTry: a look at one over BASE. salonKeep: for good, as a pick on our lists.
std::vector<metaped::Worn> salonBare(const Ped& p, bool ink, bool male);
int salonAs(const Ped& p, const std::vector<metaped::Worn>& was);
struct SalonOn { bool on = false; uint32_t slot = 0; };
SalonOn salonTry(const Ped& p, const std::vector<metaped::Worn>& base, const SalonPiece& x, bool sameList, std::function<bool()> left);
bool salonKeep(const Ped& p, const SalonPiece& x, bool last);  // last: drawn as a whole after it
std::vector<metaped::Worn> salonWorn(const Ped& p);
std::vector<Owned> salonRecords(const Ped& p, int lead);  // 2.0.0 beta 24: what the game's save has of them besides their wardrobe (hair, brows, makeup, tattoos)
int copyOnto(const Ped& me, const std::vector<metaped::Worn>& pieces, const std::string& what);  // worker: -1 the look wouldn't build
// 1.3.8: the last copyOnto put the clothes back as they were, as most of the pieces wouldn't go on
bool lastCopyRolledBack();
std::string displayName(uint32_t item);
std::string displayName(uint32_t item, uint32_t cat);  // 2.0.0 beta 4.1: a plain name ("Hat (not in our lists)") for a piece no list of ours has
// 2.0.0 beta 4.1: a saved piece is on only as the piece it was: its own item, in its own version. Why one isn't, as it's said on screen.
enum class NotOn { Unknown, NotLoaded, Refused, NoVersion, Nothing, OtherVersion };
void keysAsHeld(const Ped& p, std::vector<metaped::Worn>* on);  // the item and version the game itself holds, for pieces whose record has no key
bool isOnAsSaved(const Ped& p, const std::vector<metaped::Worn>& on, const metaped::Worn& x);
bool versionUnknown(const metaped::Worn& x);  // saved without its version, and our lists have more than one
NotOn whyNot(const Ped& p, const metaped::Worn& x);
std::string whyNotText(NotOn why, bool many);
void setOnPieceOff(void (*fn)(const Ped& p, uint32_t item));  // 1.3.9: told when a piece comes off a ped in the Wardrobe
bool isCatalog(uint32_t item);  // 1.3.8: a piece of the Wardrobe's own lists  // 1.3.8: a piece's name as the Wardrobe shows it ("Boots 3", or the category and hash)
bool peoplesPiece(uint32_t item);
// 1.3.9: brows, lashes, body hair and skin details put on from the lists of what the game's people wear. Everyone has some of
// their own in those places, so what was picked is remembered (picks.ini): it's saved, stays off once it's off, and what was
// there before comes back when it does.
bool isPicked(uint32_t item);        // on the lead you are
bool keptPiece(uint32_t item);       // one of the game's people's that's worn because it was picked, not one of their own
bool heldPiece(uint32_t item);       // of those: tattoos, makeup, brows, lashes, body hair, skin (not the hair and beard)
double peoplesChangedAt();           // when one last went on or came off here
// Worker, after a save went on: `was` is what was on before, `saved` what it holds. Picks it holds are remembered; with
// `whole`, the ones it doesn't hold come off.
int picksAs(const Ped& p, const std::vector<metaped::Worn>& was, const std::vector<metaped::Worn>& saved, bool whole, const std::string& name);                 // 1.3.9: hair, a beard, a colour, makeup or a tattoo only the game's own people wear (Hair & Body > More ...)
// 1.3.8: no hair on the lead you play: the last hairstyle from the wardrobe goes back on its way (worker; true: hair on)
bool hairBackIfNone(const Ped& p, const char* why);
// 1.3.8: how many of these pieces p really wears now (by item or by its key's item), hair colours left out
int piecesWornNow(const Ped& p, const std::vector<metaped::Worn>& pieces);
// 1.3.1, worker: a piece refused over a look: the look's files asked for again and the piece tried for 2 s (key may be
// null: only the asking). True when it went on.
bool unjamLook(const Ped& p, const metaped::PieceKey* key, const std::string& name);
bool takesAgain(const Ped& p, const std::string& name);  // 1.4.1, worker: the game takes nothing for the lead you play over their look: built afresh in it
void loadingSave(bool on);  // 1.3.9, worker: a save goes on: pieces asked for together, no build of the look until the caller's own at the end
bool wearOwnKey(const Ped& me, const metaped::Worn& x, const std::string& what);  // 1.3.9, worker: one piece by the key it holds, in place of what covers the same part
void countRefusal();  // 1.3.1: a piece the game refused (faces.cpp wearBatch)
// 2.0.0 beta 12: a piece asked for by its key before the kit that defines it is in never loads after that.
bool mayAskPiece(const metaped::PieceKey& k);  // not such a one
bool askPiece(const metaped::PieceKey& k);     // asked for, unless it's such a one
std::vector<char> kitsFirst(const Ped& p, const std::vector<metaped::PieceKey>& keys, double limit);  // worker: those kits brought in; which may be asked for
void builtWhole(const Ped& p, const std::string& name);  // 2.0.0 beta 11, worker: the one you play built as a whole, so hair and colours are drawn
std::vector<uint32_t> hairWorn(const Ped& p);            // the hair, beard and colours p has on
int rebuildKeeping(const Ped& p, const char* what, bool redrawColours = true);  // 1.3.4, worker: built again as a whole, every piece kept (-1 not built)
// 1.3.9, worker: p back in what it wore (was), piece by piece, no build: what's gone goes back on, what came on by itself comes
// off. cover: a garment or a part of the body was among them, so what clothes hide may be wrong until a build.
// 1.4.2: picked: what was put on in the game (its shops, another mod's pages) while the save was written, and undone: tattoos
// taken off there: both stay as they are now.
struct Meanwhile { std::vector<uint32_t> picked, undone; };
int putBackPieces(const Ped& p, const std::vector<metaped::Worn>& was, const char* what, bool* cover, const Meanwhile& m = {});
// 1.4.2: what the wardrobe of the lead you are lists, and the pieces last written as the outfit the game holds for them.
// items: what it listed all through the last seconds. Buying a piece marks it as worn first and starts the save after that.
struct Listed { bool ok = false, keptKnown = false; std::vector<uint32_t> items, kept, late, just; };
void listedTick(double now);             // while a look is on: what the wardrobe lists, looked at every few seconds
void listedSeen(double now, const std::vector<uint32_t>& items);  // somebody else just looked: not read twice
bool isTattoo(uint32_t item);
void tattoosFollow(const Ped& me, const std::vector<uint32_t>& on, const std::vector<uint32_t>& off);  // worker: tattoos bought or taken off in the game, on the look
Listed listedNow(int lead);
Meanwhile meanwhile(const Ped& p, const std::vector<metaped::Worn>& was, const Listed& before);
void landedTick(double now);        // 1.4.1, UI fiber: a line for each piece that's on and wasn't put on with this menu
void sharpTick(const Ped& p, double now);  // 1.4.1, UI fiber, a look on: the garments on once more in full detail when the game built them again by itself
void detailTick(double now);        // 1.4.1, UI fiber: the LODs in memory of what's worn, said 1, 3, 10 and 30 s after a build
void watchDetail(const Ped& p);
void askFullDetail(const Ped& p);   // just before that build: their files asked for
bool garment(const metaped::Worn& x);  // 1.4.1: clothes or an accessory, nothing of the person
void keyAll(const Ped& p, std::vector<metaped::Worn>* on);  // 1.4.1: each worn piece's key, where anything knows it
int fullDetail(const Ped& p, const char* what);  // 1.4.1, worker, after a whole build over a look: the garments on once more by keys that ask for every LOD; how many
int redrawHairColour(const Ped& p);  // 1.3.2, worker: each hair colour on p off and on again, so the hair is drawn with it
int putRank(uint32_t cat);  // 1.3.9: the order pieces go on in: 0 hair, 1 anything, 2 what sits in the hair (headbands, pins), 3 colours
bool putOnLately(uint32_t item, double secs);  // 1.3.9: this piece went on from the menu in the last SECS seconds
double hairChangedAt();  // 1.3.2: when a hair piece or colour last went on or came off by a pick or an outfit (util::now())
// 1.3.2: Character Looks' switches (Jamie: "Locking the hairstyles, tattoos, makeup etc when applying a character look"):
// what of the lead's own stays when a look goes on. Saved with the Wardrobe's settings.
bool* lookKeepHair();
bool* lookKeepFacialHair();
bool* lookKeepTattoos();
bool* lookKeepMakeup();
// 1.3.2, worker: an outfit's pieces added to the game's own wardrobe for the lead you play (`list`: an outfit's 1:1 list),
// so they're there at a safehouse. How many were added (or already there); *notAdded: the ones the game wouldn't take.
int addToGameWardrobe(const std::string& list, int* notAdded);
// 1.3.2 (Jamie: "save outfits as garment-only"): the outfit list without hair, beards, their colours, brows, makeup,
// nails, tattoos or chest hair, marked so that putting it on leaves those as they are.
std::string clothesOnly(const std::string& list, bool withHair = false, bool withSelf = false);  // withHair (1.3.9): with the hairstyle and its colour
// 1.3.9 (Nate: "anything in wardrobe category should save what is currently being worn when the save button is clicked"): withSelf
// adds what the Wardrobe puts on the person besides clothes and hair (beards, brow gel, makeup, nails, tattoos, chest hair) as
// "self:item:category:key" ("self:item" for one of the wardrobe's), and "self:worn", which says they're all there: putting it on
// takes off the ones it doesn't have. Versions before leave them out, and a list without "self:worn" leaves them as they are.
bool outfitHasSelf(const std::string& list);
bool selfPiece(uint32_t item, uint32_t cat);   // one of those
bool naturalPiece(uint32_t item, uint32_t cat);  // a model's own brows or nails: what brow gel and a nail job give way to, never taken off for nothing
std::vector<metaped::Worn> selfFor(const std::vector<metaped::Worn>& on, const std::vector<metaped::Worn>& saved);  // `saved` for who's there: their own brows and nails count as the saved ones
bool loosePiece(uint32_t item, uint32_t cat);  // clothes and accessories in a place metaped::listable doesn't know (grillz, anklets, towels, some glasses)
std::vector<metaped::Worn> savedSelf(const std::string& list);  // its self pieces, and its loose ones
int selfOff(const Ped& p, const std::vector<metaped::Worn>& saved, const std::string& what);  // worker: the self and loose pieces on p that aren't in `saved` off
void layersWanted(const Ped& p, const std::vector<metaped::Worn>& saved);  // Body Layers: one of these taken off there may go on again
bool pickPending();  // a hair colour picked and not on yet
// 1.3.9 (Nate: "hair color and style should be tied to outfit saves"): the hair in an outfit's list. "hairset:<hair>:<facial
// hair>" (the sliders' colour sets, 0 none) says that the hairstyle and colour are part of the outfit; a clothes-only list has
// their pieces as "hair:item:category:key" (and "hair:item" for one of the wardrobe's). Versions before 1.3.9 leave both out
// (neither is a piece to them), and a list without a hairset leaves the hair as it is, unless it's a whole 1:1 list on your own.
bool outfitHasHair(const std::string& list);
bool hairColourPiece(const metaped::Worn& x);  // a piece of the colour lists (not a hairstyle's)
std::vector<metaped::Worn> savedHair(const std::string& list);  // the hair's pieces and colours, when it has them
int wearColours(const Ped& p, const std::vector<metaped::Worn>& colours, const std::string& what);  // worker: those on, in place of the ones there; how many are on
// the hair, makeup... on them now as a list (`person`), with the hair saved in `list` in place of the hair on: style, headband
// and colour when it has a style, else its colours only. Beards, brows, makeup and tattoos stay.
std::string personWithHair(const std::string& person, const std::vector<metaped::Worn>& on, const std::string& list);
bool headHair(uint32_t item, uint32_t cat);  // the head's hairstyle, what sits in it, and its colour
void hairChangedNow();                       // the hair on now is the hair held after a swap (see hairChangedAt)
bool savedSets(const std::string& list, uint32_t* hair, uint32_t* facial);
uint32_t savedDrawn(const std::string& list);  // 1.3.9: the colour set the hair was drawn in when it was saved (0 not known)
bool isClothesOnly(const std::string& list);
// 1.3.2: every hair colour (or facial hair & brow colour) the lead you play can wear, in colour order, with names; and
// one put on by its index there (the Hair Color Picker row).
std::vector<std::pair<uint32_t, std::string>> hairColours(bool facial);
void wearHairColour(uint32_t item, const std::string& name);
// Outfit & Body Manager 1.2.0, Undo: the clothes and accessories in `was` back on me, one by one, with no build. What
// isn't in `was` only comes off once every piece of it is back on (so a piece that won't go back never leaves them bare);
// never the person, hair or beards. Worker. How many pieces didn't go back on.
int clothesBack(const Ped& me, const std::vector<metaped::Worn>& was);
// Outfit & Body Manager 1.2.1: the game's own wardrobe (at a safehouse) changed what the lead wears while they wear a look
// (a face or body swap that comes with someone's whole look): `on` goes onto the look, `off` comes off it, both kept with
// the look, and the look built again once, so the outfit the game holds for them is the new one. Worker.
void lookFollowsWardrobe(const Ped& me, const std::vector<uint32_t>& on, const std::vector<uint32_t>& off, const std::vector<uint32_t>& all = {});
int makeupPage();  // Outfit & Body Manager 1.3.0: Face & Body > Makeup (makeup, brows, facial hair, their colours)
void bodyRows(ui::Menu& m);  // 1.3.9: Face & Body > Body Hair, Skin Details: what the game's people wear, sorted into groups
bool isClothingCat(uint32_t cat);  // what clothesBack puts back and takes off: clothes and accessories (not hair or the body)
// 1.3.9 (Nate: "it should have the black shorts ... but i have no pants"): the game files a few of the Wardrobe's clothes with
// the body's own layers (High Waist Bike Shorts in basebottoms, the racerback tops in basetops, a bodysuit in fullbody), so
// "is it clothes" is asked of the piece, not of its place alone.
bool baseClothes(uint32_t item, uint32_t cat);  // one of those
bool bodyPiece(uint32_t item, uint32_t cat);    // metaped::bodyPart, without those: a part of the person
bool clothing(uint32_t item, uint32_t cat);     // isClothingCat, with those
unsigned covers(uint32_t item, uint32_t cat);   // metaped::coverage, with those (a person's own layers cover nothing)
// 1.3.9 (Nate: "the ONLY thing the saved outifts and character saves should know is what is visually being worn when saved"):
// a list about to be saved, held against what's on them: a piece the game's wardrobe or the menu's own list says is worn and
// that isn't on them goes out of it, and it's marked as one that holds every kind of clothes (UNDER below). MISSED: what's
// on them and not in it, by name (clothes; HAIR and SELF: those too).
std::string asWorn(const std::string& list, bool hair, bool self, std::vector<std::string>* missed);
// A list saved before that: clothes it could only name but not hold go on again, and one that says nothing about the legs
// keeps what covers them now. One saved without anything on the legs stays as it is.
// A person's own tight shorts, tights, under tops and one-pieces: the game files them with the body's layers too, and they
// aren't in the Wardrobe's list. Told from the body by what else is on: with the body itself there (bodyuppers and
// bodylowers) such a piece is worn over it. In a save as under:item:category:key.
bool overBody(const std::vector<metaped::Worn>& on, const metaped::Worn& x);
std::vector<metaped::Worn> savedUnder(const std::string& list);
int wearUnder(const Ped& p, const std::string& list, const std::string& name);  // worker: those on, others of the kind off, when the save says (how many changed)
// Body Layers in a character: what's kept off on p and really off, and what's on; and both as a save has them. Worker.
void layersNow(const Ped& p, std::vector<metaped::Worn>* off, std::vector<metaped::Worn>* on);
int layersAs(const Ped& p, const std::vector<metaped::Worn>& off, const std::vector<metaped::Worn>& on, const std::string& name);
std::string olderList(const std::string& list, const std::vector<metaped::Worn>& on, const std::string& name);
void watchOwn(const std::string& what, const std::vector<uint32_t>& want);  // 1.4.1, in ZexM: what's on you now, looked at again 3 and 12 s later
int dressMe(const std::string& list, const std::string& name, int* asked);  // 1.4.1, worker: the same on you in ZexM, hair too
int dressPed(const Ped& p, const std::string& list);  // 1.3.2, worker: a saved outfit's clothes on any person; failed pieces, -2 nothing
int copyOutfitOf(const Ped& from, std::string* who);  // 1.1.0, worker: their clothes (not hair) on you; failed pieces, -1 look, -2 nothing
std::vector<metaped::Worn> clothesOf(const Ped& from);  // 1.3.9: those clothes, read now
int copyOutfit(const std::vector<metaped::Worn>& pieces, const std::string& whose);  // 1.3.9, worker: and put on you, as copyOutfitOf does
// Outfit & Body Manager 1.2.0, for the clothing pictures: the piece Preview While Browsing has on now (its item), on
// whom, the part its camera is on (0 whole body, 1 head, 2 top, 3 legs, 4 feet, 5 hands) and when it went on; false
// when none is on, its camera isn't, or one is being changed. previewPause(true): no new piece goes on until false.
bool previewNow(uint32_t* item, Ped* who, int* part, double* since);
void previewPause(bool on);
}  // namespace wardrobe
namespace bodyshape {
bool serviceGet(const std::string& who, json::Value* out, std::string* why);   // who: "jason", "lucia", "" the played one
bool serviceSet(const std::string& who, const json::Value& shape, std::string* why);
// Outfit & Body Manager (1.1.0): Body Swap's match. A ped's body controls (id -> value) and size, read off any ped; the
// played character's sliders set to come as close to them as they allow (how many values changed, -1 not Jason or Lucia);
// the sliders as text and back (for the way back).
struct PedBody { std::map<uint32_t, float> controls; float size = 0.f; };
bool readPedBody(const Ped& p, PedBody* out);
float testOldSize(float was, float theirs);
bool sizeOfSwap(float size, const std::string& who);  // 1.3.9: a height an older version stopped short of a swap's: theirs instead, once
int matchBody(const PedBody& donor, const std::string& who = "");  // who: "jason", "lucia", "" the played one
#ifdef OBM_TEST
// The menu test: a stand-in body for Jason's sliders (testBody)
extern std::function<bool(const Ped&, PedBody*)> simBody;  // the body of a stand-in ped
void testOwnBody(int who, const std::map<uint32_t, float>& values);  // 1 Lucia, 0 Jason: their own values, as read off them
struct BodyStand {
    std::map<uint32_t, float> values;  // the controls and what's on them
    std::set<uint32_t> away;           // not on the body now (under clothes)
    bool inLook = false;
    std::function<void(const std::string&, float)> slider;
    std::function<void(int)> frames;
    std::function<void()> newPed, restart;
};
void testBody(const std::function<void(BodyStand&)>& script, bool ped = false);
#endif
std::string poseThreads();  // 2.0.0 beta 25, any thread: what the game's pose threads are in of ours right now (stall.cpp)
std::string bodyText(const std::string& who = "");
void setBodyText(const std::string& text, const std::string& who = "");
void newPed(bool same = false);  // 2.0.0 beta 5: you became somebody else: their sliders start at their own body (same: the ped you were already)
bool playedBody(PedBody* out);  // beta 5.1: the body of who you are, without what the sliders do to it
json::Value slidersToPed(const json::Value& body, const PedBody& theirs, const PedBody& ped, int lead, bool sure = false);  // a lead's "body" as the ped's own
json::Value slidersToLead(const json::Value& body, const PedBody& ped, int lead);                                           // and back
float sizeAcross(float pct, int lead, float pedSize, bool toPed);  // Body Size of a lead's own as one of the ped's own, or back
}  // namespace bodyshape
