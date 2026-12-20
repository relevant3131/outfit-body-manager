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
    saveFile(base + "both/neon-look.json", "{\"type\":\"both\",\"format\":1,\"name\":\"Neon Look\",\"who\":\"lucia\",\"outfit\":\"12510F45\","
                                           "\"shape\":{\"body\":{\"belly_fat\":20},\"size\":100,\"stand\":true},\"created\":1766000000}\n");
    saveFile(g_root + "mods/OutfitBodyManager/settings.ini", "layout=2\nslots_moved=1\n");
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
    int home = -1, wardrobe = -1, outfits = -1, bodies = -1;
    for (int id = 0; id < ui::menuCount(); ++id) {
        const std::string t = ui::get(id).title;
        if (t == "Home" && home < 0) home = id;
        if (t == "Wardrobe" && wardrobe < 0) wardrobe = id;
        if (t == "My Outfits" && outfits < 0) outfits = id;
        if (t == "My Body Types" && bodies < 0) bodies = id;
    }
    shot({}, 4, "home");
    shot({outfits}, 2, "my-outfits");
    shot({bodies}, 2, "my-body-types");
    shot({shape}, 0, "body-shape");
    omui::working("Giving Lucia Vicki's face", "Putting on Vicki's face");
    shot({shape, face}, 0, "face-swap");
    omui::working("");
    frames(10);
    shot({shape, face, pick, people}, 7, "choose-a-face");
    shot({shape, bodySwap}, 0, "body-swap");
    shot({wardrobe}, 2, "wardrobe");
    shot({wardrobe, copy}, 0, "copy-outfit");
    printf("promo frames kept\n");
    return 0;
}
