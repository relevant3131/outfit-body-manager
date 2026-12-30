// 2.0.0 beta 2: what ViceHook gives the new menu's look (skin.cpp): a lettering of its own (real widths, off the font file), a
// picture and sounds. Part of menu_test.cpp.
struct OwnFont { std::map<uint32_t, float> adv; float def = 0.5f; };
static OwnFont g_own[4];  // the menu's two weights, and the two with the Russian letters
static std::string assetsDir() { const std::string f = __FILE__; return f.substr(0, f.rfind('/')) + "/../../menu/assets/"; }
static void readFont(const std::string& path, OwnFont* out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return;
    std::vector<uint8_t> b;
    uint8_t buf[65536];
    for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) b.insert(b.end(), buf, buf + n);
    fclose(f);
    auto u16 = [&](size_t o) { return o + 2 <= b.size() ? uint32_t(b[o] << 8 | b[o + 1]) : 0u; };
    auto u32 = [&](size_t o) { return u16(o) << 16 | u16(o + 2); };
    size_t cmap = 0, hmtx = 0, hhea = 0, head = 0;
    for (uint32_t i = 0; i < u16(4); ++i) {
        const size_t e = 12 + 16 * i;
        const std::string tag(b.begin() + long(e), b.begin() + long(e) + 4);
        if (tag == "cmap") cmap = u32(e + 8);
        if (tag == "hmtx") hmtx = u32(e + 8);
        if (tag == "hhea") hhea = u32(e + 8);
        if (tag == "head") head = u32(e + 8);
    }
    if (!cmap || !hmtx || !hhea || !head) return;
    const float em = float(u16(head + 18));
    const uint32_t nh = u16(hhea + 34);
    for (uint32_t i = 0; i < u16(cmap + 2); ++i) {
        const size_t t = cmap + u32(cmap + 4 + 8 * i + 4);
        if (u16(t) != 4) continue;
        const uint32_t segs = u16(t + 6) / 2;
        for (uint32_t k = 0; k < segs; ++k) {
            const uint32_t end = u16(t + 14 + 2 * k), start = u16(t + 16 + 2 * segs + 2 * k), delta = u16(t + 16 + 4 * segs + 2 * k), ro = u16(t + 16 + 6 * segs + 2 * k);
            for (uint32_t c = start; c <= end && c < 0xFFFF; ++c) {
                uint32_t g = ro ? u16(t + 16 + 6 * segs + 2 * k + ro + 2 * (c - start)) : c;
                if (ro && !g) continue;
                g = (g + delta) & 0xFFFF;
                out->adv[c] = float(u16(hmtx + 4 * std::min(g, nh - 1))) / em;
            }
        }
    }
}
static float ownWidth(int which, const char* s) {
    float w = 0;
    for (const uint8_t* p = reinterpret_cast<const uint8_t*>(s); p && *p;) {
        uint32_t c = *p++;
        if (c >= 0xC0) { const int n = c >= 0xE0 ? 2 : 1; c &= n == 2 ? 15 : 31; for (int i = 0; i < n && *p; ++i) c = c << 6 | (*p++ & 63); }
        const auto it = g_own[which & 3].adv.find(c);
        w += it == g_own[which & 3].adv.end() ? g_own[which & 3].def : it->second;
    }
    return w;
}
struct Played { std::string file; float volume; double at; };
static std::vector<Played> g_played;
static int g_pictures = 0;
static int fakeFont(const char* path, int, BOOL) {
    const std::string p = path;
    const int k = (p.find("Bold") != std::string::npos ? 1 : 0) + (p.find("Onest") != std::string::npos ? 2 : 0);
    readFont(assetsDir() + p.substr(p.find_last_of("\\/") + 1), &g_own[k]);
    return 100 + k;
}
static int fakeTexture(const char* path) { return std::string(path).find("banner") != std::string::npos ? 7 : -1; }
static BOOL fakeImageInfo(int, int* w, int* h, int*, int*) { *w = 1120, *h = 630; return TRUE; }
static void fakeImagePart(int, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float a) {
    checkXY(x, y, w, h);
    ++g_pictures;
    if (sx < -0.5f || sy < -0.5f || sx + sw > 1120.5f || sy + sh > 630.5f) ++g_bad;
    if (g_capture) fprintf(g_capture, "{\"k\":\"img\",\"s\":[%g,%g,%g,%g],\"x\":%g,\"y\":%g,\"w\":%g,\"h\":%g,\"al\":%g}\n", sx, sy, sw, sh, x, y, w, h, a);
}
static int g_fades = 0, g_blurs = 0;
static bool g_frames = false;  // the game's own picture is drawn in (in_frame=1)
static void fakeGradient(float x, float y, float w, float h, uint32_t a, uint32_t b, int across, float r, float line) {
    checkXY(x, y, w, h);
    ++g_fades;
    if (w <= 0 || h <= 0 || r < 0 || line < 0) ++g_bad;
    if (g_capture) fprintf(g_capture, "{\"k\":\"grad\",\"x\":%g,\"y\":%g,\"w\":%g,\"h\":%g,\"c\":%u,\"c2\":%u,\"across\":%d,\"r\":%g,\"line\":%g}\n", x, y, w, h, a, b, across, r, line);
}
static void fakeBlur(float x, float y, float w, float h, float st, uint32_t) {
    checkXY(x, y, w, h);
    ++g_blurs;
    if (g_capture) fprintf(g_capture, "{\"k\":\"blur\",\"x\":%g,\"y\":%g,\"w\":%g,\"h\":%g,\"st\":%g}\n", x, y, w, h, st);
}
static BOOL fakeSeen() { return g_frames; }
static int fakeAudio(const wchar_t* path, float volume, BOOL) {
    std::string f;
    for (const wchar_t* p = path; *p; ++p) f += *p == L'\\' || *p == L'/' ? (f.clear(), "") : std::string(1, char(*p));
    g_played.push_back({f.substr(0, f.rfind('.')), volume, g_simTime});
    return int(g_played.size());
}
static BOOL fakeAudioStop(int) { return TRUE; }
static void lookStandIns() {
    setenv("SVI_ASSETS", assetsDir().c_str(), 1);
    auto& e = simVhExports();
    e["createFont"] = reinterpret_cast<FARPROC>(&fakeFont), e["createTexture"] = reinterpret_cast<FARPROC>(&fakeTexture), e["getImageInfo"] = reinterpret_cast<FARPROC>(&fakeImageInfo);
    e["drawImagePart"] = reinterpret_cast<FARPROC>(&fakeImagePart), e["audioPlay"] = reinterpret_cast<FARPROC>(&fakeAudio), e["audioStop"] = reinterpret_cast<FARPROC>(&fakeAudioStop);
    e["drawGradient"] = reinterpret_cast<FARPROC>(&fakeGradient), e["drawBlur"] = reinterpret_cast<FARPROC>(&fakeBlur), e["presentSeen"] = reinterpret_cast<FARPROC>(&fakeSeen);
    skin::init();
    skin::font(false, true);  // the Russian letters: else looked up when they are first drawn
    e.clear();
}
