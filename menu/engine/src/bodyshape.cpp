// Engine - Body Shape (0.10.0, Wardrobe > Body Shape): Jason's and Lucia's body sliders, body size, face shape,
// clothes fit and bounce.
//
// Credits. How all of this is done comes from the Modmee Character Editor by Modmee
// (github.com/Modmee/modmee-character-editor, GPL-3.0-or-later), used with its author's permission; the engine's code here
// is its own, written from that method. Modmee is built on the research and data of KLVS and Z-ROX (GPL-3.0-or-later),
// whose notice asks every work made from it to credit "KLVS and Z-ROX": the body-control store chain, the setter and
// the bone look-up are theirs. The game's own names of its body controls come from SixNG by holdmysocks, the library
// behind OpenVI by TheoBIET (GPL-3.0).
//
// How (game build 1.0.2.1 only; every routine's first bytes below were checked against game_scarlett_master.exe 1.0.2.1,
// PE timestamp 1794606036, before any code was written):
//   Body controls. A ped's body is shaped by named controls (fat and muscle per body part, breasts, hips...), each a
//   float in a parameter store. The store: the ped's ECS id (+0x9C) -> entity (0x04D9FA40) -> component slots picked
//   by three type indices (globals 0x0ABC3B18, 0x099A9FE8, 0x0A95DF30) -> store. Its controls: +0x20 a list of
//   12-byte entries {id, type, .., slot u16 at +0xA}, +0x50 their count, +0x68 the values by slot; body controls have
//   type 0x2DEEFADD. The game's setter 0x04F95310 (store, id, value) writes one. Many controls have a "more" and a
//   "less" input; one slider here drives both. Values are written on top of the character's own (read once, kept in
//   bodyshape.ini), and written again whenever the game puts its own back; a control the game keeps setting (one its
//   animation drives) is left to the game, one another mod keeps setting is tried again later.
//   Size. Rows 1 and 2 of the ped's entity matrix (+0x40) hold "size - 1" in their spare w slots (+0x1C, +0x2C), and so
//   do three more matrices the ped owns (+0x28 -> +0x160 and +0x1E0, +0x38 -> +0x50). The game puts them back, so they
//   are held every frame. By hand never more than 3% below the character's own size (Lucia 0.942); a swap takes the size of the
//   grown person it is (1.3.9), never less than 0.90.
//   Pose hook. The game poses a skeleton from an animation frame in one routine (0x04DA5740, three register
//   arguments, no stack arguments). Its first 19 bytes (eight pushes and a sub rsp) are replaced by a jump to a small
//   stub that runs them, the rest of the routine, then calls the engine with the skeleton. The stub lives in its own page
//   that is never freed, so a game thread can never fall into freed memory; an Insert reload or Unload only clears the
//   callback (and waits until no thread is inside it). The code is written while every other thread is suspended and
//   none is inside those bytes. In the callback, bone offsets go on top of the game's own pose, and the skeleton's
//   object-space transforms are rebuilt (0x04DA4DB0):
//     face shape   head bones moved and scaled (bone index 0x000746E0, world position 0x04FB4F10 and rotation
//                  0x05129280 to steer by the head's own directions);
//     bounce       breast and butt bones on a damped spring that follows the body;
//     clothes fit  a garment's own bones (gm_*) moved outward or inward from the body bone they hang on; build: upper
//                  arms and forearms lengthened along their own line;
//     standing     a body taller than the character's own would stand on bent knees (the game holds the hips at the
//                  rig's height): the root is lifted and the legs straightened so the feet stay where they were. A shorter
//                  one's feet wouldn't reach the ground: the root goes down (1.3.9; the sums are in standing.h). The
//                  frame the skeleton was posed from is read from the pose job's registers (rsi, rdi at the call at
//                  0x048AB43B), and two more hooks of the same kind (the copy job 0x048ADB00, the pose job 0x048AB3F0)
//                  carry the lift into the copies hair, lashes and cloth are worked out from.
// What keeps it safe:
//   - Jason and Lucia only, never a model you became in Model Changer: adult bodies only. Size never goes below a grown person's, head and eye growth are capped, the game's head-scale control is never offered.
//   - game build 1.0.2.1 only (build stamp, image size, every routine's first bytes); a routine another mod already
//     changed is left alone, and only what needs it is switched off;
//   - every read and write of game memory and every game call is under SEH; a fault switches that part off for the
//     session and says so;
//   - nothing is written while every slider is at its start; Unload the engine puts the character's own body back.
#include "obm_engine.h"
#include "standing.h"
#include "posecopy.h"

#include <atomic>
#include <cstring>
#include <initializer_list>
#include <map>
#include <set>

#if defined(_WIN32) && defined(_MSC_VER)
#include <intrin.h>
#include <tlhelp32.h>
#endif

namespace bodyshape {
#ifdef OBM_TEST
std::function<bool(const Ped&, const Ped&, float, Borrowed*)> simBorrow;
#endif
namespace {

// ============================================================================================
//  What the sliders are
// ============================================================================================
enum Group { G_CHEST, G_BELLY, G_HIPS, G_LEGS, G_ARMS, G_BACK, G_ANATOMY, G_COUNT };
const char* const kGroupName[G_COUNT] = {"Chest", "Belly & Waist", "Hips & Butt", "Legs", "Arms & Shoulders", "Back & Neck", "Anatomy"};
const char* const kGroupDesc[G_COUNT] = {
    "Chest fat and muscle, breast size, height, spacing and roundness, cleavage, chest height.",
    "Belly fat, muscle and roundness, love handles.",
    "Hip fat, muscle, width and height; butt fat, muscle and size.",
    "Thigh and calf fat and muscle.",
    "Shoulder, upper arm and forearm fat and muscle, biceps, triceps.",
    "Back fat and muscle, neck fat and muscle.",
    "Jason's anatomy: shaft, glans, scrotum and testicles. Shows only on a body that has them."};

// kind 0: a shape control; 1: fat (Body Fat moves it with the rest); 2: muscle (Body Muscle moves it with the rest).
// more / less: the game's control ids for values above and below the character's own (less 0: one input only).
struct Control { const char* key; const char* label; int group; uint32_t more, less; int kind; };
const Control kControls[] = {
    {"chest_fat", "Chest Fat", G_CHEST, 0xFBC18785u, 0x47164EB7u, 1},
    {"chest_muscle", "Chest Muscle", G_CHEST, 0xF8CA1901u, 0, 2},
    {"breast_size", "Breast Size", G_CHEST, 0x377B0101u, 0x48F90678u, 0},
    {"breast_height", "Breast Height", G_CHEST, 0xF9BC636Eu, 0x12B6DD5Fu, 0},
    {"breast_spacing", "Breast Spacing", G_CHEST, 0xB3E7142Fu, 0x36C800C8u, 0},
    {"breast_round", "Breast Roundness", G_CHEST, 0x8A7D0C78u, 0xB2EFCB7Fu, 0},
    {"cleavage", "Cleavage", G_CHEST, 0xF9DC7B4Cu, 0xC7717EDFu, 0},
    {"chest_height", "Chest Height", G_CHEST, 0xA064C82Bu, 0x9B89A2B0u, 0},
    {"belly_fat", "Belly Fat", G_BELLY, 0xEFC858C0u, 0x74A5940Eu, 1},
    {"belly_muscle", "Belly Muscle", G_BELLY, 0x860A629Au, 0, 2},
    {"belly_round", "Belly Roundness", G_BELLY, 0xA1AEDE2Au, 0, 0},
    {"love_handles", "Love Handles", G_BELLY, 0xB0C81E7Fu, 0x9FFEC641u, 1},
    {"love_handles_muscle", "Love Handles Muscle", G_BELLY, 0x3F088CD7u, 0, 2},
    {"hip_fat", "Hip Fat", G_HIPS, 0x0978BF99u, 0x596B89F1u, 1},
    {"hip_muscle", "Hip Muscle", G_HIPS, 0xFC1AAED3u, 0, 2},
    {"hip_width", "Hip Width", G_HIPS, 0x6C83D62Bu, 0, 0},
    {"hip_height", "Hip Height", G_HIPS, 0xA64A2B22u, 0xEE16A69Cu, 0},
    {"butt_fat", "Butt Fat", G_HIPS, 0xB65F7951u, 0x1D70BFC2u, 1},
    {"butt_muscle", "Butt Muscle", G_HIPS, 0x2267FEEBu, 0, 2},
    {"butt_size", "Butt Size", G_HIPS, 0x5A502AE2u, 0, 0},
    {"thigh_fat", "Thigh Fat", G_LEGS, 0x525A6395u, 0x7636CA63u, 1},
    {"thigh_muscle", "Thigh Muscle", G_LEGS, 0x9E37DC2Eu, 0, 2},
    {"calf_fat", "Calf Fat", G_LEGS, 0x4C92B04Au, 0xB3925C52u, 1},
    {"calf_muscle", "Calf Muscle", G_LEGS, 0x798AA11Fu, 0, 2},
    {"shoulder_fat", "Shoulder Fat", G_ARMS, 0x6D8264CAu, 0xFB039566u, 1},
    {"shoulder_muscle", "Shoulder Muscle", G_ARMS, 0xAB82DA7Bu, 0, 2},
    {"upper_arm_fat", "Upper Arm Fat", G_ARMS, 0xC8A41369u, 0x5A7029E5u, 1},
    {"upper_arm_muscle", "Upper Arm Muscle", G_ARMS, 0x37657A6Bu, 0, 2},
    {"biceps", "Biceps", G_ARMS, 0xC0FD5915u, 0, 2},
    {"triceps", "Triceps", G_ARMS, 0xA981E727u, 0, 2},
    {"forearm_fat", "Forearm Fat", G_ARMS, 0x7E5F130Bu, 0x49C5AC98u, 1},
    {"forearm_muscle", "Forearm Muscle", G_ARMS, 0x33C4E1EAu, 0, 2},
    {"back_fat", "Back Fat", G_BACK, 0x722B3991u, 0xE79422CFu, 1},
    {"back_muscle", "Back Muscle", G_BACK, 0x083E8443u, 0, 2},
    {"neck_fat", "Neck Fat", G_BACK, 0x334633C1u, 0xEFC4DBFFu, 1},
    {"neck_muscle", "Neck Muscle", G_BACK, 0x97D111CFu, 0, 2},
    // 1.3.2 (Nate: "if a dude wants to change his characters penis size we will do the research to make that happen"):
    // the eight body controls of the male anatomy piece Jason wears, each a more and a less input; the first is the size.
    // The ids are from Z-ROX's rig research as the Modmee Character Editor uses them (credit KLVS and Z-ROX, GPL-3.0).
    // 1.3.3 (Jamie Cross mapped each one in game): named for what it moves and in groups, shaft, glans, scrotum and
    // testicles. The keys stay as they were, so every saved body type and code keeps its values.
    // 1.4.1 (Jamie Cross): the last two are a pair, left and right, and are named as one.
    {"anatomy_shape7", "Shaft Length", G_ANATOMY, 0x839AE970u, 0xC8FCC966u, 0},
    {"anatomy_shape5", "Shaft Girth", G_ANATOMY, 0x49C09002u, 0xD6DF4831u, 0},
    {"anatomy_shape4", "Shaft Lean (Left / Right)", G_ANATOMY, 0xB5A7726Au, 0x066A10A8u, 0},
    {"anatomy_shape3", "Glans Size", G_ANATOMY, 0x8CE8BD3Fu, 0x127E6F81u, 0},
    {"anatomy_shape6", "Scrotum Size", G_ANATOMY, 0xBF5C9A93u, 0xF384A7C2u, 0},
    {"anatomy_size", "Scrotum Length", G_ANATOMY, 0x3CE12C84u, 0x2C8C653Fu, 0},
    {"anatomy_shape8", "Left Testicle Size", G_ANATOMY, 0x73510232u, 0xA47AC4DAu, 0},
    {"anatomy_shape2", "Right Testicle Size", G_ANATOMY, 0x6114497Cu, 0x2D61D570u, 0},
};
// The anatomy controls may not be filed as body controls in the store: they're read and written by id all the same.
bool anatomyControl(uint32_t id) {
    for (const Control& c : kControls)
        if (c.group == G_ANATOMY && (c.more == id || c.less == id)) return true;
    return false;
}
constexpr int NC = int(sizeof kControls / sizeof kControls[0]);
constexpr float kCtlMin = -0.5f, kCtlMax = 1.5f;    // a control's value is kept inside this (or the character's own, when that's further out)
constexpr float kOwnMost = 4.f;                     // 1.4.1: their own value is kept as it is, as far as this
float ownValue(float v) { return std::min(kOwnMost, std::max(-kOwnMost, v)); }
constexpr float kMaxSize = 1.25f;                   // the largest body size (the floor is the character's own)
constexpr float kMinSizePct = 97.f;    // 1.3.3: by hand, and for a matched smaller body until where its ground is is known
[[maybe_unused]] constexpr float kOwnSize[2] = {1.027f, 0.942f};  // Jason's and Lucia's, as the game has them (read off them when they're themselves)
constexpr float kLeastPct = 85.f;      // 1.3.9: a matched body (Clone, Full Swap, Body Swap) is as small as the grown person it is
constexpr float kLeastSize = 0.90f;    // and never less than this, whatever a save or a code says: grown people only
constexpr float kMatchStrength = 0.85f; // 1.3.3 (Nate: a clone's body "a bit exaggerated"): the match a little under theirs

// Face shape: head bones moved or scaled. Kinds: scale along the head's side / up / forward / all axes, move sideways
// (mirrored on the right), up, forward, back. lo / hi in the bone's units (scale share or metres). Adults only: the
// head and the eyes can only grow a little (0.10 and 0.12), and with the size floor no child-like proportions can be
// made. Don't widen these.
enum FaceKind { F_SIDE, F_UP, F_FWD, F_ALL, F_MSIDE, F_MUP, F_MFWD, F_MBACK, F_MESH };  // F_MESH: no bone (facemesh.cpp, 1.3.3)
struct FaceCtl { const char* key; const char* label; int section; const char* bone[2]; int kind; float lo, hi; bool random; };
enum FaceSection { S_HEAD, S_JAW, S_CHEEKS, S_EYES, S_NOSE, S_LIPS, S_BROWS, S_EARS, S_NECK, S_COUNT };
const char* const kFaceSection[S_COUNT] = {"Head", "Jaw & Chin", "Cheeks", "Eyes", "Nose", "Lips & Mouth", "Brows", "Ears", "Teeth & Neck"};
const FaceCtl kFace[] = {
    {"head_w", "Head Width", S_HEAD, {"bm_head", nullptr}, F_SIDE, -0.15f, 0.10f, true},
    {"head_h", "Head Height", S_HEAD, {"bm_head", nullptr}, F_UP, -0.15f, 0.10f, true},
    {"head_d", "Head Depth", S_HEAD, {"bm_head", nullptr}, F_FWD, -0.15f, 0.10f, true},
    {"occ", "Back of the Head", S_HEAD, {"bm_occipitalis", nullptr}, F_MBACK, -0.010f, 0.012f, true},
    {"jaw_s", "Jaw Size", S_JAW, {"fb_jaw", nullptr}, F_ALL, -0.12f, 0.12f, true},
    {"jaw_w", "Jaw Width", S_JAW, {"fb_jaw", nullptr}, F_SIDE, -0.25f, 0.25f, true},
    {"jaw_f", "Jaw Forward", S_JAW, {"fb_jaw", nullptr}, F_MFWD, -0.012f, 0.012f, true},
    {"jaw_u", "Jaw Height", S_JAW, {"fb_jaw", nullptr}, F_MUP, -0.012f, 0.012f, true},
    {"chin_s", "Chin Size", S_JAW, {"bm_chin", nullptr}, F_ALL, -0.30f, 0.30f, true},
    {"chin_w", "Chin Width", S_JAW, {"bm_chin", nullptr}, F_SIDE, -0.30f, 0.30f, true},
    {"chin_f", "Chin Forward", S_JAW, {"bm_chin", nullptr}, F_MFWD, -0.012f, 0.012f, true},
    {"chin_u", "Chin Height", S_JAW, {"bm_chin", nullptr}, F_MUP, -0.012f, 0.012f, true},
    {"cheek_s", "Cheek Fullness", S_CHEEKS, {"bm_l_cheek", "bm_r_cheek"}, F_ALL, -0.30f, 0.30f, true},
    {"cheek_o", "Cheeks Out", S_CHEEKS, {"bm_l_cheek", "bm_r_cheek"}, F_MSIDE, -0.010f, 0.010f, true},
    {"cheek_u", "Cheek Height", S_CHEEKS, {"bm_l_cheek", "bm_r_cheek"}, F_MUP, -0.010f, 0.010f, true},
    {"eye_s", "Eye Size", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_ALL, -0.12f, 0.12f, true},
    {"eye_o", "Eye Spacing", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_MSIDE, -0.004f, 0.004f, true},
    {"eye_u", "Eye Height", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_MUP, -0.004f, 0.004f, true},
    {"eye_f", "Eye Depth", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_MFWD, -0.004f, 0.004f, true},
    {"iris_s", "Iris Size", S_EYES, {"fb_l_iris", "fb_r_iris"}, F_ALL, -0.25f, 0.25f, false},
    {"pupil_s", "Pupil Size", S_EYES, {"fb_l_pupil", "fb_r_pupil"}, F_ALL, -0.50f, 0.80f, false},
    {"ear_s", "Ear Size", S_EARS, {"earrig_l_canal", "earrig_r_canal"}, F_ALL, -0.25f, 0.30f, true},
    {"ear_o", "Ears Out", S_EARS, {"earrig_l_canal", "earrig_r_canal"}, F_MSIDE, -0.008f, 0.008f, true},
    {"ear_u", "Ear Height", S_EARS, {"earrig_l_canal", "earrig_r_canal"}, F_MUP, -0.008f, 0.008f, true},
    {"ear_lobe", "Earlobe Size", S_EARS, {"earrig_l_lobe", "earrig_r_lobe"}, F_ALL, -0.40f, 0.60f, true},
    {"ear_top_u", "Ear Tips Height", S_EARS, {"earrig_l_top", "earrig_r_top"}, F_MUP, -0.006f, 0.008f, true},
    {"ear_top_o", "Ear Tips Out", S_EARS, {"earrig_l_top", "earrig_r_top"}, F_MSIDE, -0.006f, 0.008f, true},
    {"teeth_s", "Teeth Size", S_NECK, {"fb_teeth_root_top", "fb_teeth_root_bot"}, F_ALL, -0.12f, 0.15f, false},
    {"throat", "Throat", S_NECK, {"bm_throat2", nullptr}, F_MFWD, -0.008f, 0.010f, true},
    {"neck_w", "Neck Sides", S_NECK, {"bm_l_mastoid2", "bm_r_mastoid2"}, F_MSIDE, -0.008f, 0.010f, true},
    // 1.3.3 (NYZADAYZ, Nate: "specific stuff like the nose"): the nose, lips and brows have no bones, so these reshape the
    // played character's own head model (facemesh.cpp). -1 .. 1; the distances are in facemesh.cpp.
    {"nose_w", "Nose Width", S_NOSE, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
    {"nose_l", "Nose Length", S_NOSE, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
    {"nose_u", "Nose Tip Height", S_NOSE, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
    {"nose_b", "Nose Bridge", S_NOSE, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
    {"nose_bw", "Bridge Width", S_NOSE, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
    {"lip_f", "Lip Fullness", S_LIPS, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
    {"mouth_w", "Mouth Width", S_LIPS, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
    {"mouth_u", "Mouth Height", S_LIPS, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
    {"brow_u", "Brow Height", S_BROWS, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
    {"brow_f", "Brow Ridge", S_BROWS, {nullptr, nullptr}, F_MESH, -1.f, 1.f, false},
};
constexpr int NF = int(sizeof kFace / sizeof kFace[0]);

// Clothes fit, in centimetres: a garment's own bones move outward (or inward) from the body. The last two move body
// bones along their own line (shoulder width, arm length), only longer.
struct FitCtl { const char* key; const char* label; const char* desc; float lo; };
const FitCtl kFit[] = {
    {"chest", "Clothes at the Chest", "Moves the clothes away from the body (or onto it) around the chest.", -6.f},
    {"waist", "Clothes at the Waist", "Around the waist and belly.", -6.f},
    {"hips", "Clothes at the Hips", "Around the hips and the butt.", -6.f},
    {"legs", "Clothes at the Legs", "Around the thighs and knees.", -6.f},
    {"shoulders", "Clothes at the Shoulders", "Around the shoulders and the neck.", -6.f},
    {"bust", "Bust of the Clothes", "The cups of a bra or a top's bust.", -6.f},
    {"shoulder_w", "Shoulder Width", "Each shoulder further out: the body and what's worn on it move together.", 0.f},
    {"arm_len", "Arm Length", "Longer arms: the body and what's worn on it move together.", 0.f},
};
constexpr int NFIT = int(sizeof kFit / sizeof kFit[0]);
constexpr int kFitAxial = 6;     // groups from here on move along the bone
constexpr float kFitHi = 10.f;   // centimetres
struct FitBone { const char* name; int grp; };
const FitBone kFitBones[] = {
    {"gm_bra_c_spine4_c", 5}, {"gm_bra_l_breast01_c", 5}, {"gm_bra_l_breast02_c", 5}, {"gm_bra_l_breast02_i", 5},
    {"gm_bra_l_breast02_o", 5}, {"gm_bra_l_breast03_c", 5}, {"gm_bra_l_breast03_i", 5}, {"gm_bra_l_breast03_o", 5},
    {"gm_bra_l_breast04_c", 5}, {"gm_bra_l_breast04_i", 5}, {"gm_bra_l_strap01_c", 5}, {"gm_bra_r_breast01_c", 5},
    {"gm_bra_r_breast02_c", 5}, {"gm_bra_r_breast02_i", 5}, {"gm_bra_r_breast02_o", 5}, {"gm_bra_r_breast03_c", 5},
    {"gm_bra_r_breast03_i", 5}, {"gm_bra_r_breast03_o", 5}, {"gm_bra_r_breast04_c", 5}, {"gm_bra_r_breast04_i", 5},
    {"gm_bra_r_strap01_c", 5},
    {"gm_l01_c_pelvis_cb", 2}, {"gm_l01_c_pelvis_cf", 2}, {"gm_l01_c_pelvis_cm", 2}, {"gm_l01_c_pelvis_l", 2},
    {"gm_l01_c_pelvis_lb", 2}, {"gm_l01_c_pelvis_lf", 2}, {"gm_l01_c_pelvis_r", 2}, {"gm_l01_c_pelvis_rb", 2},
    {"gm_l01_c_pelvis_rf", 2},
    {"gm_l01_c_spine0_cb", 1}, {"gm_l01_c_spine0_cf", 1}, {"gm_l01_c_spine0_l", 1}, {"gm_l01_c_spine0_lb", 1},
    {"gm_l01_c_spine0_lf", 1}, {"gm_l01_c_spine0_r", 1}, {"gm_l01_c_spine0_rb", 1}, {"gm_l01_c_spine0_rf", 1},
    {"gm_l01_c_spine1_cb", 1}, {"gm_l01_c_spine1_cf", 1}, {"gm_l01_c_spine1_l", 1}, {"gm_l01_c_spine1_lb", 1},
    {"gm_l01_c_spine1_lf", 1}, {"gm_l01_c_spine1_r", 1}, {"gm_l01_c_spine1_rb", 1}, {"gm_l01_c_spine1_rf", 1},
    {"gm_l01_l_knee_cb", 3}, {"gm_l01_l_knee_cf", 3}, {"gm_l01_l_knee_i", 3}, {"gm_l01_l_knee_o", 3},
    {"gm_l01_l_thigh01_cb", 3}, {"gm_l01_l_thigh01_cf", 3}, {"gm_l01_l_thigh01_i", 3}, {"gm_l01_l_thigh01_o", 3},
    {"gm_l01_l_thigh02_cb", 3}, {"gm_l01_l_thigh02_cf", 3}, {"gm_l01_l_thigh02_i", 3}, {"gm_l01_l_thigh02_o", 3},
    {"gm_l01_l_thighbutt_cb", 2},
    {"gm_l01_r_knee_cb", 3}, {"gm_l01_r_knee_cf", 3}, {"gm_l01_r_knee_i", 3}, {"gm_l01_r_knee_o", 3},
    {"gm_l01_r_thigh01_cb", 3}, {"gm_l01_r_thigh01_cf", 3}, {"gm_l01_r_thigh01_i", 3}, {"gm_l01_r_thigh01_o", 3},
    {"gm_l01_r_thigh02_cb", 3}, {"gm_l01_r_thigh02_cf", 3}, {"gm_l01_r_thigh02_i", 3}, {"gm_l01_r_thigh02_o", 3},
    {"gm_l01_r_thighbutt_cb", 2},
    {"gm_u01_c_neck1_cb", 4}, {"gm_u01_c_neck1_cf", 4}, {"gm_u01_c_neck1_lb", 4}, {"gm_u01_c_neck1_lf", 4},
    {"gm_u01_c_neck1_rb", 4}, {"gm_u01_c_neck1_rf", 4},
    {"gm_u01_c_pelvis_cb", 2}, {"gm_u01_c_pelvis_cf", 2}, {"gm_u01_c_pelvis_l", 2}, {"gm_u01_c_pelvis_lb", 2},
    {"gm_u01_c_pelvis_lf", 2}, {"gm_u01_c_pelvis_r", 2}, {"gm_u01_c_pelvis_rb", 2}, {"gm_u01_c_pelvis_rf", 2},
    {"gm_u01_c_spine0_cb", 1}, {"gm_u01_c_spine0_cf", 1}, {"gm_u01_c_spine0_l", 1}, {"gm_u01_c_spine0_lb", 1},
    {"gm_u01_c_spine0_lf", 1}, {"gm_u01_c_spine0_r", 1}, {"gm_u01_c_spine0_rb", 1}, {"gm_u01_c_spine0_rf", 1},
    {"gm_u01_c_spine1_cb", 1}, {"gm_u01_c_spine1_cf", 1}, {"gm_u01_c_spine1_l", 1}, {"gm_u01_c_spine1_lb", 1},
    {"gm_u01_c_spine1_lf", 1}, {"gm_u01_c_spine1_r", 1}, {"gm_u01_c_spine1_rb", 1}, {"gm_u01_c_spine1_rf", 1},
    {"gm_u01_c_spine3_cb", 0}, {"gm_u01_c_spine3_cf", 0}, {"gm_u01_c_spine3_l", 0}, {"gm_u01_c_spine3_lb", 0},
    {"gm_u01_c_spine3_lf", 0}, {"gm_u01_c_spine3_r", 0}, {"gm_u01_c_spine3_rb", 0}, {"gm_u01_c_spine3_rf", 0},
    {"gm_u01_c_spine4_cb", 0}, {"gm_u01_c_spine4_cf", 0}, {"gm_u01_c_spine4_lb", 0}, {"gm_u01_c_spine4_lf", 0},
    {"gm_u01_c_spine4_rb", 0}, {"gm_u01_c_spine4_rf", 0},
    {"gm_u01_c_spine5_cb", 0}, {"gm_u01_c_spine5_cf", 0}, {"gm_u01_c_spine5_lb", 0}, {"gm_u01_c_spine5_lf", 0},
    {"gm_u01_c_spine5_rb", 0}, {"gm_u01_c_spine5_rf", 0},
    {"gm_u01_c_thigh01_cb", 3}, {"gm_u01_c_thigh01_cf", 3}, {"gm_u01_c_trap", 4},
    {"gm_u01_l_armpit", 0}, {"gm_u01_l_delt_b", 4}, {"gm_u01_l_delt_f", 4}, {"gm_u01_l_delt_o", 4},
    {"gm_u01_l_thigh01_cb", 3}, {"gm_u01_l_thigh01_cf", 3}, {"gm_u01_l_thigh01_o", 3}, {"gm_u01_l_trap", 4},
    {"gm_u01_r_armpit", 0}, {"gm_u01_r_delt_b", 4}, {"gm_u01_r_delt_f", 4}, {"gm_u01_r_delt_o", 4},
    {"gm_u01_r_thigh01_cb", 3}, {"gm_u01_r_thigh01_cf", 3}, {"gm_u01_r_thigh01_o", 3}, {"gm_u01_r_trap", 4},
    {"skel_l_upperarm", 6}, {"skel_r_upperarm", 6},
    {"skel_l_forearm", 7}, {"skel_r_forearm", 7}, {"skel_l_hand", 7}, {"skel_r_hand", 7},
};
constexpr int NFB = int(sizeof kFitBones / sizeof kFitBones[0]);

// Bounce: 0 is the game's own motion.
struct BounceCtl { const char* key; const char* label; const char* desc; float hi, def; };
const BounceCtl kBounce[] = {
    {"breast", "Breast Bounce", "Breasts bounce as the body moves (0: the game's own motion). Clothing moves with "
                                "them.", 200.f, 0.f},
    {"butt", "Butt Bounce", "The butt bounces as the body moves (0: the game's own motion). Clothing moves with it.", 200.f, 0.f},
    {"soft", "Bounce Softness", "How slowly it swings: higher is softer and slower.", 100.f, 50.f},
    {"settle", "Bounce Settling", "How long it keeps swinging after a move: higher swings on for longer.", 100.f, 50.f},
};
const char* const kBounceBone[2][2] = {{"sec_l_full_breast", "sec_r_full_breast"}, {"bm_l_butt", "bm_r_butt"}};

// ============================================================================================
//  Each character's choices (the engine\bodyshape.ini)
// ============================================================================================
enum Who { JASON = 0, LUCIA = 1, OTHER = 2 };  // OTHER (2.0.0 beta 5): somebody else you are, neither of the two; never kept in bodyshape.ini
constexpr uint32_t kJasonHash = 0x072B3FF4u, kLuciaHash = 0xD058819Fu;
struct Shape {
    float body[NC] = {};       // percent: + the "more" input, - the "less" input
    float size = 100.f;        // percent of the character's own size (1.3.3: down to 97, a matched smaller body)
    float face[NF] = {};       // percent of the control's range, -100 .. 100
    float fit[NFIT] = {};      // centimetres
    float bounce[4] = {0.f, 0.f, 50.f, 50.f};
    bool stand = true;         // a taller body stands on straight legs
    std::map<uint32_t, float> base;  // the character's own control values, read before anything was written
    // 1.4.1: the ones of those read in somebody else's look: that person's. The sliders matched to them count from there, so they
    // stay till every slider is back at 0 with the look off. real: what the body has of its own for them, seen meanwhile
    std::set<uint32_t> lent;
    std::map<uint32_t, float> real;
    float own = 0.f;           // the character's own size factor (0: not read yet)
    float ground = 0.f;        // 1.3.9: how far under them the ground is at a natural size (standing.h; 0: not seen yet)
    standing::Sole sole;       // and how a foot lies on it, off somebody it was seen on
    bool oldSize = false;      // set by a version that stopped at 97% and at 100% (sizeOfSwap)
};
struct Dof { uint32_t id; float value; bool has; };  // one control of a body: its value when it can be read
Shape g_s[3];
int g_who = -1;                // whose body is on screen now: JASON, LUCIA, OTHER, or -1 (none: another model, no game)
Shape& cur() { return g_s[g_who == JASON ? JASON : g_who == OTHER ? OTHER : LUCIA]; }
const char* whoKey(int w) { return w == JASON ? "jason" : w == OTHER ? "ped" : "lucia"; }
const char* whoName(int w) { return w == JASON ? "Jason" : w == OTHER ? "Your Ped" : "Lucia"; }
bool g_loaded = false, g_dirtySave = false;
double g_saveAt = 0;
float g_macro[2] = {};         // the Body Fat and Body Muscle rows (an average, set from the controls when a page opens)
int g_root = -1, g_groupMenu[G_COUNT] = {}, g_faceMenu = -1, g_faceSect[S_COUNT] = {}, g_fitMenu = -1, g_bounceMenu = -1;
bool g_faceDirty = true, g_fitDirty = true, g_bounceDirty = true, g_bodyDirty = true;

std::wstring iniPath() { return util::stateDir() + L"bodyshape.ini"; }

void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    if (!ini.load(iniPath())) return;
    for (int w = 0; w < 2; ++w) {
        Shape& s = g_s[w];
        const std::string p = std::string(whoKey(w)) + ".";
        for (int i = 0; i < NC; ++i) s.body[i] = std::min(150.f, std::max(-100.f, ini.getf(p + "body." + kControls[i].key, 0.f)));
        s.size = std::min(200.f, std::max(kLeastPct, ini.getf(p + "size", 100.f)));
        for (int i = 0; i < NF; ++i) s.face[i] = std::min(100.f, std::max(-100.f, ini.getf(p + "face." + kFace[i].key, 0.f)));
        for (int i = 0; i < NFIT; ++i) s.fit[i] = std::min(kFitHi, std::max(kFit[i].lo, ini.getf(p + "fit." + kFit[i].key, 0.f)));
        for (int i = 0; i < 4; ++i) s.bounce[i] = std::min(kBounce[i].hi, std::max(0.f, ini.getf(p + "bounce." + kBounce[i].key, kBounce[i].def)));
        s.stand = ini.geti(p + "stand", 1) != 0;
        const float own = ini.getf(p + "own_size", 0.f);
        s.own = std::isfinite(own) && own > 0.8f && own < 1.25f ? own : 0.f;
        const float ground = ini.getf(p + "ground", 0.f);
        s.ground = std::isfinite(ground) && ground > 0.6f && ground < 1.4f ? ground : 0.f;
        float sole[standing::Sole::kAll] = {};
        for (int i = 0; i < standing::Sole::kAll; ++i) sole[i] = ini.getf(p + "sole." + std::to_string(i), 0.f);
        memcpy(&s.sole, sole, sizeof s.sole);
        if (!s.sole.known()) s.sole = {};
        s.oldSize = ini.geti(p + "size_worn", 0) == 0;
        const std::string bp = p + "base.", lp = p + "lent.";
        for (const auto& kv : ini.kv) {
            if (kv.first.compare(0, lp.size(), lp) == 0) s.lent.insert(uint32_t(strtoul(kv.first.c_str() + lp.size(), nullptr, 16)));
            if (kv.first.compare(0, bp.size(), bp) != 0) continue;
            const uint32_t id = uint32_t(strtoul(kv.first.c_str() + bp.size(), nullptr, 16));
            const float v = strtof(kv.second.c_str(), nullptr);
            if (id && std::isfinite(v) && s.base.size() < 4096) s.base[id] = ownValue(v);
        }
    }
}

void save() {
    util::Ini ini;
    auto num = [](float v) { char b[32]; snprintf(b, sizeof b, "%g", double(v)); return std::string(b); };
    for (int w = 0; w < 2; ++w) {
        const Shape& s = g_s[w];
        const std::string p = std::string(whoKey(w)) + ".";
        for (int i = 0; i < NC; ++i) if (s.body[i] != 0) ini.set(p + "body." + kControls[i].key, num(s.body[i]));
        if (s.size != 100.f) ini.set(p + "size", num(s.size));
        for (int i = 0; i < NF; ++i) if (s.face[i] != 0) ini.set(p + "face." + kFace[i].key, num(s.face[i]));
        for (int i = 0; i < NFIT; ++i) if (s.fit[i] != 0) ini.set(p + "fit." + kFit[i].key, num(s.fit[i]));
        for (int i = 0; i < 4; ++i) if (s.bounce[i] != kBounce[i].def) ini.set(p + "bounce." + kBounce[i].key, num(s.bounce[i]));
        if (!s.stand) ini.seti(p + "stand", 0);
        if (s.own > 0) ini.set(p + "own_size", num(s.own));
        if (s.ground > 0) ini.set(p + "ground", num(s.ground));
        if (s.sole.known()) {
            float sole[standing::Sole::kAll];
            memcpy(sole, &s.sole, sizeof s.sole);
            for (int i = 0; i < standing::Sole::kAll; ++i) ini.set(p + "sole." + std::to_string(i), num(sole[i]));
        }
        if (!s.oldSize) ini.seti(p + "size_worn", 1);
        for (uint32_t id : s.lent) { char k[16]; snprintf(k, sizeof k, "%08X", id); ini.seti(p + "lent." + k, 1); }
        for (const auto& b : s.base) { char k[16]; snprintf(k, sizeof k, "%08X", b.first); ini.set(p + "base." + k, num(b.second)); }
    }
    if (!ini.save(iniPath(), "# Outfit & Body Manager Body Shape (Wardrobe > Body Shape): what you set for Jason and Lucia.\n"
                             "# base.* are the character's own body values, read before anything was changed: delete this file to start over.\n"))
        util::log("bodyshape: could not write bodyshape.ini");
}
void touch() {
    failsafe::beforeChange("Body Shape");  // 0.12.0: the lead's restore point, before their first change (a flag check after that)
    g_dirtySave = true;
    g_saveAt = util::now() + 1.0;
}

bool anyBody(const Shape& s) { for (float v : s.body) if (v != 0) return true; return false; }
bool anyFace(const Shape& s) { for (float v : s.face) if (v != 0) return true; return false; }
bool anyFit(const Shape& s) { for (float v : s.fit) if (v != 0) return true; return false; }
bool anyBounce(const Shape& s) { return s.bounce[0] > 0 || s.bounce[1] > 0; }
bool anyActive(const Shape& s) { return anyBody(s) || s.size != 100.f || anyFace(s) || anyFit(s) || anyBounce(s); }
float faceValue(int i, float pct) { return pct >= 0 ? pct / 100.f * kFace[i].hi : -pct / 100.f * kFace[i].lo; }

// ============================================================================================
//  The game (build 1.0.2.1, MSVC builds only)
// ============================================================================================
bool g_simOn = false;          // the simulator: the menu acts as if the game were there (no game access)
int g_simWho = LUCIA;
std::string g_why;             // why the body controls can't run ("" when they can)
std::string g_poseWhy;         // why face / fit / bounce / standing can't run
int g_state = 0;               // 0 not checked, 1 usable, -1 not usable

#if defined(_WIN32) && defined(_MSC_VER)
constexpr uint32_t kImageSize = gameimage::kSize;  // the game's own part of the copy in memory
constexpr uint32_t kEntityFromId = 0x04D9FA40, kSetParam = 0x04F95310;
constexpr uint32_t kBoneIndex = 0x000746E0, kSkelUpdate = 0x04DA4DB0, kSkelPose = 0x04DA5740;
constexpr uint32_t kWorldPos = 0x04FB4F10, kWorldRot = 0x05129280;
constexpr uint32_t kCopyJob = 0x048ADB00, kPoseJob = 0x048AB3F0, kPoseJobRet = 0x048AB43B;
constexpr uint32_t kType3 = 0x0ABC3B18, kType1 = 0x099A9FE8, kType2 = 0x0A95DF30;
constexpr uint32_t kBodyDof = 0x2DEEFADD;
constexpr size_t kEcsOff = 0x9C;
struct Sig { uint32_t rva; uint8_t n; uint8_t b[24]; };
const Sig kCoreSigs[] = {
    {kEntityFromId, 16, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x09, 0x48, 0x8B}},
    {kSetParam, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58}},
};
const Sig kPoseSigs[] = {
    {kBoneIndex, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38}},
    {kSkelUpdate, 16, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x8B, 0x81, 0xD4, 0x01, 0x00, 0x00, 0x85, 0xC0, 0x7E, 0x4A}},
    {kWorldPos, 16, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xF8, 0xFF}},
    {kWorldRot, 16, {0x56, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0xC5, 0x78, 0x29, 0x8C, 0x24, 0x80, 0x00}},
};
// The hooked routines' first whole instructions (what the stub runs before jumping on).
const Sig kPoseRoutine = {kSkelPose, 19, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x28, 0x01, 0x00, 0x00}};
const Sig kCopyRoutine = {kCopyJob, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38}};
const Sig kPoseJobRoutine = {kPoseJob, 15, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x41, 0x40}};

uintptr_t g_base = 0;

bool peek(uintptr_t a, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> bool rd(uintptr_t a, T& v) { return a > 0x10000 && peek(a, &v, sizeof(T)); }
bool readable(uintptr_t a, size_t n) {
    if (a < 0x10000 || !n) return false;
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(a), &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return false;
    return a + n <= reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
}
// 1.3.9: the size is held every frame, and each frame asked Windows about the same few blocks up to a dozen times. A block found
// readable is remembered for 2 s. Every read and write after it is guarded, and what's there is checked before it's changed.
bool readableLately(uintptr_t a, size_t n) {
    struct Block { uintptr_t lo, hi; };
    static Block known[16];
    static int count = 0;
    static double until = 0;
    const double now = util::now();
    if (now > until) count = 0, until = now + 2.0;
    for (int i = 0; i < count; ++i)
        if (a >= known[i].lo && a + n <= known[i].hi) return true;
    if (!readable(a, n)) return false;
    MEMORY_BASIC_INFORMATION mi{};
    if (count < 16 && VirtualQuery(reinterpret_cast<const void*>(a), &mi, sizeof mi))
        known[count++] = {reinterpret_cast<uintptr_t>(mi.BaseAddress), reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize};
    return true;
}
bool inImage(uintptr_t a) { return a >= g_base && a < g_base + kImageSize; }
bool sigOk(const Sig& s) {
    uint8_t now[24] = {};
    return g_base && peek(g_base + s.rva, now, s.n) && memcmp(now, s.b, s.n) == 0;
}
// Another mod already hooked the routine the same way (jmp [rip+0] to its stub, the rest nops): its jump is position
// independent, so our trampoline can run it in place of the routine's first bytes. Our stub then goes in front of
// theirs and both mods' callbacks run, so neither has to be switched off.
// Another mod's hook already at the routine's start, in one of the ways hooks are written: jmp [rip+0] with the address
// after it, jmp rel32 (MinHook's, as ViceHook's own bone poses use since 0.28: Nate's log, 22 Dec: "bone poses: ready"
// on this same routine, and then Body Shape's face, fit and bounce refused to run), or mov rax, imm64; jmp rax. Only the
// first instruction runs (it leaves), so what follows it doesn't matter; ours goes in front of it and calls it.
bool foreignJump(const Sig& s, uint64_t* toOut = nullptr) {
    uint8_t now[24] = {};
    if (!g_base || s.n < 14 || !peek(g_base + s.rva, now, s.n)) return false;
    uint64_t to = 0;
    if (now[0] == 0xFF && now[1] == 0x25 && !now[2] && !now[3] && !now[4] && !now[5]) memcpy(&to, now + 6, 8);
    else if (now[0] == 0xE9) {
        int32_t rel = 0;
        memcpy(&rel, now + 1, 4);
        to = g_base + s.rva + 5 + int64_t(rel);
    } else if (now[0] == 0x48 && now[1] == 0xB8 && now[10] == 0xFF && now[11] == 0xE0) memcpy(&to, now + 2, 8);
    else return false;
    if (toOut) *toOut = to;
    return to >= 0x10000 && readable(to, 16);
}
bool writeFloat(uintptr_t a, float v) {
    if (!readableLately(a, 4)) return false;
    __try {
        *reinterpret_cast<volatile float*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !rd(g_base + 0x3C, pe) || pe < 0x40 || pe > 0x1000 || !rd(g_base + pe + 8, stamp) || !rd(g_base + pe + 0x18 + 0x38, size)) {
        g_why = "the game image can't be read";
        return false;
    }
    if (!gameimage::known(stamp, size)) {
        g_why = "needs game build 1.0.2.1";
        return false;
    }
    for (const Sig& s : kCoreSigs)
        if (!gameimage::same(s.rva, s.b, s.n)) {
            g_why = "the game's body-shape routines aren't where 1.0.2.1 has them";
            util::log("bodyshape: locked: the bytes at RVA %08X don't match", s.rva);
            return false;
        }
    g_poseWhy.clear();
    for (const Sig& s : kPoseSigs)
        if (!gameimage::same(s.rva, s.b, s.n)) {
            g_poseWhy = "the game's skeleton routines aren't where 1.0.2.1 has them";
            util::log("bodyshape: face, fit, bounce and standing locked: the bytes at RVA %08X don't match", s.rva);
            break;
        }
    g_state = 1;
    util::log("bodyshape: bound (image %llX)%s", (unsigned long long)g_base, g_poseWhy.empty() ? "" : "; pose features off");
    return true;
}

// ---- body controls ------------------------------------------------------------------------
std::atomic<bool> g_coreFault{false};
uintptr_t guardedEntity(uint32_t id) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uint32_t)>(g_base + kEntityFromId)(id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_coreFault = true;
        return 0;
    }
}
bool guardedSet(uintptr_t store, uint32_t id, float v) {
    __try {
        reinterpret_cast<void (*)(uintptr_t, uint32_t, float)>(g_base + kSetParam)(store, id, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_coreFault = true;
        return false;
    }
}
// A component of an object by its type: six candidate slots at +0x18 + type * 6, 0x1E meaning none; the slot's
// pointer is at +0xA0 + slot * 8.
uintptr_t component(uintptr_t obj, size_t type) {
    for (int k = 0; k < 6; ++k) {
        uint8_t s = 0;
        if (!rd(obj + 0x18 + type * 6 + k, s)) return 0;
        if (s != 0x1E) {
            uintptr_t v = 0;
            return rd(obj + 0xA0 + size_t(s) * 8, v) ? v : 0;
        }
    }
    return 0;
}
uintptr_t storeOf(uintptr_t ped) {
    uint32_t ecs = 0;
    if (!ped || !rd(ped + kEcsOff, ecs) || !ecs) return 0;
    const uintptr_t ent = guardedEntity(ecs);
    uint8_t t3 = 0, t1 = 0, t2 = 0;
    if (!ent || !rd(g_base + kType3, t3) || !rd(g_base + kType1, t1) || !rd(g_base + kType2, t2)) return 0;
    const uintptr_t x = component(ent, t3);
    uintptr_t obj = 0, c = 0, s = 0;
    if (!x || !rd(x + 8, obj) || !obj) return 0;
    const uintptr_t a = component(obj, t1);
    uint8_t i = 0xFF;
    if (!a || !rd(a + 0x18, c) || !c || !rd(c + 0xC0 + t2, i) || i == 0xFF || !rd(c + 0x10 + size_t(i) * 8, s)) return 0;
    return s;
}
void dofsOf(uintptr_t s, std::vector<Dof>& out) {
    out.clear();
    uintptr_t list = 0, frame = 0;
    uint32_t n = 0;
    if (!s || !rd(s + 0x20, list) || !rd(s + 0x50, n) || n == 0 || n > 50000) return;
    rd(s + 0x68, frame);
    for (uint32_t k = 0; k < n; ++k) {
        uint32_t id = 0, ty = 0;
        uint16_t slot = 0;
        if (!rd(list + k * 12, id) || !rd(list + k * 12 + 4, ty) || !rd(list + k * 12 + 0xA, slot)) break;
        if (ty != kBodyDof && !anatomyControl(id)) continue;
        Dof d{id, 0.f, false};
        if (frame) d.has = rd(frame + size_t(slot) * 4, d.value) && std::isfinite(d.value);
        out.push_back(d);
    }
}

// ---- size ---------------------------------------------------------------------------------
// The four matrices that hold the size; only the ones that look like the ped's (same place, a size pair) are written.
bool sizeSet(uintptr_t ped, float want, float* old = nullptr) {
    float pm[16];
    if (!ped || !peek(ped + 0x40, pm, sizeof pm)) return false;
    uintptr_t oa = 0, ob = 0;
    rd(ped + 0x28, oa);
    rd(ped + 0x38, ob);
    const uintptr_t mats[4] = {ped + 0x40, oa > 0x10000 ? oa + 0x160 : 0, oa > 0x10000 ? oa + 0x1E0 : 0, ob > 0x10000 ? ob + 0x50 : 0};
    bool wrote = false;
    for (int k = 0; k < 4; ++k) {
        float m[16];
        if (!mats[k] || !readableLately(mats[k], sizeof m) || !peek(mats[k], m, sizeof m)) continue;
        const float w1 = m[7], w2 = m[11];
        if (!std::isfinite(w1) || !std::isfinite(w2) || std::fabs(w1) > 0.3f || std::fabs(w2) > 0.3f || std::fabs(w1 - w2) > 1e-5f) continue;
        if (std::fabs(m[12] - pm[12]) > 1.f || std::fabs(m[13] - pm[13]) > 1.f || std::fabs(m[14] - pm[14]) > 1.f) continue;
        if (k == 0 && old) *old = w1;
        if (std::fabs(w1 - want) < 1e-5f) continue;
        if (writeFloat(mats[k] + 0x1C, want) && writeFloat(mats[k] + 0x2C, want)) wrote = true;
    }
    return wrote;
}
float sizeNow(uintptr_t ped) {
    float m[16];
    if (!ped || !peek(ped + 0x40, m, sizeof m) || !std::isfinite(m[7]) || std::fabs(m[7]) > 0.3f || std::fabs(m[7] - m[11]) > 1e-5f) return 0.f;
    return 1.f + m[7];
}

// ============================================================================================
//  The pose hook
// ============================================================================================
constexpr uint64_t kPoseMagic = 0x3145534F504D424Full;     // "OBMPOSE1"
constexpr uint64_t kCopyMagic = 0x3259504F434D424Full;     // "OBMCOPY2"
constexpr uint64_t kPoseJobMagic = 0x33424F4A504D424Full;  // "OBMPJOB3"
struct Hook {
    uint64_t magic;
    uint64_t target;
    void* volatile cb;          // void (*)(uintptr_t first argument), or null
    volatile LONG busy;         // threads inside the callback
    uint32_t installed;
    uint8_t saved[24];
    uint64_t tramp;             // address of tramp (for the stub's indirect call)
    RUNTIME_FUNCTION rf;
    uint8_t unwind[12];
    uint8_t stub[0x60];
    uint8_t trampCode[0x40];
    // 1.3.3 (Nate's crash, 22 Dec: game+0x4DA574B read from 0, the moment the nose was edited after ViceHook's bone poses
    // went in): over another mod's hook only that hook's own bytes are changed, so its trampoline, which goes back into
    // the routine after them, still lands on whole instructions. 0 our own jump (the routine was the game's), 1 their
    // jmp rel32 pointed at a relay of ours near the game (jmp [rip+0] to the stub), 2 their jmp [rip+0]'s address, 3
    // their mov rax, imm64's value.
    uint32_t mode;
    uint64_t relay;
};
struct HookSite { const char* what; const char* env; uint64_t magic; const Sig* sig; Hook* h; };
HookSite g_sites[4] = {
    {"pose", "OBM_POSE_HOOK", kPoseMagic, &kPoseRoutine, nullptr},
    {"copy job", "OBM_COPY_HOOK", kCopyMagic, &kCopyRoutine, nullptr},
    {"pose job", "OBM_POSEJOB_HOOK", kPoseJobMagic, &kPoseJobRoutine, nullptr},
    {"self-test", "OBM_SELFTEST_HOOK", 0x54534C4553424F4Full, &kPoseRoutine, nullptr},  // 1.3.3: hookChainSelfTest only
};
enum { H_POSE, H_COPY, H_POSEJOB, H_TEST };

void emit(uint8_t*& p, std::initializer_list<uint8_t> b) { for (uint8_t x : b) *p++ = x; }
void rel32(uint8_t*& p, const volatile void* target) {
    const int32_t r = int32_t(reinterpret_cast<intptr_t>(const_cast<void*>(target)) - reinterpret_cast<intptr_t>(p + 4));
    memcpy(p, &r, 4);
    p += 4;
}
// The stub: push rbx; push rsi; sub rsp,28h; mov rbx,rcx; call [tramp] (the routine's first bytes, then on into it);
// mov rsi,rax; lock inc [busy]; mov rax,[cb]; if rax: mov rcx,rbx; call rax; lock dec [busy]; mov rax,rsi; return.
// rdx, r8 and r9 reach the routine untouched (it takes no stack arguments: checked in the executable).
void buildHook(Hook* h, uintptr_t target, size_t patch, uint64_t magic) {
    memset(h, 0, sizeof *h);
    h->magic = magic;
    h->target = target;
    memcpy(h->saved, reinterpret_cast<const void*>(target), patch);
    uint8_t* t = h->trampCode;
    if (h->saved[0] == 0xE9) {  // 1.3.3: another hook's jmp rel32 first: the trampoline jumps where it goes, by address
        int32_t rel = 0;
        memcpy(&rel, h->saved + 1, 4);
        const uint64_t to = target + 5 + int64_t(rel);
        emit(t, {0xFF, 0x25, 0, 0, 0, 0});
        memcpy(t, &to, 8);
        t += 8;
    } else {
        memcpy(t, h->saved, patch);
        t += patch;
    }
    emit(t, {0xFF, 0x25, 0, 0, 0, 0});
    const uint64_t back = target + patch;
    memcpy(t, &back, 8);
    h->tramp = reinterpret_cast<uint64_t>(h->trampCode);
    uint8_t* p = h->stub;
    emit(p, {0x53, 0x56, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCB});
    emit(p, {0xFF, 0x15});
    rel32(p, &h->tramp);
    emit(p, {0x48, 0x89, 0xC6, 0xF0, 0xFF, 0x05});
    rel32(p, &h->busy);
    emit(p, {0x48, 0x8B, 0x05});
    rel32(p, &h->cb);
    emit(p, {0x48, 0x85, 0xC0, 0x74, 0x05, 0x48, 0x89, 0xD9, 0xFF, 0xD0});
    emit(p, {0xF0, 0xFF, 0x0D});
    rel32(p, &h->busy);
    emit(p, {0x48, 0x89, 0xF0, 0x48, 0x83, 0xC4, 0x28, 0x5E, 0x5B, 0xC3});
    // unwind data (push rbx, push rsi, sub rsp 28h), so the system and RtlVirtualUnwind can walk through the stub
    const uint8_t uw[12] = {0x01, 0x06, 0x03, 0x00, 0x06, 0x42, 0x02, 0x60, 0x01, 0x30, 0x00, 0x00};
    memcpy(h->unwind, uw, sizeof uw);
    const auto base = reinterpret_cast<uintptr_t>(h);
    h->rf.BeginAddress = DWORD(reinterpret_cast<uintptr_t>(h->stub) - base);
    h->rf.EndAddress = DWORD(reinterpret_cast<uintptr_t>(p) - base);
    h->rf.UnwindData = DWORD(reinterpret_cast<uintptr_t>(h->unwind) - base);
}
// Writes over code in up to three places while every other thread is held, and only if none of them is inside any of those
// bytes. Nothing in the held part allocates or takes a lock. Returns the threads held, or -1/-2/-3.
// 1.3.9 (Nate's log, 25 Dec 23:31:12.9 to 23:31:13.8: a frame of 908 ms): holding 222 threads takes about 0.3 s, and each of the
// three hooks did that for itself: they go in together now.
struct Patch { uintptr_t target = 0; uint8_t bytes[24] = {}; size_t n = 0; };
int patchCode(const Patch* patches, int places) {
    HANDLE th[1024];
    char held[1024] = {};
    int count = 0;
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{};
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te))
        do {
            if (te.th32OwnerProcessID == pid && te.th32ThreadID != me && count < 1024)
                if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID)) th[count++] = h;
        } while (Thread32Next(snap, &te));
    CloseHandle(snap);
    int result = 0;
    for (int i = 0; i < count; ++i) held[i] = SuspendThread(th[i]) != DWORD(-1);
    for (int i = 0; i < count && result == 0; ++i) {
        if (!held[i]) continue;
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(th[i], &c))
            for (int k = 0; k < places; ++k)
                if (c.Rip >= patches[k].target && c.Rip < patches[k].target + patches[k].n) result = -2;
    }
    if (result == 0) {
        DWORD old[3] = {};
        int open = 0;  // all of them can be written, or none is
        while (open < places && open < 3 && VirtualProtect(reinterpret_cast<void*>(patches[open].target), patches[open].n, PAGE_EXECUTE_READWRITE, &old[open])) ++open;
        result = open == places ? 1 : -3;
        for (int k = 0; k < places && result == 1; ++k) memcpy(reinterpret_cast<void*>(patches[k].target), patches[k].bytes, patches[k].n);
        while (open-- > 0) {  // last first: two of them can be on the same page
            void* const at = reinterpret_cast<void*>(patches[open].target);
            DWORD was = 0;
            VirtualProtect(at, patches[open].n, old[open], &was);
            FlushInstructionCache(GetCurrentProcess(), at, patches[open].n);
        }
    }
    for (int i = 0; i < count; ++i) {
        if (held[i]) ResumeThread(th[i]);
        CloseHandle(th[i]);
    }
    return result == 1 ? count : result;
}
// A stub put in place by an earlier copy of the engine in this game (before an Insert reload): found by its address, kept in
// the process environment.
Hook* findHook(const HookSite& s) {
    char v[40] = {};
    if (!GetEnvironmentVariableA(s.env, v, sizeof v)) return nullptr;
    const auto a = uintptr_t(_strtoui64(v, nullptr, 16));
    Hook probe{};
    if (a < 0x10000 || !readable(a, sizeof(Hook)) || !peek(a, &probe, sizeof probe) || probe.magic != s.magic || probe.target != g_base + s.sig->rva)
        return nullptr;
    return reinterpret_cast<Hook*>(a);
}
// Our jump: jmp [rip+0] to the stub, the rest nops (mode 0); over another mod's hook (modes 1 to 3), its own bytes
// with only their destination changed: N is then how many bytes change, the rest of `out` is what's there now.
size_t jumpBytes(const Hook* h, uint8_t* out, size_t n) {
    const uint64_t to = reinterpret_cast<uint64_t>(h->stub);
    if (h->mode == 0) {
        memset(out, 0x90, n);
        out[0] = 0xFF, out[1] = 0x25;
        out[2] = out[3] = out[4] = out[5] = 0;
        memcpy(out + 6, &to, 8);
        return n;
    }
    memcpy(out, h->saved, n);
    if (h->mode == 1) {
        const int32_t rel = int32_t(int64_t(h->relay) - int64_t(h->target + 5));
        memcpy(out + 1, &rel, 4);
        return 5;
    }
    if (h->mode == 2) { memcpy(out + 6, &to, 8); return 14; }
    memcpy(out + 2, &to, 8);  // mode 3
    return 12;
}
// A page within 2 GB of the routine, for the jmp rel32 to reach (as MinHook places its own relays).
uint64_t allocNear(uintptr_t target) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uint64_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const uint64_t start = target & ~(gran - 1);
    for (uint64_t d = gran; d < 0x7FF00000ull; d += gran)
        for (int side = 0; side < 2; ++side) {
            const uint64_t a = side ? start + d : start - d;
            if (!side && start < d + 0x10000) continue;
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
                const int64_t dist = int64_t(reinterpret_cast<uint64_t>(p)) - int64_t(target + 5);
                if (dist > -0x7FFF0000ll && dist < 0x7FFF0000ll) return reinterpret_cast<uint64_t>(p);
                VirtualFree(p, 0, MEM_RELEASE);
            }
        }
    return 0;
}
// Everything a hook needs but the write itself: its bytes in OUT (n 0: it's in place already). "" or why not.
std::string readyHook(int which, Patch* out) {
    HookSite& s = g_sites[which];
    if (!s.h) s.h = findHook(s);
    const uintptr_t target = g_base + s.sig->rva;
    if (s.h && s.h->installed) {
        uint8_t want[24], now[24] = {};
        const size_t k = jumpBytes(s.h, want, s.sig->n);
        if (peek(target, now, k) && memcmp(now, want, k) == 0) return "";
        return std::string("the game's ") + s.what + " routine was changed by something else";
    }
    if (!sigOk(*s.sig)) {
        if (!foreignJump(*s.sig)) return std::string("the game's ") + s.what + " routine isn't what 1.0.2.1 has (another mod may hook it)";
        util::log("bodyshape: %s routine: another mod's hook is already there; ours goes in front of it", s.what);
    }
    if (!s.h) {
        auto* h = static_cast<Hook*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!h) return "no memory for the stub";
        buildHook(h, target, s.sig->n, s.magic);
        // 1.3.3: over another mod's hook, its bytes only (see Hook::mode)
        if (!sigOk(*s.sig)) {
            if (h->saved[0] == 0xE9) {
                h->relay = allocNear(target);
                if (!h->relay) { VirtualFree(h, 0, MEM_RELEASE); return "no memory near the game for the relay"; }
                uint8_t r[14] = {0xFF, 0x25, 0, 0, 0, 0};
                const uint64_t to = reinterpret_cast<uint64_t>(h->stub);
                memcpy(r + 6, &to, 8);
                memcpy(reinterpret_cast<void*>(h->relay), r, sizeof r);
                FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(h->relay), sizeof r);
                h->mode = 1;
            } else h->mode = h->saved[0] == 0xFF ? 2 : 3;
            util::log("bodyshape: %s routine: only the other hook's %s changed (its own code goes on as it was)", s.what,
                      h->mode == 1 ? "jump (to a relay of ours)" : "jump's address");
        }
        FlushInstructionCache(GetCurrentProcess(), h, 0x1000);
        if (!RtlAddFunctionTable(&h->rf, 1, reinterpret_cast<DWORD64>(h))) util::log("bodyshape: %s stub: unwind data not registered (continuing)", s.what);
        char v[40];
        snprintf(v, sizeof v, "%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(h)));
        SetEnvironmentVariableA(s.env, v);
        s.h = h;
    }
    out->target = target;
    out->n = jumpBytes(s.h, out->bytes, s.sig->n);
    return "";
}
// "" or why not. Several at once: all of them go in, or none.
std::string installHooks(std::initializer_list<int> which) {
    Patch p[3];
    int at[3], places = 0;
    for (int w : which) {
        if (const std::string why = readyHook(w, &p[places]); !why.empty()) return why;
        if (p[places].n) at[places++] = w;
    }
    if (!places) return "";
    int r = -2;
    const double t0 = util::now();
    for (int tries = 0; tries < 20 && r == -2; ++tries) r = patchCode(p, places);
    if (r < 0) return r == -1 ? "could not list the game's threads" : r == -2 ? "a game thread stayed inside the routine" : "the game's code can't be changed";
    for (int k = 0; k < places; ++k) {
        HookSite& s = g_sites[at[k]];
        s.h->installed = 1;
        util::log("bodyshape: %s hook in place at %p (stub %p, %d threads held for the write%s)", s.what, reinterpret_cast<void*>(p[k].target), static_cast<void*>(s.h->stub), r,
                  k ? ", with the one before" : util::fmt(", %.0f ms", (util::now() - t0) * 1000.0).c_str());
    }
    return "";
}
std::string installHook(int which) { return installHooks({which}); }
void attach(int which, void (*cb)(uintptr_t)) {
    Hook* h = g_sites[which].h;
    if (h && h->installed) InterlockedExchangePointer(&h->cb, reinterpret_cast<void*>(cb));
}
void detachAll(bool wait) {
    for (HookSite& s : g_sites) {
        if (!s.h) s.h = findHook(s);
        if (s.h) InterlockedExchangePointer(&s.h->cb, nullptr);
    }
    if (!wait) return;
    for (HookSite& s : g_sites)
        if (s.h)
            for (int i = 0; i < 2000 && s.h->busy > 0; ++i) Sleep(1);
}

// ---- the skeleton ---------------------------------------------------------------------------
// A skeleton object: +0 the pose buffer (48 bytes per slot: rotation, translation, scale; locals for n slots, then the
// root and the object-space transforms, then the bone -> slot table), +0x1D0 bones of the rig, +0x1D4 all bones,
// +0x1D8 posed slots.
struct Skel {
    uintptr_t obj = 0, buf = 0;
    int n = 0;
    uint32_t count = 0, n0 = 0;
    uintptr_t slotTab() const { return buf + size_t(2 * n + 1) * 48; }
};
uintptr_t guardedGetter(uintptr_t fn, uintptr_t ctx) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uintptr_t)>(fn)(ctx);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool openSkel(uintptr_t ped, Skel& s) {
    s = {};
    uintptr_t vt = 0, fn = 0, parts = 0;
    if (!ped || !rd(ped, vt) || !inImage(vt) || !rd(vt + 0xA8, fn) || !inImage(fn)) return false;
    const uintptr_t obj = guardedGetter(fn, ped);
    int32_t n = 0;
    uint32_t p = 0;
    if (obj < 0x10000 || !rd(obj, s.buf) || !rd(obj + 0x14, p) || !rd(obj + 0x1D0, s.n0) || !rd(obj + 0x1D4, s.count) || !rd(obj + 0x1D8, n)) return false;
    (void)parts;
    if (n <= 0 || n > 2048 || s.count == 0 || s.count > 4096 || p == 0 || p > 48 || s.n0 > s.count) return false;
    s.n = n;
    if (!readable(s.buf, size_t(2 * n + 1) * 48 + size_t(s.count) * 4)) return false;
    s.obj = obj;
    return true;
}
int boneIndex(uintptr_t skel, const char* name) {
    int ix = -1;
    const uint32_t id = util::joaat(name);
    __try {
        if (!reinterpret_cast<bool (*)(uintptr_t, uint32_t, int*)>(g_base + kBoneIndex)(skel, id, &ix)) ix = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ix = -1;
    }
    return ix;
}
int slotOf(const Skel& s, int bone) {
    int16_t slot = -1;
    if (bone < 0 || bone >= int(s.count) || !rd(s.slotTab() + size_t(bone) * 2, slot) || slot < 0 || slot >= s.n) return -1;
    return slot;
}
// 1.3.9: a build of the body can give the bones other places without another skeleton or another number of them.
uint32_t tableOf(const Skel& s) {
    static std::vector<uint8_t> t;
    t.resize(size_t(s.count) * 2);
    if (!peek(s.slotTab(), t.data(), t.size())) return 0;
    uint32_t h = 2166136261u;
    for (const uint8_t b : t) h = (h ^ b) * 16777619u;
    return h ? h : 1;
}
int parentOf(const Skel& s, int bone) {
    int16_t parent = -1;
    if (bone < 0) return -1;
    if (bone < int(s.n0)) {
        uintptr_t sd = 0, par0 = 0;
        if (rd(s.obj + 0x18, sd) && sd > 0x10000 && rd(sd + 0x40, par0) && par0 > 0x10000) rd(par0 + size_t(bone) * 2, parent);
    } else {
        uintptr_t par1 = 0;
        if (rd(s.obj + 0x198, par1) && par1 > 0x10000) rd(par1 + size_t(bone - s.n0) * 2, parent);
    }
    return parent;
}
struct alignas(16) V4 { float x = 0, y = 0, z = 0, w = 0; };
bool worldPos(uintptr_t skel, int bone, float* o) {
    V4 v;
    if (bone < 0) return false;
    __try {
        reinterpret_cast<void (*)(uintptr_t, V4*, int)>(g_base + kWorldPos)(skel, &v, bone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(v.x + v.y + v.z)) return false;
    o[0] = v.x, o[1] = v.y, o[2] = v.z;
    return true;
}
bool worldRot(uintptr_t skel, int bone, float* q) {
    V4 v;
    if (bone < 0) return false;
    __try {
        reinterpret_cast<void (*)(uintptr_t, V4*, int)>(g_base + kWorldRot)(skel, &v, bone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(v.x + v.y + v.z + v.w)) return false;
    q[0] = v.x, q[1] = v.y, q[2] = v.z, q[3] = v.w;
    return true;
}
inline void qrot(const float* q, const float* v, float* o) {
    const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    const float x = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    const float y = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    const float z = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
    o[0] = x, o[1] = y, o[2] = z;
}
inline void qmul(const float* a, const float* b, float* o) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    o[0] = x, o[1] = y, o[2] = z, o[3] = w;
}
inline float vlen(const float* v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
inline void arc(const float* a, const float* b, float* q) {  // the shortest turn taking direction a to direction b
    const float la = vlen(a), lb = vlen(b);
    q[0] = q[1] = q[2] = 0, q[3] = 1;
    if (la < 1e-5f || lb < 1e-5f) return;
    const float ua[3] = {a[0] / la, a[1] / la, a[2] / la}, ub[3] = {b[0] / lb, b[1] / lb, b[2] / lb};
    const float d = ua[0] * ub[0] + ua[1] * ub[1] + ua[2] * ub[2];
    if (d < -0.999f) return;
    const float c[4] = {ua[1] * ub[2] - ua[2] * ub[1], ua[2] * ub[0] - ua[0] * ub[2], ua[0] * ub[1] - ua[1] * ub[0], 1 + d};
    const float n = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2] + c[3] * c[3]);
    if (n < 1e-6f) return;
    for (int i = 0; i < 4; ++i) q[i] = c[i] / n;
}
using UpdateFn = void (*)(uintptr_t);

// Sets are bound on the UI fiber and read by whichever game thread poses the skeleton. Three of each rotate and a set
// is rebound at most every 100 ms, so a set a pose thread still reads is never the one being filled.
template <class T> struct Ring {
    T sets[3];
    std::atomic<T*> live{nullptr};
    int next = 0;
    double boundAt = -1;
    T* fresh() { T* s = &sets[next]; next = (next + 1) % 3; *s = T{}; return s; }
};

// Outfit & Body Manager 1.1.4: is the bone's value still the one we wrote? Within a hair, not to the last bit: the game
// can hand back what we wrote rounded (or nudged by its own pass over the pose), and an exact compare then took our
// value for the game's own and added the offset on top of it again, frame after frame. Walking, a player's thighs (the
// clothes fit around them) kept growing. A value the game really wrote anew is far from ours.
inline bool stillOurs(const float* d, const float* last, float tol) {
    return std::fabs(d[0] - last[0]) <= tol && std::fabs(d[1] - last[1]) <= tol && std::fabs(d[2] - last[2]) <= tol;
}
// The game's own value taken as the base, kept near the bone's rest (the value first seen, before anything of ours): a
// base that has wandered further than any pose moves the bone is ours coming back, and goes back to the rest.
inline void takeBase(float* bt, const float* d, float* rest, bool& restSeen, float spread) {
    bt[0] = d[0], bt[1] = d[1], bt[2] = d[2];
    if (!restSeen) { memcpy(rest, bt, 12); restSeen = true; return; }
    const float dx = bt[0] - rest[0], dy = bt[1] - rest[1], dz = bt[2] - rest[2];
    const float r = std::sqrt(rest[0] * rest[0] + rest[1] * rest[1] + rest[2] * rest[2]);
    if (std::sqrt(dx * dx + dy * dy + dz * dz) > spread + r * 0.25f) memcpy(bt, rest, 12);
}

// ---- face shape -----------------------------------------------------------------------------
struct FaceEnt { int slot = -1, bone = -1; float t[3] = {0, 0, 0}, s[3] = {1, 1, 1}, lt[3] = {}, bt[3] = {}, ls[3] = {}, bs[3] = {1, 1, 1}, rt[3] = {}, rs[3] = {1, 1, 1}; bool seen = false, rtSeen = false, rsSeen = false; };
struct FaceSet { uintptr_t skel = 0; int n = 0, slots = 0; FaceEnt e[40]; };
Ring<FaceSet> g_face;
void facePose(uintptr_t skel) {
    FaceSet* S = g_face.live.load(std::memory_order_acquire);
    if (!S || S->skel != skel) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots) return;
    for (int i = 0; i < S->n; ++i) {
        FaceEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n) continue;
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48);
        if (!e.seen || !stillOurs(d + 4, e.lt, 2e-4f)) takeBase(e.bt, d + 4, e.rt, e.rtSeen, 0.02f);  // the game's own value
        if (!e.seen || !stillOurs(d + 8, e.ls, 1e-4f)) {
            e.bs[0] = d[8], e.bs[1] = d[9], e.bs[2] = d[10];
            if (!e.rsSeen) memcpy(e.rs, e.bs, 12), e.rsSeen = true;
            for (int a = 0; a < 3; ++a)  // a scale that has grown or shrunk past any of the game's own is ours: from the rest
                if (!(e.bs[a] > e.rs[a] * 0.75f && e.bs[a] < e.rs[a] * 1.33f)) memcpy(e.bs, e.rs, 12);
        }
        const float nt[3] = {e.bt[0] + e.t[0], e.bt[1] + e.t[1], e.bt[2] + e.t[2]};
        const float ns[3] = {e.bs[0] * e.s[0], e.bs[1] * e.s[1], e.bs[2] * e.s[2]};
        if (!std::isfinite(nt[0] + nt[1] + nt[2] + ns[0] + ns[1] + ns[2])) continue;
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        d[8] = ns[0], d[9] = ns[1], d[10] = ns[2];
        memcpy(e.lt, nt, 12), memcpy(e.ls, ns, 12);
        e.seen = true;
    }
    reinterpret_cast<UpdateFn>(g_base + kSkelUpdate)(skel);
}
// (Re)binds the face offsets to the player's skeleton; false when none could be bound.
bool faceBind(uintptr_t ped, const Shape& sh) {
    if (!anyFace(sh)) { g_face.live.store(nullptr, std::memory_order_release); return true; }
    Skel s;
    if (!openSkel(ped, s)) return false;
    auto idx = [&](const char* nm) { return boneIndex(s.obj, nm); };
    float el[3], er[3], hd[3], nk[3];
    if (!worldPos(s.obj, idx("fb_l_eyeball"), el) || !worldPos(s.obj, idx("fb_r_eyeball"), er) || !worldPos(s.obj, idx("skel_head"), hd) ||
        !worldPos(s.obj, idx("skel_neck1"), nk))
        return false;
    auto norm = [](float* v) {
        const float l = vlen(v);
        if (!(l > 1e-6f)) return false;
        v[0] /= l, v[1] /= l, v[2] /= l;
        return true;
    };
    // the head's own directions in the world right now: side (to the left), up, forward
    float side[3] = {el[0] - er[0], el[1] - er[1], el[2] - er[2]}, up[3] = {hd[0] - nk[0], hd[1] - nk[1], hd[2] - nk[2]};
    if (!norm(side)) return false;
    const float du = up[0] * side[0] + up[1] * side[1] + up[2] * side[2];
    for (int i = 0; i < 3; ++i) up[i] -= side[i] * du;
    if (!norm(up)) return false;
    float fwd[3] = {side[1] * up[2] - side[2] * up[1], side[2] * up[0] - side[0] * up[2], side[0] * up[1] - side[1] * up[0]};
    const float em[3] = {(el[0] + er[0]) / 2 - hd[0], (el[1] + er[1]) / 2 - hd[1], (el[2] + er[2]) / 2 - hd[2]};
    if (fwd[0] * em[0] + fwd[1] * em[1] + fwd[2] * em[2] < 0) fwd[0] = -fwd[0], fwd[1] = -fwd[1], fwd[2] = -fwd[2];
    const float* dir[3] = {side, up, fwd};
    FaceSet* live = g_face.live.load();
    FaceSet* S = g_face.fresh();
    S->skel = s.obj, S->slots = s.n;
    auto entry = [&](const char* bone) -> FaceEnt* {
        const int b = idx(bone), slot = slotOf(s, b);
        if (slot < 0) return nullptr;
        for (int i = 0; i < S->n; ++i)
            if (S->e[i].slot == slot) return &S->e[i];
        if (S->n >= 40) return nullptr;
        FaceEnt& e = S->e[S->n++];
        e.slot = slot, e.bone = b;
        if (live && live->skel == S->skel)  // what is known of the game's own values carries over
            for (int i = 0; i < live->n; ++i)
                if (live->e[i].slot == slot && live->e[i].seen) {
                    memcpy(e.lt, live->e[i].lt, 12), memcpy(e.bt, live->e[i].bt, 12), memcpy(e.ls, live->e[i].ls, 12), memcpy(e.bs, live->e[i].bs, 12);
                    memcpy(e.rt, live->e[i].rt, 12), memcpy(e.rs, live->e[i].rs, 12);
                    e.rtSeen = live->e[i].rtSeen, e.rsSeen = live->e[i].rsSeen;
                    e.seen = true;
                }
        return &e;
    };
    for (int c = 0; c < NF; ++c) {
        const float v = std::min(kFace[c].hi, std::max(kFace[c].lo, faceValue(c, sh.face[c])));
        for (int k = 0; k < 2; ++k) {
            if (!kFace[c].bone[k]) continue;
            FaceEnt* e = entry(kFace[c].bone[k]);
            if (!e || v == 0) continue;
            const int kind = kFace[c].kind;
            if (kind == F_ALL) {
                for (float& x : e->s) x *= 1.f + v;
            } else if (kind <= F_FWD) {  // scale along the bone axis closest to the head's side / up / forward
                float q[4];
                if (!worldRot(s.obj, e->bone, q)) continue;
                int best = 0;
                float bd = -1;
                for (int a = 0; a < 3; ++a) {
                    const float ax[3] = {a == 0 ? 1.f : 0.f, a == 1 ? 1.f : 0.f, a == 2 ? 1.f : 0.f};
                    float w[3];
                    qrot(q, ax, w);
                    const float d = std::fabs(w[0] * dir[kind][0] + w[1] * dir[kind][1] + w[2] * dir[kind][2]);
                    if (d > bd) bd = d, best = a;
                }
                e->s[best] *= 1.f + v;
            } else {  // move: the head's direction, turned into the parent bone's space
                float q[4];
                if (!worldRot(s.obj, parentOf(s, e->bone), q)) continue;
                const float* want = dir[kind == F_MBACK ? 2 : kind - F_MSIDE];
                const float sg = (kind == F_MSIDE && k == 1) || kind == F_MBACK ? -1.f : 1.f;
                const float wv[3] = {want[0] * v * sg, want[1] * v * sg, want[2] * v * sg};
                const float qc[4] = {-q[0], -q[1], -q[2], q[3]};
                float lv[3];
                qrot(qc, wv, lv);
                if (!std::isfinite(lv[0] + lv[1] + lv[2])) continue;
                for (int i = 0; i < 3; ++i) e->t[i] += lv[i];
            }
        }
    }
    g_face.live.store(S, std::memory_order_release);
    return true;
}

// ---- bounce -----------------------------------------------------------------------------------
struct BounceEnt { int slot = -1, pslot = -1, grp = 0, side = 0; float bt[3] = {}, lt[3] = {}, rt[3] = {}, x[3] = {}, v[3] = {}; bool seen = false, init = false, rtSeen = false; };
struct BounceSet { uintptr_t skel = 0; int n = 0, slots = 0; float amt[2] = {}, k = 0, c = 0; int64_t last = 0; BounceEnt e[4]; };
Ring<BounceSet> g_bounce;
constexpr float kBounceMax = 0.05f;  // metres a bone may leave its place
// This pass's swing per spring (left / right breast, left / right butt), in object space: the clothes over them get the
// same push. Written by the bounce and read by the fit in the same pass, on the thread posing the player's skeleton.
// (Plain globals, not thread_local: larp redirects the game's thread-local storage.)
float g_swing[4][3];
std::atomic<uintptr_t> g_swingSkel{0};
void bouncePose(uintptr_t skel) {
    BounceSet* S = g_bounce.live.load(std::memory_order_acquire);
    if (g_swingSkel.load(std::memory_order_relaxed) == skel) g_swingSkel.store(0, std::memory_order_relaxed);
    if (!S || S->skel != skel) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots) return;
    static double qpf = 0;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (qpf == 0) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        qpf = double(f.QuadPart);
    }
    double dt = S->last ? double(now.QuadPart - S->last) / qpf : 0;
    const bool fresh = dt <= 0 || dt > 0.25;    // first pass, or the game stood still (pause, loading): from rest
    const bool again = !fresh && dt < 0.002;    // a second pass in the same frame: no time passes
    if (!again) S->last = now.QuadPart;
    dt = again ? 0 : std::min(dt, 1.0 / 30);
    const auto upd = reinterpret_cast<UpdateFn>(g_base + kSkelUpdate);
    upd(skel);  // this pose's object-space transforms (the parents' places are read from them)
    bool wrote = false;
    memset(g_swing, 0, sizeof g_swing);
    for (int i = 0; i < S->n; ++i) {
        BounceEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n || e.pslot < 0 || e.pslot >= n) continue;
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48);
        const float* P = reinterpret_cast<const float*>(buf + size_t(n + 1 + e.pslot) * 48);
        if (!e.seen || !stillOurs(d + 4, e.lt, 2e-4f)) takeBase(e.bt, d + 4, e.rt, e.rtSeen, 0.03f);
        const float sv[3] = {e.bt[0] * P[8], e.bt[1] * P[9], e.bt[2] * P[10]};
        float r[3];
        qrot(P, sv, r);
        const float pt[3] = {P[4] + r[0], P[5] + r[1], P[6] + r[2]};  // where the animation puts it
        if (!std::isfinite(pt[0] + pt[1] + pt[2])) continue;
        const float dx = e.x[0] - pt[0], dy = e.x[1] - pt[1], dz = e.x[2] - pt[2];
        if (fresh || !e.init || dx * dx + dy * dy + dz * dz > 0.09f) {
            memcpy(e.x, pt, 12);
            e.v[0] = e.v[1] = e.v[2] = 0;
            e.init = true;
        }
        const int steps = again ? 0 : std::max(1, int(std::ceil(dt * 240.0)));
        const float h = steps ? float(dt / steps) : 0.f;
        for (int st = 0; st < steps; ++st)
            for (int a = 0; a < 3; ++a) {
                e.v[a] += (-S->k * (e.x[a] - pt[a]) - S->c * e.v[a]) * h;
                e.x[a] += e.v[a] * h;
            }
        float off[3] = {(e.x[0] - pt[0]) * S->amt[e.grp], (e.x[1] - pt[1]) * S->amt[e.grp], (e.x[2] - pt[2]) * S->amt[e.grp]};
        float len = vlen(off);
        if (!std::isfinite(len)) { e.init = false; continue; }
        if (len > kBounceMax) for (float& o : off) o *= kBounceMax / len;
        memcpy(g_swing[(e.grp * 2 + e.side) & 3], off, 12);
        const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
        float lo[3];
        qrot(qc, off, lo);
        for (int a = 0; a < 3; ++a) lo[a] = std::fabs(P[8 + a]) > 1e-3f ? lo[a] / P[8 + a] : 0.f;
        const float nt[3] = {e.bt[0] + lo[0], e.bt[1] + lo[1], e.bt[2] + lo[2]};
        if (!std::isfinite(nt[0] + nt[1] + nt[2])) continue;
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = true;
        wrote = true;
    }
    g_swingSkel.store(skel, std::memory_order_relaxed);
    if (wrote) upd(skel);
}
bool bounceBind(uintptr_t ped, const Shape& sh) {
    if (!anyBounce(sh)) { g_bounce.live.store(nullptr, std::memory_order_release); return true; }
    Skel s;
    if (!openSkel(ped, s)) return false;
    BounceSet* live = g_bounce.live.load();
    BounceSet* S = g_bounce.fresh();
    S->skel = s.obj, S->slots = s.n;
    S->amt[0] = std::min(2.f, std::max(0.f, sh.bounce[0] / 100.f)), S->amt[1] = std::min(2.f, std::max(0.f, sh.bounce[1] / 100.f));
    const float hz = 6.0f - 3.5f * std::min(1.f, std::max(0.f, sh.bounce[2] / 100.f));      // softer: slower
    const float zeta = 0.45f - 0.37f * std::min(1.f, std::max(0.f, sh.bounce[3] / 100.f));  // settling: swings on
    const float w = 6.2831853f * hz;
    S->k = w * w, S->c = 2.f * zeta * w;
    for (int g = 0; g < 2; ++g)
        for (int k = 0; k < 2 && S->amt[g] > 0; ++k) {
            const int b = boneIndex(s.obj, kBounceBone[g][k]);
            const int sl = slotOf(s, b), ps = b >= 0 ? slotOf(s, parentOf(s, b)) : -1;
            if (sl < 0 || ps < 0) continue;
            BounceEnt& e = S->e[S->n++];
            e.slot = sl, e.pslot = ps, e.grp = g, e.side = k;
            if (live && live->skel == S->skel)  // the swing carries over
                for (int i = 0; i < live->n; ++i)
                    if (live->e[i].slot == sl) e = live->e[i], e.grp = g, e.side = k, e.pslot = ps;
        }
    g_bounce.live.store(S, std::memory_order_release);
    return true;
}

// ---- clothes fit ------------------------------------------------------------------------------
struct FitEnt { int slot = -1, grp = 0, pslot = -1, follow = -1; float fw = 0, bt[3] = {}, lt[3] = {}, rt[3] = {}; bool seen = false, rtSeen = false; };
struct FitSet { uintptr_t skel = 0; int n = 0, slots = 0; float off[NFIT] = {}; FitEnt e[NFB]; };
Ring<FitSet> g_fit;
// Which bounce spring a garment bone lies over (0/1 breasts, 2/3 butt; -1 none), and how much of its swing it takes.
int followOf(const char* name, float& w) {
    const std::string s = name;
    auto has = [&](const char* k) { return s.find(k) != std::string::npos; };
    w = 1.f;
    if (has("gm_bra_l_")) return 0;
    if (has("gm_bra_r_")) return 1;
    if (has("thighbutt")) return has("_l_thighbutt") ? 2 : 3;
    w = 0.6f;
    if (has("spine4_lf") || has("spine5_lf")) return 0;
    if (has("spine4_rf") || has("spine5_rf")) return 1;
    if (has("pelvis_lb") || has("gm_u01_l_thigh01_cb") || has("gm_l01_l_thigh01_cb")) return 2;
    if (has("pelvis_rb") || has("gm_u01_r_thigh01_cb") || has("gm_l01_r_thigh01_cb")) return 3;
    return -1;
}
void fitPose(uintptr_t skel) {
    FitSet* S = g_fit.live.load(std::memory_order_acquire);
    if (!S || S->skel != skel) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots) return;
    const bool swing = g_swingSkel.load(std::memory_order_relaxed) == skel;  // g_swing is of this pass
    bool wrote = false;
    for (int i = 0; i < S->n; ++i) {
        FitEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n) continue;
        float jl[3] = {0, 0, 0};  // the swing of the body under this bone, in its parent's space
        if (swing && e.follow >= 0 && e.pslot >= 0 && e.pslot < n) {
            const float* P = reinterpret_cast<const float*>(buf + size_t(n + 1 + e.pslot) * 48);
            const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
            const float wo[3] = {g_swing[e.follow][0] * e.fw, g_swing[e.follow][1] * e.fw, g_swing[e.follow][2] * e.fw};
            qrot(qc, wo, jl);
            for (int a = 0; a < 3; ++a) jl[a] = std::fabs(P[8 + a]) > 1e-3f ? jl[a] / P[8 + a] : 0.f;
            if (!std::isfinite(jl[0] + jl[1] + jl[2])) jl[0] = jl[1] = jl[2] = 0;
        }
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48);
        if (!e.seen || !stillOurs(d + 4, e.lt, 2e-4f)) takeBase(e.bt, d + 4, e.rt, e.rtSeen, 0.03f);
        if (e.grp >= kFitAxial) {  // longer along its own line; the arm length is shared by upper arm and forearm
            const float al = vlen(e.bt);
            const float ao = std::max(0.f, S->off[e.grp]) * (e.grp == 7 ? 0.5f : 1.f);
            if (!std::isfinite(al) || al < 0.01f) continue;
            const float k = 1.f + ao / al;
            const float at[3] = {e.bt[0] * k, e.bt[1] * k, e.bt[2] * k};
            d[4] = at[0], d[5] = at[1], d[6] = at[2];
            memcpy(e.lt, at, 12);
            e.seen = wrote = true;
            continue;
        }
        // outward: away from the body bone's own line (its x axis runs along the bone)
        const float len = std::sqrt(e.bt[1] * e.bt[1] + e.bt[2] * e.bt[2]);
        if (!std::isfinite(len)) continue;
        float o = len < 0.01f ? 0.f : S->off[e.grp];
        if (o < -len * 0.8f) o = -len * 0.8f;  // never through the bone
        const float ul = len < 0.01f ? 1.f : len;
        const float nt[3] = {e.bt[0] + jl[0], e.bt[1] + e.bt[1] / ul * o + jl[1], e.bt[2] + e.bt[2] / ul * o + jl[2]};
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = wrote = true;
    }
    if (wrote) reinterpret_cast<UpdateFn>(g_base + kSkelUpdate)(skel);
}
bool fitBind(uintptr_t ped, const Shape& sh) {
    if (!anyFit(sh) && !anyBounce(sh)) { g_fit.live.store(nullptr, std::memory_order_release); return true; }
    Skel s;
    if (!openSkel(ped, s)) return false;
    FitSet* live = g_fit.live.load();
    FitSet* S = g_fit.fresh();
    S->skel = s.obj, S->slots = s.n;
    for (int c = 0; c < NFIT; ++c) S->off[c] = std::min(kFitHi, std::max(kFit[c].lo, sh.fit[c])) * 0.01f;
    for (const FitBone& b : kFitBones) {
        float fw = 0;
        int follow = followOf(b.name, fw);
        if (follow >= 0 && sh.bounce[follow / 2] <= 0) follow = -1;
        if (S->off[b.grp] == 0 && follow < 0) continue;
        const int bi = boneIndex(s.obj, b.name), slot = slotOf(s, bi);
        if (slot < 0) continue;
        int pslot = -1;
        if (follow >= 0 && (pslot = slotOf(s, parentOf(s, bi))) < 0) follow = -1;
        if (S->off[b.grp] == 0 && follow < 0) continue;
        FitEnt& e = S->e[S->n++];
        if (live && live->skel == S->skel)
            for (int i = 0; i < live->n; ++i)
                if (live->e[i].slot == slot) e = live->e[i];
        e.slot = slot, e.grp = b.grp, e.pslot = pslot, e.follow = follow, e.fw = fw;
    }
    g_fit.live.store(S, std::memory_order_release);
    return true;
}

// ---- standing height ----------------------------------------------------------------------------
// The game holds the hips at the rig's own height whatever size the body has, so a bigger body stands on bent knees.
// 1.3.9: and a smaller one's feet don't reach the ground, so its root goes down.
// The root is lifted by the share its legs are longer by, the legs are straightened so the feet stay where they were,
// and the lift goes into the frame the skeleton was posed from and its copies (hair, lashes and cloth are worked out
// from those).
std::atomic<uintptr_t> g_hlSkel{0};
std::atomic<float> g_hlOff{0};       // share of the hip height to lift by; 0 = off
standing::Bones g_hlBones;           // the root, the legs and the toes (written before g_hlSkel, and only while that's 0)
standing::Sole g_hlSole;             // 1.3.9: how their feet lie on the ground, once it has been seen on somebody
std::atomic<float> g_hlSlope[2] = {};  // and the ground's slope under them
std::atomic<float> g_hlTurned{0};    // how far the last pass turned a foot, in degrees
float g_hlLast[3] = {};
bool g_hlSeen = false;
std::atomic<uintptr_t> g_hlOwner{0}, g_hlMap{0};
std::atomic<float> g_hlNow{0};       // the lift of the last pass (metres; 1.3.9: down for a smaller body)
uintptr_t g_hlWork[32] = {};         // working frames: the ones the skeleton was posed from
std::atomic<int> g_hlWorkN{0};
std::atomic<uintptr_t> g_hlState{0};
std::atomic<float> g_hlGround{0};    // 1.3.9: for a smaller body, how far down the ground is (standing.h)
std::atomic<bool> g_hlOnly{false};   // 1.3.9: only look at how they stand, change nothing
std::atomic<float> g_hlSaw[2] = {};  // 1.3.9: how the game had them stand: the legs' stretch, the gap under the feet
std::atomic<float> g_hlOwn{0}, g_hlLow{0};  // and the knee they'd have at their own size, and the lower foot over the ground (a larger body)
std::atomic<uint32_t> g_hlPasses{0};
struct HlFr { uintptr_t f; float z, lift; };
HlFr g_hlFr[16] = {};
int g_hlFrNext = 0;
std::atomic_flag g_hlLock = ATOMIC_FLAG_INIT;
// 2.0.0 beta 25 (Hanna's log, 29 Dec 00:29:37.977: the ped's body went on, and nothing of anybody's after it): the threads that pose people wait
// here, and the frame waits for them. So never for long, and nothing of the game's is read or written with it held: a fault there
// left it taken for good (the callbacks' own fault guard doesn't give it back), and every pose after it stood still.
std::atomic<uint32_t> g_hlLate{0};
struct HlLock {
    bool have = false;
    HlLock() {
        for (int i = 0; i < 20000 && !have; ++i) {
            have = !g_hlLock.test_and_set(std::memory_order_acquire);
            if (!have) _mm_pause();
        }
        if (!have) g_hlLate.fetch_add(1, std::memory_order_relaxed);
    }
    ~HlLock() { if (have) g_hlLock.clear(std::memory_order_release); }
};
inline bool hlIsWork(uintptr_t f) {
    const int n = std::min(g_hlWorkN.load(std::memory_order_acquire), 32);
    for (int i = 0; i < n; ++i)
        if (g_hlWork[i] == f) return true;
    return false;
}
inline void hlNoteWork(uintptr_t f) {
    if (hlIsWork(f)) return;
    const int n = g_hlWorkN.load(std::memory_order_relaxed);
    if (n < 32) {
        g_hlWork[n] = f;
        g_hlWorkN.store(n + 1, std::memory_order_release);
    }
}
inline float hlFrGet(uintptr_t f, float z) {  // lock held: the lift a frame holds (0: none, or its height isn't ours)
    for (const HlFr& e : g_hlFr)
        if (e.f == f) return memcmp(&e.z, &z, 4) == 0 ? e.lift : 0.f;
    return 0;
}
inline void hlFrSet(uintptr_t f, float z, float lift) {
    for (HlFr& e : g_hlFr)
        if (e.f == f) { e.z = z, e.lift = lift; return; }
    g_hlFr[g_hlFrNext] = {f, z, lift};
    g_hlFrNext = (g_hlFrNext + 1) % 16;
}
inline float* hlFrameZ(uintptr_t frame, uintptr_t map, size_t lim) {  // the root's height in a frame, or null
    if (frame < 0x10000 || map < 0x10000 || (frame & 3)) return nullptr;
    const uint16_t ix = *reinterpret_cast<const uint16_t*>(map);
    if (ix == 0xFFFF || (lim && size_t(ix & 0x7FFF) * 4 + 12 > lim)) return nullptr;
    return reinterpret_cast<float*>(frame + size_t(ix & 0x7FFF) * 4) + 2;
}
// The frame this skeleton was posed from: the pose job holds it in rsi and the bone -> frame map in rdi across the call
// at 0x048AB43B; they're read back by unwinding out of the stub. Nothing unless the caller is exactly that call.
bool hlJobFrame(uintptr_t skel, uintptr_t& frame, uintptr_t& map) {
    const Hook* h = g_sites[H_POSE].h;
    if (!h) return false;
    const uintptr_t ret = g_base + kPoseJobRet;
    const uintptr_t s0 = reinterpret_cast<uintptr_t>(h->stub), s1 = s0 + sizeof h->stub;
    CONTEXT c;
    RtlCaptureContext(&c);
    for (int i = 0; i < 10; ++i) {
        const bool inStub = c.Rip >= s0 && c.Rip < s1;
        DWORD64 base = 0;
        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (!rf) return false;
        void* hd = nullptr;
        DWORD64 ef = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, rf, &c, &hd, &ef, nullptr);
        if (inStub) {
            if (c.Rip != ret || c.Rbx != skel) return false;
            frame = uintptr_t(c.Rsi);
            map = uintptr_t(c.Rdi);
            return frame > 0x10000 && map > 0x10000 && (frame & 15) == 0;
        }
    }
    return false;
}
// After the game's pose job: which character's jobs are the player's.
void hlPoseJob(uintptr_t job) {
    if (g_hlOff.load(std::memory_order_relaxed) == 0) return;
    const uintptr_t skel = *reinterpret_cast<const uintptr_t*>(job + 0x30);
    if (!skel || skel != g_hlSkel.load(std::memory_order_acquire)) return;
    g_hlMap.store(*reinterpret_cast<const uintptr_t*>(job + 0x38), std::memory_order_relaxed);
    g_hlOwner.store(*reinterpret_cast<const uintptr_t*>(job + 0x40), std::memory_order_relaxed);
}
// After one of the game's frame copies: a copy of the player's frame carries the lift (the input the movement works
// from never does: lifting that sank the body into the ground).
void hlCopyJob(uintptr_t job) {
    if (g_hlOff.load(std::memory_order_relaxed) == 0) return;
    const uintptr_t owner = *reinterpret_cast<const uintptr_t*>(job + 0x58);
    if (owner < 0x10000 || owner != g_hlOwner.load(std::memory_order_relaxed)) return;
    if (!*reinterpret_cast<const uint8_t*>(job + 0x40)) return;  // another layout: not a plain copy
    const uintptr_t to = *reinterpret_cast<const uintptr_t*>(job + 0x28), from = *reinterpret_cast<const uintptr_t*>(job + 0x30);
    const uintptr_t map = g_hlMap.load(std::memory_order_relaxed);
    const size_t lim = *reinterpret_cast<const uint32_t*>(job + 0x50);
    float* zt = hlFrameZ(to, map, lim);
    const float* zf = hlFrameZ(from, map, lim);
    if (!zt || !zf || lim < 16) return;
    const float lift = g_hlNow.load(std::memory_order_relaxed);
    const float vt = *zt, vf = *zf;
    int role = 1;  // 1 output, 2 stored state, 3 input
    if (hlIsWork(to)) {
        role = 3;
        g_hlState.store(from, std::memory_order_relaxed);
    } else if (to == g_hlState.load(std::memory_order_relaxed))
        role = 2;
    if (role == 3) {  // the input never carries a lift: when the stored state still holds ours, it comes out
        float had = 0;
        if (memcmp(&vt, &vf, 4) == 0) {
            HlLock lk;
            if (lk.have) had = hlFrGet(from, vf);
        }
        if (had != 0) *zt = vt - had;
        return;
    }
    if (!hlIsWork(from)) return;
    bool put = false;
    {
        HlLock lk;
        if (!lk.have) return;
        const float had = memcmp(&vt, &vf, 4) == 0 ? hlFrGet(from, vf) : 0.f;
        if (had != 0)
            hlFrSet(to, vt, had);  // a copy of a frame that is lifted already
        else if (std::fabs(lift) >= standing::kLeast && std::fabs(lift) <= standing::kMost && std::isfinite(vt)) {
            put = true;
            hlFrSet(to, vt + lift, lift);
        } else
            hlFrSet(to, vt, 0);
    }
    if (put) *zt = vt + lift;
}
void hipPose(uintptr_t skel) {
    const float off = g_hlOff.load(std::memory_order_relaxed);
    if (off == 0 || skel != g_hlSkel.load(std::memory_order_acquire)) return;
    float liftOut = 0;
    struct Out { float& v; ~Out() { g_hlNow.store(v, std::memory_order_relaxed); } } out{liftOut};  // the copies of the next pass get this pass's lift
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n <= 0 || n > 2048) return;
    standing::Bones at;  // 1.3.9: where they are in this pass
    if (!standing::places(g_hlBones, reinterpret_cast<const int16_t*>(buf + size_t(2 * n + 1) * 48), *reinterpret_cast<const uint32_t*>(skel + 0x1D4), n, &at)) return;
    const int slot = at.root;
    const auto L = [&](int sl) { return reinterpret_cast<float*>(buf + size_t(sl) * 48); };
    const auto G = [&](int sl) { return reinterpret_cast<float*>(buf + size_t(n + 1 + sl) * 48); };
    const auto upd = reinterpret_cast<UpdateFn>(g_base + kSkelUpdate);
    float* d = L(slot);
    uintptr_t frame = 0, fmap = 0;
    float* fz = nullptr;
    float pre = 0;
    if (hlJobFrame(skel, frame, fmap)) fz = hlFrameZ(frame, fmap, 0);
    if (fz) {
        hlNoteWork(frame);
        const float v = *fz;
        {
            HlLock lk;
            if (lk.have) pre = hlFrGet(frame, v);
        }
        if (!(pre != 0 && std::fabs(d[6] - v) < 1e-4f)) pre = 0;
    } else if (g_hlSeen && stillOurs(d + 4, g_hlLast, 2e-4f)) {
        liftOut = g_hlNow.load(std::memory_order_relaxed);
        return;  // still our own pose: the game hasn't written a new one
    }
    if (pre != 0) {  // posed from a frame we lifted already: out first
        d[6] -= pre;
        upd(skel);
    }
    const float base[3] = {d[4], d[5], d[6]};
    // before: where the feet are, and how high the hips stand over the lower one (standing.h has the sums)
    standing::Legs lg;
    float F[2][3], Qf[2][4];
    for (int k = 0; k < 2; ++k) {
        memcpy(lg.hip[k], G(at.leg[k][0]) + 4, 12), memcpy(lg.knee[k], G(at.leg[k][1]) + 4, 12), memcpy(lg.foot[k], G(at.leg[k][2]) + 4, 12);
        memcpy(F[k], lg.foot[k], 12);
        memcpy(Qf[k], G(at.leg[k][2]), 16);
    }
    const bool only = g_hlOnly.load(std::memory_order_relaxed);
    const standing::Move mv = standing::move(lg, off, g_hlGround.load(std::memory_order_relaxed), g_hlNow.load(std::memory_order_relaxed));
    g_hlSaw[0].store(mv.legs, std::memory_order_relaxed), g_hlSaw[1].store(mv.gap, std::memory_order_relaxed), g_hlOwn.store(mv.own, std::memory_order_relaxed), g_hlLow.store(mv.low, std::memory_order_relaxed);
    g_hlPasses.fetch_add(1, std::memory_order_relaxed);
    const float lift = mv.hips;
    if (lift == 0 || only) {
        g_hlSeen = false;
        return;
    }
    for (int k = 0; k < 2; ++k) F[k][2] -= mv.feet;
    d[6] = base[2] + lift;
    if (fz && std::fabs(*fz - (base[2] + pre)) < 1e-4f) {
        bool noted = false;
        {
            HlLock lk;
            if ((noted = lk.have)) hlFrSet(frame, d[6], lift);
        }
        if (noted) *fz = d[6];
    }
    liftOut = lift;
    g_hlLast[0] = d[4], g_hlLast[1] = d[5], g_hlLast[2] = d[6];
    g_hlSeen = true;
    upd(skel);
    // the legs: two-bone reach back to where each foot was
    for (int k = 0; k < 2; ++k) {
        const int st = at.leg[k][0], sc = at.leg[k][1], sf = at.leg[k][2];
        float T[3], K[3], E[3], Qt[4], Qc[4];
        memcpy(T, G(st) + 4, 12), memcpy(K, G(sc) + 4, 12), memcpy(E, G(sf) + 4, 12);
        memcpy(Qt, G(st), 16), memcpy(Qc, G(sc), 16);
        const float a[3] = {K[0] - T[0], K[1] - T[1], K[2] - T[2]}, b[3] = {E[0] - K[0], E[1] - K[1], E[2] - K[2]};
        const float tf[3] = {F[k][0] - T[0], F[k][1] - T[1], F[k][2] - T[2]};
        const float l1 = vlen(a), l2 = vlen(b);
        float dist = vlen(tf);
        if (l1 < 1e-3f || l2 < 1e-3f || dist < 1e-3f) continue;
        const float reach = (l1 + l2) * 0.998f;
        const float dir[3] = {tf[0] / dist, tf[1] / dist, tf[2] / dist};
        if (dist > reach) dist = reach;
        const float ad = a[0] * dir[0] + a[1] * dir[1] + a[2] * dir[2];
        float pole[3] = {a[0] - dir[0] * ad, a[1] - dir[1] * ad, a[2] - dir[2] * ad};  // the knee stays on its side
        float pl = vlen(pole);
        if (pl < 1e-4f) {
            const float bd = b[0] * dir[0] + b[1] * dir[1] + b[2] * dir[2];
            pole[0] = -(b[0] - dir[0] * bd), pole[1] = -(b[1] - dir[1] * bd), pole[2] = -(b[2] - dir[2] * bd);
            pl = vlen(pole);
            if (pl < 1e-5f) continue;
        }
        const float x = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist);
        const float y = std::sqrt(std::max(0.f, l1 * l1 - x * x));
        const float nk[3] = {dir[0] * x + pole[0] / pl * y, dir[1] * x + pole[1] / pl * y, dir[2] * x + pole[2] / pl * y};
        const float nf[3] = {dir[0] * dist - nk[0], dir[1] * dist - nk[1], dir[2] * dist - nk[2]};
        float r1[4], r2[4], b1[3], nQt[4], nQc[4], t[4];
        arc(a, nk, r1);
        qrot(r1, b, b1);
        arc(b1, nf, r2);
        qmul(r1, Qt, nQt);
        qmul(r1, Qc, t);
        qmul(r2, t, nQc);
        float* lt = L(st);
        float* lc = L(sc);
        float* lf = L(sf);
        float qp[4], inv[4], o[4];
        const float ltc[4] = {-lt[0], -lt[1], -lt[2], lt[3]};
        qmul(Qt, ltc, qp);  // the thigh's parent, in object space
        inv[0] = -qp[0], inv[1] = -qp[1], inv[2] = -qp[2], inv[3] = qp[3];
        qmul(inv, nQt, o);
        if (!std::isfinite(o[0] + o[1] + o[2] + o[3])) continue;
        float oc[4], of[4];
        inv[0] = -nQt[0], inv[1] = -nQt[1], inv[2] = -nQt[2], inv[3] = nQt[3];
        qmul(inv, nQc, oc);
        inv[0] = -nQc[0], inv[1] = -nQc[1], inv[2] = -nQc[2], inv[3] = nQc[3];
        qmul(inv, Qf[k], of);
        if (!std::isfinite(oc[0] + oc[1] + oc[2] + oc[3] + of[0] + of[1] + of[2] + of[3])) continue;
        memcpy(lt, o, 16), memcpy(lc, oc, 16), memcpy(lf, of, 16);
    }
    upd(skel);
    // 1.3.9: down on the ground, the toes the game had reaching for it would be in it: the soles lie on it (standing::lay; until it's
    // been seen how a foot lies, only the line to the toes: standing::level)
    float turned = 0;
    const standing::Sole sole = g_hlSole;
    const float slope[2] = {g_hlSlope[0].load(std::memory_order_relaxed), g_hlSlope[1].load(std::memory_order_relaxed)};
    for (int k = 0; k < 2 && mv.feet > 0; ++k) {
        const int sc = at.leg[k][1], sf = at.leg[k][2], se = at.toe[k];
        if (se < 0) continue;
        float A[3], B[3], to[3], r[4], q[4], inv[4], o[4], w[4], Qc[4];
        memcpy(A, G(sf) + 4, 12), memcpy(B, G(se) + 4, 12), memcpy(q, G(sf), 16), memcpy(Qc, G(sc), 16);
        if (sole.known()) {
            if (standing::lay(q, A, B, sole.up[k], mv.floor, sole.drop, slope, mv.feet / std::max(mv.gap, 1e-3f), r) <= 0) continue;
        } else {
            if (!standing::level(A, B, mv.floor, standing::kDrop, slope, mv.feet, to)) continue;
            const float v[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]};
            arc(v, to, r);
        }
        qmul(r, q, w);
        inv[0] = -Qc[0], inv[1] = -Qc[1], inv[2] = -Qc[2], inv[3] = Qc[3];
        qmul(inv, w, o);
        if (!std::isfinite(o[0] + o[1] + o[2] + o[3])) continue;
        memcpy(L(sf), o, 16);
        const float deg = 2 * std::acos(std::min(1.f, std::fabs(r[3]))) * 57.29578f;
        turned = std::max(turned, deg);
        // the toe as it lies on the ground, as far as the foot is on it (not while it pushes off in a step)
        const float over = A[2] - (mv.floor + slope[0] * A[0] + slope[1] * A[1]);
        const float share = std::min(1.f, deg / 12.f) * std::min(1.f, std::max(0.f, 1.f - over / 0.05f));
        float* lt = L(se);
        const float* rest = sole.toe[k];
        const float d4 = lt[0] * rest[0] + lt[1] * rest[1] + lt[2] * rest[2] + lt[3] * rest[3];
        if (share > 0 && std::fabs(d4) > 0.7f) {  // (0 when it hasn't been seen on anybody)
            float t[4], len = 0;
            for (int i = 0; i < 4; ++i) t[i] = lt[i] * (1 - share) + (d4 < 0 ? -rest[i] : rest[i]) * share, len += t[i] * t[i];
            len = std::sqrt(len);
            if (len > 0.5f && std::isfinite(len)) for (int i = 0; i < 4; ++i) lt[i] = t[i] / len;
        }
    }
    g_hlTurned.store(turned, std::memory_order_relaxed);
    if (turned > 0) upd(skel);
}
// "" or why not.
std::string hipBind(uintptr_t ped, float off, float ground = 0, bool only = false) {
    if (off == 0) {
        g_hlOff.store(0);
        return "";
    }
    Skel s;
    if (!openSkel(ped, s)) return "no skeleton";
    standing::Bones bones;
    bones.root = boneIndex(s.obj, "skel_root");
    const char* names[2][4] = {{"skel_l_thigh", "skel_l_calf", "skel_l_foot", "skel_l_toe0"}, {"skel_r_thigh", "skel_r_calf", "skel_r_foot", "skel_r_toe0"}};
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 4; ++j) {
            const int bone = boneIndex(s.obj, names[k][j]);
            if (bone < 0 && j < 3) return std::string("no bone ") + names[k][j];
            (j < 3 ? bones.leg[k][j] : bones.toe[k]) = bone;
        }
    if (bones.root < 0) return "no root bone";
    // (whether they have a place yet is for each pass to see: at a switch or a load the skeleton is there before the body)
    if (g_hlSkel.load() != s.obj || memcmp(&g_hlBones, &bones, sizeof bones) != 0) {
        g_hlOff.store(0);
        g_hlSkel.store(0);
        g_hlOwner.store(0);
        g_hlState.store(0);
        g_hlWorkN.store(0);
        g_hlSeen = false;
        if (bones.toe[0] < 0 || bones.toe[1] < 0) util::log("bodyshape: standing: this skeleton has no toe bones by their names: the feet stay as the game tips them");
        g_hlTurned.store(0);
        g_hlBones = bones;
        g_hlSkel.store(s.obj, std::memory_order_release);
    }
    g_hlGround.store(ground), g_hlOnly.store(only);
    g_hlOff.store(std::min(0.45f, std::max(-0.2f, off)));
    return "";
}

// ---- the callbacks the stubs call --------------------------------------------------------------
std::atomic<int> g_poseFault{0};  // 1: a fault inside the pose callback switched the pose features off
// 2.0.0 beta 19: another person's pose from the waist up (posecopy.h)
constexpr int kBorrowMost = 512;
struct Borrow { uintptr_t from = 0, to = 0; int nFrom = 0, nTo = 0, n = 0; int16_t a[kBorrowMost] = {}, b[kBorrowMost] = {}; };
Ring<Borrow> g_borrow;
std::atomic<float> g_borrowWeight{0.f};
std::atomic<unsigned> g_borrowSeen{0}, g_borrowDone{0};  // passes of theirs, and of yours with it on
std::atomic<int> g_borrowFault{0};
void borrowStep(uintptr_t skel) {
    const Borrow* B = g_borrow.live.load(std::memory_order_acquire);
    if (!B) return;
    if (skel == B->from) return void(g_borrowSeen.fetch_add(1, std::memory_order_relaxed));
    const float w = g_borrowWeight.load(std::memory_order_relaxed);
    if (skel != B->to || !(w > 0.001f)) return;
    const uintptr_t from = *reinterpret_cast<uintptr_t*>(B->from), to = *reinterpret_cast<uintptr_t*>(skel);
    if (!from || !to || *reinterpret_cast<int32_t*>(B->from + 0x1D8) != B->nFrom || *reinterpret_cast<int32_t*>(skel + 0x1D8) != B->nTo) return;
    bool wrote = false;
    for (int i = 0; i < B->n; ++i) wrote |= posecopy::turnTo(reinterpret_cast<float*>(to + size_t(B->b[i]) * 48), reinterpret_cast<const float*>(from + size_t(B->a[i]) * 48), w);
    if (!wrote) return;
    reinterpret_cast<UpdateFn>(g_base + kSkelUpdate)(skel);
    g_borrowDone.fetch_add(1, std::memory_order_relaxed);
}
void borrowSafely(uintptr_t skel) {
    __try {
        borrowStep(skel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {  // they're gone, or being built anew: until it's asked for again
        g_borrow.live.store(nullptr);
        g_borrowFault.fetch_add(1);
    }
}
void poseCallback(uintptr_t skel) {
    borrowSafely(skel);
    __try {
        hipPose(skel);
        facePose(skel);
        bouncePose(skel);
        fitPose(skel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_face.live.store(nullptr);
        g_bounce.live.store(nullptr);
        g_fit.live.store(nullptr);
        g_hlOff.store(0);
        g_poseFault.store(1);
    }
}
void copyJobCallback(uintptr_t job) {
    __try {
        hlCopyJob(job);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_hlOff.store(0);
        g_poseFault.store(1);
    }
}
void poseJobCallback(uintptr_t job) {
    __try {
        hlPoseJob(job);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_hlOff.store(0);
        g_poseFault.store(1);
    }
}
#endif  // _WIN32 && _MSC_VER

// ============================================================================================
//  Applying: UI fiber, every frame
// ============================================================================================
uintptr_t g_ped = 0;            // the ped the values were last written to
int g_pedWho = -1;
// A control something else sets too. 1.3.9 (a tester's log, 23 Dec): a body type's sliders and another mod's own body sliders
// both held the same 24 controls, each writing over the other every frame, and both gave up within 0.2 s of each other. A
// control given up on was then left until a slider moved, even when nobody was setting it any more. Now it's watched, and
// once its value has stood still for a second it's written once and looked at again: held if it stays, else tried later
// and later, kTries times. A value that keeps moving is the game's own animation, and is never tried (the body would
// twitch).
struct Rival {
    int n = 0;              // times set back since `since`
    double since = 0;
    float seen = 0;         // the value it was last set back to
    int moved = 0;          // how often that value was another one
    bool off = false;       // given up on, watched
    bool trying = false;    // written once: does it stay?
    int tries = 0;          // until a slider moves
    double next = 0, still = 0;
};
constexpr int kFights = 45, kTries = 8;
enum Hold { H_KEPT, H_WRITE, H_GIVEUP, H_BACK, H_LEFT };
// One frame of one control: what to do about `value` when `want` should be there.
Hold holdStep(Rival& r, bool has, float value, float want, double now) {
    const bool on = has && std::fabs(value - want) <= 1e-4f;
    if (!r.off) {
        if (on) return H_KEPT;
        if (now - r.since > 3.0) r.n = 0, r.moved = 0, r.since = now;
        if (r.n && std::fabs(value - r.seen) > 1e-4f) ++r.moved;
        r.seen = value;
        if (++r.n <= kFights) return H_WRITE;
        r.off = true, r.trying = false;
        r.still = now, r.next = now + 1.0;
        return H_GIVEUP;
    }
    if (on) {
        if (!r.trying) return H_KEPT;
        const int tries = r.tries;
        r = Rival{};
        r.tries = tries;
        return H_BACK;
    }
    if (r.trying) {  // set back again: later
        r.trying = false;
        r.next = now + std::min(30.0, double(1 << std::min(r.tries, 5)));
        r.seen = value, r.still = now;
        return r.tries >= kTries ? H_LEFT : H_KEPT;
    }
    if (!has || std::fabs(value - r.seen) > 1e-4f) {
        r.seen = value, r.still = now;
        return H_KEPT;
    }
    if (r.tries >= kTries || now < r.next || now - r.still < 1.0) return H_KEPT;
    r.trying = true;
    ++r.tries;
    return H_WRITE;
}
std::map<uint32_t, Rival> g_rivals;
// What we wrote on Jason and on Lucia and haven't put back yet. carried: the game has built them again since, or they were away.
// 1.4.1 (Jamie Cross: "Setting the sliders to 0 doesn't bring back Jason's own size"): this was forgotten with every new build of
// them, though the game keeps the values through some, and a control that wasn't on the body at the reset (under clothes) was taken
// as put back. Now one is only forgotten once it reads as their own again, or as a value of the game's.
struct Put { float value = 0; bool carried = false; int tries = 0; };
std::map<uint32_t, Put> g_written[3];
bool g_ownAgain = false;        // 1.4.1: the first slider moves on a body nothing of ours is on: their own values are read again
bool oursStill(const std::map<uint32_t, Put>& put, uint32_t id, float value) {
    const auto it = put.find(id);
    return it != put.end() && std::fabs(value - it->second.value) <= 1e-3f;
}
// "belly_fat (less)": a control's name in the log
std::string controlName(uint32_t id) {
    for (const Control& c : kControls)
        if (c.more == id) return c.key;
        else if (c.less && c.less == id) return std::string(c.key) + " (less)";
    return util::fmt("%08X", id);
}
bool g_sizeWritten = false;
bool g_poseOk = false;          // the pose hook is in place and the callbacks attached
int g_poseTries = 0;
double g_poseRetryAt = 0;
bool g_hipJobs = false;         // the two job hooks for standing height
float g_gameSize = 0;           // 1.3.9: the size the game made the body on screen with (standing::gameSize)
float g_wroteSize[3] = {};     // what this menu last wrote on Jason and on Lucia: still on them after a switch and back
float g_seenSize = 0, g_setSize = 0;  // what the game last wrote itself, and what we wrote last
double g_nextBind = 0;
uintptr_t g_boundSkel = 0;
int g_boundSlots = 0;
uint32_t g_boundTable = 0;      // 1.3.9: and which bone has which place (tableOf)
bool g_said = false;
bool g_baseRead = false;        // this character's own body was read on this ped

float ownOf(const Shape& sh, uint32_t id) { const auto it = sh.base.find(id); return it != sh.base.end() ? it->second : 0.f; }
// And what goes back on: their own, never the person's whose look they had on (when it was seen).
float backTo(const Shape& sh, uint32_t id, bool inLook) {
    const auto r = sh.real.find(id);
    return !inLook && r != sh.real.end() ? r->second : ownOf(sh, id);
}
// The values each control should have for this character: base + the slider (more / less), clamped.
// ped (2.0.0 beta 7, Nate on a real ped: "the - number does nothing"): somebody's own body has its fullness in the "more" input, which
// stayed where it was below 0 while only "less" went up against it. There "more" goes down to nothing first, then "less" up. Jason's
// and Lucia's stay as they are: every save is made with them.
void wanted(const Shape& sh, const std::vector<std::pair<uint32_t, bool>>& present, std::map<uint32_t, float>& out, bool ped = false) {
    out.clear();
    auto has = [&](uint32_t id) {
        for (auto& p : present) if (p.first == id) return true;
        return false;
    };
    auto to = [&](uint32_t id, float add) {
        const float own = ownOf(sh, id);
        return std::min(std::max(kCtlMax, own), std::max(std::min(kCtlMin, own), own + add));
    };
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        if (!has(c.more) || sh.body[i] == 0) continue;
        const float s = sh.body[i] / 100.f;
        const bool pair = c.less && has(c.less);
        if (ped && pair && s < 0) {
            const float down = std::min(-s, std::max(0.f, ownOf(sh, c.more)));
            out[c.more] = to(c.more, -down), out[c.less] = to(c.less, -s - down);
            continue;
        }
        out[c.more] = to(c.more, pair ? std::max(s, 0.f) : s);
        if (pair) out[c.less] = to(c.less, std::max(-s, 0.f));
    }
}

bool ours(uint32_t id) {
    for (const Control& c : kControls)
        if (c.more == id || (c.less && c.less == id)) return true;
    return false;
}
// Their own values as they are on the body now: the ones not known yet, or all of them again. What's still ours isn't theirs. In
// somebody else's look it's that person's that's there: good while the look is on, not kept (1.4.1: it was kept as Jason's own for good).
void learnOwn(Shape& sh, const std::vector<Dof>& dofs, int who, bool inLook, bool again) {
    int added = 0, changed = 0;
    for (const Dof& d : dofs) {
        if (!d.has || !ours(d.id) || oursStill(g_written[who], d.id, d.value)) continue;
        const float v = ownValue(d.value);
        if (!inLook && sh.lent.count(d.id)) { sh.real[d.id] = v; continue; }
        const auto it = sh.base.find(d.id);
        if (it == sh.base.end()) ++added;
        else if (again && !inLook && std::fabs(it->second - v) > 1e-3f) ++changed;
        else continue;
        sh.base[d.id] = v;
        if (inLook) sh.lent.insert(d.id);
    }
    if (added) util::log("bodyshape: %s's own body read: %d control values kept as the base%s", whoName(who), added, inLook ? " while this look is on" : "");
    if (changed) util::log("bodyshape: %s's own body read again: %d values are others now", whoName(who), changed);
    if (added || changed) touch();
}
// The look is off and no slider is set: what was read in it isn't theirs.
void forgetLent(Shape& sh, int who, bool inLook) {
    if (sh.lent.empty() || inLook || anyBody(sh)) return;
    if (std::any_of(sh.lent.begin(), sh.lent.end(), [&](uint32_t id) { return g_written[who].count(id) != 0; })) return;  // still to be put back
    for (uint32_t id : sh.lent) {
        const auto r = sh.real.find(id);
        if (r != sh.real.end()) sh.base[id] = r->second;
        else sh.base.erase(id);
    }
    sh.lent.clear(), sh.real.clear();
    touch();
}
bool g_onlyAway = false;  // nothing is set, and what's left to put back isn't on the body now
// One frame of a body's controls: what's set is held, what isn't any more goes back to their own.
void stepBody(Shape& sh, const std::vector<Dof>& dofs, int who, bool inLook, double now, const std::function<bool(uint32_t, float)>& set) {
    std::map<uint32_t, Put>& put = g_written[who];
    std::vector<std::pair<uint32_t, bool>> present;
    present.reserve(dofs.size());
    for (const Dof& d : dofs) present.emplace_back(d.id, d.has);
    std::map<uint32_t, float> want;
    wanted(sh, present, want, who == OTHER);
    g_onlyAway = want.empty();
    std::string stuck;
    for (auto it = put.begin(); it != put.end();) {
        Put& p = it->second;
        const auto at = std::find_if(dofs.begin(), dofs.end(), [&](const Dof& d) { return d.id == it->first; });
        if (want.count(it->first)) { p.tries = 0, ++it; continue; }
        if (at == dofs.end() || !at->has) { ++it; continue; }  // not on the body now: when it's back
        const float own = backTo(sh, it->first, inLook);
        const bool mine = oursStill(put, it->first, at->value);
        if (std::fabs(at->value - own) <= 1e-4f || (!mine && (p.carried || p.tries))) { it = put.erase(it); continue; }  // theirs, or the game's
        g_onlyAway = false;
        if (++p.tries > kFights) {
            stuck += (stuck.empty() ? "" : ", ") + controlName(it->first) + util::fmt(" %.2f, not %.2f", double(at->value), double(own));
            it = put.erase(it);
            continue;
        }
        set(it->first, own);
        ++it;
    }
    if (!stuck.empty()) util::log("bodyshape: the character's own value wouldn't go back on: %s", stuck.c_str());
    std::string gaveUp, moving, back, left;  // said once a frame, all of them on a line
    int nUp = 0, nMoving = 0, nBack = 0, nLeft = 0;
    double took = 0;
    auto add = [](std::string& to, int& n, const std::string& what) { to += (n++ ? ", " : "") + what; };
    for (const auto& w : want) {
        const Dof* d = nullptr;
        for (const Dof& x : dofs) if (x.id == w.first) { d = &x; break; }
        if (!d) continue;
        // a control something else sets back again and again: holding it makes the body twitch
        Rival& r = g_rivals[w.first];
        const Hold h = holdStep(r, d->has, d->value, w.second, now);
        if (h == H_GIVEUP) {
            took = std::max(took, now - r.since);
            const std::string what = controlName(w.first) + util::fmt(" %.2f, not %.2f", double(d->value), double(w.second));
            r.moved > 2 ? add(moving, nMoving, what) : add(gaveUp, nUp, what);
        } else if (h == H_BACK) add(back, nBack, controlName(w.first));
        else if (h == H_LEFT) add(left, nLeft, controlName(w.first));
        if (h != H_WRITE) {
            if (d->has && std::fabs(d->value - w.second) <= 1e-4f && !put.count(w.first)) put[w.first] = {w.second, false, 0};  // ours from before, as it's to be
            continue;
        }
        // 1.3.3 (Jamie Cross: "resetting the anatomy doesn't fully reset it, it's still enlarged"): the character's own
        // values are read once, when the first slider moves; a control that wasn't on the body then (the anatomy piece
        // under clothes) had no own value to go back to, so a reset left ours on. The value it has before our first
        // write is its own: kept now, so a reset puts it back.
        const auto was = put.find(w.first);
        if (!inLook && sh.lent.count(w.first) && d->has && (was == put.end() || was->second.carried) && !oursStill(put, w.first, d->value))
            sh.real[w.first] = ownValue(d->value);
        if (!sh.base.count(w.first) && d->has && (was == put.end() || (was->second.carried && !oursStill(put, w.first, d->value)))) {
            sh.base[w.first] = ownValue(d->value);
            if (inLook) sh.lent.insert(w.first);
            util::log("bodyshape: control %08X's own value %.3f kept (it wasn't on the body when the rest were read)", w.first, d->value);
            touch();
        }
        if (set(w.first, w.second)) put[w.first] = {w.second, false, 0};
    }
    // in pieces, so a long list isn't cut off
    auto say = [](const std::string& head, const std::string& list) {
        for (size_t at = 0; at < list.size();) {
            size_t end = list.size() - at > 700 ? list.rfind(", ", at + 700) : std::string::npos;
            if (end == std::string::npos || end <= at) end = list.size();
            util::log("bodyshape: %s: %s", head.c_str(), list.substr(at, end - at).c_str());
            at = end + (end < list.size() ? 2 : 0);
        }
    };
    if (nUp) say(util::fmt("%d controls set back %d times in %.1f s, always to the same value (another mod's body sliders on the same "
                           "parts?): left alone, then tried again", nUp, kFights + 1, took), gaveUp);
    if (nMoving) say(util::fmt("%d controls set back %d times in %.1f s, to a value that moves (the game's own animation): left to the game",
                               nMoving, kFights + 1, took), moving);
    if (nBack) say(util::fmt("%d controls tried again and they stay: your sliders hold", nBack), back);
    if (nLeft) say(util::fmt("%d controls still set back after %d tries: left alone until a slider moves", nLeft, kTries), left);
}

#if defined(_WIN32) && defined(_MSC_VER)
std::vector<Dof> g_dofs;
uint64_t pedObject() { return metaped::pedObject(game::shaped()); }

// The character played now (JASON, LUCIA), or -1 for anyone else (a model from Peds, no ped).
// Which story character a ped is. VI_GET_PERSCHAR_CHARACTER_HASH answers 0 for the live ped in most of the game (it
// wants the persistent record), so, as game.cpp does, Jason's and Lucia's records are also asked which ped is theirs.
int whoOf(const Ped& p) {
    // Outfit & Body Manager (1.1.0): the ped's own model has the last word (game::leadOfModel), so one lead's sliders
    // never go on the other when the game hands both the same ped (after a load).
    const int byModel = game::leadOfModel(game::modelOf(p));
    const uint32_t ch = uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(p));
    int w = ch == kJasonHash ? JASON : ch == kLuciaHash ? LUCIA : -1;
    if (w < 0) {
        const int l = game::leadOfPed(p);
        w = l == 1 ? JASON : l == 0 ? LUCIA : -1;
    }
    const int modelWho = byModel == 1 ? JASON : byModel == 0 ? LUCIA : -1;
    if (modelWho >= 0 && w >= 0 && modelWho != w) return modelWho;
    return w >= 0 ? w : modelWho;
}
// The answer is kept for the same ped (a switch between Jason and Lucia is another ped) and asked again every 2 s.
Ped g_whoPed;
int g_whoCached = -1;
uint64_t g_whoAt = 0, g_whoModel = 0;
int playedWho() {
    if (session::story() || game::lent()) return OTHER;  // 2.0.0 beta 5, and 8: control lent to a lead for the studio
    if (game::transformed()) return -1;
    const Ped me = game::shaped();
    if (!game::exists(me)) return -1;
    const uint64_t t = GetTickCount64();
    const uint64_t model = game::modelOf(me);  // 1.1.0: one ped can be Jason, then Lucia: asked again when its model changes
    if (me == g_whoPed && model == g_whoModel && t - g_whoAt < 2000) return g_whoCached;
    g_whoModel = model;
    const int who = whoOf(me);
    if (who != g_whoCached || me != g_whoPed)
        util::log("bodyshape: the ped played is %s", who == JASON ? "Jason" : who == LUCIA ? "Lucia" : "not Jason or Lucia");
    g_whoPed = me, g_whoCached = who, g_whoAt = t;
    return who;
}

void readBase(uintptr_t store, Shape& sh, int who, bool again = false) {
    dofsOf(store, g_dofs);
    learnOwn(sh, g_dofs, who, wearlook::lookOn(game::shaped()), again);
}
// Every frame while there's something to hold: the body controls, put back when the game resets them.
void applyBody(uintptr_t ped, Shape& sh, int who, double now) {
    const uintptr_t store = storeOf(ped);
    if (!store) return;
    dofsOf(store, g_dofs);
    stepBody(sh, g_dofs, who, wearlook::lookOn(game::shaped()), now, [store](uint32_t id, float v) { return guardedSet(store, id, v); });
}

// 2.0.0 beta 7, for the log: what each slider asked of the body, and what's on it now.
void sayBody(uintptr_t ped, const Shape& sh, int who) {
    const uintptr_t store = storeOf(ped);
    if (!store) return;
    dofsOf(store, g_dofs);
    std::vector<std::pair<uint32_t, bool>> present;
    for (const Dof& d : g_dofs) present.emplace_back(d.id, d.has);
    std::map<uint32_t, float> want;
    wanted(sh, present, want, who == OTHER);
    const auto one = [&](uint32_t id) {
        const auto d = std::find_if(g_dofs.begin(), g_dofs.end(), [id](const Dof& x) { return x.id == id && x.has; });
        if (d == g_dofs.end()) return std::string("not on this body");
        const auto w = want.find(id);
        return util::fmt("own %.2f, asked %.2f, is %.2f", double(ownOf(sh, id)), double(w != want.end() ? w->second : ownOf(sh, id)), double(d->value));
    };
    std::string line;
    int n = 0;
    for (int i = 0; i < NC && n < 40; ++i) {
        if (sh.body[i] == 0) continue;
        const Control& c = kControls[i];
        line += util::fmt("%s%s %+.0f%% (more: %s%s%s)", line.empty() ? "" : "; ", c.key, double(sh.body[i]), one(c.more).c_str(), c.less ? "; less: " : "", c.less ? one(c.less).c_str() : "");
        if (++n % 5 == 0) util::log("bodyshape: %s's body sliders: %s", whoName(who), line.c_str()), line.clear();
    }
    if (!line.empty()) util::log("bodyshape: %s's body sliders: %s", whoName(who), line.c_str());
}
// 1.3.9 (Nate, 25 Dec: "the body swap works but im not same hight"): where the ground is under somebody standing at the size the
// game made them: how far their foot joints are under the point their place is kept at, in the body's own measure. False when they
// aren't standing still on level ground on both legs, or can't be read.
// How much the ground under somebody rises to their right and ahead of them. False when it can't be read: level, then.
bool slopeUnder(const Ped& p, float* slope) {
    slope[0] = slope[1] = 0;
    Vector3 at = ENTITY::GET_ENTITY_COORDS(p, TRUE);
    const float z = at.z;
    alignas(16) float found[4] = {}, normal[4] = {};
    at.z += 0.3f;
    if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(at, reinterpret_cast<Any>(found), reinterpret_cast<Any>(normal)) || !std::isfinite(normal[0] + normal[1] + normal[2]) ||
        !(normal[2] > 0.7f) || !(found[0] > z - 1.6f && found[0] < z - 0.4f))
        return false;
    const float h = ENTITY::GET_ENTITY_HEADING(p) / 57.29578f, c = std::cos(h), s = std::sin(h), gx = -normal[0] / normal[2], gy = -normal[1] / normal[2];
    slope[0] = gx * c + gy * s, slope[1] = gy * c - gx * s;
    return true;
}
// How somebody's feet lie now, as drawn: what standing::Sole keeps of it, and how far each is tipped. known (may be null): how a foot
// lies flat; lean: how far each sole is off the ground by that, in degrees.
bool feetOf(const Skel& s, const standing::Legs& l, const float* slope, standing::Sole* f, float* tip = nullptr, const standing::Sole* known = nullptr, float* lean = nullptr) {
    f->drop = 0;
    for (int k = 0; k < 2; ++k) {
        const int foot = slotOf(s, boneIndex(s.obj, k ? "skel_r_foot" : "skel_l_foot")), toe = slotOf(s, boneIndex(s.obj, k ? "skel_r_toe0" : "skel_l_toe0"));
        float t[3], q[4];
        if (foot < 0 || toe < 0 || !peek(s.buf + size_t(s.n + 1 + toe) * 48 + 16, t, 12) || !peek(s.buf + size_t(s.n + 1 + foot) * 48, q, 16) ||
            !peek(s.buf + size_t(toe) * 48, f->toe[k], 16) || !std::isfinite(t[0] + t[1] + t[2] + q[0] + q[1] + q[2] + q[3]))
            return false;
        standing::soleUp(q, slope, f->up[k]);
        f->drop += (l.foot[k][2] + slope[0] * (t[0] - l.foot[k][0]) + slope[1] * (t[1] - l.foot[k][1]) - t[2]) / 2;
        if (tip) tip[k] = standing::tipped(l.foot[k], t);
        if (lean) lean[k] = known && known->known() ? standing::apart(f->up[k], known->up[k]) : 0.f;
    }
    return true;
}
bool groundUnder(const Ped& p, float* ground, standing::Sole* sole = nullptr) {
    if (!game::exists(p) || ENTITY::IS_ENTITY_DEAD(p) || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) || ENTITY::IS_ENTITY_IN_AIR(p) ||
        PED::IS_PED_RAGDOLL(p) || ENTITY::GET_ENTITY_SPEED(p) > 0.15f || !g_poseWhy.empty())
        return false;
    Skel s;
    if (!openSkel(uintptr_t(metaped::pedObject(p)), s)) return false;
    const char* names[2][3] = {{"skel_l_thigh", "skel_l_calf", "skel_l_foot"}, {"skel_r_thigh", "skel_r_calf", "skel_r_foot"}};
    standing::Legs l;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 3; ++j) {
            const int slot = slotOf(s, boneIndex(s.obj, names[k][j]));
            if (slot < 0 || !peek(s.buf + size_t(s.n + 1 + slot) * 48 + 16, j == 0 ? l.hip[k] : j == 1 ? l.knee[k] : l.foot[k], 12)) return false;
        }
    const standing::Move m = standing::move(l, 0, 0, 0);
    const float z = -(l.foot[0][2] + l.foot[1][2]) / 2;
    if (!(m.legs > 0.93f && m.legs < 1.02f) || std::fabs(l.foot[0][2] - l.foot[1][2]) > 0.03f || !(z > 0.6f && z < 1.4f)) return false;
    *ground = z;
    if (sole) {
        float slope[2];
        if (!slopeUnder(p, slope) || std::fabs(slope[0]) + std::fabs(slope[1]) > 0.12f || !feetOf(s, l, slope, sole) || !sole->known()) *sole = {};
    }
    return true;
}
// How they stand now, as drawn: the straighter leg's bend at the knee, and how far it's stretched. False when it can't be read.
bool standsNow(const Ped& p, const standing::Sole& known, float* knee, float* legs, float* tip, float* lean) {
    Skel s;
    if (!openSkel(uintptr_t(metaped::pedObject(p)), s)) return false;
    const char* names[2][3] = {{"skel_l_thigh", "skel_l_calf", "skel_l_foot"}, {"skel_r_thigh", "skel_r_calf", "skel_r_foot"}};
    standing::Legs l;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 3; ++j) {
            const int slot = slotOf(s, boneIndex(s.obj, names[k][j]));
            if (slot < 0 || !peek(s.buf + size_t(s.n + 1 + slot) * 48 + 16, j == 0 ? l.hip[k] : j == 1 ? l.knee[k] : l.foot[k], 12)) return false;
        }
    *knee = std::max(standing::knee(l, 0), standing::knee(l, 1));
    *legs = standing::move(l, 0, 0, 0).legs;
    standing::Sole f;
    float slope[2];
    slopeUnder(p, slope);
    if (!feetOf(s, l, slope, &f, tip, &known, lean)) tip[0] = tip[1] = lean[0] = lean[1] = 0;
    return *knee > 0;
}
struct SeenGround { float ground = 0, size = 0; double at = -1e9; } g_seenGround;  // of the last person read, for the match that follows
// UI fiber, once a second while a smaller body waits for it: from three people of their sex near them, the middle one.
void learnGround(Shape& sh, int who, double now) {
    static double next = 0;
    struct Saw { float z = 0; standing::Sole sole; };
    static std::map<uint64_t, Saw> seen;
    static int seenWho = -1, tries = 0;
    if (now < next) return;
    next = now + (sh.ground > 0 && ++tries > 60 ? 15.0 : 1.0);  // (only how their feet lie is missing: no hurry after a minute)
    if (seen.size() > 64) seen.clear();
    if (seenWho != who) seen.clear(), seenWho = who;
    const char sex = (who == OTHER ? PED::IS_PED_MALE(game::shaped()) != 0 : who == JASON) ? 'm' : 'f';
    for (const Ped& p : game::nearbyPeds(25.f, 16)) {
        const uint64_t model = game::modelOf(p);
        const char b = wearlook::bodyOf(model);
        Saw a;
        if (game::leadOfModel(model) >= 0 || (b != sex && b != char(sex - 32)) || !groundUnder(p, &a.z, &a.sole)) continue;
        seen[metaped::pedObject(p)] = a;
    }
    const size_t need = sh.ground > 0 && tries > 10 ? 1 : 3;  // (nobody about: one will do for the feet)
    if (seen.size() < need) return;
    std::vector<standing::Sole> feet;
    for (const auto& x : seen) if (x.second.sole.known()) feet.push_back(x.second.sole);
    float spread = 0;
    if (feet.size() >= need) sh.sole = feet[standing::middle(feet.data(), feet.size(), &spread)];
    else if (sh.ground > 0) return;
    std::vector<float> v;
    for (const auto& x : seen) v.push_back(x.second.z);
    std::sort(v.begin(), v.end());
    if (sh.ground <= 0) sh.ground = v[v.size() / 2];
    seen.clear();
    util::log("bodyshape: standing: the ground is %.3f under somebody their own size (%zu people near %s, %.3f to %.3f); %s", sh.ground, v.size(), whoName(who), v.front(), v.back(),
              sh.sole.known() ? util::fmt("their feet, in whatever they have on, lie within %.1f degrees of each other, the toe's joint %.3f lower than the foot's", spread, sh.sole.drop).c_str() : "how their feet lie couldn't be read");
    g_bodyDirty = true;
    touch();
}
// Another mod can hold the hips up for a larger body as well (it has a hook on the same routines): one of us is enough. Looked at
// while ours only watches: the legs of a larger body are bent until somebody lifts it.
bool foreignOn(int which) {
    const Hook* h = g_sites[which].h;
    if (!h || !h->installed) return false;
    if (h->mode != 0) return true;
    uint8_t want[24], now[24] = {};
    const size_t k = jumpBytes(h, want, g_sites[which].sig->n);
    return peek(h->target, now, k) && memcmp(now, want, k) != 0;
}
bool watchOnly(const Ped& p, float share, double now) {
    static float was = 0, most = 0;
    static uintptr_t ped = 0;
    static int verdict = 0, samples = 0;  // 0 watching, 1 ours to do, 2 theirs
    static double since = 0;
    static uint32_t pass = 0;
    if (share <= 0 || !foreignOn(H_POSEJOB)) { was = 0, verdict = 0; return false; }
    if (std::fabs(share - was) > 0.01f || ped != g_ped) was = share, ped = g_ped, verdict = 0, most = 0, samples = 0, since = now;
    if (verdict == 1) return false;
    const uint32_t at = g_hlPasses.load();
    if (at != pass && !ENTITY::IS_ENTITY_IN_AIR(p) && !PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) && ENTITY::GET_ENTITY_SPEED(p) < 2.5f) {
        const float legs = g_hlSaw[0].load();
        if (legs > 0.8f) most = std::max(most, legs), ++samples;
    }
    pass = at;
    if (now - since < (verdict ? 5.0 : 1.5) || samples < 20) return true;
    const float natural = standing::kNatural / 0.995f, line = natural * (1.f + 1.f / (1.f + share)) / 2.f;
    const int v = most > line ? 2 : 1;
    if (v != verdict)
        util::log("bodyshape: standing: legs %.0f%% stretched before ours, %.0f%% is natural, the lower foot %+.1f cm over the ground: %s", most * 100.f, natural * 100.f, g_hlLow.load() * 100.f, v == 2 ? "another mod holds the hips up already, ours leaves it" : "ours does it");
    verdict = v, most = 0, samples = 0, since = now;
    return verdict != 1;
}

// 1.3.9: for the feet of a smaller body, ten times a second.
void slopeTick(const Ped& p, const Shape& sh, double now) {
    static double next = 0;
    if (sh.sole.known() && memcmp(&g_hlSole, &sh.sole, sizeof g_hlSole) != 0) g_hlSole = sh.sole;
    else if (!sh.sole.known() && g_hlSole.known()) g_hlSole = {};
    if (now < next) return;
    next = now + 0.1;
    float slope[2];
    slopeUnder(p, slope);
    g_hlSlope[0].store(slope[0]), g_hlSlope[1].store(slope[1]);
}

// The pose features (face, bounce, fit, standing): bound again when a value changed, and once a second if the
// skeleton changed (a load, a model change, other clothes).
void applyPose(uintptr_t ped, const Shape& sh, double now, bool changed) {
    // 1.3.9: next to the size the game made this body with, which is their own with somebody's whole look on, not Jason's or Lucia's
    const float own = g_gameSize > 0 ? g_gameSize : sh.own > 0 ? sh.own : 1.f;
    const float onPed = sizeNow(ped);
    float hipShare = sh.stand && onPed > 0 ? onPed / own - 1.f : 0.f;
    if (std::fabs(hipShare) < 0.01f || (hipShare < 0 && sh.ground <= 0)) hipShare = 0;  // (1.3.9: down for a smaller body, once its ground is known)
    if (hipShare < 0) slopeTick(game::shaped(), sh, now);
    const bool need = anyFace(sh) || anyBounce(sh) || anyFit(sh) || hipShare != 0;
    if (!need) {
        if (g_face.live.load() || g_bounce.live.load() || g_fit.live.load() || g_hlOff.load() != 0) {
            g_face.live.store(nullptr);
            g_bounce.live.store(nullptr);
            g_fit.live.store(nullptr);
            g_hlOff.store(0);
        }
        return;
    }
    if (!g_poseWhy.empty() || g_poseFault.load()) return;
    if (!g_poseOk) {
        // a game thread can be inside the routine's first bytes at that moment: tried again a few times, 5 s apart
        if (now < g_poseRetryAt) return;
        std::string why = hipShare != 0 && !g_hipJobs ? installHooks({H_POSE, H_COPY, H_POSEJOB}) : std::string("alone");
        if (why.empty()) {
            g_hipJobs = true;
            attach(H_COPY, &copyJobCallback);
            attach(H_POSEJOB, &poseJobCallback);
        } else if (why.find("stayed inside") == std::string::npos)
            why = installHook(H_POSE);
        if (!why.empty()) {
            if (++g_poseTries < 4 && why.find("stayed inside") != std::string::npos) {
                g_poseRetryAt = now + 5.0;
                util::log("bodyshape: pose hook not in place yet (%s): trying again in 5 s", why.c_str());
                return;
            }
            g_poseWhy = why;
            util::log("bodyshape: face, fit, bounce and standing can't run: %s", why.c_str());
            util::notify("Face Shape, Clothes Fit and Bounce can't run this session: %s.", i18n::tr(why).c_str());
            return;
        }
        attach(H_POSE, &poseCallback);
        g_poseOk = true;
    }
    if (hipShare != 0 && !g_hipJobs) {
        g_hipJobs = true;  // tried once
        const std::string why = installHooks({H_COPY, H_POSEJOB});
        if (why.empty()) {
            attach(H_COPY, &copyJobCallback);
            attach(H_POSEJOB, &poseJobCallback);
        } else
            util::log("bodyshape: standing height: hair and lashes may not follow a body of another size: %s", why.c_str());
    }
    const bool only = watchOnly(game::shaped(), hipShare, now);
    bool again = changed || (hipShare != 0 && only != g_hlOnly.load());
    if (now >= g_nextBind) {
        g_nextBind = now + 0.25;
        Skel s;
        if (openSkel(ped, s) && (s.obj != g_boundSkel || s.n != g_boundSlots || tableOf(s) != g_boundTable)) {
            g_boundSkel = s.obj, g_boundSlots = s.n, g_boundTable = tableOf(s);
            again = true;
        }
        if (std::fabs(g_hlOff.load() - std::min(0.45f, std::max(-0.2f, hipShare))) > 0.002f || std::fabs(g_hlGround.load() - sh.ground) > 0.001f) again = true;
    }
    if (!again) return;
    // a drag moves a slider every frame: bind at most every 100 ms (the ring's set a pose thread still reads is safe)
    static double lastBind = -1;
    if (now - lastBind < 0.1) { g_bodyDirty = true; return; }
    lastBind = now;
    const bool face = faceBind(ped, sh), bounce = bounceBind(ped, sh), fit = fitBind(ped, sh);  // all three, whatever one says
    const bool ok = face && bounce && fit;
    hipBind(ped, hipShare, sh.ground, only);
    if (!ok && !g_said) {
        g_said = true;
        util::log("bodyshape: this body has no skeleton to shape yet (loading?): tried again in a second");
    }
}
#endif

}  // namespace

// ============================================================================================
//  Public
// ============================================================================================
#if defined(_WIN32) && defined(_MSC_VER)
// For stall.cpp, any thread: what the game's pose threads are in of ours right now.
std::string poseThreads() {
    std::string t;
    for (const HookSite& h : g_sites)
        if (h.h && h.h->installed) t += util::fmt("%s%s %ld", t.empty() ? "" : ", ", h.what, long(h.h->busy));
    const bool taken = g_hlLock.test_and_set(std::memory_order_acquire);
    if (!taken) g_hlLock.clear(std::memory_order_release);
    return (t.empty() ? "no hooks of ours" : "inside our hooks: " + t) + (taken ? ", the standing height's lock is taken" : "") +
           util::fmt(", %u waits given up, fault %d", g_hlLate.load(), g_poseFault.load());
}
#else
std::string poseThreads() { return ""; }
#endif
#if defined(_WIN32) && defined(_MSC_VER)
namespace {
// What the game made the body with: every frame, before ours is written: a size there that isn't ours is the game's.
void sizeSeen(uintptr_t ped, const Shape& sh, int who, double now) {
    static double nextLook = 0;
    const float is = sizeNow(ped);
    const bool theirs = standing::theirs(is, g_setSize);
    const bool fresh = theirs && std::fabs(is - g_seenSize) > 1e-3f;
    if (fresh) g_seenSize = is;
    if (!fresh && g_gameSize > 0 && now < nextLook) return;
    nextLook = now + 1.0;
    const float made = standing::gameSize(sh.own, g_seenSize, g_setSize, PED::_GET_PED_HEIGHT(game::shaped()), who == OTHER ? !PED::IS_PED_MALE(game::shaped()) : who == 1);
    if (std::fabs(made - g_gameSize) > 1e-3f && made > 0) {
        if (g_gameSize > 0 || std::fabs(made - sh.own) > 1e-3f)
            util::log("bodyshape: standing: the game has %s at size %.3f now (own %.3f): that's what they stand by", whoName(who), made, sh.own);
        g_gameSize = made;
    }
}
// 1.3.9, for the log: what the size and the standing came to, a few seconds after they changed (or the game made them anew), once
// they stand still; and whether something else sets the size too.
void sizeTick(const Ped& p, uintptr_t ped, const Shape& sh, int who, float want, double now) {
    static float said = 0, other = 0, saidMade = 0;
    static uintptr_t saidPed = 0;
    static double at = 0;
    static int frames = 0, back = 0;
    static double landed = 0;  // and after a look went on, also when that changed none of these (a load: Nate's log, 25 Dec 23:55:47)
    static uint32_t saidTable = 0;
    static float saidKnee = 0, saidTip = 0, saidLean = 0;
    static bool same = false;  // only the body was built again: said when they stand differently from the last time
    const double lands = wearlook::landedAt();
    if (std::fabs(want - said) > 0.002f || ped != saidPed || std::fabs(g_gameSize - saidMade) > 0.002f || lands != landed)
        landed = lands, said = want, saidPed = ped, saidMade = g_gameSize, at = now + 3.0, frames = back = 0, other = 0, same = false;
    if (g_boundTable != saidTable) {
        saidTable = g_boundTable;
        if (at <= 0) frames = back = 0, other = 0, same = true;
        at = now + 3.0;
    }
    if (at <= 0) return;
    const float is = sizeNow(ped);
    ++frames;
    if (is > 0 && std::fabs(is - want) > 1e-3f) {
        ++back;
        if (std::fabs(is - sh.own) > 1e-3f) other = is;
    }
    if (now < at || ENTITY::GET_ENTITY_SPEED(p) > 0.15f || ENTITY::IS_ENTITY_IN_AIR(p) || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) return;
    float knee = 0, legs = 0, tip[2] = {0, 0}, lean[2] = {0, 0};
    const bool read = standsNow(p, sh.sole, &knee, &legs, tip, lean);
    if (read && legs < 0.7f && now < at + 20.0) return;  // sitting, or not posed yet: once they stand
    at = 0;
    if (same && std::fabs(knee - saidKnee) < 8 && std::fabs(tip[0] - saidTip) < 8 && std::fabs(std::max(lean[0], lean[1]) - saidLean) < 5) return;
    saidKnee = knee, saidTip = tip[0], saidLean = std::max(lean[0], lean[1]);
    util::log("bodyshape: standing: %s at size %.3f (own %.3f, asked for %.1f%%; the game made them %.3f), the game's height for them %.2f m, their place %.3f m over the ground; not as ours in %d of %d frames%s", whoName(who), is, sh.own,
              sh.size, g_gameSize, PED::_GET_PED_HEIGHT(p), ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p, FALSE), back, frames, other > 0 ? util::fmt("; something else set %.3f", other).c_str() : "");
    util::log("bodyshape: standing: %s", std::fabs(want - g_gameSize) < 0.006f ? "the game stands them at this very size by itself: hips and feet are the game's"
                                                                               : "the game stands them as somebody of the size it made them: hips and feet are ours to place");
    util::log("bodyshape: standing: %s; hips moved %.1f cm for a body %+.1f%% off what the game made%s", read ? util::fmt("the knee is at %.0f degrees (180 is dead straight), legs %.0f%% stretched, the feet tipped %.0f and %.0f degrees (the toe under the foot's joint), the soles %.0f and %.0f degrees off the ground%s%s", knee, legs * 100.f, tip[0], tip[1], lean[0], lean[1], sh.sole.known() ? "" : " (not known yet)",
              g_hlOff.load() > 0 && g_hlOwn.load() > 0 ? util::fmt(", at their own size the knee would be at %.0f; before ours the lower foot %+.1f cm over the ground", g_hlOwn.load(), g_hlLow.load() * 100.f).c_str() : "").c_str() : "the legs can't be read now",
              g_hlOff.load() != 0 ? g_hlNow.load() * 100.f : 0.f, g_hlOff.load() * 100.f,
              g_hlOff.load() != 0 ? util::fmt(" (before ours: legs %.0f%%, feet %.1f cm off the ground; ground %.3f; a foot turned %.0f degrees to lie on it, slope %.2f %.2f)", g_hlSaw[0].load() * 100.f, g_hlSaw[1].load() * 100.f, sh.ground,
                                                     g_hlTurned.load(), g_hlSlope[0].load(), g_hlSlope[1].load()).c_str() : "");
}
}  // namespace
#endif
bool supported(std::string* why) {
#if defined(_WIN32) && defined(_MSC_VER)
    const bool ok = check();
    if (!ok && why) *why = g_why;
    return ok;
#else
    if (g_simOn) return true;
    if (why) *why = "needs game build 1.0.2.1";
    return false;
#endif
}
// The tests: another writer over one control for `seconds` at 30 frames a second, after us each frame. theirs(t): what it
// writes then, NaN when it writes nothing. The value at the end, how often we wrote, and what was said.
float testHold(float want, double seconds, const std::function<float(double)>& theirs, int* writes, std::string* said) {
    Rival r;
    float v = 0.f;
    *writes = 0;
    for (int i = 0; i < int(seconds * 30); ++i) {
        const double t = 100.0 + i / 30.0;
        const Hold h = holdStep(r, true, v, want, t);
        if (h == H_WRITE) v = want, ++*writes;
        if (h == H_GIVEUP) *said += r.moved > 2 ? "moving;" : "other;";
        if (h == H_BACK) *said += "back;";
        if (h == H_LEFT) *said += "left;";
        const float o = theirs(t - 100.0);
        if (!std::isnan(o)) v = o;
    }
    return v;
}
#ifdef OBM_TEST
// The menu test: Jason's sliders on a stand-in body. A script of steps; what's on the body after it, per control asked for.
void testBody(const std::function<void(BodyStand&)>& script, bool ped) {  // ped: a ped of your own, not Jason
    const int W = ped ? OTHER : JASON;
    load();
    const Shape keep = g_s[W];
    const auto keepPut = g_written[W];
    const auto keepRivals = g_rivals;
    g_s[W] = Shape{}, g_written[W].clear(), g_rivals.clear();
    BodyStand b;
    double now = 1000;
    bool read = false;
    b.slider = [&](const std::string& key, float pct) {
        for (int i = 0; i < NC; ++i)
            if (key == kControls[i].key) {
                g_s[W].body[i] = pct;
                if (g_written[W].empty()) g_ownAgain = true;
            }
        g_rivals.clear();
    };
    b.frames = [&](int n) {
        Shape& sh = g_s[W];
        for (int k = 0; k < n; ++k, now += 1.0 / 30) {
            std::vector<Dof> dofs;
            for (const auto& v : b.values) if (!b.away.count(v.first)) dofs.push_back({v.first, v.second, true});
            forgetLent(sh, W, b.inLook);
            if ((!read || g_ownAgain) && anyBody(sh)) learnOwn(sh, dofs, W, b.inLook, g_ownAgain), read = true, g_ownAgain = false;
            if (anyBody(sh) || !g_written[W].empty()) stepBody(sh, dofs, W, b.inLook, now, [&](uint32_t id, float v) { return b.values[id] = v, true; });
        }
    };
    b.newPed = [&] {  // as in tick
        for (auto& w : g_written[W]) w.second.carried = true, w.second.tries = 0;
        g_rivals.clear(), read = false;
    };
    b.restart = [&] {  // the game started again: what's in the file stays
        g_written[W].clear(), g_rivals.clear(), read = false;
        g_s[W].real.clear();
    };
    script(b);
    g_s[W] = keep, g_written[W] = keepPut, g_rivals = keepRivals, g_ownAgain = false;
}
#endif
std::vector<uint32_t> testControls(const std::vector<std::string>& keys) {  // the menu test: the controls of these sliders
    std::vector<uint32_t> v;
    for (const std::string& k : keys)
        for (const Control& c : kControls)
            if (k == c.key) v.push_back(c.more);
    return v;
}
void testOwnBody(int who, const std::map<uint32_t, float>& values) { load(), g_s[who == JASON ? JASON : LUCIA].base = values; }
void testOwnSize(int who, float own) { load(), g_s[who == JASON ? JASON : LUCIA].own = own; }  // the menu test: as read off them
void simSet(bool on, int who) {
    g_simOn = on;
    g_simWho = who == JASON ? JASON : LUCIA;
}

void tick(double now) {
    load();
    if (g_dirtySave && now >= g_saveAt) {
        g_dirtySave = false;
        save();
    }
#if defined(_WIN32) && defined(_MSC_VER)
    if (!check()) return;
    if (g_coreFault.load()) {
        static bool told = false;
        if (!told) {
            told = true;
            util::log("bodyshape: a game call faulted: Body Shape is off until you restart");
            util::toast("Body Shape: a game call failed; it's off until you restart (ViceHook.log)");
        }
        return;
    }
    if (g_poseFault.load() == 1) {
        g_poseFault.store(2);
        util::log("bodyshape: a fault inside the game's pose: face, fit, bounce and standing are off until you restart");
        util::toast("Body Shape: face, fit and bounce switched off after a fault (ViceHook.log)");
    }
    // Nothing set for either character and nothing of ours on the game: nothing to do (not even asking who is played).
    if (!anyActive(g_s[0]) && !anyActive(g_s[1]) && !anyActive(g_s[OTHER]) && g_written[0].empty() && g_written[1].empty() && g_written[OTHER].empty() && !g_sizeWritten && !g_face.live.load() && !g_bounce.live.load() &&
        !g_fit.live.load() && g_hlOff.load() == 0)
        return;
    const int who = playedWho();
    const int was = g_who;
    g_who = who;
    if (who != was && g_root >= 0) {
        const int m = ui::currentMenu();
        bool ours = m == g_root || m == g_faceMenu || m == g_fitMenu || m == g_bounceMenu;
        for (int g : g_groupMenu) ours = ours || m == g;
        for (int g : g_faceSect) ours = ours || m == g;
        if (ours) ui::refresh();
    }
    if (who < 0) {  // another model: its skeleton isn't shaped
        if (g_face.live.load() || g_bounce.live.load() || g_fit.live.load()) {
            g_face.live.store(nullptr);
            g_bounce.live.store(nullptr);
            g_fit.live.store(nullptr);
        }
        g_hlOff.store(0);
        return;
    }
    Shape& sh = g_s[who];
    const uintptr_t ped = uintptr_t(pedObject());
    if (!ped) return;
    if (ped != g_ped || who != g_pedWho) {
        // Jason and Lucia can share one ped: what was written for the one played before goes back to that one's own
        if (ped == g_ped && g_pedWho >= 0 && !g_written[g_pedWho].empty()) {
            if (const uintptr_t store = storeOf(ped)) {
                for (const auto& w : g_written[g_pedWho]) guardedSet(store, w.first, backTo(g_s[g_pedWho], w.first, wearlook::lookOn(game::shaped())));
                g_written[g_pedWho].clear();
            }
        }
        if (ped == g_ped && g_pedWho >= 0 && g_sizeWritten && g_s[g_pedWho].own > 0) sizeSet(ped, g_s[g_pedWho].own - 1.f);
        for (auto& w : g_written[who]) w.second.carried = true, w.second.tries = 0;  // 1.4.1: maybe still on them
        g_rivals.clear();
        g_sizeWritten = false;
        g_seenSize = g_gameSize = 0;
        g_setSize = g_wroteSize[who];
        if (const float is = sizeNow(ped); is > 0 && g_setSize > 0 && !standing::theirs(is, g_setSize)) g_sizeWritten = true;  // still ours: to be put back too
        g_ped = ped, g_pedWho = who;
        g_boundSkel = 0;
        g_bodyDirty = true;
        g_baseRead = false;
    }
    // the character's own size and body, read the first time something is set, before anything of ours is on them
    // (kept in bodyshape.ini, so later starts and an Insert reload use the same)
    if (sh.own <= 0 && anyActive(sh)) {
        const float s = who != OTHER && wearlook::lookOn(game::shaped()) ? kOwnSize[who] : sizeNow(ped);  // 1.3.9: in somebody's look it's theirs that's there
        if (s > 0.8f && s < 1.25f) {
            sh.own = s;
            util::log("bodyshape: %s's own size is %.3f", whoName(who), s);
            touch();
        }
    }
    if (!sh.lent.empty()) forgetLent(sh, who, wearlook::lookOn(game::shaped()));
    if ((!g_baseRead || g_ownAgain) && anyBody(sh)) {
        if (const uintptr_t store = storeOf(ped)) {
            readBase(store, sh, who, g_ownAgain);
            g_baseRead = true, g_ownAgain = false;
        }
    }
    if (g_bodyDirty) g_rivals.clear();  // a slider moved: controls something else took back are tried again
    static double awayUntil = 0;  // what's left to put back isn't on the body now: looked for twice a second
    if ((anyBody(sh) && g_baseRead) || (!g_written[who].empty() && (!g_onlyAway || g_bodyDirty || now >= awayUntil)))
        applyBody(ped, sh, who, now), awayUntil = now + 0.5;
    // size: held every frame (the game puts its own back); back to the character's own once. Not before the
    // character's own size is known (it's the floor).
    const float own = sh.own > 0 ? sh.own : 1.f;
    sizeSeen(ped, sh, who, now);
    const float made = g_gameSize > 0 ? g_gameSize : own;
    // 1.3.9: smaller than 97% of what the game made them only once the hips can go down with it (the feet would hang over the
    // ground). In somebody's whole look the game made them that size, so there's nothing to wait for.
    const bool less = own * sh.size / 100.f < made * kMinSizePct / 100.f;
    const bool down = less && sh.stand && g_poseOk && g_poseWhy.empty() && !g_poseFault.load();
    if (own * sh.size / 100.f < made * 0.995f && sh.stand && (sh.ground <= 0 || !sh.sole.known())) learnGround(sh, who, now);
    const float least = down && sh.ground > 0 ? std::max(kLeastSize, own * kLeastPct / 100.f) : std::min(own, made) * kMinSizePct / 100.f;
    const float want = std::min(kMaxSize, std::max(std::min(least, own), own * sh.size / 100.f));
    sizeTick(game::shaped(), ped, sh, who, want, now);
    // (Jason's or Lucia's own size over somebody's look, picked by hand after theirs: written too, it isn't what the game made)
    if (sh.own > 0 && (std::fabs(want - own) > 1e-4f || (g_sizeWritten && std::fabs(made - own) > 0.002f))) {
        sizeSet(ped, want - 1.f);
        g_sizeWritten = true, g_setSize = g_wroteSize[who] = want;
    } else if (g_sizeWritten) {
        sizeSet(ped, made - 1.f);
        g_sizeWritten = false, g_setSize = g_wroteSize[who] = made;
    }
    static double lookAt = 0;  // 2.0.0 beta 7: on a ped of your own, what the sliders did, a moment after the last one moved
    if (who == OTHER && g_bodyDirty && anyBody(sh)) lookAt = now + 1.5;
    if (who != OTHER) lookAt = 0;
    if (lookAt > 0 && now >= lookAt) lookAt = 0, sayBody(ped, sh, who);
    const bool changed = g_bodyDirty || g_faceDirty || g_fitDirty || g_bounceDirty;
    g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = false;
    applyPose(ped, sh, now, changed);
#else
    (void)now;
#endif
}

void off() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (g_state > 0 && g_ped && g_pedWho >= 0) {
        if (const uintptr_t store = storeOf(g_ped))
            for (const auto& w : g_written[g_pedWho]) guardedSet(store, w.first, backTo(g_s[g_pedWho], w.first, wearlook::lookOn(game::shaped())));
        if (g_sizeWritten && g_s[g_pedWho].own > 0) sizeSet(g_ped, g_s[g_pedWho].own - 1.f);
        util::log("bodyshape: the character's own body put back");
    }
    for (auto& w : g_written) w.clear();
    g_sizeWritten = false;
    g_face.live.store(nullptr);
    g_bounce.live.store(nullptr);
    g_fit.live.store(nullptr);
    g_hlOff.store(0);
    g_ped = 0;
    g_pedWho = -1;
#endif
    if (g_dirtySave) {
        g_dirtySave = false;
        save();
    }
}

// Which bone of the one is which of the other: by number when both rigs are made the same, else the ones known by name.
#if defined(_WIN32) && defined(_MSC_VER)
namespace {
bool borrowBind(const Skel& f, const Skel& t, Borrow* B) {
    B->from = f.obj, B->to = t.obj, B->nFrom = f.n, B->nTo = t.n, B->n = 0;
    std::vector<int16_t> pf(f.n0), pt(t.n0);
    for (uint32_t i = 0; i < f.n0; ++i) pf[i] = int16_t(parentOf(f, int(i)));
    for (uint32_t i = 0; i < t.n0; ++i) pt[i] = int16_t(parentOf(t, int(i)));
    auto add = [&](int a, int b) {
        const int sa = slotOf(f, a), sb = slotOf(t, b);
        if (sa >= 0 && sb >= 0 && B->n < kBorrowMost) B->a[B->n] = int16_t(sa), B->b[B->n] = int16_t(sb), ++B->n;
    };
    const int spine = boneIndex(f.obj, "skel_spine0"), head = boneIndex(f.obj, "skel_head");
    const bool same = pf == pt && spine >= 0 && spine == boneIndex(t.obj, "skel_spine0") && head == boneIndex(t.obj, "skel_head") && boneIndex(f.obj, "skel_l_hand") == boneIndex(t.obj, "skel_l_hand");
    if (same) for (const int i : posecopy::upperBody(pf, spine, head)) add(i, i);
    else {
        std::vector<std::string> names = {"skel_spine0", "skel_spine1", "skel_spine2", "skel_spine3", "skel_neck0", "skel_neck1", "skel_neck2", "skel_head"};
        for (const char* side : {"l", "r"}) {
            for (const char* n : {"clavicle", "upperarm", "forearm", "hand"}) names.push_back(std::string("skel_") + side + "_" + n);
            for (int i = 0; i < 5; ++i) for (int k = 0; k < 4; ++k) names.push_back(util::fmt("skel_%s_finger%d%d", side, i, k));
        }
        for (const std::string& n : names) if (const int a = boneIndex(f.obj, n.c_str()), b = boneIndex(t.obj, n.c_str()); a >= 0 && b >= 0) add(a, b);
    }
    static double said = -100;
    if (util::now() - said > 20.0) said = util::now(), util::log("bodyshape: another's pose: %d bones from the waist up, %s (%u and %u bones, %d and %d posed)", B->n, same ? "the same rig" : "by name", f.n0, t.n0, f.n, t.n);
    return B->n >= 6;
}
}  // namespace
#endif
bool borrowPose(const Ped& from, const Ped& to, float weight, bool hook, Borrowed* s) {
#ifdef OBM_TEST
    if (simBorrow) return simBorrow(from, to, weight, s);
#endif
#if defined(_WIN32) && defined(_MSC_VER)
    if (!check() || !g_poseWhy.empty()) return s->why = g_state > 0 ? g_poseWhy : g_why, false;
    Skel f, t;
    if (!openSkel(uintptr_t(metaped::pedObject(from)), f) || !openSkel(uintptr_t(metaped::pedObject(to)), t) || f.obj == t.obj) return s->why = "no skeleton yet", false;
    float p[3], l[3], r[3];
    const auto hands = [&](const Skel& k, Borrowed::Hands* h) {
        if (!worldPos(k.obj, boneIndex(k.obj, "skel_pelvis"), p) || !worldPos(k.obj, boneIndex(k.obj, "skel_l_hand"), l) || !worldPos(k.obj, boneIndex(k.obj, "skel_r_hand"), r)) return false;
        h->hip = p[2], h->left = game::vec(l[0], l[1], l[2]), h->right = game::vec(r[0], r[1], r[2]);
        return true;
    };
    if (!hands(f, &s->theirs) || !hands(t, &s->yours)) return s->why = "its hands aren't found", false;
    static uint32_t tabF = 0, tabT = 0;
    static double next = 0;
    const double now = util::now();
    if (hook) {
        if (!g_poseOk) {
            if (now < g_poseRetryAt) return s->why = "the pose hook waits", true;
            const std::string why = installHook(H_POSE);
            if (!why.empty()) {
                g_poseRetryAt = now + 2.0;
                if (++g_poseTries >= 4 || why.find("stayed inside") == std::string::npos) g_poseWhy = why;
                return s->why = why, true;
            }
            attach(H_POSE, &poseCallback);
            g_poseOk = true;
        }
        const Borrow* B = g_borrow.live.load();
        if (now >= next && (!B || B->from != f.obj || B->to != t.obj || B->nFrom != f.n || B->nTo != t.n || tabF != tableOf(f) || tabT != tableOf(t))) {
            next = now + 0.1;  // (a set a pose thread still reads isn't the one being filled)
            Borrow* fresh = g_borrow.fresh();
            tabF = tableOf(f), tabT = tableOf(t);
            g_borrow.live.store(borrowBind(f, t, fresh) ? fresh : nullptr, std::memory_order_release);
        }
    }
    g_borrowWeight.store(weight);
    s->seen = g_borrowSeen.load(), s->done = g_borrowDone.load(), s->faults = g_borrowFault.load();
    return true;
#else
    (void)from, (void)to, (void)weight, (void)hook;
    return s->why = "not here", false;
#endif
}
void borrowOver() {
#if defined(_WIN32) && defined(_MSC_VER)
    g_borrowWeight.store(0.f);
    g_borrow.live.store(nullptr);
#endif
}

void standAside() {
#if defined(_WIN32) && defined(_MSC_VER)
    g_face.live.store(nullptr);
    g_bounce.live.store(nullptr);
    g_fit.live.store(nullptr);
    g_hlOff.store(0);
    g_ped = 0;  // the next tick reads the body afresh
#endif
}
void shutdown(bool processExit) {
#if defined(_WIN32) && defined(_MSC_VER)
    // DllMain: no game calls. The stubs stay (they're never freed); only our callbacks go, once no thread is inside
    // them. When the whole game is exiting its other threads are gone already: nothing to wait for.
    g_face.live.store(nullptr);
    g_bounce.live.store(nullptr);
    g_fit.live.store(nullptr);
    g_hlOff.store(0);
    g_borrow.live.store(nullptr);
    if (g_state > 0) detachAll(!processExit);
#else
    (void)processExit;
#endif
}

// ============================================================================================
//  The menu: Wardrobe > Body Shape
// ============================================================================================
namespace {
void refreshWho() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (check()) g_who = playedWho();
#else
    g_who = session::story() || game::lent() ? int(OTHER) : g_simOn ? g_simWho : -1;
#endif
}
std::string status() {
    std::string why;
    if (!supported(&why)) return why;
    refreshWho();
    if (g_who < 0) return "Not on this ped";
    return whoName(g_who);
}
bool usable(std::string* why) {
    if (!supported(why)) return false;
    refreshWho();
    if (g_who < 0) {
        if (why) *why = "The sliders work on Jason, Lucia, and people you became in story mode. Not on this one.";
        return false;
    }
    return true;
}
// A page that can't shape anything says why, and nothing else.
bool header(ui::Menu& m) {
    std::string why;
    if (usable(&why)) return true;
    m.info("Not Available", why, [why] { return i18n::tr(why); });
    return false;
}
float avgOf(const Shape& s, int kind) {
    float sum = 0;
    int n = 0;
    for (int i = 0; i < NC; ++i)
        if (kControls[i].kind == kind) sum += s.body[i], ++n;
    return n ? sum / n : 0.f;
}
void setAll(Shape& s, int kind, float v) {
    for (int i = 0; i < NC; ++i)
        if (kControls[i].kind == kind) s.body[i] = v;
}
// The body controls the character's body has (a man's body has no breast controls, say).
std::set<uint32_t> presentControls() {
    std::set<uint32_t> out;
#if defined(_WIN32) && defined(_MSC_VER)
    if (!check() || g_coreFault.load()) return out;
    if (const uintptr_t store = storeOf(uintptr_t(pedObject()))) {
        dofsOf(store, g_dofs);
        for (const Dof& d : g_dofs) out.insert(d.id);
    }
#endif
    return out;
}
float rnd(float lo, float hi) { return lo + (hi - lo) * float(rand() % 10001) / 10000.f; }
float snap(float v, float step) { return std::round(v / step) * step; }

void randomBody(Shape& s) {
    const float fat = rnd(-45.f, 70.f), mus = rnd(-10.f, 60.f);
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        if (c.group == G_ANATOMY) continue;  // never at random
        if (c.kind == 1) s.body[i] = snap(fat + rnd(-15.f, 15.f), 5.f);
        else if (c.kind == 2) s.body[i] = snap(mus + rnd(-12.f, 12.f), 5.f);
        else s.body[i] = snap(c.less ? rnd(-40.f, 45.f) : rnd(-15.f, 50.f), 5.f);
    }
}
void randomFace(Shape& s) {
    for (int i = 0; i < NF; ++i) s.face[i] = kFace[i].random ? snap(rnd(-60.f, 60.f), 5.f) : 0.f;
}

void bodyMoved() {
    if (g_written[g_who == JASON ? JASON : g_who == OTHER ? OTHER : LUCIA].empty()) g_ownAgain = true;
    g_bodyDirty = true;
    touch();
}
// The lowest a slider with a "more" input only goes on a body that has OWN of it: to none.
float lowestOf(float own) { return -std::min(50.f, std::max(0.f, std::floor(own * 20.f + 0.5f) * 5.f)); }
void groupPage(ui::Menu& m, int g) {
    if (!header(m)) return;
    Shape& s = cur();
    const std::set<uint32_t> have = presentControls();  // empty: not known (no game, loading): every row shows
    PedBody body;
    if (g_who == OTHER) playedBody(&body);
    // fat and muscle first, then the shape sliders, each under a title bar (a part with only one kind has none)
    const auto shown = [&](int i, bool shape) { return kControls[i].group == g && (kControls[i].kind == 0) == shape && (have.empty() || have.count(kControls[i].more)); };
    bool both[2] = {false, false};
    for (int i = 0; i < NC; ++i) both[0] = both[0] || shown(i, false), both[1] = both[1] || shown(i, true);
    const bool bars = both[0] && both[1];
    for (int j = 0; j < 2 * NC; ++j) {
        const int i = j % NC;
        if (bars && i == 0) m.section(j ? "Shape and size" : "Fat and muscle");
        if (!shown(i, j >= NC)) continue;
        const Control& c = kControls[i];
        const bool pair = c.less != 0;
        std::string desc = c.kind == 1 ? "More (right) or less (left) fat here than the character has. Body Fat "
                                         "moves this with the rest."
                         : c.kind == 2 ? "Muscle here: right is more. Body Muscle moves it with the rest."
                         : pair ? "Right is more, left is less than the character's own."
                                : "Right is more than the character's own.";
        if (c.group == G_ANATOMY) desc = std::string(c.key) == "anatomy_shape4" ? "Right leans it one way, left the other, from his own."
                                         : "Right is more, left is less than his own.";
        float lo = std::string(c.key) == "anatomy_size" ? -25.f : pair ? -100.f : -50.f;
        if (g_who == OTHER && c.group != G_ANATOMY) {  // 2.0.0 beta 7: as far down as this body goes, never a slider that does nothing
            const auto own = body.controls.find(c.more);
            if (own != body.controls.end() && !(pair && (have.empty() || have.count(c.less)))) {
                lo = lowestOf(own->second);
                desc = lo < 0 ? util::fmt("Right is more, left is less. This body has %.0f%% of it, so left stops there: that's none.", double(-lo))
                              : std::string("Right is more. This body has none of it to take away, so there's no less.");
            }
        }
        m.real(c.label, &s.body[i], lo, 150.f, 5.f, "%+.0f%%", desc, bodyMoved).exp();
    }
    if (bars) m.section("Start over");
    m.action("Reset This Page", "Every slider on this page back to the character's own.", [g] {
        Shape& s = cur();
        for (int i = 0; i < NC; ++i)
            if (kControls[i].group == g) s.body[i] = 0;
        g_bodyDirty = true;
        touch();
        ui::refresh();
    });
}

void facePage(ui::Menu& m, int sect) {
    if (!header(m)) return;
    Shape& s = cur();
    int meshed = 0;
    for (int i = 0; i < NF; ++i) {
        if (kFace[i].section != sect) continue;
        if (g_who == OTHER && kFace[i].kind == F_MESH) { ++meshed; continue; }  // facemesh.cpp knows Jason's and Lucia's own heads only
        m.real(kFace[i].label, &s.face[i], -100.f, 100.f, 5.f, "%+.0f%%", "Right is more, left is less. 0 is the character's own.",
               [] { g_faceDirty = true; touch(); }).exp();
    }
    if (meshed) m.info("Only on Jason or Lucia", "The nose, lips and brow sliders reshape Jason's or Lucia's own head, so they do nothing on this person.").na();
}
}  // namespace

int faceMenu() { return g_faceMenu; }
// 1.3.3: a head-model slider of the lead's (1 Jason, 0 Lucia), -1 .. 1 (facemesh.cpp)
float meshFace(int lead, const char* key) {
    load();
    if (lead != 0 && lead != 1) return 0.f;
    const Shape& s = g_s[lead == 1 ? JASON : LUCIA];
    for (int i = 0; i < NF; ++i)
        if (kFace[i].kind == F_MESH && !strcmp(kFace[i].key, key)) return std::max(-1.f, std::min(1.f, s.face[i] / 100.f));
    return 0.f;
}
int buildMenu() {
    load();
    const int firstPage = ui::menuCount();  // every page made here keeps its values in bodyshape.ini, not Remember Options
    g_root = ui::create("Body Shape", "body_shape");
    for (int g = 0; g < G_COUNT; ++g) {
        g_groupMenu[g] = ui::create(kGroupName[g]);
        ui::get(g_groupMenu[g]).rebuild = [g](ui::Menu& m) { groupPage(m, g); };
    }
    g_faceMenu = ui::create("Face Shape");
    for (int f = 0; f < S_COUNT; ++f) {
        g_faceSect[f] = ui::create(kFaceSection[f]);
        ui::get(g_faceSect[f]).rebuild = [f](ui::Menu& m) { facePage(m, f); };
    }
    ui::get(g_faceMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        static const char* const desc[S_COUNT] = {"Head width, height and depth, the back of the head.", "Jaw and chin: size, width, forward, height.",
                                                  "Cheek fullness, out, height.", "Eye size, spacing, height and depth; iris and pupil size.",
                                                  "Nose width, length, tip height, bridge, bridge width (on Jason's and Lucia's own face).",
                                                  "Lip fullness, mouth width and height (on Jason's and Lucia's own face).",
                                                  "Brow height and brow ridge (on Jason's and Lucia's own face).",
                                                  "Ear size, out, height; earlobes, ear tips.", "Teeth size, throat, neck sides."};
        for (int f = 0; f < S_COUNT; ++f) m.link(kFaceSection[f], g_faceSect[f], desc[f]);
        m.action("Random Face", "A random face shape (again for another one).", [] { randomFace(cur()); g_faceDirty = true; touch(); ui::refresh(); }).exp();
        m.action("Reset Face", "Every face slider back to the character's own.", [] {
            for (float& v : cur().face) v = 0;
            g_faceDirty = true;
            touch();
            ui::refresh();
        });
    };
    g_fitMenu = ui::create("Clothes Fit");
    ui::get(g_fitMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        Shape& s = cur();
        for (int i = 0; i < NFIT; ++i)
            m.real(kFit[i].label, &s.fit[i], kFit[i].lo, kFitHi, 0.5f, "%+.1f cm", kFit[i].desc, [] { g_fitDirty = true; touch(); }).exp();
        m.action("Reset Clothes Fit", "Everything back to the game's own fit.", [] {
            for (float& v : cur().fit) v = 0;
            g_fitDirty = true;
            touch();
            ui::refresh();
        });
    };
    g_bounceMenu = ui::create("Bounce");
    ui::get(g_bounceMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        Shape& s = cur();
        for (int i = 0; i < 4; ++i)
            m.real(kBounce[i].label, &s.bounce[i], 0.f, kBounce[i].hi, i < 2 ? 10.f : 5.f, "%.0f%%", kBounce[i].desc, [] { g_bounceDirty = true; touch(); }).exp();
        m.action("Bounce Off", "Back to the game's own motion.", [] {
            Shape& s = cur();
            for (int i = 0; i < 4; ++i) s.bounce[i] = kBounce[i].def;
            g_bounceDirty = true;
            touch();
            ui::refresh();
        });
    };
    ui::get(g_root).rebuild = [](ui::Menu& m) {
        m.info("Character", "Body Shape works on the story character you play. Jason and Lucia keep separate "
                            "settings, put back every time you play them.", [] { return i18n::tr(status()); });
        if (!header(m)) return;
        Shape& s = cur();
        g_macro[0] = avgOf(s, 1);
        g_macro[1] = avgOf(s, 2);
        m.real("Body Fat", &g_macro[0], -100.f, 120.f, 5.f, "%+.0f%%", "More (right) or less (left) fat everywhere "
                                                                       "at once. The pages below fine-tune each "
                                                                       "part.",
               [] { setAll(cur(), 1, g_macro[0]); bodyMoved(); }).exp();
        m.real("Body Muscle", &g_macro[1], -40.f, 120.f, 5.f, "%+.0f%%", "Muscle on every body part at once. The pages below fine-tune each part.",
               [] { setAll(cur(), 2, g_macro[1]); bodyMoved(); }).exp();
        const float own = s.own > 0 ? s.own : 1.f;
        const float maxPct = std::floor(kMaxSize / own * 100.f);
        m.real("Body Size", &s.size, std::min(kMinSizePct, s.size), maxPct, 1.f, "%.0f%%", "The whole body's size, as a share of the "
                                                                   "character's own (100%). By hand it goes at most 3% "
                                                                   "smaller; a swap can make you as short as they are.",
               [] { g_bodyDirty = true; touch(); }).exp();
        m.toggle("Stand Straight When Taller", &s.stand, "A taller body stands on bent knees in this game, and a shorter one "
                 "off the ground. This moves the hips and straightens the legs so the feet stay on the ground.", [] { g_bodyDirty = true; touch(); }).exp();
        const std::set<uint32_t> have = presentControls();
        for (int g = 0; g < G_COUNT; ++g) {
            if (g == G_ANATOMY && !have.empty() && !have.count(0x3CE12C84u)) continue;  // only on a body that has them
            m.link(kGroupName[g], g_groupMenu[g], kGroupDesc[g]);
        }
        m.link("Face Shape", g_faceMenu, "Head, jaw, chin, cheeks, eyes, ears, teeth and neck.");
        m.link("Clothes Fit", g_fitMenu, "Clothes further from the body or closer, in centimetres; shoulder width and arm length.");
        m.link("Bounce", g_bounceMenu, "Breast and butt bounce, softness and settling.");
        m.action("Random Body", "A random body: fat, muscle and shape (again for another one).", [] {
            randomBody(cur());
            g_bodyDirty = true;
            touch();
            ui::refresh();
        }).exp();
        m.action("Reset Body", "Every body slider and the size back to the character's own (face, fit and bounce stay).", [] {
            Shape& s = cur();
            for (float& v : s.body) v = 0;
            s.size = 100.f;
            g_bodyDirty = true;
            touch();
            ui::refresh();
        });
        m.action("Reset Everything", "Body, size, face, clothes fit and bounce all back to the character's own.", [] {
            Shape& s = cur();
            const auto base = s.base;
            const float own = s.own;
            s = Shape{};
            s.base = base, s.own = own;
            g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = true;
            touch();
            ui::refresh();
            util::notify("Body Shape: %s's own body is back", i18n::tr(whoName(g_who)).c_str());
        });
    };
    for (int id = firstPage; id < ui::menuCount(); ++id) ui::get(id).remember = false;
    return g_root;
}

// Reset the engine (0.12.0, #101): both characters' body, size, face, fit and bounce back to their own, saved at once.
void resetAll() {
    for (Shape& s : g_s) {
        const auto base = s.base;
        const auto lent = s.lent;
        const auto real = s.real;
        const float own = s.own;
        s = Shape{};
        s.base = base, s.lent = lent, s.real = real, s.own = own;
    }
    g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = true;
    g_dirtySave = true;
    g_saveAt = util::now();
}


// ---- Services for addons (0.14.1): obm.bodyshape.get and obm.bodyshape.set (addons.cpp) --------------------
// A character's whole shape as JSON: what the Body Shape pages set (body, size, face, fit, bounce, standing), never the
// character's own values (base.*, own_size). Setting one replaces the whole shape, as a preset does; what's left out is
// the default. who: "jason", "lucia", or "" for the character played. UI fiber.
namespace {
int serviceWho(const std::string& who) {
    if (who == "jason") return JASON;
    if (who == "lucia") return LUCIA;
    if (who == "ped") return OTHER;
#if defined(_WIN32) && defined(_MSC_VER)
    return playedWho();
#else
    return session::story() || game::lent() ? int(OTHER) : g_simOn ? g_simWho : -1;  // the simulator's character (simSet)
#endif
}
}  // namespace
#ifdef OBM_TEST
std::string testEvery(int w, float add) {  // every slider of the pages moved (add 0: only read), as text
    Shape& s = g_s[w];
    std::string out;
    auto one = [&](float& v, float lo, float hi, int i) {
        if (add != 0) v = std::min(hi, std::max(lo, add + float(i % 7)));
        out += util::fmt("%g;", double(v));
    };
    for (int i = 0; i < NC; ++i) one(s.body[i], -100.f, 100.f, i);
    for (int i = 0; i < NF; ++i) one(s.face[i], -100.f, 100.f, i);
    for (int i = 0; i < NFIT; ++i) one(s.fit[i], kFit[i].lo, kFitHi, i);
    for (int i = 0; i < 4; ++i) one(s.bounce[i], 0.f, kBounce[i].hi, i);
    one(s.size, 98.f, 110.f, 90);
    if (add != 0) s.stand = add < 0;
    return out + (s.stand ? "stand" : "bend");
}
#endif
bool serviceGet(const std::string& whoName, json::Value* out, std::string* why) {
    load();
    const int w = serviceWho(whoName);
    if (w < 0) {
        *why = "the sliders don't work on who you are now";
        return false;
    }
    const Shape& s = g_s[w];
    json::Value v = json::Value::object(), body = json::Value::object(), face = json::Value::object(),
                fit = json::Value::object(), bounce = json::Value::object();
    for (int i = 0; i < NC; ++i) if (s.body[i] != 0) body.set(kControls[i].key, json::Value::number(s.body[i]));
    for (int i = 0; i < NF; ++i) if (s.face[i] != 0) face.set(kFace[i].key, json::Value::number(s.face[i]));
    for (int i = 0; i < NFIT; ++i) if (s.fit[i] != 0) fit.set(kFit[i].key, json::Value::number(s.fit[i]));
    for (int i = 0; i < 4; ++i) bounce.set(kBounce[i].key, json::Value::number(s.bounce[i]));
    v.set("who", json::Value::string(whoKey(w)));
    v.set("body", std::move(body));
    v.set("size", json::Value::number(s.size));
    v.set("face", std::move(face));
    v.set("fit", std::move(fit));
    v.set("bounce", std::move(bounce));
    v.set("stand", json::Value::boolean(s.stand));
    *out = std::move(v);
    return true;
}
bool serviceSet(const std::string& whoName, const json::Value& in, std::string* why) {
    load();
    const int w = serviceWho(whoName);
    if (w < 0) {
        *why = "the sliders don't work on who you are now";
        return false;
    }
    if (in.type != json::Value::Object) {
        *why = "the shape isn't a JSON object";
        return false;
    }
    auto num = [](const json::Value* group, const char* key, float def, float lo, float hi) {
        const json::Value* x = group ? group->get(key) : nullptr;
        const float f = x && x->type == json::Value::Number && std::isfinite(x->num) ? float(x->num) : def;
        return std::min(hi, std::max(lo, f));
    };
    Shape& s = g_s[w];
    const json::Value *body = in.get("body"), *face = in.get("face"), *fit = in.get("fit"), *bounce = in.get("bounce");
    for (int i = 0; i < NC; ++i) s.body[i] = num(body, kControls[i].key, 0.f, -100.f, 150.f);
    s.size = num(&in, "size", 100.f, kLeastPct, 200.f);
    for (int i = 0; i < NF; ++i) s.face[i] = num(face, kFace[i].key, 0.f, -100.f, 100.f);
    for (int i = 0; i < NFIT; ++i) s.fit[i] = num(fit, kFit[i].key, 0.f, kFit[i].lo, kFitHi);
    for (int i = 0; i < 4; ++i) s.bounce[i] = num(bounce, kBounce[i].key, kBounce[i].def, 0.f, kBounce[i].hi);
    s.stand = in.flag("stand", true);
    g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = true;
    touch();
    ui::refresh();
    util::log("bodyshape: %s's whole shape set by an addon", whoName.empty() ? "the played character" : whoName.c_str());
    return true;
}

// Outfit & Body Manager (vendored change, 1.1.0): Body Swap's match. Another ped's body controls and size are read, and
// the played character's sliders set to come as close to them as the body controls allow (a body that only comes with
// someone's whole look, matched on your own body). bodyText / setBodyText keep the sliders from before, for the way back.
std::function<bool(const Ped&, PedBody*)> simBody;  // the menu test: the body of a stand-in ped
bool readPedBody(const Ped& p, PedBody* out) {
    *out = PedBody{};
#if defined(_WIN32) && defined(_MSC_VER)
    if (!check() || g_coreFault.load()) return false;
    const uintptr_t ped = uintptr_t(metaped::pedObject(p));
    if (!ped) return false;
    std::vector<Dof> v;
    dofsOf(storeOf(ped), v);
    for (const Dof& d : v)
        if (d.has && ours(d.id)) out->controls[d.id] = std::min(kCtlMax, std::max(kCtlMin, d.value));
    const float s = sizeNow(ped);
    if (s > 0.8f && s < 1.3f) out->size = s;
    // 1.3.9: and where the ground is under them, when they stand there (a hidden ped doesn't)
    float z = 0;
    if (!(p == game::shaped()) && ENTITY::IS_ENTITY_VISIBLE(p) && out->size > 0 && groundUnder(p, &z)) {
        g_seenGround = {z, out->size, util::now()};
        util::log("bodyshape: they stand %.2f m tall by the game's measure, size %.3f, ground %.3f under them", PED::_GET_PED_HEIGHT(p), out->size, z);
    }
#else
    if (!g_simOn || !game::exists(p)) return false;
    if (simBody && simBody(p, out)) return true;
    // the simulator: a body a little fuller in the chest and hips than the character's own, a little taller
    for (const Control& c : kControls)
        if (!strcmp(c.key, "breast_size") || !strcmp(c.key, "hip_width")) out->controls[c.more] = 0.3f;
    out->size = 1.0f;
#endif
    return !out->controls.empty() || out->size > 0;
}
namespace {
// The slider that makes a body with these own values look like D in control i, as matchBody sets it. False: D doesn't have it.
bool matchPct(int i, const PedBody& d, const std::function<float(uint32_t)>& baseOf, float* pct) {
    const Control& c = kControls[i];
    if (!strcmp(c.key, "hip_height")) return false;  // moves the legs' joints: bent knees on another skeleton (1.1.0 test 4)
    const auto m = d.controls.find(c.more);
    if (m == d.controls.end()) return false;  // they have no such control: yours stays
    float v = m->second - baseOf(c.more);
    if (c.less) {
        const auto l = d.controls.find(c.less);
        if (l != d.controls.end()) v -= l->second - baseOf(c.less);
    }
    *pct = std::min(150.f, std::max(c.less ? -100.f : -50.f, std::round(v * 100.f * kMatchStrength)));
    if (std::fabs(*pct) < 2.f) *pct = 0.f;
    return true;
}
}  // namespace
int matchBody(const PedBody& d, const std::string& whoName_) {
    load();
    const int who = serviceWho(whoName_);
    const bool played = who == serviceWho("");  // its own values are only read off the character on screen
    if (who < 0) return -1;
    Shape& sh = g_s[who];
#if defined(_WIN32) && defined(_MSC_VER)
    if (played && check() && !g_coreFault.load()) {
        if (const uintptr_t ped = uintptr_t(pedObject())) {
            // the character's own values, if not known yet and nothing of ours is written on them
            if ((ped != g_ped || g_written[who].empty()) && !anyBody(sh))
                if (const uintptr_t store = storeOf(ped)) readBase(store, sh, who), g_baseRead = ped == g_ped && who == g_pedWho;
            if (sh.own <= 0 && !g_sizeWritten) {
                const float s = who != OTHER && wearlook::lookOn(game::shaped()) ? kOwnSize[who] : sizeNow(ped);
                if (s > 0.8f && s < 1.25f) sh.own = s;
            }
            // 1.3.9: where the ground is: under the very person when they were read standing there, else under the character themselves
            float z = 0;
            if (g_seenGround.ground > 0 && util::now() - g_seenGround.at < 90.0 && std::fabs(g_seenGround.size - d.size) < 0.002f) sh.ground = g_seenGround.ground;
            else if (sh.own > 0 && !g_sizeWritten && std::fabs(sizeNow(ped) - sh.own) < 0.002f && groundUnder(game::shaped(), &z)) sh.ground = z;
        }
    }
#endif
    auto baseOf = [&](uint32_t id) { auto it = sh.base.find(id); return it != sh.base.end() ? it->second : 0.f; };
    int moved = 0;
    for (int i = 0; i < NC; ++i) {
        float pct = 0;
        if (!matchPct(i, d, baseOf, &pct)) continue;
        if (pct != sh.body[i]) ++moved;
        sh.body[i] = pct;
    }
    sh.oldSize = false;
    // Their size. 1.3.9 (Nate: "im not same hight", "try and see if we can get the hight properly on a swap without the bent knees"):
    // all of it, larger or smaller. It was left out when larger (bent knees, 1.1.0 test 4) and stopped at 97% when smaller (feet off
    // the ground): the hips now go up or down with it (standing.h).
    {
        const float before = sh.size;
        if (d.size > 0.f && sh.own > 0.f) {
            sh.size = std::min(kMaxSize / sh.own * 100.f, std::max(kLeastPct, std::round(d.size / sh.own * 1000.f) / 10.f));
            if (std::fabs(sh.size - 100.f) < 0.5f) sh.size = 100.f;
            else sh.stand = true;
        } else if (sh.size < 100.f)
            sh.size = 100.f;
        if (sh.size != before) ++moved;
        util::log("bodyshape: sizes: theirs %.3f, %s's own %.3f: %.1f%%", double(d.size), whoName(who), double(sh.own), double(sh.size));
    }
    g_bodyDirty = true;
    touch();
    ui::refresh();
    util::log("bodyshape: %s's body matched to another's (%zu controls read, %d values changed)", whoName(who), d.controls.size(), moved);
    return moved;
}
// 1.3.9: up to now the height of a swap stopped at 97% (somebody shorter) or at 100% (somebody taller). Kept in bodyshape.ini, that
// went on again with every load, in a swap put on long before: the size the person has, from the shape kept with the swap, goes in its
// place, once. size: theirs (0: not known, or no swap on: only that it's been looked at). True when it changed something.
bool sizeOfSwap(float size, const std::string& whoName_) {
    load();
    const int who = serviceWho(whoName_);
    if (who < 0 || !g_s[who].oldSize) return false;
    Shape& sh = g_s[who];
    sh.oldSize = false;
    touch();
    const float was = sh.size;
    if (!(size > 0.8f && size < 1.25f) || (std::fabs(was - 97.f) > 0.05f && std::fabs(was - 100.f) > 0.05f)) return false;
    if (sh.own <= 0) sh.own = kOwnSize[who];
    float pct = std::min(kMaxSize / sh.own * 100.f, std::max(kLeastPct, std::round(size / sh.own * 1000.f) / 10.f));
    if (std::fabs(pct - 100.f) < 0.5f) pct = 100.f;
    if (std::fabs(pct - was) < 0.05f) return false;
    sh.size = pct;
    if (pct != 100.f) sh.stand = true;
    g_bodyDirty = true;
    ui::refresh();
    util::log("bodyshape: sizes: %s's swap was put on before heights were matched (%.1f%%): theirs is %.3f, %.1f%%", whoName(who), double(was), double(size), double(pct));
    return true;
}
float testOldSize(float was, float theirs) {  // the tests: Jason's size after sizeOfSwap, with WAS kept by an older version
    load();
    const Shape keep = g_s[JASON];
    g_s[JASON].size = was, g_s[JASON].own = 1.027f, g_s[JASON].oldSize = true;
    sizeOfSwap(theirs, "jason");
    const float is = sizeOfSwap(theirs, "jason") ? 0.f : g_s[JASON].size;  // (only once)
    g_s[JASON] = keep;
    return is;
}
std::string bodyText(const std::string& whoName_) {
    load();
    const int who = serviceWho(whoName_);
    if (who < 0) return "";
    const Shape& s = g_s[who];
    std::string out = util::fmt("size=%g", double(s.size));
    for (int i = 0; i < NC; ++i)
        if (s.body[i] != 0) out += util::fmt(";%s=%g", kControls[i].key, double(s.body[i]));
    return out;
}
// 2.0.0 beta 5: you became somebody else: their sliders start at their own body, and what was set on the one before is forgotten.
// same (beta 5.1): they're put on again over the very ped you are. Then what's known of that ped's own body, and what of ours is on
// it, stays: read again, a body with sliders on it would count as its own, and the sliders would go on top of themselves.
void newPed(bool same) {
    load();
    Shape s;
    if (same) {
        const Shape& was = g_s[OTHER];
        s.base = was.base, s.lent = was.lent, s.real = was.real, s.own = was.own, s.ground = was.ground, s.sole = was.sole;
    } else {
        g_written[OTHER].clear(), g_wroteSize[OTHER] = 0, g_baseRead = false;
    }
    g_s[OTHER] = s;
    g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = true;
}
// A size in percent of a lead's own (0 Lucia, 1 Jason) as a percentage of the ped's own size, and the other way round (toPed false).
float sizeAcross(float pct, int lead, float pedSize, bool toPed) {
    const float own = lead == 1 ? kOwnSize[JASON] : kOwnSize[LUCIA];
    if (!(pedSize > 0.8f && pedSize < 1.25f)) return 100.f;
    const float v = std::round((toPed ? pct * own / pedSize : pct * pedSize / own) * 10.f) / 10.f;
    return std::fabs(v - 100.f) < 1.5f ? 100.f : std::min(200.f, std::max(kLeastPct, v));
}
// 2.0.0 beta 5.1 (Hanna's log, 27 Dec 17:34: "why the hell are my boobs and butt twice as big now"): a lead's sliders count from Jason's
// or Lucia's own body, and after a swap they hold what makes that body the person's. Put as they were on a ped that is that person, they
// came on top of a body that has all of it already. So they're counted over between the two.
bool playedBody(PedBody* out) {  // the body of the ped you control without anything of ours on it
    if (!readPedBody(game::shaped(), out)) return false;
    const int who = serviceWho("");
    if (who < 0) return true;
    for (auto& c : out->controls)
        if (const auto own = g_s[who].base.find(c.first); own != g_s[who].base.end() && oursStill(g_written[who], c.first, c.second)) c.second = own->second;
    if (g_s[who].own > 0 && (g_sizeWritten || g_simOn)) out->size = g_s[who].own;
    return true;
}
namespace {
std::function<float(uint32_t)> valuesOf(const std::map<uint32_t, float>& v) {
    return [&v](uint32_t id) { const auto it = v.find(id); return it != v.end() ? it->second : 0.f; };
}
// The lead's own values: as they are, and as they are with the look off.
std::vector<std::map<uint32_t, float>> ownOfLead(int lead) {
    load();
    const Shape& s = g_s[lead == 1 ? JASON : LUCIA];
    std::vector<std::map<uint32_t, float>> v{s.base};
    if (!s.lent.empty()) {
        std::map<uint32_t, float> clean;
        for (const auto& b : s.base)
            if (!s.lent.count(b.first)) clean.insert(b);
        for (const auto& r : s.real) clean[r.first] = r.second;
        v.push_back(clean);
    }
    return v;
}
float sliderIn(const json::Value& body, int i) {
    const json::Value* x = body.get(kControls[i].key);
    return x && x->type == json::Value::Number && std::isfinite(x->num) ? std::min(150.f, std::max(-100.f, float(x->num))) : 0.f;
}
}  // namespace
// BODY: the sliders of a save made as a lead (0 Lucia, 1 Jason) with THEIRS on (the person's body it was matched to). The sliders that
// give PED, that person in the flesh, the body that was saved. When they aren't a match (they were set by hand over that person's own
// body) they're theirs as they are. sure: only when they clearly are one (a save from beta 5, made as the ped itself).
json::Value slidersToPed(const json::Value& body, const PedBody& theirs, const PedBody& ped, int lead, bool sure) {
    float all = 0;
    for (int i = 0; i < NC; ++i) all += std::fabs(sliderIn(body, i));
    float best = sure ? all * 0.35f : all - 5.f;
    std::map<uint32_t, float> base;
    bool match = false;
    for (const auto& own : ownOfLead(lead)) {
        float off = 0;
        for (int i = 0; i < NC; ++i) {
            float pct = 0;
            matchPct(i, theirs, valuesOf(own), &pct);
            off += std::fabs(sliderIn(body, i) - pct);
        }
        if (all > 0 && off < best) best = off, base = own, match = true;
    }
    if (!match) {
        if (all > 0) util::log("bodyshape: the save's body sliders (%.0f%% in all) were set over that person's own body: they go on as they are", all);
        return body;
    }
    json::Value out = json::Value::object();
    const auto from = valuesOf(base), to = valuesOf(ped.controls);
    float left = 0;
    for (int i = 0; i < NC; ++i) {
        const float s = sliderIn(body, i);
        if (s == 0) continue;
        const Control& c = kControls[i];
        if (!ped.controls.count(c.more)) { out.set(c.key, json::Value::number(s)); continue; }
        // what was on the lead: their own value and the slider, one input for more and one for less
        const bool pair = c.less && ped.controls.count(c.less);
        float v = from(c.more) + s / 100.f - to(c.more);
        if (pair) v -= from(c.less) - to(c.less);
        float pct = std::min(150.f, std::max(-100.f, std::round(v * 100.f)));
        if (std::fabs(pct) < 2.f) continue;
        out.set(c.key, json::Value::number(pct));
        left += std::fabs(pct);
    }
    util::log("bodyshape: the save's body sliders (%.0f%% in all) hold the shape of the person you are now: counted from their own body, %.0f%% are left", all, left);
    return out;
}
// And back, for a save made as a ped: what PED's sliders are on Jason or Lucia with that person's body matched on them (matchBody).
json::Value slidersToLead(const json::Value& body, const PedBody& ped, int lead) {
    const auto own = ownOfLead(lead).back();
    json::Value out = json::Value::object();
    for (int i = 0; i < NC; ++i) {
        float pct = 0;
        matchPct(i, ped, valuesOf(own), &pct);
        pct = std::min(150.f, std::max(-100.f, pct + sliderIn(body, i)));
        if (pct != 0) out.set(kControls[i].key, json::Value::number(pct));
    }
    return out;
}
void setBodyText(const std::string& text, const std::string& whoName_) {
    load();
    const int who = serviceWho(whoName_);
    if (who < 0 || text.empty()) return;
    Shape& s = g_s[who];
    for (float& v : s.body) v = 0.f;
    s.size = 100.f;
    for (const std::string& kv : util::split(text, ';')) {
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = kv.substr(0, eq);
        const float v = strtof(kv.c_str() + eq + 1, nullptr);
        if (!std::isfinite(v)) continue;
        if (k == "size") s.size = std::min(200.f, std::max(kLeastPct, v));
        for (int i = 0; i < NC; ++i)
            if (k == kControls[i].key) s.body[i] = std::min(150.f, std::max(-100.f, v));
    }
    g_bodyDirty = true;
    touch();
    ui::refresh();
}

#if defined(_WIN32) && defined(_MSC_VER)
// 1.3.3 (Nate's crash, 22 Dec): the pose hook over another mod's MinHook-style hook, and another's over ours, on a copy
// of the routine's first bytes in our own memory, run for real: both callbacks run and the routine returns as it should.
// tests/hookchain runs it on Windows (CI). 0 ok, else the step that failed (in `out`).
namespace {
volatile LONG g_testCb = 0;
void testCallback(uintptr_t) { InterlockedIncrement(&g_testCb); }
// A routine with the pose routine's 19 first bytes and an epilogue that undoes them: returns its first argument.
uint8_t* makeRoutine(uint8_t* at) {
    memcpy(at, kPoseRoutine.b, kPoseRoutine.n);
    const uint8_t tail[] = {0x48, 0x81, 0xC4, 0x28, 0x01, 0x00, 0x00, 0x5B, 0x5D, 0x5F, 0x5E, 0x41, 0x5C, 0x41, 0x5D, 0x41, 0x5E, 0x41, 0x5F, 0x89, 0xC8, 0xC3};
    memcpy(at + kPoseRoutine.n, tail, sizeof tail);
    return at;
}
// The other mod's hook, as MinHook writes it: jmp rel32 to a relay near the routine, the relay to its detour (which
// counts and goes on to its trampoline), the trampoline: the routine's first whole instructions (COPIED bytes), then back
// into the routine after them.
bool foreignHook(uint8_t* routine, uint8_t* work, volatile LONG* counter, const uint8_t* copied, size_t n, uint64_t then) {
    uint8_t* tramp = work + 0x100;
    memcpy(tramp, copied, n);
    uint8_t* p = tramp + n;
    p[0] = 0xFF, p[1] = 0x25, p[2] = p[3] = p[4] = p[5] = 0;
    memcpy(p + 6, &then, 8);
    uint8_t* det = work;  // lock inc dword [counter]; jmp [rip+0] tramp
    det[0] = 0xF0, det[1] = 0xFF, det[2] = 0x05;
    const int32_t rc = int32_t(reinterpret_cast<intptr_t>(const_cast<LONG*>(counter)) - reinterpret_cast<intptr_t>(det + 7));
    memcpy(det + 3, &rc, 4);
    det[7] = 0xFF, det[8] = 0x25, det[9] = det[10] = det[11] = det[12] = 0;
    const uint64_t t = reinterpret_cast<uint64_t>(tramp);
    memcpy(det + 13, &t, 8);
    const uint64_t relay = allocNear(reinterpret_cast<uintptr_t>(routine));
    if (!relay) return false;
    uint8_t r[14] = {0xFF, 0x25, 0, 0, 0, 0};
    const uint64_t d = reinterpret_cast<uint64_t>(det);
    memcpy(r + 6, &d, 8);
    memcpy(reinterpret_cast<void*>(relay), r, sizeof r);
    const int32_t rel = int32_t(int64_t(relay) - int64_t(reinterpret_cast<uint64_t>(routine) + 5));
    routine[0] = 0xE9;
    memcpy(routine + 1, &rel, 4);
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    return true;
}
}  // namespace
int patchHeld(uint64_t at, const uint8_t* bytes, size_t n) {
    Patch p;
    if (n > sizeof p.bytes) return -3;
    p.target = uintptr_t(at), p.n = n;
    memcpy(p.bytes, bytes, n);
    return patchCode(&p, 1);
}
int hookChainSelfTest(std::string* out) {
    auto fail = [out](int code, const std::string& why) { if (out) *out = why; return code; };
    const uintptr_t baseWas = g_base;
    auto* page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x4000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!page) return fail(1, "no memory");
    auto* counter = reinterpret_cast<volatile LONG*>(page + 0x3F00);
    using Fn = int (*)(int);
    std::string why;
    // 1. theirs first (as ViceHook's bone poses), then ours
    uint8_t* r1 = makeRoutine(page);
    if (!foreignHook(r1, page + 0x400, counter, kPoseRoutine.b, 6, reinterpret_cast<uint64_t>(r1) + 6)) return fail(2, "no relay memory");
    g_base = reinterpret_cast<uintptr_t>(r1) - kPoseRoutine.rva;
    g_sites[H_TEST].h = nullptr;
    SetEnvironmentVariableA(g_sites[H_TEST].env, nullptr);
    why = installHook(H_TEST);
    if (!why.empty()) return g_base = baseWas, fail(3, "over theirs: " + why);
    if (g_sites[H_TEST].h->mode != 1) return g_base = baseWas, fail(4, "over theirs: not the relay way");
    attach(H_TEST, &testCallback);
    g_testCb = 0, *counter = 0;
    const int a = reinterpret_cast<Fn>(r1)(42);
    if (a != 42 || g_testCb != 1 || *counter != 1)
        return g_base = baseWas, fail(5, util::fmt("over theirs: returned %d, ours ran %ld, theirs ran %ld", a, long(g_testCb), long(*counter)));
    InterlockedExchangePointer(&g_sites[H_TEST].h->cb, nullptr);
    // 2. ours first, then theirs over it (MinHook copies our jmp [rip+0] as a jump to our stub)
    uint8_t* r2 = makeRoutine(page + 0x1000);
    g_base = reinterpret_cast<uintptr_t>(r2) - kPoseRoutine.rva;
    g_sites[H_TEST].h = nullptr;
    SetEnvironmentVariableA(g_sites[H_TEST].env, nullptr);
    why = installHook(H_TEST);
    if (!why.empty()) return g_base = baseWas, fail(6, "ours first: " + why);
    attach(H_TEST, &testCallback);
    uint8_t jumpToStub[14] = {0xFF, 0x25, 0, 0, 0, 0};
    const uint64_t stub = reinterpret_cast<uint64_t>(g_sites[H_TEST].h->stub);
    memcpy(jumpToStub + 6, &stub, 8);
    if (!foreignHook(r2, page + 0x1400, counter, jumpToStub, 14, stub)) return g_base = baseWas, fail(7, "no relay memory");
    g_testCb = 0, *counter = 0;
    const int b = reinterpret_cast<Fn>(r2)(7);
    InterlockedExchangePointer(&g_sites[H_TEST].h->cb, nullptr);
    g_base = baseWas;
    g_sites[H_TEST].h = nullptr;
    if (b != 7 || g_testCb != 1 || *counter != 1)
        return fail(8, util::fmt("theirs over ours: returned %d, ours ran %ld, theirs ran %ld", b, long(g_testCb), long(*counter)));
    if (out) *out = "both orders: the routine returned, both hooks ran once";
    return 0;
}
#endif
}  // namespace bodyshape
