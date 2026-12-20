// Outfit & Body Manager 1.2.0: clothing pictures (clothpics.h says what they are).
//
// How a picture is made, without slowing the game: nothing happens unless the menu is open on a Wardrobe list with
// Preview While Browsing on, the piece is on the character, the camera is on it, and the character has stood still for a
// moment. Then, once:
//   1. the part of the screen the piece is in is copied from the game's frame (a GPU copy, no waiting);
//   2. for the black background, the character is hidden for a few frames, which are copied too, while the frame from
//      before is shown in their place (the picture on screen holds still for a moment, nothing disappears);
//   3. on a thread of its own, the two are compared: what changed is the character, cut out onto black, framed on the
//      piece, made 224 pixels square and saved as a PNG.
// One picture at a time, at most one every half second; a piece that couldn't be pictured isn't tried again this session.
#include "clothpics.h"
#include "clothpics_gpu.h"
#include "obm_engine.h"
#include "omui.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace clothpics {
namespace {
constexpr int kSize = 224;  // the picture's width and height in pixels

// ---- Settings and files ------------------------------------------------------------------------------------------------
bool g_on = true, g_black = true;
std::wstring dir() { return util::dataDir() + L"pictures\\"; }
std::wstring iniPath() { return util::dataDir() + L"pictures.ini"; }
std::wstring fileOf(uint64_t model, uint32_t item) {
    return dir() + util::toWide(util::fmt("%016llX_%08X.png", (unsigned long long)model, item));
}

// ---- The pictures shown ---------------------------------------------------------------------------------------------
typedef int (*CreateTextureFn)(const char*);
typedef int (*FromPixelsFn)(const uint32_t*, int, int);
template <class F> F vhFn(const char* name) {
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    return vh ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(vh, name))) : nullptr;
}
struct Pic { int tex = -1; bool known = false; };
std::map<std::pair<uint64_t, uint32_t>, Pic> g_pics;  // what's known of each (model, item): its texture, or none yet
std::set<std::pair<uint64_t, uint32_t>> g_tried;        // couldn't be pictured this session: not tried again
int g_made = 0;                                         // pictures on disk (counted at start, then as they're made)

int textureOf(uint64_t model, uint32_t item) {
    Pic& p = g_pics[{model, item}];
    if (p.known) return p.tex;
    p.known = true;
    const std::wstring f = fileOf(model, item);
    if (!util::fileExists(f)) return p.tex = -1;
    if (auto create = vhFn<CreateTextureFn>("createTexture")) p.tex = create(util::toUtf8(f).c_str());
    return p.tex;
}

// ---- The picture being made -----------------------------------------------------------------------------------------
enum State { Waiting, Pending, Asked, Hidden, Reading, Making };
State g_state = Waiting;
double g_at = 0, g_next = 0;
uint32_t g_item = 0;
uint64_t g_model = 0;
Ped g_who;
int g_hideAt = 0, g_failures = 0;
bool g_hidOne = false, g_started = false;
double g_startTry = 0;
std::mutex g_doneMu;
bool g_done = false, g_doneOk = false;
Image g_doneImg;

void unhide() {
    if (!g_hidOne) return;
    if (game::exists(g_who)) ENTITY::SET_ENTITY_VISIBLE(g_who, TRUE);
    g_hidOne = false;
    clothgpu::characterBack();
}
void giveUp(const char* why, bool tryAgain = false) {
    unhide();
    clothgpu::abort();
    if (!tryAgain && g_item) g_tried.insert({g_model, g_item});
    if (why) util::log("clothing pictures: %08X not pictured: %s", g_item, why);
    g_state = Waiting;
    g_next = util::now() + 0.5;
}
// Where the piece is on screen: a box around the part the camera is on, in front of and around the character.
bool regionOf(const Ped& p, int part, clothgpu::Region* r) {
    static const float kLo[6] = {-1.02f, 0.42f, -0.18f, -0.98f, -1.08f, -0.30f};
    static const float kHi[6] = {0.86f, 0.86f, 0.62f, 0.18f, -0.62f, 0.48f};
    static const float kHalf[6] = {0.42f, 0.17f, 0.36f, 0.28f, 0.24f, 0.46f};
    const int k = part >= 0 && part < 6 ? part : 0;
    const Vector3 at = game::coords(p), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(p);
    float x0 = 2, y0 = 2, x1 = -1, y1 = -1;
    for (int i = 0; i < 8; ++i) {
        const float side = (i & 1) ? kHalf[k] : -kHalf[k], depth = (i & 2) ? 0.22f : -0.22f, z = (i & 4) ? kHi[k] : kLo[k];
        const Vector3 w{at.x + f.y * side + f.x * depth, at.y - f.x * side + f.y * depth, at.z + z};
        float sx, sy;
        if (!game::worldToScreen(w, &sx, &sy)) return false;
        x0 = std::min(x0, sx), x1 = std::max(x1, sx), y0 = std::min(y0, sy), y1 = std::max(y1, sy);
    }
    // a square (in pixels) around it, a little bigger, kept on screen
    float ww = 1920, wh = 1080;
    omui::windowSize(&ww, &wh);
    const float aspect = ww / std::max(1.f, wh);
    const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    float side = std::max((x1 - x0) * aspect, y1 - y0) * 1.12f;  // in screen heights
    side = std::min(side, 0.96f);
    float rx0 = cx - side / aspect / 2, rx1 = cx + side / aspect / 2, ry0 = cy - side / 2, ry1 = cy + side / 2;
    if (ry0 < 0) ry1 -= ry0, ry0 = 0;
    if (ry1 > 1) ry0 -= ry1 - 1, ry1 = 1;
    ry0 = std::max(0.f, ry0);
    rx0 = std::max(0.f, rx0), rx1 = std::min(1.f, rx1);
    // never the menu or its card: the region moves away from them, or is cut short
    float u0, u1;
    if (omui::screenUsed(&u0, &u1) && rx0 < u1 && rx1 > u0) {
        const float w = rx1 - rx0;
        if (u0 < 0.5f) rx0 = std::max(rx0, u1 + 0.005f), rx1 = std::min(1.f, std::max(rx1, rx0 + w));
        else rx1 = std::min(rx1, u0 - 0.005f), rx0 = std::max(0.f, std::min(rx0, rx1 - w));
        if (rx0 < u1 && rx1 > u0) return false;
        if (rx1 - rx0 < w * 0.6f) return false;
    }
    r->x0 = rx0, r->x1 = rx1, r->y0 = ry0, r->y1 = ry1;
    return rx1 - rx0 > 0.02f && ry1 - ry0 > 0.04f;
}
void finish(uint32_t item, uint64_t model, bool hold) {
    g_state = Making;
    std::thread([item, model, hold] {
        int w = 0, h = 0;
        std::vector<std::vector<uint32_t>> frames;
        Image out;
        bool ok = false, cut = false;
        if (clothgpu::take(&w, &h, &frames) && !frames.empty()) {
            Image with{w, h, std::move(frames[0])};
            std::vector<Image> without;
            if (hold)
                for (size_t i = 1; i < frames.size(); ++i) without.push_back(Image{w, h, std::move(frames[i])});
            ok = makePicture(with, without, kSize, &out, &cut);
            if (ok) {
                CreateDirectoryW(dir().c_str(), nullptr);
                ok = util::writeFile(fileOf(model, item), pngBytes(out));
            }
            util::log("clothing pictures: %08X %s (%dx%d, %s)", item, ok ? "pictured" : "couldn't be saved", w, h,
                      cut ? "cut out on black" : hold ? "couldn't be cut out: as it was" : "as it was");
        }
        std::lock_guard<std::mutex> lock(g_doneMu);
        g_done = true, g_doneOk = ok, g_doneImg = std::move(out);
    }).detach();
}

// The card beside the menu for a Wardrobe row.
bool fillCard(const std::string& id, ui::Card* c) {
    if (!g_on || busy()) return false;  // nothing over the screen while a picture is taken
    const uint32_t item = uint32_t(strtoul(id.c_str(), nullptr, 16));
    const Ped me = game::me();
    if (!item || !game::exists(me)) return false;
    const uint64_t model = game::modelOf(me);
    c->aspect = 1.f;
    c->tex = textureOf(model, item);
    if (c->tex >= 0) return true;
    if (g_tried.count({model, item})) c->note = "No picture: this one couldn't be pictured.";
    else if (!g_started && g_startTry > 0) c->note = "Pictures need ViceHook 0.14 or newer.";
    else c->note = "No picture yet. Rest on it a moment while Preview While Browsing is on and one is made.";
    return true;
}
}  // namespace

bool* enabled() { return &g_on; }
bool* black() { return &g_black; }
void saveSettings() {
    util::Ini ini;
    ini.load(iniPath());
    ini.set("pictures", g_on ? "1" : "0");
    ini.set("black_background", g_black ? "1" : "0");
    ini.save(iniPath(), "# Outfit & Body Manager: clothing pictures (made on this PC as you browse the Wardrobe; the PNGs are in pictures).\n");
}
int count() { return g_made; }
void clearAll() {
    const std::wstring d = dir();
#ifdef _WIN32
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"*.png").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do DeleteFileW((d + fd.cFileName).c_str());
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
#endif
    g_pics.clear();  // the textures stay with ViceHook; their files are gone, so they aren't drawn again
    g_tried.clear();
    g_made = 0;
}
bool busy() { return g_state == Pending || g_state == Asked || g_state == Hidden; }

void init() {
    util::Ini ini;
    if (ini.load(iniPath())) g_on = ini.get("pictures") != "0", g_black = ini.get("black_background") != "0";
#ifdef _WIN32
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir() + L"*.png").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do ++g_made;
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
#endif
    ui::cardFor("clothing", fillCard);
    util::onPluginUnload([] { shutdown(); });
}
void shutdown() {
    unhide();
    clothgpu::abort();
    clothgpu::stop();
}

void tick(double now) {
    if (!g_started && g_on && now >= g_startTry) {  // the frame callback, once ViceHook is up (tried again now and then)
        g_started = clothgpu::start();
        g_startTry = now + 10.0;
        if (g_started) util::log("clothing pictures: ready");
    }
    if (g_state == Making) {
        std::lock_guard<std::mutex> lock(g_doneMu);
        if (!g_done) return;
        g_done = false;
        if (g_doneOk) {
            Pic& p = g_pics[{g_model, g_item}];
            auto fromPixels = vhFn<FromPixelsFn>("createTextureFromPixels");
            p.tex = fromPixels ? fromPixels(g_doneImg.px.data(), g_doneImg.w, g_doneImg.h) : -1;
            if (p.tex < 0) p.known = false;  // the file is there: loaded from it when it's next shown
            else p.known = true;
            ++g_made, g_failures = 0;
        } else {
            g_tried.insert({g_model, g_item});
        }
        g_state = Waiting, g_next = now + 0.5;
        return;
    }
    uint32_t item = 0;
    Ped who;
    int part = 0;
    double since = 0;
    const bool on = g_on && g_started && g_failures < 4 && wardrobe::previewNow(&item, &who, &part, &since);
    switch (g_state) {
    case Waiting: {
        if (!on || now < g_next || now - since < 1.0 || !clothgpu::working() || clothgpu::stage() != clothgpu::Idle) return;
        const uint64_t model = game::modelOf(who);
        if (!model || g_tried.count({model, item}) || textureOf(model, item) >= 0) return;
        if (!ENTITY::IS_ENTITY_VISIBLE(who) || ENTITY::GET_ENTITY_SPEED(who) > 0.08f) return;
        g_item = item, g_model = model, g_who = who, g_at = now;
        g_state = Pending;  // a moment with the card off the screen before the copy
        wardrobe::previewPause(true);
        return;
    }
    case Pending: {
        if (!on || item != g_item) return wardrobe::previewPause(false), giveUp(nullptr, true);
        if (now - g_at < 0.15) return;
        clothgpu::Region r;
        if (!regionOf(g_who, part, &r)) return wardrobe::previewPause(false), giveUp("the piece isn't clear of the menu on screen", true);
        clothgpu::ask(r, g_black);
        g_state = Asked, g_at = now;
        return;
    }
    case Asked: {
        const int st = clothgpu::stage();
        if (clothgpu::copied() >= 1 && st != clothgpu::Want) {
            if (g_black && st == clothgpu::Holding) {
                ENTITY::SET_ENTITY_VISIBLE(g_who, FALSE);
                g_hidOne = true, g_hideAt = clothgpu::copied();
                g_state = Hidden, g_at = now;
            } else {
                g_state = Reading, g_at = now;
            }
            return;
        }
        if (st == clothgpu::Idle || now - g_at > 2.0) {
            ++g_failures;
            wardrobe::previewPause(false);
            return giveUp(st == clothgpu::Idle ? "the frame couldn't be copied (its format, or no room)" : "no frame came");
        }
        if (item != g_item) return wardrobe::previewPause(false), giveUp(nullptr, true);
        return;
    }
    case Hidden:
        if (clothgpu::copied() >= g_hideAt + 3 || clothgpu::stage() != clothgpu::Holding || now - g_at > 0.4) {
            unhide();
            wardrobe::previewPause(false);
            g_state = Reading, g_at = now;
        }
        return;
    case Reading: {
        wardrobe::previewPause(false);
        const int st = clothgpu::stage();
        if (st == clothgpu::Ready) return finish(g_item, g_model, g_black);
        if (st == clothgpu::Idle || now - g_at > 3.0) {
            ++g_failures;
            return giveUp(st == clothgpu::Idle ? "the copy was given up (the window changed?)" : "the GPU's copy didn't come back");
        }
        return;
    }
    default:
        return;
    }
}

// ---- The picture from the frames ------------------------------------------------------------------------------------
namespace {
inline int chan(uint32_t p, int s) { return int((p >> s) & 255u); }
inline int diffOf(uint32_t a, uint32_t b) {
    return std::max(std::abs(chan(a, 16) - chan(b, 16)), std::max(std::abs(chan(a, 8) - chan(b, 8)), std::abs(chan(a, 0) - chan(b, 0))));
}
// The character's shape: where the two frames differ, small specks gone, holes inside it filled, and only the big parts
// kept. Empty when there's nothing like a character in it.
std::vector<uint8_t> shapeOf(const Image& a, const Image& b) {
    const int w = a.w, h = a.h;
    const size_t n = size_t(w) * size_t(h);
    std::vector<uint8_t> m(n), t(n);
    for (size_t i = 0; i < n; ++i) m[i] = diffOf(a.px[i], b.px[i]) > 22;
    auto at = [&](const std::vector<uint8_t>& v, int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && v[size_t(y) * size_t(w) + size_t(x)]; };
    // opening: a pixel stays only when its whole 3 x 3 is in; then everything next to one that stayed comes back
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            bool all = true;
            for (int dy = -1; dy <= 1 && all; ++dy)
                for (int dx = -1; dx <= 1 && all; ++dx) all = at(m, x + dx, y + dy);
            t[size_t(y) * size_t(w) + size_t(x)] = all;
        }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            bool any = false;
            for (int dy = -1; dy <= 1 && !any; ++dy)
                for (int dx = -1; dx <= 1 && !any; ++dx) any = at(t, x + dx, y + dy);
            m[size_t(y) * size_t(w) + size_t(x)] = any;
        }
    // holes: what the outside can't reach is inside the character (clothes the colour of what's behind them)
    std::vector<uint8_t> out(n);
    std::vector<int> stack;
    auto push = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        const size_t i = size_t(y) * size_t(w) + size_t(x);
        if (m[i] || out[i]) return;
        out[i] = 1;
        stack.push_back(int(i));
    };
    for (int x = 0; x < w; ++x) push(x, 0), push(x, h - 1);
    for (int y = 0; y < h; ++y) push(0, y), push(w - 1, y);
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        const int x = i % w, y = i / w;
        push(x + 1, y), push(x - 1, y), push(x, y + 1), push(x, y - 1);
    }
    for (size_t i = 0; i < n; ++i) m[i] = !out[i];
    // the parts: those under a seventh of the biggest go (a leaf that moved, a light that flickered)
    std::vector<int> label(n, 0), sizes(1, 0);
    for (size_t s = 0; s < n; ++s) {
        if (!m[s] || label[s]) continue;
        const int id = int(sizes.size());
        sizes.push_back(0);
        stack.assign(1, int(s));
        label[s] = id;
        while (!stack.empty()) {
            const int i = stack.back();
            stack.pop_back();
            ++sizes[size_t(id)];
            const int x = i % w, y = i / w;
            const int nb[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
            for (const auto& q : nb) {
                if (q[0] < 0 || q[1] < 0 || q[0] >= w || q[1] >= h) continue;
                const size_t j = size_t(q[1]) * size_t(w) + size_t(q[0]);
                if (m[j] && !label[j]) label[j] = id, stack.push_back(int(j));
            }
        }
    }
    const int biggest = *std::max_element(sizes.begin(), sizes.end());
    size_t kept = 0;
    for (size_t i = 0; i < n; ++i) {
        m[i] = label[i] && sizes[size_t(label[i])] * 7 >= biggest;
        kept += m[i];
    }
    // too little (nothing was hidden) or nearly everything (the whole view changed): not a character's shape
    if (kept < n / 60 || kept > n * 97 / 100) m.clear();
    return m;
}
}  // namespace

bool makePicture(const Image& with, const std::vector<Image>& without, int size, Image* out, bool* cutOut) {
    *cutOut = false;
    const int w = with.w, h = with.h;
    if (w < 8 || h < 8 || with.px.size() != size_t(w) * size_t(h) || size < 8) return false;
    // the hidden frame: the one that differs most from the one with the character
    const Image* bg = nullptr;
    double most = 0;
    for (const Image& b : without) {
        if (b.w != w || b.h != h || b.px.size() != with.px.size()) continue;
        double sum = 0;
        size_t k = 0;
        for (size_t i = 0; i < with.px.size(); i += 3, ++k) sum += diffOf(with.px[i], b.px[i]);
        const double mean = k ? sum / double(k) : 0;
        if (mean > most) most = mean, bg = &b;
    }
    std::vector<uint8_t> m;
    if (bg && most > 1.5) m = shapeOf(with, *bg);
    // the square to show: around the shape (a little room round it), else the whole region
    float sx0 = 0, sy0 = 0, sx1 = float(w), sy1 = float(h);
    if (!m.empty()) {
        int bx0 = w, by0 = h, bx1 = -1, by1 = -1;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (m[size_t(y) * size_t(w) + size_t(x)]) bx0 = std::min(bx0, x), bx1 = std::max(bx1, x), by0 = std::min(by0, y), by1 = std::max(by1, y);
        sx0 = float(bx0), sx1 = float(bx1 + 1), sy0 = float(by0), sy1 = float(by1 + 1);
        *cutOut = true;
    }
    const float cx = (sx0 + sx1) / 2, cy = (sy0 + sy1) / 2;
    const float side = std::max(sx1 - sx0, sy1 - sy0) * (m.empty() ? 1.f : 1.1f);
    // alpha: the shape, its edge softened over a pixel
    std::vector<uint8_t> alpha(with.px.size(), 255);
    if (!m.empty())
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                int sum = 0, cnt = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                        sum += m[size_t(yy) * size_t(w) + size_t(xx)] ? 255 : 0, ++cnt;
                    }
                alpha[size_t(y) * size_t(w) + size_t(x)] = uint8_t(sum / std::max(1, cnt));
            }
    out->w = out->h = size;
    out->px.assign(size_t(size) * size_t(size), 0xFF000000u);
    const float step = side / float(size);
    for (int oy = 0; oy < size; ++oy)
        for (int ox = 0; ox < size; ++ox) {
            // the source pixels this one covers, averaged (on black: colour times alpha)
            const float fx0 = cx - side / 2 + float(ox) * step, fy0 = cy - side / 2 + float(oy) * step;
            const int ix0 = int(std::floor(fx0)), iy0 = int(std::floor(fy0));
            const int ix1 = std::max(ix0 + 1, int(std::ceil(fx0 + step))), iy1 = std::max(iy0 + 1, int(std::ceil(fy0 + step)));
            double r = 0, g = 0, b = 0;
            int cnt = 0;
            for (int y = iy0; y < iy1; ++y)
                for (int x = ix0; x < ix1; ++x) {
                    ++cnt;
                    if (x < 0 || y < 0 || x >= w || y >= h) continue;  // past the region: black
                    const size_t i = size_t(y) * size_t(w) + size_t(x);
                    const double a = alpha[i] / 255.0;
                    r += chan(with.px[i], 16) * a, g += chan(with.px[i], 8) * a, b += chan(with.px[i], 0) * a;
                }
            if (!cnt) continue;
            double k = 1.0 / cnt;
            if (m.empty()) {  // as it was: the edges fade to black, so the piece in the middle stands out
                const double dx = (ox + 0.5) / size * 2 - 1, dy = (oy + 0.5) / size * 2 - 1;
                const double d = std::sqrt(dx * dx + dy * dy);
                k *= d < 0.7 ? 1.0 : std::max(0.0, 1.0 - (d - 0.7) / 0.55);
            }
            const auto c8 = [](double v) { return uint32_t(std::max(0.0, std::min(255.0, std::round(v)))); };
            out->px[size_t(oy) * size_t(size) + size_t(ox)] = 0xFF000000u | c8(r * k) << 16 | c8(g * k) << 8 | c8(b * k);
        }
    return true;
}

// ---- PNG ------------------------------------------------------------------------------------------------------------------
namespace {
uint32_t crc32(const uint8_t* d, size_t n, uint32_t c = 0) {
    static uint32_t table[256];
    static bool made = false;
    if (!made) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int k = 0; k < 8; ++k) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            table[i] = v;
        }
        made = true;
    }
    c = ~c;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ d[i]) & 255] ^ (c >> 8);
    return ~c;
}
struct Bits {
    std::string out;
    uint32_t acc = 0;
    int n = 0;
    void put(uint32_t v, int bits) {  // LSB first
        acc |= v << n, n += bits;
        while (n >= 8) out += char(acc & 255), acc >>= 8, n -= 8;
    }
    void putRev(uint32_t code, int bits) {  // a Huffman code, its first bit first
        uint32_t r = 0;
        for (int i = 0; i < bits; ++i) r = (r << 1) | ((code >> i) & 1);
        put(r, bits);
    }
    void flush() {
        if (n) out += char(acc & 255);
        acc = 0, n = 0;
    }
};
void literal(Bits& b, int v) {
    if (v < 144) b.putRev(0x30 + uint32_t(v), 8);
    else if (v < 256) b.putRev(0x190 + uint32_t(v - 144), 9);
    else if (v < 280) b.putRev(uint32_t(v - 256), 7);
    else b.putRev(0xC0 + uint32_t(v - 280), 8);
}
void match(Bits& b, int len, int dist) {
    static const int kLen[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const int kLenX[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const int kDist[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const int kDistX[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    int li = 28;
    while (kLen[li] > len) --li;
    literal(b, 257 + li);
    if (kLenX[li]) b.put(uint32_t(len - kLen[li]), kLenX[li]);
    int di = 29;
    while (kDist[di] > dist) --di;
    b.putRev(uint32_t(di), 5);
    if (kDistX[di]) b.put(uint32_t(dist - kDist[di]), kDistX[di]);
}
// zlib: one block of fixed Huffman codes, with matches found through a hash of three bytes
std::string zlibOf(const std::string& d) {
    Bits b;
    b.out = std::string("\x78\x01", 2);
    b.put(1, 1), b.put(1, 2);  // the last block, fixed codes
    const size_t n = d.size();
    const uint8_t* s = reinterpret_cast<const uint8_t*>(d.data());
    std::vector<int> head(1 << 15, -1), prev(n, -1);
    auto hash = [&](size_t i) { return ((uint32_t(s[i]) << 10) ^ (uint32_t(s[i + 1]) << 5) ^ s[i + 2]) & 0x7FFF; };
    size_t i = 0;
    while (i < n) {
        int bestLen = 0, bestDist = 0;
        if (i + 2 < n) {
            const uint32_t hv = hash(i);
            int cand = head[hv], tries = 32;
            while (cand >= 0 && i - size_t(cand) <= 32768 && tries-- > 0) {
                int l = 0;
                const int most = int(std::min<size_t>(258, n - i));
                while (l < most && s[size_t(cand) + size_t(l)] == s[i + size_t(l)]) ++l;
                if (l > bestLen) bestLen = l, bestDist = int(i - size_t(cand));
                if (l == most) break;
                cand = prev[size_t(cand)];
            }
        }
        const size_t step = bestLen >= 3 ? size_t(bestLen) : 1;
        if (bestLen >= 3) match(b, bestLen, bestDist);
        else literal(b, s[i]);
        for (size_t k = 0; k < step; ++k, ++i)
            if (i + 2 < n) {
                const uint32_t hv = hash(i);
                prev[i] = head[hv], head[hv] = int(i);
            }
    }
    literal(b, 256);
    b.flush();
    uint32_t a = 1, c = 0;
    for (size_t k = 0; k < n; ++k) a = (a + s[k]) % 65521, c = (c + a) % 65521;
    const uint32_t adler = (c << 16) | a;
    for (int k = 3; k >= 0; --k) b.out += char((adler >> (k * 8)) & 255);
    return b.out;
}
void chunk(std::string& png, const char* type, const std::string& data) {
    const uint32_t len = uint32_t(data.size());
    for (int k = 3; k >= 0; --k) png += char((len >> (k * 8)) & 255);
    std::string body = std::string(type, 4) + data;
    png += body;
    const uint32_t c = crc32(reinterpret_cast<const uint8_t*>(body.data()), body.size());
    for (int k = 3; k >= 0; --k) png += char((c >> (k * 8)) & 255);
}
}  // namespace

std::string pngBytes(const Image& img) {
    // rows with the filter that leaves the smallest numbers (each row tries all five)
    const int w = img.w, h = img.h, stride = w * 3;
    std::string raw;
    raw.reserve(size_t(h) * size_t(stride + 1));
    const size_t sz = size_t(stride);
    std::vector<uint8_t> cur(sz), up(sz, 0), best(sz), tryRow(sz);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint32_t p = img.px[size_t(y) * size_t(w) + size_t(x)];
            cur[size_t(x) * 3] = uint8_t(p >> 16), cur[size_t(x) * 3 + 1] = uint8_t(p >> 8), cur[size_t(x) * 3 + 2] = uint8_t(p);
        }
        long bestSum = -1;
        int bestF = 0;
        for (int f = 0; f < 5; ++f) {
            long sum = 0;
            for (int i = 0; i < stride; ++i) {
                const int a = i >= 3 ? cur[size_t(i - 3)] : 0, b = up[size_t(i)], c = i >= 3 ? up[size_t(i - 3)] : 0;
                int pred = 0;
                if (f == 1) pred = a;
                else if (f == 2) pred = b;
                else if (f == 3) pred = (a + b) / 2;
                else if (f == 4) {
                    const int pp = a + b - c, pa = std::abs(pp - a), pb = std::abs(pp - b), pc = std::abs(pp - c);
                    pred = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                }
                const uint8_t v = uint8_t(cur[size_t(i)] - pred);
                tryRow[size_t(i)] = v;
                sum += v < 128 ? v : 256 - v;
            }
            if (bestSum < 0 || sum < bestSum) bestSum = sum, bestF = f, best = tryRow;
        }
        raw += char(bestF);
        raw.append(reinterpret_cast<const char*>(best.data()), best.size());
        up = cur;
    }
    std::string png("\x89PNG\r\n\x1a\n", 8), ihdr;
    for (int v : {w, h})
        for (int k = 3; k >= 0; --k) ihdr += char((uint32_t(v) >> (k * 8)) & 255);
    ihdr += std::string("\x08\x02\x00\x00\x00", 5);  // 8 bits, RGB, deflate, no interlace
    chunk(png, "IHDR", ihdr);
    chunk(png, "IDAT", zlibOf(raw));
    chunk(png, "IEND", "");
    return png;
}
}  // namespace clothpics
