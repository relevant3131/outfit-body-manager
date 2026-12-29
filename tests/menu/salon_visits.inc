        // ---- 2.0.0 beta 20: the hair salon and the tattoo parlor, as Lucia and as a ped of your own (in studio_tests.inc's world)
        {
            printf("== Solace Hair Salon and Tattoo Parlor: whole visits\n");
            namespace sl = studio::salon;
            struct Chair { uint64_t model = 0; Vector3 at{}; bool seen = false; };
            std::map<uint64_t, Chair> chairs;                      // what stands in the world
            int made = 0, played = 0;
            bool noChairs = false, noSeat = false;
            std::string poses;
            sl::world.make = [&](uint64_t model, Vector3 at, Object* o) {
                if (noChairs) return false;
                Object x;
                x.a = 0xC4A10000ull + uint64_t(++made);
                chairs[x.a] = {model, at, true};
                return *o = x, true;
            };
            sl::world.put = [&](const Object& o, Vector3 at, float, bool seen_) { chairs[o.a].at = at, chairs[o.a].seen = seen_; };
            sl::world.gone = [&](const Object& o) { chairs.erase(o.a); };
            sl::world.hit = [&](Vector3 from, Vector3 to, Vector3* at) {
                if (noSeat || chairs.empty()) return false;
                const Chair& c = chairs.rbegin()->second;
                const float x = from.x - c.at.x, y = from.y - c.at.y;
                const bool table = c.model == 0xAE7A7615736DEFFBull;
                const float high = table ? (std::fabs(x) < 0.35f ? 0.7f : 0.f) : std::fabs(x) > 0.3f ? 0.f : y > -0.2f && y < 0.3f ? 0.5f : y > -0.36f && y <= -0.2f ? 1.f : 0.f;
                *at = game::vec(from.x, from.y, to.z - 0.12f + high);
                return high > 0;
            };
            sl::world.bone = [&](const Ped& p, int which) {        // sitting, the clip has their hips a bit behind and below where they are
                const Vector3 b = g_where[p.a];
                const Vector3 hips = game::vec(b.x + 0.05f, b.y - 0.2f, b.z - 0.5f);
                if (which == 55120 || which == 43312) return game::vec(hips.x + (which == 55120 ? -0.1f : 0.1f), hips.y + 0.5f, hips.z);
                if (which == 14283) return game::vec(hips.x, hips.y + 0.05f, hips.z + 0.5f);
                return hips;
            };
            sl::world.play = [&](const Ped&, const std::string& dict) { return ++played, poses += dict.find("lying") != std::string::npos ? "L" : "S", true; };
            auto pieceIn = [&](bool ink, const char* list, size_t skip, const char* group = nullptr) {
                for (const auto& x : wardrobe::salonPieces(ink, false)) if (x.list == list && (!group || x.group == group) && !skip--) return x;
                return wardrobe::SalonPiece{};
            };
            const auto hair = pieceIn(false, "Hairstyles", 3), hair2 = pieceIn(false, "Hairstyles", 7), ink1 = pieceIn(true, "Tattoos", 2), ink2 = pieceIn(true, "Tattoos", 9), back = pieceIn(true, "Tattoos", 0, "Back");
            const uint32_t kHairAt = 0xE81D03EAu;
            CHECK(hair.id && hair2.id && ink1.id && ink2.id && back.id, "pieces to try (%08X %08X %08X %08X %08X)", hair.id, hair2.id, ink1.id, ink2.id, back.id);
            for (const auto* x : {&hair, &hair2}) g_fakeCat[x->id] = kHairAt;
            g_fakeCat[ink1.id] = util::joaat("tattooarmlwrltinn"), g_fakeCat[ink2.id] = util::joaat("tattoochestctr"), g_fakeCat[back.id] = util::joaat("tattoobackfull");
            for (const uint32_t u : {0x8211522Fu, 0x71A6B15Au, 0xC83CACB1u, 0xA9A944AFu, 0xB6BA92D3u, 0x8770378Fu, 0x4651B553u}) g_fakeCat[u] = util::joaat(u == 0xC83CACB1u || u == 0xA9A944AFu ? "bras" : "undies");
            auto press = [&] { sim.button = true; };
            auto let = [&] { sim.button = false; };
            auto over = [&](const wardrobe::SalonPiece& x) { return [&sim, id = x.id] { sim.highlighted = sl::keyFor(id); }; };
            auto plus = [](std::vector<uint64_t> v, std::initializer_list<uint32_t> more) { v.insert(v.end(), more.begin(), more.end()), std::sort(v.begin(), v.end()); return v; };
            way = 1;  // (whatever the studio's own row is set to)

            for (const bool own : {false, true}) {                 // the store menu breaks off (Nathan's PC, beta 17)
                rowName = "Solace Hair Salon";
                world(true);
                const uint64_t p = own ? become(kHer, {pHead, pTop, cutoffs, pShoes, hat}) : (dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat}), kL);
                const auto was = items(p);
                const Vector3 stood = g_where[p];
                const std::wstring asked = util::dataDir() + L"studio_opening.txt";
                sim.breaks = true, at = g_log.size();
                visit({});
                CHECK(sim.opens == 1 && items(p) == was && chairs.empty() && seen(p) && g_playerNow == p && g_where[p].x == stood.x && asBefore() && !studio::holdsSaves() && !studio::active() && logged("stays shut until you start the game again", at) && util::fileExists(asked),
                      "it breaks off for %s: no chair, dressed as before with the hat, where they stood, and it says so", own ? "a ped of your own" : "Lucia");
                at = g_log.size();
                visit({});
                CHECK(sim.opens == 1 && items(p) == was && logged("broke off earlier", at), "pressed again: not opened, and why");
                const auto broke = [&] { studio::testReset(), sim.broke = false; };
                broke(), at = g_log.size();
                visit({});
                const bool told = sim.opens == 1 && logged("stopped your game the last time", at);
                visit({});
                CHECK(told && sim.opens == 2 && !util::fileExists(asked), "after a start of the game the first press says what happened, the second one opens it");
            }
            for (const bool own : {false, true}) {
                const char* const who_ = own ? "a ped of your own" : "Lucia";
                rowName = "Solace Hair Salon";
                world(true);
                const uint64_t p = own ? become(kHer, {pHead, pTop, cutoffs, pShoes, hat}) : (dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat}), kL);
                const auto was = items(p);
                const auto lucia = items(kL), jason = items(kJ);
                const Vector3 stood = g_where[p];
                bool sat = false, looked_ = false, bare = false, chairThere = false, moved = false, gone1 = false, kept = false, sold = false;
                made = played = 0, poses.clear(), sl::blocked = 0, at = g_log.size();
                sim.openFor = 9;
                visit({{0.5, [&] { sat = seen(p) && !seen(kCopy); bare = !on(p, hat) && on(p, cutoffs); chairThere = chairs.size() == 1 && chairs.begin()->second.seen; }},
                       {0.8, over(hair)}, {2.4, [&] { looked_ = on(p, hair.id); moved = std::fabs(g_where[p].z - 0.5f - (stood.z - 1.027f + 0.6f)) < 0.05f; }},
                       {2.6, over(hair2)}, {4.2, [&] { gone1 = !on(p, hair.id) && on(p, hair2.id); }},
                       {4.3, press}, {4.5, let}, {5.0, [&] { sim.highlighted = 0; }}, {5.6, [&] { kept = on(p, hair2.id); }},
                       {5.8, over(hair)}, {7.5, [&] { sold = extra() > 0; }}});
                CHECK(sim.opens == 1 && sat && chairThere && bare, "%s in the salon: the game's page opens, they're the one you see and not its copy, there's one chair, and the hat is off meanwhile (%d %d %d %d)", who_, sim.opens, sat, chairThere, bare);
                CHECK(moved && played >= 1 && poses[0] == 'S', "sitting, with their hips on its seat (%.2f)", g_where[p].z);
                CHECK(looked_ && gone1 && kept && !sold && sl::blocked > 0, "a hairstyle shows on them as you go through the list, the one picked stays, and the game sells nothing (%d %d %d %d)", looked_, gone1, kept, !sold);
                CHECK(chairs.empty() && g_playerNow == p && seen(p) && g_where[p].x == stood.x && g_where[p].z == stood.z, "after it the chair is gone and they stand where they stood (%zu)", chairs.size());
                auto want = plus(was, {hair2.id});
                CHECK(items(p) == want && !on(p, hair.id), "with the hair that was picked, the hat and all their clothes, and nothing that was only looked at");
                CHECK((!own || items(kL) == lucia) && items(kJ) == jason && asBefore() && !studio::holdsSaves() && !studio::active() && saveGap == 0, "the wardrobes and the others are as before, and the game may save");
                CHECK(logged("Picked", 0) || logged("salon: kept: 1 of 1", at), "and the log says so");

                // a click of the mouse can still buy a stand-in, and the game then marks it worn and dresses whoever opened its page
                world(true);
                const uint64_t m = own ? become(kHer, {pHead, pTop, cutoffs, hat}) : (dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat}), kL);
                const auto mWas = items(m);
                int onSection = 0, onPiece = 0;
                at = g_log.size(), sim.openFor = 8;
                visit({{0.5, [&] { sim.highlighted = 0x12345678u, sl::blocked = 0; }}, {1.0, [&] { onSection = sl::blocked, sim.highlighted = sl::keyFor(hair.id); }}, {2.8, [&] { onPiece = sl::blocked; }},
                       {3.0, [&] { g_inventory.push_back({nextId++, hers, sl::keyFor(hair.id), true}); }}, {4.0, [&] { g_inventory.push_back({nextId++, hers, shades, true}); }}});
                CHECK(onSection == 0 && onPiece > 10, "the button is kept from the game on a piece, and is the game's own on a section (%d, %d)", onSection, onPiece);
                CHECK(asBefore() && !studio::holdsSaves() && items(m) == mWas && sim.loud == 0, "what the page buys all the same is out of the wardrobe again, and nobody wears it");

                // nothing picked: as they came
                world(true);
                const uint64_t q = own ? become(kHer, {pHead, pTop, cutoffs, hat}) : (dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat}), kL);
                const auto qWas = items(q);
                visit({{0.8, over(hair)}});
                CHECK(items(q) == qWas && chairs.empty() && asBefore() && !studio::holdsSaves(), "nothing picked: they look as before");

                rowName = "Solace Tattoo Parlor";
                world(true);
                const uint64_t t = own ? become(kHer, {pHead, pTop, cutoffs, pShoes}) : (dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs}), kL);
                const auto tWas = items(t);
                bool undressed = false, lay = false, up = false, both = false;
                made = played = 0, poses.clear(), at = g_log.size();
                sim.openFor = 10;
                visit({{0.5, [&] { undressed = !on(t, cutoffs) && (own || !on(t, tank)) && (on(t, 0xC83CACB1u) || on(t, 0xA9A944AFu)); }},
                       {0.8, over(ink1)}, {1.6, press}, {1.8, let}, {2.2, over(ink2)}, {3.0, press}, {3.2, let}, {3.6, over(back)},
                       {5.0, [&] { lay = on(t, back.id) && std::any_of(chairs.begin(), chairs.end(), [](const auto& c) { return c.second.model == 0xAE7A7615736DEFFBull && c.second.seen; }); }},
                       {5.2, over(ink1)}, {6.5, [&] { up = !on(t, back.id); both = on(t, ink1.id) && on(t, ink2.id); }}});
                CHECK(undressed, "%s in the parlor: in underwear, so the skin is seen", who_);
                CHECK(lay && up && both && poses.find('L') != std::string::npos, "for the back they lie on the table, then they sit again, and both picks are on (%d %d %d %s)", lay, up, both, poses.c_str());
                want = plus(tWas, {ink1.id, ink2.id});
                CHECK(items(t) == want && chairs.empty() && asBefore() && !studio::holdsSaves() && items(kJ) == jason && seen(t), "after it they're dressed again with both tattoos, no underwear of ours, and chair and table are gone");
                CHECK(!own || items(kL) == lucia, "and Lucia has none of it");

                // pressed again: off again
                world(true);
                const uint64_t r = own ? become(kHer, {pHead, pTop, cutoffs}) : (dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs}), kL);
                const auto rWas = items(r);
                sim.openFor = 8;
                visit({{0.8, over(ink1)}, {1.6, press}, {1.8, let}, {2.6, press}, {2.8, let}});
                CHECK(items(r) == rWas, "picked and pressed again: not kept");

                // no chair to be had, a chair with no seat, and something breaking off in the middle
                for (const int what : {0, 1, 2}) {
                    world(true);
                    const uint64_t s = own ? become(kHer, {pHead, pTop, cutoffs}) : (dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs}), kL);
                    const auto sWas = items(s);
                    noChairs = what == 0, noSeat = what == 1, at = g_log.size();
                    bool stands = false;
                    sim.openFor = 5;
                    visit({{0.5, [&] { stands = seen(s) && chairs.empty(); }}, {0.8, over(ink1)}, {1.6, press}, {1.8, let}, {3.0, [&] { if (what == 2) throw std::runtime_error("made up by the test"); }}});
                    noChairs = noSeat = false;
                    const auto with = plus(sWas, {ink1.id});
                    CHECK(chairs.empty() && (what == 2 || stands) && items(s) == with && g_playerNow == s && seen(s) && asBefore() && !studio::holdsSaves() && !studio::active() && (what != 2 || logged("broke off", at)),
                          "%s: %s", what == 0 ? "no chair can be made" : what == 1 ? "a chair with no seat to be found" : "something breaks off in the middle", what == 2 ? "the chair goes, they're dressed, back and can go on" : "they stand, and all the rest works");
                }
            }
#include "shop_visits.inc"
            rowName = "Solace Clothing Studio";
            sl::world = sl::World{};
        }
