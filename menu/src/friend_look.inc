// Outfit & Body Manager 2.0.0 beta 29 - a saved character on a friend (friend.cpp), part of faces.cpp.
//
// The friend is a ped of that person's own model, so their look goes on it the way it goes on people in a Director scene, and what the
// save has over it the way it goes on you: the same reading of the save (wantOf) and the same calls for each piece. Nothing here knows
// or changes who you are: no Undo step, no swap, no look that's kept.
uint64_t friendModel(const json::Value& saved) {
    const json::Value* const ped = saved.get("ped");
    const uint64_t m = bodyOfShape(ped && ped->type == json::Value::Object ? *ped : saved);
    return m && wearlook::grownBody(m) ? m : 0;
}
// Worker. How many pieces didn't go on; -1 they're gone. body: the save's body sliders as values for them (bodyshape::holdFriendBody).
int dressFriend(const Ped& p, const json::Value& saved, const std::string& who, const std::string& name, const std::string& list, std::map<uint32_t, float>* body,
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
    if (!w.parts.empty()) failed += ownPieces(p, w.parts, false);
    say("Dressing them");
    const int clothes = wardrobe::dressPed(p, list);
    if (!here()) return -1;
    if (clothes > 0) failed += clothes;
    // hair, makeup and tattoos last: from the save, and from its clothes list when they were kept in that
    for (const std::vector<Worn>& more : {wardrobe::savedHair(list), wardrobe::savedSelf(list)})
        for (const Worn& x : more) if (x.item && w.style.size() < 160 && !hasItem(w.style, x.item)) w.style.push_back(x);
    say("Hair, makeup and tattoos");
    if (!w.style.empty() || w.whole) failed += ownPieces(p, w.style, w.whole, w.parts);
    if (!here()) return -1;
    int its = who == "jason" ? 0 : who == "lucia" ? 1 : -1;
    if (const int s = sexOf(w.model); s >= 0) its = s;
    if (body) {
        const json::Value set = slidersOf(shape, w, its, own);
        const json::Value* b = set.get("body");
        *body = b && b->type == json::Value::Object ? bodyshape::friendBody(*b, own) : std::map<uint32_t, float>{};
    }
    if (!shape.s("sizes").empty()) director::giveSizes(p, shape.s("sizes"));
    std::vector<Worn> on;
    metaped::worn(p, &on, nullptr);
    util::log("friend: %s dressed: look %d (%s), %zu face and body pieces, %zu of hair, makeup and tattoos, clothes %s, %d not on, %zu pieces on, %zu body sliders", name.c_str(), w.look,
              looks::text(r), w.parts.size(), w.style.size(), clothes == -2 ? "none in the save" : clothes > 0 ? util::fmt("%d missing", clothes).c_str() : "all on", failed, on.size(), body ? body->size() : size_t(0));
    return failed;
}
