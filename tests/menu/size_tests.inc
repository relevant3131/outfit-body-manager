            // ---- 2.0.0 beta 32 (Nate's account, 30 Dec: "btw body size should default at 100 if thats default"): 100% on Body Size is the normal
            // size of whoever is worn. What's kept, and so every height, is as before: a share of the lead's own size. Part of twolooks_tests
            {
                printf("== Body Size: 100%% is who you have on\n");
                const std::vector<uint32_t> own = now();
                const std::string ownWas = body();
                double clock = 1e6;
                auto size = [&] { return slider(body(), "size"); };
                auto open = [&] { top(); for (const char* p : {"Face & Body", "Body Shape"}) goTo(p), key(VK_RETURN), frames(3); };
                auto item = [&]() -> const ui::Item& { return page().items[size_t(std::max(0, rowOf("Body Size")))]; };
                auto row = [&] { return rowOf("Body Size") >= 0 && item().f ? *item().f : -1.f; };
                auto near = [](float a, float b, float by = 0.02f) { return std::fabs(a - b) < by; };
                auto turn = [&](int vk, int n) { goTo("Body Size"); while (n-- > 0) key(vk); frames(2); };
                auto pick = [&](const char* r) { goTo(r), key(VK_RETURN), frames(3); };
                auto fresh = [&](float lucias) {
                    faces::forgetSwaps(0), wearlook::testReset(), library::testTwo(true), dressLucia(own), bodyshape::testOwnSize(1, lucias), bodyshape::setBodyText("size=100;hip_width=20", "lucia"), run(4);
                };
                for (const float lucias : {0.942f, 1.06f}) {  // somebody taller than her, and somebody shorter
                    fresh(lucias), open();
                    CHECK(row() == 100.f && near(item().fmin, 97) && near(item().fmax, std::floor(125.f / lucias)), "Lucia herself: 100%%, from 97%% to %.0f%%, as before", item().fmax);
                    turn(VK_RIGHT, 5);
                    CHECK(row() == 105.f && near(size(), 105), "and moved it's what it was: %s", body().c_str());
                    pick("Reset Body");
                    CHECK(row() == 100.f && body() == "size=100", "Reset Body: 100%%");
                    bodyshape::setBodyText("size=105;hip_width=20", "lucia"), run(4);
                    const std::string lucia105 = body();

                    top(), faces::testWhole(kWoman), jobs::runPosted(), run(6);
                    const float theirs = size();
                    const std::string asPed0 = body();
                    CHECK(library::lookSlot(0) == 1 && (lucias < 1 ? theirs > 102 : theirs < 97), "somebody's body on her: matched to their size as before (%.1f%% of hers)", theirs);
                    open(), frames(120), bodyshape::tick(clock += 1);
                    CHECK(row() == 100.f && body() == asPed0, "Body Size says 100%%, and looking at it changed nothing");
                    CHECK(near(item().fmin * theirs / 100, std::min(97.f, theirs), 0.05f) && near(item().fmax * theirs / 100, std::floor(125.f / lucias), 0.05f), "its ends are the same heights as before (%.1f%% to %.1f%%)", item().fmin, item().fmax);
                    turn(VK_RIGHT, 4);
                    CHECK(row() == 104.f && near(size(), theirs * 1.04f), "four up: 104%% of theirs (%.2f, theirs %.2f)", size(), theirs);
                    ui::refresh(), frames(2), turn(VK_LEFT, 4);
                    CHECK(row() == 100.f && near(size(), theirs), "four down, the page made again in between: their own size again (%.2f)", size());
                    turn(VK_RIGHT, 4), run(6);
                    const std::string edited = body();

                    // the flip, a restart, a save
                    flip(), open();
                    CHECK(body() == lucia105 && near(row(), 105), "My Lucia: hers, 105%% (%s)", body().c_str());
                    flip(), open();
                    CHECK(near(size(), theirs * 1.04f, 0.06f) && near(row(), 104, 0.1f), "her ped: 104%% (%s)", body().c_str());
                    const float kept = size();
                    library::testTwo(false), run(4), open();
                    CHECK(size() == kept && near(row(), 104, 0.1f), "the game started again: the same");
                    std::string title;
                    top(), saveNow(false, "", &title), run(2);
                    const std::string saved = made.back(), savedText = file(saved);
                    json::Value v;
                    CHECK(json::parse(savedText, &v) && v.get("shape") && near(float(v.get("shape")->n("size", 0)), kept), "the save has the number older versions read");
                    pick("Reset Body");
                    open(), pick("Reset Everything");
                    CHECK(row() == 100.f && near(size(), theirs), "Reset Everything: 100%%, their own size and not Lucia's (%s)", body().c_str());
                    turn(VK_RIGHT, 2), pick("Reset Body");
                    CHECK(row() == 100.f && near(size(), theirs) && near(slider(body(), "belly_fat"), 0), "Reset Body: the same");
                    top(), load("SP Characters", title), run(6), open();
                    CHECK(near(size(), kept, 0.01f) && near(row(), 104, 0.1f) && file(saved) == savedText, "that save put on: the height it was saved with, shown as 104%% (%s)", body().c_str());
                    remove(saved.c_str());
                    // a save where Lucia's own size was picked by hand on that ped
                    bodyshape::setBodyText("size=100", "lucia"), run(2);
                    CHECK(body() == "size=100" && near(row(), 100 / theirs * 100, 0.01f), "Lucia's own height on that ped stays that height: %.1f%%", row());

                    // the page left open while somebody goes on and comes off
                    fresh(lucias), open(), faces::testWhole(kWoman), jobs::runPosted(), run(30);
                    CHECK(row() == 100.f && near(size(), theirs), "somebody put on with the page open");
                    faces::forgetSwaps(0), frames(3);
                    bodyshape::tick(clock += 1);
                    CHECK(row() == 100.f && slider(body(), "size") == 100.f && near(item().fmin, 97), "and taken off: her own 100%% (%s)", body().c_str());
                    wearlook::testReset(), dressLucia(own), run(2);
                }
                {   // somebody within 1.5% of her size: saves made as a ped have a plain 100 for them
                    fresh(1.f), top(), faces::testWhole(kWoman), jobs::runPosted(), run(6);
                    const float at1 = size();
                    fresh(at1 / 101.f), faces::testWhole(kWoman), jobs::runPosted(), run(6), open();
                    CHECK(near(size(), 101, 0.06f) && row() == 100.f, "somebody 1%% taller: 100%% (%s)", body().c_str());
                    bodyshape::setBodyText("size=100", "lucia"), run(2);
                    CHECK(row() == 100.f, "with the plain 100 of such a save: 100%% too");
                    pick("Reset Body");
                    CHECK(body() == "size=100", "and Reset doesn't move it (%s)", body().c_str());
                    turn(VK_RIGHT, 1);
                    CHECK(row() == 101.f, "one up is 101%%");
                }
                {   // a ped of your own counts from its own size already
                    fresh(0.942f), top();
                    *faces::realOn() = true, faces::testWhole(kWoman), jobs::runPosted(), run(4), open();
                    CHECK(session::story() && row() == 100.f && bodyshape::bodyText() == "size=100", "a ped of your own: 100%%");
                    turn(VK_RIGHT, 3);
                    CHECK(row() == 103.f && bodyshape::bodyText() == "size=103", "and up from there (%s)", bodyshape::bodyText().c_str());
                    top(), faces::backToLead(), jobs::runPosted(), run(4), *faces::realOn() = false;
                }
                faces::forgetSwaps(0), wearlook::testReset(), library::testTwo(true), dressLucia(own), bodyshape::testOwnSize(1, 0), bodyshape::setBodyText(ownWas, "lucia"), run(6);
            }
