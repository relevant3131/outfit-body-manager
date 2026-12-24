// Outfit & Body Manager - the stable version and newer, unstable ones (Nate: "people who are on any version after 1.3.2 get
// prompted ingame and on the app to revert to the stable version").
//
// The menu never goes on the internet. Which version is the stable one is kStable below, or what the desktop app wrote
// in channel.ini after it asked GitHub. The menu can't replace its own file while the game has it loaded either, so the
// change itself is the app's: here it only asks once, remembers the answer (the app reads the same file, so a no here is
// a no there), and says what to do next.
#include "channel.h"
#include "obm_engine.h"
#include "omui.h"
#include "omversion.h"

namespace {
const char kStable[] = "1.3.2";
std::string g_stable = kStable, g_channel, g_asked;
bool g_done = false;  // nothing more to ask this session
double g_openSince = 0;

std::string running() {
#ifdef OBM_TEST  // the tests run as any version
    if (const char* v = getenv("OBM_TEST_VERSION")) return v;
#endif
    return OM_VERSION;
}
std::wstring path() { return util::dataDir() + L"channel.ini"; }
bool parse(const std::string& s, int out[4]) {
    out[0] = out[1] = out[2] = out[3] = 0;
    int n = 0, digits = 0;
    for (char c : s) {
        if (c >= '0' && c <= '9') {
            if (++digits > 4) return false;
            out[n] = out[n] * 10 + (c - '0');
        } else if (c == '.' && digits && n < 3) ++n, digits = 0;
        else return false;
    }
    return digits && n >= 2;
}
void read() {  // again each time it's needed: the app can write it while the game runs
    util::Ini ini;
    if (!ini.load(path())) return;
    int v[4];
    const std::string s = ini.get("stable"), c = ini.get("channel");
    if (parse(s, v)) g_stable = s;
    g_channel = c == "newer" || c == "stable" ? c : "";
    g_asked = ini.get("asked");
}
void write(const char* key, const std::string& value) {
    util::Ini ini;
    ini.load(path());  // keeps what the app wrote
    ini.set(key, value);
    if (!ini.save(path(), "# Outfit & Body Manager: the stable version, and which one you chose\n")) util::log("channel: couldn't write channel.ini");
}
bool aboveStable() { return channel::compare(running(), g_stable) > 0; }
void sayHow() {
    util::notify("To go back to %s: close the game, open the Outfit & Body Manager app on your PC and press Go back to %s "
                 "(or Versions, on its left). Your outfits, characters and codes stay.", g_stable.c_str(), g_stable.c_str());
}
void onBack(void*) {
    write("channel", "stable");  // the app offers it as soon as it opens
    g_channel = "stable";
    util::log("channel: %s asked for; the app puts it in", g_stable.c_str());
    sayHow();
    ui::refresh();
}
void onStay(void*) {
    write("channel", "newer");
    g_channel = "newer";
    util::log("channel: stays on %s", running().c_str());
    util::toast("You stay on %s. Settings > About says how to go back.", running().c_str());
    ui::refresh();
}
void ask() {
    omui::choose(util::fmt("%s is the stable, recommended version. You're on %s, which is newer but unstable. Go back? Your "
                           "saves and codes stay either way.", g_stable.c_str(), running().c_str()),
                 "Go Back to " + g_stable, onBack, "Stay on " + running(), onStay, nullptr);
}
}  // namespace

namespace channel {
int compare(const std::string& a, const std::string& b) {
    int x[4], y[4];
    if (!parse(a, x) || !parse(b, y)) return 0;
    for (int i = 0; i < 4; ++i)
        if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
void tick() {
    if (g_done) return;
    if (!ui::isOpen()) { g_openSince = 0; return; }
    const double now = util::now();
    if (!g_openSince) g_openSince = now;
    // a moment after it opens, so a press meant for the menu doesn't answer it; never in a mission, over a change that's
    // going on, or over another question or typing
    if (now - g_openSince < 0.6 || weatherfix::missionNow() == 1 || jobs::busy() || omui::workingShown() || omui::modalShown()) return;
    read();
    g_done = true;
    if (!aboveStable() || g_channel == "newer" || g_asked == g_stable) return;
    write("asked", g_stable);  // once for each stable version, answered or not
    ask();
}
void row(ui::Menu& m) {
    read();
    if (!aboveStable()) {
        m.info("Version", "Outfit & Body Manager.", running);
        return;
    }
    m.info("Version", util::fmt("Newer, but unstable. The stable, recommended version is %s.", g_stable.c_str()), running);
    m.action("Go Back to " + g_stable, "The stable version. The game can't replace the menu while it runs, so the app on your PC does it: this says how. "
             "Your outfits, characters and codes stay.", ask);
}
#ifdef OBM_TEST
void testStart() { g_done = false, g_openSince = 0, g_stable = kStable, g_channel.clear(), g_asked.clear(); }  // the game started again
#endif
}  // namespace channel
