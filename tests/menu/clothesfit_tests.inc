            // ---- 2.0.1 (Hanna, 31 Dec, on 2.0.0: "it is not saving", "this should save per body and outfit saves"): Clothes Fit comes back with
            // what it was saved with, and with nobody else. Part of twolooks_tests
            {
                printf("== Clothes Fit is saved, and stays with who it was set on (2.0.1)\n");
                const std::vector<uint32_t> own = now();
                const std::string ownWas = body();
                auto fit = [](const char* key, const char* who = "") { json::Value v; std::string why; return bodyshape::serviceGet(who, &v, &why) && v.get("fit") ? float(v.get("fit")->n(key, 0)) : -99.f; };
                auto part = [](const char* group, const char* key) { json::Value v; std::string why; return bodyshape::serviceGet("", &v, &why) && v.get(group) ? float(v.get(group)->n(key, 0)) : -99.f; };
                // the rows themselves, half a centimetre a press: a slider is no press of a row, so nothing else here says somebody did it
                auto turn = [&](const char* page_, const char* row, int n) {
                    top();
                    for (const char* p : {"Face & Body", "Body Shape"}) goTo(p), key(VK_RETURN), frames(3);
                    goTo(page_), key(VK_RETURN), frames(3);
                    if (rowOf(row) < 0 && rowOf("Head") >= 0) goTo("Head"), key(VK_RETURN), frames(3);
                    goTo(row);
                    for (int i = 0; i < std::abs(n); ++i) key(n > 0 ? VK_RIGHT : VK_LEFT);
                    frames(2);
                };
                auto hips = [&](int n) { turn("Clothes Fit", "Clothes at the Hips", n); };
                auto loadIt = [&](const char* list, const std::string& name) { top(), load(list, name), run(6); };
                auto inFile = [&](const std::string& title, const char* dir) { for (const std::string& f : files(dir)) if (const std::string t = file(g_root + "mods/SolaceVI/library/" + dir + "/" + f); t.find("\"name\": \"" + title + "\"") != std::string::npos) return t; return std::string(); };

                faces::forgetSwaps(0), wearlook::testReset(), library::testTwo(true), dressLucia(own), bodyshape::setBodyText("size=100;hip_width=20", "lucia"), run(4);
                faces::testWhole(kWoman), jobs::runPosted(), run(50);  // a ped, on for a while
                CHECK(library::lookSlot(0) == 1 && fit("hips") == 0, "(somebody's look on her, no fit)");

                // ---- her two looks: only the fit changed, long after the look went on, and right after it
                hips(4), run(6);
                CHECK(fit("hips") == 2.f, "(2 cm at the hips)");
                flip();
                CHECK(library::lookSlot(0) == 0 && fit("hips") == 0, "My Lucia: none of the ped's fit on her (%.1f)", fit("hips"));
                flip();
                CHECK(library::lookSlot(0) == 1 && fit("hips") == 2.f, "the ped again: her fit is back (%.1f)", fit("hips"));
                hips(2), run(6), flip(), flip();
                CHECK(fit("hips") == 3.f, "changed right after a switch, with nothing else pressed: kept too (%.1f)", fit("hips"));
                turn("Bounce", "Breast Bounce", 3), run(6), flip();
                CHECK(part("bounce", "breast") == 0, "the same for Bounce");
                flip();
                CHECK(part("bounce", "breast") == 30.f, "(%.0f%%)", part("bounce", "breast"));
                turn("Bounce", "Breast Bounce", -3), run(6);

                // ---- a saved character, and one after it without a fit
                std::string withFit, without, outfitName, plainName;
                top(), saveNow(false, "", &withFit), run(4);
                hips(-6), run(6), top(), saveNow(false, "", &without), run(4);
                CHECK(fit("hips") == 0 && inFile(withFit, "both").find("\"hips\": 3") != std::string::npos, "saved: one with 3 cm, one with none");
                loadIt("SP Characters", withFit);
                CHECK(fit("hips") == 3.f, "the first one: its fit (%.1f)", fit("hips"));
                loadIt("SP Characters", without);
                CHECK(fit("hips") == 0, "the other one: none of it (%.1f)", fit("hips"));
                loadIt("SP Characters", withFit), flip();
                CHECK(library::lookSlot(0) == 0 && fit("hips") == 0, "and My Lucia has none of it (%.1f)", fit("hips"));
                hips(-2), run(6), flip(), flip();
                CHECK(fit("hips") == -1.f, "a fit of her own: hers (%.1f)", fit("hips"));

                // ---- somebody new, picked and not loaded: not the fit of the one before; and back
                top(), faces::testWhole(kWoman), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 1 && fit("hips") == 0, "somebody new: starts with no fit (%.1f)", fit("hips"));
                library::undoLast(), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 0 && fit("hips") == -1.f, "Undo: Lucia, with her fit (%.1f)", fit("hips"));
                faces::testPart(1, kWoman), jobs::runPosted(), run(6);
                CHECK(fit("hips") == 0, "only somebody's body: no fit of hers on it");
                faces::testBack(1), jobs::runPosted(), run(6);
                CHECK(fit("hips") == -1.f && slider(body(), "hip_width") == 20, "her own body back: her fit too (%s)", body().c_str());

                // ---- Undo: only the fit; and a body slider moved after it takes nothing else along
                hips(4), run(6);
                CHECK(fit("hips") == 1.f, "(the fit moved)");
                library::undoLast(), jobs::runPosted(), run(6);
                CHECK(fit("hips") == -1.f, "Undo: the fit from before (%.1f)", fit("hips"));
                hips(4), run(6), turn("Hips & Butt", "Hip Width", 2), run(6), library::undoLast(), jobs::runPosted(), run(6);
                CHECK(fit("hips") == 1.f && slider(body(), "hip_width") == 20, "Undo after a body slider: that slider only (%s)", body().c_str());

                // ---- outfits (on her ped: the stand-in has no wardrobe of the game's for Lucia herself here)
                flip();
                CHECK(library::lookSlot(0) == 1 && fit("hips") == 3.f, "(her ped, 3 cm)");
                turn("Clothes Fit", "Shoulder Width", 4), hips(-4), run(6);
                put(hat, "Cap"), top(), saveNow(true, "", &outfitName), run(4);
                const std::string outfitFileText = inFile(outfitName, "outfits");
                CHECK(outfitFileText.find("\"fit\": {") != std::string::npos && outfitFileText.find("\"hips\": 1") != std::string::npos && outfitFileText.find("shoulder_w") == std::string::npos,
                      "an outfit holds how its clothes fit, not the body's own shoulders");
                faces::stopHairWatch(), metaped::removeItem(game::me(), hat, nullptr), hips(-2), run(6), top(), saveNow(true, "", &plainName), run(4);
                hips(6), turn("Clothes Fit", "Shoulder Width", 2), run(6);
                CHECK(!has(hat) && fit("hips") == 3.f && fit("shoulder_w") == 3.f, "(another fit, and no hat)");
                loadIt("SP Outfits", outfitName);
                CHECK(has(hat) && fit("hips") == 1.f && fit("shoulder_w") == 3.f, "put on: its clothes and its fit; the shoulders stay (%s)", body().c_str());
                library::undoLast(), jobs::runPosted(), run(6);
                CHECK(!has(hat) && fit("hips") == 3.f, "Undo, once: the clothes and the fit from before (%s)", body().c_str());
                loadIt("SP Outfits", plainName);
                CHECK(fit("hips") == 0, "one saved with no fit: none (%.1f)", fit("hips"));
                hips(5), run(6), loadIt("SP Outfits", "Load Outfit");
                CHECK(has(cutoffs) && fit("hips") == 2.5f, "one from before 2.0.1 says nothing of it: left as it is (%.1f)", fit("hips"));
                loadIt("SP Outfits", outfitName), flip();
                CHECK(library::lookSlot(0) == 0 && fit("hips") == 1.f && fit("shoulder_w") == 0, "Lucia's stays Lucia's (%s)", body().c_str());
                hips(1), run(6), flip();
                CHECK(fit("hips") == 1.f && fit("shoulder_w") == 3.f && has(hat), "and the ped's the ped's (%s)", body().c_str());
                flip();
                // renamed, copied: it's still in the file
                {
                    top(), goTo("SP Outfits"), key(VK_RETURN), frames(4);
                    goTo("Peds"), key(VK_RETURN), frames(4);  // (saved on her ped)
                    if (rowOf(outfitName.c_str()) >= 0) goTo(outfitName.c_str()), key(VK_RIGHT), frames(4);
                    const bool there = rowOf("Duplicate") >= 0;
                    if (there) goTo("Duplicate"), key(VK_RETURN), jobs::runPosted(), frames(4);
                    CHECK(there && inFile(outfitName + " (2)", "outfits").find("\"hips\": 1") != std::string::npos, "a copy of the outfit has its fit");
                }
                // only the face and body
                {
                    hips(4), run(6);
                    const float was = fit("hips");
                    const auto before = files("bodies");
                    ui::push(library::bodiesPage()), frames(3), goTo("Save My Body"), key(VK_RETURN), frames(3);
                    std::string f, t;
                    for (const std::string& x : files("bodies")) if (std::find(before.begin(), before.end(), x) == before.end()) f = x;
                    t = file(g_root + "mods/SolaceVI/library/bodies/" + f);
                    const size_t i = t.find("\"name\": \"") + 9;
                    hips(-3), run(6), top(), ui::push(library::bodiesPage()), frames(3), goTo(t.substr(i, t.find('"', i) - i)), key(VK_RETURN), jobs::runPosted(), run(6);
                    CHECK(!f.empty() && was > 3.f && fit("hips") == was, "a saved body brings its fit (%.1f)", fit("hips"));
                    remove((g_root + "mods/SolaceVI/library/bodies/" + f).c_str());
                }
                // an older version's save of a character: its own_body says nothing of a fit
                {
                    std::string t = inFile(withFit, "both");
                    for (size_t i; (i = t.find(";fit_")) != std::string::npos;) t.erase(i, std::min(t.find(';', i + 1), t.find('"', i)) - i);
                    t.replace(t.find(withFit), withFit.size(), "Fit From 2.0.0");
                    if (FILE* f = fopen((both + "fit-from-200.json").c_str(), "wb")) fwrite(t.data(), 1, t.size(), f), fclose(f);
                    top(), frames(70), loadIt("SP Characters", "Fit From 2.0.0");
                    CHECK(fit("hips") == 3.f, "a character saved by 2.0.0 brings its fit (%.1f)", fit("hips"));
                    remove((both + "fit-from-200.json").c_str());
                }
                top(), faces::forgetSwaps(0), wearlook::testReset(), library::testTwo(true), dressLucia(own), bodyshape::setBodyText("size=100", "lucia");
                { json::Value none = json::Value::object(); std::string why; bodyshape::serviceSet("lucia", none, &why); }
                bodyshape::setBodyText(ownWas, "lucia"), run(6);
            }
