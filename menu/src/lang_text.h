// SolaceVI 2.0.0 - a language file, read and looked up (lang.cpp, and app/lang.py does the same: tests/languages/cases.json holds both
// to it). Nothing of Windows, the game or the menu in here.
//
// The files are .po files, the usual kind for translations: "msgid" is the English, "msgstr" what's shown. An English text with
// %s or %d in it stands for every text of that shape ("Saved %s"); what stood there is put into the translation at the same mark,
// or at %1$s, %2$s when the order is another. msgid_plural has the English for more than one, msgstr[0], [1]... the language's forms.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace langtext {
struct Piece { char kind = 0; int which = 0; std::string words; };  // kind 0: words; s, d, f, x: a mark (which: its number, from 0)

// "%d of %s" -> its pieces. false: a mark that isn't one of ours.
inline bool cut(const std::string& s, std::vector<Piece>* out) {
    out->clear();
    std::string words;
    int n = 0;
    auto flush = [&] { if (!words.empty()) out->push_back({0, 0, words}), words.clear(); };
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%') { words += s[i]; continue; }
        if (i + 1 < s.size() && s[i + 1] == '%') { words += '%', ++i; continue; }
        size_t j = i + 1, d = j;
        int which = -1;
        while (d < s.size() && std::isdigit(static_cast<unsigned char>(s[d]))) ++d;
        if (d > j && d < s.size() && s[d] == '$') which = std::atoi(s.substr(j, d - j).c_str()) - 1, j = d + 1;
        while (j < s.size() && std::strchr("-+ #0", s[j])) ++j;
        while (j < s.size() && (std::isdigit(static_cast<unsigned char>(s[j])) || s[j] == '.')) ++j;
        while (j < s.size() && std::strchr("lzh", s[j])) ++j;
        const char c = j < s.size() ? s[j] : 0;
        const char kind = c == 's' || c == 'c' ? 's' : c && std::strchr("diu", c) ? 'd' : c && std::strchr("fg", c) ? 'f' : c && std::strchr("xX", c) ? 'x' : 0;
        if (!kind) return false;
        flush();
        out->push_back({kind, which >= 0 ? which : n, ""});
        ++n, i = j;
    }
    flush();
    return true;
}

// Whether a translation's marks can be filled from the English one's. A %s stuck to a word ("%d piece%s") is the English plural's s:
// it may be left out. Everything else has to be there, once.
inline bool fits(const std::string& english, const std::string& other, std::string* why = nullptr) {
    std::vector<Piece> a, b;
    auto no = [&](const char* w) { if (why) *why = w; return false; };
    if (!cut(english, &a)) return no("the English has a mark that can't be used");
    if (!cut(other, &b)) return no("a % that is no mark (a plain one is written %%)");
    std::vector<char> kinds, used;
    std::vector<bool> glued;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].kind) kinds.push_back(a[i].kind), glued.push_back(a[i].kind == 's' && i && !a[i - 1].kind && std::isalpha(static_cast<unsigned char>(a[i - 1].words.back())));
    used.assign(kinds.size(), 0);
    for (const Piece& p : b) {
        if (!p.kind) continue;
        if (p.which < 0 || p.which >= int(kinds.size())) return no("a mark too many");
        if (p.kind != kinds[size_t(p.which)]) return no("the marks aren't the English one's, in its order (use %1$s, %2$s for another order)");
        if (used[size_t(p.which)]++) return no("the same mark twice");
    }
    for (size_t i = 0; i < kinds.size(); ++i) if (!used[i] && !glued[i]) return no("a mark is missing");
    return true;
}

// ---- Which form a number takes ("nplurals=3; plural=(n%10==1 ? 0 : ...)", the line every .po file has) ------------------------------
class Plural {
public:
    bool set(const std::string& line) {
        const size_t a = line.find("nplurals="), b = line.find("plural=", a == std::string::npos ? 0 : a + 9);
        if (a == std::string::npos || b == std::string::npos) return false;
        forms = std::atoi(line.c_str() + a + 9);
        rule = line.substr(b + 7);
        while (!rule.empty() && (rule.back() == ';' || rule.back() == ' ' || rule.back() == '\n')) rule.pop_back();
        bool ok = forms > 0 && forms <= 6;
        for (long n = 0; n < 200 && ok; ++n) { const long f = value(n, &ok); ok = ok && f >= 0 && f < forms; }
        return ok;
    }
    int of(long n) const { bool ok = true; const long f = value(n < 0 ? -n : n, &ok); return ok && f >= 0 && f < forms ? int(f) : 0; }
    int forms = 2;

private:
    std::string rule = "n != 1";
    struct At { const char* p; long n; bool ok; };
    static void skip(At& a) { while (*a.p == ' ') ++a.p; }
    static bool take(At& a, const char* op) {
        skip(a);
        const size_t k = std::strlen(op);
        if (std::strncmp(a.p, op, k) != 0) return false;
        a.p += k;
        return true;
    }
    static long one(At& a) {
        skip(a);
        if (take(a, "(")) { const long v = choice(a); if (!take(a, ")")) a.ok = false; return v; }
        if (take(a, "!")) return !one(a);
        if (*a.p == 'n') return ++a.p, a.n;
        if (!std::isdigit(static_cast<unsigned char>(*a.p))) return a.ok = false, 0;
        char* e = nullptr;
        const long v = std::strtol(a.p, &e, 10);
        a.p = e;
        return v;
    }
    static long mod(At& a) {
        long v = one(a);
        while (a.ok && take(a, "%")) { const long d = one(a); if (!d) return a.ok = false, 0; v %= d; }
        return v;
    }
    static long compare(At& a) {
        const long v = mod(a);
        if (take(a, "==")) return v == mod(a);
        if (take(a, "!=")) return v != mod(a);
        if (take(a, "<=")) return v <= mod(a);
        if (take(a, ">=")) return v >= mod(a);
        if (take(a, "<")) return v < mod(a);
        if (take(a, ">")) return v > mod(a);
        return v;
    }
    static long both(At& a) { long v = compare(a); while (a.ok && take(a, "&&")) { const long w = compare(a); v = v && w; } return v; }
    static long either(At& a) { long v = both(a); while (a.ok && take(a, "||")) { const long w = both(a); v = v || w; } return v; }
    static long choice(At& a) {
        const long v = either(a);
        if (!take(a, "?")) return v;
        const long x = choice(a);
        if (!take(a, ":")) return a.ok = false, 0;
        const long y = choice(a);
        return v ? x : y;
    }
    long value(long n, bool* ok) const {
        At a{rule.c_str(), n, true};
        const long v = choice(a);
        skip(a);
        *ok = a.ok && !*a.p;
        return v;
    }
};

// ---- A file ---------------------------------------------------------------------------------------------------------------------
struct Line { std::string english, many; std::vector<std::string> to; int at = 0; };  // many: the English for more than one; at: its line number
struct File {
    std::vector<Line> lines;
    std::vector<std::pair<int, std::string>> wrong;  // line numbers, and what's wrong there
    std::string head(const char* key) const {        // "Language: de" in the first entry
        for (const Line& l : lines) {
            if (!l.english.empty() || l.to.empty()) continue;
            const std::string k = std::string(key) + ":";
            for (size_t at = 0; at < l.to[0].size();) {
                size_t e = l.to[0].find('\n', at);
                if (e == std::string::npos) e = l.to[0].size();
                if (l.to[0].compare(at, k.size(), k) == 0) {
                    std::string v = l.to[0].substr(at + k.size(), e - at - k.size());
                    while (!v.empty() && v[0] == ' ') v.erase(0, 1);
                    while (!v.empty() && (v.back() == ' ' || v.back() == '\r')) v.pop_back();
                    return v;
                }
                at = e + 1;
            }
        }
        return "";
    }
};
inline File read(const std::string& text, bool headOnly = false) {
    File f;
    Line cur;
    std::string* into = nullptr;
    bool open = false;
    int no = 0;
    auto end = [&] { if (open) f.lines.push_back(cur); cur = Line(), open = false, into = nullptr; };
    for (size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0; at < text.size();) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        std::string l = text.substr(at, e - at);
        at = e + 1, ++no;
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.pop_back();
        while (!l.empty() && (l[0] == ' ' || l[0] == '\t')) l.erase(0, 1);
        if (l.empty() || l[0] == '#') continue;
        size_t q = l.find('"');
        const std::string word = l.substr(0, q == std::string::npos ? l.size() : q);
        if (word.compare(0, 5, "msgid") == 0 && word.compare(0, 12, "msgid_plural") != 0) {
            end();
            if (headOnly && !f.lines.empty()) return f;
            open = true, cur.at = no, into = &cur.english;
        } else if (word.compare(0, 12, "msgid_plural") == 0 && open) into = &cur.many;
        else if (word.compare(0, 6, "msgstr") == 0 && open) {
            size_t k = word.size() > 7 && word[6] == '[' ? size_t(std::atoi(word.c_str() + 7)) : 0;
            if (k > 5) k = 5;
            if (cur.to.size() <= k) cur.to.resize(k + 1);
            into = &cur.to[k];
        } else if (!word.empty() || !into) {
            f.wrong.push_back({no, "not a line of a language file"});
            continue;
        }
        if (q == std::string::npos || l.size() < q + 2 || l.back() != '"') { f.wrong.push_back({no, "the text has to stand between two \""}); continue; }
        for (++q; q + 1 < l.size(); ++q) {
            if (l[q] == '\\' && q + 2 < l.size()) ++q, *into += l[q] == 'n' ? '\n' : l[q] == 't' ? '\t' : l[q];
            else if (l[q] == '"') { f.wrong.push_back({no, "a \" inside the text is written \\\""}); break; }
            else *into += l[q];
        }
    }
    end();
    return f;
}

// ---- Looking a text up -----------------------------------------------------------------------------------------------------------
class Book {
public:
    std::function<bool(const std::string&)> own;  // a name the player gave: never translated inside a sentence
    void clear() { exact.clear(), byStart.clear(), any.clear(), shapes.clear(), count = 0; }
    bool empty() const { return count == 0; }
    size_t size() const { return count; }
    // Later files win over earlier ones, line by line. Lines left empty or that don't fit the English stay English.
    void add(const File& f, std::vector<std::pair<int, std::string>>* bad = nullptr) {
        const std::string rule = f.head("Plural-Forms");
        if (!rule.empty() && !plural.set(rule) && bad) bad->push_back({0, "the Plural-Forms line can't be read"});
        for (const Line& l : f.lines) {
            if (l.english.empty() || l.to.empty() || std::any_of(l.to.begin(), l.to.end(), [](const std::string& t) { return t.empty(); })) continue;
            std::string why;
            bool ok = l.many.empty() ? l.to.size() == 1 : int(l.to.size()) == plural.forms;
            if (!ok) why = "not as many forms as the language has";
            for (const std::string& t : l.to) ok = ok && fits(l.many.empty() ? l.english : l.many, t, &why);
            if (!ok) { if (bad) bad->push_back({l.at, why}); continue; }
            put(l.english, l.to), ++count;
            if (!l.many.empty()) put(l.many, l.to);
        }
    }
    // The text as shown; *known: found as a whole.
    std::string find(const std::string& s, bool* known = nullptr) const { return look(s, known); }

private:
    struct Shape { std::vector<Piece> in; std::vector<std::vector<Piece>> out; size_t weight = 0; };
    std::unordered_map<std::string, std::string> exact;
    std::unordered_map<std::string, size_t> shapeOf;
    std::unordered_map<std::string, std::vector<size_t>> byStart;  // by the first three letters of the words it starts with
    std::vector<size_t> any;                                       // ... those that start with a mark, or shorter words
    std::vector<Shape> shapes;
    Plural plural;
    size_t count = 0;

    static std::string plain(const std::vector<Piece>& p) { std::string s; for (const Piece& x : p) s += x.words; return s; }
    void put(const std::string& english, const std::vector<std::string>& to) {
        Shape sh;
        cut(english, &sh.in);
        for (const std::string& t : to) sh.out.emplace_back(), cut(t, &sh.out.back());
        if (std::none_of(sh.in.begin(), sh.in.end(), [](const Piece& p) { return p.kind != 0; })) { exact[plain(sh.in)] = plain(sh.out[0]); return; }
        for (const Piece& p : sh.in) sh.weight += p.words.size();
        if (!sh.weight) return;  // only marks: every text has that shape
        const auto had = shapeOf.find(english);
        if (had != shapeOf.end() && had->second < shapes.size()) { shapes[had->second] = std::move(sh); return; }
        shapeOf[english] = shapes.size();
        if (!sh.in[0].kind && sh.in[0].words.size() >= 3) byStart[sh.in[0].words.substr(0, 3)].push_back(shapes.size());
        else any.push_back(shapes.size());
        shapes.push_back(std::move(sh));
    }
    static size_t numberAt(const std::string& s, size_t at, char kind) {  // how long the number there is
        size_t i = at;
        while (i < s.size() && s[i] == ' ' && i - at < 4) ++i;
        if (kind != 'x' && i < s.size() && (s[i] == '-' || s[i] == '+')) ++i;
        const size_t from = i;
        while (i < s.size() && (kind == 'x' ? std::isxdigit(static_cast<unsigned char>(s[i])) != 0 : std::isdigit(static_cast<unsigned char>(s[i])) || (kind == 'f' && s[i] == '.'))) ++i;
        return i == from ? 0 : i - at;
    }
    static bool match(const std::vector<Piece>& p, size_t k, const std::string& s, size_t at, std::vector<std::string>* got) {
        if (k == p.size()) return at == s.size();
        const Piece& x = p[k];
        if (!x.kind) return s.compare(at, x.words.size(), x.words) == 0 && match(p, k + 1, s, at + x.words.size(), got);
        const size_t slot = got->size();
        if (x.kind != 's') {
            const size_t n = numberAt(s, at, x.kind);
            if (!n) return false;
            got->push_back(s.substr(at, n));
            if (match(p, k + 1, s, at + n, got)) return true;
            return got->resize(slot), false;
        }
        for (size_t e = at; e <= s.size(); ++e) {  // as short as it goes
            if (k + 1 < p.size() && !p[k + 1].kind) {
                e = s.find(p[k + 1].words, e);
                if (e == std::string::npos) return false;
            } else if (k + 1 == p.size()) e = s.size();
            if (s.find(". ", at) < e) return false;  // that's another sentence, to be looked up by itself
            got->push_back(s.substr(at, e - at));
            if (match(p, k + 1, s, e, got)) return true;
            got->resize(slot);
        }
        return false;
    }
    const Shape* shape(const std::string& s, std::vector<std::string>* got) const {
        const Shape* best = nullptr;
        auto tryAll = [&](const std::vector<size_t>& v) {
            for (const size_t i : v) {
                const Shape& sh = shapes[i];
                if (sh.weight > s.size() || (best && sh.weight <= best->weight)) continue;
                std::vector<std::string> g;
                if (match(sh.in, 0, s, 0, &g)) best = &sh, *got = std::move(g);
            }
        };
        if (s.size() >= 3) { const auto it = byStart.find(s.substr(0, 3)); if (it != byStart.end()) tryAll(it->second); }
        tryAll(any);
        return best;
    }
    static bool letters(const std::string& s) { return std::any_of(s.begin(), s.end(), [](char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }); }
    std::string look(const std::string& s, bool* known) const {
        if (known) *known = true;
        if (count == 0 || !letters(s)) return s;
        const auto it = exact.find(s);
        if (it != exact.end()) return it->second;
        std::vector<std::string> got;
        if (const Shape* sh = shape(s, &got)) {
            size_t form = 0, n = 0;
            if (sh->out.size() > 1)
                for (const Piece& p : sh->in) {
                    if (p.kind == 'd') { form = std::min(sh->out.size() - 1, size_t(plural.of(std::atol(got[n].c_str())))); break; }
                    n += p.kind != 0;
                }
            std::string out;
            for (const Piece& p : sh->out[form]) out += !p.kind ? p.words : p.kind == 's' ? inside(got[size_t(p.which)]) : got[size_t(p.which)];
            return out;
        }
        if (known) *known = false;
        // Not there as a whole: as many of its first sentences as are there together, then line by line, sentence by sentence, then what
        // stands before and after a colon, then a list, then without the mark at its end
        const bool marked = s.size() > 1 && std::strchr(".!?:", s.back());
        if (const auto bare = marked ? exact.find(s.substr(0, s.size() - 1)) : exact.end(); bare != exact.end()) return bare->second + s.back();
        for (size_t at = s.rfind(' '); at != std::string::npos && at > 1; at = s.rfind(' ', at - 1)) {
            const auto first = std::strchr(".!?", s[at - 1]) ? exact.find(s.substr(0, at)) : exact.end();
            if (first != exact.end()) return first->second + " " + inside(s.substr(at + 1));
        }
        if (const size_t at = s.rfind(" ("); at != std::string::npos && at && s.back() == ')' && std::islower(static_cast<unsigned char>(s[at + 2]))) {
            const std::string aside = s.substr(at + 2, s.size() - at - 3), said = inside(aside);  // a reason after a name; "(Black)" is the name's own
            if (said != aside) return inside(s.substr(0, at)) + " (" + said + ")";
        }
        for (const char* sep : {"\n", ". ", "! ", "? ", ": ", ", "}) {
            const size_t k = std::strlen(sep), at = s.find(sep);
            if (at == std::string::npos || at + k >= s.size()) continue;
            const bool ends = std::strchr(".!?", sep[0]) != nullptr;  // the mark is the sentence's own
            return inside(s.substr(0, at + (ends ? 1 : 0))) + (ends ? " " : sep) + inside(s.substr(at + k));
        }
        if (marked) return inside(s.substr(0, s.size() - 1)) + s.back();
        return s;
    }
    std::string inside(const std::string& s) const { return own && own(s) ? s : look(s, nullptr); }
};
}  // namespace langtext
