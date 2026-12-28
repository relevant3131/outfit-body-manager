// Outfit & Body Manager 2.0.0 beta - Solace Hair Salon and Solace Tattoo Parlor: the logic with no game in it: a chair's seat, the views, the shelves.
// See salon.h; where a tattoo sits and how it's best seen is from the engine's pull request #446 by D-E-N-U (MIT licence, see menu/engine/LICENSE).
#include "salon.h"

#include <algorithm>
#include <map>

namespace studio {
namespace salon {
namespace {
constexpr float kDeg = 0.01745329252f;
constexpr int kPelvis = 56200, kNeck = 14283, kHead = 21030;  // bones, by the numbers PED::GET_PED_BONE_COORDS knows
constexpr int kUpperL = 37873, kUpperR = 46065, kForeL = 53675, kForeR = 54187, kHandL = 34606, kHandR = 22798;
constexpr int kThighL = 65478, kThighR = 6884, kCalfL = 55120, kCalfR = 43312, kFootL = 45454, kFootR = 33646;
Vector3 add(Vector3 a, Vector3 b, float k = 1.f) { return Vector3{a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }
float length(Vector3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
Vector3 unit(Vector3 a) { const float l = length(a); return l > 1e-4f ? Vector3{a.x / l, a.y / l, a.z / l} : Vector3{}; }
Vector3 cross(Vector3 a, Vector3 b) { return Vector3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot(Vector3 a, Vector3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
// The biggest part that's even, of the cells between LOW and HIGH: which cells are in it
std::vector<int> even(const std::vector<Cell>& g, float low, float high) {
    std::vector<int> best;
    std::vector<bool> seen(g.size());
    for (size_t s = 0; s < g.size(); ++s) {
        if (seen[s] || !g[s].hit || g[s].z < low || g[s].z > high) continue;
        std::vector<int> part{int(s)};
        seen[s] = true;
        for (size_t i = 0; i < part.size(); ++i) {
            const int c = part[i], x = c % kSide, y = c / kSide;
            for (const auto& d : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                const int nx = x + d.first, ny = y + d.second, n = ny * kSide + nx;
                if (nx < 0 || ny < 0 || nx >= kSide || ny >= kSide || seen[size_t(n)] || !g[size_t(n)].hit) continue;
                if (g[size_t(n)].z < low || g[size_t(n)].z > high || std::fabs(g[size_t(n)].z - g[size_t(c)].z) > 0.06f) continue;
                seen[size_t(n)] = true, part.push_back(n);
            }
        }
        if (part.size() > best.size()) best = part;
    }
    return best;
}
void middle(const std::vector<Cell>& g, const std::vector<int>& part, Seat* s) {
    for (const int c : part) s->x += g[size_t(c)].x, s->y += g[size_t(c)].y, s->z += g[size_t(c)].z;
    const float n = float(part.size());
    s->x /= n, s->y /= n, s->z /= n, s->cells = int(part.size());
}
}  // namespace

Seat seatOf(const std::vector<Cell>& g) {
    Seat s;
    if (g.size() != size_t(kSide * kSide)) return s;
    const std::vector<int> part = even(g, 0.32f, 0.85f);
    // smaller than 24 cm by 24 cm: an arm of it, or its foot
    const auto in = [&](int c) { return std::find(part.begin(), part.end(), c) != part.end(); };
    if (std::none_of(part.begin(), part.end(), [&](int c) {
            const int x = c % kSide;
            return x > 0 && x < kSide - 1 && in(c - 1) && in(c + 1) && in(c - kSide - 1) && in(c - kSide) && in(c - kSide + 1) && in(c + kSide - 1) && in(c + kSide) && in(c + kSide + 1);
        })) return s;
    middle(g, part, &s);
    float bx = 0, by = 0, most = 0;
    int n = 0;
    for (const Cell& c : g) if (c.hit && c.z > s.z + 0.22f && std::hypot(c.x - s.x, c.y - s.y) < 0.6f) bx += c.x - s.x, by += c.y - s.y, most = std::max(most, c.z), ++n;
    if (n && std::hypot(bx / float(n), by / float(n)) > 0.05f) s.facing = std::atan2(bx, -by);  // away from the back: forward is (-sin, cos)
    s.ok = true;
    return s;
}
Seat tableOf(const std::vector<Cell>& g) {
    Seat s;
    if (g.size() != size_t(kSide * kSide)) return s;
    const std::vector<int> part = even(g, 0.4f, 1.2f);
    if (part.size() < 40) return s;
    middle(g, part, &s);
    float x0 = 9, x1 = -9, y0 = 9, y1 = -9;
    for (const int c : part) {
        const Cell& k = g[size_t(c)];
        x0 = std::min(x0, k.x), x1 = std::max(x1, k.x), y0 = std::min(y0, k.y), y1 = std::max(y1, k.y);
    }
    s.facing = x1 - x0 > y1 - y0 ? 90.f * kDeg : 0.f;
    s.ok = true;
    return s;
}
Stand standFor(const Seat& s, float x, float y, float heading) {
    const float turn = heading - s.facing, c = std::cos(turn), k = std::sin(turn);  // the chair turned by TURN: its seat goes round with it
    return {x - (s.x * c - s.y * k), y - (s.x * k + s.y * c), turn};
}
Frame frameOf(Vector3 pelvis, Vector3 neck, Vector3 thighLeft, Vector3 thighRight) {
    Frame f;
    const Vector3 up = unit(add(neck, pelvis, -1.f)), across = add(thighLeft, thighRight, -1.f);
    const Vector3 left = unit(add(across, up, -dot(across, up)));
    if (length(up) < 0.5f || length(left) < 0.5f) return f;
    f.up = up, f.left = left, f.front = cross(left, up), f.ok = true;
    return f;
}
Shot shotOf(const View& v, Vector3 a, Vector3 b, const Frame& f, float turn, float far_) {
    Shot s;
    if (!f.ok || (a.x == 0 && a.y == 0) || (b.x == 0 && b.y == 0)) return s;
    s.target = add(a, add(b, a, -1.f), v.from == v.to ? 0.f : v.at);
    if (v.from == v.to) s.target = add(s.target, f.up, v.at);
    const float side = (v.side + turn) * kDeg, tilt = -v.tilt * kDeg;
    Vector3 to = add(add(Vector3{}, f.front, std::cos(side)), f.left, std::sin(side));
    to = unit(add(to, Vector3{0, 0, 1}, std::tan(tilt)));
    if (to.z > 0.9f) to = unit(add(to, f.up, -0.55f));   // from right above the picture has no upside: from a little towards the feet
    if (to.z < -0.35f) to.z = -0.35f, to = unit(to);     // never from under the floor
    s.pos = add(s.target, to, far_), s.ok = true;
    return s;
}

// ---- the views ----------------------------------------------------------------------------------------------------------------------
// The slot's own name says where it sits ("tattoo" and these, joaat): the part, lt / rt, then the side of it: out, inn, frt, bck.
std::string placeOf(uint32_t slot) {
    static const char* const kSlots[] = {
        "backupr", "backuprlt", "backuprrt", "backuprctr", "backmid", "backlwr", "backlwrctr", "backctr", "backfull", "torso", "torsort", "torsoctr", "torsofrt", "chestlt", "chestrt", "chestctr",
        "chestfull", "stomach", "stomachctr", "ribslt", "ribsrt", "hiplt", "hiprt", "collarfull", "collarctr", "necklt", "neckrt", "neckbck", "neckctr", "facebrowlt", "facetemplert",
        "facecheekbonelt", "facecheekbonert", "faceearltlwr", "faceearltbck", "faceearrtlwr", "faceearrtfrt", "armshoulderlt", "armshoulderrt", "armsleevelt", "armsleevert", "armuprltout",
        "armuprltfrt", "armuprltbck", "armuprrtout", "armuprrtinn", "armuprrtbck", "armuprbrt", "armuprart", "armelbowltbck", "armelbowrtbck", "armlwrrt", "armlwrltout", "armlwrltinn", "armlwrltbck",
        "armlwrrtout", "armlwrrtinn", "armlwrrtbck", "armlwrbrt", "armlwrart", "wristlt", "wristrt", "wristltfrt", "wristltbck", "wristltinn", "wristltout", "wristrtbck", "wristrtinn", "handlt",
        "handrt", "handthumbrt", "handfingerslt", "handfingersrt", "legsleevelt", "legsleevert", "legsleevertlt", "leguprrtlt", "leguprltfrt", "leguprltbck", "leguprltout", "leguprrtfrt",
        "leguprrtbck", "leguprrtout", "legkneelt", "legkneert", "legkneertlt", "legkneertbck", "leglwrlt", "leglwrrt", "leglwrltout", "leglwrltfrt", "leglwrltbck", "leglwrrtout", "leglwrrtinn",
        "leglwrrtbck", "ankleltout", "ankleltbck", "anklertout", "anklertinn", "feetlt", "armuprlt", "armuprrt", "armuprrtlt", "armelbowlt", "armelbowrt", "armlwrlt", "armlwrrtlt", "armsleevertlt",
        "handrtlt", "bodyupr", "bodylwr", "bodyrt", "bodyfull", "torsofull", "torsolt", "backlt", "backrt", "stomachlt", "stomachrt", "buttrt", "collarlt", "collarrt", "neckfull", "leguprlt",
        "leguprrt", "feetrt", "headfull", "headbck", "face", "facefull", "facelwr", "facelt", "facert", "faceforehead", "faceforeheadlt", "faceforeheadrt", "facebrowctr", "facebrowrt",
        "facetemplelt", "facetemplertlt", "facecheeklt", "facecheekrt", "facecheekrtlt", "facejawlt", "facejawrt", "facejawrtlt", "facechin", "faceearltfrt"};
    static const std::map<uint32_t, std::string> s_by = [] {
        std::map<uint32_t, std::string> m;
        for (const char* n : kSlots) m[util::joaat((std::string("tattoo") + n).c_str())] = n;
        return m;
    }();
    const auto at = s_by.find(slot);
    return at == s_by.end() ? std::string() : at->second;
}
namespace {
struct Side { bool right = false, left = false, both = false; };
Side sideOf(const std::string& n) {
    const auto has = [&n](const char* w) { return n.find(w) != std::string::npos; };
    const auto starts = [&n](const char* w) { return n.rfind(w, 0) == 0; };
    Side s;
    s.both = has("rtlt");
    if (n == "torsofrt" || (starts("arm") && !s.both && (has("brt") || has("art")))) return n == "torsofrt" ? Side{} : Side{true, false, false};
    s.right = !s.both && has("rt") && !(has("lt") && n.find("lt") < n.find("rt"));
    s.left = !s.both && !s.right && has("lt");
    return s;
}
std::string groupOf(const std::string& n) {  // the list of ours a place is in
    const auto starts = [&n](const char* w) { return n.rfind(w, 0) == 0; };
    if (n.empty()) return "";
    const Side s = sideOf(n);
    const std::string side = s.right ? "Right " : "Left ";
    if (starts("back")) return "Back";
    if (starts("arm") && s.both) return "Both Arms";
    if (starts("armsleeve")) return side + "Sleeve";
    if (starts("armshoulder") || starts("armupr")) return side + "Shoulder & Upper Arm";
    if (starts("arm")) return side + "Forearm & Elbow";
    if (starts("wrist") || starts("hand")) return "Hands & Wrists";
    if (starts("leg") || starts("ankle")) return s.both ? std::string("Both Legs") : side + "Leg";
    if (starts("feet")) return "Feet";
    if (starts("chest")) return "Chest";
    if (starts("stomach") || starts("ribs")) return "Stomach & Ribs";
    if (starts("torso") || starts("body")) return "Whole Torso";
    if (starts("hip") || starts("butt")) return "Hips & Butt";
    if (starts("collar") || starts("neck")) return "Neck & Collarbone";
    if (starts("face") || starts("head")) return "Face & Head";
    return "";
}
}  // namespace
View viewOf(const std::string& n) {
    const auto has = [&n](const char* w) { return n.find(w) != std::string::npos; };
    const auto starts = [&n](const char* w) { return n.rfind(w, 0) == 0; };
    const Side s = sideOf(n);
    const float k = s.right ? -1.f : 1.f;
    const bool one = s.left || s.right;
    if (starts("bodylwr")) return {kCalfR, kCalfL, 0.5f, 0.f, -8.f, 2.0f};
    if (starts("body")) return {kPelvis, kNeck, 0.45f, one ? k * 45.f : 0.f, -6.f, has("upr") ? 1.7f : 2.4f};
    if (starts("butt")) return {kPelvis, kNeck, 0.f, 180.f - k * 15.f, -8.f, 1.0f};
    if (starts("arm") && s.both) return {kPelvis, kNeck, 0.5f, 0.f, -6.f, 1.8f};
    if (starts("hand") && s.both) return {kPelvis, kNeck, 0.1f, 0.f, -20.f, 1.5f};
    if (starts("back")) return {kPelvis, kNeck, has("upr") ? 0.85f : has("lwr") ? 0.22f : has("full") ? 0.66f : 0.55f, 180.f - (one ? k * 15.f : 0.f), -6.f, has("full") ? 1.6f : 1.15f};
    if (starts("torso")) return {kPelvis, kNeck, 0.55f, one ? k * 25.f : 0.f, -6.f, 1.5f};
    if (starts("chest")) return {kPelvis, kNeck, 0.8f, one ? k * 15.f : 0.f, -6.f, has("full") ? 1.25f : 0.95f};
    if (starts("stomach")) return {kPelvis, kNeck, 0.3f, one ? k * 20.f : 0.f, -12.f, 1.0f};
    if (starts("ribs")) return {kPelvis, kNeck, 0.6f, k * 45.f, -4.f, 1.15f};
    if (starts("hip")) return {kPelvis, kNeck, 0.05f, k * 55.f, -10.f, 1.0f};
    if (starts("collar")) return {kPelvis, kNeck, 0.95f, one ? k * 20.f : 0.f, -8.f, 0.9f};
    if (starts("neck")) return {kNeck, kHead, 0.3f, has("bck") ? 180.f : one ? k * 75.f : 0.f, has("bck") ? -10.f : 0.f, 0.85f};
    if (starts("head")) return {kHead, kHead, 0.02f, has("bck") ? 180.f : 25.f, -6.f, 0.9f};
    if (starts("face")) {
        if (!one) return {kHead, kHead, has("chin") || has("jaw") || has("lwr") ? -0.035f : has("fore") || has("brow") ? 0.03f : 0.f, 0.f, -2.f, 0.7f};
        return {kHead, kHead, 0.f, has("ear") ? k * 85.f : k * 40.f, -2.f, 0.7f};
    }
    const float az = has("bck") ? k * 160.f : has("inn") ? k * -42.f : has("frt") ? k * 15.f : has("out") ? k * 90.f : k * 60.f;
    const int up = s.right ? kUpperR : kUpperL, fore = s.right ? kForeR : kForeL, hand = s.right ? kHandR : kHandL;
    const int thigh = s.right ? kThighR : kThighL, calf = s.right ? kCalfR : kCalfL, foot = s.right ? kFootR : kFootL;
    if (starts("leg") && s.both) {
        if (starts("legupr")) return {kThighR, kCalfL, 0.5f, 0.f, -25.f, 1.35f};
        return {kCalfR, kCalfL, 0.5f, 0.f, -12.f, starts("legknee") ? 1.1f : 1.9f};
    }
    if (starts("armshoulder")) return {up, fore, 0.25f, k * 75.f, -6.f, 0.95f};
    if (starts("armsleeve")) return {fore, fore, 0.f, k * 65.f, -10.f, 1.4f};
    if (starts("armupr")) return {up, fore, 0.55f, has("inn") ? k * -10.f : az, has("inn") ? -20.f : -4.f, 0.95f};
    if (starts("armelbow")) return {fore, fore, 0.f, k * 130.f, -4.f, 0.8f};
    if (starts("armlwr")) return {fore, hand, 0.5f, az, has("inn") ? -40.f : -14.f, 0.9f};
    if (starts("wrist")) return {fore, hand, 0.92f, az, has("inn") ? -40.f : -18.f, 0.65f};
    if (starts("hand")) return {fore, hand, 1.2f, k * 60.f, -30.f, 0.65f};
    if (starts("legsleeve")) return {calf, calf, 0.f, k * 50.f, -10.f, 1.9f};
    if (starts("legupr")) return {thigh, calf, 0.5f, az, has("bck") ? -6.f : -25.f, 1.2f};
    if (starts("legknee")) return {calf, calf, 0.f, has("bck") ? 180.f : k * 10.f, -10.f, 0.9f};
    if (starts("leglwr")) return {calf, foot, 0.5f, az, -6.f, 1.2f};
    if (starts("ankle")) return {calf, foot, 0.92f, az, -12.f, 0.8f};
    if (starts("feet")) return {foot, foot, 0.f, k * 25.f, -35.f, 0.85f};
    return {kPelvis, kNeck, 0.4f, 15.f, -8.f, 2.2f};
}
View viewOfGroup(const std::string& g) {
    static const std::map<std::string, const char*> kOf = {
        {"Back", "backfull"}, {"Both Arms", "armuprrtlt"}, {"Chest", "chestfull"}, {"Face & Head", "face"}, {"Feet", "feetlt"}, {"Hands & Wrists", "handrtlt"}, {"Hips & Butt", "hiplt"},
        {"Left Forearm & Elbow", "armlwrltout"}, {"Left Leg", "legsleevelt"}, {"Left Shoulder & Upper Arm", "armuprltout"}, {"Left Sleeve", "armsleevelt"}, {"Neck & Collarbone", "collarfull"},
        {"Right Forearm & Elbow", "armlwrrtout"}, {"Right Leg", "legsleevert"}, {"Right Shoulder & Upper Arm", "armuprrtout"}, {"Right Sleeve", "armsleevert"}, {"Stomach & Ribs", "stomach"},
        {"Whole Torso", "torsofull"}, {"Both Legs", "legsleevertlt"}};
    if (g == "Hairstyles") return {kHead, kHead, 0.f, 25.f, -4.f, 1.0f};
    if (g == "Nails") return {kForeR, kHandR, 1.25f, -20.f, -45.f, 0.5f};
    if (g == "Piercings & Earrings") return {kHead, kHead, 0.f, 45.f, -2.f, 0.6f};
    if (g == "Grillz") return {kHead, kHead, -0.03f, 0.f, 0.f, 0.45f};
    if (g == "Makeup" || g == "Eyebrows" || g == "Lashes") return {kHead, kHead, 0.f, 8.f, -2.f, 0.62f};
    const auto at = kOf.find(g);
    if (at != kOf.end()) return viewOf(at->second);
    return {kHead, kHead, 0.f, 15.f, -4.f, 0.85f};
}
bool lying(const std::string& place, const std::string& group) {
    if (!place.empty()) return place.rfind("back", 0) == 0 || place.rfind("butt", 0) == 0 || (place.rfind("leg", 0) == 0 && place.find("bck") != std::string::npos);
    return group == "Back";
}

// ---- the shelves ---------------------------------------------------------------------------------------------------------------------
uint32_t colourOf(const std::string& name) {
    static const std::pair<const char*, uint32_t> kOf[] = {  // 0xAABBGGRR, the first word that's in it
        {"jet black", 0xFF141212u}, {"platinum", 0xFFC4E0ECu}, {"bleach", 0xFFB6DCEEu}, {"lilac", 0xFFD9A6BFu}, {"lavender", 0xFFD8AEC0u}, {"strawberry", 0xFF7497D6u}, {"honey", 0xFF5B93C4u},
        {"ash blonde", 0xFF93AFC2u}, {"dirty blonde", 0xFF6B8FAAu}, {"blonde", 0xFF7FB6DBu}, {"silver", 0xFFC0BDB8u}, {"white", 0xFFE9E9E9u}, {"gray", 0xFF8C8A87u}, {"grey", 0xFF8C8A87u},
        {"copper", 0xFF2F62B4u}, {"ginger", 0xFF2F6BC0u}, {"auburn", 0xFF26376Fu}, {"burgundy", 0xFF2C1E6Bu}, {"pink", 0xFFA86BE6u}, {"purple", 0xFF9A4A7Au}, {"violet", 0xFFA84E86u},
        {"teal", 0xFF8E8B2Au}, {"turquoise", 0xFFB5B036u}, {"blue", 0xFFB0683Au}, {"green", 0xFF4C8F3Bu}, {"orange", 0xFF2D7FE0u}, {"red", 0xFF2A2AA8u}, {"chestnut", 0xFF2B4369u},
        {"brown", 0xFF2C4260u}, {"brunette", 0xFF2C4260u}, {"black", 0xFF1E1A1Au}};
    const std::string n = util::lower(name);
    for (const auto& [w, c] : kOf) if (n.find(w) != std::string::npos) return c;
    return 0;
}
Shelves shelvesOf(const std::vector<wardrobe::SalonPiece>& pieces, bool male, bool ink) {
    Shelves s;
    const uint32_t tree = male ? 1u : 2u;
    std::map<std::string, uint32_t> at;                     // a section by the way to it
    std::vector<std::string> names;
    std::map<std::string, std::vector<const wardrobe::SalonPiece*>> in;
    std::vector<std::pair<std::string, std::string>> order;  // section, group: as they come
    const auto keyOf = [](const std::string& way) { return util::joaat(("solace salon " + way).c_str()); };
    std::map<uint32_t, bool> seen;
    for (const wardrobe::SalonPiece& p : pieces) {
        if (!p.id || !seen.emplace(p.id, true).second) continue;
        std::string group = p.group, section = p.list;
        if (ink && section == "Tattoos") {
            const std::string where = groupOf(placeOf(p.slot));
            section = !where.empty() ? where : group.empty() ? "More Tattoos" : group, group.clear();
        }
        const std::string way = section + "/" + group;
        if (!in.count(way)) order.push_back({section, group});
        in[way].push_back(&p);
    }
    std::vector<std::string> tops;
    std::map<std::string, std::vector<std::string>> groups;
    for (const auto& [section, group] : order) {
        if (std::find(tops.begin(), tops.end(), section) == tops.end()) tops.push_back(section);
        groups[section].push_back(group);
    }
    if (ink) {  // the body from the head down, what isn't a tattoo last
        static const char* const kOrder[] = {"Face & Head", "Neck & Collarbone", "Chest", "Stomach & Ribs", "Whole Torso", "Back", "Left Shoulder & Upper Arm", "Left Forearm & Elbow", "Left Sleeve",
                                             "Right Shoulder & Upper Arm", "Right Forearm & Elbow", "Right Sleeve", "Both Arms", "Hands & Wrists", "Hips & Butt", "Left Leg", "Right Leg", "Both Legs", "Feet",
                                             "More Tattoos"};
        const auto rank = [](const std::string& n) { for (size_t i = 0; i < std::size(kOrder); ++i) if (n == kOrder[i]) return i; return std::size(kOrder); };
        std::stable_sort(tops.begin(), tops.end(), [&](const std::string& a, const std::string& b) { return rank(a) < rank(b); });
    }
    auto section = [&](uint32_t parent, const std::string& way, const std::string& name) {
        s.lists.sections.push_back({tree, parent, keyOf(way), nullptr});
        names.push_back(name);
        return at[way] = uint32_t(s.lists.sections.size() - 1);
    };
    auto goods = [&](uint32_t to, const std::string& way, const std::string& top) {
        for (const wardrobe::SalonPiece* p : in[way]) {
            Good g;
            g.key = keyFor(p->id), g.id = p->id, g.pack = p->pack, g.label = p->label, g.section = top, g.group = ink && !p->group.empty() ? p->group : top;
            const std::string which = !p->group.empty() ? p->group : top;
            g.name = keyOf("name " + p->label), g.colour = keyOf("name " + which);
            g.abgr = top.find("Color") != std::string::npos || which.find("Color") != std::string::npos || top == "Hairstyles" ? colourOf(p->label) : 0;
            if (!g.abgr) g.abgr = ink ? 0xFF42303Au : 0xFFA75E7Bu;
            s.goods.push_back(g), s.lists.stock.push_back({to, g.key});
        }
    };
    for (const std::string& top : tops) {
        std::vector<std::string> gs = groups[top];
        const uint32_t up = section(~0u, top, top);
        if (gs.size() == 1) { goods(up, top + "/" + gs[0], top); continue; }
        for (const std::string& g : gs) goods(section(up, top + "/" + g, g.empty() ? "From the Shops" : g), top + "/" + g, top);
    }
    size_t size = 0;
    for (const std::string& n : names) size += n.size() + 1;
    s.lists.blob.resize(size);
    size_t p = 0;
    for (size_t i = 0; i < names.size(); ++i) {
        s.lists.sections[i].name = s.lists.blob.data() + p;
        memcpy(s.lists.blob.data() + p, names[i].c_str(), names[i].size() + 1), p += names[i].size() + 1;
    }
    return s;
}
}  // namespace salon
}  // namespace studio
