// 2.0.0 beta 36: saves and settings from the folder the mod had under its old name (menu/src/carry.cpp).
static int g_carryAsks = 0;
static int carryPlugins() { return 2; }
static int carryPlugin(int i, char* name, int cap, uint32_t* error) {
    if (error) *error = 0;
    ++g_carryAsks;
    return snprintf(name, size_t(cap), "%s", i == 0 ? "SolaceVI.asi" : g_carryAsks < 8 ? "OutfitBodyManager.asi" : "Other.asi");
}
static std::vector<std::string> g_carrySaid;
static void carrySay(const char* s) { g_carrySaid.push_back(s); }
static void carryTests() {
    namespace fs = std::filesystem;
    printf("== saves and settings from the old name\n");
    const fs::path root = fs::path(g_root) / "carry", old = root / "OutfitBodyManager", now = root / "SolaceVI";
    fs::remove_all(root);
    auto put = [](const fs::path& p, const std::string& s) { fs::create_directories(p.parent_path()); FILE* f = fopen(p.string().c_str(), "wb"); fputs(s.c_str(), f); fclose(f); };
    auto text = [](const fs::path& p) { return fs::is_regular_file(p) ? fileText(p.string()) : std::string("(none)"); };
    auto all = [&](const fs::path& d) { std::map<std::string, std::string> m; if (fs::exists(d)) for (auto& e : fs::recursive_directory_iterator(d)) if (e.is_regular_file()) m[fs::relative(e.path(), d).string()] = text(e.path()); return m; };
    const std::wstring from = util::toWide((old.string() + "/")), to = util::toWide((now.string() + "/"));
    auto back = [](std::wstring s) { for (wchar_t& c : s) if (c == L'/') c = L'\\'; return s; };
    const std::wstring f = back(from), t = back(to);
    CHECK(!carry::folder(f, t).copied && !fs::exists(now), "no old folder: nothing is made");
    put(old / "outfits.ini", "lucia_1=12510F45\n"), put(old / "settings.ini", "menu_side=1\n"), put(old / "two_looks.json", "{\"a\":1}"), put(old / "zexm/state.ini", "x\n");
    put(old / "library/outfits/beach.json", "beach"), put(old / "library/both/lucia-1.json", "L1"), put(old / "library/bodies/tall.json", "tall");
    put(old / "library/outfits/half.json.tmp", "ha"), put(old / "snow_feet.starting", ""), put(old / "snow_feet.off", "");
    const auto before = all(old);
    // the installer had made the empty folders already, and a run that was stopped halfway had brought one file and left half of another
    fs::create_directories(now / "library/outfits"), put(now / "outfits.ini", "lucia_1=12510F45\n"), put(now / "library/outfits/beach.json.carry.tmp", "be");
    carry::Did d = carry::folder(f, t);
    auto got = all(now);
    CHECK(d.first && d.copied == 7 && !d.failed, "the rest comes over after a run that was stopped halfway");
    CHECK(got.size() == 9 && got["settings.ini"] == "menu_side=1\n" && got["two_looks.json"] == "{\"a\":1}" && got["zexm/state.ini"] == "x\n" && got["library/outfits/beach.json"] == "beach" &&
              got["library/both/lucia-1.json"] == "L1" && got["library/bodies/tall.json"] == "tall" && got.count("snow_feet.off"),
          "every save and setting, whole, and no leftovers");
    CHECK(all(old) == before, "the old folder is as it was: the backup");
    CHECK(!carry::folder(f, t).copied && all(now) == got, "again: nothing twice");
    // from here on the menu is used: a setting changed, a save deleted, one replaced
    put(now / "settings.ini", "menu_side=0\n"), fs::remove(now / "library/bodies/tall.json"), put(now / "library/outfits/beach.json", "beach, changed"), fs::remove(now / "snow_feet.off");
    CHECK(!carry::folder(f, t).copied && text(now / "settings.ini") == "menu_side=0\n" && !fs::exists(now / "library/bodies/tall.json") && text(now / "library/outfits/beach.json") == "beach, changed" &&
              !fs::exists(now / "snow_feet.off"),
          "what was changed or deleted since stays that way");
    // back on the older version for a while: two saves made there, one under a file name the new one has used for another
    put(old / "library/outfits/night.json", "night"), put(old / "library/both/lucia-2.json", "from the old one"), put(now / "library/both/lucia-2.json", "from the new one"), put(old / "faces.ini", "later\n");
    d = carry::folder(f, t);
    CHECK(d.copied == 2 && text(now / "library/outfits/night.json") == "night" && text(now / "library/both/lucia-2.json") == "from the new one" && text(now / "library/both/lucia-2-2.json") == "from the old one",
          "saves made with the older version since come over, and none is written over");
    CHECK(!fs::exists(now / "faces.ini") && !carry::folder(f, t).copied, "its settings don't, and again nothing twice");
    // a file that can't be read now
    fs::remove_all(now);
    fs::create_directories(now / "two_looks.json.carry.tmp");  // (nothing can be written there)
    d = carry::folder(f, t);
    CHECK(d.failed == 1 && !fs::exists(now / "two_looks.json") && text(now / "library/outfits/beach.json") == "beach", "one that can't be copied: the others come over");
    fs::remove(now / "library/outfits/beach.json"), fs::remove_all(now / "two_looks.json.carry.tmp");
    d = carry::folder(f, t);
    CHECK(d.first && d.copied == 1 && !d.failed && text(now / "two_looks.json") == "{\"a\":1}" && !fs::exists(now / "library/outfits/beach.json"), "it comes over the next time, and a save deleted meanwhile stays deleted");
    fs::remove_all(root);
    CHECK(carry::isOld(L"OutfitBodyManager") && carry::isOld(L"outfitbodymanager") && !carry::isOld(L"SolaceVI") && !carry::isOld(L"SomeOtherMod"), "the old folder isn't taken for another mod's");
    // the old menu file still loaded
    const auto was = simVhExports();
    CHECK(!carry::oldMenuLoaded(), "no old menu in the game");
    simVhExports()["getPluginCount"] = reinterpret_cast<FARPROC>(&carryPlugins), simVhExports()["getPluginInfo"] = reinterpret_cast<FARPROC>(&carryPlugin);
    simVhExports()["showNotification"] = reinterpret_cast<FARPROC>(&carrySay);
    CHECK(carry::oldMenuLoaded(), "the old menu is noticed when it's loaded too");
    carry::waitForOldMenu();
    CHECK(!g_carrySaid.empty() && g_carrySaid[0].find("delete OutfitBodyManager.asi") != std::string::npos && g_carrySaid[0].find("Your saves are safe") != std::string::npos && !carry::oldMenuLoaded(),
          "it says what to do, and goes on once it's gone");
    simVhExports() = was;
}
