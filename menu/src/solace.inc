// Outfit & Body Manager 2.0.0 beta 2 and 3 - the new menu's look (Hanna's design): squared panes of see-through purple over the live
// game, a picture banner on top, tiles on Home and on a person's page, and plain lists on the other pages.
//
// Part of omui.cpp (included there, inside its namespace): it draws the same pages with the same rows, and what a row does is
// the same code. The old look stays beside it (Settings > Use the Old Menu). Sizes are the drawings' at 1080p, times s.

// ---- The colours: change the look here ---------------------------------------------------------------------------------
struct SolColours {
    uint32_t tint, ink, soft, acc, on, line, scrim;  // the glass, words, small words, the highlight, words on it, hairlines, the shade over the banner
    float solid;                                     // how solid the glass is, 0..1
} K;
const uint32_t kSolTint = 0x1B0D3BFF, kSolInk = 0xF4F0FFFF, kSolSoft = 0xD9CCF4FF, kSolAccent = 0x7F49F2FF, kSolScrim = 0x180C34FF;

float solLum(uint32_t c) {
    auto ch = [](uint32_t v) { const float f = float(v & 255) / 255.f; return f <= 0.04045f ? f / 12.92f : std::pow((f + 0.055f) / 1.055f, 2.4f); };
    return 0.2126f * ch(c >> 24) + 0.7152f * ch(c >> 16) + 0.0722f * ch(c >> 8);
}
float solContrast(uint32_t a, uint32_t b) { const float x = solLum(a), y = solLum(b); return (std::max(x, y) + 0.05f) / (std::min(x, y) + 0.05f); }
uint32_t solOn(uint32_t behind) { return solContrast(0xFFFDF9FF, behind) >= 3.f ? 0xFFFDF9FF : 0x1A0E30FF; }  // words that read on it
void solColours() {
    K.tint = kSolTint, K.ink = kSolInk, K.soft = kSolSoft, K.scrim = kSolScrim;
    const int n = int(sizeof kAccents / sizeof kAccents[0]);
    K.acc = g_look.solAccent <= 0 ? kSolAccent : kAccents[std::min(g_look.solAccent, n) - 1].rgba;
    K.solid = 1.f - 0.34f * float(std::max(0, std::min(100, g_look.clear))) / 100.f;
    if (g_look.myTheme && g_theme.custom) {  // a theme of your own: its colours in this layout
        const Theme& t = g_theme;
        K.tint = K.scrim = t.panel | 0xFF, K.acc = t.accent | 0xFF, K.solid = float(std::max(66, std::min(100, t.opacity))) / 100.f;
        K.ink = solContrast(t.text, t.panel) >= 4.f ? t.text | 0xFF : solOn(t.panel);
        K.soft = (t.subtext & 0xFFFFFF00u) && solContrast(t.subtext, t.panel) >= 3.f ? t.subtext | 0xFF : mixRgb(K.ink, K.tint, 0.22f);
    }
    K.on = solOn(K.acc);
    K.line = (K.ink & 0xFFFFFF00u) | 0x4C;
    // the cards the old look draws too (typing, yes or no, messages): these colours, square
    C_PANEL = C_PANEL_SOLID = (K.tint & 0xFFFFFF00u) | 0xF0, C_HEADER = C_PANEL, C_TEXT = K.ink, C_DIM = K.soft, C_MUTED = mixRgb(K.soft, K.tint, 0.2f);
    C_CARD = mixRgb(K.tint, K.ink, 0.08f) | 0xFF, C_FIELD = K.tint | 0xFF;
    g_round = 0.f, g_acc2 = 0, C_SEL = 0, C_SELTEXT = K.on, C_EDGE = K.line;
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
        const float room = std::max(5 * kSolRow * s, g_winH - kSolX * s - P.footH - gap - P.lockH - gap - y - 2 * pad);
        if (n) {
            fr.top = std::max(0, std::min(fr.top, n - 1));
            if (fr.sel < fr.top) fr.top = fr.sel;
            if (fr.sel - fr.top > 40) fr.top = fr.sel - 40;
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
    float s = g_winH / 1080.f * float(std::max(70, std::min(150, g_look.scale))) / 100.f;
    solLayoutAt(m, fr, s);
    for (int i = 0; i < 3 && g_l.y + g_l.totalH > g_winH - 8.f; ++i) solLayoutAt(m, fr, s *= (g_winH - 9.f) / (g_l.y + g_l.totalH));  // tiles don't scroll: a large Menu Size stops where the page fills the screen
}

// ---- Drawing --------------------------------------------------------------------------------------------------------------
void solBox(float x, float y, float w, float h, float t, uint32_t c) {  // an outline, inside x, y, w, h
    t = std::max(1.f, t);
    rect(x, y, w, t, c), rect(x, y + h - t, w, t, c), rect(x, y + t, t, h - 2 * t, c), rect(x + w - t, y + t, t, h - 2 * t, c);
}
// A fade: ViceHook's own where it has one (0.24.0), else thin strips.
void solFade(float x, float y, float w, float h, uint32_t c, float a0, float a1, bool across, float alpha) {  // a colour thinning out, down or across
    if (w <= 0 || h <= 0) return;
    auto at = [&](float a) { return withAlpha((c & 0xFFFFFF00u) | uint32_t(255.f * a + 0.5f), alpha); };
    if (skin::fade(x / g_winW, y / g_winH, w / g_winW, h / g_winH, at(a0), at(a1), across)) return;
    const float len = across ? w : h;
    const int steps = std::max(2, std::min(24, int(std::max(std::fabs(a1 - a0) * 40.f, len < 3 ? 1.f : 4.f))));
    float prev = std::round(across ? x : y);
    for (int i = 0; i < steps; ++i) {
        const float next = std::round((across ? x + w * float(i + 1) / float(steps) : y + h * float(i + 1) / float(steps)));
        const uint32_t col = at(a0 + (a1 - a0) * (float(i) + 0.5f) / float(steps));
        if (next > prev) across ? rect(prev, y, next - prev, h, col) : rect(x, prev, w, next - prev, col);
        prev = next;
    }
}
// The lit edge: bright on top and down the left, softer on the right and below, and one fine line further in.
void solEdge(float x, float y, float w, float h, float s, float alpha) {
    const float t = std::max(1.f, std::round(2 * s)), in = std::round(5 * s);
    rect(x, y, w, t, withAlpha(0xFFFFFFBF, alpha));
    rect(x + t, y + h - t, w - t, t, withAlpha(0xFFFFFF61, alpha));
    solFade(x, y + t, t, h - t, 0xFFFFFFFF, 0.70f, 0.18f, false, alpha);
    solFade(x + w - t, y + t, t, h - 2 * t, 0xFFFFFFFF, 0.35f, 0.50f, false, alpha);
    if (h > 3 * in && w > 3 * in) solBox(x + in, y + in, w - 2 * in, h - 2 * in, 1, withAlpha(0xFFFFFF17, alpha));
}
// One slanted band of the shine, FROM..TO of the pane's width at its top, cut off at the pane's left side.
void solBand(float x, float y, float w, float h, float s, float from, float to, float alpha) {
    const float tall = std::min(h, 520.f * s), lean = tall * 0.55f;
    const float in[4][2] = {{x + w * from, y}, {x + w * to, y}, {x + w * to - lean, y + tall}, {x + w * from - lean, y + tall}};
    std::vector<float> out;
    for (int i = 0; i < 4; ++i) {
        const float *a = in[i], *b = in[(i + 1) % 4];
        if (a[0] >= x) out.push_back(a[0]), out.push_back(a[1]);
        if ((a[0] >= x) != (b[0] >= x)) out.push_back(x), out.push_back(a[1] + (b[1] - a[1]) * (x - a[0]) / (b[0] - a[0]));
    }
    if (out.size() >= 6) polyP(out, withAlpha(0xFFFFFF0D, alpha));
}
// A pane of glass: the game behind it (blurred when that's on), the purple, two bands of shine, light falling in from the top, and
// its lit edge. About a dozen drawing calls.
void solGlass(float x, float y, float w, float h, float alpha) {
    const float s = g_l.s, r = std::round(x + w), b = std::round(y + h);
    x = std::round(x), y = std::round(y), w = r - x, h = b - y;
    if (g_look.solBlur) skin::blur(x / g_winW, y / g_winH, w / g_winW, h / g_winH, 0.045f);
    rect(x, y, w, h, withAlpha((K.tint & 0xFFFFFF00u) | uint32_t(K.solid * 255.f + 0.5f), alpha));
    solBand(x, y, w, h, s, 0.10f, 0.36f, alpha), solBand(x, y, w, h, s, 0.42f, 0.47f, alpha);
    solFade(x, y, w, std::min(70.f * s, h), 0xFFFFFFFF, 0.13f, 0.f, false, alpha);
    solEdge(x, y, w, h, s, alpha);
}
void solBanner(float x, float y, float w, float h, float at, float alpha) {  // the picture, cut to fit
    float bw = 0, bh = 0;
    if (!skin::bannerSize(&bw, &bh)) {
        solGlass(x, y, w, h, alpha);
        return rect(x, y, w, h, withAlpha((K.acc & 0xFFFFFF00u) | 0x38, alpha));
    }
    const float k = std::max(w / bw, h / bh), sw = w / k, sh = h / k;
    rect(x, y, w, h, withAlpha(K.tint, alpha));
    skin::drawBanner((bw - sw) * 0.5f, (bh - sh) * at, sw, sh, x / g_winW, y / g_winH, w / g_winW, h / g_winH, alpha);
}
void solChev(float x, float cy, float s, uint32_t c, bool left = false) {
    const float d = (left ? -8.f : 8.f) * s, h = 8.f * s, w = std::max(1.f, 2.f * s);
    lineP(x - d, cy - h, x + d * 0.06f, cy + h * 0.06f, w, c), lineP(x + d * 0.06f, cy - h * 0.06f, x - d, cy + h, w, c);  // a little past the point, so it closes
}
float solKey(float x, float cy, const std::string& k, const std::string& what, float s, float alpha, float size = 17.f) {  // a key or button in a box, and what it does
    const float kw = std::max(28 * s, textW(k, 16.f * s, F_HEAD) + 14 * s);
    solBox(x, cy - 14 * s, kw, 28 * s, 1.5f * s, withAlpha((K.ink & 0xFFFFFF00u) | 0x8C, alpha));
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
        rect(x, cy - d / 2, d, d, withAlpha(sel ? K.on : K.acc, alpha));
        solIcon("check", x + d / 2, cy, 22 * s, withAlpha(sel ? K.acc : K.on, alpha), 2.6f);
    } else solBox(x, cy - d / 2, d, d, 2 * s, withAlpha(sel ? K.on : K.soft, alpha));
}
float solTag(const Shown& t, float x, float cy, uint32_t c, float s, float alpha) {
    const float w = textW(t, 17.f * s, F_HEAD) + 16 * s;
    solBox(x, cy - 13 * s, w, 26 * s, 1.5f * s, withAlpha(c, alpha));
    text(t, x + w / 2, cy + 1 * s, 17.f * s, withAlpha(c, alpha), 1, F_HEAD);
    return w;
}
const char* solBadge(const ui::Item& it) {
    if (it.type == Type::Float || it.type == Type::List) return "";  // no room beside what it's set to (and every body slider had one)
    return it.badge == ui::Badge::Early ? "Early beta" : it.badge == ui::Badge::Exp ? "Beta" : it.badge == ui::Badge::Test ? "Testing" : "";
}

void solTile(const ui::Menu& m, const SolCell& c, bool sel, float s, float alpha) {
    const ui::Item& it = m.items[size_t(c.item)];
    const bool na = it.badge == ui::Badge::NA, tick = it.type == Type::Toggle && it.b, on = tick && *it.b;
    const uint32_t ink = na ? mixRgb(K.soft, K.tint, 0.45f) : sel ? K.on : K.ink, soft = sel && !na ? K.on : na ? ink : K.soft;
    if (sel) {
        rect(c.x, c.y, c.w, c.h, withAlpha(K.acc, alpha));
        solBox(c.x - 5 * s, c.y - 5 * s, c.w + 10 * s, c.h + 10 * s, 5 * s, withAlpha(0xFFFFFFFF, alpha));
    } else {
        solGlass(c.x, c.y, c.w, c.h, alpha);
        if (on || it.strong) solBox(c.x, c.y, c.w, c.h, 3 * s, withAlpha(K.acc, alpha));
    }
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
    else if (!v.empty()) text(fit(v, c.w - 74 * s, 18.f * s), c.x + c.w - 14 * s, c.y + 34 * s, 18.f * s, withAlpha(soft, alpha), 2);
    const Shown under = !badge.empty() ? badge : sub;
    // on two lines, smaller where its words are too long for that (another language's)
    float size = 23.f * s;
    std::vector<Shown> name;
    do size -= 1.f * s, name = wrap(labelOf(it), c.w - 22 * s, size, 3);
    while (size > 15.f * s && (name.size() > 2 || std::any_of(name.begin(), name.end(), [&](const Shown& l) { return textW(l, size, F_HEAD) > c.w - 22 * s; })));
    if (name.size() > 2) name = wrap(labelOf(it), c.w - 22 * s, size, 2);
    float y = c.y + c.h - (under.empty() ? 22 * s : 46 * s) - float(name.size() - 1) * 24 * s;
    for (const Shown& l : name) text(fit(l, c.w - 22 * s, size, F_HEAD), c.x + 14 * s, y, size, withAlpha(ink, alpha), 0, F_HEAD), y += 24 * s;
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
        rect(c.x + 4 * s, c.y + 1 * s, c.w - 8 * s, c.h - 2 * s, withAlpha(K.acc, alpha));
        solBox(c.x, c.y - 3 * s, c.w, c.h + 6 * s, 4 * s, withAlpha(0xFFFFFFFF, alpha));
    } else if (it.type == Type::Action && !it.onRight && it.label.compare(0, 6, "Search") == 0) solBox(c.x + (own ? 8 : 14) * s, c.y + 2 * s, c.w - (own ? 16 : 28) * s, c.h - 5 * s, 1.5f * s, withAlpha((K.ink & 0xFFFFFF00u) | 0x8C, alpha));
    else if (g_hoverRow == c.item) rect(c.x + 4 * s, c.y, c.w - 8 * s, c.h, withAlpha((K.ink & 0xFFFFFF00u) | 0x12, alpha));
    const bool field = !m.search && it.type == Type::Action && !it.onRight && it.label.compare(0, 6, "Search") == 0;  // a place to type
    const uint32_t ink = na ? mixRgb(K.soft, K.tint, 0.45f) : sel ? K.on : field ? K.soft : K.ink, soft = sel ? K.on : na ? ink : K.soft;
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
        const bool on = it.b && *it.b;
        const float w = 52 * s, h = 26 * s, bx = right - w;
        if (on) {
            rect(bx, cy - h / 2, w, h, withAlpha(sel ? K.on : K.acc, alpha));
            rect(bx + w - 23 * s, cy - 9 * s, 19 * s, 18 * s, withAlpha(sel ? K.acc : K.on, alpha));
        } else {
            solBox(bx, cy - h / 2, w, h, 2 * s, withAlpha(soft, alpha));
            rect(bx + 5 * s, cy - 8 * s, 18 * s, 16 * s, withAlpha(soft, alpha));
        }
        const std::string word = on ? "On" : "Off";
        text(word, bx - 10 * s, cy, 17.f * s, withAlpha(soft, alpha), 2);
        right = bx - std::max(46 * s, textW(word, 17.f * s) + 18 * s);
    } else if (it.type == Type::Int || it.type == Type::Float) {
        const float vw = std::max(56 * s, textW(v, vs, F_HEAD)), L = 130 * s;
        text(v, right, cy, vs, withAlpha(ink, alpha), 2, F_HEAD);
        const float lo = it.type == Type::Int ? float(it.imin) : it.fmin, hi = it.type == Type::Int ? float(it.imax) : it.fmax;
        const float now = it.type == Type::Int ? (it.i ? float(*it.i) : lo) : (it.f ? *it.f : lo);
        const float t = hi > lo ? std::max(0.f, std::min(1.f, (now - lo) / (hi - lo))) : 0.f, bx = right - vw - 14 * s - L;
        rect(bx, cy - 1.5f * s, L, 3 * s, withAlpha((soft & 0xFFFFFF00u) | 0x66, alpha));
        rect(bx, cy - 2.5f * s, L * t, 5 * s, withAlpha(sel ? K.on : K.acc, alpha));
        rect(bx + L * t - 6 * s, cy - 11 * s, 12 * s, 22 * s, withAlpha(sel ? K.on : K.acc, alpha));
        right = bx - 16 * s;
    } else if (it.type == Type::List) {
        const Shown shown = fit(v, c.w * 0.44f, vs, F_HEAD);
        const float vw = textW(shown, vs, F_HEAD), d = 28 * s;
        solBox(right - d, cy - d / 2, d, d, 1.5f * s, withAlpha(soft, alpha));
        solChev(right - d / 2 + 3 * s, cy, s, withAlpha(ink, alpha));
        text(shown, right - d - 10 * s, cy, vs, withAlpha(ink, alpha), 2, F_HEAD);
        const float lx = right - d - 20 * s - vw - d;
        solBox(lx, cy - d / 2, d, d, 1.5f * s, withAlpha(soft, alpha));
        solChev(lx + d / 2 - 3 * s, cy, s, withAlpha(ink, alpha), true);
        right = lx - 12 * s;
    } else {
        if (it.star) solStar(right - 13 * s, cy, 27 * s, it.star(), withAlpha(sel ? ink : it.star() ? K.ink : (K.ink & 0xFFFFFF00u) | 0x80, alpha)), right -= 40 * s;
        else if (it.type == Type::Link || (sel && it.onRight)) solChev(right - 2 * s, cy, s, withAlpha(sel ? ink : (K.ink & 0xFFFFFF00u) | 0xA6, alpha)), right -= 24 * s;
        if (on) {  // on you now
            const float bw = textW("On", 18.f * s, F_HEAD) + 18 * s;
            solBox(right - bw, cy - 14 * s, bw, 28 * s, 2.5f * s, withAlpha(sel ? K.on : K.acc, alpha));
            text("On", right - bw / 2, cy, 18.f * s, withAlpha(ink, alpha), 1, F_HEAD), right -= bw + 10 * s;
        } else if (!v.empty()) {
            const Shown shown = fit(v, c.w * 0.46f, vs);
            text(shown, right, cy, vs, withAlpha(soft, alpha), 2), right -= textW(shown, vs) + 14 * s;
        }
    }
    if (it.swatch) {
        rect(right - 24 * s, cy - 11 * s, 22 * s, 22 * s, withAlpha(it.swatch() | 0xFF, alpha));
        solBox(right - 24 * s, cy - 11 * s, 22 * s, 22 * s, 1.5f * s, withAlpha(soft, alpha)), right -= 34 * s;
    }
    const Shown badge = say(solBadge(it));
    const float bw = badge.empty() ? 0.f : textW(badge, 17.f * s, F_HEAD) + 32 * s, room = std::max(40 * s, right - x - bw);
    const int f = sel || on ? F_HEAD : F_BODY;
    float size = (!sub.empty() ? 23.f : own ? 24.f : 25.f) * s;
    const float least = (name.s == it.label ? 21.f : 16.f) * s;              // (another language's: more so)
    while (size > least && textW(name, size, f) > room) size -= 1.f * s;  // a long name: a little smaller before it's cut
    name = fit(name, room, size, f);
    const float ny = sub.empty() ? cy : cy - 11 * s;
    text(name, x, ny, size, withAlpha(ink, alpha), 0, f);
    if (!badge.empty()) solTag(badge, x + textW(name, size, f) + 12 * s, ny, soft, s, alpha);
    if (!sub.empty()) text(fit(sub, right - x, 17.5f * s), x, cy + 14 * s, 17.5f * s, withAlpha(soft, alpha));
}

void solDraw(float alpha) {
    if (ui::g_stack.empty()) return;
    ui::Frame& fr = ui::g_stack.back();
    ui::Menu& m = ui::get(fr.id);
    solLayout(m, fr);
    const Layout& l = g_l;
    const float s = l.s, x = l.x, w = l.w, G = kSolGap * s;
    const int n = int(m.items.size());
    const TabSet* tabs = solTabs(fr.id);

    // the banner: the menu's name on Home, the page's on the others
    const float in = P.panes ? 0.f : 2 * s;  // one sheet: the picture lies in it, inside its edge
    if (!P.panes) solGlass(x, l.y, w, l.totalH, alpha);
    solBanner(x + in, l.y + in, w - 2 * in, P.bannerH - in, m.hero ? 0.f : 0.66f, alpha);
    if (m.hero) {
        solFade(x, l.y, w, 165 * s, K.scrim, 0.7f, 0.f, false, alpha);
        solFade(x, l.y, w * 0.55f, P.bannerH, K.scrim, 0.35f, 0.f, true, alpha);
        solFade(x, l.y + P.bannerH - 64 * s, w, 64 * s, K.scrim, 0.f, 0.8f, false, alpha);
        text(m.title, x + 24 * s, l.y + 48 * s, 58.f * s, withAlpha(K.ink, alpha));
        text(m.subtitle, x + 27 * s, l.y + 92 * s, 21.f * s, withAlpha(K.soft, alpha));
        text(m.credit, x + 26 * s, l.y + P.bannerH - 22 * s, 18.f * s, withAlpha(K.soft, alpha));
    } else {
        solFade(x + in, l.y + in, w * (P.panes ? 0.8f : 0.9f), P.bannerH - in, K.scrim, 0.97f, 0.f, true, alpha);
        const Shown title = tabs ? say(tabs->title) : m.title.empty() ? say("Menu") : titleOf(m);
        float size = 42.f * s;
        while (size > 26 * s && textW(title, size, F_HEAD) > w * 0.8f) size -= 2 * s;
        text(fit(title, w - 48 * s, size, F_HEAD), x + 24 * s, l.y + 44 * s, size, withAlpha(K.ink, alpha), 0, F_HEAD);
        std::string crumb;
        for (size_t i = ui::g_stack.size() > 2 ? 1 : 0; i + 1 < ui::g_stack.size(); ++i) {  // straight from Home: "Home"; further in, the pages between
            const TabSet* t = solTabs(ui::g_stack[i].id);
            crumb += (crumb.empty() ? "" : "  /  ") + (i == 0 ? say("Home") : t ? say(t->title) : titleOf(ui::get(ui::g_stack[i].id))).s;
        }
        if (!m.filter.empty() && !m.search) crumb = say("Search").s + ": \"" + m.filter + "\"";
        text(fit(Shown(crumb), w - 52 * s, 19.f * s), x + 26 * s, l.y + 80 * s, 19.f * s, withAlpha(K.soft, alpha));
        if (!P.panes) rect(x + in, l.y + P.bannerH, w - 2 * in, 2 * s, withAlpha(K.acc, alpha));
    }
    if (P.panes) solEdge(x, l.y, w, P.bannerH, s, alpha);

    if (P.stripY >= 0) {  // what's on you now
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
        const size_t k = tabs->pages.size();
        const float tw = (w - G * float(k - 1)) / float(k), cy = P.tabsY + kSolTabs * s / 2;
        const bool ps = pads::connectedFamily() == 1;
        for (size_t i = 0; i < k; ++i) {
            const float tx = x + float(i) * (tw + G);
            const bool on = tabs->pages[i].first == fr.id;
            const uint32_t c = on ? K.on : K.ink;
            if (on) rect(tx, P.tabsY, tw, kSolTabs * s, withAlpha(K.acc, alpha)), solBox(tx - 4 * s, P.tabsY - 4 * s, tw + 8 * s, kSolTabs * s + 8 * s, 4 * s, withAlpha(0xFFFFFFFF, alpha));
            else solGlass(tx, P.tabsY, tw, kSolTabs * s, alpha);
            const std::string key = !g_usingPad ? "Tab" : i == 0 ? (ps ? "L1" : "LB") : (ps ? "R1" : "RB");
            const float kw = std::max(42 * s, textW(key, 17.f * s, F_HEAD) + 12 * s), kx = i == 0 ? tx + 12 * s : tx + tw - 12 * s - kw;
            if (g_usingPad || !on) {  // Tab flips to the other one
                solBox(kx, cy - 14 * s, kw, 28 * s, 1.5f * s, withAlpha(c, alpha));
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
        solGlass(x, P.bodyY, w, P.bodyH, alpha);
    }
    if (m.search) {
        const bool live = g_modal == Modal::Live;
        const float fx = x + 24 * s, fw = w - 48 * s, fh = 46 * s, cy = P.fieldY + fh / 2;
        if (live) rect(fx, P.fieldY, fw, fh, withAlpha(K.tint, alpha));
        solBox(fx, P.fieldY, fw, fh, (live ? 3.f : 1.5f) * s, withAlpha(live ? K.acc : (K.ink & 0xFFFFFF00u) | 0x8C, alpha));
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
    for (int pass = 0; pass < 2; ++pass)  // the selected one last: its frame lies over its neighbours
        for (const SolCell& c : g_cells) {
            const bool sel = c.item == fr.sel;
            if (sel != (pass == 1)) continue;
            if (c.tile) solTile(m, c, sel, s, alpha);
            else solRow(m, c, sel, pieces, bulk, icons, s, alpha);
        }
    if (P.more && !m.grid) {
        const float top = P.bodyY + 14 * s, h = P.bodyH - 28 * s, bar = std::max(28 * s, h * float(P.shown) / float(n));
        rect(x + w - 7 * s, top, 3 * s, h, withAlpha(K.line, alpha));
        rect(x + w - 7 * s, top + (h - bar) * float(fr.top) / float(std::max(1, n - P.shown)), 3 * s, bar, withAlpha(K.acc, alpha));
    }

    if (P.panes) solGlass(x, P.lockY, w, P.lockH, alpha);
    else rect(x + 24 * s, P.lockY, w - 48 * s, 1, withAlpha(K.line, alpha));
    lockDraw(x, P.lockY, w, P.lockH - (P.panes ? 0 : 4 * s), (P.panes ? 20 : 26) * s, s, alpha);

    // the help line and the keys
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
}

// The cards over the menu: a name to type, a yes or no, a key to press.
void solModal(float alpha) {
    const Layout& l = g_l;
    const float s = l.s, m = 8 * s;
    rect(l.x - m, l.y - m, l.w + 2 * m, l.totalH + 2 * m, withAlpha(0x0A0418A8, alpha));
    const float x = l.x + 16 * s, w = l.w - 32 * s, y = l.y + 124 * s;
    auto card = [&](float h) {
        rect(x, y, w, h, withAlpha(K.tint | 0xFF, alpha));
        solBox(x, y, w, h, 3 * s, withAlpha(K.acc, alpha));
    };
    if (g_modal == Modal::Text) {
        card(190 * s);
        text(fit(g_modalPrompt, w - 48 * s, 23.f * s, F_HEAD), x + 24 * s, y + 34 * s, 23.f * s, withAlpha(K.ink, alpha), 0, F_HEAD);
        solBox(x + 24 * s, y + 62 * s, w - 48 * s, 52 * s, 2 * s, withAlpha((K.ink & 0xFFFFFF00u) | 0x8C, alpha));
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
            if (sel) rect(x + 24 * s, by, w - 48 * s, 48 * s, withAlpha(K.acc, alpha)), solBox(x + 20 * s, by - 4 * s, w - 40 * s, 56 * s, 4 * s, withAlpha(0xFFFFFFFF, alpha));
            else solBox(x + 24 * s, by, w - 48 * s, 48 * s, 1.5f * s, withAlpha(K.line, alpha));
            text(opts[i], x + 44 * s, by + 24 * s, 22.f * s, withAlpha(sel ? K.on : K.ink, alpha), 0, F_HEAD);
        }
    } else if (g_modal == Modal::Key) {
        card(130 * s);
        text("Press the key you want", x + 24 * s, y + 38 * s, 23.f * s, withAlpha(K.ink, alpha), 0, F_HEAD);
        solKey(solKey(x + 24 * s, y + 92 * s, "Esc", "No key", s, alpha), y + 92 * s, "Bksp", "Keep it as it is", s, alpha);
    }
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
        if (click && my >= P.lockY && my < P.lockY + P.lockH) return setLocked(!g_locked), sfx(skin::S_SELECT);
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
