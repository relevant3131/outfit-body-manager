// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: the clothes no shop has, read from the player's own copy of the game.
//
// Credits: the kit files' reader and the zlib unpacking are from the engine this menu is built on (MIT licence, see
// menu/engine/LICENSE), its pull request #446 by D-E-N-U. How an RPF9 archive is built (header, table of contents, ciphers, chunks) is
// from vicerpf's docs/FORMAT.md and core/src/rpf.rs by Ethan Aldrich (https://github.com/0x000NULL/vicerpf, MIT; THIRD-PARTY.txt).
// Carried here with one change: the definitions are looked for in every kit file, not in the ones a list names.
//
// No key is in here: the game's own AES functions do the work, with the keys in the running game. Game build 1.0.2.1 only.
#include "studio_kits.h"

#include "obm_engine.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <thread>
#include <unordered_map>

#if defined(_WIN32) && defined(_MSC_VER)
#include <psapi.h>
#endif

namespace kitread {
namespace {
[[noreturn]] void fail(const char* text) { throw std::runtime_error(text); }
template <typename T> T get(const Bytes& b, uint64_t at) {
    if (at > b.size() || b.size() - at < sizeof(T)) fail("a table points outside its file");
    T v;
    memcpy(&v, b.data() + at, sizeof v);
    return v;
}
void put(Bytes& b, size_t at, uint64_t v) {
    if (at > b.size() || b.size() - at < 8) fail("a value outside its object");
    memcpy(b.data() + at, &v, 8);
}
constexpr uint64_t up(uint64_t v, uint64_t to) { return (v + to - 1) / to * to; }

// zlib inflate (RFC 1950 / 1951). Stops once `cap` bytes are out (the chunk's unpacked size, like reading a zlib
// stream through take(vlen)); a stream that ends before that is an error.
struct BitIn {
    const uint8_t* p;
    size_t n, pos = 0;
    uint64_t buf = 0;
    unsigned cnt = 0;
    void refill() {
        while (cnt <= 56 && pos < n) {
            buf |= (uint64_t)p[pos++] << cnt;
            cnt += 8;
        }
    }
    bool get(unsigned k, uint32_t* v) {  // k <= 32
        if (cnt < k) refill();
        if (cnt < k) return false;
        *v = (uint32_t)(buf & ((k == 32) ? 0xFFFFFFFFull : ((1ull << k) - 1)));
        buf = k == 64 ? 0 : buf >> k;
        cnt -= k;
        return true;
    }
};

const unsigned kFastBits = 10;
struct Huff {
    uint16_t count[16];
    uint16_t sym[288];
    uint16_t fast[1 << kFastBits];  // (len << 9) | symbol, 0 = longer code or none
};

// Canonical Huffman code from code lengths. Over-subscribed sets are errors; incomplete ones decode until an unused
// code turns up (an error then).
bool huffBuild(Huff* h, const uint8_t* len, unsigned num) {
    std::memset(h->count, 0, sizeof h->count);
    for (unsigned s = 0; s < num; s++) h->count[len[s]]++;
    int left = 1;
    for (unsigned l = 1; l < 16; l++) {
        left <<= 1;
        left -= h->count[l];
        if (left < 0) return false;
    }
    uint16_t offs[16];
    offs[1] = 0;
    for (unsigned l = 1; l < 15; l++) offs[l + 1] = (uint16_t)(offs[l] + h->count[l]);
    for (unsigned s = 0; s < num; s++)
        if (len[s]) h->sym[offs[len[s]]++] = (uint16_t)s;
    std::memset(h->fast, 0, sizeof h->fast);
    uint32_t code = 0, next[16];
    h->count[0] = 0;
    for (unsigned l = 1; l < 16; l++) {
        code = (code + h->count[l - 1]) << 1;
        next[l] = code;
    }
    for (unsigned s = 0; s < num; s++) {
        unsigned l = len[s];
        if (!l) continue;
        uint32_t c = next[l]++, r = 0;
        for (unsigned i = 0; i < l; i++) r |= ((c >> i) & 1) << (l - 1 - i);
        if (l <= kFastBits)
            for (uint32_t k = r; k < (1u << kFastBits); k += 1u << l) h->fast[k] = (uint16_t)(l << 9 | s);
    }
    return true;
}

// One symbol, or -1 (no such code / out of input).
int huffDecode(BitIn* in, const Huff* h) {
    if (in->cnt < 15) in->refill();
    uint16_t e = h->fast[in->buf & ((1u << kFastBits) - 1)];
    if (e) {
        unsigned l = e >> 9;
        if (l > in->cnt) return -1;
        in->buf >>= l;
        in->cnt -= l;
        return e & 511;
    }
    int code = 0, first = 0, index = 0;
    for (unsigned l = 1; l < 16; l++) {
        if (l > in->cnt) return -1;
        code |= (int)((in->buf >> (l - 1)) & 1);
        int c = h->count[l];
        if (code - c < first) {
            in->buf >>= l;
            in->cnt -= l;
            return h->sym[index + (code - first)];
        }
        index += c;
        first += c;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

const uint16_t kLenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                               31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t kDistBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

bool inflateZlib(const uint8_t* src, size_t n, uint8_t* out, size_t cap) {
    if (n < 2) return false;  // too short
    unsigned cmf = src[0], flg = src[1];
    if ((cmf & 15) != 8 || (cmf >> 4) > 7 || ((cmf << 8) | flg) % 31 != 0 || (flg & 0x20))
        return false;  // no zlib stream
    BitIn in{src + 2, n - 2};
    size_t o = 0;
    std::unique_ptr<Huff> litP(new Huff), distP(new Huff);
    Huff* lit = litP.get();
    Huff* dist = distP.get();
    const char* err = nullptr;
    for (;;) {
        uint32_t final_ = 0, type = 0;
        if (!in.get(1, &final_) || !in.get(2, &type)) {
            err = "zlib stream truncated";
            break;
        }
        if (type == 0) {
            in.buf >>= in.cnt & 7;
            in.cnt -= in.cnt & 7;
            uint32_t len = 0, nlen = 0;
            if (!in.get(16, &len) || !in.get(16, &nlen) || (len ^ 0xFFFF) != nlen) {
                err = "bad zlib stored block";
                break;
            }
            for (uint32_t i = 0; i < len && o < cap; i++) {
                uint32_t b;
                if (!in.get(8, &b)) {
                    err = "zlib stream truncated";
                    break;
                }
                out[o++] = (uint8_t)b;
            }
            if (err) break;
        } else if (type == 1 || type == 2) {
            uint8_t lens[320];
            unsigned nlit = 288, ndist = 30;
            if (type == 1) {
                for (unsigned i = 0; i < 144; i++) lens[i] = 8;
                for (unsigned i = 144; i < 256; i++) lens[i] = 9;
                for (unsigned i = 256; i < 280; i++) lens[i] = 7;
                for (unsigned i = 280; i < 288; i++) lens[i] = 8;
                for (unsigned i = 0; i < 30; i++) lens[288 + i] = 5;
            } else {
                uint32_t hl, hd, hc;
                if (!in.get(5, &hl) || !in.get(5, &hd) || !in.get(4, &hc)) {
                    err = "zlib stream truncated";
                    break;
                }
                nlit = hl + 257;
                ndist = hd + 1;
                if (nlit > 286 || ndist > 30) {
                    err = "bad zlib block header";
                    break;
                }
                static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                uint8_t cl[19] = {};
                for (unsigned i = 0; i < hc + 4; i++) {
                    uint32_t v;
                    if (!in.get(3, &v)) {
                        err = "zlib stream truncated";
                        break;
                    }
                    cl[order[i]] = (uint8_t)v;
                }
                if (err) break;
                if (!huffBuild(lit, cl, 19)) {
                    err = "bad zlib code lengths";
                    break;
                }
                unsigned i = 0;
                while (i < nlit + ndist) {
                    int s = huffDecode(&in, lit);
                    if (s < 0) {
                        err = "bad zlib code lengths";
                        break;
                    }
                    if (s < 16) {
                        lens[i++] = (uint8_t)s;
                        continue;
                    }
                    uint32_t rep = 0, v = 0;
                    uint8_t fill = 0;
                    if (s == 16) {
                        if (i == 0 || !in.get(2, &v)) {
                            err = "bad zlib code lengths";
                            break;
                        }
                        fill = lens[i - 1];
                        rep = 3 + v;
                    } else if (s == 17) {
                        if (!in.get(3, &v)) {
                            err = "zlib stream truncated";
                            break;
                        }
                        rep = 3 + v;
                    } else {
                        if (!in.get(7, &v)) {
                            err = "zlib stream truncated";
                            break;
                        }
                        rep = 11 + v;
                    }
                    if (i + rep > nlit + ndist) {
                        err = "bad zlib code lengths";
                        break;
                    }
                    while (rep--) lens[i++] = fill;
                }
                if (err) break;
                if (lens[256] == 0) {
                    err = "zlib block has no end code";
                    break;
                }
                std::memmove(lens + 288, lens + nlit, ndist);
            }
            if (!huffBuild(lit, lens, nlit) || !huffBuild(dist, lens + 288, ndist)) {
                err = "bad zlib Huffman code";
                break;
            }
            for (;;) {
                if (o >= cap) break;
                int s = huffDecode(&in, lit);
                if (s < 0) {
                    err = "bad zlib data";
                    break;
                }
                if (s < 256) {
                    out[o++] = (uint8_t)s;
                    continue;
                }
                if (s == 256) break;
                s -= 257;
                if (s >= 29) {
                    err = "bad zlib length code";
                    break;
                }
                uint32_t e = 0, de = 0;
                if (!in.get(kLenExtra[s], &e)) {
                    err = "zlib stream truncated";
                    break;
                }
                size_t len = kLenBase[s] + e;
                int d = huffDecode(&in, dist);
                if (d < 0 || d >= 30) {
                    err = "bad zlib distance code";
                    break;
                }
                if (!in.get(kDistExtra[d], &de)) {
                    err = "zlib stream truncated";
                    break;
                }
                size_t back = kDistBase[d] + de;
                if (back > o) {
                    err = "zlib distance before the start";
                    break;
                }
                if (len > cap - o) len = cap - o;
                const uint8_t* from = out + o - back;
                for (size_t k = 0; k < len; k++) out[o + k] = from[k];
                o += len;
            }
            if (err) break;
        } else {
            err = "bad zlib block type";
            break;
        }
        if (o >= cap) break;
        if (final_) {
            err = "zlib stream shorter than the chunk";
            break;
        }
    }
    return !err;
}

// One kit file: tables of its structures (by hash: size, members) and its blocks (which structure, bytes, where); a pointer is a block's
// number and an offset into it. A definition is copied out with everything it points at, the pointers
// as offsets into the blob.
constexpr uint32_t kDefinition = 0xF795E8BA, kDefinitionSize = 88;
// structures the game casts through a vtable: their number (from 1) goes where it belongs (studio_pieces.cpp has the tables)
constexpr uint32_t kTyped[] = {0x2513F6BA, 0x31266ED5, 0x3D780B74, 0x2BD0EE02, 0x4423F0A2, 0xA3032342, 0x4FD63332};
class Kit {
public:
    explicit Kit(const Bytes& b) : b_(b) {
        const uint64_t structs = offset(0x28), blocks = offset(0x38);
        for (int i = 0, n = get<uint16_t>(b_, 0x48); i < n; ++i) {
            const uint64_t e = structs + 32 * i;
            Struct s{get<uint32_t>(b_, e + 24), {}};
            const uint64_t members = offset(e + 16);
            for (int k = 0, m = get<uint16_t>(b_, e + 30); k < m; ++k) {
                const uint64_t q = members + 16 * k;
                s.members.push_back({get<uint32_t>(b_, q), get<uint32_t>(b_, q + 4), get<uint32_t>(b_, q + 12), get<uint8_t>(b_, q + 8)});
            }
            structs_.emplace(get<uint32_t>(b_, e), std::move(s));
        }
        for (int i = 0, n = get<uint16_t>(b_, 0x4C); i < n; ++i)
            blocks_.push_back({get<uint32_t>(b_, blocks + 16 * i), get<uint32_t>(b_, blocks + 16 * i + 4), offset(blocks + 16 * i + 8)});
    }
    void take(const std::vector<uint32_t>& wanted, std::vector<std::atomic<uint8_t>>& taken, Definitions* p) const {
        for (const Block& b : blocks_)
            for (uint64_t at = b.at; b.type == kDefinition && at + kDefinitionSize <= b.at + b.size; at += kDefinitionSize) {
                const uint32_t item = get<uint32_t>(b_, at);
                const auto w = std::lower_bound(wanted.begin(), wanted.end(), item);
                if (w == wanted.end() || *w != item || taken[size_t(w - wanted.begin())].exchange(1)) continue;
                p->items.push_back(item);  // (every file that has a piece has the same definition of it)
                p->at.push_back(copy(*p, at, kDefinitionSize));
                fix(*p, kDefinition, at, p->at.back(), 0);
            }
    }

private:
    struct Member { uint32_t name, offset, type; uint8_t kind; };
    struct Struct { uint32_t size; std::vector<Member> members; };
    struct Block { uint32_t type, size; uint64_t at; };
    uint64_t offset(uint64_t at) const { return get<uint64_t>(b_, at) - 0x50000000; }
    uint32_t copy(Definitions& p, uint64_t from, uint64_t n) const {
        if (from > b_.size() || n > b_.size() - from) fail("a kit file points outside itself");
        const size_t at = size_t(up(p.blob.size(), 16));
        p.blob.resize(at + size_t(n));
        memcpy(p.blob.data() + at, b_.data() + from, size_t(n));
        return uint32_t(at);
    }
    static uint32_t plain(uint32_t type) {  // the size of a value that's no structure
        return type == 0x4A || type == 0x14 || type == 0x15 || type == 0x21 ? 4 : type == 0x4F ? 8 : type == 0x11 ? 1 : 0;
    }
    void fix(Definitions& p, uint32_t type, uint64_t from, uint32_t to, int depth) const {
        const auto s = structs_.find(type);
        if (s == structs_.end()) return;
        if (depth > 32) fail("a kit file's objects never end");
        for (const Member& m : s->second.members) {
            if (m.name == 0x100) continue;
            const uint64_t src = from + m.offset;
            const uint32_t dst = to + m.offset;
            if (m.kind == 5) fix(p, m.type, src, dst, depth + 1);
            if (m.kind != 0x5C && m.kind != 0x71 && m.kind != 7) continue;
            const int at = m.kind == 7 ? 0 : 8;  // the pointer; its count before or after it
            const uint32_t n = m.kind == 0x5C ? get<uint32_t>(b_, src) : m.kind == 0x71 ? get<uint16_t>(b_, src + 16) : 1;
            const uint64_t pointer = get<uint64_t>(b_, src + at), block = pointer & 0xFFFFF;
            put(p.blob, dst + at, 0);
            if (!pointer || !n) continue;
            if (!block || block > blocks_.size()) fail("a kit file points outside itself");
            const Block& b = blocks_[size_t(block - 1)];
            const uint64_t there = b.at + (pointer >> 20);
            const auto what = structs_.find(b.type);
            const uint32_t value = plain(b.type), each = value ? value : what == structs_.end() ? 0 : what->second.size;
            if (!each) {
                if (m.kind == 0x5C) put(p.blob, dst, 0);
                continue;
            }
            const uint32_t own = copy(p, there, uint64_t(each) * n);
            put(p.blob, dst + at, own);
            p.pointers.push_back(dst + at);
            if (value) continue;
            const auto* t = std::find(std::begin(kTyped), std::end(kTyped), b.type);
            for (uint32_t i = 0; i < n; ++i) {
                if (t != std::end(kTyped)) {
                    put(p.blob, own + i * each, uint64_t(t - kTyped + 1));
                    p.typed.push_back(own + i * each);
                }
                fix(p, b.type, there + uint64_t(i) * each, own + i * each, depth + 1);
            }
        }
    }
    const Bytes& b_;
    std::unordered_map<uint32_t, Struct> structs_;
    std::vector<Block> blocks_;
};

}  // namespace

bool inflate(const uint8_t* from, size_t n, uint8_t* to, size_t size) { return !size || inflateZlib(from, n, to, size); }

// ---- The list ----------------------------------------------------------------------------------------------------------------
// Unpacked size (u32), then a zlib stream: "SCS1", pieces, definitions wanted, places, texts, bytes of text (u32 each); then those
// tables, each stored byte by byte: all first bytes, all second ones...
bool readList(const uint8_t* file, size_t size, List* out, std::string* why) {
    *out = List{};
    try {
        uint32_t unpacked = 0;
        if (file && size > 4) memcpy(&unpacked, file, 4);
        Bytes raw(unpacked < (16u << 20) ? unpacked : 0);
        if (raw.empty() || !inflate(file + 4, size - 4, raw.data(), raw.size()) || get<uint32_t>(raw, 0) != 0x31534353) fail("this mod's list of clothes is damaged");
        uint64_t at = 24;
        const auto table = [&](uint64_t n, size_t each, void* to) {
            if (n > raw.size() || at + n * each > raw.size()) fail("this mod's list of clothes is damaged");
            for (size_t k = 0; k < each; ++k)
                for (uint64_t i = 0; i < n; ++i) static_cast<uint8_t*>(to)[i * each + k] = raw[size_t(at++)];
        };
        static_assert(sizeof(Piece) == 28 && sizeof(Place) == 12, "as the list has them");
        const uint32_t texts = get<uint32_t>(raw, 16), bytes = get<uint32_t>(raw, 20);
        if (std::max({get<uint32_t>(raw, 4), get<uint32_t>(raw, 8), get<uint32_t>(raw, 12), texts, bytes}) > raw.size()) fail("this mod's list of clothes is damaged");
        out->pieces.resize(get<uint32_t>(raw, 4)), table(out->pieces.size(), sizeof(Piece), out->pieces.data());
        out->wanted.resize(get<uint32_t>(raw, 8)), table(out->wanted.size(), 4, out->wanted.data());
        out->places.resize(get<uint32_t>(raw, 12)), table(out->places.size(), sizeof(Place), out->places.data());
        std::vector<uint32_t> index(size_t(texts) * 2);
        table(texts, 8, index.data());
        out->blob.resize(bytes), table(1, bytes, out->blob.data());
        if (out->blob.empty() || out->blob.back()) fail("this mod's list of clothes is damaged");
        for (uint32_t i = 0; i < texts; ++i) {
            if (index[2 * i + 1] >= bytes || (i && index[2 * i] <= index[2 * i - 2])) fail("this mod's list of clothes is damaged");
            out->texts.push_back({index[2 * i], out->blob.data() + index[2 * i + 1]});
        }
        if (!std::is_sorted(out->wanted.begin(), out->wanted.end())) fail("this mod's list of clothes is damaged");
        return true;
    } catch (const std::exception& e) {
        *why = e.what();
        return false;
    }
}

// ---- The definitions ------------------------------------------------------------------------------------------------------------
void takeFrom(const Bytes& file, const std::vector<uint32_t>& wanted, std::vector<std::atomic<uint8_t>>& taken, Definitions* out) { Kit(file).take(wanted, taken, out); }
void append(Definitions* all, Definitions&& one) {
    const uint32_t base = uint32_t(up(all->blob.size(), 16));
    all->blob.resize(base);
    for (const uint32_t at : one.pointers) put(one.blob, at, get<uint64_t>(one.blob, at) + base), all->pointers.push_back(base + at);
    for (const uint32_t at : one.typed) all->typed.push_back(base + at);
    all->items.insert(all->items.end(), one.items.begin(), one.items.end());
    for (const uint32_t at : one.at) all->at.push_back(base + at);
    all->blob.insert(all->blob.end(), one.blob.begin(), one.blob.end());
    all->files += one.files, all->bad += one.bad;
    one = {};
}
void sortUp(Definitions* all) {
    std::vector<std::pair<uint32_t, uint32_t>> v;
    for (size_t i = 0; i < all->items.size(); ++i) v.push_back({all->items[i], all->at[i]});
    std::sort(v.begin(), v.end());
    for (size_t i = 0; i < v.size(); ++i) all->items[i] = v[i].first, all->at[i] = v[i].second;
}

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
// Game build 1.0.2.1 (studio_pieces.cpp checks it).
constexpr uintptr_t kDecrypt = 0x5642C50, kEncrypt = 0x56437C0;  // one AES-256 block: (from, to, round keys)
constexpr uintptr_t kKeys = 0x66E5900;                           // {u64 id << 32 | kind << 24, key, u64 length}
constexpr int kKeyCount = 24;
constexpr uintptr_t kTocIv = 0x62FD470;
constexpr uint32_t kTocKey = 0x10000001, kForDecrypt = 0x4E3B9B8E, kForEncrypt = 0x2718CE5D;
constexpr uint64_t kKitArchive = 0xF06B207FE115DD02;  // in packs.rpf: the ped kit files

using BlockFn = void (*)(const uint8_t*, uint8_t*, const uint8_t*);
constexpr uint8_t kBlockStart[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10};  // how both functions begin

const uint8_t* roundKeys(uintptr_t image, uint32_t id, uint32_t use) {
    for (int i = 0; i < kKeyCount; ++i) {
        uint64_t k[3];
        memcpy(k, reinterpret_cast<const void*>(image + kKeys + 24 * i), sizeof k);
        if (k[0] != (uint64_t(id) << 32 | 2u << 24) || k[2] != 4340) continue;
        const auto* key = reinterpret_cast<const uint8_t*>(k[1]);
        uint32_t magic;
        memcpy(&magic, key, 4);
        if (magic == use) return key + 4;
    }
    fail("the game doesn't have the archive's key");
}
void cbc(uintptr_t image, uint32_t key, const uint8_t* iv, Bytes& b, uint64_t from, uint64_t to) {
    if (from > to || to > b.size() || (to - from) % 16) fail("the archive's table of contents isn't as expected");
    const uint8_t* keys = roundKeys(image, key, kForDecrypt);
    uint8_t last[16], in[16], out[16];
    memcpy(last, iv, 16);
    for (uint64_t at = from; at < to; at += 16) {
        memcpy(in, &b[at], 16);
        reinterpret_cast<BlockFn>(image + kDecrypt)(in, out, keys);
        for (int i = 0; i < 16; ++i) b[at + i] = uint8_t(out[i] ^ last[i]);
        memcpy(last, in, 16);
    }
}
struct Cipher { uint32_t key = 0; uint8_t iv[16]; uint64_t head, on, off, tail; };
void ctr(uintptr_t image, const Cipher& c, uint8_t* d, uint64_t n) {
    const uint8_t* keys = roundKeys(image, c.key, kForEncrypt);
    const auto span = [&](uint64_t from, uint64_t to) {
        uint8_t count[16], mask[16];
        for (uint64_t at = from; at < to;) {
            uint64_t add = at / 16;  // the first value, a big-endian number, and the block's
            memcpy(count, c.iv, 16);
            for (int i = 15; i >= 0 && add; --i) {
                add += count[i];
                count[i] = uint8_t(add);
                add >>= 8;
            }
            reinterpret_cast<BlockFn>(image + kEncrypt)(count, mask, keys);
            for (const uint64_t end = std::min(to, (at / 16 + 1) * 16); at < end; ++at) d[at] ^= mask[at % 16];
        }
    };
    const uint64_t head = std::min(c.head, n), end = std::max(n > c.tail ? n - c.tail : 0, head);
    span(0, head);
    for (uint64_t at = head; c.on && at < end; at += c.on + c.off) span(at, std::min(at + c.on, end));
    span(end, n);
}

struct File {
    HANDLE h = INVALID_HANDLE_VALUE;
    ~File() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    Bytes read(uint64_t at, uint64_t n) const {
        if (n > (256u << 20)) fail("an entry of the archive is too large");
        Bytes b(static_cast<size_t>(n));
        OVERLAPPED o{};
        o.Offset = DWORD(at);
        o.OffsetHigh = DWORD(at >> 32);
        DWORD got = 0;
        if (!ReadFile(h, b.data(), DWORD(n), &got, &o) || got != n) fail("the archive couldn't be read");
        return b;
    }
};
class Archive {
public:
    Archive(const File& file, uint64_t base, uintptr_t image) : file_(file), base_(base), image_(image) {
        toc_ = file.read(base, 0x40);
        if (memcmp(toc_.data(), "9FPR", 4) || get<uint16_t>(toc_, 0x18) != 0x7A00) fail("not an archive of this game version");
        toc_ = file.read(base, get<uint32_t>(toc_, 4));
        const uint64_t dirs = get<uint16_t>(toc_, 0x1A), end = get<uint32_t>(toc_, 8), data = 0x40 + up(dirs * 8, 16), size = get<uint32_t>(toc_, 0x1C);
        width_ = get<uint8_t>(toc_, 0x2C);
        if (get<uint8_t>(toc_, 0x2E) != 9 || !(get<uint8_t>(toc_, 0x2D) & 1) || (width_ != 1 && width_ != 2 && width_ != 4)) fail("the archive's table of contents isn't as expected");
        const uint64_t mid = data + size - get<uint32_t>(toc_, 0x30);
        cbc(image, kTocKey, reinterpret_cast<const uint8_t*>(image + kTocIv), toc_, 0x40, mid);
        for (uint64_t i = 0; i < dirs; ++i) {
            if (get<uint16_t>(toc_, 0x40 + i * 8) != 1) continue;  // the key of the rest
            const uint64_t at = data + get<uint32_t>(toc_, 0x44 + i * 8);
            uint8_t iv[16];
            for (int k = 0; k < 16; ++k) iv[k] = get<uint8_t>(toc_, at + 6 + k);
            const uint32_t key = get<uint32_t>(toc_, at);
            cbc(image, key, iv, toc_, mid, end);
            cbc(image, key, iv, toc_, end, toc_.size());
            break;
        }
        const uint64_t columns = get<uint16_t>(toc_, 0x20), trailer = get<uint16_t>(toc_, 0x22);
        count_ = get<uint32_t>(toc_, 0x24);
        if (trailer > columns) fail("the archive's table of contents isn't as expected");
        main_ = columns - trailer;
        const uint64_t at = up(data + size, 16);
        rows_ = up(at + columns * 24, width_);
        values_ = up(rows_ + main_ * count_ * width_, 8);
        for (uint64_t i = 0; i < main_; ++i)  // the trailer's columns aren't needed
            columns_[get<uint64_t>(toc_, at + i * 24)] = {i, get<uint32_t>(toc_, at + i * 24 + 12), get<uint16_t>(toc_, at + i * 24 + 16)};
        for (uint32_t i = 0; i < count_; ++i)
            if (const uint64_t v = value(i, 0x73BCB72DCE74F11F)) names_.emplace(get<uint64_t>(toc_, v), i);
    }
    // Where an archive inside this one begins.
    uint64_t nested(uint64_t name) const {
        for (auto [i, end] = names_.equal_range(name); i != end; ++i) {
            const Spot p = place(i->second);
            if (p.type == 0) return base_ + p.offset;
        }
        fail("packs.rpf doesn't have the kit files");
    }
    std::vector<uint64_t> names() const {  // each once, in the order the archive has them
        std::vector<std::pair<uint32_t, uint64_t>> v;
        for (auto i = names_.begin(); i != names_.end(); i = names_.upper_bound(i->first)) v.push_back({i->second, i->first});
        std::sort(v.begin(), v.end());
        std::vector<uint64_t> out;
        for (const auto& [entry, name] : v) out.push_back(name);
        return out;
    }
    Bytes read(uint64_t name) const {
        const auto i = names_.find(name);
        if (i == names_.end()) fail("a kit file is missing");
        const Spot p = place(i->second);
        Bytes b = file_.read(base_ + p.offset, p.stored);
        struct Chunk { uint64_t stored, pad, size; int codec; };
        std::vector<Chunk> chunks;
        uint64_t all = 0, size = 0;
        if (const uint64_t v = value(i->second, 0xE0C12D7A5D4884C5)) {
            const uint64_t table = v + get<uint32_t>(toc_, v);
            const int n = get<uint16_t>(toc_, v + 4), form = get<uint8_t>(toc_, v + 7);
            for (int k = 0; k < n; ++k) {
                const uint64_t d = get<uint64_t>(toc_, table + 8 * k);
                Chunk c{};
                if (form == 2) c = {(d >> 28 & 0xFFFFFF0), d >> 58 & 15, (d & 0xFFFFFF) << 4, int(d >> 62)};
                else if (form == 3) c = {0x10000 - (d >> 16 & 0xFFFF) + (d >> 16 & 15), d >> 16 & 15, 0x10000 - (d & 0xFFFF), int(d >> 60 & 3)};
                else if (form == 4) c = {(d >> 24 & 0xFFFFFF0), d >> 52 & 15, d & 0xFFFFFFF, int(d >> 56 & 3)};
                else fail("a kit file is packed in a way this doesn't know");
                all += c.stored;
                size += c.size;
                chunks.push_back(c);
            }
        }
        if (all > b.size() || size > (256u << 20)) fail("a kit file's chunks aren't as expected");
        uint64_t at = chunks.empty() ? 0 : b.size() - all;
        if (const uint64_t v = value(i->second, 0x286030A358A789FB)) {
            Cipher c;
            c.key = get<uint32_t>(toc_, v);
            for (int k = 0; k < 16; ++k) c.iv[k] = get<uint8_t>(toc_, v + 6 + k);
            c.head = get<uint64_t>(toc_, v + 24);
            c.on = get<uint64_t>(toc_, v + 32);
            c.off = get<uint64_t>(toc_, v + 40);
            c.tail = get<uint64_t>(toc_, v + 48);
            ctr(image_, c, b.data() + at, b.size() - at);
        }
        if (chunks.empty()) return b;
        Bytes out(static_cast<size_t>(size));
        size = 0;
        for (const Chunk& c : chunks) {
            const uint64_t n = c.stored - c.pad;  // stored: with the padding
            if (c.codec == 0 && n >= c.size) memcpy(out.data() + size, b.data() + at, size_t(c.size));
            else if (c.codec != 3 || !inflate(b.data() + at, size_t(n), out.data() + size, size_t(c.size))) fail("a kit file couldn't be unpacked");
            at += c.stored;
            size += c.size;
        }
        return out;
    }

private:
    struct Column { uint64_t index, offset, stride; };
    struct Spot { uint64_t offset, stored; int type; };
    uint64_t value(uint32_t entry, uint64_t column) const {  // where it is in toc_, 0: it has none
        const auto c = columns_.find(column);
        if (c == columns_.end()) return 0;
        const uint64_t at = rows_ + (entry * main_ + c->second.index) * width_;
        const uint64_t none = (1ull << (8 * width_)) - 1, i = width_ == 1 ? get<uint8_t>(toc_, at) : width_ == 2 ? get<uint16_t>(toc_, at) : get<uint32_t>(toc_, at);
        return i == none ? 0 : values_ + c->second.offset + i * c->second.stride;
    }
    Spot place(uint32_t entry) const {
        constexpr uint64_t k40 = (1ull << 40) - 1;
        if (const uint64_t v = value(entry, 0xBA180AFB232D1B4B)) return {uint64_t(get<uint32_t>(toc_, v + 12)) << 4, uint64_t(get<uint32_t>(toc_, v + 8)) << 4, get<uint8_t>(toc_, v + 16)};
        if (const uint64_t v = value(entry, 0x33F70DFAF2C50989)) return {(get<uint64_t>(toc_, v) & k40) << 4, (get<uint64_t>(toc_, v + 8) & k40) << 4, get<uint8_t>(toc_, v + 5)};
        if (const uint64_t v = value(entry, 0x4EAA16DD829995BC)) return {uint64_t(get<uint32_t>(toc_, v + 4)) << 4, uint64_t(get<uint32_t>(toc_, v)) << 4, get<uint8_t>(toc_, v + 14)};
        fail("an entry of the archive has no place");
    }
    const File& file_;
    uint64_t base_;
    uintptr_t image_;
    Bytes toc_;
    uint64_t width_ = 0, main_ = 0, rows_ = 0, values_ = 0;
    uint32_t count_ = 0;
    std::unordered_map<uint64_t, Column> columns_;
    std::multimap<uint64_t, uint32_t> names_;
};


// The folders of the files the game has open or mapped, and of its program: one of them, or one above, has packs.rpf.
void addDirs(std::wstring p, std::vector<std::wstring>* dirs) {
    for (int k = 0; k < 6; ++k) {
        const size_t cut = p.find_last_of(L"\\/");
        if (cut == std::wstring::npos || cut < 3) return;
        p.resize(cut);
        if (std::find(dirs->begin(), dirs->end(), p) != dirs->end()) return;
        dirs->push_back(p);
    }
}
std::vector<std::pair<std::wstring, std::wstring>> driveNames() {  // "\Device\HarddiskVolume3" -> "C:"
    std::vector<std::pair<std::wstring, std::wstring>> v;
    for (wchar_t d = L'A'; d <= L'Z'; ++d) {
        const wchar_t drive[3] = {d, L':', 0};
        wchar_t dev[512] = {};
        if (QueryDosDeviceW(drive, dev, 511)) v.push_back({dev, drive});
    }
    return v;
}
}  // namespace

std::wstring gameFolder() {
    std::vector<std::wstring> dirs;
    const auto has = [&]() -> std::wstring {
        for (const std::wstring& d : dirs) {
            WIN32_FILE_ATTRIBUTE_DATA a{};  // the game's is some gigabytes; an empty stand-in of another tool isn't it
            if (GetFileAttributesExW((d + L"\\packs.rpf").c_str(), GetFileExInfoStandard, &a) && !(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (a.nFileSizeHigh || a.nFileSizeLow > (64u << 20))) return d;
        }
        dirs.clear();
        return L"";
    };
    {
        util::Ini ini;
        ini.load(util::dataDir() + L"settings.ini");
        if (const std::string own = ini.get("game_folder", ""); !own.empty()) dirs.push_back(util::toWide(own));
    }
    if (const std::wstring d = has(); !d.empty()) return d;
    wchar_t buf[2048] = {};
    for (HMODULE m : {reinterpret_cast<HMODULE>(getGameBase()), GetModuleHandleW(nullptr)})
        if (m && GetModuleFileNameW(m, buf, 2047)) addDirs(buf, &dirs);
    if (GetCurrentDirectoryW(2047, buf)) addDirs(std::wstring(buf) + L"\\x", &dirs);
    if (const std::wstring d = has(); !d.empty()) return d;
    // the files the game has open, by their handles
    const auto drives = driveNames();
    for (ULONG_PTR h = 4; h < 0x8000; h += 4) {
        const HANDLE f = reinterpret_cast<HANDLE>(h);
        if (GetFileType(f) != FILE_TYPE_DISK) continue;
        const DWORD n = GetFinalPathNameByHandleW(f, buf, 2047, VOLUME_NAME_DOS);
        if (n && n < 2047) addDirs(wcsncmp(buf, L"\\\\?\\", 4) == 0 ? buf + 4 : buf, &dirs);
    }
    if (const std::wstring d = has(); !d.empty()) return d;
    MEMORY_BASIC_INFORMATION mi;
    void* last = nullptr;
    for (const char* a = nullptr; VirtualQuery(a, &mi, sizeof mi) == sizeof mi; a = static_cast<const char*>(mi.BaseAddress) + mi.RegionSize) {
        if ((mi.Type == MEM_MAPPED || mi.Type == MEM_IMAGE) && mi.AllocationBase != last) {
            last = mi.AllocationBase;
            const DWORD n = K32GetMappedFileNameW(GetCurrentProcess(), mi.BaseAddress, buf, 2047);
            const std::wstring p(buf, n);
            for (const auto& [dev, drive] : drives)
                if (p.size() > dev.size() && _wcsnicmp(p.c_str(), dev.c_str(), dev.size()) == 0 && p[dev.size()] == L'\\') addDirs(drive + p.substr(dev.size()), &dirs);
        }
        if (static_cast<const char*>(mi.BaseAddress) + mi.RegionSize < static_cast<const char*>(mi.BaseAddress)) break;
    }
    if (const std::wstring d = has(); !d.empty()) return d;
    if (GetEnvironmentVariableW(L"APPDATA", buf, 2047)) {  // a launcher's own note of it
        std::string json;
        for (const std::string& l : util::readLines(std::wstring(buf) + L"\\app.skuza.vodka\\launcher-config.json")) json += l;
        const size_t k = json.find("\"gameDir\"");
        const size_t from = k == std::string::npos ? k : json.find('"', json.find(':', k));
        std::string dir;
        for (size_t i = from; from != std::string::npos && ++i < json.size() && json[i] != '"';) dir += json[i] == '\\' && i + 1 < json.size() ? json[++i] : json[i];
        if (!dir.empty()) dirs.push_back(util::toWide(dir));
    }
    return has();
}
bool readAll(const std::wstring& game, uintptr_t image, const std::vector<uint32_t>& wanted, const std::atomic<bool>& stop, Definitions* out, std::string* why) {
    try {
        *out = Definitions{};
        for (const uintptr_t f : {kDecrypt, kEncrypt})
            if (memcmp(reinterpret_cast<const void*>(image + f), kBlockStart, sizeof kBlockStart)) fail("the game's code isn't as expected");
        File file;
        file.h = CreateFileW((game + L"\\packs.rpf").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file.h == INVALID_HANDLE_VALUE) fail("packs.rpf can't be opened");
        const Archive archive(file, Archive(file, 0, image).nested(kKitArchive), image);
        const std::vector<uint64_t> names = archive.names();
        std::vector<Definitions> parts(names.size());
        std::vector<std::atomic<uint8_t>> taken(wanted.size());
        std::atomic<size_t> next{0};
        std::string firstBad[4];
        const auto work = [&](std::string* bad) {
            for (size_t i; !stop && (i = next++) < names.size();) {
                try {
                    parts[i].files = 1;
                    takeFrom(archive.read(names[i]), wanted, taken, &parts[i]);
                } catch (const std::exception& e) {  // one that can't be read costs its own pieces only
                    for (const uint32_t item : parts[i].items) taken[size_t(std::lower_bound(wanted.begin(), wanted.end(), item) - wanted.begin())] = 0;
                    parts[i] = Definitions{};
                    parts[i].bad = 1;
                    if (bad->empty()) *bad = e.what();
                }
            }
        };
        {
            std::vector<std::thread> threads;
            for (int i = 1; i < 4; ++i) threads.emplace_back(work, &firstBad[i]);
            work(&firstBad[0]);
            for (std::thread& t : threads) t.join();
        }
        if (stop) fail("the menu was unloaded");
        for (Definitions& p : parts) append(out, std::move(p));
        sortUp(out);
        for (const std::string& b : firstBad)
            if (!b.empty() && out->bad) { util::log("studio: %d of %zu kit files couldn't be read (%s)", out->bad, names.size(), b.c_str()); break; }
        if (out->items.empty()) fail("the kit files have none of them");
        return true;
    } catch (const std::exception& e) {
        *why = e.what();
        return false;
    }
}
#else
std::wstring gameFolder() { return L""; }
bool readAll(const std::wstring&, uintptr_t, const std::vector<uint32_t>&, const std::atomic<bool>&, Definitions*, std::string* why) { return *why = "not in this build", false; }
#endif
}  // namespace kitread
