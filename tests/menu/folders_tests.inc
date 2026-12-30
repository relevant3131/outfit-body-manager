// ---- 2.0.0 beta 28: Jason, Lucia and Peds on both tabs, the player's own folders inside them, and a save moved by hand (library.cpp shelfOf).
static void foldersTests() {
    printf("== Jason, Lucia and Peds: outfits and characters, own folders in them (2.0.0 beta 28)\n");
    const std::string lib = g_root + "mods/OutfitBodyManager/library/", outfits = lib + "outfits/", chars = lib + "both/", mpo = lib + "mp/outfits/";
    std::vector<std::string> made;
    const auto put = [&](const std::string& path, const std::string& text) { FILE* f = fopen(path.c_str(), "wb"); fwrite(text.data(), 1, text.size(), f), fclose(f), made.push_back(path); };
    const auto outfit = [&](const char* file, const char* name, const std::string& more, const char* list = "12510F45,EB888E63") {
        put(outfits + file, util::fmt("{\"type\":\"outfit\",\"format\":1,\"name\":\"%s\",\"outfit\":\"%s\",\"created\":1766000000%s}\n", name, list, more.c_str()));
    };
    const auto person = [&](const char* file, const char* name, const std::string& more, const std::string& shape) {
        put(chars + file, util::fmt("{\"type\":\"both\",\"format\":1,\"name\":\"%s\",\"outfit\":\"12510F45,EB888E63\",\"shape\":{%s},\"created\":1766000000%s}\n", name, shape.c_str(), more.c_str()));
    };
    const std::string L = ",\"who\":\"lucia\"", J = ",\"who\":\"jason\"", ped = ",\"face_of\":\"cs_cleo\",\"body_of\":\"cs_cleo\"";
    outfit("fo-j.json", "Fo Jason", J), outfit("fo-l.json", "Fo Lucia", L), outfit("fo-p.json", "Fo Ped", L + ped);
    outfit("fo-half.json", "Fo Half", L + ",\"face_of\":\"cs_cleo\",\"body_of\":\"\"");       // her own body: hers
    outfit("fo-worn.json", "Fo Old Worn", L, "wear:E51C07D47574E857:0,12510F45");               // from before it said whose, worn in somebody's look
    outfit("fo-who.json", "Fo Jason Nobody", ""), outfit("fo-who2.json", "Fo Nobody", "");      // no who
    outfit("fo-m1.json", "Fo Mix One", L + ",\"folder\":\"Fo Mix\""), outfit("fo-m2.json", "Fo Mix Two", J + ",\"folder\":\"Fo Mix\""), outfit("fo-m3.json", "Fo Mix Three", L + ped + ",\"folder\":\"Fo Mix\",\"pinned\":true");
    person("fo-cl.json", "Fo Her", L, "\"face_of\":\"\",\"body_of\":\"\""), person("fo-cp.json", "Fo Somebody", L, "\"face_of\":\"cs_cleo\",\"body_of\":\"cs_cleo\"");
    person("fo-cf.json", "Fo Beach", L + ",\"folder\":\"Fo Trip\"", "\"face_of\":\"\",\"body_of\":\"\""), person("fo-cj.json", "Fo Him", J, "\"face_of\":\"\",\"body_of\":\"\"");
    std::map<std::string, std::string> was;
    for (const std::string& f : made) was[f] = fileText(f);
    const auto open = [&](std::vector<std::string> path) {
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        bool ok = true;
        for (const std::string& p : path) { const int r = rowOf(p); ok = ok && r >= 0; if (r >= 0) ui::select(r), key(VK_RETURN), frames(3); }
        return ok;
    };
    const auto in = [&](const std::vector<std::string>& path, const std::vector<std::string>& rows, const std::vector<std::string>& not_ = {}) {
        if (!open(path)) return false;
        for (const std::string& r : rows) if (rowOf(r) < 0) return printf("        not there: %s\n", r.c_str()), false;
        for (const std::string& r : not_) if (rowOf(r) >= 0) return printf("        there: %s\n", r.c_str()), false;
        return true;
    };
    omui::useNewMenu(false);
    if (!ui::isOpen()) key(VK_F3);
    frames(40);
    CHECK(in({"SP Outfits"}, {"Jason", "Lucia", "Peds"}, {"Fo Mix", "Fo Jason", "Fo Lucia", "Fo Ped", "Fo Nobody"}), "SP Outfits: the three, no folder of the player's beside them, no long list");
    CHECK(in({"SP Outfits", "Jason"}, {"Fo Jason", "Fo Jason Nobody", "Fo Mix"}, {"Fo Lucia", "Fo Mix Two"}), "Jason: his, the one named after him that doesn't say, and the mixed folder");
    CHECK(in({"SP Outfits", "Lucia"}, {"Fo Lucia", "Fo Half", "Fo Nobody", "Fo Mix"}, {"Fo Ped", "Fo Old Worn", "Fo Jason"}), "Lucia: hers, one with only another face, one that says nothing");
    CHECK(in({"SP Outfits", "Peds"}, {"Fo Ped", "Fo Old Worn", "Fo Mix"}, {"Fo Lucia"}), "Peds: saved on a ped, also an old one worn in somebody's look");
    CHECK(in({"SP Outfits", "Jason", "Fo Mix"}, {"Fo Mix Two"}, {"Fo Mix One", "Fo Mix Three"}) && in({"SP Outfits", "Lucia", "Fo Mix"}, {"Fo Mix One"}, {"Fo Mix Two", "Fo Mix Three"}) &&
              in({"SP Outfits", "Peds", "Fo Mix"}, {"Fo Mix Three"}, {"Fo Mix One", "Fo Mix Two"}), "a folder with a mix: in each of the three, with only that one's");
    CHECK(in({"SP Characters"}, {"Jason", "Lucia", "Peds", "Bodies", "Default Lucia"}, {"Fo Trip", "Fo Her"}) && in({"SP Characters", "Lucia"}, {"Fo Her", "Fo Trip"}, {"Fo Somebody", "Fo Beach"}) &&
              in({"SP Characters", "Lucia", "Fo Trip"}, {"Fo Beach"}) && in({"SP Characters", "Peds"}, {"Fo Somebody"}) && in({"SP Characters", "Jason"}, {"Fo Him"}), "SP Characters the same");
    bool same = true;
    for (const auto& [f, t] : was) same = same && fileText(f) == t;
    CHECK(same, "looking at them changes no file");

    // by hand
    const auto options = [&](std::vector<std::string> path, const std::string& row) { const bool ok = open(path) && rowOf(row) >= 0; if (ok) ui::select(rowOf(row)), key(VK_RIGHT), frames(3); return ok && page().title == row; };
    const auto turn = [&](int by) { ui::select(rowOf("Keep It Under")); for (int i = 0; i < std::abs(by); ++i) key(by > 0 ? VK_RIGHT : VK_LEFT), frames(3); };
    const auto folder = [&](const std::string& f) { json::Value v; json::parse(fileText(f), &v); return v.s("folder"); };
    const auto rest = [&](const std::string& f) {  // all of a file but where it's listed
        json::Value a, b;
        json::parse(was[f], &a), json::parse(fileText(f), &b);
        for (const char* k : {"type", "name", "who", "outfit", "face_of", "body_of"}) if (a.s(k) != b.s(k)) return false;
        const json::Value *x = a.get("shape"), *y = b.get("shape");
        return a.n("created") == b.n("created") && a.flag("pinned") == b.flag("pinned") && (!x ? !y : y && json::write(*x, false) == json::write(*y, false));
    };
    const auto typeFolder = [&](const std::string& to) { ui::select(rowOf("Move to Folder...")), key(VK_RETURN); for (int i = 0; i < 34; ++i) key(VK_BACK); type(to.c_str()), key(VK_RETURN), frames(3); };
    const std::string fl = outfits + "fo-l.json", m1 = outfits + "fo-m1.json", cp = chars + "fo-cp.json";
    CHECK(options({"SP Outfits", "Lucia"}, "Fo Lucia"), "an outfit's options");
    turn(1);
    CHECK(folder(fl) == "Peds" && rest(fl) && in({"SP Outfits", "Peds"}, {"Fo Lucia"}) && in({"SP Outfits", "Lucia"}, {}, {"Fo Lucia"}), "moved to Peds by hand: only its place in the file changed (%s)", folder(fl).c_str());
    options({"SP Outfits", "Peds"}, "Fo Lucia"), typeFolder("fo new");
    CHECK(folder(fl) == "Peds/fo new" && in({"SP Outfits", "Peds", "fo new"}, {"Fo Lucia"}) && in({"SP Outfits"}, {}, {"fo new", "Peds/fo new"}), "a new folder made there is in Peds (%s)", folder(fl).c_str());
    options({"SP Outfits", "Peds", "fo new"}, "Fo Lucia"), turn(-2);
    CHECK(folder(fl) == "Jason/fo new" && rest(fl) && in({"SP Outfits", "Jason", "fo new"}, {"Fo Lucia"}), "on to Jason: its folder comes along (%s)", folder(fl).c_str());
    options({"SP Outfits", "Jason", "fo new"}, "Fo Lucia"), typeFolder("");
    CHECK(folder(fl) == "Jason" && in({"SP Outfits", "Jason"}, {"Fo Lucia"}, {"fo new"}), "out of its folder: still Jason's by hand, and the empty folder is gone");
    options({"SP Outfits", "Jason"}, "Fo Jason"), typeFolder("fo his");
    CHECK(folder(outfits + "fo-j.json") == "fo his" && in({"SP Outfits", "Jason", "fo his"}, {"Fo Jason"}), "a folder where it sorts itself: the plain name, as older builds and the app write it");
    options({"SP Outfits", "Lucia", "Fo Mix"}, "Fo Mix One"), typeFolder("peds");
    CHECK(folder(m1) == "peds" && in({"SP Outfits", "Peds"}, {"Fo Mix One"}), "\"peds\" typed as a folder is Peds");
    options({"SP Characters", "Peds"}, "Fo Somebody"), turn(-1);
    CHECK(folder(cp) == "Lucia" && rest(cp) && in({"SP Characters", "Lucia"}, {"Fo Somebody"}), "a character too");
    library::testForget(), frames(60);
    CHECK(in({"SP Characters", "Lucia"}, {"Fo Somebody"}) && in({"SP Outfits", "Jason"}, {"Fo Lucia", "fo his"}), "the game started again: all where they were put");
    const std::string longName(30, 'x');
    options({"SP Outfits", "Lucia"}, "Fo Half"), typeFolder(longName), turn(1);
    CHECK(folder(outfits + "fo-half.json").size() == 32 && folder(outfits + "fo-half.json").rfind("Peds/xxx", 0) == 0, "a long folder's name is cut where the app cuts it");
    // the MP list has no such three: a copy there is in the folder alone
    options({"SP Outfits", "Peds"}, "Fo Ped"), turn(-1), turn(1), typeFolder("fo mp");
    inZexm([] { ui::refresh(), frames(2), ui::select(rowOf("Convert to MP")), key(VK_RETURN), frames(3); });
    std::string copy;
    for (const auto& e : std::filesystem::directory_iterator(mpo)) if (fileText(e.path().string()).find("\"Fo Ped\"") != std::string::npos) copy = e.path().string();
    CHECK(!copy.empty() && folder(outfits + "fo-p.json") == "Peds/fo mp" && folder(copy) == "fo mp", "a copy for MP: its folder by its own name (%s)", copy.empty() ? "no copy" : folder(copy).c_str());
    if (!copy.empty()) made.push_back(copy);
    for (const std::string& f : made) remove(f.c_str());
    frames(60);
    while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
}
