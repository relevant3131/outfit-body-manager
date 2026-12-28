// Outfit & Body Manager 2.0.0 beta 10 - Walking Styles, on Characters under Bodies (Nate, 28 Dec: "i want walking styles. if it exists
// lets move it to the characters tab and under bodies"; it didn't).
//
// First your own, then the people of the story the game made a walk for, then kinds of people, by the body of the one you play. Which
// ones the game has walks for was read from the names of its animation folders (ragetools/vi-data, research only). Everybody else in the
// game whose walk is one of none of these is on a page of their own, found by asking the game for each model's (walkstyle::setFor).
#include "walks.h"

#include "faces.h"
#include "obm_engine.h"
#include "omui.h"

#include <map>
#include <set>

namespace walks {
namespace {
int g_page = -1, g_more = -1;
struct Person { const char* model; const char* name; };
const Person kPeople[] = {
    {"cs_alvan_west", "Alvan West"}, {"cs_andres_deleon", "Andres"}, {"cs_boobie_ike", "Boobie Ike"}, {"cs_cal", "Cal"}, {"cs_dook", "Dook"}, {"cs_dr_bill", "Dr. Bill"},
    {"cs_drequan", "Dre'Quan"}, {"cs_dunk", "Dunk"}, {"cs_dylan_mac", "Dylan"}, {"cs_francisco_delgado", "Francisco"}, {"cs_giorgio_gallo", "Giorgio"},
    {"cs_kai", "Kai"}, {"cs_kat", "Kat"}, {"cs_kenton_rees", "Kenton"}, {"cs_naked_john", "Naked John"}, {"cs_nate_bozer", "Nate Bozer"}, {"cs_papa_audacity", "Papa Audacity"},
    {"cs_raul", "Raul"}, {"cs_tyrone_havenall", "Tyrone"}, {"cs_valentina", "Valentina"}, {"cs_zach", "Zach"},
};
struct Kind { const char* name; const char* woman; const char* man; const char* help; };
const Kind kKinds[] = {
    {"Cop", "s_f_x_pg_policeambient_00", "s_m_x_pg_policeambient_00", "Slow and in charge."},
    {"Security Guard", "s_f_x_aa_securityguard_00", "s_m_x_aa_securityguard_00", "On patrol."},
    {"Dancer", "s_f_x_pg_stripclubdancers_00", "s_m_x_pg_stripclubdelights_00", "From the strip club."},
    {"Gym Goer", "a_f_x_aa_fitness_sport_xxl_mid_00", "a_m_x_aa_fitness_sport_xxl_mid_00", "Big shoulders."},
    {"Heavy", "a_f_x_aa_mudpark_casual_heavy_mid_00", "a_m_x_aa_mudpark_casual_heavy_mid_00", "A big body's walk."},
    {"Elderly", "a_f_o_aa_retireeparty_mixed_mixed_mid_00", "a_m_o_aa_retireeparty_mixed_mixed_mid_00", "Slow and careful."},
    {"Kingfishers", "g_f_m_kingfishers_00", "g_m_m_kingfishers_00", "The gang's walk."},
    {"San 4 San", "g_f_m_san4san_00", "g_m_m_san4san_00", "The gang's walk."},
    {"Rich and Confident", "a_f_y_aa_sugarbaby_casual_mixed_mid_00", "a_m_o_aa_sugardaddy_mixed_mixed_high_00", "Vice City money."},
    {"Tourist", "a_f_o_aa_tourist_mixed_mixed_high_00", "a_m_o_aa_tourist_mixed_mixed_high_00", "In no hurry."},
    {"Tweaker", "a_f_x_aa_tweaker_mixed_mixed_low_00", "a_m_x_aa_tweaker_mixed_mixed_low_00", "Restless."},
    {"Homeless", "a_f_x_aa_vagrant_mixed_mixed_low_00", "a_m_x_aa_vagrant_mixed_mixed_low_00", "Tired."},
};
uint64_t keyOf(const char* name) {
    static std::map<std::string, uint64_t> at;
    if (at.empty()) for (const models::Model& m : models::list(models::PEDS)) at.emplace(util::lower(m.name), m.key);
    const auto it = at.find(name);
    return it == at.end() ? 0 : it->second;
}
bool woman() { const int w = game::lead(); return w >= 0 ? w == 0 : !PED::IS_PED_MALE(game::me()); }
void row(ui::Menu& m, const std::string& name, uint64_t key, const std::string& help) {
    m.action(name, help, [key, name] {
        walkstyle::pick(key, name);
        if (key) util::toast("Your walk is now: %s.", name.c_str());
        else util::toast("Your own walk is back.");
        ui::refresh();
    });
    m.items.back().icon = "person";
    m.items.back().worn = [key] { return walkstyle::picked(nullptr) == key; };
    m.val([key]() -> std::string { return !omui::newMenu() && walkstyle::picked(nullptr) == key ? "On" : ""; });
}
// Everybody's walk, once a session: the sets no row above has, each with the first person who has it.
struct Other { uint64_t key; std::string name; };
const std::vector<Other>& others() {
    static std::vector<Other> v;
    static bool done = false;
    if (done) return v;
    done = true;
    std::set<uint32_t> had;
    std::string text;
    int asked = 0, known = 0;
    auto add = [&](const char* model) { if (const uint32_t s = walkstyle::setFor(keyOf(model))) had.insert(s), text += util::fmt(" %s=%08X", model, s); };
    for (const Person& p : kPeople) add(p.model);
    for (const Kind& k : kKinds) add(k.woman), add(k.man);
    util::log("walk: the ones on the page:%s", text.c_str());
    text.clear();
    std::map<std::string, int> names;
    for (const models::Model& m : models::list(models::PEDS)) {
        if (!wearlook::grownBody(m.key) || game::leadOfModel(m.key) >= 0) continue;
        ++asked;
        const uint32_t s = walkstyle::setFor(m.key);
        known += s != 0;
        if (!s || !had.insert(s).second) continue;
        std::string n = faces::personLabel(m.name);
        if (const int k = ++names[n]; k > 1) n += util::fmt(" %d", k);
        v.push_back({m.key, n});
        text += util::fmt(" %s=%08X", m.name.c_str(), s);
    }
    util::log("walk: %d people asked, %d have a walk the game names, %zu different ones; not on the page: %zu:%s", asked, known, had.size(), v.size(), text.c_str());
    return v;
}
void rows(ui::Menu& m) {
    if (session::on()) return void(m.info("Only in Story Mode", "Walking styles don't work in ZexM yet."));
    if (!walkstyle::works()) return void(m.info("Not in This Game Version", "The game's walking code isn't where the menu knows it."));
    const std::string me = game::lead() == 1 ? "Jason" : game::lead() == 0 ? "Lucia" : faces::ownName().empty() ? "Your ped" : faces::ownName();
    m.section(me);
    row(m, "Your Own Walk", 0, "Back to normal. It also comes back by itself with a weapon out, in a fight, in water, in a car and on missions.");
    m.items.back().icon = "undo";
    m.section("People from the story");
    for (const Person& p : kPeople)
        if (const uint64_t k = keyOf(p.model); k && walkstyle::setFor(k)) row(m, p.name, k, util::fmt("Walk, stand and run like %s.", p.name));
    m.section("Kinds of people");
    for (const Kind& x : kKinds)
        if (const uint64_t k = keyOf(woman() ? x.woman : x.man); k && walkstyle::setFor(k)) row(m, x.name, k, x.help);
    if (const size_t n = others().size()) {
        m.section("Everyone else");
        m.link("More Walks", g_more, "Every other walk in the game, named after somebody who has it.").val([n] { return util::fmt("%zu", n); });
        m.items.back().icon = "group";
    }
}
}  // namespace
int page() {
    if (g_page >= 0) return g_page;
    g_page = ui::create("Walking Styles", "walks"), g_more = ui::create("More Walks", "walks_more");
    ui::get(g_page).rebuild = rows;
    ui::get(g_more).rebuild = [](ui::Menu& m) { for (const Other& o : others()) row(m, o.name, o.key, ""); };
    return g_page;
}
}  // namespace walks
