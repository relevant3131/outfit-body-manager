// 2.0.0 beta 33 (Hanna, 30 Dec: "the emotes for sitting are all floating"): where a sitting or lying animation goes (menu/src/sit.inc). A stand-in
// world of boxes and a stand-in body: standing, its middle is 0.95 m up; in one of these animations, the hips are 10 cm over where it's put.
static const uint32_t kSitSets[] = {  // the sets these tests play
    0x1C9DE9F9u, 0x49A7A885u, 0xC244946Du, 0xEF7C9ECAu, 0x03F4C5C7u, 0x3168E410u, 0x037D369Fu, 0x6808DD13u, 0x3E5C6B0Du, 0xA1D77BBFu, 0x6AA8ED08u, 0xD764A948u, 0x8236B885u, 0x780C425Au, 0xC0364B35u, 0xA16BAC02u, 0xA5EF17D5u};
static void sitTests() {
    printf("== sitting on the ground and on seats (2.0.0 beta 33)\n");
    const bool gameWas = g_fakeGame, meWas = g_fakeMe, crowdWas = g_crowd, waitWas = g_waitAdvances;
    const uint64_t modelWas = g_leadModel;
    g_fakeGame = g_fakeMe = g_crowd = g_waitAdvances = true, g_playerNow = 0x1234, g_luciaIn = true, g_inCar = false, g_fadedOut = false;
    g_leadModel = 0x6B13B6B43F959856ull;  // Lucia
    constexpr uint64_t kMe = 0x1234;
    struct Box { float x0, x1, y0, y1, bottom, top; uint64_t ped; };
    struct Body { uint32_t plays = 0; bool atSpot = false, seated = false, inPlace = false; float head = 0; Vector3 at{}; int starts = 0; };
    struct World { std::vector<Box> boxes; std::map<uint64_t, Body> b; float hips = 0.10f, feet = 0.09f; bool noProbe = false, swims = false, frozenSpot = false, noSeats = false, noBones = false; std::map<int, Vector3> hits; std::map<int, uint64_t> on; int next = 1, probes = 0; } W;
    auto answer = [&](uint64_t n, const std::vector<uint64_t>& a, uint64_t* r) {
        const uint64_t who = a.empty() ? 0 : a[0];
        auto vec = [&](size_t i) { Vector3 v; memcpy(&v, &a[i], sizeof v); return v; };
        auto num = [&](size_t i) { float f; memcpy(&f, &a[i], 4); return f; };
        switch (n) {
        case 0x5CE1AA79C886F927ull: {  // a line through the world, from above down or level
            const Vector3 f = vec(0), t = vec(2);
            const uint64_t skip = a[5];
            const int id = W.next++;
            ++W.probes;
            r[0] = uint64_t(id);
            float best = -1e9f;
            for (const Box& b : W.boxes) {
                if (b.ped && b.ped == skip) continue;
                if (f.x == t.x && f.y == t.y) {
                    if (f.x < b.x0 || f.x > b.x1 || f.y < b.y0 || f.y > b.y1 || b.top > f.z || b.top < t.z || b.top <= best) continue;
                    best = b.top, W.hits[id] = Vector3{f.x, f.y, b.top, 0}, W.on[id] = b.ped;
                } else for (float k = 0; k <= 1.f; k += 0.02f) {
                    const float x = f.x + (t.x - f.x) * k, y = f.y + (t.y - f.y) * k;
                    if (x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1 && f.z >= b.bottom && f.z <= b.top) { W.hits[id] = Vector3{x, y, f.z, 0}, W.on[id] = b.ped; break; }
                }
            }
            return true;
        }
        case 0xAEF704E212175383ull: {
            const int id = int(a[0]);
            r[0] = W.noProbe ? 1 : 2;
            *reinterpret_cast<uint64_t*>(a[1]) = W.hits.count(id);
            if (W.hits.count(id)) memcpy(reinterpret_cast<void*>(a[2]), &W.hits[id], sizeof(Vector3)), *reinterpret_cast<uint64_t*>(a[4]) = W.on[id];
            return true;
        }
        case 0x5F709C16F2C4A451ull: { const float up = 0.95f; memcpy(r, &up, 4); return true; }     // height over the ground
        case 0x91D0AAF83DCF226Aull: memcpy(r, &W.b[who].head, 4); return true;
        case 0xBA3B9AE430D463F9ull: W.b[who].head = num(2); return true;
        case 0x53E25C7ADC65CCAEull: if (!(W.frozenSpot && W.b[who].plays)) g_where[who] = vec(2); return true;
        case 0xCB50C32EB2E09E03ull: {                                                                 // at a spot
            Body& b = W.b[who];
            if (W.noSeats) return true;
            b.plays = uint32_t(a[2]), b.at = vec(3), b.head = num(5), b.seated = (a[7] & 0xFF) != 0, b.atSpot = true, b.inPlace = false, ++b.starts;
            g_where[who] = b.at;
            return true;
        }
        case 0xEDD6EAB0ADB4ABC9ull: { Body& b = W.b[who]; b.plays = uint32_t(a[2]), b.atSpot = b.seated = false, b.inPlace = true, b.at = g_where[who], ++b.starts; return true; }
        case 0xE9500D321E10C3EDull: W.b[who].plays = 0; return true;
        case 0xA837DD93CB2953EEull: return r[0] = W.b[who].plays && W.b[who].plays == uint32_t(a[2]), true;
        case 0x7F07AEBCA854B5CFull: case 0x7D37D33C55ECA06Bull: return r[0] = W.b[who].plays != 0, true;
        case 0xED6A4B3D621CD89Cull: return r[0] = W.swims, true;
        case 0xBF1794B1E83F8039ull: {                                                                 // a bone
            Vector3 v = g_where[who];
            constexpr uint64_t kThighs[2] = {65478, 6884};
            const bool pelvis = a[2] == kThighs[0] || a[2] == kThighs[1];
            if (W.noBones) return memset(r, 0, sizeof v), true;
            v.x += a[2] == kThighs[0] ? -0.09f : 0.09f;
            if (W.b[who].atSpot && W.b[who].seated) v.z += pelvis ? W.hips : 0.f;
            else v.z += pelvis ? 0.f : W.feet - 0.95f;
            return memcpy(r, &v, sizeof v), true;
        }
        default: return false;
        }
    };
    g_answer = answer;
    auto me = [&]() -> Body& { return W.b[kMe]; };
    auto near_ = [](float a, float b) { return std::fabs(a - b) < 0.02f; };
    auto logged = [](const std::string& what) { return int(std::count_if(g_log.begin(), g_log.end(), [&](const std::string& l) { return l.find(what) != std::string::npos; })); };
    auto set = [](const char* name) {  // its number, by name
        for (uint32_t h : kSitSets) { int g = 0; std::string n; if (director::animation(h, &g, &n) && n == name) return h; }
        return 0u;
    };
    auto stand = [&](float x, float y, float floor, float head) { for (auto& b : W.b) b.second.plays = 0; for (int i = 0; i < 40; ++i) g_simTime += 1 / 30.0, director::tick(g_simTime); g_where[kMe] = Vector3{x, y, floor + 0.95f, 0}, me() = Body{}, me().head = head, g_log.clear(); };
    auto wait = [&](double s) { for (const double until = g_simTime + s; g_simTime < until;) g_simTime += 1 / 30.0, director::tick(g_simTime); };
    auto play = [&](const char* name) { const uint32_t h = set(name); if (!h) return false; director::playOnMe(h), jobs::runPosted(); return true; };
    auto at = [&](float x, float y, float z) { return near_(me().at.x, x) && near_(me().at.y, y) && near_(me().at.z, z); };
    auto turned = [&](float want) { return std::fabs(std::remainder(me().head - want, 6.2831853f)) < 0.05f; };
    #define SPOT me().at.x, me().at.y, me().at.z, me().head
    const Box ground{-50, 50, -50, 50, -1, 10, 0};
    const std::vector<Box> bare = {ground};
    auto chair = [](float x, float y, int back) {  // 0.5 m, its seat 45 cm up; back: which side its backrest is on (0 none, 1 -y, 2 +y, 3 -x, 4 +x)
        std::vector<Box> v = {{x - 0.25f, x + 0.25f, y - 0.25f, y + 0.25f, 10, 10.45f, 0}};
        if (back == 1) v.push_back({x - 0.25f, x + 0.25f, y - 0.45f, y - 0.2f, 10, 10.9f, 0});
        if (back == 2) v.push_back({x - 0.25f, x + 0.25f, y + 0.2f, y + 0.45f, 10, 10.9f, 0});
        if (back == 3) v.push_back({x - 0.45f, x - 0.2f, y - 0.25f, y + 0.25f, 10, 10.9f, 0});
        if (back == 4) v.push_back({x + 0.2f, x + 0.45f, y - 0.25f, y + 0.25f, 10, 10.9f, 0});
        return v;
    };
    auto world = [&](std::vector<Box> more) { W.boxes = bare; W.boxes.insert(W.boxes.end(), more.begin(), more.end()); };

    // ---- on the ground
    world({}), stand(5, 5, 10, 1.f);
    CHECK(play("Ground Bored (Female, Male)") && me().atSpot && me().seated && at(5, 5, 10) && turned(1.f), "a ground one starts on the ground, not at her middle (%.2f %.2f %.2f, %.2f)", SPOT);
    wait(3);
    CHECK(logged("hips are 0.10 m over the surface") == 1 && logged(": moved") == 0 && at(5, 5, 10), "and the log says where the hips are");
    CHECK(play("Ground Meditate (Female, Male) #1") && at(5, 5, 10), "the next one from there: on the ground too, no lower (%.2f %.2f %.2f, %.2f)", SPOT);
    CHECK(play("Ground On Back (Female, Male)") && at(5, 5, 10), "lying down too");
    CHECK(play("Sit Ground Yoga (Female, Male)") && me().atSpot && at(5, 5, 10), "and the ones in the other groups");
    CHECK(play("Arms Crossed (Female, Male) #1") && me().inPlace && at(5, 5, 10.95f) && turned(1.f), "one standing up after it: from her feet, as before (%.2f %.2f %.2f, %.2f)", SPOT);
    wait(8);
    CHECK(near_(g_where[kMe].z, 10.95f) && !logged("feet are"), "and it's left alone");
    stand(5, 5, 10, 1.f), play("Ground Bored (Female, Male)"), wait(2), director::stopMe(), wait(0.4);
    const float soon = g_where[kMe].z;
    wait(1);
    CHECK(near_(soon, 10) && near_(g_where[kMe].z, 10.95f) && logged("was put on their feet") == 1, "Stop: if the game leaves her middle down there, she's put on her feet");
    stand(5, 5, 10, 1.f), play("Ground Bored (Female, Male)"), wait(2), director::stopMe(), g_where[kMe].z = 10.95f, wait(2);
    CHECK(!logged("was put on their feet"), "and if it doesn't, nothing");

    // ---- what the hips say
    stand(5, 5, 10, 0), W.hips = 0.62f, play("Ground Bored (Female, Male)"), wait(5);
    CHECK(near_(g_where[kMe].z + W.hips, 10.11f) && logged("moved 0.51 m down") == 1 && logged("after the move") == 1 && me().starts == 1, "hips still in the air: down onto the ground, once (%.2f)", g_where[kMe].z);
    wait(6);
    CHECK(near_(g_where[kMe].z + W.hips, 10.11f) && logged("hips are") == 2, "and then left alone");
    stand(5, 5, 10, 0), W.hips = -0.2f, play("Ground Bored (Female, Male)"), wait(5);
    CHECK(near_(g_where[kMe].z + W.hips, 10.11f), "hips in the ground: up onto it");
    stand(5, 5, 10, 0), W.hips = 0.62f, W.frozenSpot = true, play("Ground Bored (Female, Male)"), wait(8);
    CHECK(logged("it didn't help") == 1 && logged("hips are") == 2, "a move that does nothing is tried once, and said");
    W.frozenSpot = false, W.hips = 0.1f;
    stand(5, 5, 10, 0), W.feet = 0.95f, play("Arms Crossed (Female, Male) #1"), wait(5);
    CHECK(near_(g_where[kMe].z, 10.1f - 0.f) && logged("feet are 0.95 m over the floor") == 1, "one standing in the air: feet on the floor (%.2f)", g_where[kMe].z);
    W.feet = 0.09f;
    stand(5, 5, 10, 0), W.noBones = true, play("Ground Bored (Female, Male)"), wait(5), W.noBones = false;
    CHECK(at(5, 5, 10) && near_(g_where[kMe].z, 10) && logged("bones can't be read") == 1, "a body without those bones: left where it started");

    // ---- on a seat
    world(chair(5, 4.4f, 1)), stand(5, 5, 10, 0);  // she faces +y, the chair is behind her
    CHECK(play("Chair (Female, Male) #1") && me().seated && std::fabs(me().at.y - 4.4f) < 0.13f && near_(me().at.x, 5) && near_(me().at.z, 10.45f) && turned(0), "a chair behind her: on its seat, facing as she did (%.2f %.2f %.2f, %.2f)", SPOT);
    wait(3);
    CHECK(logged("on the seat behind them: 10.45, the floor 10.00") == 1 && logged("hips are 0.10 m over the surface (10.45)") == 1, "the log has the seat and the floor");
    const Vector3 first = me().at;
    play("Chair Bored (Female, Male)");
    CHECK(at(first.x, first.y, first.z) && turned(0), "the next chair one: the same seat");
    play("Ground Bored (Female, Male)");
    CHECK(at(5, 5, 10), "a ground one after it: where she stood, not on the chair");
    play("Sit Chair Drink (Female, Male) #1");
    CHECK(at(first.x, first.y, first.z), "a drink on the chair: on it as well");
    play("Arms Crossed (Female, Male) #1");
    CHECK(me().inPlace && at(5, 5, 10.95f), "standing up after it: where she stood");
    world(chair(5, 5.6f, 2)), stand(5, 5, 10, 0), play("Chair (Female, Male) #1");
    CHECK(near_(me().at.z, 10.45f) && std::fabs(me().at.y - 5.6f) < 0.13f && turned(3.14159f), "a chair in front of her: on it, turned round (%.2f %.2f %.2f, %.2f)", SPOT);
    world(chair(5.65f, 5, 1)), stand(5, 5, 10, 0), play("Chair (Female, Male) #1");
    CHECK(near_(me().at.z, 10.45f) && std::fabs(me().at.x - 5.65f) < 0.13f && turned(0), "one beside her, its back to one side: away from the back (%.2f %.2f %.2f, %.2f)", SPOT);
    world(chair(5, 5.7f, 1)), stand(5, 4.8f, 10, 0), play("Chair (Female, Male) #1");
    CHECK(near_(me().at.z, 10.45f) && me().at.y > 5.5f && me().at.y < 5.95f && turned(0), "from behind the chair: over its back, facing its way (%.2f %.2f %.2f, %.2f)", SPOT);
    {   // a table is no chair, and a chair at one is
        const Box table{4.4f, 5.6f, 5.3f, 6.1f, 10, 10.75f, 0};
        world({table}), stand(5, 5, 10, 0), play("Chair At Table (Female, Male) #1");
        CHECK(near_(me().at.z, 10) && me().plays == set("Ground (Female, Male) #1"), "a table isn't sat on (%.2f %.2f %.2f, %.2f)", SPOT);
        auto v = chair(5, 4.95f, 1);
        v.push_back(table), world(v), stand(5.6f, 4.95f, 10, 0), play("Chair At Table (Female, Male) #1");
        CHECK(near_(me().at.z, 10.45f) && std::fabs(me().at.x - 5) < 0.13f && turned(0), "from the side of a chair at a table: facing the table (%.2f %.2f %.2f, %.2f)", SPOT);
        g_where[kMe] = {}, stand(5, 4.95f, 10.45f, 0), play("Chair At Table (Female, Male) #1");
        CHECK(near_(me().at.z, 10.45f), "standing on that chair: it, not the table (%.2f %.2f %.2f, %.2f)", SPOT);
        world({{4.7f, 5.3f, 4.3f, 4.8f, 10, 10.75f, 0}}), stand(5, 5, 10, 0), play("Bar Stool (Female, Male) #1");
        CHECK(near_(me().at.z, 10.75f), "a bar stool");
    }
    world({{0, 10, 4.7f, 4.8f, 10, 13, 0}, {4, 6, 4, 4.7f, 10, 10.45f, 0}}), stand(5, 5, 10, 0), play("Bench (Female, Male) #1");
    CHECK(near_(me().at.z, 10), "a bench on the other side of a wall isn't used (%.2f %.2f %.2f, %.2f)", SPOT);
    {   // people aren't furniture
        g_peds[0x7101] = 0x55;
        world({{4.7f, 5.3f, 4.3f, 4.8f, 10, 10.5f, 0x7101}}), stand(5, 5, 10, 0), play("Chair (Female, Male) #1");
        CHECK(near_(me().at.z, 10), "somebody sitting behind her is no seat");
        g_peds.erase(0x7101);
    }

    // ---- ledges, steps, curbs
    W.boxes = {{-50, 50, -50, 5.4f, -1, 10, 0}, {-50, 50, 5.4f, 50, -1, 7, 0}}, stand(5, 5, 10, 0), play("Ledge (Female, Male) #1");
    CHECK(near_(me().at.z, 10) && me().at.y > 5.1f && me().at.y < 5.4f && turned(0), "on a ledge: at its edge, legs over it (%.2f %.2f %.2f, %.2f)", SPOT);
    world({{4, 6, 4, 4.7f, 10, 10.8f, 0}}), stand(5, 5, 10, 0), play("Ledge (Female, Male) #1");
    CHECK(near_(me().at.z, 10.8f) && turned(0), "a low wall behind her is one too");
    W.boxes = {{-50, 50, -50, 5.2f, -1, 10, 0}, {-50, 50, 5.2f, 50, -1, 9.85f, 0}}, stand(5, 5, 10, 0), play("Curb (Female, Male)");
    CHECK(near_(me().at.z, 10) && me().at.y > 4.95f && turned(0), "a curb");
    W.boxes = bare;
    for (int i = 0; i < 8; ++i) W.boxes.push_back({3, 7, 4.8f - 0.3f * i - 0.3f, 4.8f - 0.3f * i, 10, 10.17f * 1 + 0.17f * i, 0});
    stand(5, 5, 10, 0), play("Steps (Female, Male)");
    CHECK(me().at.z > 10.1f && me().at.z < 10.55f && turned(0), "stairs behind her: on a step (%.2f %.2f %.2f, %.2f)", SPOT);

    // ---- nothing to sit on
    world({}), stand(5, 5, 10, 0), g_log.clear();
    CHECK(play("Chair Bored (Female, Male)") && me().plays == set("Ground Bored (Female, Male)") && at(5, 5, 10) && logged("nothing to sit on there") == 1, "no chair: bored on the ground instead, and it's said");
    play("Sofa Middle Watch TV (Female, Male)");
    CHECK(me().plays == set("Ground (Female, Male) #1") && at(5, 5, 10), "no sofa: sitting on the ground");
    play("Sofa On Back Lside (Female, Male)");
    CHECK(me().plays == set("Sofa On Back Lside (Female, Male)") && at(5, 5, 10), "lying ones lie on the ground");
    world({{4, 6, 3.5f, 6.5f, 10, 10.5f, 0}}), stand(5, 5.8f, 10.5f, 0), play("Sofa On Back Lside (Female, Male)");
    CHECK(at(5, 5.8f, 10.5f), "and on the bed she stands on");
    for (const auto& h : kSitSets) { int g = 0; std::string n; if (!director::animation(h, &g, &n)) CHECK(false, "a set in this test is gone (%08X)", h); }

    // ---- where nothing can be told
    world({}), W.noProbe = true, stand(5, 5, 10, 0), play("Ground Bored (Female, Male)");
    CHECK(at(5, 5, 10), "no answer to the lines: the game's own height over the ground (%.2f)", me().at.z);
    W.noProbe = false, W.swims = true, stand(5, 5, 10, 0), play("Ground Bored (Female, Male)");
    CHECK(at(5, 5, 10.95f), "swimming: as before");
    W.swims = false, W.noSeats = true, world(chair(5, 4.4f, 1)), stand(5, 5, 10, 0), play("Chair (Female, Male) #1");
    CHECK(me().inPlace && at(5, 5, 10.95f), "the game doesn't take the spot: in place, as before");
    W.noSeats = false;

    // ---- the Director: Play Where They Stand, moving, scenes
    omui::useNewMenu(true);
    auto image = [] { return ui::currentMenu() < 0 ? std::string() : page().image; };
    auto director_ = [&](const char* row) { if (!ui::isOpen()) key(VK_F3), frames(4); while (image() != "home_new") key(VK_BACK); for (const char* r : {"Director", row}) if (rowOf(r) >= 0) ui::select(rowOf(r)), key(VK_RETURN), frames(4); };
    auto press = [](const std::string& row) { const int r = rowOf(row); if (r >= 0) ui::select(r), key(VK_RETURN), frames(2), jobs::runPosted(); return r >= 0; };
    world(chair(5, 4.4f, 1)), stand(5, 5, 10, 0);
    director_("Animation");
    CHECK(press("Play Where They Stand") && press("Sit") && press("Chair (Female, Male) #1") && me().plays == set("Chair (Female, Male) #1") && at(5, 5, 10.45f) && turned(0), "Play Where They Stand: a chair one at a chair's height, right where she is (%.2f %.2f %.2f, %.2f)", SPOT);
    director_("Animation"), press("Play Where They Stand");
    stand(5, 5, 10, 0), play("Ground Bored (Female, Male)"), wait(0.5);
    director_("Place Them"), press("Move Up");
    const float raised = g_where[kMe].z;
    wait(8);
    CHECK(near_(raised, 10.25f) && near_(g_where[kMe].z, raised) && me().plays, "Move Up keeps her sitting and where she was put (%.2f, %.2f)", raised, g_where[kMe].z);
    play("Arms Crossed (Female, Male) #1");
    CHECK(near_(me().at.z, 10.95f), "and standing up from there is on her feet (%.2f)", me().at.z);
    {   // a scene: everybody exactly where they were, whatever is there now
        std::filesystem::create_directories(g_root + "mods/OutfitBodyManager/library/scenes");
        auto scene = [&](const char* anim, bool seated, float z) {
            if (FILE* o = fopen((g_root + "mods/OutfitBodyManager/library/scenes/sit-test.json").c_str(), "wb"))
                fprintf(o, "{\"type\":\"scene\",\"format\":1,\"name\":\"Sit Test\",\"data\":{\"v\":1,\"spot\":{\"x\":5,\"y\":5,\"z\":10.95,\"h\":0},\"people\":[{\"model\":\"0000000000000055\",\"name\":\"Bob\",\"x\":2,\"y\":2,\"z\":%.2f,\"h\":1,\"anim\":\"%08X\",\"anim_name\":\"%s\",\"seated\":%s}]}}", z, set(anim), anim, seated ? "true" : "false"), fclose(o);
            stand(5, 5, 10, 0), director_("My Scenes");
            press("Sit Test"), press("Go There"), jobs::runPosted(), jobs::runPosted();
            wait(8);
            for (auto& b : W.b) if (b.first != kMe && b.second.plays == set(anim)) return b.second;
            return Body{};
        };
        world(chair(7, 7, 1));
        const Body b = scene("Chair (Female, Male) #1", true, -0.60f);
        CHECK(b.plays && b.seated && near_(b.at.x, 7) && near_(b.at.y, 7) && near_(b.at.z, 10.35f) && std::fabs(b.head - 1) < 0.01f, "a saved scene: the same animation at the very spot it was saved at (%.2f %.2f %.2f)", b.at.x, b.at.y, b.at.z);
        CHECK(!logged(": moved") && !logged("nothing to sit on"), "nobody in it is moved");
        director_("Remove Everyone");
        const Body c = scene("Sit Chair Drink (Female, Male) #1", false, 0);
        CHECK(c.plays && c.inPlace && near_(c.at.z, 10.95f), "one saved before beta 33 plays the way it did then");
        director_("Remove Everyone");
        std::filesystem::remove(g_root + "mods/OutfitBodyManager/library/scenes/sit-test.json");
    }
    if (ui::isOpen()) key(VK_F3), frames(6);
    #undef SPOT
    g_answer = {}, g_log.clear();
    g_fakeGame = gameWas, g_fakeMe = meWas, g_crowd = crowdWas, g_waitAdvances = waitWas, g_leadModel = modelWas;
}
