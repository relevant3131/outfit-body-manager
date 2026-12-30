// SolaceVI 2.0.0 beta 35 - the new menu's look (Hanna's design: "more liquid glassy and less blocky"): rounded panes of deep purple
// glass over the live game, a picture banner on top, tiles on Home and on a person's page, and plain lists on the other pages.
//
// Part of omui.cpp (included there, inside its namespace): it draws the same pages with the same rows, and what a row does is
// the same code. The old look stays beside it (Settings > Use the Old Menu). Sizes are the drawings' at 1080p, times s.

// ---- The colours: change the look here ---------------------------------------------------------------------------------
struct SolColours {
    uint32_t tint, ink, soft, acc, on, line;  // the glass, words, small words, the highlight, words on it, hairlines
    uint32_t light, rim;                      // the light on the glass's edge, and the edge away from it
    uint32_t sel;                             // words on the one you're on: its glass has the highlight's colour, but you see through it
    float solid;                                     // how solid the glass is, 0..1
} K;
const uint32_t kSolTint = 0x1B0D3BFF, kSolInk = 0xF4F0FFFF, kSolSoft = 0xD9CCF4FF, kSolAccent = 0x7F49F2FF;

float solLum(uint32_t c) {
    auto ch = [](uint32_t v) { const float f = float(v & 255) / 255.f; return f <= 0.04045f ? f / 12.92f : std::pow((f + 0.055f) / 1.055f, 2.4f); };
    return 0.2126f * ch(c >> 24) + 0.7152f * ch(c >> 16) + 0.0722f * ch(c >> 8);
}
float solContrast(uint32_t a, uint32_t b) { const float x = solLum(a), y = solLum(b); return (std::max(x, y) + 0.05f) / (std::min(x, y) + 0.05f); }
uint32_t solOn(uint32_t behind) { return solContrast(0xFFFDF9FF, behind) >= 3.f ? 0xFFFDF9FF : 0x1A0E30FF; }  // words that read on it
constexpr float kSolLitTop = 0.54f, kSolLitEnd = 0.34f;  // how strong the highlight lies over the glass, from its top to its bottom
void solLines() {  // the colours that follow from the others
    K.line = (K.ink & 0xFFFFFF00u) | 0x4C;
    const uint32_t lit = mixRgb(K.tint, K.acc, (kSolLitTop + kSolLitEnd) / 2);
    K.sel = solContrast(K.ink, lit) >= 4.f ? K.ink : solOn(lit);
    K.light = mixRgb(0xFFFFFFFF, K.acc, 0.20f), K.rim = mixRgb(mixRgb(0xFFFFFFFF, K.acc, 0.48f), K.tint, 0.28f);
}
void solColours() {
    K.tint = kSolTint, K.ink = kSolInk, K.soft = kSolSoft;
    const int n = int(sizeof kAccents / sizeof kAccents[0]);
    K.acc = g_look.solAccent <= 0 ? kSolAccent : kAccents[std::min(g_look.solAccent, n) - 1].rgba;
    K.solid = 1.f - 0.34f * float(std::max(0, std::min(100, g_look.clear))) / 100.f;
    if (g_look.myTheme && g_theme.custom) {  // a theme of your own: its colours in this layout
        const Theme& t = g_theme;
        K.tint = t.panel | 0xFF, K.acc = t.accent | 0xFF, K.solid = float(std::max(66, std::min(100, t.opacity))) / 100.f;
        K.ink = solContrast(t.text, t.panel) >= 4.f ? t.text | 0xFF : solOn(t.panel);
        K.soft = (t.subtext & 0xFFFFFF00u) && solContrast(t.subtext, t.panel) >= 3.f ? t.subtext | 0xFF : mixRgb(K.ink, K.tint, 0.22f);
    }
    K.on = solOn(K.acc);
    solLines();
    // the cards the old look draws too (typing, yes or no, messages): these colours
    C_PANEL = C_PANEL_SOLID = (K.tint & 0xFFFFFF00u) | 0xF0, C_HEADER = C_PANEL, C_TEXT = K.ink, C_DIM = K.soft, C_MUTED = mixRgb(K.soft, K.tint, 0.2f);
    C_CARD = mixRgb(K.tint, K.ink, 0.08f) | 0xFF, C_FIELD = K.tint | 0xFF;
    g_round = 0.8f, g_acc2 = 0, C_SEL = 0, C_SELTEXT = K.on, C_EDGE = K.line;
    g_selStyle = g_headerStyle = g_iconStyle = g_bodyFont = 0, g_topLine = false, g_glowK = 0.f, g_textScale = 1.f;
}

// ---- Icons ---------------------------------------------------------------------------------------------------------------
struct SolLines { std::vector<std::vector<float>> lines; };  // each: x, y, x, y ... in the 24 box
SolLines solParse(const char* d) {
    SolLines out;
    std::vector<float> cur;
    float x = 0, y = 0, sx = 0, sy = 0;
    char cmd = 0;
    auto to = [&](float a, float b) { x = a, y = b, cur.push_back(a), cur.push_back(b); };
    auto end = [&] { if (cur.size() >= 4) out.lines.push_back(cur); cur.clear(); };
    auto num = [&]() -> float { while (*d == ' ' || *d == ',') ++d; char* e = nullptr; const float v = std::strtof(d, &e); if (e == d) ++d; else d = e; return v; };
    while (*d) {
        while (*d == ' ' || *d == ',') ++d;
        if (!*d) break;
        if (std::isalpha(static_cast<unsigned char>(*d))) cmd = *d++;
        const bool rel = cmd >= 'a';
        const float ox = rel ? x : 0, oy = rel ? y : 0;
        switch (cmd | 32) {
        case 'm': { end(); const float a = ox + num(), b = oy + num(); sx = a, sy = b; to(a, b); cmd = rel ? 'l' : 'L'; break; }
        case 'l': { const float a = ox + num(), b = oy + num(); to(a, b); break; }
        case 'h': to(ox + num(), y); break;
        case 'v': to(x, oy + num()); break;
        case 'c': {
            float p[6];
            for (int i = 0; i < 6; ++i) p[i] = num() + (i % 2 ? oy : ox);
            const float x0 = x, y0 = y;
            for (int i = 1; i <= 6; ++i) {
                const float t = float(i) / 6.f, u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, e = t * t * t;
                to(a * x0 + b * p[0] + c * p[2] + e * p[4], a * y0 + b * p[1] + c * p[3] + e * p[5]);
            }
            break;
        }
        case 'a': {  // round ones only
            float r = num();
            num(), num();
            const bool large = num() != 0, sweep = num() != 0;
            const float ex = ox + num(), ey = oy + num(), dx = ex - x, dy = ey - y, q = std::sqrt(dx * dx + dy * dy);
            r = std::max(r, q / 2);
            const float h = std::sqrt(std::max(0.f, r * r - q * q / 4)) * (large == sweep ? -1.f : 1.f);
            const float cx = (x + ex) / 2 - (q > 0 ? dy / q : 0) * h, cy = (y + ey) / 2 + (q > 0 ? dx / q : 0) * h;
            const float a0 = std::atan2(y - cy, x - cx);
            float a1 = std::atan2(ey - cy, ex - cx) - a0;
            if (sweep && a1 < 0) a1 += 6.2831853f;
            if (!sweep && a1 > 0) a1 -= 6.2831853f;
            const int n = std::max(2, int(std::fabs(a1) * 2.4f + 0.5f));
            for (int i = 1; i <= n; ++i) to(cx + std::cos(a0 + a1 * float(i) / float(n)) * r, cy + std::sin(a0 + a1 * float(i) / float(n)) * r);
            break;
        }
        case 'z': to(sx, sy), end(); break;
        default: ++d; break;
        }
    }
    end();
    return out;
}
void solIcon(const char* name, float cx, float cy, float size, uint32_t c, float weight = 1.5f) {
    if (!name || !*name) return;
    static std::map<std::string, SolLines> all;
    if (all.empty()) for (const SolIcon& i : kSolIcons) all[i.name] = solParse(i.path);
    const auto it = all.find(name);
    if (it == all.end()) return;
    const float k = size / 24.f, w = std::max(1.f, weight * k);
    for (const auto& l : it->second.lines)
        for (size_t i = 2; i + 1 < l.size(); i += 2) {
            float x1 = cx + (l[i - 2] - 12) * k, y1 = cy + (l[i - 1] - 12) * k, x2 = cx + (l[i] - 12) * k, y2 = cy + (l[i + 1] - 12) * k;
            const float dx = x2 - x1, dy = y2 - y1, q = std::sqrt(dx * dx + dy * dy);
            if (q < 0.01f) continue;
            const float e = w * 0.35f / q;  // a little past each end, so corners close
            lineP(x1 - dx * e, y1 - dy * e, x2 + dx * e, y2 + dy * e, w, c);
        }
}
// A row's icon: its own, else its page's, else by its words.
const char* solIconOf(const ui::Item& it, bool bulk) {
    if (it.icon) return it.icon;
    static const std::pair<const char*, const char*> kPages[] = {
        {"wardrobe_clothing_search", "search"}, {"wardrobe_wearing", "list"}, {"wardrobe_live_wearing", "list"}, {"wardrobe_live_clothing", "shirt"},
        {"wardrobe_live_body", "hair"}, {"wardrobe_layers", "layers"}, {"wardrobe_extra", "kit"}, {"wardrobe_live_looks", "star"}, {"folder", "folder"},
        {"my_bodies", "body"}, {"my_outfits", "hanger"}, {"my_both", "person"}, {"friend_outfits", "hanger"}, {"friend_both", "person"}, {"game_slots", "hanger"}, {"director", "clap"}, {"director_people", "plus"},
        {"director_anims", "play"}, {"director_pose", "body"}, {"director_pose_step", "gear"}, {"director_poses", "save"}, {"director_place", "move"}, {"director_dress", "shirt"},
        {"director_sizes", "size"}, {"director_scenes", "save"}, {"director_scene", "clap"}, {"director_outfits", "hanger"}, {"weather", "sun"}, {"weather_snow", "snow"}, {"settings_theme", "theme"},
        {"settings_themes", "save"}, {"settings_themes_ready", "star"}, {"settings_theme_colours", "makeup"}, {"settings_theme_style", "gear"},
        {"settings_about", "info"}, {"settings_clothes_scan", "search"}, {"swap_list", "group"}, {"ready_outfits_list", "group"}, {"ready_outfits_looks", "hanger"},
        {"director_people_list", "group"}, {"director_anim_list", "play"}, {"body_shape", "body"}, {"makeup_people", "makeup"}};
    if (it.type == Type::Link && it.target >= 0 && it.target < ui::menuCount()) {
        const std::string& img = ui::get(it.target).image;
        for (const auto& p : kPages) if (img == p.first) return p.second;
    }
    // the first word that fits
    static const std::pair<const char*, const char*> kWords[] = {
        {"search", "search"}, {"clear search", "undo"}, {"undo", "undo"}, {"reset", "undo"}, {"restore", "undo"}, {"back to", "undo"}, {"put my outfit back", "undo"}, {"put clothes back", "undo"}, {"let go", "undo"},
        {"delete", "trash"}, {"remove", "trash"}, {"take off", "trash"}, {"save", "save"}, {"replace", "save"}, {"add ", "plus"}, {"duplicate", "copy"}, {"copy", "copy"}, {"rename", "key"},
        {"pin ", "pin"}, {"unpin", "pin"}, {"move to folder", "folder"}, {"random", "dice"}, {"stop", "stop"}, {"start", "play"}, {"play", "play"}, {"keep", "lock"}, {"hold", "lock"},
        {"stay undressed", "lock"}, {"preview", "eye"}, {"nearest", "near"}, {"next look", "swap"}, {"bring", "near"}, {"turn", "turn"}, {"face me", "turn"}, {"face where", "turn"}, {"mirror", "copy"},
        {"head width", "face"}, {"t-shirt", "shirt"}, {"shirts", "shirt"}, {"crop top", "shirt"}, {"sweatshirt", "sweat"}, {"hoodie", "sweat"}, {"jacket", "jacket"}, {"gilet", "armor"}, {"dress", "dress"},
        {"swim", "swim"}, {"bikini", "swim"}, {"bra", "swim"}, {"unitard", "suit"}, {"coverall", "suit"}, {"base layer", "suit"}, {"pants", "pants"}, {"legging", "pants"}, {"shorts", "shorts"}, {"skirt", "skirt"},
        {"footwear", "shoe"}, {"shoes", "shoe"}, {"sock", "sock"}, {"headwear", "cap"}, {"hats", "cap"}, {"helmet", "cap"}, {"mask", "face"}, {"eyewear", "glasses"}, {"headphone", "head"}, {"necklace", "gem"},
        {"chain", "gem"}, {"jewel", "gem"}, {"watch", "watch"}, {"ring", "ring"}, {"piercing", "ring"}, {"bracelet", "ring"}, {"grillz", "gem"}, {"glove", "glove"}, {"bag", "bag"}, {"armor", "armor"}, {"gear", "armor"},
        {"holster", "bag"}, {"badge", "star"}, {"tattoo", "tattoo"}, {"nail", "nail"}, {"body hair", "chest"}, {"chest hair", "chest"}, {"facial hair", "hair"}, {"hair", "hair"}, {"makeup", "makeup"}, {"lash", "eye"},
        {"brow", "eye"}, {"skin", "tone"}, {"fat", "body"}, {"muscle", "body"}, {"size", "size"}, {"height", "size"}, {"length", "size"}, {"thickness", "size"}, {"step", "size"}, {"eye", "eye"}, {"jaw", "face"},
        {"cheek", "face"}, {"nose", "face"}, {"lips", "face"}, {"ear", "face"}, {"head", "face"}, {"face", "face"}, {"bounce", "wave"}, {"fit", "shirt"}, {"clothes", "shirt"}, {"clothing", "shirt"}, {"chest", "body"}, {"belly", "body"},
        {"hip", "body"}, {"leg", "body"}, {"arm", "body"}, {"back", "body"}, {"anatomy", "body"}, {"outfit", "hanger"}, {"wardrobe", "hanger"}, {"character", "person"}, {"who", "group"}, {"person", "person"},
        {"people", "group"}, {"genders", "group"}, {"snow", "snow"}, {"christmas", "snow"}, {"lightning", "bolt"}, {"rain", "rain"}, {"wind", "wind"}, {"weather", "sun"}, {"winter", "snow"}, {"spring", "sun"}, {"summer", "sun"},
        {"autumn", "wind"}, {"classic", "sun"}, {"mission", "clap"}, {"color", "makeup"}, {"colour", "makeup"}, {"sound", "sound"}, {"volume", "sound"}, {"side", "panel"}, {"see-through", "layers"}, {"blur", "layers"},
        {"theme", "theme"}, {"warning", "warn"}, {"key", "key"}, {"combo", "key"}, {"fix", "kit"}, {"repair", "kit"}, {"about", "info"}, {"version", "info"}, {"put on", "check"}, {"wear", "check"}, {"move", "move"}, {"pose", "body"}};
    const std::string l = util::lower(it.label);
    const bool thing = bulk && it.type == Type::Action && !it.onRight;
    for (const auto& w : kWords) {
        const std::string k = w.first;
        const size_t at = l.find(k);
        if (at == std::string::npos || (at > 0 && std::isalpha(static_cast<unsigned char>(l[at - 1])))) continue;
        if (thing && (at > 0 || !(k == "search" || k == "clear search" || k == "preview" || k == "save" || k == "take off" || k == "as they"))) continue;  // an entry of a long list has none
        return w.second;
    }
    if (thing) return "";
    return it.type == Type::Info ? "info" : it.type == Type::Link ? "list" : it.type == Type::Action ? (bulk ? "" : "check") : "gear";
}

// ---- What's on screen: the panes, where every row is (the mouse and the d-pad go by the same) ----------------------------
struct SolCell { int item; float x, y, w, h; bool tile; };
struct SolStrip { std::string title, note; float x, y, w, h; };
std::vector<SolCell> g_cells;
std::vector<SolStrip> g_strips;
constexpr float kSolThin = 11.f;  // a group with no title: only its line
bool solUntitled(const std::string& section) { return !section.empty() && section[0] == '-'; }
struct SolPlace { float bannerH, stripY, tabsY, bodyY, bodyH, fieldY, footY, footH, helpH, lockY, lockH; bool panes, more; int shown; std::vector<Shown> help; } P;
constexpr float kSolX = 40.f, kSolW = 560.f, kSolGap = 8.f, kSolRow = 46.f, kSolRow2 = 58.f, kSolBar = 40.f, kSolTabs = 50.f, kSolStrip = 56.f, kSolTile = 134.f;

const TabSet* solTabs(int page) {
    for (const TabSet& t : g_tabs)
        for (const auto& p : t.pages) if (p.first == page) return &t;
    return nullptr;
}
const Sides* solSides(int page) {
    for (const Sides& s : g_sides) if (s.page == page) return &s;
    return nullptr;
}
// "Baggy Trucker Jacket (Green Acid Wash)" on two lines, on the pages that are lists of pieces.
bool solPieces(const ui::Menu& m) {
    static const char* const kPages[] = {"wardrobe_category", "wardrobe_live_category", "wardrobe_extra_group", "wardrobe_clothing_search", "wardrobe_wearing", "wardrobe_live_wearing", "wardrobe_more_group"};
    return std::any_of(std::begin(kPages), std::end(kPages), [&m](const char* p) { return m.image == p; });
}
void solName(const ui::Item& it, bool pieces, Shown* shownName, Shown* shownSub) {
    *shownName = labelOf(it), *shownSub = say(it.sub);
    std::string* name = &shownName->s; std::string* sub = &shownSub->s;
    if (!pieces || !sub->empty() || it.type != Type::Action || it.label.empty() || it.label.back() != ')') return;
    const size_t at = it.label.find(" (");
    if (at == std::string::npos || at < 3) return;
    *name = it.label.substr(0, at), *sub = it.label.substr(at + 2, it.label.size() - at - 3);
    for (size_t p; (p = sub->find(") (")) != std::string::npos;) sub->replace(p, 3, ", ");
}
float solRowH(const ui::Item& it, bool pieces) {
    if (!it.sub.empty()) return kSolRow2;
    if (!pieces || it.type != Type::Action) return kSolRow;
    Shown a, b;
    solName(it, pieces, &a, &b);
    return b.empty() ? kSolRow : kSolRow2;
}
// The rows from `top` that fit in maxH. Returns the first one that isn't in view.
int solFill(const ui::Menu& m, int top, float maxH, float s, bool pieces, bool place, float x, float w, float y0, float* used = nullptr) {
    const int n = int(m.items.size());
    int from = std::max(0, std::min(top, n - 1));
    while (from > 0 && m.items[size_t(from)].section.empty()) --from;
    float y = 0;
    int i = top;
    for (; i < n; ++i) {
        const ui::Item& t = m.items[size_t(i == top ? from : i)];
        const float bar = t.section.empty() ? 0.f : solUntitled(t.section) ? (y > 0 ? kSolThin * s : 0.f) : kSolBar * s, h = solRowH(m.items[size_t(i)], pieces) * s;
        if (y + bar + h > maxH + 0.5f && i > top) break;
        if (bar > 0 && place) g_strips.push_back({t.section, t.sectionNote, x, y0 + y, w, bar});
        if (place) g_cells.push_back({i, x, y0 + y + bar, w, h, false});
        y += bar + h;
    }
    if (used) *used = y;
    return i;
}
// The help line: whole sentences, as many as fit on two lines (a row that only informs has them all).
std::vector<Shown> solHelp(const ui::Item* it, float w, float size, bool* all) {
    *all = false;
    if (!it) return {};
    std::string d = newmenu::said(it->desc);
    for (size_t at; (at = d.find("Item 0x")) != std::string::npos;) {  // the piece's number: for reports, and those have the log
        const size_t end = d.find('.', at);
        d.erase(at, end == std::string::npos ? std::string::npos : end + 1 - at);
        while (at < d.size() && at > 0 && d[at] == ' ' && d[at - 1] == ' ') d.erase(at, 1);
    }
    while (!d.empty() && d.back() == ' ') d.pop_back();
    if (it->badge == ui::Badge::NA && d.empty()) d = "This one can't be used right now.";
    if (d.empty()) return {};
    d = lang::shown(d);
    if (it->type == Type::Info) return *all = true, wrap(Shown(d), w, size, 12);
    if (int(wrap(Shown(d), w, size, 9).size()) <= 2) return wrap(Shown(d), w, size, 2);
    std::string best;
    for (size_t i = 0; i + 1 < d.size(); ++i)
        if ((d[i] == '.' || d[i] == '!' || d[i] == '?') && d[i + 1] == ' ' && wrap(Shown(d.substr(0, i + 1)), w, size, 9).size() <= 2) best = d.substr(0, i + 1);
    return best.empty() ? wrap(Shown(d.substr(0, d.find(". ") == std::string::npos ? d.size() : d.find(". ") + 1)), w, size, 4) : wrap(Shown(best), w, size, 2);  // one long sentence: the pane grows
}
void solLayoutAt(const ui::Menu& m, ui::Frame& fr, float s) {
    Layout& l = g_l;
    const int n = int(m.items.size());
    l.s = s;
    const float G = kSolGap * s;
    l.w = kSolW * s, l.x = g_look.side == 0 ? kSolX * s : g_winW - kSolX * s - l.w, l.y = kSolX * s;
    const TabSet* tabs = solTabs(fr.id);
    const bool strip = tabs && tabs->strip;
    P.panes = m.grid || tabs;  // panes with gaps between them, else one sheet
    P.bannerH = (m.hero ? 270.f : 104.f) * s;
    const float gap = P.panes ? G : 0.f;
    float y = l.y + P.bannerH + gap;
    P.stripY = P.tabsY = P.fieldY = -1;
    if (strip) P.stripY = y, y += kSolStrip * s + G;
    if (tabs) P.tabsY = y, y += kSolTabs * s + G;
    fr.sel = std::max(0, std::min(fr.sel, n - 1));
    bool all = false;
    P.help = solHelp(n ? &m.items[size_t(fr.sel)] : nullptr, l.w - (P.panes ? 38 : 48) * s, 20.f * s, &all);
    // the help line: on Home in a pane of its own over the keys', else one pane (or the sheet's end) for both
    P.helpH = (m.hero ? 64.f + float(std::max<size_t>(2, P.help.size()) - 2) * 25.f : 8.f + float(std::max<size_t>(2, P.help.size())) * 25.f) * s;
    P.footH = P.helpH + (m.hero ? G : 0.f) + 46 * s;
    P.lockH = 46 * s;  // 2.0.0 beta 4: Lock Controls, always at the bottom (lock.inc)
    g_cells.clear(), g_strips.clear();
    P.bodyY = y;
    P.more = false;
    l.rowH = kSolRow * s;
    if (m.grid) {
        const float unit = (l.w + G) / 12.f;
        for (int i = 0; i < n;) {  // one line of tiles: as many as fill twelve twelfths
            int used = 0, e = i;
            float h = 0;
            bool title = false;
            while (e < n) {
                const int sp = m.items[size_t(e)].span > 0 ? m.items[size_t(e)].span : 12;
                if (used + sp > 12) break;
                used += sp, h = std::max(h, (m.items[size_t(e)].tall > 0 ? m.items[size_t(e)].tall : kSolTile) * s);
                title = title || !m.items[size_t(e)].section.empty();
                ++e;
            }
            if (e == i) ++e;
            if (title) {
                int at = 0;
                for (int k = i; k < e; ++k) {
                    const ui::Item& it = m.items[size_t(k)];
                    const int sp = it.span > 0 ? it.span : 12;
                    if (!it.section.empty() || k == i) g_strips.push_back({it.section, it.sectionNote, l.x + unit * float(at), y, 0, 34 * s});
                    at += sp;
                    g_strips.back().w = l.x + unit * float(at) - G - g_strips.back().x;
                }
                y += 34 * s + G;
            }
            int at = 0;
            for (int k = i; k < e; ++k) {
                const int sp = m.items[size_t(k)].span > 0 ? m.items[size_t(k)].span : 12;
                g_cells.push_back({k, l.x + unit * float(at), y, unit * float(sp) - G, h, true});
                at += sp;
            }
            y += h + G;
            i = e;
        }
        P.bodyH = y - G - P.bodyY;
        P.shown = n, l.rows = std::max(1, n);
        fr.top = 0;
        P.footY = y;
    } else {
        const bool pieces = solPieces(m);
        const float pad = 8 * s;
        if (!P.panes) y += 6 * s;  // room for the first row's frame under the picture
        if (m.search) P.fieldY = y + 12 * s, y += 66 * s;
        const float side = (P.panes ? 6.f : 10.f) * s, x = l.x + side, w = l.w - 2 * side;
        const float room = menuLength(5 * kSolRow * s, g_winH - kSolX * s - P.footH - gap - P.lockH - gap - y - 2 * pad);
        const int most = int(room / (kSolRow * s)) + 2;  // no more rows than that are ever in view
        if (n) {
            fr.top = std::max(0, std::min(fr.top, n - 1));
            if (fr.sel < fr.top) fr.top = fr.sel;
            if (fr.sel - fr.top > most) fr.top = fr.sel - most;
            while (fr.top < fr.sel && solFill(m, fr.top, room, s, pieces, false, 0, 0, 0) <= fr.sel) ++fr.top;
            while (fr.top > 0 && solFill(m, fr.top - 1, room, s, pieces, false, 0, 0, 0) >= n) --fr.top;
        } else fr.top = 0;
        float used = 0;
        const int end = n ? solFill(m, fr.top, room, s, pieces, true, x, w, y + pad, &used) : 0;
        P.more = fr.top > 0 || end < n;
        const float h = P.more ? room : std::max(used, kSolRow * s);
        P.bodyH = y + h + 2 * pad - P.bodyY;
        P.shown = std::max(1, end - fr.top), l.rows = P.shown;
        P.footY = y + h + 2 * pad + gap;
    }
    l.headH = std::min(P.bannerH, 104.f * s), l.listY = P.bodyY, l.listH = P.bodyH, l.descY = P.footY, l.descH = P.helpH, l.footY = P.footY + P.footH - 46 * s, l.footH = 46 * s;
    P.lockY = P.footY + P.footH + gap;
    l.totalH = P.lockY + P.lockH - l.y;
}

void solLayout(const ui::Menu& m, ui::Frame& fr) {
    float s = menuScale();
    solLayoutAt(m, fr, s);
    for (int i = 0; i < 3 && g_l.y + g_l.totalH > g_winH - 8.f; ++i) solLayoutAt(m, fr, s *= (g_winH - 9.f) / (g_l.y + g_l.totalH));  // tiles don't scroll: a large Menu Size stops where the page fills the screen
}

// ---- Drawing --------------------------------------------------------------------------------------------------------------
constexpr float kSolRound = 12.f, kSolRoundRow = 9.f, kSolRoundBit = 6.f;  // corners: the panes, the rows and fields, the small boxes
// A rounded fade from one colour to another (each with its own see-through), or only its outline. ViceHook's own where it has one
// (0.24.0), else strips that follow the corners. One colour: a polygon, quicker to paint.
void solFade(float x, float y, float w, float h, uint32_t from, uint32_t to, float r = 0.f, float line = 0.f, bool across = false) {
    if (w <= 0 || h <= 0 || !((from | to) & 0xFF)) return;
    r = std::min(r, std::min(w, h) / 2);
    if (skin::fades() && from != to) return ink({Ink::FADE, {x / g_winW, y / g_winH, w / g_winW, h / g_winH, r / g_winH, line / g_winH}, from, to, across, 0, 0});
    const uint32_t mid = mix(from, to, 0.5f);
    if (line > 0) {  // out along the edge and back along its inside
        std::vector<float> p;
        for (int turn = 0; turn < 2; ++turn) {
            const float in = turn ? line : 0.f, q = std::max(0.f, r - in);
            for (int i = 0; i <= 24; ++i) {
                const int k = (turn ? 24 - i : i) % 24, corner = k / 6;
                const float a = -1.5707963f + 1.5707963f * (float(corner) + float(k % 6) / 5.f);
                p.push_back((corner < 2 ? x + w - in - q : x + in + q) + std::cos(a) * q);
                p.push_back((corner == 1 || corner == 2 ? y + h - in - q : y + in + q) + std::sin(a) * q);
            }
        }
        return polyP(p, mid);
    }
    if (from == to || ((from & 0xFF) > 180 && (to & 0xFF) > 180)) return rrect(x, y, w, h, r, mid);
    const float len = across ? w : h;
    const int steps = std::max(2, std::min(20, int(len / 3)));
    float prev = std::round(across ? x : y);
    for (int i = 0; i < steps; ++i) {
        const float t = float(i + 1) / float(steps), next = std::round((across ? x : y) + len * t);
        const float at = (prev + next) / 2 - y, near_ = std::max(0.f, r - std::min(at, h - at)), in = across ? 0.f : r - std::sqrt(std::max(0.f, r * r - near_ * near_));
        const uint32_t c = mix(from, to, t - 0.5f / float(steps));
        if (next > prev) across ? rect(prev, y, next - prev, h, c) : rect(x + in, prev, w - 2 * in, next - prev, c);
        prev = next;
    }
}
void solFill(float x, float y, float w, float h, float r, uint32_t c) { solFade(x, y, w, h, c, c, r); }
void solRing(float x, float y, float w, float h, float line, float r, uint32_t c) { solFade(x, y, w, h, c, c, r, std::max(1.f, line)); }
uint32_t solSee(uint32_t c, float a) { return (c & 0xFFFFFF00u) | uint32_t(std::max(0.f, std::min(1.f, a)) * 255.f + 0.5f); }  // that colour, that solid
// What's left of a convex shape on one side of a line (a * x + b * y <= c): the shine on a pane ends where the pane does.
std::vector<float> solCut(const std::vector<float>& in, float a, float b, float c) {
    std::vector<float> out;
    const size_t n = in.size() / 2;
    for (size_t i = 0; i < n; ++i) {
        const float x0 = in[i * 2], y0 = in[i * 2 + 1], x1 = in[(i + 1) % n * 2], y1 = in[(i + 1) % n * 2 + 1], d0 = a * x0 + b * y0 - c, d1 = a * x1 + b * y1 - c;
        if (d0 <= 0) out.push_back(x0), out.push_back(y0);
        if ((d0 < 0) != (d1 < 0) && d0 != d1) out.push_back(x0 + (x1 - x0) * d0 / (d0 - d1)), out.push_back(y0 + (y1 - y0) * d0 / (d0 - d1));
    }
    return out;
}
constexpr float kSolLean = 0.55f;  // how far a band of shine leans: to the left by this much of the way down
// The glass itself: the game behind it (blurred when that's on), the purple, a little lighter on top, and two slanted bands of shine.
constexpr float kSolLight = 100.f;  // how far down the light from the top reaches: a low pane has it in its own colour
void solBody(float x, float y, float w, float h, float s, float solid, float alpha) {
    const float r = std::min(kSolRound * s, std::min(w, h) / 2), in = r * 0.3f;  // the blur has no round corners: kept inside them
    if (g_look.solBlur) ink({Ink::BLUR, {(x + in) / g_winW, (y + in) / g_winH, (w - 2 * in) / g_winW, (h - 2 * in) / g_winH, 0.045f}, 0xFF, 0, 0, 0, 0});
    solFade(x, y, w, h, withAlpha(solSee(mixRgb(K.tint, K.light, h > kSolLight * s ? 0.07f : 0.14f), solid), alpha), withAlpha(solSee(mixRgb(K.tint, 0x000000FF, 0.10f), solid), alpha), r);
    const float t = 2 * s, c = r * 0.6f;  // inside the edge, the corners cut
    const std::vector<float> shape = {x + c, y + t, x + w - c, y + t, x + w - t, y + c, x + w - t, y + h - c, x + w - c, y + h - t, x + c, y + h - t, x + t, y + h - c, x + t, y + c};
    for (const auto& b : {std::pair<float, float>{0.06f, 0.34f}, {0.40f, 0.46f}})
        polyP(solCut(solCut(shape, 1, kSolLean, x + w * b.second + kSolLean * y), -1, -kSolLean, -(x + w * b.first + kSolLean * y)), withAlpha(solSee(K.light, 0.055f), alpha));
}
// The light on it: falling in over the top edge, a little coming back from the bottom one, and the lit edge all round.
void solShine(float x, float y, float w, float h, float s, float alpha, float light = 1.f) {  // light: how much falls in
    const float r = std::min(kSolRound * s, std::min(w, h) / 2), deep = std::min(2 * r, h), q = light * std::min(1.f, 0.4f + h / (150.f * s)), line = std::max(1.f, 2.2f * s);
    if (h > kSolLight * s) solFade(x, y, w, kSolLight * s, withAlpha(solSee(K.light, 0.13f * q), alpha), K.light & 0xFFFFFF00u, r);
    solFade(x, y, w, deep, withAlpha(solSee(K.light, 0.27f * q), alpha), K.light & 0xFFFFFF00u, r);
    solFade(x, y + h - deep, w, deep, K.light & 0xFFFFFF00u, withAlpha(solSee(K.rim, 0.26f * q), alpha), r);
    solRing(x + line, y + line, w - 2 * line, h - 2 * line, line, r - line, withAlpha(solSee(K.light, 0.13f), alpha));  // the edge's own thickness
    solFade(x, y, w, h, withAlpha(solSee(K.light, 0.94f), alpha), withAlpha(solSee(K.rim, 0.80f), alpha), r, line);
}
void solWhole(float* x, float* y, float* w, float* h) {  // on whole pixels
    const float r = std::round(*x + *w), b = std::round(*y + *h);
    *x = std::round(*x), *y = std::round(*y), *w = r - *x, *h = b - *y;
}
// A pane of glass (about nine drawing calls). s: how large everything is drawn, solid: how solid it is; 0: the menu's own.
void solGlass(float x, float y, float w, float h, float alpha, float s, float solid) {
    solWhole(&x, &y, &w, &h);
    solBody(x, y, w, h, s > 0 ? s : g_l.s, std::max(solid, K.solid), alpha), solShine(x, y, w, h, s > 0 ? s : g_l.s, alpha);
}
// The one you're on, over what's there already: the highlight's colour as see-through as glass, a brighter edge and a soft glow round it.
void solLit(float x, float y, float w, float h, float s, float alpha) {
    solWhole(&x, &y, &w, &h);
    const float r = std::min(kSolRound * s, std::min(w, h) / 2);
    for (int i = 3; i > 0; --i) {
        const float g = float(i) * 1.6f * s;
        solRing(x - g, y - g, w + 2 * g, h + 2 * g, g + 1, r + g, withAlpha(solSee(K.acc, 0.12f), alpha));
    }
    const float line = std::max(1.f, 2.2f * s);
    solFade(x, y, w, h, withAlpha(solSee(K.acc, kSolLitTop), alpha), withAlpha(solSee(K.acc, kSolLitEnd), alpha), r);
    solRing(x + line, y + line, w - 2 * line, h - 2 * line, line, r - line, withAlpha(solSee(mixRgb(K.acc, 0xFFFFFFFF, 0.42f), 0.30f), alpha));
    solFade(x, y, w, h, withAlpha(solSee(0xFFFFFFFF, 0.94f), alpha), withAlpha(solSee(mixRgb(K.acc, 0xFFFFFFFF, 0.60f), 0.90f), alpha), r, line);
}
// The picture, that part of it (0..1: from the top, how much of its height) cut to fit. A picture has square corners: at a rounded
// end it's drawn in slices, each as wide as the corner leaves it all along (the lit edge lies over their steps).
void solBanner(float x, float y, float w, float h, float top, float part, float r, bool roundBottom, float alpha) {
    float bw = 0, bh = 0;
    if (!skin::bannerSize(&bw, &bh)) return;
    solWhole(&x, &y, &w, &h);
    const float sh = std::min(bh * part, bw * h / w), sw = sh * w / h, sx = (bw - sw) / 2, sy = bh * top + (bh * part - sh) / 2, k = sh / h;
    auto slice = [&](float from, float to) {
        const float d = std::max(0.f, r - std::min(from, roundBottom ? h - to : h)), in = std::round(r - std::sqrt(std::max(0.f, r * r - d * d)));
        ink({Ink::PICTURE, {(x + in) / g_winW, (y + from) / g_winH, (w - 2 * in) / g_winW, (to - from) / g_winH, sx + in * k, sy + from * k, sw - 2 * in * k, (to - from) * k}, solSee(0, alpha), 0, 0, 0, 0});
    };
    const float step = std::max(1.f, std::round(1.5f * g_l.s)), end = std::ceil(r / step) * step;
    for (float at = 0; at < end; at += step) slice(at, at + step);
    slice(end, roundBottom ? h - end : h);
    if (roundBottom) for (float at = h - end; at < h - 0.5f; at += step) slice(at, at + step);
}
void solChev(float x, float cy, float s, uint32_t c, bool left = false) {
    const float d = (left ? -8.f : 8.f) * s, h = 8.f * s, w = std::max(1.f, 2.f * s);
    lineP(x - d, cy - h, x + d * 0.06f, cy + h * 0.06f, w, c), lineP(x + d * 0.06f, cy - h * 0.06f, x - d, cy + h, w, c);  // a little past the point, so it closes
}
float solKey(float x, float cy, const std::string& k, const std::string& what, float s, float alpha, float size = 17.f) {  // a key or button in a box, and what it does
    const float kw = std::max(28 * s, textW(k, 16.f * s, F_HEAD) + 14 * s);
    solRing(x, cy - 14 * s, kw, 28 * s, 1.5f * s, kSolRoundBit * s, withAlpha((K.ink & 0xFFFFFF00u) | 0x8C, alpha));
    if (k == ">") solChev(x + kw / 2 + 3 * s, cy, s, withAlpha(K.ink, alpha));
    else text(k, x + kw / 2, cy, 16.f * s, withAlpha(K.ink, alpha), 1, F_HEAD);
    x += kw + (what.empty() ? 6 : size > 17.f ? 10 : 6) * s;
    if (what.empty()) return x;
    text(what, x, cy, size * s, withAlpha(K.soft, alpha));
    return x + textW(what, size * s) + (size > 17.f ? 22 : 12) * s;
}
void solTick(float x, float cy, bool on, bool sel, float s, float alpha) {
    const float d = 28 * s;
    if (on) {
        solFill(x, cy - d / 2, d, d, 8 * s, withAlpha(sel ? K.sel : K.acc, alpha));
        solIcon("check", x + d / 2, cy, 22 * s, withAlpha(sel ? K.acc : K.on, alpha), 2.6f);
    } else solRing(x, cy - d / 2, d, d, 2 * s, 8 * s, withAlpha(sel ? K.sel : K.soft, alpha));
}
float solTag(const Shown& t, float x, float cy, uint32_t c, float s, float alpha) {
    const float w = textW(t, 17.f * s, F_HEAD) + 16 * s;
    solRing(x, cy - 13 * s, w, 26 * s, 1.5f * s, 13 * s, withAlpha(c, alpha));
    text(t, x + w / 2, cy + 1 * s, 17.f * s, withAlpha(c, alpha), 1, F_HEAD);
    return w;
}
// ---- On and off: a glass track and a knob that slides over, drawn out a little on its way ----------------------------------
constexpr float kSolSwitch = 0.15f;  // seconds from one end to the other
struct SolSwitch { float at; double seen; };
std::map<const void*, SolSwitch> g_switches;
void solSwitch(const bool* of, float right, float cy, bool sel, float s, float alpha) {
    const float want = of && *of ? 1.f : 0.f;
    SolSwitch& m = g_switches.emplace(of, SolSwitch{want, g_now}).first->second;
    if (g_now - m.seen > 0.2) m.at = want;  // not in view until now: where it belongs
    m.at = want > m.at ? std::min(want, m.at + g_dt / kSolSwitch) : std::max(want, m.at - g_dt / kSolSwitch), m.seen = g_now;
    const float k = m.at * m.at * (3.f - 2.f * m.at), w = 54 * s, h = 28 * s, x = right - w, y = cy - h / 2, pad = 4 * s, d = h - 2 * pad;
    const uint32_t lit = sel ? K.sel : K.acc, dark = sel ? mixRgb(K.acc, 0x000000FF, 0.45f) : mixRgb(K.tint, 0x000000FF, 0.35f);
    solFade(x, y, w, h, withAlpha(mix(solSee(dark, 0.75f), lit, k), alpha), withAlpha(mix(solSee(dark, 0.45f), mixRgb(lit, K.light, 0.25f), k), alpha), h / 2);
    solFade(x, y, w, h, withAlpha(mix(solSee(K.soft, 0.55f), solSee(K.light, 0.95f), k), alpha), withAlpha(mix(solSee(K.soft, 0.9f), solSee(K.light, 0.55f), k), alpha), h / 2, 1.6f * s);
    const float wide = d + 9 * s * 4 * k * (1 - k), kx = x + pad + (w - 2 * pad - wide) * k;
    const uint32_t knob = mix(K.soft, sel ? K.acc : 0xFFFFFFFF, k);
    solFade(kx, y + pad, wide, d, withAlpha(knob, alpha), withAlpha(mixRgb(knob, K.acc, 0.22f), alpha), d / 2);
    text(of && *of ? "On" : "Off", x - 10 * s, cy, 17.f * s, withAlpha(sel ? K.sel : K.soft, alpha), 2);
}
const char* solBadge(const ui::Item& it) {
    if (it.type == Type::Float || it.type == Type::List) return "";  // no room beside what it's set to (and every body slider had one)
    return it.badge == ui::Badge::Early ? "Early beta" : it.badge == ui::Badge::Exp ? "Beta" : it.badge == ui::Badge::Test ? "Testing" : "";
}

void solTile(const ui::Menu& m, const SolCell& c, bool sel, float s, float alpha) {
    const ui::Item& it = m.items[size_t(c.item)];
    const bool na = it.badge == ui::Badge::NA, tick = it.type == Type::Toggle && it.b, on = tick && *it.b;
    const uint32_t ink = na ? mixRgb(K.soft, K.tint, 0.45f) : sel ? K.sel : K.ink, soft = sel && !na ? K.sel : na ? ink : K.soft;
    solGlass(c.x, c.y, c.w, c.h, alpha);
    if (sel) solLit(c.x, c.y, c.w, c.h, s, alpha);
    else if (on || it.strong) solRing(c.x, c.y, c.w, c.h, 3 * s, kSolRound * s, withAlpha(K.acc, alpha));
    const char* icon = solIconOf(it, false);
    const Shown v = tick ? Shown() : valueOf(it), badge = say(solBadge(it)), sub = say(it.sub);
    if (!it.counts.empty()) {  // My Looks: its icons, its name, and how many of each on the right
        solIcon(icon, c.x + 32 * s, c.y + 32 * s, 36 * s, withAlpha(ink, alpha), 1.4f);
        if (it.icon2) solIcon(it.icon2, c.x + 76 * s, c.y + 32 * s, 36 * s, withAlpha(ink, alpha), 1.4f);
        text(it.label, c.x + 14 * s, c.y + c.h - 22 * s, 22.f * s, withAlpha(ink, alpha), 0, F_HEAD);
        float wide = 60 * s, cy = c.y + 32 * s;
        for (const auto& n : it.counts) wide = std::max(wide, textW(n.second, 20.f * s));
        const float at = c.x + c.w - 18 * s - wide;
        for (const auto& n : it.counts) {
            text(n.first, at - 12 * s, cy, 30.f * s, withAlpha(ink, alpha), 2);
            text(n.second, at, cy + 1 * s, 20.f * s, withAlpha(soft, alpha)), cy += 38 * s;
        }
        return;
    }
    if (c.h < 110 * s) {  // a wide, low one: the icon, the name and a line under it
        const float cy = c.y + c.h / 2, big = c.h > 70 * s ? 36 * s : 28 * s;
        float x = c.x + 18 * s, right = c.x + c.w - 18 * s;
        solIcon(icon, x + big / 2, cy, big, withAlpha(ink, alpha), it.strong ? 2.4f : 1.5f);
        x += big + 16 * s;
        if (tick) solTick(right - 28 * s, cy, on, sel, s, alpha), right -= 42 * s;
        else if (it.type == Type::Link) solChev(right, cy, s, withAlpha(soft, alpha)), right -= 20 * s;
        if (!v.empty()) {
            const Shown shown = fit(v, c.w * 0.5f, 19.f * s);
            text(shown, right, cy, 19.f * s, withAlpha(soft, alpha), 2), right -= textW(shown, 19.f * s) + 14 * s;
        }
        const float ny = sub.empty() ? cy : cy - 13 * s, size = (c.h > 70 * s ? 24.f : 23.f) * s;
        const Shown name = fit(labelOf(it), right - x, size, F_HEAD);
        text(name, x, ny, size, withAlpha(ink, alpha), 0, F_HEAD);
        if (!badge.empty()) solTag(badge, x + textW(name, size, F_HEAD) + 12 * s, ny, soft, s, alpha);
        if (!sub.empty()) text(fit(sub, right - x, 18.f * s), x, cy + 15 * s, 18.f * s, withAlpha(soft, alpha));
        return;
    }
    solIcon(icon, c.x + 32 * s, c.y + 34 * s, 36 * s, withAlpha(ink, alpha), 1.4f);
    if (tick) solTick(c.x + c.w - 42 * s, c.y + 32 * s, on, sel, s, alpha);
    else if (!v.empty()) {
        float vz = 18.f * s;
        while (vz > 14.f * s && textW(v, vz) > c.w - 70 * s) vz -= 0.5f * s;
        const bool whole = textW(v, vz) <= c.w - 70 * s;  // in a very small menu "30 steps" is "30"
        text(whole ? v : fit(Shown(v.s.substr(0, v.s.find(' '))), c.w - 70 * s, vz), c.x + c.w - 14 * s, c.y + 34 * s, vz, withAlpha(soft, alpha), 2);
    }
    const Shown under = !badge.empty() ? badge : sub;
    // on two lines, smaller where its words are too long for that (another language's)
    float size = 23.f * s;
    std::vector<Shown> name;
    do size -= 1.f * s, name = wrap(labelOf(it), c.w - 18 * s, size, 3);
    while (size > 15.f * s && (name.size() > 2 || std::any_of(name.begin(), name.end(), [&](const Shown& l) { return textW(l, size, F_HEAD) > c.w - 18 * s; })));
    if (name.size() > 2) name = wrap(labelOf(it), c.w - 18 * s, size, 2);
    float y = c.y + c.h - (under.empty() ? 22 * s : 46 * s) - float(name.size() - 1) * 24 * s;
    for (const Shown& l : name) text(fit(l, c.w - 18 * s, size, F_HEAD), c.x + 14 * s, y, size, withAlpha(ink, alpha), 0, F_HEAD), y += 24 * s;
    if (!under.empty()) text(fit(under, c.w - 22 * s, 17.5f * s), c.x + 14 * s, c.y + c.h - 21 * s, 17.5f * s, withAlpha(soft, alpha));
}

void solStar(float cx, float cy, float size, bool full, uint32_t c) {  // the icon, or that shape filled (its middle and five points: no crossing lines)
    static const float kPts[10][2] = {{12, 3.5f}, {14.5f, 9.5f}, {20.5f, 9.5f}, {15.8f, 13.3f}, {17.5f, 20}, {12, 16}, {6.5f, 20}, {8.2f, 13.3f}, {3.5f, 9.5f}, {9.5f, 9.5f}};
    if (!full) return solIcon("star", cx, cy, size, c, 1.5f);
    std::vector<float> xy;
    for (const auto& p : kPts) xy.push_back(cx + (p[0] - 12) * size / 24), xy.push_back(cy + (p[1] - 12) * size / 24);
    polyP(xy, c);
}
void solRow(const ui::Menu& m, const SolCell& c, bool sel, bool pieces, bool bulk, bool icons, float s, float alpha) {
    const ui::Item& it = m.items[size_t(c.item)];
    const bool na = it.badge == ui::Badge::NA;
    const float cy = c.y + c.h / 2;
    const bool own = P.panes, on = it.worn && it.worn();  // own: a list in a pane of its own (the pages with tabs)
    if (sel) {
        solLit(c.x + 2 * s, c.y - 1 * s, c.w - 4 * s, c.h + 2 * s, s, alpha);
    } else if (it.type == Type::Action && !it.onRight && it.label.compare(0, 6, "Search") == 0) solRing(c.x + (own ? 8 : 14) * s, c.y + 2 * s, c.w - (own ? 16 : 28) * s, c.h - 5 * s, 1.5f * s, kSolRoundRow * s, withAlpha((K.ink & 0xFFFFFF00u) | 0x8C, alpha));
    else if (g_hoverRow == c.item) solFill(c.x + 4 * s, c.y, c.w - 8 * s, c.h, kSolRoundRow * s, withAlpha((K.ink & 0xFFFFFF00u) | 0x12, alpha));
    const bool field = !m.search && it.type == Type::Action && !it.onRight && it.label.compare(0, 6, "Search") == 0;  // a place to type
    const uint32_t ink = na ? mixRgb(K.soft, K.tint, 0.45f) : sel ? K.sel : field ? K.soft : K.ink, soft = sel ? K.sel : na ? ink : K.soft;
    Shown name, sub;
    solName(it, pieces, &name, &sub);
    float x = c.x + (own ? 14 : 20) * s, right = c.x + c.w - (own ? 14 : 20) * s;
    const char* icon = solIconOf(it, bulk);
    const float ix = c.x + (own ? 28 : 34) * s;
    if (on) solTick(ix - 14 * s, cy, true, sel, s, alpha);
    else if (*icon) solIcon(icon, ix, cy, (own ? 25 : 27) * s, withAlpha(own ? soft : ink, alpha), sel ? 1.8f : 1.5f);
    if (icons || on) x = c.x + (own ? 56 : 66) * s;
    const Shown v = valueOf(it);
    const float vs = (own ? 19.f : 21.f) * s;
    if (it.type == Type::Toggle) {
        solSwitch(it.b, right, cy, sel, s, alpha), right -= 54 * s + std::max(46 * s, textW(it.b && *it.b ? "On" : "Off", 17.f * s) + 18 * s);
    } else if (it.type == Type::Int || it.type == Type::Float) {
        const float vw = std::max(56 * s, textW(v, vs, F_HEAD)), L = 130 * s;
        text(v, right, cy, vs, withAlpha(ink, alpha), 2, F_HEAD);
        const float lo = it.type == Type::Int ? float(it.imin) : it.fmin, hi = it.type == Type::Int ? float(it.imax) : it.fmax;
        const float now = it.type == Type::Int ? (it.i ? float(*it.i) : lo) : (it.f ? *it.f : lo);
        const float t = hi > lo ? std::max(0.f, std::min(1.f, (now - lo) / (hi - lo))) : 0.f, bx = right - vw - 14 * s - L;
        solFill(bx, cy - 2 * s, L, 4 * s, 2 * s, withAlpha((soft & 0xFFFFFF00u) | 0x66, alpha));
        solFill(bx, cy - 3 * s, L * t, 6 * s, 3 * s, withAlpha(sel ? K.sel : K.acc, alpha));
        solFade(bx + L * t - 7 * s, cy - 11 * s, 14 * s, 22 * s, withAlpha(sel ? K.sel : mixRgb(K.acc, 0xFFFFFFFF, 0.45f), alpha), withAlpha(sel ? K.sel : K.acc, alpha), 7 * s);
        right = bx - 16 * s;
    } else if (it.type == Type::List) {
        const Shown shown = fit(v, c.w * 0.44f, vs, F_HEAD);
        const float vw = textW(shown, vs, F_HEAD), d = 28 * s;
        solRing(right - d, cy - d / 2, d, d, 1.5f * s, 8 * s, withAlpha(soft, alpha));
        solChev(right - d / 2 + 3 * s, cy, s, withAlpha(ink, alpha));
        text(shown, right - d - 10 * s, cy, vs, withAlpha(ink, alpha), 2, F_HEAD);
        const float lx = right - d - 20 * s - vw - d;
        solRing(lx, cy - d / 2, d, d, 1.5f * s, 8 * s, withAlpha(soft, alpha));
        solChev(lx + d / 2 - 3 * s, cy, s, withAlpha(ink, alpha), true);
        right = lx - 12 * s;
    } else {
        if (it.star) solStar(right - 13 * s, cy, 27 * s, it.star(), withAlpha(sel ? ink : it.star() ? K.ink : (K.ink & 0xFFFFFF00u) | 0x80, alpha)), right -= 40 * s;
        else if (it.type == Type::Link || (sel && it.onRight)) solChev(right - 2 * s, cy, s, withAlpha(sel ? ink : (K.ink & 0xFFFFFF00u) | 0xA6, alpha)), right -= 24 * s;
        if (on) {  // on you now
            const float bw = textW("On", 18.f * s, F_HEAD) + 18 * s;
            solRing(right - bw, cy - 14 * s, bw, 28 * s, 2.5f * s, 14 * s, withAlpha(sel ? K.sel : K.acc, alpha));
            text("On", right - bw / 2, cy, 18.f * s, withAlpha(ink, alpha), 1, F_HEAD), right -= bw + 10 * s;
        } else if (!v.empty()) {
            float vz = vs;
            while (vz > 16.f * s && textW(v, vz) > c.w * 0.46f) vz -= 0.5f * s;  // a long one: a little smaller before it's cut
            const Shown shown = fit(v, c.w * 0.46f, vz);
            text(shown, right, cy, vz, withAlpha(soft, alpha), 2), right -= textW(shown, vz) + 14 * s;
        }
    }
    if (it.swatch) {
        solFill(right - 24 * s, cy - 11 * s, 22 * s, 22 * s, kSolRoundBit * s, withAlpha(it.swatch() | 0xFF, alpha));
        solRing(right - 24 * s, cy - 11 * s, 22 * s, 22 * s, 1.5f * s, kSolRoundBit * s, withAlpha(soft, alpha)), right -= 34 * s;
    }
    const Shown badge = say(solBadge(it));
    const float bw = badge.empty() ? 0.f : textW(badge, 17.f * s, F_HEAD) + 32 * s, room = std::max(40 * s, right - x - bw);
    const int f = sel || on ? F_HEAD : F_BODY;
    float size = (!sub.empty() ? 23.f : own ? 24.f : 25.f) * s;
    while (size > 17.f * s && textW(name, size, f) > room) size -= 0.5f * s;  // a long name: a little smaller before it's cut
    name = fit(name, room, size, f);
    const float ny = sub.empty() ? cy : cy - 11 * s;
    text(name, x, ny, size, withAlpha(ink, alpha), 0, f);
    if (!badge.empty()) solTag(badge, x + textW(name, size, f) + 12 * s, ny, soft, s, alpha);
    if (!sub.empty()) text(fit(sub, right - x, 17.5f * s), x, cy + 14 * s, 17.5f * s, withAlpha(soft, alpha));
}

// ---- Pages that slide ---------------------------------------------------------------------------------------------------
// Further in: the new page comes from the right while the one before it leaves to the left; back: the other way round. Behind LB and
// RB only the rows move. Nothing waits for it: the page is the new one from the press on, and another press starts from there.
constexpr float kSolOpen = 0.17f, kSolSlide = 0.15f;  // seconds
constexpr float kSolFar = 46.f;                       // how far, in the menu's units
Inks g_page, g_left;                                  // the page as it was drawn last, and the one that's leaving
struct SolMove { float t = 1.f, dir = 0.f; bool rows = false; float shift = 0.f, seen = 1.f; int page = -1; size_t deep = 0; } g_move;  // shift, seen: where the leaving one was
float g_cardIn = 0.f;                                 // the card over the menu, 0 .. 1 slid in
float solEase(float t) { t = 1.f - std::max(0.f, std::min(1.f, t)); return 1.f - t * t * t; }  // fast, then settling
float solFar() { return (g_move.rows ? 0.6f : 1.f) * kSolFar * g_l.s; }  // rows alone stay near their pane
bool solMoving() { return g_move.t < 1.f || g_openAnim < 1.f; }
// Where what's drawn next stands: down is how far down the menu it is, 0..1 (lower ones a touch later, so a page runs in like water).
void solPlace(float down, bool row) {
    g_shift = 0.f, g_seen = 1.f;
    if (!solMoving()) return;
    auto late = [down](float t) { return t * 1.3f - 0.3f * std::max(0.f, std::min(1.f, down)); };
    if (g_openAnim < 1.f) {
        const float t = late(g_openAnim);
        g_shift += (1.f - solEase(t)) * (g_look.side == 0 ? -1.4f : 1.4f) * kSolFar * g_l.s, g_seen *= std::min(1.f, solEase(t * 1.15f));
    }
    if (g_move.t < 1.f && (row || !g_move.rows)) {
        const float t = late(g_move.t);
        g_shift += (1.f - solEase(t)) * g_move.dir * solFar(), g_seen *= std::min(1.f, solEase(t * 1.1f));
    }
    g_shift = std::round(g_shift);
}
void solTurn(float dt) {  // another page than the last time? It starts to slide, and the last one leaves
    const int page = ui::g_stack.back().id;
    const size_t deep = ui::g_stack.size();
    if (g_openAnim >= 1.f && g_move.page >= 0 && (page != g_move.page || deep != g_move.deep)) {
        float dir = deep > g_move.deep ? 1.f : deep < g_move.deep ? -1.f : 0.f;
        bool rows = false;
        if (const TabSet* t = deep == g_move.deep ? solTabs(page) : nullptr)
            for (size_t i = 0; i < t->pages.size(); ++i)
                if (t->pages[i].first == g_move.page) rows = true, dir = page == t->pages[0].first ? -1.f : 1.f;
        solPlace(0.5f, true);
        const float shift = g_shift, seen = g_seen;
        std::swap(g_page, g_left);
        g_move = {0.f, dir, rows, shift, seen, page, deep};
    }
    g_move.page = page, g_move.deep = deep;
    if (g_move.t < 1.f) g_move.t = std::min(1.f, g_move.t + std::min(dt, 0.04f) / kSolSlide);
    if (g_move.t >= 1.f || g_openAnim < 1.f) g_move.t = 1.f, g_left.clear();
    if (g_left.all.empty()) return;
    const float gone = solEase(g_move.t), shift = std::round(g_move.shift - gone * g_move.dir * solFar()) / g_winW, seen = g_move.seen * std::max(0.f, 1.f - g_move.t * 1.5f);
    for (size_t i = g_move.rows ? g_left.from : 0; i < (g_move.rows ? g_left.to : g_left.all.size()); ++i) {
        const Ink& k = g_left.all[i];
        inkPaint(k, k.kind == Ink::POLY ? &g_left.pts[k.at] : nullptr, k.kind == Ink::WORDS ? &g_left.words[k.at] : nullptr, shift, seen);
    }
}

void solDraw(float dt) {
    if (ui::g_stack.empty()) return;
    ui::Frame& fr = ui::g_stack.back();
    ui::Menu& m = ui::get(fr.id);
    solLayout(m, fr);
    const Layout& l = g_l;
    const float s = l.s, x = l.x, w = l.w, G = kSolGap * s;
    const int n = int(m.items.size());
    const TabSet* tabs = solTabs(fr.id);
    const float alpha = 1.f;  // (how visible it is while it slides: solPlace)
    solTurn(dt);
    g_page.clear(), g_keep = &g_page;
    if (g_modal == Modal::None || g_modal == Modal::Live) g_cardIn = 0.f;
    auto place = [&](float at, bool row = false) { solPlace((at - l.y) / l.totalH, row); };
    place(l.y);

    // the banner: the menu's own picture on Home, a strip of it with the page's name on the others
    const float in = P.panes ? 0.f : 2 * s;  // one sheet: the picture lies in it, inside its edge
    if (P.panes) solGlass(x, l.y, w, P.bannerH, alpha);
    else solBody(std::round(x), std::round(l.y), std::round(w), std::round(l.totalH), s, K.solid, alpha);
    // Home: the lettering in the middle. A strip: from under the lettering, never through it
    m.hero ? solBanner(x, l.y, w, P.bannerH, 0.085f, 0.855f, kSolRound * s, true, alpha)
           : solBanner(x + in, l.y + in, w - 2 * in, P.bannerH - in, 0.757f, 0.243f, (kSolRound - 2) * s, P.panes, alpha);
    float bw, bh;
    const bool picture = skin::bannerSize(&bw, &bh);
    const uint32_t ink = picture ? kSolInk : K.ink, soft = picture ? kSolSoft : K.soft;  // the picture is dark, also in a pale theme
    if (m.hero) {
        if (!picture) text(m.title, x + w / 2, l.y + P.bannerH / 2, 72.f * s, withAlpha(ink, alpha), 1, F_HEAD);  // no pictures here: its name in letters
        text(m.subtitle, x + w / 2, l.y + 26 * s, 14.f * s, withAlpha(solSee(ink, 0.6f), alpha), 1);
        text(m.credit, x + w / 2, l.y + P.bannerH - 26 * s, 14.f * s, withAlpha(solSee(ink, 0.6f), alpha), 1);
    } else {
        const Shown title = tabs ? say(tabs->title) : m.title.empty() ? say("Menu") : titleOf(m);
        float size = 42.f * s;
        while (size > 26 * s && textW(title, size, F_HEAD) > w * 0.8f) size -= 2 * s;
        text(fit(title, w - 48 * s, size, F_HEAD), x + 24 * s, l.y + 44 * s, size, withAlpha(ink, alpha), 0, F_HEAD);
        std::string crumb;
        for (size_t i = ui::g_stack.size() > 2 ? 1 : 0; i + 1 < ui::g_stack.size(); ++i) {  // straight from Home: "Home"; further in, the pages between
            const TabSet* t = solTabs(ui::g_stack[i].id);
            crumb += (crumb.empty() ? "" : "  /  ") + (i == 0 ? say("Home") : t ? say(t->title) : titleOf(ui::get(ui::g_stack[i].id))).s;
        }
        if (!m.filter.empty() && !m.search) crumb = say("Search").s + ": \"" + m.filter + "\"";
        text(fit(Shown(crumb), w - 52 * s, 19.f * s), x + 26 * s, l.y + 80 * s, 19.f * s, withAlpha(soft, alpha));
    }
    P.panes ? solShine(std::round(x), std::round(l.y), std::round(w), std::round(P.bannerH), s, alpha, 0.4f) : solShine(std::round(x), std::round(l.y), std::round(w), std::round(l.totalH), s, alpha);
    if (!P.panes) solFade(x + in, l.y + P.bannerH, w - 2 * in, 2 * s, withAlpha(K.acc, alpha), withAlpha(K.acc, alpha));

    if (P.stripY >= 0) {  // what's on you now
        place(P.stripY);
        solGlass(x, P.stripY, w, kSolStrip * s, alpha);
        const float cy = P.stripY + kSolStrip * s / 2;
        float px = x + 20 * s;
        text(tabs->on, px, cy, 19.f * s, withAlpha(K.soft, alpha));
        px = std::max(px + textW(tabs->on, 19.f * s) + 18 * s, x + 96 * s);
        const std::vector<std::pair<const char*, std::string>> parts = tabs->strip();
        for (size_t i = 0; i < parts.size(); ++i) {  // each as wide as its words, the last with what's left; none more than its share when both are long
            const float left = x + w - 18 * s - px, share = left / float(parts.size() - i);
            float rest = 0;
            for (size_t j = i + 1; j < parts.size(); ++j) rest += textW(sayValue(parts[j].second), 22.f * s, F_HEAD) + 68 * s;
            const Shown t = fit(sayValue(parts[i].second), std::max(share, left - rest) - (i + 1 < parts.size() ? 68 : 34) * s, 22.f * s, F_HEAD);
            solIcon(parts[i].first, px + 14 * s, cy - 1 * s, 26 * s, withAlpha(K.ink, alpha), 1.7f);
            text(t, px + 34 * s, cy, 22.f * s, withAlpha(K.ink, alpha), 0, F_HEAD);
            px += 68 * s + textW(t, 22.f * s, F_HEAD);
        }
    }
    if (tabs) {
        place(P.tabsY);
        const size_t k = tabs->pages.size();
        const float tw = (w - G * float(k - 1)) / float(k), cy = P.tabsY + kSolTabs * s / 2;
        const bool ps = pads::connectedFamily() == 1;
        for (size_t i = 0; i < k; ++i) {
            const float tx = x + float(i) * (tw + G);
            const bool on = tabs->pages[i].first == fr.id;
            const uint32_t c = on ? K.sel : K.ink;
            solGlass(tx, P.tabsY, tw, kSolTabs * s, alpha);
            if (on) solLit(tx, P.tabsY, tw, kSolTabs * s, s, alpha);
            const std::string key = !g_usingPad ? "Tab" : i == 0 ? (ps ? "L1" : "LB") : (ps ? "R1" : "RB");
            const float kw = std::max(42 * s, textW(key, 17.f * s, F_HEAD) + 12 * s), kx = i == 0 ? tx + 12 * s : tx + tw - 12 * s - kw;
            if (g_usingPad || !on) {  // Tab flips to the other one
                solRing(kx, cy - 14 * s, kw, 28 * s, 1.5f * s, kSolRoundBit * s, withAlpha(c, alpha));
                text(key, kx + kw / 2, cy, 17.f * s, withAlpha(c, alpha), 1, F_HEAD);
            }
            const bool key_ = g_usingPad || !on;
            const float nx = i == 0 && key_ ? kx + kw + 14 * s : tx + 16 * s;
            float end = tx + tw - 16 * s - (i && key_ ? kw + 10 * s : 0.f);
            if (tabs->count) {
                const std::string n = util::fmt("%d", tabs->count(int(i)));
                text(n, end, cy, 22.f * s, withAlpha(c, alpha), 2, F_HEAD), end -= textW(n, 22.f * s, F_HEAD) + 10 * s;
            }
            text(fit(tabs->pages[i].second, end - nx, 24.f * s, F_HEAD), nx, cy + 1 * s, 24.f * s, withAlpha(c, alpha), 0, F_HEAD);
        }
        place(P.bodyY), solGlass(x, P.bodyY, w, P.bodyH, alpha);
    }
    g_page.from = g_page.all.size();
    if (m.search) {
        place(P.fieldY, true);
        const bool live = g_modal == Modal::Live;
        const float fx = x + 24 * s, fw = w - 48 * s, fh = 46 * s, cy = P.fieldY + fh / 2;
        if (live) solFill(fx, P.fieldY, fw, fh, kSolRoundRow * s, withAlpha(K.tint, alpha));
        solRing(fx, P.fieldY, fw, fh, (live ? 3.f : 1.5f) * s, kSolRoundRow * s, withAlpha(live ? K.acc : (K.ink & 0xFFFFFF00u) | 0x8C, alpha));
        solIcon("search", fx + 24 * s, cy, 24 * s, withAlpha(K.soft, alpha));
        const std::string typed = live ? g_modalText : *m.search;
        if (typed.empty() && !live) text(fit(m.searchHint.empty() ? "Search" : m.searchHint, fw - 70 * s, 21.f * s), fx + 48 * s, cy, 21.f * s, withAlpha(K.soft, alpha));
        else {
            std::string shown = typed;
            while (!shown.empty() && textW(Shown(shown), 21.f * s) > fw - 80 * s) shown.erase(0, 1);
            text(Shown(shown + (live && std::fmod(g_now, 1.0) < 0.55 ? "|" : "")), fx + 48 * s, cy, 21.f * s, withAlpha(K.ink, alpha));
        }
    }

    for (const SolStrip& t : g_strips) {
        place(t.y, true);
        if (m.grid) {
            solGlass(t.x, t.y, t.w, t.h, alpha);
            text(fit(t.title, t.w - 24 * s, 19.f * s, F_HEAD), t.x + 14 * s, t.y + t.h / 2, 19.f * s, withAlpha(K.ink, alpha), 0, F_HEAD);
        } else if (solUntitled(t.title)) {
            if (t.h > 0) rect(x + 16 * s, t.y + 5 * s, w - 32 * s, 1, withAlpha(K.line, alpha));
        } else {
            if (t.y > g_cells.front().y) rect(t.x + 14 * s, t.y + 5 * s, t.w - 28 * s, 1, withAlpha(K.line, alpha));
            const float cy = t.y + t.h / 2 + 4 * s;
            text(t.title, t.x + (P.panes ? 14 : 16) * s, cy, 19.f * s, withAlpha(K.soft, alpha), 0, F_HEAD);
            const float nx = t.x + 16 * s + textW(t.title, 19.f * s, F_HEAD) + 12 * s;
            if (!t.note.empty()) text(fit(t.note, t.x + t.w - 16 * s - nx, 17.f * s), nx, cy, 17.f * s, withAlpha(C_MUTED, alpha));
        }
    }
    const bool pieces = solPieces(m), bulk = bulkPage(m);
    bool icons = false;
    if (!m.grid) for (const SolCell& c : g_cells) icons = icons || *solIconOf(m.items[size_t(c.item)], bulk);
    for (int pass = 0; pass < 2; ++pass)  // the selected one last: its glow lies over its neighbours
        for (const SolCell& c : g_cells) {
            const bool sel = c.item == fr.sel;
            if (sel != (pass == 1)) continue;
            place(c.y, true);
            if (c.tile) solTile(m, c, sel, s, alpha);
            else solRow(m, c, sel, pieces, bulk, icons, s, alpha);
        }
    if (P.more && !m.grid) {
        place(P.bodyY, true);
        const float top = P.bodyY + 14 * s, h = P.bodyH - 28 * s, bar = std::max(28 * s, h * float(P.shown) / float(n));
        solFill(x + w - 8 * s, top, 4 * s, h, 2 * s, withAlpha(K.line, alpha));
        solFill(x + w - 8 * s, top + (h - bar) * float(fr.top) / float(std::max(1, n - P.shown)), 4 * s, bar, 2 * s, withAlpha(mixRgb(K.acc, 0xFFFFFFFF, 0.2f), alpha));
    }
    g_page.to = g_page.all.size();

    place(P.lockY);
    if (P.panes) solGlass(x, P.lockY, w, P.lockH, alpha);
    else rect(x + 24 * s, P.lockY, w - 48 * s, 1, withAlpha(K.line, alpha));
    lockDraw(x, P.lockY, w, P.lockH - (P.panes ? 0 : 4 * s), (P.panes ? 20 : 26) * s, s, alpha);

    // the help line and the keys
    place(P.footY);
    if (m.hero) solGlass(x, P.footY, w, P.helpH, alpha), solGlass(x, P.footY + P.footH - 46 * s, w, 46 * s, alpha);
    else if (P.panes) solGlass(x, P.footY, w, P.footH, alpha);
    else rect(x + 24 * s, P.footY, w - 48 * s, 1, withAlpha(K.line, alpha));
    const float hy = P.footY + P.helpH / 2 + (m.hero ? 0.f : (P.help.size() < 2 ? -2.f : 3.f) * s);
    for (size_t i = 0; i < P.help.size(); ++i)
        text(P.help[i], x + (P.panes ? 20 : 26) * s, hy + (float(i) - float(P.help.size() - 1) / 2.f) * 25 * s, 20.f * s, withAlpha(K.ink, alpha));
    const float ky = P.footY + P.footH - (m.hero ? 23 : 28) * s;
    float kx = x + (P.panes ? 20 : 26) * s;
    const float ks = g_usingPad && (m.hero || !P.panes) ? 19.f : 17.f;  // the words by the keys (a keyboard's keys take more room)
    const Item* cur = n ? &m.items[size_t(fr.sel)] : nullptr;
    const bool ps = pads::connectedFamily() == 1, tick = m.grid && cur && cur->type == Type::Toggle;
    const Sides* sides = solSides(fr.id);
    const std::string select = tick ? "Tick" : "Select";
    if (g_modal == Modal::Live) {
        if (!g_usingPad) kx = solKey(kx, ky, "Enter", "Done", s, alpha), kx = solKey(kx, ky, "Esc", "Back", s, alpha);
    } else if (g_usingPad) {
        kx = solKey(kx, ky, ps ? "\xC3\x97" : "A", select, s, alpha, ks);
        kx = solKey(kx, ky, ps ? "O" : "B", ui::g_stack.size() > 1 ? "Back" : "Close", s, alpha, ks);
        kx = solKey(kx, ky, ps ? "[ ]" : "X", "Undo", s, alpha, ks);
        if (cur && cur->onRight) kx = solKey(kx, ky, ">", cur->rightHint, s, alpha, ks);
        else if (cur && !m.grid && cur->adjustable() && cur->type != Type::Toggle) kx = solKey(kx, ky, "< >", "Change", s, alpha, ks);
        if (sides) kx = solKey(kx, ky, ps ? "L1" : "LB", "", s, alpha, ks), kx = solKey(kx, ky, ps ? "R1" : "RB", sides->hint, s, alpha, ks);
    } else {
        kx = solKey(kx, ky, "Enter", select, s, alpha, ks);
        kx = solKey(kx, ky, "Bksp", ui::g_stack.size() > 1 ? "Back" : "Close", s, alpha, ks);
        if (g_keys.undoKey) kx = solKey(kx, ky, "Ctrl+" + keyName(g_keys.undoKey), "Undo", s, alpha, ks);
        if (cur && cur->onRight) kx = solKey(kx, ky, ">", cur->rightHint, s, alpha, ks);
        else if (sides) kx = solKey(kx, ky, "Tab", sides->hint, s, alpha, ks);
    }
    if (!m.grid && n > 1) {
        const std::string count = util::fmt("%d / %d", fr.sel + 1, n);
        if (kx < x + w - 24 * s - textW(count, 17.f * s)) text(count, x + w - 22 * s, ky, 17.f * s, withAlpha(K.soft, alpha), 2);
    }
    g_keep = nullptr, g_shift = 0.f, g_seen = 1.f;
}

// The cards over the menu: a name to type, a yes or no, a key to press. They slide in as a page does.
void solModal(float alpha) {
    const Layout& l = g_l;
    g_cardIn = std::min(1.f, g_cardIn + g_dt / kSolSlide), g_seen = solEase(g_cardIn), g_shift = std::round((1.f - g_seen) * kSolFar * l.s);
    const float s = l.s, m = 8 * s;
    solFill(l.x - m, l.y - m, l.w + 2 * m, l.totalH + 2 * m, (kSolRound + 8) * s, withAlpha(0x0A0418A8, alpha));
    const float x = l.x + 16 * s, w = l.w - 32 * s, y = l.y + 124 * s;
    auto card = [&](float h) {
        solGlass(x, y, w, h, alpha, s, 0.98f);
    };
    if (g_modal == Modal::Text) {
        card(190 * s);
        text(fit(g_modalPrompt, w - 48 * s, 23.f * s, F_HEAD), x + 24 * s, y + 34 * s, 23.f * s, withAlpha(K.ink, alpha), 0, F_HEAD);
        solRing(x + 24 * s, y + 62 * s, w - 48 * s, 52 * s, 2 * s, kSolRoundRow * s, withAlpha((K.ink & 0xFFFFFF00u) | 0x8C, alpha));
        std::string shown = g_modalText;
        while (!shown.empty() && textW(Shown(shown), 23.f * s) > w - 92 * s) shown.erase(0, 1);
        text(Shown(shown + (std::fmod(g_now, 1.0) < 0.55 ? "|" : "")), x + 40 * s, y + 88 * s, 23.f * s, withAlpha(K.ink, alpha));
        if (g_usingPad) text("Pick the letters beside the menu, or use a keyboard.", x + 24 * s, y + 152 * s, 18.f * s, withAlpha(K.soft, alpha));
        else solKey(solKey(x + 24 * s, y + 152 * s, "Enter", "Done", s, alpha), y + 152 * s, "Esc", "Cancel", s, alpha);
    } else if (g_modal == Modal::Confirm) {
        const std::vector<Shown> lines = wrap(newmenu::said(g_modalPrompt), w - 48 * s, 21.f * s, 5);
        const float body = 24 * s + float(lines.size()) * 28 * s;
        card(body + 12 * s + 2 * 58 * s + 14 * s);
        for (size_t i = 0; i < lines.size(); ++i) text(lines[i], x + 24 * s, y + 34 * s + float(i) * 28 * s, 21.f * s, withAlpha(K.ink, alpha));
        const std::string opts[2] = {g_modalYes, "Cancel"};
        for (int i = 0; i < 2; ++i) {
            const float by = y + body + 12 * s + float(i) * 58 * s;
            const bool sel = i == g_modalSel;
            if (sel) solLit(x + 24 * s, by, w - 48 * s, 48 * s, s, alpha);
            else solRing(x + 24 * s, by, w - 48 * s, 48 * s, 1.5f * s, kSolRound * s, withAlpha(K.line, alpha));
            text(opts[i], x + 44 * s, by + 24 * s, 22.f * s, withAlpha(sel ? K.sel : K.ink, alpha), 0, F_HEAD);
        }
    } else if (g_modal == Modal::Key) {
        card(130 * s);
        text("Press the key you want", x + 24 * s, y + 38 * s, 23.f * s, withAlpha(K.ink, alpha), 0, F_HEAD);
        solKey(solKey(x + 24 * s, y + 92 * s, "Esc", "No key", s, alpha), y + 92 * s, "Bksp", "Keep it as it is", s, alpha);
    }
    g_shift = 0.f, g_seen = 1.f;
}

// ---- What the keys and buttons do -------------------------------------------------------------------------------------------
std::map<int, int> g_tabSel;  // where you were on each page behind a tab
void solPage(int page) {      // another page in this one's place
    ui::Frame& fr = ui::g_stack.back();
    if (fr.id == page) return;
    g_tabSel[fr.id] = fr.sel;
    fr = ui::Frame{page, 0, 0};
    ui::runRebuild(ui::get(page));
    fr.sel = std::max(0, std::min(g_tabSel[page], int(ui::get(page).items.size()) - 1));
}
int solStep(const ui::Menu& m, int sel, int dx, int dy) {  // the tile that way
    const auto at = std::find_if(g_cells.begin(), g_cells.end(), [sel](const SolCell& c) { return c.item == sel; });
    const int n = int(m.items.size());
    if (at == g_cells.end()) return std::max(0, std::min(n - 1, sel));
    if (dx) {
        const int to = sel + dx;
        const auto nx = std::find_if(g_cells.begin(), g_cells.end(), [to](const SolCell& c) { return c.item == to; });
        return nx != g_cells.end() && std::fabs(nx->y - at->y) < 2.f ? to : sel;
    }
    // the nearest line of tiles that way (past the last: round again), and in it the tile most over or under this one
    float want = -1;
    for (int wrap = 0; wrap < 2 && want < 0; ++wrap) {
        float best = 1e9f;
        for (const SolCell& c : g_cells) {
            const float d = wrap ? (dy > 0 ? c.y : -c.y) : (c.y - at->y) * float(dy);
            if ((wrap || d > 2.f) && d < best) best = d, want = c.y;
        }
    }
    int to = sel;
    float over = -1e9f;
    for (const SolCell& c : g_cells) {
        if (std::fabs(c.y - want) > 2.f) continue;
        const float o = std::min(c.x + c.w, at->x + at->w) - std::max(c.x, at->x) - std::fabs(c.x - at->x) * 0.001f;
        if (o > over) over = o, to = c.item;
    }
    return to;
}
void solActivate(int index) {
    const size_t depth = ui::g_stack.size();
    const int page = ui::currentMenu();
    const ui::Menu& m = ui::get(page);
    const bool na = index >= 0 && index < int(m.items.size()) && m.items[size_t(index)].badge == ui::Badge::NA;
    const bool info = index >= 0 && index < int(m.items.size()) && m.items[size_t(index)].type == Type::Info && !m.items[size_t(index)].fn;
    if (na) return sfx(skin::S_NOPE);
    if (info) return;
    const bool saves = m.items[size_t(index)].type == Type::Action && m.items[size_t(index)].key.compare(0, 4, "Save") == 0;
    g_inPress = true;
    activate(index);
    g_inPress = false;
    if (g_modal != Modal::None) return sfx(skin::S_CLICK);  // a name to type, or a question
    if (saves) return;                                       // heard when it's saved
    sfx(ui::g_open && (ui::g_stack.size() > depth || ui::currentMenu() != page) ? skin::S_CLICK : skin::S_SELECT);
}
void solHandle(float dt) {
    if (ui::g_stack.empty()) return;
    ui::Frame& fr = ui::g_stack.back();
    ui::Menu& m = ui::get(fr.id);
    const int n = int(m.items.size()), was = fr.sel;
    static double s_heldFrom = 0;
    auto nav = [&](int slot, int bit, int vk) { return repeatNav(slot, padHeld(bit) || ui::keyDown(vk), keyEvent(vk) || padPressed(bit), dt); };
    const bool fresh = padPressed(XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN) || keyEvent(VK_UP) || keyEvent(VK_DOWN);
    if (fresh || !(padHeld(XINPUT_GAMEPAD_DPAD_UP) || padHeld(XINPUT_GAMEPAD_DPAD_DOWN) || ui::keyDown(VK_UP) || ui::keyDown(VK_DOWN))) s_heldFrom = g_now;
    const bool up = nav(0, XINPUT_GAMEPAD_DPAD_UP, VK_UP), down = nav(1, XINPUT_GAMEPAD_DPAD_DOWN, VK_DOWN);
    const bool left = nav(2, XINPUT_GAMEPAD_DPAD_LEFT, VK_LEFT), right = nav(3, XINPUT_GAMEPAD_DPAD_RIGHT, VK_RIGHT);
    const bool lb = padPressed(XINPUT_GAMEPAD_LEFT_SHOULDER), rb = padPressed(XINPUT_GAMEPAD_RIGHT_SHOULDER), tab = keyEvent(VK_TAB);
    const TabSet* tabs = solTabs(fr.id);
    const Sides* sides = solSides(fr.id);
    if (tabs && (lb || rb || tab)) {  // the first button is the left tab's, the other the right one's
        const int to = lb ? tabs->pages.front().first : rb ? tabs->pages.back().first : tabs->pages[tabs->pages.front().first == fr.id ? 1 : 0].first;
        if (to != fr.id) solPage(to), sfx(skin::S_CLICK);
        return;
    }
    if (sides && (lb || rb || tab)) {
        if (sides->go(lb ? -1 : 1)) ui::refresh(), sfx(skin::S_CLICK);
        else sfx(skin::S_NOPE);
        return;
    }
    if (n > 0) {
        const int by = !m.grid && n > 40 && g_now - s_heldFrom > 1.2 ? (g_now - s_heldFrom > 3.0 ? 6 : 3) : 1;  // held down in a long list: faster
        if (m.grid) {
            if (up) fr.sel = solStep(m, fr.sel, 0, -1);
            if (down) fr.sel = solStep(m, fr.sel, 0, 1);
            if (left) fr.sel = solStep(m, fr.sel, -1, 0);
            if (right && !m.items[size_t(fr.sel)].onRight) fr.sel = solStep(m, fr.sel, 1, 0);
        } else {
            if (up) fr.sel = by > 1 ? std::max(0, fr.sel - by) : (fr.sel + n - 1) % n;
            if (down) fr.sel = by > 1 ? std::min(n - 1, fr.sel + by) : (fr.sel + 1) % n;
        }
        const int page = std::max(1, g_l.rows - 1);
        if (keyEvent(VK_PRIOR, true) || lb) fr.sel = std::max(0, fr.sel - page);
        if (keyEvent(VK_NEXT, true) || rb) fr.sel = std::min(n - 1, fr.sel + page);
        if (keyEvent(VK_HOME)) fr.sel = 0;
        if (keyEvent(VK_END)) fr.sel = n - 1;
    }
    g_hoverRow = -1;
    if (overPanel()) {
        blockGameInput(VH_BLOCK_MOUSE);
        const float mx = g_mouse.x * g_winW, my = g_mouse.y * g_winH, s = g_l.s;
        const bool click = (g_mouse.buttons & 1) && !(g_mousePrev.buttons & 1);
        for (const SolCell& c : g_cells)
            if (mx >= c.x && mx < c.x + c.w && my >= c.y && my < c.y + c.h && c.item < n) g_hoverRow = c.item;
        if (click && g_hoverRow >= 0) {
            if (g_hoverRow < n && m.items[size_t(g_hoverRow)].star && mx > g_l.x + g_l.w - 64 * s) {  // the star itself
                fr.sel = g_hoverRow;
                auto fn = m.items[size_t(g_hoverRow)].onRight;
                return sfx(skin::S_SELECT), fn();
            }
            if (fr.sel == g_hoverRow) return solActivate(g_hoverRow);
            fr.sel = g_hoverRow;
        }
        if (click && my >= P.lockY && my < P.lockY + P.lockH) return setLocked(!g_look.locked), sfx(skin::S_SELECT);
        if (click && tabs && my >= P.tabsY && my < P.tabsY + kSolTabs * s) {
            const size_t i = std::min(tabs->pages.size() - 1, size_t(std::max(0.f, (mx - g_l.x) / g_l.w) * float(tabs->pages.size())));
            if (tabs->pages[i].first != fr.id) solPage(tabs->pages[i].first), sfx(skin::S_CLICK);
            return;
        }
        if (click && m.search && m.searchOpen && my >= P.fieldY && my < P.fieldY + 46 * s) {
            auto fn = m.searchOpen;
            sfx(skin::S_CLICK);
            return fn();
        }
        const int wheel = (g_mouse.wheel - g_mousePrev.wheel) / 120;
        if (wheel != 0 && n > 0) fr.sel = std::max(0, std::min(n - 1, fr.sel - wheel));
        if ((g_mouse.buttons & 2) && !(g_mousePrev.buttons & 2)) return sfx(skin::S_BACK), ui::pop();
    }
    if (fr.sel != was) return sfx(skin::S_MOVE, !fresh && !left && !right && g_now - s_heldFrom > 0.2);
    if (n > 0 && (left || right)) {
        const Item& it = m.items[size_t(fr.sel)];
        const int dir = right ? 1 : -1;
        if (m.grid && !it.onRight) return;  // the edge: nothing that way
        const std::string v = itemValue(it);
        const bool sw = it.type == Type::Toggle, slide = it.adjustable() && !sw, on = sw && it.b && *it.b;
        if (sw && on == (dir > 0)) return;  // on is right, off is left
        const size_t depth = ui::g_stack.size();
        const int page = fr.id, sel = fr.sel;
        g_inPress = true;
        sideways(sel, dir);
        g_inPress = false;
        if (ui::g_stack.size() != depth) return sfx(skin::S_CLICK);
        if (sw) return sfx(skin::S_SELECT);
        if (slide && ui::currentMenu() == page && sel < int(ui::get(page).items.size()) && itemValue(ui::get(page).items[size_t(sel)]) != v) return sfx(skin::S_MOVE, !(padPressed(XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT) || keyEvent(VK_LEFT) || keyEvent(VK_RIGHT)));
        return;
    }
    if ((keyEvent(VK_RETURN) || padPressed(XINPUT_GAMEPAD_A)) && n > 0) return solActivate(fr.sel);
    if (keyEvent(VK_BACK) || keyEvent(VK_ESCAPE) || padPressed(XINPUT_GAMEPAD_B)) return sfx(skin::S_BACK), ui::pop();
    if (padPressed(XINPUT_GAMEPAD_X) && g_undo) return sfx(skin::S_SELECT), g_undo();
}
