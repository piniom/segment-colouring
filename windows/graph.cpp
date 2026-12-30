// Winning windows for Builder, kept as a graph in which equal endings exist only once. Same question, same rules and same answers as tree.cpp and win3.cpp, another engine.
//
// A board is a word of letters, read from left to right: 0 = the oldest open interval ends, r = an interval begins whose colour is the
// r-th of the closed colours (most recently opened first), the last number = it has a new colour. A window is the part of a board between
// two cuts; the intervals open at its left cut are known with their colours. A window wins if some insert x leads, for every colour the
// Algorithm can answer, to a board that contains a stored window. Only the smallest winning windows are kept, with their mirror images.
//
// 1. A set of windows is a graph: a node stands for a set of endings, equal sets are one node. A billion windows are a few million nodes.
// 2. The walk goes over all boards from left to right. What can still happen depends only on the beginnings of stored windows that end here
//    (nodes, each with the colours of x it is good for) and on a few numbers. The answer, the set of all winning endings, is again a node.
//    It is remembered, so every situation is looked at once.
// 3. Everything else works on nodes too: union, "leave out what contains a smaller window", mirror images. No window is ever written down.
//
// A round = one walk over all boards that can use a window found in the round before + an update of the graph.
// Needs a processor with AVX-512. Notes, commands and test numbers: GRAPH.md
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/syscall.h>
#include <linux/futex.h>
#endif
#include <immintrin.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#ifndef MADV_HUGEPAGE                                         // not Linux
#define MADV_HUGEPAGE MADV_NORMAL
#define MADV_NOHUGEPAGE MADV_NORMAL
#endif
using u128 = unsigned __int128; using u64 = uint64_t; using i64 = int64_t; using u32 = uint32_t; using i32 = int32_t; using u16 = uint16_t; using i16 = int16_t; using u8 = uint8_t; using i8 = int8_t;
static constexpr int MAXW = 10, MAXK = 15, MAXM = 31, NONE = 99;
static int W, K, M, THREADS = 1, SA = 1, SB = 0, SMAX, CTX, WO, WC, WL;   // clique size, colours, letters, threads, size = SA * end points + SB * intervals <= SMAX; size of an open interval at the left cut, of a left end, of a right end, of the larger one
#define INL inline __attribute__((always_inline))
static inline u32 below(int i) { return (1u << i) - 1; }
static double now() { static auto t0 = std::chrono::steady_clock::now(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
static void die(const char* s) { fprintf(stderr, "%s\n", s); exit(2); }
// The threads stay alive between two pieces of work: they look for new work for a short while, then they sleep
static struct Pool {
    struct alignas(64) Seat { std::atomic<u32> turn{0}, asleep{0}; }; Seat* seat = nullptr; void (*job)(void*, int) = nullptr; void* what = nullptr; alignas(64) std::atomic<int> left{0}; std::atomic<u32> waits{0}; int n = 1;
#ifdef __linux__
    static void sleep(std::atomic<u32>& a, u32 v) { syscall(SYS_futex, (u32*)&a, FUTEX_WAIT_PRIVATE, v, nullptr, nullptr, 0); } static void wake(std::atomic<u32>& a) { syscall(SYS_futex, (u32*)&a, FUTEX_WAKE_PRIVATE, 1, nullptr, nullptr, 0); }
#else
    static void sleep(std::atomic<u32>& a, u32 v) { if (a.load() == v) usleep(50); } static void wake(std::atomic<u32>&) {}
#endif
    void work(int i) {
        Seat& s = seat[i]; for (u32 seen = 0;;) {
            for (int k = 0; k < 2000 && s.turn.load(std::memory_order_acquire) == seen; k++) _mm_pause(); while (s.turn.load() == seen) { s.asleep = 1; if (s.turn.load() == seen) sleep(s.turn, seen); s.asleep = 0; }
            seen = s.turn.load(std::memory_order_acquire); job(what, i); if (left.fetch_sub(1) == 1 && waits.load()) { waits = 0; wake(waits); }
        }
    }
    void open(int m) { n = m; seat = new Seat[m]; for (int i = 1; i < m; i++) std::thread([this, i] { work(i); }).detach(); }
    void run(int m, void (*f)(void*, int), void* w) {         // f(w, i) for i < m
        job = f; what = w; left = m - 1; for (int i = 1; i < m; i++) { Seat& s = seat[i]; s.turn.fetch_add(1); if (s.asleep.load()) wake(s.turn); } f(w, 0);
        for (int k = 0; k < 2000 && left.load(std::memory_order_acquire); k++) _mm_pause(); while (left.load()) { waits = 1; if (left.load()) sleep(waits, 1); waits = 0; }
    }
} pool;
// f(thread) on all threads, or f(0) alone for small work
template <class F> static void parallel(F f, bool small = false, int most = 1 << 20) { const int m = std::min(THREADS, most); if (small || m < 2) { f(0); return; } pool.run(m, [](void* w, int i) { (*(F*)w)(i); }, &f); }
// f(i, thread) for all i < n, step of them at a time
template <class F> static void tasks(size_t n, F f, bool small = false, size_t step = 1) { std::atomic<size_t> at{0}; parallel([&](int th) { for (size_t i; (i = at.fetch_add(step)) < n;) for (size_t j = i; j < std::min(n, i + step); j++) f(j, th); }, small || n < 2); }
// ---- windows as numbers: 4 bits for the intervals open at the left cut, 4 bits per letter. With at most 14 colours the places after the last letter hold 15 (up to 31 letters), with 15 colours the last 5 bits hold the number of letters (up to 28)
struct Word { int o = 0, m = 0; i8 a[MAXM + 8]; };            // with colour names: 0..o-1 are open at the left cut (oldest first), -1 = right end
static inline int open_of(u128 k) { return (int)(k >> 124); }
static inline int letter(u128 k, int i) { return (int)(k >> (120 - 4 * i)) & 15; }
static inline int len_of(u128 k) { if (K > 14) return (int)((u64)k & 31); int n = MAXM; while (n && letter(k, n - 1) == 15) n--; return n; }
static inline u128 ends_at(u128 k, int m) { return k | (K > 14 ? (u128)m : ((u128)1 << 4 * (MAXM - m)) - 1); }      // a number with m letters is complete
static inline u128 put(u128 k, int i, int r) { return k | (u128)r << (120 - 4 * i); }
static inline int common(u128 a, u128 b) { u128 x = a ^ b; u64 h = x >> 64; int z = h ? __builtin_clzll(h) : (u64)x ? 64 + __builtin_clzll((u64)x) : 128; return z / 4 - 1; }     // equal letters at the front, -1: other left cut
static Word decode(u128 k) {
    Word w; w.o = open_of(k); w.m = len_of(k); u8 L[MAXK + 4]; int u = w.o, h = w.o; for (int i = 0; i < u; i++) L[i] = u - 1 - i;
    for (int i = 0; i < w.m; i++) { int r = letter(k, i); if (!r) { w.a[i] = -1; h--; continue; } int at = h + r - 1, c = at < u ? L[at] : u; if (at >= u) u++; for (int j = at; j > 0; j--) L[j] = L[j - 1]; L[0] = c; h++; w.a[i] = c; }
    return w;
}
static u128 encode(const Word& w) {                           // other colours may have any names below 32
    u8 L[40]; int u = w.o, h = w.o; for (int i = 0; i < u; i++) L[i] = u - 1 - i; u128 k = ends_at((u128)w.o << 124, w.m);
    for (int i = 0; i < w.m; i++) { if (w.a[i] < 0) { h--; continue; } int at = h; while (at < u && L[at] != w.a[i]) at++; k = put(k, i, at - h + 1); if (at == u) u++; for (int j = at; j > 0; j--) L[j] = L[j - 1]; L[0] = w.a[i]; h++; }
    return k;
}
static Word mirror(const Word& w) {
    u8 q[MAXM + MAXW]; int cl = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i; i8 end[MAXM + 8]; for (int i = 0; i < w.m; i++) if (w.a[i] < 0) end[i] = q[cl++]; else { q[n++] = w.a[i]; end[i] = -1; }
    int nm[32], u = 0; std::fill(nm, nm + 32, -1); Word r; r.o = n - cl; r.m = w.m; for (int i = n - 1; i >= cl; i--) nm[q[i]] = u++;
    for (int i = w.m - 1, j = 0; i >= 0; i--, j++) { if (end[i] < 0) r.a[j] = -1; else { if (nm[(int)end[i]] < 0) nm[(int)end[i]] = u++; r.a[j] = nm[(int)end[i]]; } }
    return r;
}
static std::string text(const Word& w) { std::string s; u8 q[MAXM + MAXW]; int cl = 0, n = w.o; for (int i = 0; i < n; i++) { q[i] = i; s += (char)('A' + i); } s += '['; for (int i = 0; i < w.m; i++) if (w.a[i] < 0) s += (char)('a' + q[cl++]); else { q[n++] = w.a[i]; s += (char)('A' + w.a[i]); } s += ']'; for (; cl < n; cl++) s += (char)('a' + q[cl]); return s; }
// the numbering of the files of win2.cpp and win3.cpp (colours by first appearance)
struct Off { u64 close, one; };
static u64 cnt_[MAXW + 2][MAXK + 2][MAXM + 2]; static Off off_[MAXW + 2][MAXK + 2][MAXM + 2]; static u64 root_[MAXW + 2]; static int file_m = -1;
// how many words of at most m letters there are for a left cut with o open intervals (with or without the shorter ones), without overflow
static long double words(int m, bool shorter) {
    static long double c[2][MAXW + 2][MAXK + 2]; for (auto& x : c[0]) for (auto& y : x) y = 1; for (int l = 1; l <= m; l++) for (int h = 0; h <= W; h++) for (int u = h; u <= K; u++) { auto& p = c[(l - 1) & 1]; c[l & 1][h][u] = (shorter ? 1 : 0) + (h ? p[h - 1][u] : 0) + (h < W ? (u - h) * p[h + 1][u] + (u < K ? p[h + 1][u + 1] : 0) : 0); }
    long double s = 0; for (int o = 0; o < W; o++) s += c[m & 1][o][o]; return s;
}
static bool build_tables(int m) {
    if (file_m == m) return true; if (words(m, false) > 2.8e17L) return false; for (int h = 0; h <= W; h++) for (int u = 0; u <= K; u++) cnt_[h][u][0] = 1;      // < 2^58; states that no word reaches may overflow
    for (int r = 1; r <= m; r++) for (int h = 0; h <= W; h++) for (int u = h; u <= K; u++) {
        u64 c = h ? cnt_[h - 1][u][r - 1] : 0, o = h < W ? cnt_[h + 1][u][r - 1] : 0; off_[h][u][r] = {c, o}; cnt_[h][u][r] = c + (h < W ? (u - h) * o + (u < K ? cnt_[h + 1][u + 1][r - 1] : 0) : 0);
    }
    u64 at = 0; for (int h = 0; h < W; h++) { root_[h] = at; at += cnt_[h][h][m]; } root_[W] = at; file_m = m; return true;
}
static u64 old_rank(const Word& w) {
    int nm[32], u = 0; std::fill(nm, nm + 32, -1); u8 q[MAXM + MAXW]; int cl = 0, n = w.o, h = w.o; for (int i = 0; i < n; i++) { q[i] = i; nm[i] = u++; } u32 open = below(n); u64 v = root_[w.o];
    for (int i = 0; i < w.m; i++) { if (w.a[i] < 0) { open &= ~(1u << nm[q[cl++]]); h--; continue; } const Off& f = off_[h][u][file_m - i]; int c = w.a[i], j; if (nm[c] < 0) { j = u - h; nm[c] = u++; } else j = __builtin_popcount(~open & below(nm[c])); v += f.close + j * f.one; open |= 1u << nm[c]; q[n++] = c; h++; }
    return v << 5 | w.m;
}
// ---- sets of windows as graphs. A set is a node: 16 numbers of 4 bits, one per letter: 0 = with this letter a window of the set is complete, 15 = no window goes on like
// this, else 1 + the least size that is still needed after it (at most 14); a new colour of the window stands for every colour that is not in it, so its number is repeated for
// all higher letters. The children of a node (only those that go on) lie side by side and form a block; every block exists only once, so equal endings share their memory and
// two sets are equal if and only if node and place are equal.
// A block at place p: node i of it is M8[p + i], the place of its children is M4[2p - 1 - i]. With at most 14 colours the letters 14 and 15 do not occur; their 8 bits in v
// are the upper bits of the place then, so a place has 40 bits
struct Res { u64 v; u32 p; bool none() const { return v == ~0ull; } bool eps() const { return p == ~0u; } bool pend() const { return p == ~1u; } bool busy() const { return p == ~2u; } bool operator==(const Res& o) const { return v == o.v && p == o.p; } };
static constexpr int FULL = 4; static constexpr Res NONE_{~0ull, 0}, EPS{0, ~0u}, PEND{0, ~1u}, BUSY{0, ~2u}; static constexpr int SHARE = 5;      // no window; only the window that ends here; another thread works on it, as an answer and in the memo. Sets with at least SHARE letters to go are marked while a thread works on them
static u64* M8; static u32* M4; static std::atomic<int> stop{0};      // set when the time or the memory is used up: all searches come to an end at once, their answers are thrown away
static u64 HI = 0; static int TOPL = 15; static u32 LETTERS = 0xffff;       // the bits of v that belong to the place; highest letter; all letters
static void letters_for(int colours) { const bool wide = colours <= 14; HI = wide ? 0xffull << 56 : 0; TOPL = wide ? 13 : 15; LETTERS = below(TOPL + 1); }
static inline u64 at_(Res r) { return r.p | (r.v & HI) >> 24; }                 // place of the children
static inline int get_nib(u64 v, int j) { return v >> 4 * j & 15; }
static inline u32 inner_(u64 v) { const u64 s = 0x7777777777777777ull, f = ((((v ^ v >> 1) & s) + s) >> 3) & 0x1111111111111111ull; return (u32)_pext_u64(f, 0x1111111111111111ull) & LETTERS; }       // letters with a node below (numbers 1 to 14)
static inline u32 letters_of(int q) { return below(q + 2) & LETTERS; }      // letters of a node with q closed colours
static inline int next_q(int q, int j) { return q + (j == 0) - ((u32)(j - 1) < (u32)q); }
static inline int last_of(int q) { return std::min(q + 1, TOPL); }      // the letter for a new colour
static inline u64 smear(u64 v, int q) { const int t = q + 1; if (t >= 15) return v; return (v & ((1ull << 4 * (t + 1)) - 1)) | ((v >> 4 * t & 15) * 0x1111111111111111ull) << 4 * (t + 1); }
static inline int cap(int room) { return std::clamp(room + 1, 0, 14); }
static inline int least_of(Res r) {                           // the least size of a window of the set (a lower bound from 13 on)
    if (r.none()) return NONE; if (r.eps()) return 0; const u64 v = r.v | HI | 15, f = 0x0f0f0f0f0f0f0f0full; const __m128i y = _mm_cvtsi64_si128(v & f), z = _mm_cvtsi64_si128(v >> 4 & f), m = _mm_min_epu8(y, z);
    const int x = _mm_cvtsi128_si32(_mm_minpos_epu16(_mm_or_si128(_mm_min_epu8(m, _mm_srli_epi16(m, 8)), _mm_set_epi64x(-1, 0)))) & 255, c = r.v & 15; return std::min(x == 15 ? NONE : std::max(0, x - 1) + WO, c == 15 ? NONE : std::max(0, c - 1) + WC);
}
static inline u64 mix(u64 x) { x ^= x >> 32; x *= 0xd6e8feb86659fd93ull; x ^= x >> 29; x *= 0x9fb21c651e98df25ull; x ^= x >> 32; return x; }
static inline u64 mul_(u64 a, u64 b) { const u128 x = (u128)a * b; return (u64)x ^ (u64)(x >> 64); }
static inline u64 rol(u64 x, int k) { return x << k | x >> (64 - k); }
template <class A> static A* room(size_t bytes) { void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) die("no address space"); madvise(p, bytes, MADV_HUGEPAGE); return (A*)p; }
// all blocks; a table finds a block by its content
static struct Store {
    static constexpr u64 PIECE = 1 << 13; u64 WORDS = 0; struct alignas(64) Mine { u64 at = 0, end = 0, blocks = 0; }; u64 *space[2] = {}; int now_ = 0, most = 0; std::atomic<u64> top{8}; std::vector<Mine> mine; std::atomic<u64>* tab = nullptr; u64 mask = 0; int bits = 0;
    void open(int b, int m) { most = m; WORDS = HI ? 1ull << 36 : 1ull << 32; table(b); for (auto& s : space) s = room<u64>(WORDS * 8); mine.resize(THREADS); use(0); }
    void table(int b) { if (tab) munmap((void*)tab, 8ull << bits); bits = b; mask = (1ull << b) - 1; tab = room<std::atomic<u64>>(8ull << b); }      // an empty table
    void use(int i) { now_ = i; M8 = space[i]; M4 = (u32*)M8; top = 8; for (auto& m : mine) m.at = m.end = 0; }
    u64 blocks() const { u64 s = 0; for (auto& m : mine) s += m.blocks; return s; }
    static bool same(u64 p, int c, const u64* w, const u32* t) { for (int i = 0; i < c; i++) if (M8[p + i] != w[i] || M4[2 * p - 1 - i] != t[i]) return false; return true; }
    static constexpr u64 PLACE = (1ull << 40) - 1;
    u64 block(int c, const u64* w, const u32* t, int th) {
        u64 h = c; for (int i = 0; i < c; i++) h = mul_(h ^ w[i], 0x9e3779b97f4a7c15ull) + mul_(t[i] ^ rol(h, 23), 0xd6e8feb86659fd93ull); h = mix(h); const u64 tag = (h >> 45 << 5 | c) << 40; u64 i = h & mask; Mine& m = mine[th]; u64 p = 0;
        for (;; i = (i + 1) & mask) {
            u64 x = tab[i].load(std::memory_order_acquire); if (!x) {
                if (!p) { const u64 need = (c + 1) / 2 + c; if (m.at + need > m.end) { do m.at = top.fetch_add(PIECE), m.end = m.at + PIECE; while (m.at >> 32 != m.end >> 32); if (m.end > WORDS - 2 * PIECE) { stop = FULL; m.at = m.end = 0; return 8; } } p = m.at + (c + 1) / 2; for (int j = 0; j < c; j++) M8[p + j] = w[j], M4[2 * p - 1 - j] = t[j]; }
                if (tab[i].compare_exchange_strong(x, tag | p)) { m.at = p + c; if (!(++m.blocks & 1023) && blocks() > mask / 4 * 3) stop = FULL; return p; }
            }
            if (x >> 40 << 40 == tag && same(x & PLACE, c, w, t)) return x & PLACE;
        }
    }
} store;
static inline Res node(u64 p, int i) { return Res{M8[p + i], M4[2 * p - 1 - i]}; }
static inline Res kid(Res x, int j, int q) { return node(at_(x), __builtin_popcount(inner_(x.v) & below(std::min(j, q + 1)))); }       // the child for letter j (there must be one)
// the node with these children: r[j] = the set after letter j, for j <= q + 1
static Res make(int q, const Res* r, int th) {
    u64 nib = ~0ull, w[16]; u32 t[16]; int c = 0; const int e = last_of(q); for (int j = 0; j <= e; j++) { if (r[j].none()) continue; int x = 0; if (!r[j].eps()) { w[c] = r[j].v; t[c++] = r[j].p; x = std::min(least_of(r[j]) + 1, 14); } nib = (nib & ~(15ull << 4 * j)) | (u64)x << 4 * j; }
    if (nib == ~0ull) return NONE_; const u64 p = c ? store.block(c, w, t, th) : 0; return Res{(smear(nib, q) & ~HI) | (p >> 32) << 56, (u32)p};
}
// ---- what is known already: situation -> set. A line of 64 bytes has 8 places. "No window", by far the most frequent answer, takes one place, a set takes three: 0 to 2 or 3 to 5.
// What cost the least work to find goes when a line is full. The number of lines doubles while the search goes on if it is too small; answers whose line changes then are lost.
// Nobody locks anything: a place names its situation itself, a set has a check number, so whatever two threads leave behind in the same line, no one finds a wrong answer there
struct Key { u64 a, b; };
static struct Memo {
    enum { NOTHING = 1, WORKING = 2, SET = 3 };               // a place: bits 0-1 what, 2 took some work, 3-10 phase, 11-63 bits of the key
    static constexpr u64 NAME = ~2047ull; u64* line = nullptr; int most = 0, kind = 0; u64 phase = 0, widest = 0; std::atomic<u64> mask{0}, used_{0}; static thread_local u32 mine;
    enum Kind { WALK, FULL_WALK, FILTER, SELF, MIRROR, JOIN, COUNT, KINDS }; int last[KINDS];      // numbers of lines that the searches of every kind needed the last time
    void open(int b) { most = b; line = room<u64>(64ull << b); for (int& x : last) x = 14; } void close() { madvise((void*)line, 64ull << most, MADV_DONTNEED); }
    void start(Kind k) {                                      // forgets everything
        const u64 u = used_, l = mask + 1; widest = std::max(widest, l); if (phase) last[kind] = std::max(14, 63 - __builtin_clzll(l) - (u * 4 < l * 3)); kind = k; mask = (1ull << std::min(last[k], most)) - 1; used_ = 0;
        if (++phase == 256) { phase = 1; parallel([&](int th) { const u64 a = widest * th / THREADS, b = widest * (th + 1) / THREADS; memset((void*)(line + 8 * a), 0, 64 * (b - a)); }); }
    }
    void more() { const u64 u = used_.fetch_add(mine) + mine; mine = 0; u64 m = mask; if (u > m * 3 && m + 1 < 1ull << most) mask.compare_exchange_strong(m, 2 * m + 1); }
    u64* at(Key k) const { return line + 8 * (k.b & mask.load(std::memory_order_relaxed)); }
    void prefetch(Key k) const { _mm_prefetch((const char*)at(k), _MM_HINT_T0); }
    static u64 check(u64 v, u32 p, u64 a) { return mul_(v ^ a, (u64)p ^ 0x9e3779b97f4a7c15ull) >> 35 << 35; }
    INL bool find(Key k, Res& r) const {
        const u64* l = at(k); const __m512i x = _mm512_load_si512(l); const u32 e = _mm512_cmpeq_epi64_mask(_mm512_and_si512(x, _mm512_set1_epi64(~7ll)), _mm512_set1_epi64((k.a & NAME) | phase << 3)); if (!e) return false;
        alignas(64) u64 y[8]; _mm512_store_si512(y, x); const int i = __builtin_ctz(e); const u32 w = y[i] & 3; if (w == NOTHING) { r = NONE_; return true; } if (w == WORKING) { r = BUSY; return true; } if (i > 3) return false;
        const u64 v = y[i + 1], z = y[i + 2]; if (z >> 35 << 35 != check(v, (u32)z, k.a)) return false; r = Res{v, (u32)z}; return true;
    }
    void put(Key k, Res r, u32 use) {                         // use: 0..7
        const u32 w = r.none() ? NOTHING : r.busy() ? WORKING : SET; if (w != WORKING && (mine += w == SET ? 3 : 1) >= 4096) more();
        u64* l = at(k); const u64 name = (k.a & NAME) | phase << 3; const __m512i x = _mm512_load_si512(l), three = _mm512_set1_epi64(3); const u32 e = _mm512_cmpeq_epi64_mask(_mm512_and_si512(x, _mm512_set1_epi64(~7ll)), _mm512_set1_epi64(name)); int i = e ? __builtin_ctz(e) : -1; auto write = [&](int i, u64 z) { __atomic_store_n(l + i, z, __ATOMIC_RELEASE); };
        const u32 sets = _mm512_cmpeq_epi64_mask(_mm512_and_si512(x, three), three), live = _mm512_cmpeq_epi64_mask(_mm512_and_si512(x, _mm512_set1_epi64(2040)), _mm512_set1_epi64(phase << 3)) & _mm512_test_epi64_mask(x, three), hard = _mm512_test_epi64_mask(x, _mm512_set1_epi64(4)); if (i >= 0 && (w == WORKING || (sets >> i & 1))) return;      // someone else was faster
        const u32 s = live & sets & 9, full = (s & 1) * 7 | (s >> 3) * 56;      // sets, all their places
        if (w != SET) {
            if (i < 0) { const u32 free = ~(live | full) & 255, single = ~full & 255, easy = single & ~hard; if (free) i = 31 - __builtin_clz(free); else if (easy || single) { if (!easy && w == NOTHING && use <= 1) return; const u32 y = easy ? easy : single; const int f = k.a >> 11 & 7; i = (__builtin_ctz((y | y << 8) >> f) + f) & 7; } else i = 3 * (k.a >> 11 & 1); }
            write(i, name | (w == WORKING || use > 1) << 2 | w); return;
        }
        if (i >= 0) write(i, 0); u32 c[2]; for (int t = 0; t < 2; t++) c[t] = s >> 3 * t & 1 ? 3 + (l[3 * t + 2] >> 32 & 7) : __builtin_popcount(live >> 3 * t & 7) + 2 * __builtin_popcount((live & hard) >> 3 * t & 7);
        const int j = c[0] < c[1] || (c[0] == c[1] && (k.a >> 11 & 1)) ? 0 : 3; write(j, 0); write(j + 1, r.v); write(j + 2, r.p | (u64)use << 32 | check(r.v, r.p, k.a)); write(j, name | (use > 1) << 2 | SET);
    }
    // asks for an answer. true: r is it (or PEND: another thread works on it and ask is set). false: it has to be found now; share: the others are told so
    bool known(Key k, bool share, bool ask, Res& r) { if (find(k, r)) { if (!r.busy()) return true; if (ask) { r = PEND; return true; } return false; } if (share) put(k, BUSY, 7); return false; }
} memo;
thread_local u32 Memo::mine = 0;
// f(i, ask) for i < n into r[i], every thread in another order; what another thread is working on comes last
template <class F> INL static void in_turn(int n, int first, bool share, Res* r, F f) { u32 late = 0; for (int i = 0; i < n; i++) { const int j = i + first < n ? i + first : i + first - n; r[j] = f(j, share); if (r[j].pend()) late |= 1u << j; } for (; late; late &= late - 1) { const int j = __builtin_ctz(late); r[j] = f(j, false); } }
struct Hash { u64 a = 0x243f6a8885a308d3ull, b = 0x13198a2e03707344ull; void add(u64 x, u64 y) { const u64 c = mix(a ^ x) + y * 0x9e3779b97f4a7c15ull; b = mix(b + y) ^ x * 0xd1342543de82ef95ull; a = c; } Key key() const { return Key{mix(a + rol(b, 21)) | 1, mix(b ^ rol(a, 37))}; } };
static inline u32 use_of(u64 work) { return std::min(7, (63 - __builtin_clzll(work | 1)) / 2); }
// ---- union of two sets; a window that begins with another one is left out
template <bool ALL = false> static Res unite(Res a, Res b, int q, int th, bool ask = false, int d = 0) {      // ALL: all threads work on it; d = letters before
    if (a.none()) return b; if (b.none() || a == b) return a; if (a.eps() || b.eps()) return EPS; if (ALL && stop) return a; if (a.v > b.v || (a.v == b.v && a.p > b.p)) std::swap(a, b);
    const bool sh = ALL && d + SHARE <= M; const u32 in = letters_of(q), ia = inner_(a.v) & in, ib = inner_(b.v) & in, both = ia & ib; Key k{}; if (both) { Hash h; h.add(a.v, b.v); h.add((u64)a.p << 32 | b.p, q + 1000); k = h.key(); Res r; if (memo.known(k, sh, ask, r)) return r; }
    Res r[16]; const int n = last_of(q) + 1; in_turn(n, sh ? th % n : 0, sh, r, [&](int j, bool ask) { const u32 low = below(j); const Res s = ia >> j & 1 ? node(at_(a), __builtin_popcount(ia & low)) : get_nib(a.v, j) ? NONE_ : EPS, t = ib >> j & 1 ? node(at_(b), __builtin_popcount(ib & low)) : get_nib(b.v, j) ? NONE_ : EPS; return unite<ALL>(s, t, next_q(q, j), th, ask, d + 1); });
    const Res o = make(q, r, th); if (both) memo.put(k, o, 1); return o;
}
// ---- the walk
struct Stat { u64 pre = 0, rec = 0, open = 0, tries = 0, made = 0, asked = 0; void add(const Stat& o) { pre += o.pre; rec += o.rec; open += o.open; tries += o.tries; made += o.made; asked += o.asked; } };
struct Pos { i8 hb, ub, k, hold, len, after, ro, rc, n; i16 size; i8 edge, p; };    // board without the insert: letters; open intervals, colours, colours opened since the insert, open intervals older than the insert, letters, letters after the insert, size left for windows after a left end and after a right end, intervals
static int LEAST, LEASTNEW, CAP = 99;                         // least size still needed after a left cut, the same for windows of the last round; most intervals of a board without the insert
// the two graphs a walk reads: all windows but those of the last round, those of the last round. rv, at = root for every number of open intervals at the left cut, rem = least size
struct Tree { Res root[MAXW + 1]; u64 rv[MAXW + 1], at[MAXW + 1]; int rem[MAXW + 1], least = NONE; Tree() { clear(); } void clear() { for (auto& r : root) r = NONE_; fix(); } void fix() { least = NONE; for (int o = 0; o <= W; o++) { rv[o] = root[o].v; at[o] = root[o].p; rem[o] = least_of(root[o]); least = std::min(least, rem[o]); } } bool empty() const { return least == NONE; } bool win() const { return least == 0; } };
static Tree T, N;
// Colours of the insert that are not settled yet are kept as a set of bits: bit i = the i-th colour of the board, most recently opened first (open ones come first); NEWC = a colour that does not occur; BARE stands for the board
// without the insert. A beginning of stored windows that ends here is kept once, with the set of all colours it is good for.
// v = its node; a = place of its children (32 bits), closed colours in the window (4 bits), marks, set of colours (16 bits)
static constexpr u32 NEWC = 1u << 15, BARE = 1; static constexpr u64 L32 = (1ull << 32) - 1, FLEAD = 1ull << 36, FNEW = 1ull << 37;      // marks: the window begins at the left cut; it is one of the last round
using Z = __m512i; static inline Z all8(u64 x) { return _mm512_set1_epi64((i64)x); }
struct List { u64 *v, *a; int n; u64* end; void push(u64 x, u64 y) { v[n] = x; a[n++] = y; } };
// one number of 16 bits per letter, for letters 0..7 or 0..15
template <int L> struct Row; template <> struct Row<8> { typedef u16 R __attribute__((vector_size(16))); }; template <> struct Row<16> { typedef u16 R __attribute__((vector_size(32))); };
template <int L> using R_ = typename Row<L>::R;
template <int L> INL static R_<L> row(const u16* p) { return *(const R_<L>*)p; }
INL static u32 some(R_<8> a, R_<8> b) { return _mm_test_epi16_mask((__m128i)a, (__m128i)b); }                 // letters whose numbers have a bit in common
INL static u32 some(R_<16> a, R_<16> b) { return _mm256_test_epi16_mask((__m256i)a, (__m256i)b); }
template <int L> struct Sets { R_<L> alive, done, dx, la, na, nd; };      // for every letter: colours with a window that can go on like this, that is complete, that is complete and starts later than the left cut; with one from the left cut that can go on; with a new one that can go on, that is complete
struct Node { alignas(32) u16 done[16], dx[16], nd[16]; };
struct Tables { alignas(64) u8 pair[4][64], four[2][64]; alignas(32) u16 nat[16], down[16], up[16], one[17][16]; alignas(16) u8 nat8[16], pick8[8][16]; alignas(32) u16 A[MAXW + 1][16], B[MAXW + 1][16], AB[MAXW + 1][16], G[MAXW + 1][MAXK + 2][16], H[MAXW + 1][MAXK + 2][16], I[MAXW + 1][MAXK + 2][16];
    __attribute__((optimize("O1"))) Tables() {                // g++ 15.2 with -O3 writes to wrong addresses in these loops
        for (int p = 0; p < 4; p++) for (int i = 0; i < 64; i++) pair[p][i] = 4 * p + (i >= 32) * 2 + (i & 1); for (int p = 0; p < 2; p++) for (int i = 0; i < 64; i++) four[p][i] = 8 * p + (i >> 4) * 2 + (i & 1);
        for (int r = 0; r < 16; r++) nat[r] = r / 2 + (r & 1) * 8, down[r] = (r + 15) & 15, up[r] = (r + 1) & 15; for (int i = 0; i <= 16; i++) for (int r = 0; r < 16; r++) one[i][r] = i == r; for (int r = 0; r < 8; r++) for (int b = 0; b < 2; b++) { nat8[2 * r + b] = 2 * (r / 2 + (r & 1) * 4) + b; for (int a = 0; a < 8; a++) pick8[a][2 * r + b] = 2 * a + b; }
        for (int h = 0; h <= MAXW; h++) for (int r = 0; r < 16; r++) { const int at = h + r - 1; A[h][r] = r ? ~below(at + 1) : 0xffff; B[h][r] = r ? below(at) : 0; AB[h][r] = A[h][r] | B[h][r]; for (int k = 0; k <= MAXK + 1; k++) { const bool x = r && at >= k; G[h][k][r] = x ? below(at) : 0xffff; H[h][k][r] = x ? ~below(at + 1) : 0; I[h][k][r] = x ? 1u << at : 0; } }
    }
};
static const Tables TB; static bool HALF = true;      // only boards with at most as many letters after the insert as before it; the others are their mirror images
INL static R_<8> down(R_<8> y) { return (R_<8>)_mm_slli_si128((__m128i)y, 2); }                              // the number of the letter below
INL static R_<8> up(R_<8> y) { return (R_<8>)_mm_srli_si128((__m128i)y, 2); }
INL static R_<8> pick(R_<8> y, int a) { return (R_<8>)_mm_shuffle_epi8((__m128i)y, *(const __m128i*)TB.pick8[a]); }
INL static R_<16> down(R_<16> y) { return (R_<16>)_mm256_permutexvar_epi16(*(const __m256i*)TB.down, (__m256i)y); }
INL static R_<16> up(R_<16> y) { return (R_<16>)_mm256_permutexvar_epi16(*(const __m256i*)TB.up, (__m256i)y); }
INL static R_<16> pick(R_<16> y, int a) { return (R_<16>)_mm256_permutexvar_epi16(_mm256_set1_epi16(a), (__m256i)y); }
INL static R_<8> count(R_<8> l) { const __m128i f = _mm_set1_epi8(15), t = _mm_setr_epi8(0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4), x = (__m128i)l; const R_<8> n = (R_<8>)_mm_add_epi8(_mm_shuffle_epi8(t, _mm_and_si128(x, f)), _mm_shuffle_epi8(t, _mm_and_si128(_mm_srli_epi16(x, 4), f))); return (n + (n >> 8)) & 255; }      // how many bits
INL static R_<16> count(R_<16> l) { const __m256i f = _mm256_set1_epi8(15), t = _mm256_broadcastsi128_si256(_mm_setr_epi8(0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4)), x = (__m256i)l; const R_<16> n = (R_<16>)_mm256_add_epi8(_mm256_shuffle_epi8(t, _mm256_and_si256(x, f)), _mm256_shuffle_epi8(t, _mm256_and_si256(_mm256_srli_epi16(x, 4), f))); return (n + (n >> 8)) & 255; }
INL static u32 above(R_<8> a, R_<8> b) { return _mm_cmpgt_epu16_mask((__m128i)a, (__m128i)b); }
INL static u32 above(R_<16> a, R_<16> b) { return _mm256_cmpgt_epu16_mask((__m256i)a, (__m256i)b); }
INL static void fold(Z x, R_<8>& r) { const __m256i y = _mm256_or_si256(_mm512_castsi512_si256(x), _mm512_extracti64x4_epi64(x, 1)); r = (R_<8>)_mm_shuffle_epi8(_mm_or_si128(_mm256_castsi256_si128(y), _mm256_extracti128_si256(y, 1)), *(const __m128i*)TB.nat8); }
INL static void fold(Z x, R_<16>& r) { r = (R_<16>)_mm256_permutexvar_epi16(*(const __m256i*)TB.nat, _mm256_or_si256(_mm512_castsi512_si256(x), _mm512_extracti64x4_epi64(x, 1))); }
struct alignas(64) Walk {
    Stat st; std::vector<u64> stack = std::vector<u64>(1 << 17); int me = 0; bool all = false;
    static void go(Pos& t, int r) {                           // the board gets letter r
        t.len++; if (!r) { t.hb--; t.size += WC; return; } const int at = t.hb + r - 1; if (at == t.ub) t.ub++; if (at >= t.k) t.k++; t.hb++; t.n++; t.size += WO;
    }
    static constexpr int WIDE = 1 << 14; u64* buf = nullptr;      // a list is written here first
    List fresh() const { return List{buf, buf + WIDE, 0, nullptr}; }
    static List packed(const List& o, u64* to) { const int c = (o.n + 7) & ~7; for (int i = 0; i < o.n; i += 8) { _mm512_storeu_si512(to + i, _mm512_loadu_si512(o.v + i)); _mm512_storeu_si512(to + c + i, _mm512_loadu_si512(o.a + i)); } return List{to, to + c, o.n, to + 2 * c}; }
    // windows that start here
    static void roots(List& l, int h, int room, u64 C, u64 fl) { if (h >= W) return; if (T.rem[h] <= room) l.push(T.rv[h], T.at[h] | fl | C << 48); if (N.rem[h] <= room) l.push(N.rv[h], N.at[h] | fl | FNEW | C << 48); }
    // eight beginnings at a time
    struct Eight { Z v, a, at, q, f; Eight(const u64* pv, const u64* pa, int n) { const __mmask8 k = n >= 8 ? 255 : (1u << n) - 1; v = _mm512_maskz_loadu_epi64(k, pv); a = _mm512_maskz_loadu_epi64(k, pa); at = _mm512_and_si512(a, all8(L32)); q = _mm512_and_si512(_mm512_srli_epi64(a, 32), all8(15)); const Z s = all8(0x7777777777777777ull); at = _mm512_or_si512(at, _mm512_srli_epi64(_mm512_and_si512(v, all8(HI)), 24)); f = _mm512_and_si512(_mm512_srli_epi64(_mm512_add_epi64(_mm512_and_si512(_mm512_xor_si512(v, _mm512_srli_epi64(v, 1)), s), s), 3), all8(0x1111111111111111ull & ~HI)); } };      // f: 1 for every letter with a node below
    INL static __mmask8 fits(const Eight& e, int x, int lim) { return _mm512_cmplt_epu64_mask(_mm512_sub_epi64(_mm512_and_si512(_mm512_srl_epi64(e.v, _mm_cvtsi32_si128(4 * x)), all8(15)), all8(1)), all8(lim)); }
    // the beginnings k go on with letter x and get the colours m
    INL static void kids(const Eight& e, int x, __mmask8 k, Z m, List& o) {
        const Z X = all8(x), one = all8(1), j = _mm512_min_epu64(X, _mm512_add_epi64(e.q, one)), g = _mm512_sllv_epi64(e.f, _mm512_sub_epi64(all8(64), _mm512_slli_epi64(j, 2))), s = _mm512_sad_epu8(g, _mm512_setzero_si512()), i = _mm512_add_epi64(_mm512_and_si512(s, all8(15)), _mm512_srli_epi64(s, 4));
        const Z zero = _mm512_setzero_si512(), a = _mm512_add_epi64(e.at, i), w = _mm512_mask_i64gather_epi64(zero, k, a, M8, 8), to = _mm512_cvtepu32_epi64(_mm512_mask_i64gather_epi32(_mm256_setzero_si256(), k, _mm512_sub_epi64(_mm512_sub_epi64(_mm512_add_epi64(e.at, e.at), one), i), M4, 4));
        const Z q = x ? _mm512_mask_sub_epi64(e.q, _mm512_cmpge_epu64_mask(e.q, X), e.q, one) : _mm512_add_epi64(e.q, one), at = _mm512_or_si512(_mm512_or_si512(to, m), _mm512_or_si512(_mm512_slli_epi64(q, 32), _mm512_and_si512(e.a, all8(FLEAD | FNEW))));
        _mm512_storeu_si512(o.v + o.n, _mm512_maskz_compress_epi64(k, w)); _mm512_storeu_si512(o.a + o.n, _mm512_maskz_compress_epi64(k, at)); o.n += __builtin_popcount(k);
    }
    // for every letter the colours that can go on and those that are done
    template <int L> INL static void look(const List& l, int ro, int rc, bool ne, Sets<L>& s) {
        const u64 co = cap(ro) * 0x0101010101010101ull; const Z LO = all8((co & ~255ull) | (u64)cap(rc)), HI = all8(co), F = _mm512_set1_epi8(15); Z al, dx, la, ld, na, nd; al = dx = la = ld = na = nd = _mm512_setzero_si512();
        for (int i = 0; i < l.n; i += 8) {
            const int m = l.n - i; const Z v = _mm512_loadu_si512(l.v + i), a = _mm512_maskz_loadu_epi64(m >= 8 ? 255 : (1u << m) - 1, l.a + i), x = _mm512_and_si512(v, F), y = _mm512_and_si512(_mm512_srli_epi64(v, 4), F), b = _mm512_broadcast_i32x4(_mm512_cvtepi64_epi16(_mm512_srli_epi64(a, 48)));
            const u64 ax = _cvtmask64_u64(_mm512_cmple_epu8_mask(x, LO)), ay = _cvtmask64_u64(_mm512_cmple_epu8_mask(y, HI)), zx = _cvtmask64_u64(_mm512_testn_epi8_mask(x, x)), zy = _cvtmask64_u64(_mm512_testn_epi8_mask(y, y));
            const __mmask8 el = _mm512_test_epi64_mask(a, all8(FLEAD)), en = ne ? _mm512_test_epi64_mask(a, all8(FNEW)) : 0;
            if (L == 8) {
                const u64 h = 0x0f0f0f0f0f0f0f0full, ka = (ax & h) | (ay & h) << 4, kz = (zx & h) | (zy & h) << 4; const Z t = _mm512_shuffle_epi8(b, _mm512_load_si512(TB.four[0])), u = _mm512_shuffle_epi8(b, _mm512_load_si512(TB.four[1]));
                auto add = [&](Z& to, u64 k) { to = _mm512_or_si512(to, _mm512_maskz_mov_epi16((u32)k, t)); if (m > 4) to = _mm512_or_si512(to, _mm512_maskz_mov_epi16((u32)(k >> 32), u)); }; auto wide = [](u32 e) { return _pdep_u64(e, 0x0101010101010101ull) * 255; };
                add(al, ka); if (el) { const u64 e = wide(el); add(la, ka & e); add(ld, kz & e); add(dx, kz & ~e); } else add(dx, kz); if (en) { const u64 e = wide(en); add(na, ka & e); add(nd, kz & e); }
            } else {
                const __m128i ka = _mm_unpacklo_epi8(_mm_cvtsi64_si128(ax), _mm_cvtsi64_si128(ay)), kz = _mm_unpacklo_epi8(_mm_cvtsi64_si128(zx), _mm_cvtsi64_si128(zy)); const int np = (std::min(m, 8) + 1) / 2; Z t[4]; for (int j = 0; j < np; j++) t[j] = _mm512_shuffle_epi8(b, _mm512_load_si512(TB.pair[j]));
                auto add = [&](Z& to, __m128i k) { alignas(16) u32 u[4]; _mm_store_si128((__m128i*)u, k); for (int j = 0; j < np; j++) to = _mm512_or_si512(to, _mm512_maskz_mov_epi16(u[j], t[j])); };
                add(al, ka); if (el) { add(la, _mm_maskz_mov_epi16(el, ka)); add(ld, _mm_maskz_mov_epi16(el, kz)); add(dx, _mm_maskz_mov_epi16((__mmask8)~el, kz)); } else add(dx, kz); if (en) { add(na, _mm_maskz_mov_epi16(en, ka)); add(nd, _mm_maskz_mov_epi16(en, kz)); }
            }
        }
        fold(al, s.alive); fold(dx, s.dx); fold(la, s.la); fold(ld, s.done); s.done |= s.dx; fold(na, s.na); fold(nd, s.nd);
    }
    template <int L> INL static void keep(const Sets<L>& s, Node& n) { *(R_<L>*)n.done = s.done; *(R_<L>*)n.dx = s.dx; *(R_<L>*)n.nd = s.nd; }
    // letters a board can have next, as far as the board alone decides
    struct Next { u32 may; int isnew, fresh, a, lo, lc; bool first, closable, tight; };
    template <bool OPEN> static bool init(Pos& P, Next& x) {
        const int hb = P.hb, left = SMAX - P.size; x.may = 0; x.isnew = P.ub - hb + 1; x.a = P.k - hb + 1; x.fresh = K - P.ub; x.first = OPEN && !P.hold; x.closable = false; x.tight = false; int ro, rc; const u32 opens = below(x.isnew + (x.fresh > 0)) & ~1u;
        if (OPEN) {
            if (left < WC * P.hold) return false; if (P.len < M) { if (!x.first && left >= WC) x.may |= 1; if (left >= WO + WC * P.hold && hb + 1 < W && P.n < CAP) x.may |= opens; } x.closable = x.first; ro = left - WO + WC; rc = x.first && HALF ? std::min(left, P.p * WL) : left;
            x.lo = ro < LEAST ? std::max(0, std::min({W - 2 - P.k, (left - WO) / WO, CAP - P.n - 1})) : 99; x.lc = rc < LEAST ? std::max(0, std::min({W - 1 - P.k, (left - WC) / WO, CAP - P.n})) : 99; x.tight = x.lo < 99 || x.lc < 99;
        } else {
            if ((P.after < P.p || !HALF) && P.len < M) { if (hb && left >= WC) x.may |= 1; if (left >= WO && hb < W && P.n < CAP) x.may |= opens; } ro = left - WO; rc = left - WC; if (HALF) { const int more = (P.p - P.after - 1) * WL; ro = std::min(ro, more); rc = std::min(rc, more); }
        }
        P.ro = ro; P.rc = rc; return x.may || x.closable;
    }
    // the same, given what every colour of the insert needs
    template <int L> INL static u32 letters_open(const Pos& P, Next& x, const Sets<L>& s, u32 C, u32 E, bool nw) {
        using R = R_<L>; const R A = row<L>(TB.A[(int)P.hb]), B = row<L>(TB.B[(int)P.hb]), c = R{} + (u16)C, le = (~s.dx & ((c & s.la) | (u16)E)) | (R{} + (u16)-P.edge); auto both = [&](R y) { return (y & A) | (down(y) & B); }; const R lost = c & row<L>(TB.AB[(int)P.hb]) & ~both(s.alive); u32 q = x.may;
        if (x.closable) x.closable = !(C & ~s.alive[0]) && le[0] && (nw || (s.na[0] & C));
        if (x.tight && (q || x.closable)) {                   // a colour without any beginning must be blocked by an interval that begins before the insert ends
            const R nc = lost >> 15 & 1, n = count(lost & 0x7fff) + nc * (u16)x.fresh - (nc & row<L>(TB.one[x.isnew])); R most = R{} + (u16)x.lo; most[0] = x.lc; q &= ~above(n, most);
        }
        q &= some(both(le), R{} + (u16)0xffff); if (!nw) q &= some(both(s.na), c) | (LEASTNEW <= P.ro ? ~1u : 0) | (LEASTNEW <= P.rc ? 1u : 0); return q;
    }
    template <int L> INL static u32 letters_closed(const Pos& P, const Next& x, const Sets<L>& s, u32 C, u32 E, bool nw) {
        using R = R_<L>; const R e = row<L>(TB.one[x.isnew]), n = e + (u16)0xffff, G = row<L>(TB.G[(int)P.hb][(int)P.k]), H = (row<L>(TB.H[(int)P.hb][(int)P.k]) & n) | (x.fresh >= 2 ? e << 15 : R{}), I = (row<L>(TB.I[(int)P.hb][(int)P.k]) & n) | (e << 15), c = R{} + (u16)C;
        u32 q = x.may & ~some((G & ~s.alive) | (H & ~up(s.alive)) | (I & ~pick(s.alive, x.a)), c); auto any = [&](R y) { return some((y & G) | (up(y) & H) | (pick(y, x.a) & I), R{} + (u16)0xffff); };
        if (!P.edge) q &= any(~s.dx & ((c & s.la) | (u16)E)); if (!nw) q &= any(s.na & c); return q;
    }
    template <int L, bool OPEN> INL static u32 judge_(const List& o, const Pos& Q, Next& y, u32 C, u32 E, bool nw, Node& n) { Sets<L> s; look<L>(o, Q.ro, Q.rc, !nw, s); keep<L>(s, n); return OPEN ? letters_open<L>(Q, y, s, C, E, nw) : letters_closed<L>(Q, y, s, C, E, nw); }
    template <bool OPEN> INL static u32 judge(const List& o, const Pos& Q, Next& y, u32 C, u32 E, bool nw, Node& n) { return y.isnew <= 6 ? judge_<8, OPEN>(o, Q, y, C, E, nw, n) : judge_<16, OPEN>(o, Q, y, C, E, nw, n); }
    static u32 moved(u32 m, int at) { return (m & ~below(at + 1)) | (m & below(at)) << 1 | (m >> at & 1); }      // colour number at is opened again (or a new one comes in)
    // the name of a situation: everything after it depends on these numbers and on the beginnings (in any order) only. KIND 0: the insert comes later, 1: it is open, 2: it is closed
    INL static void mixed(Z v, Z a, __mmask8 in, Z& s1, Z& s2) {      // adds a number of 128 bits for each of eight beginnings
        auto sh = [](Z x, int k) { return _mm512_xor_si512(x, _mm512_srl_epi64(x, _mm_cvtsi32_si128(k))); };
        Z x = _mm512_mullo_epi64(_mm512_xor_si512(v, _mm512_rol_epi64(a, 17)), all8(0x9e3779b97f4a7c15ull)); x = sh(_mm512_mullo_epi64(_mm512_add_epi64(sh(x, 32), a), all8(0xd6e8feb86659fd93ull)), 29); s1 = _mm512_mask_add_epi64(s1, in, s1, x);
        Z y = _mm512_mullo_epi64(_mm512_xor_si512(a, _mm512_rol_epi64(v, 29)), all8(0xd1342543de82ef95ull)); y = sh(_mm512_mullo_epi64(_mm512_add_epi64(sh(y, 32), v), all8(0xaf251af3b0f025b5ull)), 31); s2 = _mm512_mask_add_epi64(s2, in, s2, y);
    }
    template <int KIND> INL static Key name(const Pos& P, const List& l, u32 C, u32 E, bool nw) {
        Z s1 = _mm512_setzero_si512(), s2 = s1; const Z sets = all8((u64)((KIND ? C | E : BARE) & 0xffff) << 48), rest = all8(L32 | 15ull << 32 | FLEAD | (nw ? 0 : FNEW));
        for (int i = 0; i < l.n; i += 8) {
            const int m = l.n - i; const __mmask8 k = m >= 8 ? 255 : (1u << m) - 1; const Z v = _mm512_maskz_loadu_epi64(k, l.v + i), a0 = _mm512_maskz_loadu_epi64(k, l.a + i), s = _mm512_and_si512(a0, sets), a = _mm512_or_si512(_mm512_and_si512(a0, rest), s); const __mmask8 in = _mm512_test_epi64_mask(s, s); mixed(v, a, in, s1, s2);
        }
        int left = SMAX - P.size, lim = 0; if (KIND && HALF) { lim = std::min<int>(KIND == 1 ? P.p : P.p - P.after, WO && WC ? left / std::min(WO, WC) : 31); if (KIND == 2 && WO == 1 && WC == 1) left = lim; }      // with sizes 1 and 1 only the smaller limit counts
        const u64 y = (u64)C | (u64)E << 16 | (u64)P.hb << 32 | (u64)P.ub << 36 | (u64)(KIND ? P.k : 0) << 40 | (u64)(KIND == 1 ? P.hold : 0) << 44 | (u64)left << 48 | (u64)KIND << 56 | (u64)nw << 58 | (u64)(KIND ? (bool)P.edge : !P.len) << 59, z = (CAP < 99 ? P.n : 0) | lim << 8;
        const u64 a = mul_(_mm512_reduce_add_epi64(s1) ^ y, 0x9e3779b97f4a7c15ull), b = mul_(_mm512_reduce_add_epi64(s2) + z * 0xd1342543de82ef95ull ^ rol(y, 32), 0xaf251af3b0f025b5ull); return Key{mix(a + rol(b, 21)), mix(b ^ rol(a, 37))};
    }
    bool known(Key k, int left, bool ask, Res& r) { st.asked++; return memo.known(k, THREADS > 1 && left >= SHARE, ask, r); }
    Res tell(Key k, Res r, u64 r0) { memo.put(k, r, use_of(st.rec - r0)); return r; }
    // the windows of x and those that go on with letter j and then like r[j]
    Res join(Res x, Res* r, int q) { if (x.eps()) return EPS; if (!x.none()) for (int j = 0; j <= last_of(q); j++) { const int y = get_nib(x.v, j); if (y < 15) r[j] = y ? unite(kid(x, j, q), r[j], next_q(q, j), me) : EPS; } return make(q, r, me); }
    static u32 ends_of(Res x) { return x.none() ? 0 : bits0(x.v); } static u32 bits0(u64 v) { u32 m = 0; for (int j = 0; j <= TOPL; j++) m |= (u32)!get_nib(v, j) << j; return m; }      // letters that complete a window
    // a situation that is asked for later: its place in the memory is on its way to the cache in the meantime
    struct Kid { Pos P; Next x; Node nd; List l; u32 C, E, q; bool nw; int j; Key k; };
    INL void send(Kid& t, u64*& top, const List& o, Key k) { t.k = k; memo.prefetch(k); t.l = packed(o, top); top = t.l.end; alignas(64) u64 at[8]; for (int i = 0; i < o.n; i += 8) { _mm512_store_si512(at, _mm512_or_si512(_mm512_and_si512(_mm512_load_si512(t.l.a + i), all8(L32)), _mm512_srli_epi64(_mm512_and_si512(_mm512_load_si512(t.l.v + i), all8(HI)), 24))); for (int j = 0; j < std::min(8, o.n - i); j++) _mm_prefetch((const char*)(M8 + at[j]), _MM_HINT_T0); } }
    // f(kid, ask) for all kids; what another thread is working on comes last
    template <class F> INL void visit(Kid* t, int n, u32 skip, int left, Res* r, F f) {
        const int s = THREADS > 1 && left >= SHARE && n > 1 ? (me * 7 + left * 3) % n : 0; u32 late = 0;
        for (int i = 0; i < n; i++) { const int z = i + s < n ? i + s : i + s - n; Kid& c = t[z]; if (skip >> c.j & 1) continue; r[c.j] = f(c, true); if (r[c.j].pend()) late |= 1u << z; } for (; late; late &= late - 1) { Kid& c = t[__builtin_ctz(late)]; r[c.j] = f(c, false); }
    }
    // endings of the boards that begin like t.P and have the insert later or here; t.l = beginnings of stored windows that end here
    Res pre(Kid& t, u64* top, bool ask) {
        const Pos& P = t.P; const List& l = t.l; const int left = SMAX - P.size, ro = left + WC, rc = left + WO; Res R; if (stop.load(std::memory_order_relaxed)) return NONE_; if (known(t.k, left, ask, R)) return R; const u64 r0 = st.rec; st.pre++;
        u32 D, F, NW, V, DX, DN; auto sets = [&](auto& s) { look(l, ro, rc, !all, s); const auto b = decltype(s.done){} + (u16)BARE; D = some(s.done, b); F = some(s.la, b); NW = some(s.na, b); V = some(s.alive, b); DX = some(s.dx, b); DN = some(s.nd, b); }; if (P.ub - P.hb <= 6) { Sets<8> s; sets(s); } else { Sets<16> s; sets(s); }
        Kid in, kid[16]; int n = 0; Res r[16]; std::fill(r, r + 16, NONE_); const bool here = place(P, l, D, V, F, DX, NW, DN, ro, top, in);
        u32 q = P.len < M ? F & below(P.ub - P.hb + 2) & ~D : 0; if (P.n >= CAP) q &= 1; if (!all) q &= NW | (LEASTNEW <= ro ? ~1u : 0) | (LEASTNEW <= rc ? 1u : 0);
        for (; q; q &= q - 1) {
            const int j = __builtin_ctz(q), lim = cap(j ? ro : rc); Kid& c = kid[n]; c.P = P; go(c.P, j); if (SMAX - c.P.size < WC * c.P.hb) continue; List o = fresh(); for (int i = 0; i < l.n; i += 8) { const Eight e(l.v + i, l.a + i, l.n - i); if (const __mmask8 k = fits(e, j, lim)) kids(e, j, k, all8((u64)BARE << 48), o); }
            roots(o, c.P.hb, j ? ro : rc, BARE, 0); st.made += o.n; c.j = j; send(c, top, o, name<0>(c.P, o, 0, 0, all)); n++;
        }
        Res X = here ? rec<true>(in, top, true) : NONE_; const bool late = X.pend(); if (late) X = NONE_; if (X.eps()) return tell(t.k, EPS, r0);
        visit(kid, n, ends_of(X), left, r, [&](Kid& c, bool ask) { return pre(c, top, ask); }); if (late) X = rec<true>(in, top, false); memo.prefetch(t.k); return tell(t.k, join(X, r, P.ub - P.hb), r0);
    }
    // the insert begins here; false: no win
    bool place(const Pos& P, const List& l, u32 D, u32 V, u32 F, u32 DX, u32 NW, u32 DN, int ro, u64*& top, Kid& t) {
        const int h = P.hb, closed = P.ub - h; if (h >= W) return false; const bool p = P.len; const u32 L = (below(closed + 1) & ~1u) | (P.ub < K ? 2u << closed : 0); if (!L) return false;
        if (!(F & L & ~DX) && (p || LEAST > ro)) return false; if (!all && !((NW | DN) & L) && LEASTNEW > ro) return false;
        if (ro < LEAST) { const u32 miss = L & ~V; if (miss && __builtin_popcount(miss & below(closed + 1)) + (miss >> (closed + 1) & 1) * (K - P.ub) > std::min({W - 1, (SMAX - P.size) / WO, CAP - P.n})) return false; }
        const bool nw = all || (DN & L); Pos& Q = t.P; Q = P; Q.k = 0; Q.hold = h; Q.after = 0; Q.edge = !p; Q.p = P.len; if (!init<true>(Q, t.x)) return false; const int lim = cap(ro); List o = fresh();
        auto set = [&](u32 q) { return (q & below(closed + 1)) >> 1 << h | (q >> (closed + 1) & 1) * NEWC; }; const u32 C = set(L & ~D), E = set(L & D & ~DX), CE = C | E; const Z one = all8(1);
        for (int i = 0; i < l.n; i += 8) {
            const int m = l.n - i; const Eight e(l.v + i, l.a + i, m); const __mmask8 in = m >= 8 ? 255 : (1u << m) - 1; const Z q1 = _mm512_add_epi64(e.q, one);
            for (int r = 1; r <= std::min(closed + 1, 15); r++) {      // colours that are not in the window all mean a new colour
                const __mmask8 z = _mm512_mask_cmpge_epu64_mask(in, q1, all8(r)); if (!z) break; const Z m = _mm512_mask_blend_epi64(_mm512_cmpeq_epi64_mask(q1, all8(r)), all8((u64)(CE & (r > closed ? NEWC : 1u << (h + r - 1))) << 48), all8((u64)(CE & ~below(h + r - 1)) << 48));
                if (const __mmask8 k = z & fits(e, r, lim) & _mm512_test_epi64_mask(m, m)) kids(e, r, k, m, o);
            }
        }
        roots(o, h + 1, ro, CE, p ? 0 : FLEAD); st.made += o.n; t.q = judge<true>(o, Q, t.x, C, E, nw, t.nd); if (!t.q && !t.x.closable) return false; t.C = C; t.E = E; t.nw = nw; send(t, top, o, name<1>(Q, o, C, E, nw)); return true;
    }
    // the insert is open (OPEN) or closed; C = colours without a complete window; E = colours with a complete window from the left cut and no other one (if there are none in the end, the first letter of the board is not needed); q = letters to try
    template <bool OPEN> Res rec(Kid& t, u64* top, bool ask) {      // top = free memory
        const Pos& P = t.P; const int left = SMAX - P.size; Res R; if (stop.load(std::memory_order_relaxed)) return NONE_; if (known(t.k, left, ask, R)) return R; const u64 r0 = st.rec++; Res X = NONE_, r[16]; bool late = false, cl = false; Kid c, kid[16]; int n = 0;
        if (OPEN) { st.open++; if (t.x.closable) { cl = close_insert(t, top, c, X); if (X.eps()) return tell(t.k, EPS, r0); } } std::fill(r, r + 16, NONE_);
        for (u32 q = t.q; q; q &= q - 1) { const int j = __builtin_ctz(q); if (step<OPEN>(t, j, top, kid[n], r[j])) kid[n++].j = j; }
        if (cl) { X = rec<false>(c, top, true); if (X.eps()) return tell(t.k, EPS, r0); if (X.pend()) late = true, X = NONE_; }
        visit(kid, n, ends_of(X), left, r, [&](Kid& c, bool ask) { return rec<OPEN>(c, top, ask); }); if (late) X = rec<false>(c, top, false); if (st.rec - r0 > 30) memo.prefetch(t.k); return tell(t.k, join(X, r, P.ub - P.hb), r0);
    }
    // the same after letter r of the board. false: nothing to go into, R is the answer
    template <bool OPEN> bool step(const Kid& t, int r, u64*& top, Kid& to, Res& R) {
        const Pos& P = t.P; const Next& x = t.x; const Node& nd = t.nd; const List& l = t.l; const u32 C = t.C, E = t.E; const int hb = P.hb, at = hb + r - 1, room = r ? P.ro : P.rc, lim = cap(room); u32 S1, S2 = 0, S3 = 0; int x2 = 0, x3 = 0; st.tries++;
        // S1 goes on with letter r, S2 with letter x2, S3 with letter x3 (it becomes the most recently opened colour)
        const u32 CE = C | E; if (!r) S1 = CE; else if (OPEN) { S1 = CE & ~below(at + 1); S2 = CE & below(at); x2 = r - 1; if (r == x.isnew && x.fresh < 2) S1 &= ~NEWC; }
        else if (at < P.k) S1 = CE; else { S1 = CE & below(at); S2 = CE & ~below(at + 1); S3 = CE & 1u << at; x2 = r + 1; x3 = x.a; if (r == x.isnew) { S3 = CE & NEWC; if (x.fresh < 2) S2 = 0; } if (!S2) x2 = 0; }
        const bool nn = t.nw || (C & ((nd.nd[r] & S1) | (nd.nd[x2] & S2) | (nd.nd[x3] & S3)));
        const u32 D1 = nd.done[r], D2 = nd.done[x2], D3 = nd.done[x3], c1 = C & S1 & ~D1, c2 = C & S2 & ~D2, c3 = C & S3 & ~D3, e1 = (E | D1) & S1 & ~nd.dx[r], e2 = (E | D2) & S2 & ~nd.dx[x2], e3 = (E | D3) & S3 & ~nd.dx[x3]; S1 = c1 | e1; S2 = c2 | e2; S3 = c3 | e3;
        const u32 C2 = (r ? moved(c1 | c2, at) : c1) | (c3 != 0), E2 = (r ? moved(e1 | e2, at) : e1) | (e3 != 0); if (!OPEN && !C2) { R = E2 && nn ? EPS : NONE_; return false; }
        Pos& Q = to.P; Q = P; go(Q, r); if (OPEN) Q.hold -= !r; else Q.after++; if (!init<OPEN>(Q, to.x)) return false; List o = fresh();
        if (!r) { const Z m = all8((u64)S1 << 48); for (int i = 0; i < l.n; i += 8) { const Eight e(l.v + i, l.a + i, l.n - i); const Z z = _mm512_and_si512(e.a, m); if (const __mmask8 k = fits(e, 0, lim) & _mm512_test_epi64_mask(z, z)) kids(e, 0, k, z, o); } }
        else {
            const u32 lowb = below(at), high = ~below(at + 1); auto wide = [](u32 m) { return all8((u64)(m & 0xffff) << 48); }; const Z h1 = wide(S1 & high), l1 = wide(S1 & lowb), h2 = wide(S2 & high), l2 = wide(S2 & lowb), b1 = wide(S1 & 1u << at), X = all8(std::min(r, x2)), top1 = all8(1ull << 48), s3 = wide(S3 == NEWC ? NEWC : 1u << at);
            for (int i = 0; i < l.n; i += 8) {
                const Eight e(l.v + i, l.a + i, l.n - i);
                const __mmask8 same = S2 ? _mm512_cmplt_epu64_mask(e.q, X) : 0;      // both letters mean a new colour in the window
                const Z u = _mm512_and_si512(e.a, _mm512_mask_or_epi64(h1, same, h1, h2)), d = _mm512_and_si512(e.a, _mm512_mask_or_epi64(l1, same, l1, l2)); Z z = _mm512_or_si512(u, _mm512_add_epi64(d, d)); if (!OPEN) z = _mm512_mask_or_epi64(z, _mm512_test_epi64_mask(e.a, b1), z, top1);
                if (const __mmask8 k = fits(e, r, lim) & _mm512_test_epi64_mask(z, z)) kids(e, r, k, z, o);
                if (S2) { const Z u2 = _mm512_and_si512(e.a, h2), d2 = _mm512_and_si512(e.a, l2), z2 = _mm512_or_si512(u2, _mm512_add_epi64(d2, d2)); if (const __mmask8 k = ~same & fits(e, x2, lim) & _mm512_test_epi64_mask(z2, z2)) kids(e, x2, k, z2, o); }
                if (!OPEN && S3) if (const __mmask8 k = fits(e, x3, lim) & _mm512_test_epi64_mask(e.a, s3)) kids(e, x3, k, top1, o);
            }
        }
        if (OPEN && (C2 | E2)) roots(o, hb + (r ? 2 : 0), room, C2 | E2, P.edge ? FLEAD : 0); st.made += o.n;      // edge: the insert begins at the left cut, then the first letter is always needed (it decides what the insert overlaps)
        to.q = judge<OPEN>(o, Q, to.x, C2, E2, nn, to.nd); if (!to.q && !to.x.closable) return false; to.C = C2; to.E = E2; to.nw = nn; send(to, top, o, name<OPEN ? 1 : 2>(Q, o, C2, E2, nn)); return true;
    }
    bool close_insert(const Kid& t, u64*& top, Kid& to, Res& R) {
        const Pos& P = t.P; const Node& nd = t.nd; const List& l = t.l; const bool nw = t.nw | ((nd.nd[0] & t.C) != 0); const u32 E = (t.E | (t.C & nd.done[0])) & ~nd.dx[0], C = t.C & ~nd.done[0]; if (!C) { R = E && nw ? EPS : NONE_; return false; } st.tries++;
        Pos& Q = to.P; Q = P; if (!init<false>(Q, to.x)) return false; List o = fresh(); const int lim = cap(P.rc); const Z m = all8((u64)(C | E) << 48); for (int i = 0; i < l.n; i += 8) { const Eight e(l.v + i, l.a + i, l.n - i); const Z z = _mm512_and_si512(e.a, m); if (const __mmask8 k = fits(e, 0, lim) & _mm512_test_epi64_mask(z, z)) kids(e, 0, k, z, o); }
        st.made += o.n; to.q = judge<false>(o, Q, to.x, C, E, nw, to.nd); if (!to.q) return false; to.C = C; to.E = E; to.nw = nw; send(to, top, o, name<2>(Q, o, C, E, nw)); return true;
    }
    // all boards, or those that can use a window of the last round; out[o] = endings after a left cut with o open intervals. Some of the windows can contain stored ones
    void run(bool full, Res* out) {
        all = full; st = Stat(); u64* base = (u64*)(((u64)stack.data() + 63) & ~63ull); buf = base; base += 2 * WIDE; u32 late = 0; for (int o = 0; o < W; o++) out[o] = NONE_; if (LEAST >= NONE) return;
        auto go1 = [&](int o, bool ask) { if (o > CAP) return NONE_; Kid t; List l = fresh(); roots(l, o, 98, BARE, FLEAD); t.P = Pos{(i8)o, (i8)o, 0, 0, 0, 0, 0, 0, (i8)o, (i16)(CTX * o), 0, 0}; if (SMAX - t.P.size < WC * o) return NONE_; u64* top = base; send(t, top, l, name<0>(t.P, l, 0, 0, all)); return pre(t, top, ask); };
        for (int i = 0; i < W; i++) { const int o = (i + me) % W; out[o] = go1(o, THREADS > 1); if (out[o].pend()) late |= 1u << o; } for (; late; late &= late - 1) { const int o = __builtin_ctz(late); out[o] = go1(o, false); }
    }
    // boards on which every interval overlaps the insert and all colours occur, with a size of from to to. What can follow depends on three numbers only: intervals of the left cut that
    // are still open, intervals begun since then, closed colours
    static void immediate(int from, int to, Tree& X) {
        static constexpr int A = MAXW, U = MAXW, Q = MAXK + 1; std::vector<Res> known(A * U * Q); std::vector<bool> have; X.clear();
        for (int o = 0; o < W; o++) {
            have.assign(A * U * Q, false); auto go = [&](auto&& self, int a, int ups, int q) -> Res {      // no interval begun in the window ends in it
                const int i = (a * U + ups) * Q + q; if (have[i]) return known[i]; const int h = a + ups, miss = K - h - q, size = CTX * o + WC * (o - a) + WO * ups; Res R = NONE_;
                if (o + ups <= CAP && !a && !miss) R = size >= from && size <= to ? EPS : NONE_;
                else if (o + ups <= CAP && miss <= W - 1 - ups && size + miss * WO + a * WC <= to) { Res r[16]; std::fill(r, r + 16, NONE_); if (a) r[0] = self(self, a - 1, ups, q + 1); if (h + 1 < W && ups + 1 < W) { for (int j = 1; j <= q; j++) r[j] = self(self, a, ups + 1, q - 1); if (miss) r[q + 1] = self(self, a, ups + 1, q); } R = make(q, r, 0); }
                have[i] = true; return known[i] = R; };
            X.root[o] = go(go, o, 0, 0);
        } X.fix();
    }
    // all windows in which a colour comes back within d intervals (in the order of the beginnings), with a size of at most to
    static void near_ones(int d, int to, Tree& X) {
        X.clear(); std::unordered_map<u64, Res> known;
        auto go = [&](auto&& self, int e, int h, int q, bool done, int left) -> Res {      // e = intervals of the left cut that are still open
            if (done && !e && h < W) return EPS; if (left < WC * e) return NONE_; const u64 key = (((((u64)e * 16 + h) * 32 + q) * 2 + done) * 64) + left; const auto it = known.find(key); if (it != known.end()) return it->second;
            Res r[16]; std::fill(r, r + 16, NONE_); if (h && left >= WC) r[0] = self(self, std::max(0, e - 1), h - 1, q + 1, done, left - WC);
            if (h < W && left >= WO) { for (int j = 1; j <= q; j++) r[j] = self(self, e, h + 1, q - 1, done || h + j <= d, left - WO); if (h + q < K) r[q + 1] = self(self, e, h + 1, q, done, left - WO); }
            return known[key] = make(q, r, 0); };
        for (int o = 0; o < W; o++) X.root[o] = go(go, o, o, 0, false, to - CTX * o); X.fix();
    }
};
static std::vector<Walk*> walk;
// ---- leaves out all windows that contain a window of the tree F
static const Tree* F_;
struct Filter {
    using L = List; std::vector<u64> stack = std::vector<u64>(1 << 16); int me = 0; u64 work = 0; static constexpr u64 ONE = 1ull << 48;
    // m = a set after h open intervals with q closed colours in the window; a = beginnings of windows of F that end here (all of them can still end in time); top = free memory; left = most size of a window from here on
    struct Way { Res x; int j, g, l, q; L o; Key k; u64 zero; bool easy; };
    void look(Way& w) const {                                 // names the situation and fetches what is needed for it
        const L& a = w.o; w.easy = w.x.none() || w.x.eps() || (!a.n && F_->least + std::min(WO, WC) > w.l); if (w.easy) return; Z s1 = _mm512_setzero_si512(), s2 = s1, all = _mm512_set1_epi64(-1); alignas(64) u64 at[8];
        for (int i = 0; i < a.n; i += 8) { const int c = std::min(8, a.n - i); const __mmask8 k = (1u << c) - 1; const Z v = _mm512_maskz_loadu_epi64(k, a.v + i), y = _mm512_maskz_loadu_epi64(k, a.a + i); Walk::mixed(v, y, k, s1, s2); Z x = _mm512_or_si512(v, _mm512_srli_epi64(v, 1)); x = _mm512_or_si512(x, _mm512_srli_epi64(x, 2)); all = _mm512_mask_and_epi64(all, k, all, x);
            _mm512_store_si512(at, _mm512_or_si512(_mm512_and_si512(y, all8(L32)), _mm512_srli_epi64(_mm512_and_si512(v, all8(HI)), 24))); for (int j = 0; j < c; j++) _mm_prefetch((const char*)(M8 + at[j]), _MM_HINT_T0); }
        w.zero = ~_mm512_reduce_and_epi64(all) & 0x1111111111111111ull;      // letters with which a window of F is complete
        Hash s; s.add(_mm512_reduce_add_epi64(s1), _mm512_reduce_add_epi64(s2)); s.add(w.x.v, (u64)w.x.p << 32 | w.q << 8 | w.g | 1 << 16); w.k = s.key(); memo.prefetch(w.k); _mm_prefetch((const char*)(M8 + at_(w.x)), _MM_HINT_T0);
    }
    Res go(const Way& u, u64* top, bool ask) {
        if (u.easy || stop) return u.x; Res R; const bool sh = THREADS > 1 && u.l >= SHARE; if (memo.known(u.k, sh, ask, R)) return R; const u64 w0 = work++; const L& a = u.o; const int q = u.q;
        Way way[16]; int n = 0; Res r[16], o[16]; std::fill(r, r + 16, NONE_); const u64 at = at_(u.x); int c = 0;
        for (int j = 0; j <= last_of(q); j++) {
            const int y = get_nib(u.x.v, j); if (y == 15) continue; const int me_ = c; c += y > 0; if (u.zero >> 4 * j & 1) continue; if (!y) { r[j] = EPS; continue; }
            Way& w = way[n++]; w.x = node(at, me_); w.j = j; w.g = u.g + (j ? 1 : -1); w.l = u.l - (j ? WO : WC); w.q = next_q(q, j); w.o = L{top, top + ((a.n + 15) & ~7), 0, nullptr}; const int lim = cap(w.l);
            for (int i = 0; i < a.n; i += 8) { const Walk::Eight e(a.v + i, a.a + i, a.n - i); if (const __mmask8 k = Walk::fits(e, j, lim)) Walk::kids(e, j, k, all8(ONE), w.o); } if (w.g < W && F_->rem[w.g] <= w.l) w.o.push(F_->rv[w.g], F_->at[w.g] | ONE); top += 2 * ((a.n + 15) & ~7); look(w);
        }
        if (top > stack.data() + stack.size() - 1024) die("list too long"); in_turn(n, sh && n ? me % n : 0, sh, o, [&](int i, bool ask) { return go(way[i], top, ask); }); for (int i = 0; i < n; i++) r[way[i].j] = o[i]; R = make(q, r, me); memo.put(u.k, R, use_of(work - w0)); return R;
    }
    void run(const Tree& X, bool self, Res* out) {            // self: X = F, a window does not count for itself
        u64* base = (u64*)(((u64)stack.data() + 63) & ~63ull); in_turn(W, me % W, THREADS > 1, out, [&](int o, bool ask) { L b{base, base + 8, 0, nullptr}; if (!self && F_->root[o].eps()) return NONE_; if (!self && F_->rem[o] <= SMAX - CTX * o) b.push(F_->rv[o], F_->at[o] | ONE); Way w; w.x = X.root[o]; w.q = 0; w.g = o; w.l = SMAX - CTX * o; w.o = b; look(w); return go(w, base + 16, ask); });
    }
};
static std::vector<Filter*> filter;
static void without(Tree& X, const Tree& F, bool self) {      // X loses all windows that contain one of F
    if (X.empty() || F.empty()) return; F_ = &F; memo.start(self ? Memo::SELF : Memo::FILTER); std::vector<std::array<Res, MAXW + 1>> out(THREADS); parallel([&](int th) { filter[th]->run(X, self, out[th].data()); }); for (int o = 0; o < W; o++) X.root[o] = out[0][o]; X.fix();
}
static void join_trees(Tree& X, const Tree& Y) {              // X gets the windows of Y too
    if (Y.empty()) return; if (X.empty()) { X = Y; return; } memo.start(Memo::JOIN); std::vector<std::array<Res, MAXW + 1>> out(THREADS); const bool all = THREADS > 1; parallel([&](int th) { in_turn(W, th % W, all, out[th].data(), [&](int o, bool ask) { return all ? unite<true>(X.root[o], Y.root[o], 0, th, ask) : unite(X.root[o], Y.root[o], 0, th); }); }); for (int o = 0; o < W; o++) X.root[o] = out[0][o]; X.fix();
}
// ---- numbers of windows
static struct Counter {                                       // the answers are kept in the memo
    struct alignas(64) Seen { u64 n = 0; }; std::vector<Seen> seen; u64 nodes = 0; static int whole(u64 v, int q) { int n = 0; for (int j = 0; j <= last_of(q); j++) n += !get_nib(v, j); return n; } static u64 id(Res r, int q) { return at_(r) << 20 | (u64)q << 16 | (inner_(r.v) & letters_of(q)); }      // the same block can stand for other letters
    static Key name(Res r, int q) { Hash h; h.add(id(r, q), 1 << 24); return h.key(); }
    Res behind(Res r, int q, int d, int th, bool ask) {      // d = letters before; the number is in v
        const u32 in = inner_(r.v) & letters_of(q); if (!in) return Res{0, 0}; const Key k = name(r, q); Res a; const bool sh = THREADS > 1 && d + SHARE <= M; if (memo.known(k, sh, ask, a)) return a; const u64 at = at_(r); int l[16], n = 0; for (u32 x = in; x; x &= x - 1) l[n++] = next_q(q, __builtin_ctz(x));
        Res o[16]; in_turn(n, sh ? th % n : 0, sh, o, [&](int i, bool ask) { return behind(node(at, i), l[i], d + 1, th, ask); }); u64 s = 0; for (int i = 0; i < n; i++) s += whole(M8[at + i], l[i]) + o[i].v; seen[th].n += n; a = Res{s, 0}; memo.put(k, a, use_of(n)); return a;
    }
    u64 all(const Tree& X) {
        std::vector<u64> out(THREADS); seen.assign(THREADS, {}); parallel([&](int th) { Res o[MAXW + 1]; in_turn(W, th % W, THREADS > 1, o, [&](int i, bool ask) { const Res r = X.root[i]; return r.none() || r.eps() ? Res{0, 0} : behind(r, 0, 0, th, ask); });
            u64 s = 0; for (int i = 0; i < W; i++) if (const Res r = X.root[i]; !r.none()) s += r.eps() ? 1 : whole(r.v, 0) + o[i].v; out[th] = s; }, X.empty()); for (auto& x : seen) nodes += x.n; return out[0];
    }
    // windows with 0, 1, 2, ... letters
    static std::vector<u64> by_length(const Tree& X) {
        struct B { u64 p; u8 c, q[16]; }; std::vector<B> b; std::unordered_map<u64, u32> at; auto go = [&](auto&& self, Res r, int q) -> void { const u32 in = inner_(r.v) & letters_of(q); if (!in || !at.emplace(id(r, q), (u32)b.size()).second) return; B x{at_(r), 0, {}}; for (u32 z = in; z; z &= z - 1) x.q[x.c++] = next_q(q, __builtin_ctz(z)); b.push_back(x); for (int i = 0; i < x.c; i++) self(self, node(x.p, i), x.q[i]); };
        for (int o = 0; o < W; o++) if (!X.root[o].none() && !X.root[o].eps()) go(go, X.root[o], 0); std::vector<std::array<u32, 16>> to(b.size()); for (size_t i = 0; i < b.size(); i++) for (int c = 0; c < b[i].c; c++) { const auto it = at.find(id(node(b[i].p, c), b[i].q[c])); to[i][c] = it == at.end() ? ~0u : it->second; }
        std::vector<u64> out(MAXM + 2, 0), f(b.size(), 0), g(b.size()); for (int o = 0; o < W; o++) if (X.root[o].eps()) out[0]++; else if (!X.root[o].none()) out[1] += whole(X.root[o].v, 0);
        for (int n = 1; n <= MAXM; n++) { tasks(b.size(), [&](size_t i, int) { u64 s = 0; for (int c = 0; c < b[i].c; c++) s += (n == 1 ? whole(node(b[i].p, c).v, b[i].q[c]) : 0) + (to[i][c] == ~0u ? 0 : f[to[i][c]]); g[i] = s; }, b.size() < 10000, 1024); f.swap(g); for (int o = 0; o < W; o++) if (!X.root[o].none() && !X.root[o].eps()) { const auto it = at.find(id(X.root[o], 0)); if (it != at.end()) out[n + 1] += f[it->second]; } } return out;
    }
} counter;
// ---- mirror images. They are read from left to right, so the windows are read backwards from their ends. A situation = the places in the graph where the windows with this
// ending can be, each with a list: for every closed colour of the beginning (most recent first) its number among the closed colours of the ending, or 15 if it is not there
static struct Turner {
    static constexpr u64 ID = (1ull << 48) - 1, ROOT = ID - 255; static constexpr size_t SPACE = 1ull << 36, BIG = 1 << 11, GIANT = 1 << 18;
    struct Elem { u64 list, x; u64 id() const { return x & ID; } }; struct Edge { u64 x; u64 to() const { return x & ID; } int j() const { return x >> 48 & 255; } int q() const { return x >> 56; } };      // x: place, then letter, then closed colours before the letter
    struct Raw { u64 of; Edge e; }; struct Item { Res r; u64 id; int q, h; }; struct Mine { std::vector<Raw> raw; std::vector<Item> now, next, ends; u64 used = 0, id = 0, end = 0; Elem *room_ = nullptr, *lists[2] = {}; };
    std::atomic<u64>*tab = nullptr, *last = nullptr, ids{0}; u64* who = nullptr; Edge* edge = nullptr; int most = 0, bits = 0, shift = 64; u64 edges = 0; std::vector<Mine> mine; std::atomic<bool> full{false};      // places have numbers in the order in which they are found; edges that lead to place i: from last[i - 1] to last[i]
    static u64 inc(u64 x) { return x + (0x1111111111111111ull & ~(x & x >> 1 & x >> 2 & x >> 3)); }      // all numbers but 15 + 1
    static u64 dec(u64 x, int k) { auto f = [&](u64 e) { return e - (((e + (127ull - k) * 0x0101010101010101ull) >> 7 & 0x0101010101010101ull) - ((e + 0x7171717171717171ull) >> 7 & 0x0101010101010101ull)); }; return f(x & 0x0f0f0f0f0f0f0f0full) | f(x >> 4 & 0x0f0f0f0f0f0f0f0full) << 4; }      // those above k - 1
    void open() { most = 36; tab = room<std::atomic<u64>>(8ull << most); who = room<u64>(8ull << most); last = room<std::atomic<u64>>(8ull << most) + 1; edge = room<Edge>(8ull << 38); mine = std::vector<Mine>(THREADS); for (auto& m : mine) for (Elem** x : {&m.room_, &m.lists[0], &m.lists[1]}) *x = room<Elem>(SPACE); }
    u64 place(Res r, int q, int h, bool& fresh, Mine& m) {
        static constexpr u64 LOW = (1ull << 40) - 1, STEP = 1 << 10; Hash s; s.add(r.v, (u64)r.p << 32 | q << 8 | h); const Key k = s.key(); for (u64 i = k.b >> shift;; i = (i + 1) & ((1ull << bits) - 1)) {
            u64 x = tab[i].load(std::memory_order_acquire); if (!x) { if (m.id == m.end) { m.id = ids.fetch_add(STEP); m.end = m.id + STEP; memset((void*)(last + m.id), 0, STEP * 8); } who[m.id] = k.a; if (tab[i].compare_exchange_strong(x, (k.a & ~LOW) | (m.id + 1), std::memory_order_release, std::memory_order_acquire)) { fresh = true; m.used++; return m.id++; } }
            if (!((x ^ k.a) & ~LOW) && who[(x & LOW) - 1] == k.a) { fresh = false; return (x & LOW) - 1; }
        }
    }
    // f(first, end, thread) for pieces of 0..n-1, one for each thread
    template <class F> static void pieces(u64 n, bool small, F f) { if (small || THREADS == 1) { f(0, n, 0); return; } parallel([&](int th) { f((u64)((u128)n * th / THREADS), (u64)((u128)n * (th + 1) / THREADS), th); }); }
    // finds all places of the graph and for each of them where one can come from. false: the table is too small
    bool look(const Tree& A, int b) {
        bits = b; shift = 64 - b; full = false; const u64 size = 1ull << b, each = size / 4 * 3 / THREADS; pieces(size, b < 14, [&](u64 f, u64 e, int) { memset((void*)(tab + f), 0, (e - f) * 8); }); ids = 0; for (auto& m : mine) m.raw.clear(), m.now.clear(), m.next.clear(), m.ends.clear(), m.used = m.id = m.end = 0;
        for (int o = 0; o < W; o++) if (!A.root[o].none()) mine[0].now.push_back({A.root[o], ROOT + o, 0, o});
        while (!stop) {
            struct Part { const Item* at; size_t n; }; std::vector<Part> part; size_t n = 0; for (auto& m : mine) { n += m.now.size(); for (size_t i = 0; i < m.now.size(); i += 64) part.push_back({&m.now[i], std::min<size_t>(64, m.now.size() - i)}); } if (!n) break;
            tasks(part.size(), [&](size_t i, int th) {
                Mine& m = mine[th]; for (size_t z = 0; z < part[i].n; z++) {
                    if (full) return; const Item x = part[i].at[z]; int c = 0; for (int j = 0; j <= last_of(x.q); j++) {
                        const int y = get_nib(x.r.v, j); if (y == 15) continue; const Res k = y ? node(at_(x.r), c++) : EPS; const int q = next_q(x.q, j), h = x.h + (j ? 1 : -1); bool fresh; const u64 id = place(k, q, h, fresh, m); m.raw.push_back({id, {x.id | (u64)j << 48 | (u64)x.q << 56}}); last[id].fetch_add(1, std::memory_order_relaxed);
                        if (fresh) { if (m.used + 16 > each) { full = true; return; } (y ? m.next : m.ends).push_back({k, id, q, h}); }
                    } } }, n < 500);
            if (full) return false; for (auto& m : mine) m.now.swap(m.next), m.next.clear();
        }
        if (stop) return true; std::vector<u64> sum(THREADS + 1, 0); const u64 count = ids; const bool small = count < 20000; pieces(count, small, [&](u64 f, u64 e, int th) { u64 s = 0; for (u64 i = f; i < e; i++) s += last[i].load(std::memory_order_relaxed); sum[th + 1] = s; }); for (int t = 0; t < THREADS; t++) sum[t + 1] += sum[t]; edges = sum[THREADS];
        pieces(count, small, [&](u64 f, u64 e, int th) { u64 s = sum[th]; for (u64 i = f; i < e; i++) { const u64 c = last[i].load(std::memory_order_relaxed); last[i].store(s, std::memory_order_relaxed); s += c; } }); tasks(THREADS, [&](size_t t, int) { for (auto& x : mine[t].raw) edge[last[x.of].fetch_add(1, std::memory_order_relaxed)] = x.e; }, small); return true;
    }
    // one letter back: the elements after it, sorted by letter. begin[j] = where letter j starts; returns the letters that complete a window
    struct Back { u64 l, up, dn; int m; bool hu, hd; int qm; Back(u64 list, int q) : l(list), up(0), dn(0), m(0), hu(false), hd(false), qm(q) { const int f = l & 15; m = f == 15 ? qm + 1 : f + 1; }
        int letter(Edge e) const { return e.j() ? 0 : m; } Elem step(Edge e) {
            const int j = e.j(), q = e.q(); if (!j) { if (!hd) { const int f = l & 15; dn = l >> 4 | 15ull << 60; if (f != 15) dn = dec(dn, f); hd = true; } return {dn, e.to() | (u64)q << 48}; }
            if (!hu) up = inc(l), hu = true; u64 y = up; if (j <= q) { const u64 lo = (1ull << 4 * (j - 1)) - 1; y = (up & lo) | (up & ~lo) << 4; } return {y, e.to() | (u64)q << 48}; } };
    static Key name(const Elem* a, size_t n, int qm) { Hash s; u64 x = 0, y = 0; for (size_t i = 0; i < n; i++) { Hash z; z.add(a[i].list, a[i].id()); x += z.a; y += z.b; } s.add(x, y); s.add(n, qm | 1 << 20); return s.key(); }
    // all lists for the letter before, sorted by letter into t; c = their lengths, done = letters that complete a window. Returns the end
    Elem* back(const Elem* a, size_t n, int qm, Elem* t, size_t* c, u32& done) const {
        size_t w[16]; done = 0; std::fill(c, c + 16, 0); for (size_t i = 0; i < n; i++) { const Back b(a[i].list, qm); for (u64 z = last[a[i].id() - 1], e = last[a[i].id()]; z < e; z++) { const int j = b.letter(edge[z]); c[j]++; if (edge[z].to() >= ROOT) done |= 1u << j; } } size_t s = 0; for (int j = 0; j < 16; j++) w[j] = s, s += c[j];
        for (size_t i = 0; i < n; i++) { Back b(a[i].list, qm); for (u64 z = last[a[i].id() - 1], e = last[a[i].id()]; z < e; z++) t[w[b.letter(edge[z])]++] = b.step(edge[z]); } return t + s;
    }
    // endings of the mirror images after this beginning, which has d letters and qm closed colours; t = free memory
    Res go(const Elem* a, size_t n, int qm, Elem* t, int d, int th, bool ask) {
        if (stop) return NONE_; const Key k = name(a, n, qm); Res R; const bool sh = THREADS > 1 && d + SHARE <= M; if (memo.known(k, sh, ask, R)) return R; size_t c[16], at[16]; u32 done; Elem* const end = back(a, n, qm, t, c, done); if (end > mine[th].room_ + SPACE / sizeof(Elem)) die("no room for mirror images");
        int l[16], nl = 0; for (int j = 0; j < 16; j++) { at[j] = j ? at[j - 1] + c[j - 1] : 0; if (c[j]) l[nl++] = j; } Res r[16], o[16]; std::fill(r, r + 16, NONE_); in_turn(nl, sh ? th % nl : 0, sh, o, [&](int i, bool ask) { const int j = l[i]; return done >> j & 1 ? EPS : go(t + at[j], c[j], next_q(qm, j), end, d + 1, th, ask); });
        for (int i = 0; i < nl; i++) r[l[i]] = o[i]; const Res x = make(qm, r, th); memo.put(k, x, 3); return x;
    }
    // Long lists. All of them with the same number of letters are done together: each is taken by one thread (the longest by all threads together), the short lists that follow are
    // solved at once, the long ones wait for the next turn. Then the answers go back
    struct Long { const Elem* a; size_t n; int qm; std::array<Res, 16> r; std::array<int, 16> kid; Res x; };
    void sorted(Long& L, const size_t* c, u32 done, Elem* t, int d, int th, std::vector<Long>& next, std::unordered_map<u64, int>& have, std::mutex& mx) {      // t = its lists for the next letter
        L.r.fill(NONE_); L.kid.fill(-1); for (int j = 0; j < 16; t += c[j], j++) if (c[j]) {
            const int q = next_q(L.qm, j); if (done >> j & 1) { L.r[j] = EPS; continue; } if (c[j] < BIG) { L.r[j] = go(t, c[j], q, mine[th].room_, d + 1, th, false); continue; }
            const Key k = name(t, c[j], q); std::lock_guard<std::mutex> g(mx); const auto [it, fresh] = have.emplace(k.a ^ rol(k.b, 32), (int)next.size()); if (fresh) next.push_back({t, c[j], q, {}, {}, NONE_}); L.kid[j] = it->second;
        }
    }
    void run(const Tree& A, Tree& X) {                        // X = mirror images of the windows of A
        int b = std::max(10 + 32 - __builtin_clz(THREADS), bits - 1); while (!look(A, b)) if (++b > most) die("table for mirror images full"); X.clear(); if (stop) return; std::vector<Elem> top[MAXW + 1]; for (auto& m : mine) for (auto& x : m.ends) top[x.h].push_back({~0ull, x.id | (u64)x.q << 48});
        std::vector<std::vector<Long>> turn(1); for (int h = 0; h < W; h++) turn[0].push_back({top[h].data(), top[h].size(), 0, {}, {}, NONE_}); const bool alone = edges < 2000; std::vector<Elem*> at(THREADS);
        for (int d = 0; !turn[d].empty() && !stop; d++) {     // d letters
            turn.emplace_back(); auto &now_ = turn[d], &next = turn[d + 1]; std::unordered_map<u64, int> have; std::mutex mx; for (int t = 0; t < THREADS; t++) at[t] = mine[t].lists[d & 1]; std::vector<size_t> order(now_.size()); for (size_t i = 0; i < order.size(); i++) order[i] = i; std::sort(order.begin(), order.end(), [&](size_t x, size_t y) { return now_[x].n > now_[y].n; }); size_t huge = 0;
            for (; THREADS > 1 && huge < order.size() && now_[order[huge]].n > GIANT; huge++) {
                Long& L = now_[order[huge]]; std::vector<u64> sum(L.n + 1, 0); for (size_t i = 0; i < L.n; i++) sum[i + 1] = sum[i] + last[L.a[i].id()] - last[L.a[i].id() - 1]; const u64 E = sum[L.n]; std::vector<std::array<size_t, 16>> c(THREADS); std::atomic<u32> done{0}; Elem* const t = at[0]; at[0] += E;
                auto each = [&](u64 f, u64 e, auto g) { for (size_t i = std::upper_bound(sum.begin(), sum.end(), f) - sum.begin() - 1; f < e; i++) { Back b(L.a[i].list, L.qm); const u64 z0 = last[L.a[i].id() - 1]; for (const u64 z1 = std::min(e, sum[i + 1]); f < z1; f++) g(b, edge[z0 + f - sum[i]]); } };
                pieces(E, false, [&](u64 f, u64 e, int th) { u32 y = 0; auto& x = c[th]; x.fill(0); each(f, e, [&](Back& b, Edge w) { const int j = b.letter(w); x[j]++; if (w.to() >= ROOT) y |= 1u << j; }); done |= y; });
                size_t len[16], s = 0; for (int j = 0; j < 16; j++) { len[j] = 0; for (int th = 0; th < THREADS; th++) { const size_t x = c[th][j]; c[th][j] = s; s += x; len[j] += x; } }
                pieces(E, false, [&](u64 f, u64 e, int th) { auto& x = c[th]; each(f, e, [&](Back& b, Edge w) { t[x[b.letter(w)]++] = b.step(w); }); }); sorted(L, len, done, t, d, 0, next, have, mx);
            }
            tasks(order.size() - huge, [&](size_t i, int th) { Long& L = now_[order[huge + i]]; size_t c[16]; u32 done; Elem* const t = at[th]; at[th] = back(L.a, L.n, L.qm, t, c, done); sorted(L, c, done, t, d, th, next, have, mx); }, alone);
        }
        for (int d = turn.size() - 2; d >= 0; d--) tasks(turn[d].size(), [&](size_t i, int th) { Long& L = turn[d][i]; for (int j = 0; j < 16; j++) if (L.kid[j] >= 0) L.r[j] = turn[d + 1][L.kid[j]].x; L.x = make(L.qm, L.r.data(), th); }, turn[d].size() < 100);
        for (int h = 0; h < W; h++) X.root[h] = turn[0][h].x; X.fix(); if (edges > 1 << 26) { madvise((void*)edge, edges * 8, MADV_DONTNEED); for (auto& m : mine) for (Elem* x : {m.room_, m.lists[0], m.lists[1]}) madvise((void*)x, SPACE, MADV_DONTNEED); }
    }
} turner;
// ---- a new store without what is not used any more
static u64 live_words = 0; static Tree given; static std::vector<Tree*> more_trees; static std::vector<Tree> kept; static bool keep = false, narrow_file = false;      // the windows that every round found, if they are kept; the other half is from a file with places of 32 bits; given = windows that count as won from the start; more_trees = other sets in use
static void collect(u64 expect = 0) {                                       // everything in use goes to the other half of the store
    static std::atomic<u64>* to = nullptr; if (!to) to = room<std::atomic<u64>>(store.WORDS * 4);      // the new place of a block (at half its old place); 0 = not moved, 1 = a thread is on it
    const u64* o8 = M8; const u32* o4 = M4; const int from = store.now_; const u64 used = store.top; int b = store.bits; while (b < store.most && std::max(store.blocks(), expect) > 3ull << b >> 3) b++; if (b > store.bits) store.table(b); else parallel([&](int th) { const u64 n = store.mask + 1, a = n * th / THREADS, b = n * (th + 1) / THREADS; memset((void*)(store.tab + a), 0, (b - a) * 8); });
    const u64 clear = narrow_file ? ~HI : ~0ull; narrow_file = false; auto moved = [](u64 v, u64 p) { return Res{(v & ~HI) | (p >> 32) << 56, (u32)p}; };
    auto go = [&](auto&& self, Res r, int q, int th, int d, bool ask) -> Res {
        const u32 in = inner_(r.v) & letters_of(q); if (!in || stop == FULL) return r; const u64 at = at_(r); std::atomic<u64>& f = to[at >> 1]; u64 x = f.load(std::memory_order_acquire); const bool sh = THREADS > 1 && d + SHARE <= M; if (!x && sh && f.compare_exchange_strong(x, 1)) x = 0; if (x > 1) return moved(r.v, x); if (x && ask) return PEND;
        Res k[16]; int l[16], c = 0; for (u32 z = in; z; z &= z - 1) l[c++] = __builtin_ctz(z); in_turn(c, sh ? th % c : 0, sh, k, [&](int i, bool ask) { return self(self, Res{o8[at + i] & clear, o4[2 * at - 1 - i]}, next_q(q, l[i]), th, d + 1, ask); }); u64 w[16]; u32 t[16]; for (int i = 0; i < c; i++) w[i] = k[i].v, t[i] = k[i].p;
        const u64 p = store.block(c, w, t, th); f.store(p, std::memory_order_release); return moved(r.v, p);
    };
    std::vector<Tree*> live{&T, &N, &given}; live.insert(live.end(), more_trees.begin(), more_trees.end()); for (auto& x : kept) live.push_back(&x); const int n = live.size() * W; std::vector<Res> out((size_t)n * THREADS);
    for (;;) { store.use(from ^ 1); for (auto& m : store.mine) m.blocks = 0; parallel([&](int th) { Res* o = &out[(size_t)n * th]; for (int a = 0; a < n; a += W) { const Tree* X = live[a / W]; in_turn(W, th % W, THREADS > 1, o + a, [&](int i, bool ask) { const Res r = X->root[i]; return r.none() || r.eps() ? r : go(go, r, 0, th, 0, ask); }); } });
        if (stop != FULL || store.bits >= store.most) break; stop = 0; madvise((void*)to, used * 4 + 8, MADV_DONTNEED); store.table(store.bits + 1); }      // the table was too small: once more with a larger one
    for (int a = 0; a < n; a++) live[a / W]->root[a % W] = out[a]; for (Tree* X : live) X->fix(); live_words = store.top; madvise((void*)o8, used * 8, MADV_DONTNEED); madvise((void*)to, used * 4 + 8, MADV_DONTNEED); if (stop == FULL) die("out of room for the graph");
}
// ---- a file with everything: the windows of the last round, all others, those of every round (if kept), and the part of the store that they use
struct Head { u64 magic, W, K, SA, SB, CAP, size, round, sets, words; }; static constexpr u64 MAGIC = 0x3148504152475731ull, WIDE = 1ull << 63;      // WIDE: places of 40 bits
static bool save_state(const std::string& f, int s, int r) {  // goes on with round r of size s
    collect(); const std::string tmp = f + ".new"; FILE* o = fopen(tmp.c_str(), "wb"); if (!o) { printf("cannot write %s\n", tmp.c_str()); return false; } const Head h{MAGIC | (HI ? WIDE : 0), (u64)W, (u64)K, (u64)SA, (u64)SB, (u64)CAP, (u64)s, (u64)r, 2 + kept.size(), store.top}; bool ok = fwrite(&h, sizeof h, 1, o) == 1;
    auto put = [&](const Tree& X) { for (int i = 0; i < W; i++) { const u64 a[2] = {X.root[i].v, X.root[i].p}; ok = ok && fwrite(a, 16, 1, o) == 1; } }; put(T); put(N); for (auto& x : kept) put(x); for (u64 at = 0; ok && at < h.words;) { const u64 n = std::min<u64>(1 << 24, h.words - at); ok = fwrite(M8 + at, 8, n, o) == n; at += n; } ok = !fclose(o) && ok && !rename(tmp.c_str(), f.c_str()); printf("%s: size %d, round %d, %.3f GB%s\n", f.c_str(), s, r, h.words * 8e-9, ok ? "" : ", FAILED"); return ok;
}
static void load_state(const char* f, int& s, int& r) {
    FILE* o = fopen(f, "rb"); if (!o) die("cannot read the file"); Head h; if (fread(&h, sizeof h, 1, o) != 1 || (h.magic & ~WIDE) != MAGIC) die("not a file of this program"); if ((h.magic & WIDE) && !HI) die("the file belongs to another question"); narrow_file = HI && !(h.magic & WIDE); if (h.W != (u64)W || h.K != (u64)K || h.SA != (u64)SA || h.SB != (u64)SB || h.CAP != (u64)CAP) die("the file belongs to another question");
    auto get = [&](Tree& X) { X.clear(); for (int i = 0; i < W; i++) { u64 a[2]; if (fread(a, 16, 1, o) != 1) die("file is cut off"); X.root[i] = Res{narrow_file ? a[0] == ~0ull ? a[0] : a[0] & ~HI : a[0], (u32)a[1]}; } X.fix(); }; get(T); get(N); kept.resize(h.sets - 2); for (auto& x : kept) get(x); for (u64 at = 0; at < h.words;) { const u64 n = std::min<u64>(1 << 24, h.words - at); if (fread(M8 + at, 8, n, o) != n) die("file is cut off"); at += n; } fclose(o); store.top = h.words; s = h.size; r = h.round; collect(h.words / 4);
}
static void save(const char* f) {
    if (!build_tables(M)) { printf("numbers too large for %s\n", f); return; } std::vector<u64> s; auto go = [&](auto&& self, Res r, int q, u128 k, int d) -> void { for (int j = 0; j <= last_of(q); j++) { const int x = get_nib(r.v, j); if (x == 15) continue; const u128 y = put(k, d, j); if (!x) s.push_back(old_rank(decode(ends_at(y, d + 1)))); else self(self, kid(r, j, q), next_q(q, j), y, d + 1); } };
    for (int o = 0; o < W; o++) if (!T.root[o].none() && !T.root[o].eps()) go(go, T.root[o], 0, (u128)o << 124, 0); std::sort(s.begin(), s.end());
    FILE* o = fopen(f, "wb"); if (!o) { printf("cannot write %s\n", f); return; } u64 h[8] = {(u64)W, (u64)K, (u64)M, (u64)SA, (u64)SB, (u64)SMAX, 99, s.size()}; bool ok = fwrite(h, 8, 8, o) == 8 && fwrite(s.data(), 8, s.size(), o) == s.size(); ok = !fclose(o) && ok; printf("%s: %zu windows%s\n", f, s.size(), ok ? "" : ", FAILED");
}
static void setup(int smax) {
    SMAX = smax; CTX = SB; WC = SA; WO = SA + SB; WL = std::max(WO, WC); M = 0; for (int o = 0; o < W; o++) for (int r = 0; r < W; r++) for (int up = 0; up <= 60; up++) { int down = o + up - r; if (down >= 0 && CTX * o + WO * up + WC * down <= SMAX) M = std::max(M, up + down); } if (M > (K > 14 ? 28 : MAXM)) die("windows too long");
}
static size_t resident() { FILE* f = fopen("/proc/self/statm", "r"); long a = 0, b = 0; if (f) { if (fscanf(f, "%ld %ld", &a, &b) != 2) b = 0; fclose(f); } return (size_t)b * sysconf(_SC_PAGESIZE); }
static double free_memory() { FILE* f = fopen("/proc/meminfo", "r"); if (!f) return 1e18; char l[128]; double x = 1e18; while (fgets(l, 128, f)) if (sscanf(l, "MemAvailable: %lf", &x) == 1) { x *= 1024; break; } fclose(f); return x; }
static double peak() { struct rusage r; getrusage(RUSAGE_SELF, &r); 
#ifdef __APPLE__
    return r.ru_maxrss * 1e-9;
#else
    return r.ru_maxrss * 1024e-9;
#endif
}
// ---- which windows does a win need? From the windows of all rounds: every window gets an insert after which every colour leads to a window of an earlier round. Windows that are
// needed anyway cost nothing. Written as lines: round, letters, window, window with the insert Z (or the word given, if it counts as won from the start); the last line is the empty board or the target. strategy.cpp and write_proof.cpp (branch
// claude/project-thread-13r1gc) make a strategy file and a proof from it
struct KeyHash { size_t operator()(u128 k) const { return mix((u64)k ^ mix((u64)(k >> 64))); } }; using Words = std::unordered_map<u128, std::array<i16, 3>, KeyHash>;      // window -> round, cuts of the insert
static u128 same_as(const Word& w) { return std::min(encode(w), encode(mirror(w))); }      // a window and its mirror image have one entry
static Word with_insert(const Word& w, int gl, int gr, int c) { Word f; f.o = w.o; f.m = 0; for (int e = 0; e <= w.m; e++) { if (e == gl) f.a[f.m++] = c; if (e == gr) f.a[f.m++] = -1; if (e < w.m) f.a[f.m++] = w.a[e]; } return f; }
// open intervals at every cut of a word: numbers cl[e] to nn[e] - 1 of the list q
struct Cuts { u8 q[MAXM + MAXW + 4]; int cl[MAXM + 6], nn[MAXM + 6]; Cuts(const Word& w) { int c = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i; for (int e = 0; e <= w.m; e++) { cl[e] = c; nn[e] = n; if (e == w.m) break; if (w.a[e] < 0) c++; else q[n++] = w.a[e]; } } };
static Word part(const Word& f, const Cuts& c, int b, int e) { Word w; w.o = c.nn[b] - c.cl[b]; w.m = e - b; int nm[40], u = 0; std::fill(nm, nm + 40, -1); for (int i = c.cl[b]; i < c.nn[b]; i++) nm[c.q[i]] = u++; for (int i = b; i < e; i++) { const int z = f.a[i]; if (z < 0) w.a[i - b] = -1; else { if (nm[z] < 0) nm[z] = u++; w.a[i - b] = nm[z]; } } return w; }
// the end of the first window of the set that begins at cut b of f, -1: none
static int first_end(const Tree& A, const Word& f, const Cuts& c, int b) {
    const int o = c.nn[b] - c.cl[b]; if (o >= W) return -1; Res x = A.root[o]; if (x.eps()) return b; if (x.none()) return -1; u8 L[40]; int u = o, h = o, q = 0; for (int i = 0; i < o; i++) L[i] = c.q[c.nn[b] - 1 - i];
    for (int e = b; e < f.m; e++) { int r = 0; if (f.a[e] < 0) h--; else { int at = h; while (at < u && L[at] != f.a[e]) at++; r = at - h + 1; if (at == u) u++; for (int j = at; j > 0; j--) L[j] = L[j - 1]; L[0] = f.a[e]; h++; } if (r > 15 || h >= W + (e + 1 < f.m)) return -1; const int y = get_nib(x.v, r); if (y == 15) return -1; if (!y) return h < W ? e + 1 : -1; x = kid(x, r, q); q = next_q(q, r); }
    return -1;
}
static bool covers(const Tree& A, const Word& w) { const Cuts c(w); return first_end(A, w, c, 0) >= 0; }
// a window as text, the way text() writes it: A[aBCA]bca = A is open at the left cut, then it ends, B, C and A begin and are open at the right cut
static Word parse(const char* s) { Word w; bool in = false; for (; *s && *s != ']'; s++) if (*s == '[') in = true; else if (*s >= 'A' && *s <= 'Z') { if (in) w.a[w.m++] = *s - 'A'; else w.o++; } else if (in && *s >= 'a') w.a[w.m++] = -1; return w; }
static Tree tree_of(const Word& w) {                          // the set with this window only
    const u128 k = encode(w); std::vector<int> qs; int q = 0; for (int e = 0; e < w.m; e++) { qs.push_back(q); q = next_q(q, letter(k, e)); } Res x = EPS; for (int e = w.m - 1; e >= 0; e--) { Res r[16]; std::fill(r, r + 16, NONE_); r[letter(k, e)] = x; x = make(qs[e], r, 0); } Tree t; t.root[w.o] = x; t.fix(); return t; }
static Tree both_ways(const Word& w) { Tree t = tree_of(w); join_trees(t, tree_of(mirror(w))); return t; }
// f(window) for every window of a file, or for the one that is written there
template <class F> static void each_window(const char* a, F f) { if (strchr(a, '[')) { f(parse(a)); return; } FILE* o = fopen(a, "r"); if (!o) die("a file with windows is missing"); char l[512]; while (fgets(l, 512, o)) if (strchr(l, '[')) f(parse(l)); fclose(o); }
static int make_plan(const char* file, const char* target) {
    static constexpr int GIVEN = 99;
    const int R = kept.size(); std::vector<Tree> upto(R + 1); std::vector<double> cost(R + 1, 0); u64 sum = 0; for (int i = 1; i <= R; i++) { upto[i] = upto[i - 1]; join_trees(upto[i], kept[i - 1]); memo.start(Memo::COUNT); sum += counter.all(kept[i - 1]); cost[i] = std::pow(2.0, 0.3 * std::log2(2.0 + sum)); }
    std::vector<std::vector<u128>> todo(R + 2); Words plan; int R1 = R + 1; u128 aim = same_as(Word()); if (target) { const Word w = parse(target); for (R1 = 1; R1 <= R; R1++) { const Cuts c(w); bool in = false; for (int b = 0; b <= w.m && !in; b++) in = first_end(upto[R1], w, c, b) >= 0; if (in) break; } if (R1 > R) { printf("%s does not win\n", target); return 1; } printf("%s wins in round %d of %d\n", target, R1, R); aim = same_as(w); }
    plan[aim] = {(i16)R1, -1, -1}; todo[R1].push_back(aim); struct Job { u128 k; int gl, gr; std::vector<std::pair<u128, int>> need; }; double last = now();
    for (int B = R + 1; B >= 1; B--) for (size_t at = 0; at < todo[B].size();) {
        const size_t n = std::max<size_t>(1, std::min<size_t>((todo[B].size() - at) / 4, 4096)); std::vector<Job> job(n); std::atomic<int> bad{0}; for (size_t i = 0; i < n; i++) job[i] = {todo[B][at + i], -1, -1, {}}; at += n;
        tasks(n, [&](size_t i, int) {
            Job& J = job[i]; const Word w = decode(J.k); const Cuts c(w); if (!given.empty() && first_end(given, w, c, 0) == w.m) { J.gl = GIVEN; return; } u32 used = 0; for (int j = 0; j < c.nn[w.m]; j++) used |= 1u << c.q[j]; double best = 1e300; const Tree& A = upto[B - 1];
            for (int gl = 0; gl <= w.m; gl++) for (int gr = gl; gr <= w.m && c.nn[gr] - c.cl[gr] < W; gr++) {
                if (c.cl[gr] != c.nn[gl] && !(c.cl[gr] <= c.nn[gl] && c.cl[gr] >= c.nn[gl])) continue; u32 met = 0; for (int j = c.cl[gl]; j < c.nn[gr]; j++) met |= 1u << c.q[j]; u32 ids = used & ~met; if (used != below(K)) ids |= 1u << __builtin_ctz(~used);
                struct Hit { int id, b, e; }; std::vector<Hit> hit; bool ok = true; for (u32 z = ids; z && ok; z &= z - 1) { const int id = __builtin_ctz(z); const Word f = with_insert(w, gl, gr, id); const Cuts d(f); ok = false; for (int b = 0; b <= gr + 1; b++) { int e = first_end(A, f, d, b); if (e < 0) continue; if (e == b) { if (b < f.m) e++; else continue; } if (e < gl + 1) continue; hit.push_back({id, b, e}); ok = true; } } if (!ok) continue;
                double sum = 1e-6 * (gr - gl); std::vector<std::pair<u128, int>> need; for (u32 z = ids; z && sum < best; z &= z - 1) { const int id = __builtin_ctz(z); const Word f = with_insert(w, gl, gr, id); const Cuts d(f); double lo = 1e300; std::pair<u128, int> nk;
                    for (auto& h : hit) if (h.id == id) { const Word x = part(f, d, h.b, h.e); const u128 k = same_as(x); auto it = plan.find(k); int r; bool have = it != plan.end(); if (have) r = it->second[0]; else { int a = 1, e = B - 1; while (a < e) { const int m = (a + e) / 2; if (covers(upto[m], x)) e = m; else a = m + 1; } r = a; } for (auto& y : need) have |= y.first == k; if (r >= B) continue; const double p = have ? 0 : cost[r]; if (p < lo) lo = p, nk = {k, r}; }
                    sum += lo; need.push_back(nk); }
                if (sum < best) best = sum, J.gl = gl, J.gr = gr, J.need = need;
            }
            if (J.gl < 0) bad = 1; }, n < 8);
        for (auto& J : job) { if (J.gl < 0) { printf("no insert for %s of round %d\n", text(decode(J.k)).c_str(), B); return 1; } auto& e = plan[J.k]; e[1] = J.gl; e[2] = J.gr; if (J.gl == GIVEN) continue; for (auto& [k, r] : J.need) if (plan.emplace(k, std::array<i16, 3>{(i16)r, -1, -1}).second) todo[r].push_back(k); }
        if (now() > last + 20) { last = now(); printf("  plan: round %d, %zu windows\n", B, plan.size()); }
    }
    FILE* o = fopen(file, "w"); if (!o) { printf("cannot write %s\n", file); return 1; } u64 by[MAXM + 3] = {}; for (int B = 1; B <= R + 1; B++) for (u128 k : todo[B]) { const Word w = decode(k); const auto& e = plan[k]; by[w.m]++; if (e[1] == GIVEN) { fprintf(o, "%d %d %s given\n", B, w.m, text(w).c_str()); continue; } fprintf(o, "%d %d %s %s\n", B, w.m, text(w).c_str(), text(with_insert(w, e[1], e[2], 25)).c_str()); }
    const bool ok = !fclose(o); printf("%s: %zu windows are needed (up to mirror images)%s, %.0f s, by end points:", file, plan.size(), ok ? "" : ", FAILED", now()); for (int i = 0; i <= MAXM; i++) if (by[i]) printf(" %d:%llu", i, (unsigned long long)by[i]); printf("\n"); return ok ? 0 : 1;
}
// ---- rounds
#ifndef GRAPH_LIB                                             // closer.cpp uses everything above
int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: graph <omega> <C> <threads> board=N | ends=M | size=A,B,S  [from=S0] [most=N] [save=FILE] [resume=FILE] [keep=1] [list=FILE] [plan=FILE] [target=WINDOW] [won=WINDOW|FILE] [near=D] [mem=GB] [free=GB] [hours=H] [log=0/1/2] [memo=B] [table=B]\n"); return 2; }
    now(); W = atoi(argv[1]); K = atoi(argv[2]) - 1; THREADS = atoi(argv[3]); int last = 0, from = 0, logs = 1, mb = 25, tb = 25; double mem = 0, spare = 0.5, hours = 0; const char *savef = nullptr, *resume = nullptr, *listf = nullptr, *planf = nullptr, *target = nullptr; int near_d = 0; std::vector<Word> won_;
    for (int i = 4; i < argc; i++) { const char* a = argv[i]; auto val = [&](const char* k) { size_t n = strlen(k); return strncmp(a, k, n) ? nullptr : a + n; }; const char* v;
        if ((v = val("board="))) SA = 0, SB = 1, last = atoi(v) - 1; else if ((v = val("ends="))) SA = 1, SB = 0, last = atoi(v); else if ((v = val("size="))) { if (sscanf(v, "%d,%d,%d", &SA, &SB, &last) != 3) die("size=A,B,S"); }
        else if ((v = val("from="))) from = atoi(v); else if ((v = val("most="))) CAP = atoi(v) - 1; else if ((v = val("save="))) savef = v; else if ((v = val("resume="))) resume = v; else if ((v = val("keep="))) keep = atoi(v); else if ((v = val("list="))) listf = v; else if ((v = val("plan="))) planf = v, keep = true; else if ((v = val("target="))) target = v; else if ((v = val("won="))) each_window(v, [&](const Word& w) { won_.push_back(w); }); else if ((v = val("near="))) near_d = atoi(v); else if ((v = val("mem="))) mem = atof(v); else if ((v = val("free="))) spare = atof(v); else if ((v = val("hours="))) hours = atof(v);
        else if ((v = val("log="))) logs = atoi(v); else if ((v = val("memo="))) mb = atoi(v); else if ((v = val("table="))) tb = atoi(v); else if ((v = val("half="))) HALF = atoi(v); else { fprintf(stderr, "unknown option %s\n", a); return 2; } }
    if (W < 2 || W > MAXW || K < W || K > MAXK || THREADS < 1) die("sizes out of range"); setvbuf(stdout, nullptr, _IOLBF, 0); letters_for(K + 1); store.open(tb, 36); memo.open(mb); pool.open(THREADS); for (int i = 0; i < THREADS; i++) walk.push_back(new Walk), walk[i]->me = i, filter.push_back(new Filter), filter[i]->me = i; turner.open();
    setup(last); if (!from) from = last; bool won = false; int rounds = 0, r0 = 1; double tl[10] = {}, tz = 0; auto lap = [&](int i) { const double t = now(); if (i) tl[i] += t - tz; tz = t; }; double tw = 0, tu = 0, tc = 0, saved = 0; Stat total; auto big = [](u64 x) { return (unsigned long long)x; };
    if (resume) { load_state(resume, from, r0); printf("%s: size %d, round %d, %llu windows\n", resume, from, r0, big(counter.all(T) + counter.all(N))); if (from > last) die("the file is past this limit"); }
    std::thread([=] { for (;; usleep(200000)) { if (mem && resident() > mem * 1e9) stop = 1; if (hours && now() > hours * 3600) stop = 2; if (free_memory() < spare * 1e9) stop = 3; } }).detach();
    for (int s = from; s <= last && !won; s++) {
        setup(s); T.fix(); N.fix();
        for (int r = r0;; r++) {
            rounds++; r0 = 1; const Tree T0 = T, N0 = N; const double t0 = now(); LEAST = std::min(T.least, N.least); LEASTNEW = N.least; memo.start(r == 1 ? Memo::FULL_WALK : Memo::WALK);
            std::vector<std::array<Res, MAXW + 1>> out(THREADS); parallel([&](int th) { walk[th]->run(r == 1, out[th].data()); }); Tree k; for (int o = 0; o < W; o++) k.root[o] = out[0][o]; k.fix(); Stat st; for (auto w : walk) st.add(w->st); total.add(st);
            const double t1 = now(); lap(0); without(k, T, false); without(k, N, false); lap(1); if (HALF && !k.empty() && !k.win()) { without(k, k, true); lap(2); Tree m; memo.start(Memo::MIRROR); turner.run(k, m); lap(3); join_trees(k, m); lap(4); }
            if (r == 1) { Tree q; Walk::immediate(s == from && !resume ? 0 : s, s, q); if (s == from && !resume && (near_d || !won_.empty())) { if (near_d) Walk::near_ones(near_d, s, given); for (auto& w : won_) join_trees(given, both_ways(w)); without(given, given, true); join_trees(q, given); without(q, q, true); } without(q, T, false); join_trees(k, q); }
            if (k.win() && !stop) { won = true; join_trees(T, N); if (keep) kept.push_back(k); N = k; break; }
            const bool any = !k.empty(); lap(5); without(k, k, true); lap(6); join_trees(T, N); lap(7); without(T, k, false); lap(8); N = k; const double t2 = now();
            if (stop == FULL) { T = T0; N = N0; stop = 0; printf("  size %d round %d: more room is needed (%llu blocks, %.1f GB), once more\n", s, r, big(store.blocks()), store.top * 8e-9); collect(); r0 = r; r--; continue; }
            if (stop) { T = T0; N = N0; printf("stopped in round %d of size %d after %.0f s: %s\n", r, s, now(), stop == 1 ? "memory limit" : stop == 2 ? "time limit" : "the machine is short of memory"); memo.close(); stop = 9; if (savef) save_state(savef, s, r); fflush(stdout); _exit(3); }
            if (keep && any) kept.push_back(N); const u64 top = store.top, made = store.blocks(); if (made > store.mask / 2 || top > std::max<u64>(4 * live_words, 1 << 22)) collect(); const double t3 = now(); tw += t1 - t0; tu += t2 - t1; tc += t3 - t2;
            if (logs > 1) { memo.start(Memo::COUNT); counter.nodes = 0; const u64 a = counter.all(T), n1 = counter.nodes, b = counter.all(N); printf("  size %d round %d: found %llu, now %llu | nodes %llu + %llu, store %.2f GB | asked %.3g, new %.3g + %.3g (open %.3g), beginnings %.3g | walk %.3fs update %.3f %.3fs | %.1fs, %.2f GB\n", s, r, big(b), big(a + b), big(n1), big(counter.nodes - n1), top * 8e-9, (double)st.asked, (double)st.pre, (double)st.rec, (double)st.open, (double)st.made, t1 - t0, t2 - t1, t3 - t2, now(), resident() / 1e9); }
            if (!any) break; if (savef && now() - saved > 900) { save_state(savef, s, r + 1); saved = now(); }
        }
        if (logs && !won) { memo.start(Memo::COUNT); counter.nodes = 0; const u64 a = counter.all(T); printf("size %d: %llu windows, %llu nodes, %d rounds, %.2fs, peak %.2f GB\n", s, big(a), big(counter.nodes), rounds, now(), peak()); }
    }
    if (savef) save_state(savef, won ? SMAX : last + 1, won ? 0 : 1); if (won) T = N; memo.start(Memo::COUNT); counter.nodes = 0; const u64 n = counter.all(T); printf("Builder %s | %llu windows:", won ? "WINS" : "LOSES", big(n)); if (counter.nodes < 20000000) { const auto a = counter.by_length(T); for (int i = 0; i < MAXM + 2; i++) if (a[i]) printf(" %d:%llu", i, big(a[i])); }
    printf(" | %llu nodes, %d rounds, %.2fs, peak %.2f GB: walk %.2f update %.2f collect %.2f (filter %.2f, itself %.2f, mirror %.2f, join %.2f | first %.2f, itself %.2f, join %.2f, filter %.2f) | asked %.4g, new %.4g + %.4g (open %.4g), beginnings %.4g\n", big(counter.nodes), rounds, now(), peak(), tw, tu, tc, tl[1], tl[2], tl[3], tl[4], tl[5], tl[6], tl[7], tl[8], (double)total.asked, (double)total.pre, (double)total.rec, (double)total.open, (double)total.made); if (listf) save(listf); if (planf && (won || target)) make_plan(planf, target); fflush(stdout); _exit(0);
}
#endif
