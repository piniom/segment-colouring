// Winning windows for Builder, kept as a tree of words. Same question, same rules and same answers as win3.cpp, another engine.
//
// A board is a word of letters, read from left to right: 0 = the oldest open interval ends, r = an interval begins whose colour is the
// r-th of the closed colours (most recently opened first), the last number = it has a new colour. A window is the part of a board between
// two cuts; the intervals open at its left cut are known with their colours. A window wins if some insert x leads, for every colour the
// Algorithm can answer, to a board that contains a stored window. Only the smallest winning windows are kept, with their mirror images.
//
// All stored windows form one tree (letters from left to right). One walk goes over all boards from left to right. Before the insert it
// follows only beginnings of stored windows. After the insert it keeps, for every colour of x, all beginnings of stored windows that end
// here; a colour is done when one of them is complete. The parts of the tree that belong to neighbouring boards lie side by side.
//
// A round = one walk over all boards that can use a window found in the round before + an update of the tree.
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <immintrin.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using u128 = unsigned __int128; using u64 = uint64_t; using i64 = int64_t; using u32 = uint32_t; using i32 = int32_t; using u16 = uint16_t; using i16 = int16_t; using u8 = uint8_t; using i8 = int8_t;
static constexpr int MAXW = 8, MAXK = 13, MAXM = 28, NONE = 31;
static int W, K, M, THREADS = 1, SA = 1, SB = 0, SMAX, CTX, WO, WC;       // clique size, colours, letters, threads, size = SA * end points + SB * intervals <= SMAX
static inline u32 below(int i) { return (1u << i) - 1; }
static double now() { static auto t0 = std::chrono::steady_clock::now(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
static void die(const char* s) { fprintf(stderr, "%s\n", s); exit(2); }
// f(thread) on all threads, or f(0) alone for small work
template <class F> static void parallel(F f, bool small = false) { if (small || THREADS == 1) { f(0); return; } std::vector<std::thread> t; for (int i = 1; i < THREADS; i++) t.emplace_back(f, i); f(0); for (auto& x : t) x.join(); }
// ---- windows as numbers: 4 bits for the intervals open at the left cut, 4 bits per letter, the number of letters in the last 5 bits
struct Word { int o = 0, m = 0; i8 a[MAXM + 8]; };            // with colour names: 0..o-1 are open at the left cut (oldest first), -1 = right end
static inline int len_of(u128 k) { return (int)((u64)k & 31); }
static inline int open_of(u128 k) { return (int)(k >> 124); }
static inline int letter(u128 k, int i) { return (int)(k >> (120 - 4 * i)) & 15; }
static inline u128 put(u128 k, int i, int r) { return k | (u128)r << (120 - 4 * i); }
static inline int common(u128 a, u128 b) { u128 x = a ^ b; u64 h = x >> 64; int z = h ? __builtin_clzll(h) : (u64)x ? 64 + __builtin_clzll((u64)x) : 128; return z / 4 - 1; }     // equal letters at the front, -1: other left cut
static Word decode(u128 k) {
    Word w; w.o = open_of(k); w.m = len_of(k); u8 L[MAXK + 4]; int u = w.o, h = w.o; for (int i = 0; i < u; i++) L[i] = u - 1 - i;
    for (int i = 0; i < w.m; i++) { int r = letter(k, i); if (!r) { w.a[i] = -1; h--; continue; } int at = h + r - 1, c = at < u ? L[at] : u; if (at >= u) u++; for (int j = at; j > 0; j--) L[j] = L[j - 1]; L[0] = c; h++; w.a[i] = c; }
    return w;
}
static u128 encode(const Word& w) {                           // other colours may have any names below 32
    u8 L[40]; int u = w.o, h = w.o; for (int i = 0; i < u; i++) L[i] = u - 1 - i; u128 k = (u128)w.o << 124 | w.m;
    for (int i = 0; i < w.m; i++) { if (w.a[i] < 0) { h--; continue; } int at = h; while (at < u && L[at] != w.a[i]) at++; k = put(k, i, at - h + 1); if (at == u) u++; for (int j = at; j > 0; j--) L[j] = L[j - 1]; L[0] = w.a[i]; h++; }
    return k;
}
static Word mirror(const Word& w) {
    u8 q[MAXM + MAXW]; int cl = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i; i8 end[MAXM + 8]; for (int i = 0; i < w.m; i++) if (w.a[i] < 0) end[i] = q[cl++]; else { q[n++] = w.a[i]; end[i] = -1; }
    int nm[32], u = 0; std::fill(nm, nm + 32, -1); Word r; r.o = n - cl; r.m = w.m; for (int i = n - 1; i >= cl; i--) nm[q[i]] = u++;
    for (int i = w.m - 1, j = 0; i >= 0; i--, j++) { if (end[i] < 0) r.a[j] = -1; else { if (nm[(int)end[i]] < 0) nm[(int)end[i]] = u++; r.a[j] = nm[(int)end[i]]; } }
    return r;
}
static int size_of(const Word& w) { int s = CTX * w.o; for (int i = 0; i < w.m; i++) s += w.a[i] < 0 ? WC : WO; return s; }
static std::string text(const Word& w) { std::string s; u8 q[MAXM + MAXW]; int cl = 0, n = w.o; for (int i = 0; i < n; i++) { q[i] = i; s += (char)('A' + i); } s += '['; for (int i = 0; i < w.m; i++) if (w.a[i] < 0) s += (char)('a' + q[cl++]); else { q[n++] = w.a[i]; s += (char)('A' + w.a[i]); } s += ']'; for (; cl < n; cl++) s += (char)('a' + q[cl]); return s; }
// the numbering of the files of win2.cpp and win3.cpp (colours by first appearance)
struct Off { u64 close, one; };
static u64 cnt_[MAXW + 2][MAXK + 2][MAXM + 2]; static Off off_[MAXW + 2][MAXK + 2][MAXM + 2]; static u64 root_[MAXW + 2]; static int file_m = -1;
static bool build_tables(int m) {
    if (file_m == m) return true; auto big = [](u64 a, u64 b) { return b && a > (1ull << 60) / b; };
    for (int h = 0; h <= W; h++) for (int u = 0; u <= K; u++) cnt_[h][u][0] = 1;
    for (int r = 1; r <= m; r++) for (int h = 0; h <= W; h++) for (int u = h; u <= K; u++) {
        u64 c = h ? cnt_[h - 1][u][r - 1] : 0, o = h < W ? cnt_[h + 1][u][r - 1] : 0; off_[h][u][r] = {c, o}; if (big(o, u - h + 1)) return false;
        cnt_[h][u][r] = c + (h < W ? (u - h) * o + (u < K ? cnt_[h + 1][u + 1][r - 1] : 0) : 0); if (cnt_[h][u][r] >> 59) return false;
    }
    u64 at = 0; for (int h = 0; h < W; h++) { root_[h] = at; at += cnt_[h][h][m]; } root_[W] = at; file_m = m; return !(at >> 58);
}
static u64 old_rank(const Word& w) {
    int nm[32], u = 0; std::fill(nm, nm + 32, -1); u8 q[MAXM + MAXW]; int cl = 0, n = w.o, h = w.o; for (int i = 0; i < n; i++) { q[i] = i; nm[i] = u++; } u32 open = below(n); u64 v = root_[w.o];
    for (int i = 0; i < w.m; i++) { if (w.a[i] < 0) { open &= ~(1u << nm[q[cl++]]); h--; continue; } const Off& f = off_[h][u][file_m - i]; int c = w.a[i], j; if (nm[c] < 0) { j = u - h; nm[c] = u++; } else j = __builtin_popcount(~open & below(nm[c])); v += f.close + j * f.one; open |= 1u << nm[c]; q[n++] = c; h++; }
    return v << 5 | w.m;
}
static void old_unrank(u64 key, Word& w) {
    w.m = key & 31; u64 v = key >> 5; int o = 0; while (root_[o + 1] <= v) o++; v -= root_[o]; w.o = o; int h = o, u = o; u32 open = (1u << o) - 1; u8 q[MAXM + MAXW]; int cl = 0, n = o; for (int i = 0; i < o; i++) q[i] = i;
    for (int i = 0; i < w.m; i++) { const Off& f = off_[h][u][file_m - i]; if (v < f.close) { w.a[i] = -1; open &= ~(1u << q[cl++]); h--; continue; } v -= f.close; int j = f.one ? (int)std::min<u64>(v / f.one, u - h) : 0, c; v -= j * f.one; if (j < u - h) { int z = j; for (c = 0;; c++) if (!(open >> c & 1) && z-- == 0) break; } else c = u++; w.a[i] = c; open |= 1u << c; q[n++] = c; h++; }
}
// ---- memory: one long range of addresses, handed out in segments; a place is the index of a 4-byte word
static u32* MEM;
static struct Arena {
    static constexpr size_t SPACE = 1ull << 39; int lg = 22; size_t seg, top = 0; std::vector<std::atomic<i64>> live; std::vector<u32> freed; std::mutex mu; struct alignas(64) Cur { i64 s = -1; size_t at = 0; }; std::vector<Cur> cur; std::atomic<i64> used{0};
    void open() { seg = 1ull << lg; void* p = mmap(nullptr, SPACE * 4 + (2 << 20), PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) die("no address space"); MEM = (u32*)(((u64)p + (2 << 20) - 1) & ~((2ull << 20) - 1)); live = std::vector<std::atomic<i64>>(SPACE >> lg); cur.resize(THREADS); }
    size_t take(size_t n) { if (n == 1 && !freed.empty()) { size_t s = freed.back(); freed.pop_back(); return s; } size_t s = top; top += n; if (top > live.size()) die("out of address space"); if (mprotect(MEM + (s << lg), n * seg * 4, PROT_READ | PROT_WRITE)) die("out of memory"); madvise(MEM + (s << lg), n * seg * 4, MADV_HUGEPAGE); return s; }
    void drop(size_t s, i64 words) { if (live[s].fetch_sub(words) == words) { std::lock_guard<std::mutex> g(mu); freed.push_back(s); } }
    u64 alloc(int th, size_t words) {
        used += words; if (words > seg) { size_t n = (words + seg - 1) >> lg, s; { std::lock_guard<std::mutex> g(mu); s = take(n); } for (size_t i = 0; i < n; i++) live[s + i] = std::min(seg, words - i * seg); return s << lg; }
        Cur& c = cur[th]; if (c.s < 0 || c.at + words > seg) { if (c.s >= 0) drop(c.s, seg); std::lock_guard<std::mutex> g(mu); c.s = take(1); c.at = 0; live[c.s] = seg; }
        u64 p = ((u64)c.s << lg) + c.at; c.at += words; live[c.s] += words; return p;
    }
    void release(u64 p, size_t words) { if (!words) return; used -= words; if (words > seg) { for (size_t i = 0; i << lg < words; i++) drop((p >> lg) + i, std::min(seg, words - (i << lg))); } else drop(p >> lg, words); }
    bool sparse(u64 p) const { return live[p >> lg] < (i64)(seg / 2); }
    size_t bytes() const { return top * seg * 4; }
} arena;
// large arrays; pages are first touched by the threads that fill them
template <class T> struct Big { T* p = nullptr; size_t n = 0, cap = 0; void alloc(size_t c) { free(); n = c; cap = std::max<size_t>(c * sizeof(T), 1); p = (T*)mmap(nullptr, cap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) die("out of memory"); if (cap > 4 << 20) madvise(p, cap, MADV_HUGEPAGE); } void free() { if (p) munmap(p, cap); p = nullptr; n = cap = 0; } T& operator[](size_t i) { return p[i]; } const T& operator[](size_t i) const { return p[i]; } ~Big() { free(); } Big() {} Big(const Big&) = delete; void swap(Big& o) { std::swap(p, o.p); std::swap(n, o.n); std::swap(cap, o.cap); } };
// ---- the tree. Memory is cut into lines of 64 bytes: 8 bytes for the place where the children of this line begin + 14 nodes. All children of a node lie in one line.
// node: 5 bits least size still needed + 1 (0: a stored window ends here), 5 bits the same for windows of the last round (31: none), 8 bits place of the children
// (from the start given by the line), 14 bits the letters that can follow. The highest bits of the two sizes are flipped for signed comparison.
static constexpr u32 FLIP = 0x84000000u, LETTERS = 0x3FFF; static constexpr int SLOTS = 16;
using El = u64;                                               // a beginning of stored windows: 40 bits place of the children, 14 bits letters, 4 bits closed colours in it, 1 bit: starts at the left cut
static constexpr u64 PLACE = (1ull << 40) - 1, LEAD = 1ull << 58;
static inline El el(u64 at, u32 mask, int q) { return at | (u64)mask << 40 | (u64)q << 54; }
static inline const u32* line_of(El e) { return MEM + (e & PLACE & ~15ull); }
static inline El child(El e, int j) {                         // j = letter of the window
    const u32* l = line_of(e); const u32 v = l[(e & 15) + __builtin_popcount(e >> 40 & below(j))]; const int q = e >> 54 & 15;
    return (*(const u64*)l + (v >> 14 & 255)) | (u64)(v & LETTERS) << 40 | (u64)(q + (j == 0) - ((u32)(j - 1) < (u32)q)) << 54 | (e & LEAD);
}
struct Lim { int a, n, a0, n0; bool two; };                   // limits for the comparison: after a left end, after a right end
static inline Lim limits(int open, int close) { auto f = [](int x) { return (int)((u32)std::clamp(x, 0, 31) << 27 ^ 0x80000000u); }; return {f(open + 2), f(open + 1), f(close + 2), f(close + 1), open != close}; }
struct Mask { u32 a, d, n; };                                 // letters that can follow; letters that complete a window; letters after which a new window is still possible
static inline Mask expand(El e, const Lim& r) {
    const u32* l = line_of(e); const int s = e & 15; const u32 m = e >> 40 & LETTERS; u32 a, d, n;
#ifdef __AVX512F__
    const __m512i v = _mm512_load_si512(l), w = _mm512_slli_epi32(v, 5); a = _mm512_cmplt_epi32_mask(v, _mm512_set1_epi32(r.a)); d = _mm512_cmplt_epi32_mask(v, _mm512_set1_epi32((int)(1u << 27 ^ 0x80000000u))); n = _mm512_cmplt_epi32_mask(w, _mm512_set1_epi32(r.n));
#else
    const __m256i v0 = _mm256_load_si256((const __m256i*)l), v1 = _mm256_load_si256((const __m256i*)(l + 8)); auto lt = [](__m256i x, __m256i y, int c) -> u32 { const __m256i t = _mm256_set1_epi32(c); return _mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpgt_epi32(t, x))) | _mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpgt_epi32(t, y))) << 8; };
    a = lt(v0, v1, r.a); d = lt(v0, v1, (int)(1u << 27 ^ 0x80000000u)); n = lt(_mm256_slli_epi32(v0, 5), _mm256_slli_epi32(v1, 5), r.n);
#endif
    a = _pdep_u32(a >> s, m); d = _pdep_u32(d >> s, m); n = _pdep_u32(n >> s, m);
    if (r.two && (m & 1)) { const i32 v = l[s]; a = (a & ~1u) | (v < r.a0); n = (n & ~1u) | ((i32)((u32)v << 5) < r.n0); }
    const u32 t = 2u << (e >> 54 & 15); a |= -(a & t); d |= -(d & t); n |= -(n & t); return {a, d, n};       // a new colour of the window stands for all colours that are not in it
}
struct Tmp { u64 at; u16 mask; u8 rem, nrem, letter; bool leaf; };
static inline u32 pack(const Tmp& t, u64 base) { return ((t.leaf ? 0u : t.rem + 1u) << 27 | (u32)t.nrem << 22 | (t.leaf ? 0u : (u32)(t.at - base)) << 14 | t.mask) ^ FLIP; }
struct Chunk { u64 pre = 0, at = 0; u32 line[16]; u32 words = 0, n = 0; u16 mask = 0; u8 rem = NONE, nrem = NONE; };          // all windows with the same first letters: pre = left cut and first D letters
static inline u64 prefix(u128 k, int D) { return (u64)(k >> (124 - 4 * D)); }
static inline u128 unprefix(u64 p, int D) { return (u128)p << (124 - 4 * D); }
// builds the tree of a sorted list of windows, level by level
struct Builder {
    struct Level { u32* p = nullptr; size_t at = 2, cap = 0; bool based = false; } lv[MAXM + 3]; Tmp blk[MAXM + 3][15]; int cnt[MAXM + 3]; u128 prev; int pm, D; u32 n; u64 nodes[MAXM + 3] = {};
    ~Builder() { for (auto& l : lv) ::free(l.p); }
    Builder() { std::fill(cnt, cnt + MAXM + 3, 0); }
    Builder(const Builder&) = delete;
    void start(int d) { D = d; pm = -1; n = 0; for (int i = d; i < MAXM + 3; i++) { lv[i].at = 2; lv[i].based = false; cnt[i] = 0; } }
    u64 write(int d) {                                        // the block of children at level d goes to the level's list
        Level& L = lv[d]; const int c = cnt[d]; if (!(L.at & 15)) L.at += 2, L.based = false; else if ((L.at & 15) + c > SLOTS) L.at = (L.at | 15) + 3, L.based = false; if ((L.at | 15) + 1 > L.cap) { size_t nc = std::max<size_t>(1024, L.cap * 2); u32* np = (u32*)aligned_alloc(64, nc * 4); if (!np) die("out of memory"); if (L.p) memcpy(np, L.p, L.cap * 4); ::free(L.p); L.p = np; L.cap = nc; }
        u32* l = L.p + (L.at & ~(size_t)15); if ((L.at & 15) == 2) *(u64*)l = 0; const u64 at = L.at; for (int i = 0; i < c; i++) { const Tmp& t = blk[d][i]; if (!t.leaf && !L.based) { *(u64*)l = t.at; L.based = true; } l[(at & 15) + i] = pack(t, *(u64*)l); } L.at += c; nodes[d] += c; return at;
    }
    void close(int d) {                                       // the children at level d are complete: tell the parent
        if (!cnt[d]) return; Tmp& p = blk[d - 1][cnt[d - 1] - 1]; for (int i = 0; i < cnt[d]; i++) { const Tmp& t = blk[d][i]; const int c = t.letter ? WO : WC; p.mask |= 1u << t.letter; p.rem = std::min<int>(p.rem, t.rem + c); p.nrem = std::min<int>(p.nrem, t.nrem == NONE ? NONE : t.nrem + c); } p.at = write(d); cnt[d] = 0;
    }
    void push(int d, int r) { blk[d][cnt[d]++] = Tmp{0, 0, NONE, NONE, (u8)r, false}; }
    void add(u128 k, bool isnew) {                            // sorted, no window begins with another one
        const int m = len_of(k), l = pm < 0 ? D : std::min(common(prev, k), std::min(pm, m)); for (int d = pm; d > l + 1; d--) close(d); for (int d = l + 1; d <= m; d++) push(d, letter(k, d - 1));
        Tmp& t = blk[m][cnt[m] - 1]; t.leaf = true; t.rem = 0; t.nrem = isnew ? 0 : NONE; prev = k; pm = m; n++;
    }
    void copy(int from, int to, const u64* start) {      // levels from..to go to their final place, the next level begins at start[d + 1]
        for (int d = from; d <= to; d++) { if (lv[d].at == 2) continue; const size_t w = ((lv[d].at - 1) | 15) + 1; u32* q = MEM + start[d]; for (size_t i = 0; i < w; i += 16) { copy_line(q + i, lv[d].p + i); u64 b; memcpy(&b, q + i, 8); b += start[d + 1]; memcpy(q + i, &b, 8); } }
    }
    static void copy_line(u32* to, const u32* from) { _mm256_store_si256((__m256i*)to, _mm256_load_si256((const __m256i*)from)); _mm256_store_si256((__m256i*)(to + 8), _mm256_load_si256((const __m256i*)(from + 8))); }
    void finish(Chunk& c, int th) {                           // the children of the last common node are kept in the chunk itself
        for (int d = pm; d > D + 1; d--) close(d); u64 start[MAXM + 4]; size_t w = 0; int last = D + 1; for (int d = D + 2; d <= MAXM + 1; d++) if (lv[d].at > 2) last = d; for (int d = D + 2; d <= last; d++) { start[d] = w; w += ((lv[d].at - 1) | 15) + 1; } start[last + 1] = w; c.words = w; c.at = w ? arena.alloc(th, w) : 0; for (int d = D + 2; d <= last + 1; d++) start[d] += c.at; copy(D + 2, last, start);
        c.mask = 0; c.rem = c.nrem = NONE; const u64 base = last > D + 1 ? start[D + 2] : 0; memset(c.line, 0, 64); *(u64*)c.line = base; for (int i = 0; i < cnt[D + 1]; i++) { Tmp& t = blk[D + 1][i]; const int x = t.letter ? WO : WC; c.mask |= 1u << t.letter; c.rem = std::min<int>(c.rem, t.rem + x); c.nrem = std::min<int>(c.nrem, t.nrem == NONE ? NONE : t.nrem + x); c.line[2 + i] = pack(t, 0); }
        nodes[D + 1] += cnt[D + 1]; c.n = n; cnt[D + 1] = 0;
    }
};
struct Short { u128 k; bool isnew; };
struct Tree {
    int D = 1; std::vector<Chunk> ch; std::vector<Short> sh; u64 top_at = 0; size_t top_words = 0; El root[MAXW + 1]; int rem[MAXW + 1], nrem[MAXW + 1], least = NONE, leastnew = NONE; size_t n = 0; u64 nodes[MAXM + 3] = {}; Builder top;
    void crown() {                                            // the levels above the chunks
        if (top_words) arena.release(top_at, top_words); Builder& b = top; for (int i = 0; i <= D + 1; i++) { b.lv[i].at = 2; b.lv[i].based = false; b.cnt[i] = 0; b.nodes[i] = 0; } Tmp r[MAXW + 1]; for (auto& x : r) x = Tmp{0, 0, NONE, NONE, 0, false};
        u128 prev = 0; int pd = -1, po = -1; n = 0; size_t i = 0, j = 0; auto done = [&](int l) { for (int d = pd; d > l + 1; d--) b.close(d); }; auto end_root = [&] { if (po < 0) return; done(-1); r[po] = b.blk[0][0]; b.cnt[0] = 0; };
        while (i < ch.size() || j < sh.size()) {
            const bool isch = i < ch.size() && (j == sh.size() || unprefix(ch[i].pre, D) < (sh[j].k >> 5 << 5)); const u128 k = isch ? unprefix(ch[i].pre, D) : sh[j].k; const int m = isch ? D : len_of(k), o = open_of(k);
            if (o != po) { end_root(); po = o; b.cnt[0] = 0; b.push(0, 0); pd = 0; prev = (u128)o << 124; } const int l = std::min(std::max(0, common(prev, k)), std::min(pd, m)); done(l); for (int d = l + 1; d <= m; d++) b.push(d, letter(k, d - 1)); Tmp& t = b.blk[m][b.cnt[m] - 1]; prev = k; pd = m;
            if (isch) { const Chunk& c = ch[i++]; t.mask = c.mask; t.rem = c.rem; t.nrem = c.nrem; Builder::Level& L = b.lv[D + 1]; if ((L.at & 15) != 2) L.at = (L.at | 15) + 3; b.cnt[D + 1] = 0; t.at = L.at; L.based = false; { const size_t at = L.at; b.write(D + 1); memcpy(L.p + (at & ~(size_t)15), c.line, 64); L.at = at + 1; } n += c.n; } else { t.leaf = true; t.rem = 0; t.nrem = sh[j++].isnew ? 0 : NONE; n++; }
        }
        end_root(); u64 start[MAXM + 4]; size_t w = 0; for (int d = 1; d <= D + 1; d++) { start[d] = w; if (b.lv[d].at > 2) w += ((b.lv[d].at - 1) | 15) + 1; } top_words = w; top_at = w ? arena.alloc(0, w) : 0; for (int d = 1; d <= D + 1; d++) start[d] += top_at; start[D + 2] = 0; b.copy(1, D + 1, start);
        least = leastnew = NONE; for (int o = 0; o <= W; o++) { root[o] = r[o].mask ? el(r[o].at + start[1], r[o].mask, 0) : 0; rem[o] = r[o].rem; nrem[o] = r[o].nrem; least = std::min(least, rem[o]); leastnew = std::min(leastnew, nrem[o]); }
    }
    void clear() { for (Chunk& c : ch) arena.release(c.at, c.words); if (top_words) arena.release(top_at, top_words); top_words = 0; ch.clear(); sh.clear(); n = 0; for (int o = 0; o <= W; o++) root[o] = 0, rem[o] = nrem[o] = NONE; least = leastnew = NONE; }
};
static Tree T;
// ---- the walk
struct Stat { u64 pre = 0, rec = 0, open = 0, tries = 0, exp = 0, bare = 0, emit = 0; void add(const Stat& o) { pre += o.pre; rec += o.rec; open += o.open; tries += o.tries; exp += o.exp; bare += o.bare; emit += o.emit; } };
enum { FRESH, COLOUR, AGAIN };                                // colour of the insert: one that does not occur; one of the closed colours; one that was opened again after the insert
struct Cls { El* e; u8 n, kind, b; };                         // beginnings of stored windows for this colour; b = its place among the closed colours of the board
struct Pos { u128 path; i8 hb, ub, k, hold, len, after; i16 size; };       // board without the insert: letters; open intervals, colours, colours opened since the insert, open intervals older than the insert, letters, letters after the insert
static std::atomic<u64> ticket;
struct alignas(64) Walk {
    Stat st; std::vector<u128> out; std::vector<El> stack = std::vector<El>(1 << 16); std::vector<u16> al = std::vector<u16>(1 << 16); int p = 0, split = 0; u64 mine = 0, seen = 0; bool all = false;
    bool turn() { if (seen++ != mine) return false; mine = ticket++; return true; }
    static void fetch(El e) { _mm_prefetch((const char*)line_of(e), _MM_HINT_T0); }
    static void go(Pos& t, int r) {                           // the board gets letter r
        t.path = put(t.path, t.len, r); t.len++; if (!r) { t.hb--; t.size += WC; return; } const int at = t.hb + r - 1; if (at == t.ub) t.ub++; if (at >= t.k) t.k++; t.hb++; t.size += WO;
    }
    El root(int h, int room) const { return h < W && T.rem[h] <= room ? T.root[h] : 0; }
    // boards that begin like P and have the insert later or here; b = beginnings of stored windows that end here, b[0] starts at the left cut
    void pre(const Pos& P, El* b, int nb) {
        const int left = SMAX - P.size, ro = left + WC, rc = left + WO; if (left < WC * P.hb) return; st.pre++; const Lim lim = limits(ro, rc); u16* a = al.data() + (b - stack.data()); u32 D = 0, V = 0, N = 0, DN = 0, F = 0, DF = 0;
        for (int i = 0; i < nb; i++) { const Mask m = expand(b[i], lim); a[i] = m.a; V |= m.a; D |= m.d; N |= m.n; DN |= m.d & m.n; if (!i) F = m.a, DF = m.d; } st.exp += nb;
        const int closed = P.ub - P.hb; u32 q = P.len < M ? F & below(closed + 2) & ~D : 0; if (!all) q &= N | (T.leastnew <= ro ? ~1u : 0) | (T.leastnew <= rc ? 1u : 0); El* t = b + nb;
        for (; q; q &= q - 1) {
            const int r = __builtin_ctz(q); int o = 0; for (int i = 0; i < nb; i++) if (a[i] >> r & 1) { t[o] = child(b[i], std::min<int>(r, (b[i] >> 54 & 15) + 1)); fetch(t[o++]); }
            Pos N2 = P; go(N2, r); if (El e = root(N2.hb, r ? ro : rc)) t[o++] = e; if (N2.len == split && !turn()) continue; pre(N2, t, o);
        }
        if (P.len >= split || turn()) place(P, b, nb, a, V, D, N, DN, F, DF, ro);          // last: it uses the memory of a for other limits
    }
    void place(const Pos& P, El* b, int nb, const u16* a, u32 V, u32 D, u32 N, u32 DN, u32 F, u32 DF, int ro) {      // the insert begins here
        const int h = P.hb, closed = P.ub - h; if (h >= W) return; p = P.len; const u32 L = (below(closed + 1) & ~1u) | (P.ub < K ? 2u << closed : 0); const El fresh = root(h + 1, ro); if (!L) return;
        if (!(F & L) && (p || !fresh)) return; if (!all && !(N & L) && T.leastnew > ro) return;
        if (!fresh && ro < T.least) { const u32 miss = L & ~V; if (miss && __builtin_popcount(miss & below(closed + 1)) + (miss >> (closed + 1) & 1) * (K - P.ub) > std::min(W - 1, (SMAX - P.size) / WO)) return; }
        Cls c[MAXK + 2]; int n = 0; El* t = b + nb; bool lead = false, nw = all;
        for (u32 q = L; q; q &= q - 1) {
            const int r = __builtin_ctz(q); if (D >> r & 1) { lead |= DF >> r & 1; nw |= DN >> r & 1; continue; } Cls& x = c[n++]; x.e = t; x.kind = r > closed ? FRESH : COLOUR; x.b = r;
            for (int i = 0; i < nb; i++) if (a[i] >> r & 1) { *t = child(b[i], std::min<int>(r, (b[i] >> 54 & 15) + 1)); fetch(*t++); } if (fresh) *t++ = p ? fresh : fresh | LEAD; x.n = t - x.e;
        }
        Pos N2 = P; N2.k = 0; N2.hold = h; N2.after = 0; rec<true>(N2, c, n, b, nb, t, lead, nw);
    }
    // the insert is open (OPEN) or closed; classes A have no complete window yet; b = beginnings of stored windows in the board without the insert
    template <bool OPEN> void rec(const Pos& P, const Cls* A, int na, El* b, int nb, El* top, bool lead, bool nw) {
        st.rec++; if (OPEN) st.open++; const int hb = P.hb, h = hb + OPEN, closed = P.ub - hb, left = SMAX - P.size, a = P.k - hb + 1, isnew = closed + 1; const bool first = OPEN && !P.hold;
        // letters the board can have here
        u32 may = 0; if (OPEN) { if (left < WC * P.hold) return; if (!first && left >= WC) may |= 1; if (left >= WO + WC * P.hold && h < W) may |= below(isnew + (P.ub < K)) & ~1u; }
        else if (P.after < p) { if (hb && left >= WC) may |= 1; if (left >= WO && h < W) may |= below(isnew + (P.ub < K)) & ~1u; } if (P.len >= M) may = 0; if (!may && !first) return;
        int ro, rc; if (OPEN) { ro = left - WO + WC; rc = first ? (WC ? std::min(left, p) : left) : left; } else { ro = left - WO; rc = left - WC; if (WC) ro = std::min(ro, p - P.after - 1), rc = std::min(rc, p - P.after - 1); }
        const Lim lim = limits(ro, rc); u32 cd[MAXK + 2], cl[MAXK + 2], cn[MAXK + 2], ca[MAXK + 2], led = lead ? ~0u : 0, new_ = nw ? ~0u : 0, miss[MAXW] = {}; const int depth = OPEN ? W : 1; int e = 0;
        for (int i = 0; i < na; i++) {
            const Cls& c = A[i]; u32 V = 0, D = 0, N = 0, F = 0, DN = 0, DF = 0; u16* x = al.data() + (c.e - stack.data()); for (int k = 0; k < c.n; k++) { const Mask m = expand(c.e[k], lim); x[k] = m.a; V |= m.a; D |= m.d; N |= m.n; DN |= m.d & m.n; if (c.e[k] & LEAD) F |= m.a, DF |= m.d; } e += c.n;
            ca[i] = V; cd[i] = D; cn[i] = DN; cl[i] = DF; const int B = c.b;
            // from letters of the board with the insert to letters of the board
            auto map = [&](u32 v) -> u32 {
                if (OPEN) return c.kind == FRESH ? v : (v & below(B)) | v >> B << (B + 1);
                if (c.kind == AGAIN) return v; if (c.kind == COLOUR) return (v & below(a)) | (v >> 1 & below(B) & ~below(a)) | (v >> a & 1) << B | (v & ~below(B + 1));
                return (v & below(a)) | (v >> 1 & ~below(a) & below(isnew + 1)) | (v >> a & 1) << isnew;           // a new colour: the colour of the insert or not, either will do
            };
            const u32 y = map(V); if (!lead) led |= map(F); if (!nw) new_ |= map(N); u32 lost = ~y; int w = 1;
            if (OPEN) { if (c.kind == COLOUR) lost &= ~(1u << B); else { w = K - P.ub; if (w < 2) lost &= ~(1u << isnew); } }
            else if (c.kind == FRESH && K - P.ub >= 2 && !(V >> (isnew + 1) & 1)) lost |= 1u << isnew; if (!OPEN && c.kind == FRESH && !(V >> a & 1)) lost |= 1u << isnew;
            for (int j = std::min(w, depth); j > 0; j--) { if (OPEN && j == 1 && c.kind == FRESH) lost &= ~(1u << isnew); for (int z = depth - 1; z > 0; z--) miss[z] |= miss[z - 1] & lost; miss[0] |= lost; }
        }
        st.exp += e; if (first) close_insert(P, A, na, b, nb, top, lead, nw, ca, cd, cl, cn); if (!may) return;
        u32 q = may & led;
        if (!OPEN) q &= ~miss[0]; else {                      // colours without any beginning must be blocked by intervals that begin before the insert ends
            if (ro < T.least) { const int m = std::max(0, std::min(W - 2 - P.k, (left - WO) / WO)); q &= ~(miss[m] & ~1u); } if (rc < T.least) { const int m = std::max(0, WC || left >= WC ? std::min(W - 1 - P.k, (left - WC) / WO) : 0); q &= ~(miss[m] & 1u); }
            if (T.leastnew <= ro) new_ |= ~1u; if (T.leastnew <= rc) new_ |= 1u;
        }
        q &= new_; if (!q) return; const Lim bl = limits(left - WO, left - WC); u32 D = 0; u16* ab = al.data() + (b - stack.data()); for (int i = 0; i < nb; i++) { const Mask m = expand(b[i], bl); ab[i] = m.a; D |= m.d; } st.bare += nb; q &= ~D;
        for (; q; q &= q - 1) {
            const int r = __builtin_ctz(q), h2 = h + (r ? 1 : -1); El* t = top; Cls B[MAXK + 3]; int n = 0; bool ld = lead, nn = nw; const El fresh = OPEN ? root(h2, r ? ro : rc) : 0; st.tries++;
            auto cls = [&](int i, int x, int kind, int b0) {  // class i goes on with letter x
                if (cd[i] >> x & 1) { ld |= cl[i] >> x & 1; nn |= cn[i] >> x & 1; return; } const Cls& c = A[i]; const u16* y = al.data() + (c.e - stack.data()); Cls& z = B[n++]; z.e = t; z.kind = kind; z.b = b0;
                for (int k = 0; k < c.n; k++) if (y[k] >> x & 1) { *t = child(c.e[k], std::min<int>(x, (c.e[k] >> 54 & 15) + 1)); fetch(*t++); } if (OPEN && fresh) *t++ = fresh; z.n = t - z.e;
            };
            for (int i = 0; i < na; i++) {
                const Cls& c = A[i];
                if (c.kind == FRESH) { if (r < isnew) cls(i, OPEN || r < a ? r : r + 1, FRESH, 0); else { if (!OPEN) cls(i, a, AGAIN, 0); if (K - P.ub >= 2) cls(i, OPEN ? r : r + 1, FRESH, 0); } }
                else if (c.kind == AGAIN) cls(i, r, AGAIN, 0);
                else if (OPEN) { if (r != c.b) cls(i, r > c.b ? r - 1 : r, COLOUR, !r ? c.b + 1 : c.b > r ? c.b - 1 : c.b); }
                else if (r == c.b) cls(i, a, AGAIN, 0); else cls(i, r >= a && r < c.b ? r + 1 : r, COLOUR, !r ? c.b + 1 : c.b > r ? c.b - 1 : c.b);
            }
            Pos N2 = P; go(N2, r); if (OPEN) N2.hold -= !r; else N2.after++; if (!n && !OPEN) { if (ld && nn) emit(N2); continue; }
            El* bb = t; for (int i = 0; i < nb; i++) if (ab[i] >> r & 1) { *t = child(b[i], std::min<int>(r, (b[i] >> 54 & 15) + 1)); fetch(*t++); } if (El x = root(N2.hb, left - (r ? WO : WC))) *t++ = x;
            rec<OPEN>(N2, B, n, bb, t - bb, t, ld, nn);
        }
    }
    void close_insert(const Pos& P, const Cls* A, int na, El* b, int nb, El* top, bool lead, bool nw, const u32* ca, const u32* cd, const u32* cl, const u32* cn) {
        for (int i = 0; i < na; i++) if (!(ca[i] & 1)) return; Cls B[MAXK + 2]; int n = 0; El* t = top; st.tries++;
        for (int i = 0; i < na; i++) { if (cd[i] & 1) { lead |= cl[i] & 1; nw |= cn[i] & 1; continue; } const Cls& c = A[i]; const u16* y = al.data() + (c.e - stack.data()); Cls& z = B[n++]; z = c; z.e = t; for (int k = 0; k < c.n; k++) if (y[k] & 1) { *t = child(c.e[k], 0); fetch(*t++); } z.n = t - z.e; }
        if (!n) { if (lead && nw) emit(P); return; } rec<false>(P, B, n, b, nb, t, lead, nw);
    }
    void emit(const Pos& P) { st.emit++; out.push_back(P.path | (u32)P.len); }
    void run(bool full, int depth) {
        all = full; split = depth; seen = 0; mine = ticket++; out.clear(); st = Stat();
        for (int o = 0; o < W; o++) { El* b = stack.data(); b[0] = T.root[o] | LEAD; if (!T.root[o]) continue; Pos P{(u128)o << 124, (i8)o, (i8)o, 0, 0, 0, 0, (i16)(CTX * o)}; pre(P, b, 1); }
    }
    // boards on which every interval overlaps the insert and all colours occur
    void immediate(int from, int to) {
        for (int o = 0; o < W; o++) { Word w; u8 c[40]; for (int i = 0; i < o; i++) c[i] = i; w.o = o;
            auto go2 = [&](auto&& self, int cl, int n, u32 us) -> void {
                if (cl == o && us == below(K)) { const int s = size_of(w); if (s >= from && s <= to) out.push_back(encode(w)); }
                if (cl < o) { w.a[w.m++] = -1; self(self, cl + 1, n, us); w.m--; }
                if (n - cl + 1 < W && n - o < W - 1) for (int z = 0; z < K; z++) { if (z && z > __builtin_popcount(us)) break; bool ok = true; for (int i = cl; i < n; i++) ok &= c[i] != z; if (!ok) continue; c[n] = z; w.a[w.m++] = z; self(self, cl, n + 1, us | 1u << z); w.m--; }
            }; go2(go2, 0, o, below(o)); }
    }
};
// ---- updates of the tree
template <class F> static void tasks(size_t n, F f, bool small = false, size_t step = 1) { std::atomic<size_t> at{0}; parallel([&](int th) { for (size_t i; (i = at.fetch_add(step)) < n;) for (size_t j = i; j < std::min(n, i + step); j++) f(j, th); }, small || n < 2); }
// goes through the windows of a chunk in order, with all beginnings of windows of the tree N that end at the same place; windows that contain one of N are left out
struct Pass {
    const Tree* N = nullptr; Builder B; std::vector<El> stack = std::vector<El>(1 << 12); std::vector<u16> al = std::vector<u16>(1 << 12); Lim lim; bool lost = false; int mode = 0; const u128 *x = nullptr, *xe = nullptr; u128* list = nullptr; size_t kept = 0; bool flag = false;       // mode 0: only look, 1: build, 2: list
    void out(u128 k, bool isnew) { kept++; if (mode == 1) { while (x < xe && *x < k) B.add(*x++, true); B.add(k, isnew); } else if (mode == 2) *list++ = k; }
    static inline El next(El e, int j) { return child(e, std::min<int>(j, (e >> 54 & 15) + 1)); }
    // beginnings that end after the first d letters of k; -1: a window of N is complete. self: the window itself does not count
    int enter(u128 k, int d, bool self, int& h) {
        h = open_of(k); int n = 0; El* e = stack.data(); if (!self && N->root[h]) e[n++] = N->root[h];
        for (int i = 0; i < d; i++) { const int j = letter(k, i); int o = 0; for (int z = 0; z < n; z++) { const Mask m = expand(e[z], lim); if (m.d >> j & 1) return -1; if (m.a >> j & 1) e[o++] = next(e[z], j); } n = o; h += j ? 1 : -1; if (h < W && N->root[h]) e[n++] = N->root[h]; }
        return n;
    }
    void rec(const u32* l, int s, u32 mask, u128 path, int d, int h, El* e, int n) {
        u32 D = 0; u16* a = al.data() + (e - stack.data()); for (int i = 0; i < n; i++) { const Mask m = expand(e[i], lim); a[i] = m.a; D |= m.d; } El* t = e + n; const u64 base = *(const u64*)l;
        for (u32 q = mask; q; q &= q - 1, s++) {
            const int j = __builtin_ctz(q); if (D >> j & 1) { lost = true; if (!mode) return; continue; } const u32 v = l[s] ^ FLIP; const u128 k = put(path, d, j); if (!(v & LETTERS)) { out(k | (u32)(d + 1), flag && !(v >> 22 & 31)); continue; }
            const int g = h + (j ? 1 : -1); int o = 0; for (int i = 0; i < n; i++) if (a[i] >> j & 1) t[o++] = next(e[i], j); if (g < W && N->root[g]) t[o++] = N->root[g];
            const u64 at = base + (v >> 14 & 255); rec(MEM + (at & ~15ull), at & 15, v & LETTERS, k, d + 1, g, t, o); if (lost && !mode) return;
        }
    }
    void chunk(const Chunk& c, int D, bool self, int how) {
        mode = how; lost = false; kept = 0; lim = limits(NONE, NONE); int h; const int n = enter(unprefix(c.pre, D), D, self, h); if (n < 0) { lost = true; return; } rec(c.line, 2, c.mask, unprefix(c.pre, D), D, h, stack.data(), n);
    }
    bool contains(u128 k, bool self) { lim = limits(NONE, NONE); int h; const int m = len_of(k); if (!self) return enter(k, m, false, h) < 0; return enter(k, m, true, h) < 0; }
};
static std::vector<Pass*> pass; static Tree EMPTY;
template <class K_> static bool less_(const K_& a, const K_& b) { return a < b; }
// sorts what the threads hold in parts[t] into out
template <class K_> static void sort_parts(std::vector<std::vector<K_>>& parts, Big<K_>& out, bool unique_) {
    size_t n = 0; for (auto& p : parts) n += p.size(); const bool small = n < 30000; const int B = small ? 1 : (int)std::min<size_t>(std::max<size_t>(THREADS * 16, n >> 16), 20000); std::vector<K_> cut, smp;
    if (B > 1) { const size_t every = std::max<size_t>(1, n / ((size_t)B * 32)); size_t left = every / 2; for (auto& p : parts) { size_t i = left; for (; i < p.size(); i += every) smp.push_back(p[i]); left = i - p.size(); } std::sort(smp.begin(), smp.end()); for (int b = 1; b < B; b++) cut.push_back(smp[smp.size() * b / B]); }
    auto where = [&](const K_& k) { return B == 1 ? 0 : (int)(std::upper_bound(cut.begin(), cut.end(), k) - cut.begin()); };
    const size_t np = parts.size(); std::vector<std::vector<size_t>> c(np, std::vector<size_t>(B, 0)); std::vector<std::vector<u16>> id(np);
    tasks(np, [&](size_t t, int) { id[t].resize(parts[t].size()); size_t i = 0; for (const K_& k : parts[t]) { const int b = where(k); id[t][i++] = b; c[t][b]++; } }, small);
    std::vector<size_t> at(B + 1, 0); { size_t s = 0; for (int b = 0; b < B; b++) { at[b] = s; for (size_t t = 0; t < np; t++) { const size_t x = c[t][b]; c[t][b] = s; s += x; } } at[B] = s; } Big<K_> tmp; tmp.alloc(n);
    tasks(np, [&](size_t t, int) { size_t i = 0; auto& cc = c[t]; for (const K_& k : parts[t]) tmp[cc[id[t][i++]]++] = k; std::vector<K_>().swap(parts[t]); std::vector<u16>().swap(id[t]); }, small);
    std::vector<size_t> len(B, 0); tasks(B, [&](size_t b, int) { K_* p = tmp.p + at[b]; const size_t m = at[b + 1] - at[b]; std::sort(p, p + m); len[b] = unique_ ? std::unique(p, p + m) - p : m; }, small);
    std::vector<size_t> to(B + 1, 0); for (int b = 0; b < B; b++) to[b + 1] = to[b] + len[b]; out.alloc(to[B]); tasks(B, [&](size_t b, int) { memcpy(out.p + to[b], tmp.p + at[b], len[b] * sizeof(K_)); }, small);
}
struct Group { u64 pre; size_t lo, hi; };
static inline bool begins(u128 a, u128 b) { return len_of(a) <= len_of(b) && common(a, b) >= len_of(a); }        // b begins with a
// drops windows that begin with another one (sorted list), and cuts the list into groups with the same first D letters
static void groups(Big<u128>& k, int D, std::vector<Group>& g, std::vector<Short>& sh, bool isnew) {
    const size_t n = k.n; const int P = n < 30000 ? 1 : THREADS * 4; std::vector<std::vector<Group>> gs(P); std::vector<std::vector<Short>> ss(P); auto start = [&](int i) { size_t a = n * i / P; while (a > 0 && a < n && prefix(k[a], D) == prefix(k[a - 1], D)) a++; return a; };
    tasks(P, [&](size_t i, int) {
        size_t a = start(i), z = start(i + 1); if (a >= z) return; u128 last = 0; bool any = false;
        // a short window at the front of this part may be the beginning of the first ones here
        for (int l = 0; l < std::min(D, len_of(k[a])) && !any; l++) { const u128 c = (l ? k[a] >> (124 - 4 * l) << (124 - 4 * l) : (u128)open_of(k[a]) << 124) | (u32)l; const u128* f = std::lower_bound(k.p, k.p + a, c); if (f < k.p + a && *f == c) last = c, any = true; }
        size_t o = a; for (size_t j = a; j < z;) {
            const u64 p = prefix(k[j], D); const size_t lo = o; for (; j < z && prefix(k[j], D) == p; j++) { if (any && begins(last, k[j])) continue; last = k[j]; any = true; if (len_of(k[j]) <= D) ss[i].push_back({k[j], isnew}); else k[o++] = k[j]; } if (o > lo) gs[i].push_back({p, lo, o});
        }
    }, P == 1);
    for (auto& x : gs) g.insert(g.end(), x.begin(), x.end()); for (auto& x : ss) sh.insert(sh.end(), x.begin(), x.end());
}
static void build(Tree& X, const Big<u128>& k, const std::vector<Group>& g, bool isnew) {
    X.ch.resize(g.size()); tasks(g.size(), [&](size_t i, int th) { Builder& B = pass[th]->B; B.start(X.D); for (size_t j = g[i].lo; j < g[i].hi; j++) B.add(k[j], isnew); X.ch[i].pre = g[i].pre; B.finish(X.ch[i], th); }, k.n < 5000, 4); X.crown();
}
struct Change { size_t fresh = 0, kept = 0, gone = 0, rebuilt = 0; double t[4] = {}; };
static FILE* order_file = nullptr; static u64 order_n = 0;
// adds the windows in k (sorted, none contains a stored one) and drops those that contain a smaller one, here and in the tree
static Change update(Big<u128>& k) {
    Change c; c.fresh = k.n; double t0 = now(); auto lap = [&](int i) { double t = now(); c.t[i] += t - t0; t0 = t; }; static Tree N; N.clear(); N.D = T.D; const int D = T.D; std::vector<Group> g; groups(k, D, g, N.sh, true); build(N, k, g, true); lap(0);
    // new windows that contain a smaller new one
    const bool small = k.n < 5000; tasks(g.size(), [&](size_t i, int th) { Pass& p = *pass[th]; p.N = &N; p.list = k.p + g[i].lo; p.chunk(N.ch[i], D, true, 2); g[i].hi = g[i].lo + p.kept; }, small, 4); std::vector<Short> sh; { Pass& p = *pass[0]; p.N = &N; for (auto& s : N.sh) if (!p.contains(s.k, true)) sh.push_back(s); }
    for (auto& x : g) c.kept += x.hi - x.lo; c.kept += sh.size(); lap(1);
    if (order_file) { std::vector<u64> v; auto w = [&](u128 x) { v.push_back(old_rank(decode(x))); if (v.size() == 1 << 16) { fwrite(v.data(), 8, v.size(), order_file); order_n += v.size(); v.clear(); } }; for (auto& s : sh) w(s.k); for (auto& x : g) for (size_t j = x.lo; j < x.hi; j++) w(k[j]); fwrite(v.data(), 8, v.size(), order_file); order_n += v.size(); }
    // the tree without the windows that contain a new one, together with the new ones
    struct Job { int old; size_t g; u32 n; }; std::vector<Job> job; { size_t i = 0, j = 0; while (i < T.ch.size() || j < g.size()) { if (j < g.size() && g[j].lo == g[j].hi) { j++; continue; } const bool a = i < T.ch.size() && (j == g.size() || T.ch[i].pre <= g[j].pre), b = j < g.size() && (i == T.ch.size() || g[j].pre <= T.ch[i].pre); job.push_back({a ? (int)i : -1, b ? j : ~(size_t)0, 0}); i += a; j += b; } }
    std::vector<Chunk> nc(job.size()); std::atomic<size_t> gone{0}, rebuilt{0}; const bool tiny = k.n + T.n < 5000;
    tasks(job.size(), [&](size_t i, int th) {
        const Job& q = job[i]; Pass& p = *pass[th]; p.N = &N; Chunk& to = nc[i]; Chunk* from = q.old < 0 ? nullptr : &T.ch[q.old]; const bool add = q.g != ~(size_t)0; p.x = add ? k.p + g[q.g].lo : nullptr; p.xe = add ? k.p + g[q.g].hi : nullptr;
        if (from && !add) { p.chunk(*from, D, false, 0); if (!p.lost) { to = *from; if (to.nrem != NONE) { auto old = [](u32& v) { v = (v & ~(31u << 22)) | 15u << 22; }; u32* m = MEM + to.at; for (u32 a = 0; a < to.words; a += 16) for (int b = 2; b < 16; b++) old(m[a + b]); for (int b = 2; b < 16; b++) old(to.line[b]); to.nrem = NONE; } return; } }
        rebuilt++; p.B.start(D); size_t was = 0; if (from) { was = from->n; p.chunk(*from, D, false, 1); gone += was - p.kept; } while (p.x < p.xe) p.B.add(*p.x++, true); to.pre = from ? from->pre : g[q.g].pre; if (p.B.n) p.B.finish(to, th); if (from) arena.release(from->at, from->words);
    }, tiny, 4);
    { Pass& p = *pass[0]; p.N = &N; std::vector<Short> o; size_t j = 0; for (auto& s : T.sh) { while (j < sh.size() && sh[j].k < s.k) o.push_back(sh[j++]); if (p.contains(s.k, false)) gone++; else o.push_back({s.k, false}); } while (j < sh.size()) o.push_back(sh[j++]); T.sh.swap(o); }
    size_t o = 0; for (auto& x : nc) if (x.n) nc[o++] = x; nc.resize(o); T.ch.swap(nc); c.gone = gone; c.rebuilt = rebuilt; lap(2); T.crown(); N.clear(); lap(3); return c;
}
// all windows of the tree, in order: f(place in the list, window)
template <class F> static void each(F f) {
    std::vector<size_t> at(T.ch.size() + 1, T.sh.size()); for (size_t i = 0; i < T.ch.size(); i++) at[i + 1] = at[i] + T.ch[i].n; for (size_t i = 0; i < T.sh.size(); i++) f(i, T.sh[i].k);
    tasks(T.ch.size(), [&](size_t i, int th) { Pass& p = *pass[th]; p.N = &EMPTY; std::vector<u128> v(T.ch[i].n); p.list = v.data(); p.chunk(T.ch[i], T.D, false, 2); for (size_t j = 0; j < v.size(); j++) f(at[i] + j, v[j]); }, T.n < 5000);
}
// one letter more in the chunks
static void deeper() {
    const int D = T.D; std::vector<std::vector<Chunk>> nc(T.ch.size()); std::vector<std::vector<Short>> ns(T.ch.size());
    tasks(T.ch.size(), [&](size_t i, int th) { Pass& p = *pass[th]; p.N = &EMPTY; std::vector<u128> v(T.ch[i].n); p.list = v.data(); p.chunk(T.ch[i], D, false, 2); for (size_t a = 0; a < v.size();) { if (len_of(v[a]) <= D + 1) { ns[i].push_back({v[a++], false}); continue; } const u64 pre = prefix(v[a], D + 1); p.B.start(D + 1); for (; a < v.size() && prefix(v[a], D + 1) == pre; a++) p.B.add(v[a], false); nc[i].emplace_back(); nc[i].back().pre = pre; p.B.finish(nc[i].back(), th); } arena.release(T.ch[i].at, T.ch[i].words); }, T.n < 5000);
    std::vector<Chunk> c; for (auto& x : nc) c.insert(c.end(), x.begin(), x.end()); T.ch.swap(c); for (auto& x : ns) T.sh.insert(T.sh.end(), x.begin(), x.end()); std::sort(T.sh.begin(), T.sh.end(), [](const Short& a, const Short& b) { return a.k < b.k; }); if (T.top_words) arena.release(T.top_at, T.top_words); T.top_words = 0; T.D = D + 1; T.crown();
}
static void save(const char* f) {
    if (!build_tables(M)) { printf("numbers too large for %s\n", f); return; } std::vector<std::vector<u64>> v(256); { std::vector<std::mutex> mu(256); Big<u64> a; a.alloc(T.n); each([&](size_t i, u128 k) { a[i] = old_rank(decode(k)); }); const size_t P = 256; tasks(P, [&](size_t i, int) { v[i].assign(a.p + T.n * i / P, a.p + T.n * (i + 1) / P); }); }
    Big<u64> s; sort_parts(v, s, false); FILE* o = fopen(f, "wb"); if (!o) { printf("cannot write %s\n", f); return; } u64 h[8] = {(u64)W, (u64)K, (u64)M, (u64)SA, (u64)SB, (u64)SMAX, 99, s.n}; bool ok = fwrite(h, 8, 8, o) == 8 && fwrite(s.p, 8, s.n, o) == s.n; ok = !fclose(o) && ok; printf("%s: %zu windows%s\n", f, s.n, ok ? "" : ", FAILED");
}
static void setup(int smax) {
    SMAX = smax; CTX = SB; WC = SA; WO = SA + SB; M = 0; for (int o = 0; o < W; o++) for (int r = 0; r < W; r++) for (int up = 0; up <= 60; up++) { int down = o + up - r; if (down >= 0 && CTX * o + WO * up + WC * down <= SMAX) M = std::max(M, up + down); } if (M > MAXM) die("windows too long");
}
static size_t resident() { FILE* f = fopen("/proc/self/statm", "r"); long a = 0, b = 0; if (f) { if (fscanf(f, "%ld %ld", &a, &b) != 2) b = 0; fclose(f); } return (size_t)b * sysconf(_SC_PAGESIZE); }
#ifndef NO_MAIN
int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: tree <omega> <C> <threads> board=N | ends=M | size=A,B,S  [from=S0] [load=FILE] [save=FILE] [order=FILE] [log=0/1/2] [numa=1] [seg=LG]\n"); return 2; }
    now(); W = atoi(argv[1]); K = atoi(argv[2]) - 1; THREADS = atoi(argv[3]); int last = 0, from = 0, logs = 1; const char *load = nullptr, *savef = nullptr, *order = nullptr;
    for (int i = 4; i < argc; i++) { const char* a = argv[i]; auto val = [&](const char* k) { size_t n = strlen(k); return strncmp(a, k, n) ? nullptr : a + n; }; const char* v;
        if ((v = val("board="))) SA = 0, SB = 1, last = atoi(v) - 1; else if ((v = val("ends="))) SA = 1, SB = 0, last = atoi(v); else if ((v = val("size="))) { if (sscanf(v, "%d,%d,%d", &SA, &SB, &last) != 3) die("size=A,B,S"); }
        else if ((v = val("from="))) from = atoi(v); else if ((v = val("load="))) load = v; else if ((v = val("save="))) savef = v; else if ((v = val("order="))) order = v; else if ((v = val("log="))) logs = atoi(v); else if ((v = val("seg="))) arena.lg = atoi(v);
        else if ((v = val("numa="))) { unsigned long mask[16]; memset(mask, 0xFF, sizeof mask); unsigned long have[16] = {}; int mode; if (syscall(SYS_get_mempolicy, &mode, have, 1024, 0, 4 /* allowed nodes */) == 0) syscall(SYS_set_mempolicy, 3 /* interleave */, have, 1024); }
        else { fprintf(stderr, "unknown option %s\n", a); return 2; } }
    if (W < 2 || W > MAXW || K < W || K > MAXK || THREADS < 1) die("sizes out of range"); setvbuf(stdout, nullptr, _IOLBF, 0); arena.open(); std::vector<Walk*> walk; for (int i = 0; i < THREADS; i++) walk.push_back(new Walk), pass.push_back(new Pass); T.clear(); EMPTY.clear();
    setup(last); const int top_m = M; if (order) { if (!build_tables(top_m)) die("numbers too large for order="); order_file = fopen(order, "wb"); u64 h[8] = {}; fwrite(h, 8, 8, order_file); }
    if (!from) from = last;
    if (load) { FILE* in = fopen(load, "rb"); u64 h[8]; if (!in || fread(h, 8, 8, in) != 8 || h[0] != (u64)W || h[1] != (u64)K || h[3] != (u64)SA || h[4] != (u64)SB || (int)h[5] > last) die("load: other sizes"); if (!build_tables(h[2])) die("load"); Big<u64> a; a.alloc(h[7]); if (fread(a.p, 8, a.n, in) != a.n) die("load: short file"); fclose(in);
        const size_t P = THREADS * 4; std::vector<std::vector<u128>> v(P); tasks(P, [&](size_t i, int) { for (size_t j = a.n * i / P; j < a.n * (i + 1) / P; j++) { Word w; old_unrank(a[j], w); v[i].push_back(encode(w)); } }); Big<u128> k; sort_parts(v, k, true); setup(h[5]); T.D = 1; std::vector<Group> g; groups(k, 1, g, T.sh, false); build(T, k, g, false); from = SMAX + 1; if (order) build_tables(top_m); printf("%s: %zu windows, %.1fs\n", load, T.n, now()); if (last < from) from = last, setup(last); }
    bool won = false; double tw = 0, ts = 0, tu[4] = {}; int rounds = 0; u64 emitted = 0; Stat total;
    for (int s = from; s <= last && !won; s++) {
        setup(s); while (T.ch.size() && T.n / T.ch.size() > 2000 && T.D < 12) deeper(); bool full = true;
        for (int r = 1;; r++) {
            rounds++; int depth = 0; if (THREADS > 1) for (depth = 1; depth <= T.D && T.top.nodes[depth] < 100ull * THREADS; depth++) ; double t0 = now(); ticket = 0; parallel([&](int th) { walk[th]->run(full, depth); }); if (full) walk[0]->immediate(s == from && !load ? 0 : s, s); double t1 = now(); tw += t1 - t0; Stat st; for (auto w : walk) st.add(w->st); total.add(st); emitted += st.emit;
            std::vector<std::vector<u128>> v(THREADS); std::atomic<bool> win{false}; parallel([&](int th) { auto& o = walk[th]->out; const size_t n = o.size(); if (full) { Pass& p = *pass[th]; p.N = &T; size_t z = 0; for (size_t i = 0; i < n; i++) if (!T.n || th || !p.contains(o[i], false)) o[z++] = o[i]; o.resize(z); } v[th].swap(o); const size_t m = v[th].size(); v[th].resize(2 * m); for (size_t i = 0; i < m; i++) { if (!len_of(v[th][i])) win = true; v[th][m + i] = encode(mirror(decode(v[th][i]))); } });
            if (win) { won = true; break; } Big<u128> k; sort_parts(v, k, true); double t2 = now(); ts += t2 - t1; if (!k.n) break; Change c = update(k); for (int i = 0; i < 4; i++) tu[i] += c.t[i]; full = false;
            if (logs > 1) printf("  size %d round %d: new %zu, kept %zu, older ones dropped %zu, now %zu | %zu of %zu chunks rebuilt | walk %.2fs sort %.2fs update %.2fs | %.1fs, %.2f GB | pre %.3g rec %.3g (open %.3g) letters %.3g expand %.3g + %.3g found %.3g\n", s, r, c.fresh, c.kept, c.gone, T.n, c.rebuilt, T.ch.size(), t1 - t0, t2 - t1, now() - t2, now(), resident() / 1e9, (double)st.pre, (double)st.rec, (double)st.open, (double)st.tries, (double)st.exp, (double)st.bare, (double)st.emit);
        }
        if (logs) printf("size %d: %zu windows%s, %d rounds, %.2fs, %.2f GB (tree %.2f GB, %zu chunks of %d letters)\n", s, T.n, won ? " WIN" : "", rounds, now(), resident() / 1e9, arena.used * 4 / 1e9, T.ch.size(), T.D);
    }
    std::atomic<u64> by[32] = {}; each([&](size_t, u128 k) { by[len_of(k)]++; }); printf("Builder %s | %zu windows:", won ? "WINS" : "LOSES", T.n); for (int i = 0; i < 32; i++) if (by[i]) printf(" %d:%llu", i, (unsigned long long)by[i]);
    printf(" | %d rounds, %llu found, %.2fs: walk %.2f sort %.2f new tree %.2f its tidy %.2f merge %.2f top %.2f\n", rounds, (unsigned long long)emitted, now(), tw, ts, tu[0], tu[1], tu[2], tu[3]);
    printf("walk: pre %.3g rec %.3g (open %.3g) letters %.3g expand %.3g + %.3g\n", (double)total.pre, (double)total.rec, (double)total.open, (double)total.tries, (double)total.exp, (double)total.bare);
    if (order_file) { u64 h[8] = {(u64)W, (u64)K, (u64)top_m, (u64)SA, (u64)SB, (u64)last, 99, order_n}; fseek(order_file, 0, SEEK_SET); fwrite(h, 8, 8, order_file); fclose(order_file); } if (savef) save(savef); return 0;
}
#endif
