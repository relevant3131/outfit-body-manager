            // ---- 2.0.0 beta 24: as Jason or Lucia on the game's own salon and parlor pages (in salon_visits.inc's world)
            {
                printf("== The salon and the parlor on the game's own pages\n");
                namespace sh = studio::shops;
                const uint32_t kRoot = 0xAA000001u, kHairTab = 0xAA000002u, kLips = 0xAA000003u, kArms = 0xAA000004u, kBeardTab = 0xAA000005u, kInTab = 0xAA000006u, kStranger = 0xAB000001u, kLipsAt = 0xAC000001u, kBeardAt = 0xAC000002u, kArmAt = 0xAC000003u;
                const auto node = [](sh::Tree& t, uint32_t key, uint32_t shows, int parent, std::vector<uint32_t> items) {
                    sh::Node n;
                    memcpy(n.raw.data(), &key, 4), memcpy(n.raw.data() + 4, &shows, 4), n.parent = parent;
                    for (const uint32_t it : items) { std::array<uint8_t, 24> e{}; memcpy(e.data(), &it, 4), e[8] = 7, n.items.push_back(e); }
                    const int at_ = int(t.nodes.size());
                    t.nodes.push_back(n);
                    if (parent >= 0) t.nodes[size_t(parent)].kids.push_back(at_); else t.top.push_back(at_);
                    return at_;
                };
                const auto itemsOf = [](const sh::Tree& t, uint32_t key) { std::vector<uint32_t> v; for (const auto& n : t.nodes) if (n.key() == key) for (const auto& e : n.items) { uint32_t id; memcpy(&id, e.data(), 4); v.push_back(id); } return v; };
                {   // the shelves, by themselves
                    sh::Tree mine, his;
                    const int root = node(mine, kRoot, 1, -1, {}), hairs = node(mine, kHairTab, 1, root, {});
                    node(mine, kInTab, sh::kTab, hairs, {0x101, 0x102}), node(mine, kLips, 1, root, {0x201});
                    const int hisRoot = node(his, 0xBB000001u, 1, -1, {});
                    node(his, kBeardTab, 1, hisRoot, {0x301, 0x302});
                    const auto slotOf = [&](uint32_t id) -> uint32_t { return id == 0x1FF || id == 0x9F9 ? 0 : id < 0x200 ? 0xE81D03EAu : id < 0x300 ? kLipsAt : id < 0x400 ? kBeardAt : 0xAC0000FFu; };
                    const std::vector<sh::Section> sections = {{0, 0, false}, {0xCC000001u, 0, true}, {0, 1, false}, {0, 2, false}};
                    const sh::Put p = sh::put(mine, {his}, {{0x101, 0}, {0x110, 1}, {0x111, 1}, {0x210, 2}, {0x301, 3}, {0x310, 3}, {0x9F9, 0}, {0x410, 2}, {0x111, 1}}, sections, slotOf);
                    CHECK(p.there == 2 && p.added == 5 && p.without == 1, "each finds its place: %zu there already, %zu put in, %zu without one", p.there, p.added, p.without);
                    CHECK(itemsOf(p.tree, 0xCC000001u) == (std::vector<uint32_t>{0x110, 0x111}) && itemsOf(p.tree, kInTab) == (std::vector<uint32_t>{0x101, 0x102}), "people's hair on a tab of its own, the game's own tab as it was");
                    CHECK(itemsOf(p.tree, kLips) == (std::vector<uint32_t>{0x201, 0x210, 0x410}), "one of the same place on the shelf of its like; one whose place has no goods, beside its list");
                    CHECK(itemsOf(p.tree, kBeardTab) == (std::vector<uint32_t>{0x301, 0x310}), "a section the other lead has is lent, with what's ours to offer and not the rest");
                    CHECK(std::all_of(p.made.begin(), p.made.end(), [](const sh::Made& m) { return m.twin && m.twin != m.item; }), "each stands beside one of the game's own");
                    std::vector<std::pair<uint32_t, uint32_t>> stock = {{0x101, kInTab}, {0x102, kInTab}, {0x201, kLips}};
                    const auto l = sh::lay(p.tree, stock, 0x10000);
                    const studio::store::Reader mem = [&l](uint64_t a, void* to, size_t n) { return a >= 0x10000 && a - 0x10000 + n <= l.bytes.size() ? (memcpy(to, l.bytes.data() + (a - 0x10000), n), true) : false; };
                    std::vector<uint8_t> kinds(40);
                    const uint32_t kind = sh::kBarber[0];
                    const uint64_t roots = 0x10000 + l.roots;
                    memcpy(kinds.data(), &kind, 4), memcpy(kinds.data() + 8, &roots, 8), memcpy(kinds.data() + 16, &l.rootCount, 2), memcpy(kinds.data() + 18, &l.rootCount, 2);
                    const sh::Tree again = sh::read(kinds, kind, mem);
                    bool same = again.ok() && again.nodes.size() == p.tree.nodes.size() && l.stockCount == 9;
                    for (const auto& n : p.tree.nodes) same = same && itemsOf(again, n.key()) == itemsOf(p.tree, n.key());
                    CHECK(same, "laid out for the game and read back it's the same, with all of it in stock (%zu of %zu sections, %u)", again.nodes.size(), p.tree.nodes.size(), unsigned(l.stockCount));
                }

                {   // Hanna's log, 29 Dec: "211 were there, 0 put in, 2720 without a place": the game said of none of its own where they go
                    sh::Tree mine, nails;
                    const int root = node(mine, kRoot, 1, -1, {}), hairs = node(mine, kHairTab, 1, root, {});
                    node(mine, kInTab, sh::kTab, hairs, {0x101, 0x102}), node(mine, kLips, 1, root, {0x201}), node(mine, kArms, 1, root, {0x501});
                    node(nails, kBeardTab, 1, node(nails, 0xBB000001u, 1, -1, {}), {0x301, 0x302});
                    const auto slotOf = [](uint32_t id) -> uint32_t { return (id & 0xF0) == 0x10 ? 0xAC000010u + (id >> 8) : 0; };  // people's only: x10 to x1F
                    // hair, people's hair on a tab, makeup, nails, tattoos of the arms, of the back
                    const std::vector<sh::Section> sections = {{0, 0, false}, {0xCC000001u, 0, true}, {0, 1, false}, {0, 2, false}, {0xCC000004u, 3, false, 0}, {0xCC000005u, 4, false, 0}};
                    const std::vector<sh::Want> wants = {{0x101, 0, true}, {0x102, 0, true}, {0x103, 0, true}, {0x110, 1}, {0x120, 1}, {0x201, 2, true}, {0x202, 2, true}, {0x210, 2}, {0x301, 3, true}, {0x310, 3}, {0x501, 4, true}, {0x510, 4}, {0x610, 5}, {0x611, 5}, {0x620, 5}};
                    const sh::Put p = sh::put(mine, {nails}, wants, sections, slotOf);
                    CHECK(p.known == 0 && p.there == 5 && p.added == 8 && p.without == 2, "the game says nothing of its own: all find a place, but for two no kit is there for (%zu there, %zu put in, %zu without)", p.there, p.added, p.without);
                    CHECK(itemsOf(p.tree, kInTab) == (std::vector<uint32_t>{0x101, 0x102, 0x103}) && itemsOf(p.tree, 0xCC000001u) == std::vector<uint32_t>{0x110} && itemsOf(p.tree, kLips) == (std::vector<uint32_t>{0x201, 0x202, 0x210}), "beside the others of their list, people's hair on its tab");
                    CHECK(itemsOf(p.tree, kBeardTab) == (std::vector<uint32_t>{0x301, 0x310}) && itemsOf(p.tree, kArms) == (std::vector<uint32_t>{0x501, 0x510}) && itemsOf(p.tree, 0xCC000005u) == (std::vector<uint32_t>{0x610, 0x611}), "nails with their own section, a tattoo of a place with none on the shelf on a tab by its name");
                    const auto known = [&](uint32_t id) -> uint32_t { return id < 0x200 && id != 0x103 ? 0xE81D03EAu : slotOf(id); };
                    CHECK(sh::put(mine, {nails}, {{0x101, 0, true}, {0x102, 0, true}, {0x201, 2, true}, {0x103, 0, true}}, sections, [&](uint32_t id) { return id == 0x201 || id == 0x501 ? kLipsAt : known(id); }).without == 1, "where the game does say it, one it knows nothing of stays out");
                }

                std::set<uint32_t> ofHair, ofInk, people;
                for (const bool ink : {false, true}) for (const auto& x : wardrobe::salonPieces(ink, false)) if (x.pack) people.insert(x.id);
                uint32_t packed = 0;
                for (const auto& x : wardrobe::salonPieces(false, false)) if (x.list == "Hairstyles") { ofHair.insert(x.id); if (!packed && x.pack && x.id != hair.id && x.id != hair2.id) packed = x.id; }
                for (const auto& x : wardrobe::salonPieces(true, false)) if (x.list == "Tattoos") ofInk.insert(x.id);
                CHECK(packed != 0, "one only people have, to try");
                g_fakeCat[packed] = kHairAt;
                const auto setUp = [&] {
                    sim.shop = [&](bool ink, bool male) {
                        sh::Tree t;
                        const int root = node(t, kRoot, 1, -1, {});
                        if (ink) node(t, kArms, 1, root, {ink1.id});
                        else node(t, kInTab, sh::kTab, node(t, kHairTab, 1, root, {}), {hair.id, kStranger}), node(t, kLips, 1, root, {0x201});
                        return male ? sh::Tree{} : t;
                    };
                    sim.slotOf = [&](uint32_t id) -> uint32_t { return people.count(id) && !sim.looks_ ? 0 : id == kStranger || ofHair.count(id) ? kHairAt : id == 0x201 ? kLipsAt : ofInk.count(id) ? kArmAt : 0; };
                    g_inventory.push_back({root + 40, root + 2, kStranger, true}), atStart = g_inventory;  // what the game's save has of her besides the wardrobe
                    sim.still = true, sim.again = 0, sim.shopKind = -1, sim.shopDrops = 0, sim.highlighted = 0;
                };
                const auto real_ = [&](uint32_t id) { return [&sim, id] { sim.highlighted = id; }; };
                const auto light = g_onTime;
                float darkest = g_fullRect = 0;
                g_onTime = [&, light] { light(), darkest = std::max(darkest, g_fullRect); };
                constexpr uint64_t kBarberChair = 0xC219AE313022EC1Dull, kParlorChair = 0x5DF4C3E5E248593Eull, kParlorStool = 0x655DF4512E92C0A5ull;

                rowName = "Solace Hair Salon";
                world(true), setUp();
                const uint64_t p = (dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat}), kL);
                const auto was = items(p), jason = items(kJ);
                const Vector3 stood = g_where[p];
                bool chair = false, hovered = true, picked1 = false, picked2 = false, dressed = false;
                int onSection = 0, onPiece = 0;
                made = 0, at = g_log.size(), sim.openFor = 9, darkest = g_fullRect = 0;
                visit({{0.5, [&] { chair = chairs.size() == 1 && chairs.begin()->second.model == kBarberChair && chairs.begin()->second.seen && std::fabs(chairs.begin()->second.at.z - (stood.z - 1.0325f)) < 0.01f; dressed = on(p, hat) && on(p, cutoffs); }},
                       {0.6, [&] { sim.highlighted = kInTab, sl::blocked = 0; }}, {0.9, [&] { onSection = sl::blocked, sim.highlighted = hair.id; }}, {2.4, [&] { hovered = on(p, hair.id); onPiece = sl::blocked; }},
                       {2.5, press}, {2.7, let}, {3.4, [&] { picked1 = on(p, hair.id) && sim.again == 1; }},
                       {3.5, real_(packed)}, {4.4, press}, {4.6, let}, {6.4, [&] { picked2 = on(p, packed) && !on(p, hair.id) && sim.again == 2; }}, {6.6, real_(hair2.id)}, {8.0, [&] { hovered = hovered || on(p, hair2.id); }}});
                CHECK(sim.opens == 1 && sim.shopKind == 1 && chair && dressed && darkest == 0, "Lucia in the salon: the game's own page, the real chair where she stands, never dark (%d %d %d %d %.2f)", sim.opens, sim.shopKind, chair, dressed, darkest);
                CHECK(!hovered && picked1 && picked2, "looking puts nothing on her; what's pressed is on her, and the page is told to show it, also hair only people have (%d %d %d)", hovered, picked1, picked2);
                CHECK(onSection == 0 && onPiece > 10, "the button is kept from the game on a piece and is its own on a section (%d, %d)", onSection, onPiece);
                CHECK(items(p) == plus(was, {packed}) && items(kJ) == jason && chairs.empty() && g_where[p].x == stood.x && seen(p) && !sim.looks_, "after it: the last pick, the hat and all her clothes, no chair, where she stood");
                CHECK(asBefore() && !studio::holdsSaves() && !studio::active() && saveGap == 0 && logged("the game's save has of them what it had", at), "nothing was bought, and the game may save");

                world(true), setUp();
                dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat});
                sim.openFor = 8, at = g_log.size();
                visit({{0.8, real_(hair.id)}, {1.6, press}, {1.8, let}, {2.6, press}, {2.8, let}, {3.4, real_(kStranger)}, {4.0, press}, {4.2, let}});
                CHECK(items(kL) == plus(was, {}) || logged("AB000001", at), "pressed again: off again; one that isn't on our lists is asked for by the way of its like");
                world(true), setUp();
                dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat});
                visit({{0.8, real_(hair.id)}});
                CHECK(items(kL) == was && asBefore() && !studio::holdsSaves() && chairs.empty(), "nothing picked: as she came");

                // It doesn't come: the way before it, in the same visit
                world(true), setUp();
                dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat});
                sim.shopDrops = 1, sim.openFor = 7, at = g_log.size();
                bool second = false;
                visit({{0.5, [&] { second = chairs.size() == 1 && chairs.begin()->second.model != kBarberChair; }}, {0.8, over(hair2)}, {2.4, press}, {2.6, let}});
                CHECK(sim.opens == 2 && sim.shopKind == 0 && second && items(kL) == plus(was, {hair2.id}) && chairs.empty() && asBefore() && !studio::holdsSaves() && logged("the way before that", at), "the game's own page doesn't come: the salon of before opens at once, and works (%d %d %d)", sim.opens, sim.shopKind, second);
                // It gets no turn at all, as on Hanna's PC: this menu's own page, with all of it
                for (const bool ink : {false, true}) {
                    rowName = ink ? "Solace Tattoo Parlor" : "Solace Hair Salon";
                    world(true), setUp();
                    dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat});
                    sim.turnless = true, at = g_log.size();
                    const double asked_ = g_simTime;
                    visit({});
                    const auto& rows_ = ui::get(ui::currentMenu()).items;
                    const std::string row_ = ui::selected() >= 0 && size_t(ui::selected()) < rows_.size() ? rows_[size_t(ui::selected())].key : "";
                    CHECK(sim.opens == 1 && ui::isOpen() && backAt - asked_ < 14 && items(kL) == was && chairs.empty() && asBefore() && !studio::holdsSaves() && !studio::active() && !sim.looks_ && logged("this menu's own page opens in its place", at), "%s gets no turn: given up after 3 s, and this menu is back on its page (row \"%s\", %.1f s)", rowName, row_.c_str(), backAt - asked_);
                }
                rowName = "Solace Hair Salon";
                // Back while it's still opening: it's asked to go, and nothing is left of it
                world(true), setUp();
                dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat});
                at = g_log.size();
                const auto timed_ = g_onTime;
                g_onTime = [&, timed_] { sim.back = sim.openedAt > 0 && g_simTime > sim.openedAt - 0.6; timed_(); };
                visit({});
                CHECK(sim.opens == 1 && items(kL) == was && chairs.empty() && asBefore() && !studio::holdsSaves() && !studio::active() && logged("you left before it opened", at) && !sim.stocked, "Back while it opens: gone again, the chair too, and no second way");
                g_onTime = timed_, sim.back = false;
                // It breaks off: back as they came
                world(true), setUp();
                dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat});
                sim.breaks = true, at = g_log.size();
                visit({});
                CHECK(sim.opens == 1 && items(kL) == was && chairs.empty() && asBefore() && !studio::holdsSaves() && logged("stays shut until you start the game again", at), "it breaks off: no chair, dressed as before, and it says so");
                studio::testReset(), sim.broke = false, DeleteFileW((util::dataDir() + L"studio_opening.txt").c_str());
                // The game puts one on by itself, and keeps a record of it
                world(true), setUp();
                dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat});
                sim.openFor = 6, at = g_log.size();
                visit({{1.0, [&] { simBodies[kL].cats.push_back(kHairAt), simBodies[kL].defs.push_back(hair2.id); g_inventory.push_back({nextId++, root + 2, hair2.id, true}); for (InvItem& x : g_inventory) if (x.id == root + 40) x.worn = false; }}});
                CHECK(items(kL) == plus(was, {hair2.id}) && logged("it counts as picked", at) && asBefore() && !studio::holdsSaves() && logged("is new in the game's save: taken out again: 0", at), "one the game sells and puts on all the same counts as picked, and its save has of her what it had");
                // and one that can't be taken out: the saves stay held
                world(true), setUp();
                dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, hat});
                sim.openFor = 5, at = g_log.size();
                const auto takes = sim.take;
                sim.take = [&, takes](uint32_t it, uint64_t g_) { return it == hair2.id ? 5 : takes ? takes(it, g_) : 0; };
                visit({{1.0, [&] { g_inventory.push_back({nextId++, root + 2, hair2.id, true}); }}});
                CHECK(studio::holdsSaves() && logged("stays in the game's save", at) && logged("load your last save", at), "one that stays in the save: the game may not save any more, and it says so");
                sim.take = takes, studio::testReset();
                // A ped of your own: the way before
                world(true), setUp();
                const uint64_t own = become(kHer, {pHead, pTop, cutoffs, pShoes});
                sim.openFor = 5;
                visit({{0.8, over(hair2)}, {2.4, press}, {2.6, let}});
                CHECK(sim.shopKind == 0 && on(own, hair2.id), "for a ped of your own it's the salon of before");

                // Looking like a ped (a look over Lucia's own): the page's picture of her has it too, and what's picked goes on the look
                world(true), setUp();
                dress(kL, {pHead, pTop, cutoffs});
                const auto lookWas = items(kL);
                sim.look = true, sim.openFor = 6, at = g_log.size();
                Ped shown_;
                shown_.a = kCopy;
                sim.copyOf = [&] { return shown_; };
                bool alike = false;
                visit({{0.1, [&] { dress(kCopy, {0xD0000001u, pTop, cutoffs}); }}, {0.8, real_(hair2.id)}, {1.6, press}, {1.8, let}, {4.0, [&] { alike = on(kCopy, pHead); }}});
                CHECK(alike && logged("the look was put on the page's picture", at), "with a ped's look on, the page's picture is given that body");
                CHECK(items(kL) == plus(lookWas, {hair2.id}) && asBefore(), "and the pick is on the look, which stays");
                sim.look = false, sim.copyOf = nullptr;

                rowName = "Solace Tattoo Parlor";
                world(true), setUp();
                dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs});
                const auto tWas = items(kL);
                bool two = false, clothed = false;
                sim.openFor = 8, darkest = g_fullRect = 0;
                visit({{0.5, [&] { std::set<uint64_t> m; for (const auto& c : chairs) m.insert(c.second.model); two = m == std::set<uint64_t>{kParlorChair, kParlorStool}; clothed = on(kL, cutoffs) && on(kL, tank); }},
                       {0.8, real_(ink1.id)}, {1.6, press}, {1.8, let}, {2.4, real_(ink2.id)}, {3.4, press}, {3.6, let}});
                CHECK(sim.opens == 1 && sim.shopKind == 2 && two && clothed && darkest == 0, "Lucia in the parlor: the game's own page, with its chair and its stool (%d %d %d %d %.2f)", sim.opens, sim.shopKind, two, clothed, darkest);
                CHECK(items(kL) == plus(tWas, {ink1.id, ink2.id}) && chairs.empty() && asBefore() && !studio::holdsSaves() && sim.again == 2, "both tattoos are hers after it, the rest is as it was (%d)", sim.again);
                g_onTime = light;
                sim.shop = nullptr, sim.slotOf = nullptr, sim.still = false;
            }
