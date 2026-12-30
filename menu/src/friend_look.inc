// Outfit & Body Manager 2.0.0 beta 29 - a saved character on a friend (friend.cpp), part of faces.cpp.
//
// The friend is a ped of that person's own model, so their look goes on it the way it goes on people in a Director scene, and what the
// save has over it the way it goes on you: the same reading of the save (wantOf) and the same calls for each piece. Nothing here knows
// or changes who you are: no Undo step, no swap, no look that's kept.
//
// Beta 30 (Hanna, 30 Dec: "charlottes hair was brown idk if that was right"; her log): it wasn't. The clothes list names a hairstyle and a
// colour of the Wardrobe's first and has the ones that were really on after them; on you both kinds go on in that order, and then you're
// built as a whole, which is when the game chooses the colour hair is drawn in. A friend only got the first kind and was never built. Now
// it's the same steps in the same order as on you, and the log says what hair they ended up with and what the game draws it in.
uint64_t friendModel(const json::Value& saved) {
    const json::Value* const ped = saved.get("ped");
    const uint64_t m = bodyOfShape(ped && ped->type == json::Value::Object ? *ped : saved);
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
    const json::Value* const ped = saved.get("ped");
    const json::Value shape = ped && ped->type == json::Value::Object ? *ped : saved;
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
    std::vector<Worn> on;
    metaped::worn(p, &on, nullptr);
    const uint32_t head = headOf(on);
    say("Building it as a whole");
    static bool takesHead = false;  // the build left somebody without their own face: not built again this session
    bool built = !takesHead && wardrobe::builtFriend(p, name.c_str()) > 0;
    if (!here()) return -1;
    if (built && head && metaped::worn(p, &on, nullptr) && !hasItem(on, head)) {
        takesHead = true, built = false;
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
// Worker, beta 30: somebody in the street, read as they are, so they can come back as the same person: which of their model's looks
// they're in, their face and body pieces when it's none of those, their hair, makeup and tattoos, and every piece of clothing by its key.
// Nothing is changed on them.
bool readPerson(const Ped& p, std::string* who, std::string* list, std::string* shape) {
    const uint64_t model = game::modelOf(p);
    Donor live;
    std::vector<Worn> style;
    if (!model || !wearlook::grownBody(model) || !liveDonor(p, &live, &style)) return false;
    std::string clothes = "only:clothes";
    for (Worn x : wardrobe::clothesOf(p)) {
        metaped::PieceKey k;
        if (!keyed(x) && metaped::pieceKey(p, x.item, &k, nullptr)) x.key = k, x.keyAt = 0;
        clothes += util::fmt(",=%08X:%08X", x.item, x.cat) + (keyed(x) ? util::fmt(":%016llX:%08X:%d", (unsigned long long)x.key.lo, x.key.hi, x.key.gender) : std::string());
    }
    const int look = lookOfLive(-1, p, model, live, FACE);
    if (look < 0 && directPart(FACE, live).empty()) return false;
    json::Value v = json::Value::object();
    v.set("mp", json::Value::boolean(true));
    v.set("who", json::Value::string(sexOf(model) == 0 ? "jason" : "lucia"));
    v.set("look_of", json::Value::string(modelText(model)));
    v.set("look", json::Value::number(std::max(0, look)));
    v.set("look_known", json::Value::boolean(look >= 0));
    v.set("look_name", json::Value::string(personLabel(models::find(models::PEDS, model) ? models::find(models::PEDS, model)->name : "")));
    partsText("parts", look < 0 ? live.pieces : std::vector<Worn>{}, &v);
    partsText("style", style, &v);
    v.set("whole", json::Value::boolean(true));
    *who = v.s("who"), *list = clothes, *shape = json::write(v, false);
    return true;
}
