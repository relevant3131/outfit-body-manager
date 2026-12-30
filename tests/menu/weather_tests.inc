// 2.0.0 beta 31 (Hanna, 30 Dec: the weather does not save): a picked weather stays, against a stand-in for the game's weather, a
// fix for stuck weather like the runner's (its rule: a forced or stopped weather that stands SECS in free roam is let go), another mod that
// holds its own, missions, loads and restarts. The game's clock moves by hand: weather::tick(now).
namespace weather { void testAnew(); int testIndex(const char* id); void testKeep(bool on); void testChanged(); int testSnow(); void snowOn(int level); void snowOff(); }
namespace weatherfix { extern Sky simSky; }
static void weatherTests() {
    printf("== the weather you pick stays (2.0.0 beta 31)\n");
    const uint32_t kOwn1 = 0xF5D36C70, kOwn2 = 0x7CA23E01, sunny = util::joaat("am_sunny"), foggy = util::joaat("am_fog"), rainy = util::joaat("am_rain"), stormy = util::joaat("am_thunder_storm");
    struct W { uint32_t prev = 0, next = 0; int forced = -1; bool frozen = false, black = false, scene = false; int sets = 0, turns = 0; float wind = -1; uint32_t module = 0; std::set<uint32_t> unknown; } w;
    const auto game = [&] { w.prev = kOwn1, w.next = kOwn2, w.forced = -1; };
    const auto force = [&](uint32_t h) { w.prev = w.next = h, w.forced = int(h & 0xFF); };
    game();
    bool known = true;
    const auto sky = [&] { weatherfix::simSky.known = known, weatherfix::simSky.forced = w.forced, weatherfix::simSky.frozen = w.frozen; };
    const auto answerWas = g_answer;
    g_answer = [&](uint64_t n, const std::vector<uint64_t>& a, uint64_t* r) {
        switch (n) {
        case 0x01F6A4A5A6E8B0E5ull:
            if (w.unknown.count(uint32_t(a[0]))) return true;
            ++w.sets;
            if (a[1] && a[2]) force(uint32_t(a[0]));
            else game();
            return sky(), true;
        case 0x247EEB5028B53208ull: w.turns += w.frozen != (a[0] != 0), w.frozen = a[0] != 0; return sky(), true;
        case 0x4358CD16B414BD51ull: return r[0] = w.prev, true;
        case 0x0A2C87B322A9F541ull: *reinterpret_cast<uint32_t*>(a[0]) = w.forced >= 0 ? w.next : 0; return true;
        case 0x20D007B80AB8D37Full: return r[0] = w.black, true;
        case 0x5729033625EDA6F2ull: return r[0] = w.scene, true;
        case 0x6471F11FF69D8A77ull: return r[0] = 0x1234, true;
        case 0xD1F0E9882BD42914ull: return r[0] = 1, true;
        case 0x09D5557CAEFDE2C9ull: return r[0] = w.next, true;
        case 0xECE1B51627A201A3ull: return game(), sky(), true;
        case 0x23FB56602FF3D27Dull: return memcpy(&w.wind, &a[0], 4), true;
        default: break;
        }
        return false;
    };
    weatherfix::simMission = 0;
    const auto readFile = [](const std::string&) { std::string x; for (const std::string& l : util::readLines(util::stateDir() + L"weather.ini")) x += l + "\n"; return x; };
    const std::string file = g_root + "mods/OutfitBodyManager/weather.ini";
    remove(file.c_str());
    const double before = g_simTime;
    double& t = g_simTime;
    double stood = 0, limit = 0; int key = -2, letGo = 0, wrong = 0, frames = 0;  // the runner's fix
    uint32_t want = 0;
    bool insists = false; uint32_t theirs = 0; double nextTheirs = 0; int theirPuts = 0;
    const auto live = [&](double secs) {
        for (double end = t + secs; t < end; t += 1.0 / 30) {
            sky();
            weather::tick(t);
            sky();
            ++frames, wrong += want && w.next != want;
            if (insists && t >= nextTheirs) { nextTheirs = t + 0.5; if (w.next != theirs) force(theirs), ++theirPuts; }
            const int now = w.forced * 2 + w.frozen;
            if (now != key) key = now, stood = 0;
            if (limit > 0 && weatherfix::simMission != 1 && (w.forced >= 0 || w.frozen) && (stood += 1.0 / 30) >= limit) game(), w.frozen = false, stood = 0, key = -2, ++letGo;
        }
    };
    const auto idx = [](const char* id) { return weather::testIndex(id); };
    const auto again = [&] { game(), w.frozen = false, w.wind = -1, weather::testAnew(), g_logged.clear(), wrong = frames = letGo = 0, want = 0; };
    const auto fresh = [&] { DeleteFileW((util::stateDir() + L"weather.ini").c_str()), again(); };  // nothing picked before
    weather::testAnew();

    live(3);
    CHECK(w.sets == 0 && w.turns == 0, "nothing picked: the game's weather is left alone");
    weather::apply(idx("am_sunny")), want = sunny, live(300);
    CHECK(wrong == 0 && w.sets == 1 && w.turns == 0, "picked, and nothing lets go of it: set once in five minutes, nothing else asked of the game");
    CHECK(readFile(file).find("weather=am_sunny") != std::string::npos, "and it's written down for the next start");

    for (double secs : {30.0, 15.0, 120.0}) {  // after a save, after a mission, otherwise
        fresh(), limit = secs, weather::apply(idx("am_sunny")), want = sunny, w.sets = 0, live(600);
        CHECK(letGo == 1 && w.sets == 1 && wrong == 0, "a fix that lets go of stuck weather after %d s: put back in the same frame, and it never gets to it again in ten minutes", int(secs));
        CHECK(logged("something let go of it") == 1 && logged("kept Sunny") == 1 && !w.frozen, "the log says so once, and the game's weather runs in between");
    }
    fresh(), weather::testKeep(true), weather::apply(idx("am_sunny")), want = sunny, limit = 30, live(300);
    CHECK(letGo == 1 && wrong == 0 && w.frozen, "the same with Keep on Missions on, where the game's weather stands still");
    limit = 0, known = false;
    fresh(), weather::apply(idx("am_sunny")), want = sunny, live(5), game(), live(0.1);
    CHECK(w.next == sunny && logged("kept Sunny") == 1, "where the game's memory can't be read (another build) it's put back by what the sky shows");
    known = true;

    fresh(), limit = 30, weather::apply(idx("am_sunny")), live(5), weather::apply(idx("am_fog")), want = foggy, live(100);
    CHECK(wrong == 0 && w.next == foggy, "another pick: that one stays");
    weather::backToNormal(), want = 0, w.sets = 0, live(100);
    CHECK(w.next == kOwn2 && w.sets == 0 && !w.frozen, "Back to Normal Weather: the game's own from then on");

    // Missions
    fresh(), limit = 0, weather::apply(idx("am_sunny")), live(5);
    weatherfix::simMission = 1, live(1), force(stormy), w.sets = 0, live(60);
    CHECK(w.next == stormy && w.sets == 0 && logged("waits: a mission") == 1, "a mission sets its own weather: it has it");
    game(), live(20);
    CHECK(w.sets == 0, "and the hours it leaves to the game stay the game's");
    force(stormy), weatherfix::simMission = 0, live(2);
    CHECK(w.next == stormy, "the mission is over: not at once");
    live(2);
    CHECK(w.next == sunny, "then yours is back, over the weather the mission left behind");
    w.scene = true, live(1), force(foggy), live(5);
    CHECK(w.next == foggy, "a cutscene has its own too");
    w.scene = false, live(4);
    CHECK(w.next == sunny, "and yours is back after it");
    weather::testKeep(true), weatherfix::simMission = 1, live(1), force(stormy), live(1);
    CHECK(w.next == sunny, "with Keep on Missions it stays on a mission too");
    insists = true, theirs = stormy, nextTheirs = t, w.sets = 0, live(60);
    CHECK(w.next == stormy && w.sets <= 10 && logged("Another mod keeps") == 0, "a mission that sets its own again and again has it after a few seconds, no flicker for the rest of it");
    insists = false, weatherfix::simMission = 0, live(5), weather::testKeep(false);
    CHECK(w.next == sunny, "and yours is back after that one");

    // Another mod's weather
    fresh(), weather::apply(idx("am_sunny")), live(5), force(foggy), w.sets = 0, live(60);
    CHECK(w.next == foggy && w.sets == 0 && logged("Another mod keeps") == 0, "a weather picked in another mod's menu is the newer one: yours waits, and nothing is said");
    game(), live(2);
    CHECK(w.next == kOwn2, "let go there: a moment to see whether it comes back");
    live(2);
    CHECK(w.next == sunny, "then yours is on again");
    fresh(), limit = 30, insists = true, theirs = foggy, nextTheirs = 0, theirPuts = 0, live(2), weather::apply(idx("am_sunny")), w.sets = 0, live(300);
    CHECK(w.next == foggy && w.sets == 0 && logged("Another mod keeps") == 1, "another mod that holds its weather: yours gives way at once, also each time the runner lets go of theirs, and you're told why, once");
    insists = false, live(60);
    CHECK(w.next == sunny, "turned off there: yours is back by itself");
    fresh(), limit = 0, weather::testKeep(true), insists = true, live(2), weather::apply(idx("am_sunny")), w.sets = 0, live(60);
    CHECK(w.next == foggy && w.sets <= 4 && logged("Another mod keeps") == 1, "with Keep on Missions on both of them: a few tries, then no flicker");
    insists = false;
    fresh(), weather::apply(idx("am_sunny")), live(3), g_logged.clear();
    { int gone = 0; for (int k = 0; k < 900; ++k) { live(1.0 / 30); if (w.next == sunny) game(), ++gone; } CHECK(gone < 12 && logged("Another mod keeps") == 1, "something that lets go of it again and again: it isn't fought over"); }
    live(40);
    CHECK(w.next == sunny, "and it's tried again half a minute later");

    // A load, a restart
    fresh(), weather::apply(idx("am_sunny")), live(5), w.black = true, live(1), force(stormy), live(1), game(), live(1), force(kOwn1), live(1);
    CHECK(w.next == sunny, "a load: yours is on before the screen comes back");
    w.black = false, want = sunny, wrong = 0, live(30);
    CHECK(wrong == 0, "and stays");
    again(), live(0.5);
    CHECK(w.next == kOwn2, "the game started again: not before you're in the world");
    live(2);
    CHECK(w.next == sunny && logged("back as you left it: Sunny") == 1, "then your pick is back");
    weather::applyName("am_fog"), live(3);
    CHECK(w.next == foggy, "a scene's weather goes on");
    want = foggy, limit = 30, wrong = 0, live(100), limit = 0;
    CHECK(wrong == 0, "and is held like a pick");
    again(), live(3);
    CHECK(w.next == sunny, "the next start has your own pick, not the scene's");
    weather::backToNormal(), weather::testChanged(), live(3), again(), w.sets = 0, live(5);
    CHECK(w.next == kOwn2 && w.sets == 0, "Back to Normal Weather stays that way after a restart");
    w.unknown = {sunny}, weather::apply(idx("am_sunny")), w.sets = 0, live(30);
    CHECK(w.sets == 0 && logged("NOT TAKEN") == 1 && readFile(file).find("am_sunny") == std::string::npos, "a weather this game hasn't loaded isn't tried again and again, nor kept");
    w.unknown.clear();

    // Rain, wind and snow
    fresh(), weather::apply(idx("am_sunny")), weather::snowOn(2), live(3);
    CHECK(w.next == util::joaat("am_drizzle"), "Snow brings its own sky");
    limit = 30, want = w.next, wrong = 0, live(100), limit = 0;
    CHECK(wrong == 0, "and that stays too");
    weather::testChanged(), live(2), again(), live(3);
    CHECK(w.next == util::joaat("am_drizzle") && weather::testSnow() == 2, "after a restart it still snows");
    weather::apply(idx("am_fog")), live(2), again(), live(3);
    CHECK(w.next == foggy && weather::testSnow() == 2, "a sky picked over the snow comes back over it");
    weather::snowOff(), live(1);
    CHECK(w.next == foggy, "Snow off leaves the sky you picked last");
    weather::testChanged(), live(2), again(), live(3);
    CHECK(w.next == foggy && weather::testSnow() == 0, "and none is there after the next restart");
    FILE* f = fopen(file.c_str(), "wb"); fputs("weather=nonsense\nrain=99\nwind=-4\nsnow=abc\non_missions=7\n", f), fclose(f);
    again(), w.sets = 0, live(5);
    CHECK(w.sets == 0 && w.wind == -1, "a damaged file does nothing");
    (void)rainy;
    again(), remove(file.c_str()), weatherfix::simMission = -1, weatherfix::simSky = {}, g_answer = answerWas, g_simTime = std::max(before, g_simTime);
}
