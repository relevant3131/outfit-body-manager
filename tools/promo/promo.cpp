// Outfit & Body Manager - promo pictures of the in-game menu (tools/promo/make_promo.sh).
//
// The real menu code (omui.cpp and the library pages) draws pages on the stand-in game of tests/menu, the way
// tests/menu/menu_test.cpp runs it, and each frame's drawing is kept as a .jsonl file for make_promo.py. Pages the
// stand-in game can't fill by itself (Face Swap needs Jason or Lucia in the world) are built here with the same rows,
// labels and descriptions as the real ones, with example values (Vicki's face, the person nearest you). Artwork for the
// README and mod listings, not a capture of the game.
#define main menu_test_main
#include "../../tests/menu/menu_test.cpp"
#undef main
#include "director.h"
#include "omui.h"
#include "themes.h"

static void saveFile(const std::string& path, const std::string& text) {
    FILE* f = fopen(path.c_str(), "wb");
    if (f) fputs(text.c_str(), f), fclose(f);
}
static void outfit(const std::string& dir, const std::string& file, const std::string& name, bool pinned = false) {
    saveFile(dir + file, "{\"type\":\"outfit\",\"format\":1,\"name\":\"" + name + "\",\"who\":\"lucia\",\"outfit\":\"12510F45,EB888E63\","
                         "\"created\":1766000000" + std::string(pinned ? ",\"pinned\":true" : "") + "}\n");
}
static void body(const std::string& dir, const std::string& file, const std::string& name) {
    saveFile(dir + file, "{\"type\":\"body\",\"format\":1,\"name\":\"" + name + "\",\"who\":\"lucia\",\"shape\":{\"body\":{\"belly_fat\":20},"
                         "\"size\":100,\"stand\":true},\"created\":1766000000}\n");
}
static int page(const char* title, std::function<void(ui::Menu&)> rows) {
    const int id = ui::create(title, "promo");
    ui::get(id).remember = false;
    ui::get(id).rebuild = rows;
    return id;
}
// Opens `id` on top of home (the breadcrumb shows the way there), selects row `sel` and keeps the frame as `name`.
static void shot(std::vector<int> path, int sel, const char* name) {
    if (!ui::isOpen()) ui::open(), frames(2);
    for (int id : path) ui::push(id), frames(2);
    key(VK_HOME);
    for (int i = 0; i < sel; ++i) key(VK_DOWN);
    capture(name);
    for (size_t i = 0; i < path.size(); ++i) ui::pop(), frames(1);
}

int main() {
    const char* r = getenv("OBM_TEST_ROOT");
    g_root = r ? r : "promo-run/";
    if (g_root.back() != '/') g_root += '/';
    const std::string base = g_root + "mods/OutfitBodyManager/library/";
    if (system(("mkdir -p '" + base + "outfits' '" + base + "bodies' '" + base + "both'").c_str())) return 2;
    outfit(base + "outfits/", "vice-city-nights.json", "Vice City Nights", true);
    outfit(base + "outfits/", "beach-day.json", "Beach Day");
    outfit(base + "outfits/", "gym-fit.json", "Gym Fit");
    outfit(base + "outfits/", "club-look.json", "Club Look");
    outfit(base + "outfits/", "valentina-outfit-1.json", "Valentina Outfit 1");
    outfit(base + "outfits/", "heist-black.json", "Heist Black");
    outfit(base + "outfits/", "sunday-drive.json", "Sunday Drive");
    body(base + "bodies/", "athletic.json", "Athletic");
    body(base + "bodies/", "curvy.json", "Curvy");
    body(base + "bodies/", "vicki-body-1.json", "Vicki Body 1");
    // 1.3.6: My Characters (the files stay in both/)
    for (const char* ch : {"Neon Look", "Valentina Look 1", "Night Out", "Beach Babe"}) {
        std::string f = ch;
        for (char& c : f) c = c == ' ' ? '-' : char(tolower(c));
        saveFile(base + "both/" + f + ".json", std::string("{\"type\":\"both\",\"format\":1,\"name\":\"") + ch + "\",\"who\":\"lucia\",\"outfit\":\"12510F45\","
                 "\"shape\":{\"body\":{\"belly_fat\":20},\"size\":100,\"stand\":true},\"created\":1766000000}\n");
    }
    saveFile(g_root + "mods/OutfitBodyManager/settings.ini", "layout=2\nslots_moved=1\n");
    // 1.3.3: a few saved scenes and themes for My Scenes and My Themes
    if (system(("mkdir -p '" + base + "scenes' '" + base + "themes'").c_str())) return 2;
    for (const char* sc : {"Drinks at the Bar", "Beach Party", "Rooftop Shoot", "Car Meet"})
        saveFile(base + "scenes/" + std::string(sc) + ".json", std::string("{\"type\":\"scene\",\"format\":1,\"name\":\"") + sc +
                 "\",\"data\":{\"v\":1,\"people\":[{\"model\":\"1\",\"x\":1,\"y\":1,\"z\":0,\"h\":0},{\"model\":\"2\",\"x\":2,\"y\":1,\"z\":0,\"h\":0},"
                 "{\"model\":\"3\",\"x\":3,\"y\":1,\"z\":0,\"h\":0},{\"model\":\"4\",\"x\":4,\"y\":1,\"z\":0,\"h\":0}]},\"created\":1766000000}\n");
    for (const char* th : {"Vice Pink", "Miami Mint", "Gold Rush"})
        saveFile(base + "themes/" + std::string(th) + ".json", std::string("{\"type\":\"theme\",\"format\":1,\"name\":\"") + th +
                 "\",\"data\":{\"v\":1,\"accent\":\"#FF3EA5\",\"panel\":\"#1E0F26\",\"text\":\"#FFE0EE\",\"opacity\":92,\"round\":120},\"created\":1766000000}\n");
    simGetPadState() = reinterpret_cast<FARPROC>(&fakePadState);
    omui::loadSettings();
    i18n::load();
    models::load();
    library::init();
    obmTestBuildMenus();
    frames(2);

    // Face Swap, as the game shows it for Lucia with Vicki's face on
    static bool skin = true;
    const int people = page("Story Characters", [](ui::Menu& m) {
        for (const char* n : {"Andrea", "Bianca", "Brittney", "Camila", "Cecilia", "Kat", "Mandy", "Valentina", "Vicki"})
            m.action(n, "Select: only the face changes.", [] {});
    });
    const int pick = page("Choose a Face", [people](ui::Menu& m) {
        m.action("Search by Name...", "Type part of a name: Valentina, Vicki, bartender...", [] {});
        for (const char* c : {"Story Characters", "Celebrities & Cameos", "Story Missions", "Beach", "Downtown", "Nightlife", "Suburbs"})
            m.link(c, people, "Everyone in this group.");
    });
    const int face = page("Face Swap", [pick](ui::Menu& m) {
        m.link("Choose a Face", pick, "Pick anyone in the game. Only the face changes: body, hair and clothes stay yours.")
            .val([] { return std::string("Vicki"); });
        m.action("Nearest Person", "The person you aim at, else the one nearest you. Walk up to anyone in the world and take their face.", [] {})
            .val([] { return std::string("Bartender, 4 m"); });
        m.toggle("Apply Their Skin Tone", &skin, "On: the face you pick brings that person's skin tone, so face and body match. "
                 "Off: your own skin tone stays. (A swapped body's skin tone always wins.)", [] {});
        m.action("Undo", "Steps back one change: any face swap or body swap, up to 30.", [] {}).val([] { return std::string("2"); });
        m.action("Back to My Own Face", "Lucia's own face back.", [] {});
    });
    const int bodySwap = page("Body Swap", [pick](ui::Menu& m) {
        m.link("Choose a Body", pick, "Pick anyone in the game. Only the body changes: face, hair and clothes stay yours.")
            .val([] { return std::string("Valentina"); });
        m.action("Nearest Person", "The person you aim at, else the one nearest you. Walk up to anyone in the world and take their body.", [] {})
            .val([] { return std::string("Dancer, 6 m"); });
        m.action("Undo", "Steps back one change: any face swap or body swap, up to 30.", [] {}).val([] { return std::string("1"); });
        m.action("Back to My Own Body", "Lucia's own body back.", [] {});
    });
    const int shape = page("Body Shape", [face, bodySwap](ui::Menu& m) {
        m.link("Face Swap", face, "Someone else's face on Jason or Lucia: anyone in the game, or the person nearest you. "
               "Body, hair and clothes stay.").val([] { return std::string("Vicki"); });
        m.link("Body Swap", bodySwap, "Someone else's body on Jason or Lucia: anyone in the game, or the person nearest you. "
               "Face, hair and clothes stay.").val([] { return std::string("Valentina"); });
        for (const char* g : {"Chest", "Belly & Waist", "Hips & Butt", "Legs", "Arms & Shoulders", "Back & Neck", "Face Shape", "Clothes Fit", "Bounce"})
            m.link(g, face, "Fat, muscle and shape, a slider each.");
    });
    const int copy = page("Copy Someone's Outfit", [](ui::Menu& m) {
        m.action("Copy Nearest Person", "Walk up to anyone (or aim at them) and select: their clothes and accessories go on you. "
                 "Your face, body and hair stay.", [] {}).val([] { return std::string("Valentina, 3 m"); });
        m.action("Put My Outfit Back", "What you wore before the last copy.", [] {});
    });
    // 1.3.3: pages the stand-in game can't fill (it has no body controls, hair colours or people's outfits), with the same
    // rows as the real ones and example values
    static float faceVals[8] = {-20, 35, 15, 40, 25, 10, -15, 20};
    const int faceShape = page("Face Shape", [](ui::Menu& m) {
        static const char* const kRows[8] = {"Nose Width", "Nose Length", "Nose Tip Height", "Lip Fullness", "Mouth Width", "Brow Height", "Jaw Width", "Eye Size"};
        for (int i = 0; i < 8; ++i)
            m.real(kRows[i], &faceVals[i], -100.f, 100.f, 2.f, "%.0f", "Slide it: the face changes as you go. Saved in My Body Types and codes.", [] {});
    });
    static float shapeVals[6] = {20, -15, 30, 10, 25, -10};
    const int hips = page("Hips & Butt", [](ui::Menu& m) {
        static const char* const kRows[6] = {"Hip Fat", "Hip Muscle", "Hip Width", "Butt Fat", "Butt Muscle", "Butt Size"};
        for (int i = 0; i < 6; ++i) m.real(kRows[i], &shapeVals[i], -100.f, 100.f, 2.f, "%.0f", "Fat, muscle and shape, a slider each.", [] {});
    });
    const int shape2 = page("Body Shape", [hips, faceShape](ui::Menu& m) {
        for (const char* g : {"Chest", "Belly & Waist", "Hips & Butt", "Legs", "Arms & Shoulders", "Back & Neck"})
            m.link(g, hips, "Fat, muscle and shape, a slider each.");
        m.link("Face Shape", faceShape, "Head, jaw and chin, cheeks, eyes, ears and neck.");
        m.link("Clothes Fit", hips, "Loose or tight, piece by piece.");
        m.link("Bounce", hips, "Chest and butt move as you do.");
    });
    static int hairIdx = 37, beardIdx = 12;
    const int sub = page("Hairstyles", [](ui::Menu& m) { m.info("Hairstyles", "Every hairstyle in the game."); });
    const int hair = page("Hair & Body", [sub](ui::Menu& m) {
        std::vector<std::string> opts = {"The Game's Own"};
        for (int i = 1; i <= 60; ++i) opts.push_back(util::fmt("Colour %d", i));
        opts[37] = "Colour 37 (#B5452A)", opts[12] = "Colour 12 (#3A2A20)";
        m.list("Any Hair Colour", &hairIdx, opts, "Every hair colour the game has, on any hairstyle, Lucia's and Jason's own hair included.", [] {});
        m.items.back().rawOpts = true;
        m.items.back().swatch = [] { return 0xB5452AFFu; };
        m.list("Any Facial Hair & Brow Colour", &beardIdx, opts, "Every hair colour the game has, on the beard, brows and chest hair.", [] {});
        m.items.back().rawOpts = true;
        m.items.back().swatch = [] { return 0x3A2A20FFu; };
        m.link("Hairstyles", sub, "Every hairstyle in the game.");
        m.link("Beards", sub, "Every beard and moustache.");
        m.link("Makeup", sub, "Eyes, lips, blush, nails.");
        m.link("Tattoos", sub, "Every tattoo, placed as the game places them.");
    });
    static bool rmHair = false, rmJewel = true, rmHats = true, rmShoes = true, rmBags = false, rmAll = false;
    const int ready = page("Ready-Made Outfits", [people](ui::Menu& m) {
        m.toggle("Bring Their Hair", &rmHair, "On: their hairstyle comes with the outfit.", [] {});
        m.toggle("Jewellery", &rmJewel, "On: their jewellery comes with it.", [] {});
        m.toggle("Hats & Glasses", &rmHats, "On: hats and glasses come with it.", [] {});
        m.toggle("Shoes", &rmShoes, "On: their shoes come with it.", [] {});
        m.toggle("Bags", &rmBags, "On: bags come with it.", [] {});
        m.action("Search by Name...", "Type part of a name: police, chef, Cal, lifeguard...", [] {});
        m.toggle("Show Everyone's Outfits", &rmAll, "On: men's outfits are listed too.", [] {});
        for (const char* c : {"Story Characters", "Celebrities & Cameos", "Story Missions", "Beach", "Nightlife"})
            m.link(c, people, "Everyone in this group, with their outfits.");
    });
    int home = -1, wardrobe = -1, outfits = -1, bodies = -1, faceBody = -1, makeup = -1, slots = -1, characters = -1;
    for (int id = 0; id < ui::menuCount(); ++id) {
        const std::string t = ui::get(id).title, im = ui::get(id).image;
        if (t == "Home" && home < 0) home = id;
        if (t == "Wardrobe" && wardrobe < 0) wardrobe = id;
        if (t == "My Outfits" && outfits < 0) outfits = id;
        if (t == "My Body Types" && bodies < 0) bodies = id;
        if (t == "My Characters" && characters < 0) characters = id;
        if (im == "face_body" && faceBody < 0) faceBody = id;
        if (im == "face_makeup" && makeup < 0) makeup = id;
        if (t == "Save to the Game's Wardrobe" && slots < 0) slots = id;
    }
    const int dir = director::page(), sizes = director::sizesPage();
    int anims = -1, pose = -1, place = -1;
    for (int id = 0; id < ui::menuCount(); ++id) {
        const std::string im = ui::get(id).image;
        if (im == "director_anims") anims = id;
        if (im == "director_pose") pose = id;
        if (im == "director_place") place = id;
    }
    shot({}, 6, "home");
    shot({outfits}, 2, "my-outfits");
    shot({bodies}, 2, "my-body-types");
    shot({characters}, 0, "my-characters");
    shot({outfits, slots}, 0, "save-to-game");
    shot({shape}, 0, "body-shape");
    shot({shape2}, 6, "body-shape-2");
    shot({shape2, faceShape}, 4, "face-shape");
    shot({faceBody}, 0, "face-body");
    omui::working("Giving Lucia Vicki's face", "Putting on Vicki's face");
    shot({shape, face}, 0, "face-swap");
    omui::working("");
    frames(10);
    shot({shape, face, pick, people}, 7, "choose-a-face");
    shot({shape, bodySwap}, 0, "body-swap");
    shot({wardrobe}, 2, "wardrobe");
    shot({wardrobe, copy}, 0, "copy-outfit");
    shot({wardrobe, ready}, 0, "ready-made");
    shot({wardrobe, hair}, 0, "hair-colour");
    if (makeup >= 0) shot({faceBody, makeup}, 0, "makeup");
    shot({dir}, 3, "director");
    shot({dir, anims}, 1, "director-anims");
    shot({dir, place}, 0, "director-place");
    shot({dir, pose}, 4, "director-pose");
    shot({dir, sizes}, 4, "body-part-sizes");
    int scenes = -1, weatherPg = -1;
    for (int id = 0; id < ui::menuCount(); ++id) {
        const std::string im = ui::get(id).image;
        if (im == "director_scenes") scenes = id;
        if (im == "weather") weatherPg = id;
    }
    shot({dir, scenes}, 1, "director-scenes");
    shot({dir, weatherPg}, 0, "weather");
    // a theme of the menu's own: Vice Pink
    {
        omui::Theme t;
        t.custom = true, t.name = "Vice Pink", t.accent = 0xFF3EA5FF, t.panel = 0x1E0F26FF, t.text = 0xFFE0EEFF, t.opacity = 94, t.round = 120;
        omui::theme() = t;
        omui::applyTheme();
        shot({themes::page()}, 0, "theme");
        shot({dir}, 6, "director-themed");
        int ready = -1, colours = -1, style = -1;
        for (int id = 0; id < ui::menuCount(); ++id) {
            const std::string im = ui::get(id).image;
            if (im == "settings_themes_ready") ready = id;
            if (im == "settings_theme_colours") colours = id;
            if (im == "settings_theme_style") style = id;
        }
        if (ready >= 0) shot({themes::page(), ready}, 1, "theme-ready");
        if (colours >= 0) shot({themes::page(), colours}, 2, "theme-colours");
        if (style >= 0) shot({themes::page(), style}, 0, "theme-style");
        // 1.3.3: each ready-made theme on the Director page
        int n = 0;
        for (const auto& rt : omui::readyThemes()) {
            omui::theme() = rt.second;
            omui::theme().name = rt.first;
            omui::applyTheme();
            shot({dir}, 4, util::fmt("ready-%d", n++).c_str());
        }
        omui::theme() = omui::Theme{};
        omui::applyTheme();
    }
    {
        int step = -1;
        for (int id = 0; id < ui::menuCount(); ++id)
            if (ui::get(id).image == "director_pose_step") step = id;
        if (step >= 0) shot({dir, pose, step}, 1, "pose-step");
    }
    // Pose Live's card, as it shows over the game while you pose someone
    ui::close();
    frames(4);
    omui::hint("Posing Valentina: Right Forearm",
               {"Part 14 of 21   Speed 1x", "D-pad Left / Right: body part",
                "Left stick: move it the way you push   LB / RB: twist", "X: put back   View: mirror", "LT / RT: slower / faster",
                "Y: move them   D-pad Up / Down: person", "L3 held: fine   B: done"});
    capture("pose-live");
    omui::hint("");
    printf("promo frames kept\n");
    return 0;
}
