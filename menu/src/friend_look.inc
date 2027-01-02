// SolaceVI 2.0.0 beta 29 - a saved character on a friend (friend.cpp), part of faces.cpp.
//
// The friend is a ped of that person's own model, so their look goes on it the way it goes on people in a Director scene, and what the
// save has over it the way it goes on you: the same reading of the save (wantOf) and the same calls for each piece. Nothing here knows
// or changes who you are: no Undo step, no swap, no look that's kept.
//
// Beta 30 (Hanna, 30 Dec: "charlottes hair was brown idk if that was right"; her log): it wasn't. The clothes list names a hairstyle and a
// colour of the Wardrobe's first and has the ones that were really on after them; on you both kinds go on in that order, and then you're
// built as a whole, which is when the game chooses the colour hair is drawn in. A friend only got the first kind and was never built. Now
// it's the same steps in the same order as on you, and the log says what hair they ended up with and what the game draws it in.
//
// Beta 32 (Hanna, 30 Dec: "make the someone you saved characters and outfits available"): any saved character, a save of Jason's or
// Lucia's own too. It's a ped of its own of their model, as the menu has always made one for a moment to read their face and body off;
// the game keeps its record of the real two by their ped, so it takes this one for nobody. And a saved outfit on whoever comes along.
bool g_buildTakesHead = false;  // the build left somebody without their own face: nobody is built again this session
const json::Value& personOf(const json::Value& saved) {
    const json::Value* const ped = saved.get("ped");
    return ped && ped->type == json::Value::Object ? *ped : saved;
}
uint64_t friendModel(const json::Value& saved, const std::string& who) {
    const json::Value& shape = personOf(saved);
    const int its = who == "jason" ? 0 : who == "lucia" ? 1 : -1;
    uint64_t m = bodyOfShape(shape);
    if (Part p[2]; !m && its >= 0) {
        const int from = shape.flag("mp") ? -1 : leadLook(shape, its, p);
        m = from >= 0 ? p[from].model : shape.flag("mp") ? modelFromText(shape.s("look_of")) : game::leadBody(its == 0 ? 1 : 0);
    }
    return m && wearlook::grownBody(m) ? m : 0;
}
// The hair somebody has on: the style, and the colour piece on it.
void hairOn(const std::vector<Worn>& on, uint32_t* style, uint32_t* colour) {
    *style = *colour = 0;
    for (const Worn& x : on) {
        if (!x.item) continue;
        if (metaped::name(x.cat) == "hair") *style = x.item;
        else if (wardrobe::hairColourPiece(x) && wardrobe::headHair(x.item, x.cat)) *colour = x.item;
    }
}
// Worker, once they're dressed and built: what their hair is drawn in, and the set to hold on it when that isn't what the save looked like (0: none).
uint32_t friendHair(const Ped& p, const std::string& name, const std::string& list, bool built) {
    std::vector<Worn> on;
    std::vector<uint32_t> sets;
    uint32_t style = 0, colour = 0, slider = 0, facial = 0;
    metaped::worn(p, &on, nullptr);
    hairOn(on, &style, &colour);
    for (int i = 0; i < 20 && game::exists(p) && !haircolour::friendSets(p, &sets, 0); ++i) WAIT(100);
    wardrobe::savedSets(list, &slider, &facial);
    const uint32_t seen = wardrobe::savedDrawn(list), known = colour ? hairfollow::knownSet(colour) : 0;
    const uint32_t want = slider ? slider : seen ? seen : known;
    const bool as = !want || sets.empty() || (sets.size() == 1 && sets[0] == want);
    std::string is;
    for (uint32_t x : sets) is += util::fmt("%s%08X", is.empty() ? "" : " ", x);
    util::log("friend: %s's hair: %s (%08X) in %s (%08X)%s; the game draws it in %s; %s", name.c_str(), style ? wardrobe::displayName(style).c_str() : "none", style, colour ? wardrobe::displayName(colour).c_str() : "no colour of its own", colour,
              built ? ", built with it" : ", NOT built with it", is.empty() ? "nothing that can be read" : is.c_str(),
              !want ? "what the save looked like isn't known" : util::fmt("%s: %08X%s", slider ? "the save has a slider colour" : seen ? "it was drawn in this when saved" : "that colour is drawn in this on others", want, as ? "" : ", so that's put on it").c_str());
    return as ? 0 : want;
}
// Worker. How many pieces didn't go on; -1 they're gone. out: what's held on them while they're with you.
int dressFriend(const Ped& p, const json::Value& saved, const std::string& who, const std::string& name, const std::string& list, FriendLook* out,
                const std::function<void(const char*)>& say) {
    const json::Value shape = personOf(saved);
    const auto here = [&p] { return game::exists(p) && !(p == game::me()); };
    const auto settle = [&] { for (int i = 0; i < 60 && here() && !PED::IS_PED_READY_TO_RENDER(p); ++i) WAIT(50); };
    OwnWant w = wantOf(shape, who, name);
    settle();
    if (!here()) return -1;
    bodyshape::PedBody own;
    bodyshape::readPedBody(p, &own);
    say("Putting their look on");
    looks::pinKit(w.model);
    std::string why;
    int failed = 0;
    const looks::Result r = looks::wear(p, w.look, &why);
    if (r != looks::Result::Done) ++failed, util::log("friend: %s: look %d of their model didn't go on: %s (%s)", name.c_str(), w.look, looks::text(r), why.c_str());
    settle();
    if (!here()) return -1;
    std::vector<Worn> on;
    if (game::leadOfModel(w.model) >= 0 && metaped::worn(p, &on, nullptr) && !headOf(on)) {  // Jason's or Lucia's: one of their looks is only clothes
        if (Donor d; donor(w.model, &d))
            for (int k : {FACE, BODY}) for (const Worn& x : directPart(k, d)) w.parts.push_back(x);
        util::log("friend: %s: the look has no face of its own: %zu pieces of %s's go on", name.c_str(), w.parts.size(), w.name.c_str());
        if (!here()) return -1;
    }
    // makeup and tattoos: from the save, and from its clothes list when they were kept in that (the list's hair comes with the clothes, below)
    for (const Worn& x : wardrobe::savedSelf(list)) if (x.item && w.style.size() < 160 && !hasItem(w.style, x.item)) w.style.push_back(x);
    int clothes = 0, pieces = 0;
    const auto dress = [&] {
        pieces = 0;
        if (!w.parts.empty()) pieces += ownPieces(p, w.parts, false);
        say("Hair, makeup and tattoos");
        if (here() && (!w.style.empty() || w.whole)) pieces += ownPieces(p, w.style, w.whole, w.parts);
        say("Dressing them");
        if (here()) clothes = wardrobe::dressFriend(p, list, name);
        return here();
    };
    if (!dress()) return -1;
    metaped::worn(p, &on, nullptr);
    const uint32_t head = headOf(on);
    say("Building it as a whole");
    bool built = !g_buildTakesHead && wardrobe::builtFriend(p, name.c_str()) > 0;
    if (!here()) return -1;
    if (built && head && metaped::worn(p, &on, nullptr) && !hasItem(on, head)) {
        g_buildTakesHead = true, built = false;
        util::log("friend: the build took %s's head %08X off: dressed once more, without a build", name.c_str(), head);
        looks::wear(p, w.look, &why);
        settle();
        if (!here() || !dress()) return -1;
    }
    failed += pieces + std::max(clothes, 0);
    int its = who == "jason" ? 0 : who == "lucia" ? 1 : -1;
    if (const int s = sexOf(w.model); s >= 0) its = s;
    if (out) {
        const json::Value set = slidersOf(shape, w, its, own);
        const json::Value* b = set.get("body");
        out->body = b && b->type == json::Value::Object ? bodyshape::friendBody(*b, own) : std::map<uint32_t, float>{};
        out->hair = friendHair(p, name, list, built);
        if (!here()) return -1;
    }
    if (!shape.s("sizes").empty()) director::giveSizes(p, shape.s("sizes"));
    metaped::worn(p, &on, nullptr);
    util::log("friend: %s dressed: look %d (%s), %zu face and body pieces, %zu of hair, makeup and tattoos, clothes %s, %d not on, %zu pieces on, %zu body sliders", name.c_str(), w.look,
              looks::text(r), w.parts.size(), w.style.size(), clothes == -2 ? "none in the save" : clothes > 0 ? util::fmt("%d missing", clothes).c_str() : "all on", failed, on.size(), out ? out->body.size() : size_t(0));
    return failed;
}
// Worker, beta 32: as an outfit goes on you: its clothes, and what else it holds (hair, makeup, tattoos); what it says nothing of stays theirs.
int outfitFriend(const Ped& p, const json::Value& saved, const std::string& who, const std::string& name, const std::string& savedList, const std::string& outfit, const std::string& called, FriendLook* out,
                 const std::function<void(const char*)>& say) {
    const auto here = [&p] { return game::exists(p) && !(p == game::me()); };
    std::vector<Worn> was, on;
    uint32_t style0 = 0, colour0 = 0, style1 = 0, colour1 = 0;
    if (!here() || !metaped::worn(p, &was, nullptr)) return -1;
    const uint32_t head = headOf(was);
    hairOn(was, &style0, &colour0);
    say("Dressing them");
    int left = wardrobe::dressFriend(p, outfit, called);
    if (!here()) return -1;
    if (wardrobe::outfitHasSelf(outfit)) {
        say("Hair, makeup and tattoos");
        const std::vector<Worn> self = wardrobe::savedSelf(outfit), face = wantOf(personOf(saved), who, name).parts;
        left = std::max(left, 0) + ownPieces(p, self, false);
        metaped::worn(p, &on, nullptr);
        for (const Worn& x : on)  // what they had that isn't in it; what's part of their face stays
            if (wardrobe::selfPiece(x.item, x.cat) && !wardrobe::naturalPiece(x.item, x.cat) && !hasItem(self, x.item) && !hasItem(face, x.item)) metaped::removeItem(p, x.item, nullptr);
    }
    if (left == -2) return -2;
    if (!here() || !metaped::worn(p, &on, nullptr)) return -1;
    hairOn(on, &style1, &colour1);
    const bool hair = style0 != style1 || colour0 != colour1;
    bool built = false;
    if (hair && !g_buildTakesHead) {  // hair is drawn in its colour once they're built with it
        say("Building it as a whole");
        built = wardrobe::builtFriend(p, name.c_str()) > 0;
        if (!here()) return -1;
        if (built && head && metaped::worn(p, &on, nullptr) && !hasItem(on, head)) {
            g_buildTakesHead = true;
            util::log("friend: the build took %s's head %08X off: dressed once more, without a build", name.c_str(), head);
            if (dressFriend(p, saved, who, name, savedList, out, say) < 0) return -1;
            return outfitFriend(p, saved, who, name, savedList, outfit, called, out, say);
        }
    }
    if (hair) out->hair = friendHair(p, name, wardrobe::outfitHasHair(outfit) ? outfit : savedList, built);
    if (!here()) return -1;
    util::log("friend: %s has \"%s\" on: %d pieces not on, hair %s", name.c_str(), called.c_str(), left, hair ? built ? "changed, built with it" : "changed" : "as it was");
    return left;
}
json::Value personShape(uint64_t model, int look) {  // look: -1 not known
    json::Value v = json::Value::object();
    v.set("mp", json::Value::boolean(true));
    v.set("who", json::Value::string(sexOf(model) == 0 ? "jason" : "lucia"));
    v.set("look_of", json::Value::string(modelText(model)));
    v.set("look", json::Value::number(std::max(0, look)));
    v.set("look_known", json::Value::boolean(look >= 0));
    v.set("look_name", json::Value::string(personLabel(models::find(models::PEDS, model) ? models::find(models::PEDS, model)->name : "")));
    return v;
}
bool listedPerson(uint64_t model, std::string* who, std::string* shape) {
    if (!wearlook::grownBody(model)) return false;
    const json::Value v = personShape(model, 0);
    *who = v.s("who"), *shape = json::write(v, false);
    return true;
}
// Their clothes as a save has them, every piece by its key. Nothing on: "". Worker.
std::string clothesList(const Ped& p) {
    std::string clothes;
    for (Worn x : wardrobe::clothesOf(p)) {
        metaped::PieceKey k;
        if (!keyed(x) && metaped::pieceKey(p, x.item, &k, nullptr)) x.key = k, x.keyAt = 0;
        clothes += util::fmt(",=%08X:%08X", x.item, x.cat) + (keyed(x) ? util::fmt(":%016llX:%08X:%d", (unsigned long long)x.key.lo, x.key.hi, x.key.gender) : std::string());
    }
    return clothes.empty() ? clothes : "only:clothes" + clothes;
}
// Worker, beta 30: somebody in the street, read as they are, so they can come back as the same person: which of their model's looks
// they're in, their face and body pieces when it's none of those, their hair, makeup and tattoos, and every piece of clothing by its key.
// Nothing is changed on them.
bool readPerson(const Ped& p, std::string* who, std::string* list, std::string* shape) {
    const uint64_t model = game::modelOf(p);
    Donor live;
    std::vector<Worn> style;
    if (!model || !wearlook::grownBody(model) || !liveDonor(p, &live, &style)) return false;
    const std::string clothes = clothesList(p);
    const int look = lookOfLive(-1, p, model, live, FACE);
    if (look < 0 && directPart(FACE, live).empty()) return false;
    json::Value v = personShape(model, look);
    partsText("parts", look < 0 ? live.pieces : std::vector<Worn>{}, &v);
    partsText("style", style, &v);
    v.set("whole", json::Value::boolean(true));
    *who = v.s("who"), *list = clothes.empty() ? "only:clothes" : clothes, *shape = json::write(v, false);
    return true;
}
