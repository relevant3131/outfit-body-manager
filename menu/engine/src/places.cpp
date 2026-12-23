// Outfit & Body Manager - what a piece outside the Wardrobe's lists is (1.3.9), from the name of the place it sits in.
//
// Nate, 1.3.9 test build: a cloned person's tattoo comes off in Wearing Now, but its row only showed two codes ("9AB1C4DE
// piece 87327A77"), between ten more like it. A piece's place (its category) is the joaat hash of the place's name, and the
// names follow a few patterns, so they can be found by hashing the pattern's words. Checked against the places of the
// game's 1,072 named people (ragetools/vi-data, peds.json): 512 of their 612 places had no name there. In his log:
//   9AB1C4DE = tattooarmuprlt (upper left arm): the tattoo. D45CC3CE = makeupfacefull: makeup.
//   E6DDD8D7 bodyshapebreastspacing, E52A2D00 bodyshapebreastchestvolume, 2F4A4518 bodyshapeweight, 5CD3731A
//   bodyshapeweightthigh, A0247E2D bodyshapeweightbreastchest, AF401FA6 bodyshapeweightobliques, 767601EE
//   bodyshapeweightbutt, 1BF7ABF8 bodyshapeupperthighwidth: the shape of the body the person was built with, not pieces.
//   C3F0FF7D: not found (136 people have it, women and men alike).
// Tattoo places are built from their pattern here, tattoo + where + (upr, lwr, ctr, full, frt, bck) + (lt, rt, rtlt), so one
// on a person nobody has looked at yet is named too: it finds 98 tattoo places on those people. The tattoos themselves
// have no name in the game's text (only the catalogue's do), so a row says where on the body it is.
// Nothing here changes what the engine does with a piece: metaped::name() and bodyPart() don't know these names.
#include "obm_engine.h"

#include <cstring>
#include <unordered_map>

namespace places {
namespace {
struct Word { const char* key; const char* label; };
// where a tattoo is ("tattoo" + key)
const Word kWhere[] = {
    {"arm", "arm"}, {"armsleeve", "arm sleeve"}, {"armshoulder", "shoulder"}, {"armelbow", "elbow"}, {"armforearm", "forearm"}, {"forearm", "forearm"},
    {"shoulder", "shoulder"}, {"elbow", "elbow"}, {"wrist", "wrist"}, {"hand", "hand"}, {"handfingers", "fingers"}, {"fingers", "fingers"}, {"handpalm", "palm"},
    {"leg", "leg"}, {"legsleeve", "leg sleeve"}, {"legthigh", "thigh"}, {"legcalf", "calf"}, {"legknee", "knee"}, {"legankle", "ankle"}, {"thigh", "thigh"},
    {"calf", "calf"}, {"knee", "knee"}, {"ankle", "ankle"}, {"foot", "foot"}, {"feet", "foot"}, {"hip", "hip"}, {"butt", "butt"}, {"groin", "groin"},
    {"pelvis", "pelvis"}, {"waist", "waist"}, {"torso", "torso"}, {"body", "body"}, {"chest", "chest"}, {"breast", "breast"}, {"sternum", "breastbone"},
    {"stomach", "stomach"}, {"belly", "belly"}, {"abdomen", "stomach"}, {"ribs", "ribs"}, {"side", "side"}, {"collar", "collarbone"}, {"back", "back"},
    {"backmid", "middle back"}, {"spine", "spine"}, {"neck", "neck"}, {"throat", "throat"}, {"head", "head"}, {"scalp", "scalp"}, {"face", "face"},
    {"faceforehead", "forehead"}, {"facebrow", "brow"}, {"facetemple", "temple"}, {"facecheek", "cheek"}, {"facejaw", "jaw"}, {"facechin", "chin"},
    {"facenose", "nose"}, {"facelip", "lip"}, {"facelips", "lips"}, {"faceeye", "eye"}, {"faceear", "ear"}, {"facemustache", "upper lip"},
};
const Word kPart[] = {{"", "%s"}, {"upr", "upper %s"}, {"lwr", "lower %s"}, {"ctr", "%s, center"}, {"full", "%s, all of it"}, {"frt", "%s, front"},
                      {"bck", "%s, back"}, {"uprctr", "upper %s, center"}, {"lwrctr", "lower %s, center"}};
const Word kSide[] = {{"", ""}, {"lt", "left"}, {"rt", "right"}, {"rtlt", "both"}, {"ltfrt", "left"}, {"rtfrt", "right"}, {"ltout", "left"}, {"rtout", "right"}};
// the shape of the body, part by part ("bodyshape" + key)
const Word kShape[] = {
    {"weight", "weight"}, {"weightneck", "weight, neck"}, {"weightshoulder", "weight, shoulders"}, {"weightback", "weight, back"},
    {"weightarmupper", "weight, upper arms"}, {"weightforearm", "weight, forearms"}, {"weightbreastchest", "weight, chest"}, {"weightbelly", "weight, belly"},
    {"weightobliques", "weight, sides"}, {"weighthipwidth", "weight, hips"}, {"weightbutt", "weight, butt"}, {"weightthigh", "weight, thighs"},
    {"weightcalf", "weight, calves"},
    {"muscle", "muscle"}, {"muscleneck", "muscle, neck"}, {"muscleshoulder", "muscle, shoulders"}, {"muscleback", "muscle, back"},
    {"musclearmupper", "muscle, upper arms"}, {"muscleforearm", "muscle, forearms"}, {"musclebreastchest", "muscle, chest"}, {"musclebelly", "muscle, belly"},
    {"muscleobliques", "muscle, sides"}, {"musclehipwidth", "muscle, hips"}, {"musclebutt", "muscle, butt"}, {"musclethigh", "muscle, thighs"},
    {"musclecalf", "muscle, calves"},
    {"breastspacing", "breast spacing"}, {"breastlift", "breast lift"}, {"breastchestvolume", "chest size"}, {"breastchestheight", "chest height"},
    {"upperthighwidth", "upper thigh width"}, {"hipheight", "hip height"}, {"bicepvolume", "biceps size"}, {"tricepvolume", "triceps size"},
};
// layers of the skin: key + _head, _body or _legs
const Word kSkin[] = {
    {"pigment_moles", "Moles"}, {"pigment_freckles", "Freckles"}, {"pigment_mottling", "Mottled skin"}, {"complexion_acne", "Acne"},
    {"complexion_blemish", "Blemishes"}, {"complexion_red", "Redness"}, {"complexion_eczema", "Eczema"}, {"complexion_leather", "Leathery skin"},
    {"complexion_stretchmarks", "Stretch marks"}, {"complexion_cellulite", "Cellulite"}, {"complexion_pockmarks", "Pockmarks"}, {"complexion_tired", "Tired skin"},
    {"complexion_blush", "Blush"}, {"complexion_bodyhair", "Body hair"}, {"environment_suntan", "Tan lines"}, {"environment_sunburn", "Sunburn"},
    {"environment_peeling", "Peeling skin"}, {"environment_wetness", "Wet skin"}, {"environment_mud", "Mud"}, {"environment_dirt", "Dirt"},
    {"blood", "Blood"}, {"corpseskintone", "Dead skin"}, {"corpseblemish", "Blemishes (dead skin)"}, {"corpsescars", "Scars (dead skin)"},
    {"corpselaceration", "Cuts (dead skin)"}, {"corpseslippage", "Loose skin (dead skin)"}, {"corpsemarbling", "Marbled skin (dead skin)"},
    {"corpsecapillaries", "Veins (dead skin)"}, {"corpsedrownedskin", "Drowned skin"}, {"bodypaint", "Body paint"}, {"scars", "Scars"}, {"bruise", "Bruises"},
};
const Word kSkinAt[] = {{"_head", "%s, face"}, {"_body", "%s, body"}, {"_legs", "%s, legs"}, {"_arms", "%s, arms"}};
struct Other { const char* key; const char* label; Kind kind; };
const Other kOther[] = {
    {"complexion_blackhead", "Blackheads", Kind::Skin}, {"makeupfacefull", "Makeup, whole face", Kind::Makeup}, {"makeupblush", "Makeup, blush", Kind::Makeup},
    {"makeuplashes", "Makeup, lashes", Kind::Makeup}, {"makeuplashescolor", "Makeup, lash color", Kind::Makeup}, {"makeupbrows", "Makeup, brows", Kind::Makeup},
    {"makeupbodyglitter", "Makeup, body glitter", Kind::Makeup}, {"toenails", "Toenails", Kind::Nails}, {"beardcolor", "Beard color", Kind::Brows},
    {"stubble", "Stubble", Kind::Brows}, {"stubblecolor", "Stubble color", Kind::Brows}, {"mustache", "Mustache", Kind::Brows},
    {"mustachecolor", "Mustache color", Kind::Brows}, {"chin", "Chin beard", Kind::Brows}, {"chincolor", "Chin beard color", Kind::Brows},
    {"bodyhair", "Body hair", Kind::Skin}, {"bodyhaircolor", "Body hair color", Kind::Skin}, {"leghair", "Leg hair", Kind::Skin},
    {"leghaircolor", "Leg hair color", Kind::Skin}, {"armpithair", "Armpit hair", Kind::Skin}, {"armpithaircolor", "Armpit hair color", Kind::Skin},
    {"chesthair", "Chest hair", Kind::Skin}, {"chesthaircolor", "Chest hair color", Kind::Skin}, {"genitalhair", "Pubic hair", Kind::Skin},
    {"genitalhaircolor", "Pubic hair color", Kind::Skin}, {"hairaccs", "Hair accessory", Kind::Item}, {"haircapscolor", "Shaved hair color", Kind::Skin},
    {"specs", "Glasses", Kind::Item}, {"tags", "Tag", Kind::Item}, {"teethaccs", "Teeth accessory", Kind::Item}, {"anklets", "Anklet", Kind::Item},
    {"braceletleft", "Bracelet, left", Kind::Item}, {"braceletright", "Bracelet, right", Kind::Item},
    {"bodychains", "Body chain", Kind::Item}, {"bodypiercings", "Body piercing", Kind::Item}, {"piercinginvearlobes", "Piercing, earlobes", Kind::Item},
    {"piercinginvlip", "Piercing, lip", Kind::Item}, {"piercinginvupearrt", "Piercing, right upper ear", Kind::Item}, {"towel", "Towel", Kind::Item},
    {"tapes", "Tape", Kind::Item}, {"medical", "Medical piece", Kind::Item}, {"wigs", "Wig", Kind::Item}, {"beltattachments", "Belt attachment", Kind::Item},
    // the person itself
    {"bodygenitals", "Body", Kind::Body}, {"genitals", "Body", Kind::Body}, {"bodynipples", "Body", Kind::Body}, {"tongue", "Tongue", Kind::Body},
    {"bodygenitals2", "Body", Kind::Body}, {"teethpresets", "Body", Kind::Body}, {"earpresets", "Body", Kind::Body}, {"hatpresets", "Body", Kind::Body},
    {"personalitypresets", "Body", Kind::Body},
};
std::string side(const char* s, const std::string& at) {
    if (!*s) return at;
    if (!strcmp(s, "both")) return at + ", both sides";
    return std::string(s) + " " + at;  // "upper left arm" is made below
}
const std::unordered_map<uint32_t, Place>& table() {
    static const std::unordered_map<uint32_t, Place> t = [] {
        std::unordered_map<uint32_t, Place> m;
        auto add = [&m](const std::string& key, const std::string& label, Kind k) { m.emplace(util::joaat(key.c_str()), Place{key, label, k}); };
        for (const Other& o : kOther) add(o.key, o.label, o.kind);
        for (const Word& w : kShape) add(std::string("bodyshape") + w.key, std::string("Body shape: ") + w.label, Kind::Shape);
        for (const Word& w : kSkin) {
            add(w.key, w.label, Kind::Skin);
            for (const Word& a : kSkinAt) add(std::string(w.key) + a.key, util::fmt(a.label, w.label), Kind::Skin);
        }
        for (const Word& w : kWhere)
            for (const Word& p : kPart)
                for (const Word& s : kSide)
                    add(std::string("tattoo") + w.key + p.key + s.key, "Tattoo: " + util::fmt(p.label, side(s.label, w.label).c_str()), Kind::Tattoo);
        return m;
    }();
    return t;
}
}  // namespace

const Place* find(uint32_t category) {
    const auto& t = table();
    const auto it = t.find(category);
    return it == t.end() ? nullptr : &it->second;
}
}  // namespace places
