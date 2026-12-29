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
#include <sys/resource.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/syscall.h>
#include <linux/futex.h>
#endif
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
#ifndef MADV_HUGEPAGE                                         // not Linux
#define MADV_HUGEPAGE MADV_NORMAL
#define MADV_NOHUGEPAGE MADV_NORMAL
#endif
using u128 = unsigned __int128; using u64 = uint64_t; using i64 = int64_t; using u32 = uint32_t; using i32 = int32_t; using u16 = uint16_t; using i16 = int16_t; using u8 = uint8_t; using i8 = int8_t;
static constexpr int MAXW = 8, MAXK = 13, MAXM = 28, NONE = 99;
static int W, K, M, THREADS = 1, SA = 1, SB = 0, SMAX, CTX, WO, WC, WL;   // clique size, colours, letters, threads, size = SA * end points + SB * intervals <= SMAX; size of an open interval at the left cut, of a left end, of a right end, of the larger one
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
static void old_unrank(u64 key, Word& w) {
    w.m = key & 31; u64 v = key >> 5; int o = 0; while (root_[o + 1] <= v) o++; v -= root_[o]; w.o = o; int h = o, u = o; u32 open = (1u << o) - 1; u8 q[MAXM + MAXW]; int cl = 0, n = o; for (int i = 0; i < o; i++) q[i] = i;
    for (int i = 0; i < w.m; i++) { const Off& f = off_[h][u][file_m - i]; if (v < f.close) { w.a[i] = -1; open &= ~(1u << q[cl++]); h--; continue; } v -= f.close; int j = f.one ? (int)std::min<u64>(v / f.one, u - h) : 0, c; v -= j * f.one; if (j < u - h) { int z = j; for (c = 0;; c++) if (!(open >> c & 1) && z-- == 0) break; } else c = u++; w.a[i] = c; open |= 1u << c; q[n++] = c; h++; }
}
// ---- windows as numbers of 64 bits in the order of the tree: a window comes right before all windows that begin with it
struct Cnt { u64 c0, c1; };                                   // windows that can follow a right end, a left end with a known colour
static u64 all_[MAXM + 2][MAXW + 2][MAXK + 2]; static Cnt ctab[MAXM + 2][MAXW + 1][MAXK + 1]; static u64 croot[MAXW + 2]; static int CM = -1;      // CM = most letters
static bool count_tables(int m) {
    if (words(m, true) > 1.8e19L) return false; for (int h = 0; h <= W; h++) for (int u = 0; u <= K; u++) all_[0][h][u] = 1;
    for (int l = 1; l <= m; l++) for (int h = 0; h <= W; h++) for (int u = h; u <= K; u++) { const u64 c = h ? all_[l - 1][h - 1][u] : 0, o = h < W ? all_[l - 1][h + 1][u] : 0, n = h < W && u < K ? all_[l - 1][h + 1][u + 1] : 0; ctab[l][h][u] = {c, o}; all_[l][h][u] = 1 + c + (u - h) * o + n; }
    u64 at = 0; for (int o = 0; o < W; o++) { croot[o] = at; at += all_[m][o][o]; } croot[W] = at; CM = m; return true;
}
static u64 rank_of(u128 k) { const int o = open_of(k), m = len_of(k); u64 v = croot[o]; int h = o, u = o; for (int i = 0; i < m; i++) { const int r = letter(k, i); if (!r) v++, h--; else { const Cnt& c = ctab[CM - i][h][u]; v += 1 + c.c0 + (r - 1) * c.c1; u += r > u - h; h++; } } return v; }
static u64 rank_of(const Word& w) {                           // other colours may have any names below 32
    u8 L[40]; int u = w.o, h = w.o; for (int i = 0; i < u; i++) L[i] = u - 1 - i; u64 v = croot[w.o];
    for (int i = 0; i < w.m; i++) { if (w.a[i] < 0) { v++; h--; continue; } int at = h; while (at < u && L[at] != w.a[i]) at++; const Cnt& c = ctab[CM - i][h][u]; v += 1 + c.c0 + (at - h) * c.c1; if (at == u) u++; for (int j = at; j > 0; j--) L[j] = L[j - 1]; L[0] = w.a[i]; h++; }
    return v;
}
// goes through sorted numbers and gives the windows; keeps the way from the left cut to the last one
struct Cursor {
    u64 lo[MAXM + 2], hi[MAXM + 2]; i8 h[MAXM + 2], u[MAXM + 2]; int sz[MAXM + 2], m = -1; u128 path = 0;
    int go(u64 v) {                                           // returns the number of letters in common with the window before, -1: other left cut
        int l = m; while (l >= 0 && !(v >= lo[l] && v < hi[l])) l--; const int same = l;
        if (l < 0) { int o = 0; while (croot[o + 1] <= v) o++; l = 0; lo[0] = croot[o]; hi[0] = croot[o + 1]; h[0] = u[0] = o; sz[0] = CTX * o; path = (u128)o << 124; } else path = l ? path >> (124 - 4 * l) << (124 - 4 * l) : path >> 124 << 124;
        while (lo[l] != v) {
            const Cnt& c = ctab[CM - l][(int)h[l]][(int)u[l]]; u64 x = v - lo[l] - 1; if (x < c.c0) { lo[l + 1] = lo[l] + 1; hi[l + 1] = lo[l + 1] + c.c0; h[l + 1] = h[l] - 1; u[l + 1] = u[l]; sz[l + 1] = sz[l] + WC; l++; continue; }
            x -= c.c0; const int closed = u[l] - h[l]; int r = 0; while (r < closed && x >= c.c1) x -= c.c1, r++; lo[l + 1] = v - x; const bool fresh = r == closed; hi[l + 1] = lo[l + 1] + (fresh ? all_[CM - l - 1][h[l] + 1][u[l] + 1] : c.c1); h[l + 1] = h[l] + 1; u[l + 1] = u[l] + fresh; sz[l + 1] = sz[l] + WO; path = put(path, l, r + 1); l++;
        }
        m = l; path |= (u32)m; return same;
    }
    u128 key() const { return path; }
};
static u64 first_with(u64 v, int D) { Cursor c; c.go(v); return c.lo[std::min(D, c.m)]; }        // the first number with the same first D letters
// ---- memory: one long range of addresses in units of 2 MB; a place is the index of an 8-byte word. A unit holds pieces of one size; there are 16 sizes between
// one power of two and the next, so at most 6% of a piece is lost, and a piece that is given back is used again at once
static u64* MEM;
static struct Arena {
    static constexpr int UL = 18; static constexpr size_t UNIT = 1ull << UL, UNITS = 1ull << 22, LARGE = UNIT / 2, STEP = 32; static constexpr u32 NIL = ~0u;
    struct Unit { u32 next, prev, head, live, bump, cls; }; struct alignas(64) Class { std::mutex mu; u32 first = NIL; }; Unit* unit = nullptr; Class cls[256]; std::mutex mu; std::vector<u32> pool; size_t top = 0, ready = 0; std::atomic<i64> used{0};
    template <class A> static A* room(size_t bytes, int prot) { void* p = mmap(nullptr, bytes, prot, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) die("no address space"); return (A*)p; }
    void open() { MEM = (u64*)(((u64)room<char>(UNITS * UNIT * 8 + (2 << 20), PROT_NONE) + (2 << 20) - 1) & ~((2ull << 20) - 1)); unit = room<Unit>(UNITS * sizeof(Unit), PROT_READ | PROT_WRITE); }
    static int class_of(size_t words) { const size_t x = (words + 7) >> 3; if (x < 16) return (int)x; const int e = 59 - __builtin_clzll(x); const size_t m = (x + (1ull << e) - 1) >> e; return 16 * e + (int)m; }      // 16 <= m <= 32
    static size_t size_of_class(int c) { if (c < 16) return c * 8; const int e = c / 16 - 1; return (size_t)(c % 16 + 16) << (e + 3); }
    // n units that follow one another
    u32 take(size_t n) {
        std::lock_guard<std::mutex> g(mu); if (n == 1 && !pool.empty()) { u32 u = pool.back(); pool.pop_back(); return u; } const size_t s = top; top += n; if (top > UNITS) die("out of address space");
        if (top > ready) { const size_t to = std::min(UNITS, std::max(top, ready + STEP)); if (mprotect(MEM + (ready << UL), (to - ready) * UNIT * 8, PROT_READ | PROT_WRITE)) die("out of memory"); madvise(MEM + (ready << UL), (to - ready) * UNIT * 8, MADV_HUGEPAGE); ready = to; } return (u32)s;
    }
    void give(u32 u, size_t n, bool empty = false) { if (n > 1 || empty) madvise(MEM + ((u64)u << UL), n * UNIT * 8, MADV_DONTNEED); std::lock_guard<std::mutex> g(mu); for (size_t i = 0; i < n; i++) pool.push_back(u + (u32)i); }
    void unlink(Class& C, u32 u) { Unit& U = unit[u]; if (U.prev != NIL) unit[U.prev].next = U.next; else C.first = U.next; if (U.next != NIL) unit[U.next].prev = U.prev; U.next = U.prev = NIL; }
    void link(Class& C, u32 u) { Unit& U = unit[u]; U.prev = NIL; U.next = C.first; if (C.first != NIL) unit[C.first].prev = u; C.first = u; }
    u64 alloc(size_t words) {
        used += words; if (words > LARGE) return (u64)take((words + UNIT - 1) >> UL) << UL;
        const int c = class_of(words); const size_t z = size_of_class(c); Class& C = cls[c]; std::lock_guard<std::mutex> g(C.mu); u32 u = C.first; if (u == NIL) { u = take(1); unit[u] = Unit{NIL, NIL, NIL, 0, 0, (u32)c}; link(C, u); }
        Unit& U = unit[u]; const u64 at = (u64)u << UL; u32 s; if (U.head != NIL) { s = U.head; U.head = (u32)MEM[at + s * z]; } else s = U.bump++; if (++U.live == UNIT / z) unlink(C, u); return at + s * z;
    }
    void release(u64 p, size_t words) {
        if (!words) return; used -= words; if (words > LARGE) { give((u32)(p >> UL), (words + UNIT - 1) >> UL); return; }
        const u32 u = (u32)(p >> UL); Unit& U = unit[u]; const int c = U.cls; const size_t z = size_of_class(c); Class& C = cls[c]; std::lock_guard<std::mutex> g(C.mu); if (U.live == UNIT / z) link(C, u); MEM[p] = U.head; U.head = (u32)((p & (UNIT - 1)) / z); if (!--U.live && (U.next != NIL || U.prev != NIL)) unlink(C, u), give(u, 1);
    }
    double held() const { return (double)(top - pool.size()) * UNIT * 8; }
} arena;
// arrays without start values; pages are first touched by the threads that fill them
template <class T> struct Big {
    static constexpr size_t MAP = 1 << 19; T* p = nullptr; size_t n = 0, cap = 0; Big() {} Big(const Big&) = delete; ~Big() { free(); } T& operator[](size_t i) { return p[i]; } const T& operator[](size_t i) const { return p[i]; } T* begin() const { return p; } T* end() const { return p + n; } size_t size() const { return n; } void swap(Big& o) { std::swap(p, o.p); std::swap(n, o.n); std::swap(cap, o.cap); }
    void alloc(size_t c, bool huge = true) {
        free(); n = c; cap = std::max<size_t>(c * sizeof(T), 1); if (cap < MAP) { p = (T*)malloc(cap); if (!p) die("out of memory"); return; }
        p = (T*)mmap(nullptr, cap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) die("out of memory"); madvise(p, cap, huge && cap > 4 << 20 ? MADV_HUGEPAGE : MADV_NOHUGEPAGE);
    }
    void free() { if (p && cap < MAP) ::free(p); else if (p) munmap(p, cap); p = nullptr; n = cap = 0; }
};
// a list of numbers whose length is not known before; it takes whole units
struct Bag {
    static constexpr size_t N = Arena::UNIT; std::vector<u32> b; u64 *at = nullptr, *end = nullptr;
    void push(u64 x) { if (at == end) more(); *at++ = x; } void more() { b.push_back(arena.take(1)); at = MEM + ((u64)b.back() << Arena::UL); end = at + N; }
    size_t size() const { return b.size() * N - (end - at); } size_t len(size_t i) const { return i + 1 < b.size() ? N : N - (end - at); } const u64* part(size_t i) const { return MEM + ((u64)b[i] << Arena::UL); }
    void drop(size_t i) { if (b[i] != Arena::NIL) arena.give(b[i], 1, true); b[i] = Arena::NIL; } void clear() { for (size_t i = 0; i < b.size(); i++) drop(i); b.clear(); at = end = nullptr; }
    template <class F> void each(F f) const { for (size_t i = 0; i < b.size(); i++) for (size_t j = 0, m = len(i); j < m; j++) f(part(i)[j]); } Bag() {} Bag(const Bag&) = delete;
};
// ---- the tree. A node is one 8-byte word: 14 numbers of 4 bits, one per letter: 0 = with this letter a stored window is complete, 15 = no stored window goes on
// like this, else 1 + the least size that is still needed after it (at most 14); a new colour of the window stands for every colour that is not in it, so its
// number is repeated for all higher letters. The last 8 bits are the place of the children (only those that go on), counted from the start given by the line.
// A line has 64 bytes: the place where the children of this line begin + 7 nodes. The children of a node lie side by side, in one line or in two (place_of can't step over a whole line).
static constexpr u64 ALL15 = (1ull << 56) - 1;
static inline __m128i spread(u64 v) { const __m128i x = _mm_cvtsi64_si128((i64)v), f = _mm_set1_epi8(15); return _mm_or_si128(_mm_unpacklo_epi8(_mm_and_si128(x, f), _mm_and_si128(_mm_srli_epi16(x, 4), f)), _mm_set_epi8(15, 15, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)); }
static inline u32 bits(__m128i x) { return (u32)_mm_movemask_epi8(x); }
static inline u32 inner(__m128i r) { return bits(_mm_and_si128(_mm_cmpgt_epi8(_mm_set1_epi8(15), r), _mm_cmpgt_epi8(r, _mm_setzero_si128()))); }         // letters with a node below
static inline u32 zero(__m128i r) { return bits(_mm_cmpeq_epi8(r, _mm_setzero_si128())); }
static inline u32 within(__m128i r, __m128i room) { return bits(_mm_cmpeq_epi8(_mm_min_epu8(r, room), r)); }
static inline int cap(int room) { return std::clamp(room + 1, 0, 14); }
static inline __m128i rooms(int open, int close) { return _mm_insert_epi8(_mm_set1_epi8((char)cap(open)), cap(close), 0); }                             // size left after a left end, after a right end
enum { LEAD = 1, NEW = 2 };                                   // starts at the left cut of the board; belongs to the tree with the windows of the last round
struct alignas(32) El { __m128i r; u64 at; u32 q, fl; u8 need(int x) const { return ((const u8*)&r)[x]; } };        // a beginning of stored windows: its node, place of its children, closed colours in it, marks
static inline u64 place_of(u64 at, u32 i) { return at + i + (((at & 7) + i) >> 3); }
static inline El child(const El& e, int x) {                  // x = letter of the board; colours that are not in the window count as new
    const int j = std::min<int>(x, e.q + 1); const u64 a = place_of(e.at, __builtin_popcount(inner(e.r) & below(j))), v = MEM[a]; El c; c.r = spread(v); c.at = MEM[a & ~7ull] + (v >> 56); c.q = e.q + (j == 0) - ((u32)(j - 1) < e.q); c.fl = e.fl; return c;
}
struct Tmp { u64 nib, at; int rem; u8 letter, q; };
static inline void set_nib(u64& v, int j, int x) { v = (v & ~(15ull << 4 * j)) | (u64)x << 4 * j; }
static inline int get_nib(u64 v, int j) { return v >> 4 * j & 15; }
static inline u64 smear(u64 v, int q) { const int t = q + 1; if (t >= 13) return v; const u64 x = v >> 4 * t & 15; return (v & ((1ull << 4 * (t + 1)) - 1)) | ((x * 0x11111111111111ull) << 4 * (t + 1) & ALL15); }
static inline int next_q(int q, int j) { return q + (j == 0) - ((u32)(j - 1) < (u32)q); }
struct Chunk { u64 pre = 0, at = 0, nib = ALL15; u64 line[16]; u64 kids = 0; u32 words = 0, n = 0; int rem = NONE; };      // all windows with the same first letters: pre = left cut and first D letters
static inline u64 prefix(u128 k, int D) { return (u64)(k >> (124 - 4 * D)); }
static inline u128 unprefix(u64 p, int D) { return (u128)p << (124 - 4 * D); }
// builds the tree of a sorted list of windows, level by level
struct Builder {
    struct Level { u64* p = nullptr; size_t at = 1, cap = 0; } lv[MAXM + 3]; Tmp blk[MAXM + 3][15]; int cnt[MAXM + 3]; u128 prev; int pi, D; u32 n; u64 nodes[MAXM + 3] = {};      // pi = depth of the last open node
    Builder() { std::fill(cnt, cnt + MAXM + 3, 0); }
    ~Builder() { for (auto& l : lv) ::free(l.p); }
    Builder(const Builder&) = delete;
    static int q_at(u128 k, int d) { int q = 0; for (int i = 0; i < d; i++) q = next_q(q, letter(k, i)); return q; }
    void start(u64 pre, int d) { D = d; pi = d; n = 0; prev = unprefix(pre, d); for (int i = d; i < MAXM + 3; i++) lv[i].at = 1, cnt[i] = 0; cnt[d] = 1; blk[d][0] = Tmp{ALL15, 0, NONE, 0, (u8)q_at(prev, d)}; }
    void grow(Level& L, size_t need) { if (need <= L.cap) return; size_t nc = std::max<size_t>(512, L.cap * 2); while (nc < need) nc *= 2; u64* np = (u64*)aligned_alloc(64, nc * 8); if (!np) die("out of memory"); if (L.p) memcpy(np, L.p, L.cap * 8); ::free(L.p); L.p = np; L.cap = nc; }
    // a block of c nodes goes to level d; returns its place in the list of the level
    template <class F> u64 write(int d, int c, F node) {
        Level& L = lv[d]; if (!c) return L.at; if (!(L.at & 7)) L.at++; if ((L.at & 7) + c > 15) L.at = (L.at | 7) + 2; grow(L, (L.at | 7) + 9); const u64 at = L.at; nodes[d] += c;
        for (int i = 0; i < c; i++, L.at++) { if (!(L.at & 7)) L.at++; u64 v, to; node(i, v, to); u64* l = L.p + (L.at & ~(size_t)7); if ((L.at & 7) == 1) l[0] = to; l[L.at & 7] = v | (to - l[0]) << 56; } return at;
    }
    void close(int d) {                                       // the node at depth d is complete
        Tmp& p = blk[d][cnt[d] - 1]; const int c = cnt[d + 1]; Tmp* b = blk[d + 1]; for (int i = 0; i < c; i++) { p.rem = std::min(p.rem, b[i].rem + (b[i].letter ? WO : WC)); set_nib(p.nib, b[i].letter, std::min(b[i].rem + 1, 14)); }
        p.at = write(d + 1, c, [&](int i, u64& v, u64& to) { v = b[i].nib; to = b[i].at; }); p.nib = smear(p.nib, p.q); cnt[d + 1] = 0;
    }
    void open(u128 k, int m) {                                // the path to the node at depth m
        const int l = std::min(common(prev, k), pi); for (int d = pi; d > l; d--) close(d); for (int d = l + 1; d <= m; d++) { const int j = letter(k, d - 1); blk[d][cnt[d]++] = Tmp{ALL15, 0, NONE, (u8)j, (u8)next_q(blk[d - 1][cnt[d - 1] - 1].q, j)}; } prev = k; pi = m;
    }
    void add(u128 k) { const int m = len_of(k), j = letter(k, m - 1); open(k, m - 1); Tmp& p = blk[m - 1][cnt[m - 1] - 1]; set_nib(p.nib, j, 0); p.rem = std::min(p.rem, j ? WO : WC); n++; }       // sorted, no window begins with another one
    // the part of another tree below the node (v, at) at depth m, unchanged
    void graft(u128 k, int m, u64 v, u64 at) { open(k, m - 1); const int j = letter(k, m - 1), q = next_q(blk[m - 1][cnt[m - 1] - 1].q, j); int rem = NONE; for (int i = 0; i <= std::min(q + 1, 13); i++) { const int x = get_nib(v, i); if (x < 15) rem = std::min(rem, std::max(0, x - 1) + (i ? WO : WC)); } const u64 to = copy(v, at, q, m + 1); blk[m][cnt[m]++] = Tmp{v & ALL15, to, rem, (u8)j, (u8)q}; prev = k; pi = m - 1; }
    u64 copy(u64 v, u64 at, int q, int d) {
        const __m128i r = spread(v); const u32 tr = below(q + 2); n += __builtin_popcount(zero(r) & tr); u32 m = inner(r) & tr; u64 nib[14], to[14]; int c = 0; for (; m; m &= m - 1, c++) { const u64 a = place_of(at, c), w = MEM[a]; nib[c] = w & ALL15; to[c] = copy(w, MEM[a & ~7ull] + (w >> 56), next_q(q, __builtin_ctz(m)), d + 1); }
        return write(d, c, [&](int i, u64& x, u64& t) { x = nib[i]; t = to[i]; });
    }
    static size_t used(const Level& L) { return L.at == 1 ? 0 : ((L.at - 1) | 7) + 1; }
    void move(int from, int to, const u64* start) {           // levels from..to go to their final place, the next level begins at start[d + 1]
        for (int d = from; d <= to; d++) { const size_t w = used(lv[d]); u64* q = MEM + start[d]; for (size_t i = 0; i < w; i += 8) { const __m256i* p = (const __m256i*)(lv[d].p + i); _mm256_store_si256((__m256i*)(q + i), _mm256_load_si256(p)); _mm256_store_si256((__m256i*)(q + i + 4), _mm256_load_si256(p + 1)); q[i] += start[d + 1]; } }
    }
    u64 start_[MAXM + 4];                                     // where the levels went
    void finish(Chunk& c) {                                   // the children of the last common node are kept in the chunk itself
        for (int d = pi; d > D; d--) close(d); u64* const start = start_; size_t w = 0; int last = D + 1; for (int d = D + 2; d <= MAXM + 1; d++) if (lv[d].at > 1) last = d; for (int d = D + 2; d <= last; d++) { start[d] = w; w += used(lv[d]); } c.words = w; c.at = w ? arena.alloc(w) : 0; for (int d = D + 2; d <= last; d++) start[d] += c.at; start[last + 1] = 0; move(D + 2, last, start);      // below the last level: nothing, or places that are final already
        Tmp& p = blk[D][0]; const int x = cnt[D + 1]; Tmp* b = blk[D + 1]; memset(c.line, 0, sizeof c.line); c.line[0] = c.line[8] = last > D + 1 ? start[D + 2] : 0; for (int i = 0; i < x; i++) { p.rem = std::min(p.rem, b[i].rem + (b[i].letter ? WO : WC)); set_nib(p.nib, b[i].letter, std::min(b[i].rem + 1, 14)); c.line[1 + i + i / 7] = b[i].nib | b[i].at << 56; } p.nib = smear(p.nib, p.q); c.nib = p.nib; c.rem = p.rem; nodes[D + 1] += x; c.n = n; cnt[D + 1] = 0;
    }
};
static std::vector<Builder*> builder;                         // one per thread
// The chunks lie below a common top. If there are many, the top is built in parts as well: a part has all chunks with the same first E letters (E < D)
struct Tree {
    int D = 1; Big<Chunk> ch; std::vector<u128> sh; Big<Chunk> part; u64 top_at = 0; size_t top_cap = 0; El root[MAXW + 1]; u64 rv[MAXW + 1], nodes[MAXM + 3] = {}; int rem[MAXW + 1], least = NONE; size_t n = 0; Builder top;               // sh = windows with at most D letters
    // puts chunks (first d letters) and windows with at most d letters into b, all below the node that is open there
    static void put_in(Builder& b, Chunk& c, int d) {
        const u128 k = unprefix(c.pre, d); b.open(k, d - 1); const int l = letter(k, d - 1), q = next_q(b.blk[d - 1][b.cnt[d - 1] - 1].q, l); Builder::Level& L = b.lv[d + 1]; if ((L.at & 7) != 1) L.at = (L.at | 7) + 2; b.grow(L, L.at + 16); memcpy(L.p + L.at - 1, c.line, 128);
        c.kids = L.at; const int x = __builtin_popcount(inner(spread(c.nib)) & below(q + 2)); L.at += x > 7 ? 9 : 1; b.blk[d][b.cnt[d]++] = Tmp{c.nib, c.kids, c.rem, (u8)l, (u8)q}; b.prev = k; b.pi = d - 1;
    }
    template <class F> static void in_order(Chunk* c, Chunk* ce, const u128* s, const u128* se, int d, F f) { while (c < ce || s < se) { if (c < ce && !c->n) c++; else if (c < ce && (s == se || unprefix(c->pre, d) < (*s >> 5 << 5))) f(unprefix(c->pre, d), c), c++; else f(*s, (Chunk*)nullptr), s++; } }
    void crown() {                                            // the levels above the chunks
        Chunk *c = ch.begin(), *ce = ch.end(); std::vector<u128> few; const std::vector<u128>* s = &sh; int d = D; drop_parts(); std::fill(nodes, nodes + MAXM + 3, 0);
        if (D > 3 && ch.size() > 3000) {
            const int E = D - 3; const size_t P = THREADS * 4; std::vector<std::vector<u64>> pr(P); tasks(P, [&](size_t i, int) { for (size_t j = ch.size() * i / P; j < ch.size() * (i + 1) / P; j++) { const u64 x = ch[j].pre >> 4 * (D - E); if (!j || ch[j - 1].pre >> 4 * (D - E) != x) pr[i].push_back(x), pr[i].push_back(j); } });
            struct Cut { u64 pre; size_t c, s; }; std::vector<Cut> cut; for (auto& x : pr) for (size_t i = 0; i < x.size(); i += 2) cut.push_back({x[i], x[i + 1], 0}); std::vector<u128> more; for (u128 k : sh) (len_of(k) > E ? more : few).push_back(k);
            std::vector<Cut> all; size_t i = 0, z = 0; while (i < cut.size() || z < more.size()) { const u64 a = i < cut.size() ? cut[i].pre : ~0ull, b = z < more.size() ? prefix(more[z], E) : ~0ull, x = std::min(a, b); all.push_back({x, i < cut.size() ? cut[i].c : ch.size(), z}); i += a == x; while (z < more.size() && prefix(more[z], E) == x) z++; } all.push_back({0, ch.size(), more.size()});
            part.alloc(all.size() - 1); std::atomic<u64> sum[4] = {}; tasks(part.size(), [&](size_t i, int th) {
                Builder& b = *builder[th]; b.start(all[i].pre, E); for (int x = 0; x < 4; x++) b.nodes[E + 1 + x] = 0; u32 m = 0; in_order(ch.begin() + all[i].c, ch.begin() + all[i + 1].c, more.data() + all[i].s, more.data() + all[i + 1].s, D, [&](u128 k, Chunk* y) { if (y) put_in(b, *y, D), m += y->n; else b.add(k), m++; });
                Chunk& p = part[i] = Chunk(); p.pre = all[i].pre; if (!m) return; b.finish(p); p.n = m; for (size_t j = all[i].c; j < all[i + 1].c; j++) ch[j].kids += b.start_[D + 1]; for (int x = 0; x < 4; x++) sum[x] += b.nodes[E + 1 + x];
            }, false, 1); for (int x = 0; x < 4; x++) nodes[E + 1 + x] = sum[x]; c = part.begin(); ce = part.end(); d = E; s = &few;
        }
        Builder& b = top; for (int i = 0; i <= MAXM + 2; i++) b.lv[i].at = 1, b.cnt[i] = 0, b.nodes[i] = 0; Tmp r[MAXW + 1]; for (auto& x : r) x = Tmp{ALL15, 0, NONE, 0, 0}; n = 0; int po = -1; auto end_root = [&] { if (po < 0) return; for (int i = b.pi; i >= 0; i--) b.close(i); r[po] = b.blk[0][0]; b.cnt[0] = 0; };
        in_order(c, ce, s->data(), s->data() + s->size(), d, [&](u128 k, Chunk* y) { const int o = open_of(k); if (o != po) { end_root(); po = o; b.cnt[0] = 1; b.blk[0][0] = Tmp{ALL15, 0, NONE, 0, 0}; b.pi = 0; b.prev = (u128)o << 124; } if (y) put_in(b, *y, d), n += y->n; else b.add(k), n++; });
        end_root(); u64 start[MAXM + 4]; size_t w = 0; for (int i = 1; i <= d + 1; i++) { start[i] = w; w += Builder::used(b.lv[i]); } if (w > top_cap) { arena.release(top_at, top_cap); top_cap = w + w / 4; top_at = arena.alloc(top_cap); } for (int i = 1; i <= d + 1; i++) start[i] += top_at; start[d + 2] = 0; b.move(1, d + 1, start); for (; c < ce; c++) c->kids += start[d + 1]; for (int i = 1; i <= d; i++) nodes[i] += b.nodes[i];
        least = NONE; for (int o = 0; o <= W; o++) { root[o].r = spread(r[o].nib); rv[o] = r[o].nib; root[o].at = r[o].at + start[1]; root[o].q = 0; root[o].fl = 0; rem[o] = r[o].rem; least = std::min(least, rem[o]); }
    }
    void drop_parts() { for (Chunk& c : part) arena.release(c.at, c.words); part.free(); }
    void clear() { for (Chunk& c : ch) arena.release(c.at, c.words); ch.free(); drop_parts(); sh.clear(); n = 0; for (int o = 0; o <= W; o++) root[o] = El{_mm_set1_epi8(15), 0, 0, 0}, rem[o] = NONE, rv[o] = ALL15; least = NONE; }
    void swap(Tree& o) { std::swap(D, o.D); ch.swap(o.ch); part.swap(o.part); sh.swap(o.sh); std::swap(top_at, o.top_at); std::swap(top_cap, o.top_cap); std::swap(root, o.root); std::swap(rv, o.rv); std::swap(rem, o.rem); std::swap(least, o.least); std::swap(n, o.n); std::swap(nodes, o.nodes); }
};
static Tree T, N, EMPTY;                                      // all windows but those of the last round, those of the last round
#if defined(__AVX512F__) && defined(__AVX512BW__) && defined(__AVX512DQ__) && defined(__AVX512VL__) && !defined(PLAIN)
// ---- the walk
struct Stat { u64 pre = 0, rec = 0, open = 0, tries = 0, made = 0, emit = 0; void add(const Stat& o) { pre += o.pre; rec += o.rec; open += o.open; tries += o.tries; made += o.made; emit += o.emit; } };
struct Pos { u128 path; i8 hb, ub, k, hold, len, after, ro, rc, n; i16 size; };    // board without the insert: letters; open intervals, colours, colours opened since the insert, open intervals older than the insert, letters, letters after the insert, size left for windows after a left end and after a right end, intervals
static int LEAST, LEASTNEW, CAP = 99;                         // least size still needed after a left cut, the same for windows of the last round; most intervals of a board without the insert
static std::atomic<u64> ticket; static constexpr int LEVELS = 6; static int low_size[LEVELS];      // the windows up to these sizes are kept in trees of their own as well (see Level)
// Colours of the insert that are not settled yet are kept as a set of bits: bit i = the i-th colour of the board, most recently opened first (open ones come first); NEWC = a colour that does not occur; BARE stands for the board
// without the insert. A beginning of stored windows that ends here is kept once, with the set of all colours it is good for.
// v = its node: 14 numbers of 4 bits, closed colours in the window (4 bits), marks; a = place of its children (48 bits), set of colours (16 bits)
static constexpr u32 NEWC = 1u << 13, BARE = 1u << 14; static constexpr u64 L48 = (1ull << 48) - 1, FLEAD = 1ull << 60, FNEW = 1ull << 61;
#define INL inline __attribute__((always_inline))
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
        for (int h = 0; h <= MAXW; h++) for (int r = 0; r < 16; r++) { const int at = h + r - 1; A[h][r] = r ? ~below(at + 1) : 0xffff; B[h][r] = r ? below(at) : 0; AB[h][r] = A[h][r] | B[h][r]; for (int k = 0; k <= MAXK + 1; k++) { const bool x = r && at >= k; G[h][k][r] = x ? below(at) | BARE : 0xffff; H[h][k][r] = x ? ~below(at + 1) & ~BARE : 0; I[h][k][r] = x ? 1u << at : 0; } }
    }
};
static const Tables TB;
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
    Stat st; Bag bag[LEVELS + 1], low[LEVELS], *out = bag; int lows = 0; std::vector<u64> stack = std::vector<u64>(1 << 16); int p = 0, split = 0; u64 mine = 0, seen = 0; bool all = false;
    bool turn() { if (seen++ != mine) return false; mine = ticket++; return true; }
    static void go(Pos& t, int r) {                           // the board gets letter r
        t.path = put(t.path, t.len, r); t.len++; if (!r) { t.hb--; t.size += WC; return; } const int at = t.hb + r - 1; if (at == t.ub) t.ub++; if (at >= t.k) t.k++; t.hb++; t.n++; t.size += WO;
    }
    static List after(const List& l, int times) { const int c = (l.n * times + 4 + 15) & ~7; return List{l.end, l.end + c, 0, l.end + 2 * c}; }      // room for some beginnings for every one of l and for those that start here
    // windows that start here
    static void roots(List& l, int h, int room, u64 C, u64 fl) { if (h >= W) return; if (T.rem[h] <= room) l.push(T.rv[h] | fl, T.root[h].at | C << 48); if (N.rem[h] <= room) l.push(N.rv[h] | fl | FNEW, N.root[h].at | C << 48); }
    // eight beginnings at a time
    struct Eight { Z v, a, at, q, f; Eight(const u64* pv, const u64* pa, int n) { const __mmask8 k = n >= 8 ? 255 : (1u << n) - 1; v = _mm512_maskz_loadu_epi64(k, pv); a = _mm512_maskz_loadu_epi64(k, pa); at = _mm512_and_si512(a, all8(L48)); q = _mm512_and_si512(_mm512_srli_epi64(v, 56), all8(15)); const Z s = all8(0x7777777777777777ull); f = _mm512_and_si512(_mm512_srli_epi64(_mm512_add_epi64(_mm512_and_si512(_mm512_xor_si512(v, _mm512_srli_epi64(v, 1)), s), s), 3), all8(0x1111111111111111ull)); } };      // f: 1 for every letter with a node below
    INL static __mmask8 fits(const Eight& e, int x, int lim) { return _mm512_cmplt_epu64_mask(_mm512_sub_epi64(_mm512_and_si512(_mm512_srl_epi64(e.v, _mm_cvtsi32_si128(4 * x)), all8(15)), all8(1)), all8(lim)); }
    // the beginnings k go on with letter x and get the colours m
    INL static void kids(const Eight& e, int x, __mmask8 k, Z m, List& o) {
        const Z X = all8(x), one = all8(1), j = _mm512_min_epu64(X, _mm512_add_epi64(e.q, one)), g = _mm512_sllv_epi64(e.f, _mm512_sub_epi64(all8(64), _mm512_slli_epi64(j, 2))), s = _mm512_sad_epu8(g, _mm512_setzero_si512()), i = _mm512_add_epi64(_mm512_and_si512(s, all8(15)), _mm512_srli_epi64(s, 4));
        const Z c = _mm512_add_epi64(_mm512_and_si512(e.at, all8(7)), i), a = _mm512_add_epi64(_mm512_add_epi64(e.at, i), _mm512_srli_epi64(c, 3)), zero = _mm512_setzero_si512();
        const Z w = _mm512_mask_i64gather_epi64(zero, k, a, MEM, 8), b = _mm512_mask_i64gather_epi64(zero, k, _mm512_andnot_si512(all8(7), a), MEM, 8), at = _mm512_or_si512(_mm512_add_epi64(b, _mm512_srli_epi64(w, 56)), m);
        const Z q = x ? _mm512_mask_sub_epi64(e.q, _mm512_cmpge_epu64_mask(e.q, X), e.q, one) : _mm512_add_epi64(e.q, one), v = _mm512_or_si512(_mm512_or_si512(_mm512_and_si512(w, all8(ALL15)), _mm512_and_si512(e.v, all8(FLEAD | FNEW))), _mm512_slli_epi64(q, 56));
        _mm512_storeu_si512(o.v + o.n, _mm512_maskz_compress_epi64(k, v)); _mm512_storeu_si512(o.a + o.n, _mm512_maskz_compress_epi64(k, at)); o.n += __builtin_popcount(k);
    }
    // for every letter the colours that can go on and those that are done
    template <int L> INL static void look(const List& l, int ro, int rc, bool ne, Sets<L>& s) {
        const u64 co = cap(ro) * 0x0101010101010101ull; const Z LO = all8((co & ~255ull) | (u64)cap(rc)), HI = all8(co), F = _mm512_set1_epi8(15); Z al, dx, la, ld, na, nd; al = dx = la = ld = na = nd = _mm512_setzero_si512();
        for (int i = 0; i < l.n; i += 8) {
            const int m = l.n - i; const Z v = _mm512_loadu_si512(l.v + i), a = _mm512_maskz_loadu_epi64(m >= 8 ? 255 : (1u << m) - 1, l.a + i), x = _mm512_and_si512(v, F), y = _mm512_and_si512(_mm512_srli_epi64(v, 4), F), b = _mm512_broadcast_i32x4(_mm512_cvtepi64_epi16(_mm512_srli_epi64(a, 48)));
            const u64 ax = _cvtmask64_u64(_mm512_cmple_epu8_mask(x, LO)), ay = _cvtmask64_u64(_mm512_cmple_epu8_mask(y, HI)), zx = _cvtmask64_u64(_mm512_testn_epi8_mask(x, x)), zy = _cvtmask64_u64(_mm512_testn_epi8_mask(y, y));
            const __mmask8 el = _mm512_test_epi64_mask(v, all8(FLEAD)), en = ne ? _mm512_test_epi64_mask(v, all8(FNEW)) : 0;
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
    template <bool OPEN> static bool init(Pos& P, int p, Next& x) {
        const int hb = P.hb, left = SMAX - P.size; x.may = 0; x.isnew = P.ub - hb + 1; x.a = P.k - hb + 1; x.fresh = K - P.ub; x.first = OPEN && !P.hold; x.closable = false; x.tight = false; int ro, rc; const u32 opens = below(x.isnew + (x.fresh > 0)) & ~1u;
        if (OPEN) {
            if (left < WC * P.hold) return false; if (P.len < M) { if (!x.first && left >= WC) x.may |= 1; if (left >= WO + WC * P.hold && hb + 1 < W && P.n < CAP) x.may |= opens; } x.closable = x.first; ro = left - WO + WC; rc = x.first ? std::min(left, p * WL) : left;
            x.lo = ro < LEAST ? std::max(0, std::min({W - 2 - P.k, (left - WO) / WO, CAP - P.n - 1})) : 99; x.lc = rc < LEAST ? std::max(0, std::min({W - 1 - P.k, (left - WC) / WO, CAP - P.n})) : 99; x.tight = x.lo < 99 || x.lc < 99;
        } else {
            if (P.after < p && P.len < M) { if (hb && left >= WC) x.may |= 1; if (left >= WO && hb < W && P.n < CAP) x.may |= opens; } ro = left - WO; rc = left - WC; const int more = (p - P.after - 1) * WL; ro = std::min(ro, more); rc = std::min(rc, more);
        }
        P.ro = ro; P.rc = rc; return x.may || x.closable;
    }
    // the same, given what every colour of the insert needs
    template <int L> INL static u32 letters_open(const Pos& P, Next& x, const Sets<L>& s, u32 C, u32 E, bool nw) {
        using R = R_<L>; const R A = row<L>(TB.A[(int)P.hb]), B = row<L>(TB.B[(int)P.hb]), c = R{} + (u16)C, le = ~s.dx & ((c & s.la) | (u16)E); auto both = [&](R y) { return (y & A) | (down(y) & B); }; const R lost = c & row<L>(TB.AB[(int)P.hb]) & ~both(s.alive); u32 q = x.may;
        if (x.closable) x.closable = !(C & ~s.alive[0]) && le[0] && (nw || (s.na[0] & C));
        if (x.tight && (q || x.closable)) {                   // a colour without any beginning must be blocked by an interval that begins before the insert ends
            const R nc = lost >> 13 & 1, n = count(lost & 0x1fff) + nc * (u16)x.fresh - (nc & row<L>(TB.one[x.isnew])); R most = R{} + (u16)x.lo; most[0] = x.lc; q &= ~above(n, most);
        }
        q &= some(both(le), R{} + (u16)0xffff); if (!nw) q &= some(both(s.na), c) | (LEASTNEW <= P.ro ? ~1u : 0) | (LEASTNEW <= P.rc ? 1u : 0); return q & ~some(s.done, R{} + (u16)BARE);
    }
    template <int L> INL static u32 letters_closed(const Pos& P, const Next& x, const Sets<L>& s, u32 C, u32 E, bool nw) {
        using R = R_<L>; const R e = row<L>(TB.one[x.isnew]), n = e + (u16)0xffff, G = row<L>(TB.G[(int)P.hb][(int)P.k]), H = (row<L>(TB.H[(int)P.hb][(int)P.k]) & n) | (x.fresh >= 2 ? e << 13 : R{}), I = (row<L>(TB.I[(int)P.hb][(int)P.k]) & n) | (e << 13), c = R{} + (u16)C;
        u32 q = x.may & ~some((G & ~s.alive) | (H & ~up(s.alive)) | (I & ~pick(s.alive, x.a)), c); auto any = [&](R y) { return some((y & G) | (up(y) & H) | (pick(y, x.a) & I), R{} + (u16)0xffff); };
        q &= any(~s.dx & ((c & s.la) | (u16)E)); if (!nw) q &= any(s.na & c); return q & ~some(s.done, R{} + (u16)BARE);
    }
    template <int L, bool OPEN> INL static u32 judge_(const List& o, const Pos& Q, Next& y, u32 C, u32 E, bool nw, Node& n) { Sets<L> s; look<L>(o, Q.ro, Q.rc, !nw, s); keep<L>(s, n); return OPEN ? letters_open<L>(Q, y, s, C, E, nw) : letters_closed<L>(Q, y, s, C, E, nw); }
    template <bool OPEN> INL static u32 judge(const List& o, const Pos& Q, Next& y, u32 C, u32 E, bool nw, Node& n) { return y.isnew <= 6 ? judge_<8, OPEN>(o, Q, y, C, E, nw, n) : judge_<16, OPEN>(o, Q, y, C, E, nw, n); }
    static u32 moved(u32 m, int at) { return (m & ~below(at + 1)) | (m & below(at)) << 1 | (m >> at & 1); }      // colour number at is opened again (or a new one comes in)
    // boards that begin like P and have the insert later or here; l = beginnings of stored windows that end here
    void pre(const Pos& P, const List& l) {
        const int left = SMAX - P.size, ro = left + WC, rc = left + WO; if (left < WC * P.hb) return; st.pre++; u32 D, F, NW, V, DX, DN; auto sets = [&](auto& s) { look(l, ro, rc, !all, s); const auto b = decltype(s.done){} + (u16)BARE; D = some(s.done, b); F = some(s.la, b); NW = some(s.na, b); V = some(s.alive, b); DX = some(s.dx, b); DN = some(s.nd, b); }; if (P.ub - P.hb <= 6) { Sets<8> s; sets(s); } else { Sets<16> s; sets(s); }
        List t = after(l, 1);
        u32 q = P.len < M ? F & below(P.ub - P.hb + 2) & ~D : 0; if (P.n >= CAP) q &= 1; if (!all) q &= NW | (LEASTNEW <= ro ? ~1u : 0) | (LEASTNEW <= rc ? 1u : 0);
        for (; q; q &= q - 1) {
            const int r = __builtin_ctz(q), lim = cap(r ? ro : rc); if (P.len + 1 == split && !turn()) continue; t.n = 0; const Z m = all8((u64)BARE << 48); for (int i = 0; i < l.n; i += 8) { const Eight e(l.v + i, l.a + i, l.n - i); if (const __mmask8 k = fits(e, r, lim) & _mm512_test_epi64_mask(e.a, m)) kids(e, r, k, m, t); }
            Pos Q = P; go(Q, r); roots(t, Q.hb, r ? ro : rc, BARE, 0); st.made += t.n; pre(Q, t);
        }
        if (P.len >= split || turn()) place(P, l, D, V, F, DX, NW, DN, ro);
    }
    void place(const Pos& P, const List& l, u32 D, u32 V, u32 F, u32 DX, u32 NW, u32 DN, int ro) {      // the insert begins here
        const int h = P.hb, closed = P.ub - h; if (h >= W) return; p = P.len; const u32 L = (below(closed + 1) & ~1u) | (P.ub < K ? 2u << closed : 0); const bool start = h + 1 < W && std::min(T.rem[h + 1], N.rem[h + 1]) <= ro; if (!L) return;
        if (!(F & L & ~DX) && (p || !start)) return; if (!all && !((NW | DN) & L) && LEASTNEW > ro) return;
        if (ro < LEAST) { const u32 miss = L & ~V; if (miss && __builtin_popcount(miss & below(closed + 1)) + (miss >> (closed + 1) & 1) * (K - P.ub) > std::min({W - 1, (SMAX - P.size) / WO, CAP - P.n})) return; }
        const bool nw = all || (DN & L); Pos Q = P; Q.k = 0; Q.hold = h; Q.after = 0; Next x; if (!init<true>(Q, p, x)) return; const int lim = cap(ro); List t = after(l, closed + 2);
        auto set = [&](u32 q) { return (q & below(closed + 1)) >> 1 << h | (q >> (closed + 1) & 1) * NEWC; }; const u32 C = set(L & ~D), E = set(L & D & ~DX), CE = C | E; const Z one = all8(1);
        for (int i = 0; i < l.n; i += 8) {
            const Eight e(l.v + i, l.a + i, l.n - i); const __mmask8 in = _mm512_test_epi64_mask(e.a, e.a); const Z q1 = _mm512_add_epi64(e.q, one);
            for (int r = 1; r <= closed + 1; r++) {           // colours that are not in the window all mean a new colour
                const __mmask8 z = _mm512_mask_cmpge_epu64_mask(in, q1, all8(r)); if (!z) break; const Z m = _mm512_mask_blend_epi64(_mm512_cmpeq_epi64_mask(q1, all8(r)), all8((u64)(CE & (r > closed ? NEWC : 1u << (h + r - 1))) << 48), all8((u64)(CE & ~below(h + r - 1)) << 48));
                if (const __mmask8 k = z & fits(e, r, lim) & _mm512_test_epi64_mask(m, m)) kids(e, r, k, m, t);
            }
        }
        roots(t, h + 1, ro, CE, p ? 0 : FLEAD); st.made += t.n; memcpy(t.v + t.n, l.v, 8 * l.n); memcpy(t.a + t.n, l.a, 8 * l.n); t.n += l.n;
        Node nd; const u32 q = judge<true>(t, Q, x, C, E, nw, nd); if (q || x.closable) rec<true>(Q, x, nd, t, C, E, nw, q);
    }
    // the insert is open (OPEN) or closed; C = colours without a complete window; E = colours with a complete window from the left cut and no other one (if there are none in the end, the first letter of the board is not needed); q = letters to try
    template <bool OPEN> void rec(const Pos& P, const Next& x, const Node& nd, const List& l, u32 C, u32 E, bool nw, u32 q) {
        st.rec++; if (OPEN) { st.open++; if (x.closable) close_insert(P, nd, l, C, E, nw); } const int hb = P.hb; List o = after(l, OPEN ? 2 : 3);
        for (; q; q &= q - 1) {
            const int r = __builtin_ctz(q), at = hb + r - 1, room = r ? P.ro : P.rc, lim = cap(room); u32 S1, S2 = 0, S3 = 0; int x2 = 0, x3 = 0; st.tries++;
            // S1 goes on with letter r, S2 with letter x2, S3 with letter x3 (it becomes the most recently opened colour)
            const u32 CE = C | E; if (!r) S1 = CE; else if (OPEN) { S1 = CE & ~below(at + 1); S2 = CE & below(at); x2 = r - 1; if (r == x.isnew && x.fresh < 2) S1 &= ~NEWC; }
            else if (at < P.k) S1 = CE; else { S1 = CE & below(at); S2 = CE & ~below(at + 1); S3 = CE & 1u << at; x2 = r + 1; x3 = x.a; if (r == x.isnew) { S3 = CE & NEWC; if (x.fresh < 2) S2 = 0; } }
            const bool nn = nw || (C & ((nd.nd[r] & S1) | (nd.nd[x2] & S2) | (nd.nd[x3] & S3)));
            const u32 D1 = nd.done[r], D2 = nd.done[x2], D3 = nd.done[x3], c1 = C & S1 & ~D1, c2 = C & S2 & ~D2, c3 = C & S3 & ~D3, e1 = (E | D1) & S1 & ~nd.dx[r], e2 = (E | D2) & S2 & ~nd.dx[x2], e3 = (E | D3) & S3 & ~nd.dx[x3]; S1 = c1 | e1; S2 = c2 | e2; S3 = c3 | e3;
            Pos Q = P; go(Q, r); if (OPEN) Q.hold -= !r; else Q.after++; const u32 C2 = (r ? moved(c1 | c2, at) : c1) | (c3 != 0), E2 = (r ? moved(e1 | e2, at) : e1) | (e3 != 0); if (!OPEN && !C2) { if (E2 && nn) emit(Q); continue; }
            Next y; if (!init<OPEN>(Q, p, y)) continue; o.n = 0;
            if (!r) { const Z m = all8((u64)(S1 | BARE) << 48); for (int i = 0; i < l.n; i += 8) { const Eight e(l.v + i, l.a + i, l.n - i); const Z z = _mm512_and_si512(e.a, m); if (const __mmask8 k = fits(e, 0, lim) & _mm512_test_epi64_mask(z, z)) kids(e, 0, k, z, o); } }
            else {
                const u32 lowb = below(at), high = ~below(at + 1); auto wide = [](u32 m) { return all8((u64)(m & 0xffff) << 48); }; const Z h1 = wide((S1 & high) | BARE), l1 = wide(S1 & lowb), h2 = wide(S2 & high), l2 = wide(S2 & lowb), b1 = wide(S1 & 1u << at), X = all8(std::min(r, x2)), top = all8(1ull << 48), s3 = wide(S3 == NEWC ? NEWC : 1u << at);
                for (int i = 0; i < l.n; i += 8) {
                    const Eight e(l.v + i, l.a + i, l.n - i); 
                    const __mmask8 same = S2 ? _mm512_cmplt_epu64_mask(e.q, X) : 0;      // both letters mean a new colour in the window
                    const Z u = _mm512_and_si512(e.a, _mm512_mask_or_epi64(h1, same, h1, h2)), d = _mm512_and_si512(e.a, _mm512_mask_or_epi64(l1, same, l1, l2)); Z z = _mm512_or_si512(u, _mm512_add_epi64(d, d)); if (!OPEN) z = _mm512_mask_or_epi64(z, _mm512_test_epi64_mask(e.a, b1), z, top);
                    if (const __mmask8 k = fits(e, r, lim) & _mm512_test_epi64_mask(z, z)) kids(e, r, k, z, o);
                    if (S2) { const Z u2 = _mm512_and_si512(e.a, h2), d2 = _mm512_and_si512(e.a, l2), z2 = _mm512_or_si512(u2, _mm512_add_epi64(d2, d2)); if (const __mmask8 k = ~same & fits(e, x2, lim) & _mm512_test_epi64_mask(z2, z2)) kids(e, x2, k, z2, o); }
                    if (!OPEN && S3) if (const __mmask8 k = fits(e, x3, lim) & _mm512_test_epi64_mask(e.a, s3)) kids(e, x3, k, top, o);
                }
            }
            if (OPEN && (C2 | E2)) roots(o, hb + (r ? 2 : 0), room, C2 | E2, 0); roots(o, Q.hb, SMAX - Q.size, BARE, 0); st.made += o.n;
            Node n2; const u32 q2 = judge<OPEN>(o, Q, y, C2, E2, nn, n2); if (q2 || y.closable) rec<OPEN>(Q, y, n2, o, C2, E2, nn, q2);
        }
    }
    void close_insert(const Pos& P, const Node& nd, const List& l, u32 C, u32 E, bool nw) {
        nw |= (nd.nd[0] & C) != 0; E = (E | (C & nd.done[0])) & ~nd.dx[0]; C &= ~nd.done[0]; if (!C) { if (E && nw) emit(P); return; } Pos Q = P; Next y; if (!init<false>(Q, p, y)) return; List o = after(l, 1); const int lim = cap(P.rc); st.tries++; const Z m = all8((u64)(C | E) << 48), b = all8((u64)BARE << 48);
        for (int i = 0; i < l.n; i += 8) { const Eight e(l.v + i, l.a + i, l.n - i); const Z z = _mm512_and_si512(e.a, m); if (const __mmask8 k = fits(e, 0, lim) & _mm512_test_epi64_mask(z, z)) kids(e, 0, k, z, o); if (const __mmask8 k = _mm512_test_epi64_mask(e.a, b)) { _mm512_storeu_si512(o.v + o.n, _mm512_maskz_compress_epi64(k, e.v)); _mm512_storeu_si512(o.a + o.n, _mm512_maskz_compress_epi64(k, e.a)); o.n += __builtin_popcount(k); } }
        st.made += o.n; Node n2; if (const u32 q = judge<false>(o, Q, y, C, E, nw, n2)) rec<false>(Q, y, n2, o, C, E, nw, q);
    }
    __attribute__((noinline)) void emit(const Pos& P) { st.emit++; const u128 k = P.path | (u32)P.len; found(rank_of(k), rank_of(mirror(decode(k))), P.size); }
    void found(u64 a, u64 b, int size) { auto add = [&](Bag& g) { g.push(a); if (b != a) g.push(b); }; add(*out); for (int j = 0; j < lows; j++) if (size <= low_size[j]) add(low[j]); }
    void run(bool full, int depth) {
        all = full; split = depth; seen = 0; mine = ticket++; st = Stat(); u64* base = (u64*)(((u64)stack.data() + 63) & ~63ull);
        for (int o = 0; o < W && o <= CAP; o++) { List l{base, base + 16, 0, base + 32}; roots(l, o, 98, BARE, FLEAD); if (!l.n) continue; Pos P{(u128)o << 124, (i8)o, (i8)o, 0, 0, 0, 0, 0, 0, (i8)o, (i16)(CTX * o)}; pre(P, l); }
    }
#else
// ---- the walk
struct Stat { u64 pre = 0, rec = 0, open = 0, tries = 0, made = 0, emit = 0; void add(const Stat& o) { pre += o.pre; rec += o.rec; open += o.open; tries += o.tries; made += o.made; emit += o.emit; } };
enum { FRESH, COLOUR, AGAIN };                                // colour of the insert: one that does not occur; one of the closed colours; one that was opened again after the insert
struct Pos { u128 path; i8 hb, ub, k, hold, len, after, ro, rc, n; i16 size; };    // board without the insert: letters; open intervals, colours, colours opened since the insert, open intervals older than the insert, letters, letters after the insert, size left for windows after a left end and after a right end, intervals
struct Cls { El* e; u8 n, kind, b; u16 done, lead, nw; };     // beginnings of stored windows for this colour; b = its place among the closed colours of the board; letters that complete one, one that starts at the left cut, a new one
static int LEAST, LEASTNEW, CAP = 99;                         // least size still needed after a left cut, the same for windows of the last round; most intervals of a board without the insert
struct Acc {                                                  // smallest sizes still needed: any window, one that starts at the left cut, a new one
    __m128i a, l, n; Acc() { a = l = n = _mm_set1_epi8(15); }
    void add(const El& e) { static const __m128i no[2] = {_mm_set1_epi8(15), _mm_setzero_si128()}; a = _mm_min_epu8(a, e.r); l = _mm_min_epu8(l, _mm_or_si128(e.r, no[e.fl & 1])); n = _mm_min_epu8(n, _mm_or_si128(e.r, no[e.fl >> 1])); }
};
// letters a board can have next, given what every colour of the insert needs
template <bool OPEN> struct Next {
    u32 may = 0, led = 0, nw = 0, miss[MAXW]; int a, isnew, fresh, lo = 0, lc = 0; bool first, closable = false, so = false, sc = false; __m128i room;
    bool init(Pos& P, int p) {
        const int hb = P.hb, left = SMAX - P.size; isnew = P.ub - hb + 1; a = P.k - hb + 1; fresh = K - P.ub; first = OPEN && !P.hold; int ro, rc; const u32 opens = below(isnew + (fresh > 0)) & ~1u;
        if (OPEN) {
            if (left < WC * P.hold) return false; if (P.len < M) { if (!first && left >= WC) may |= 1; if (left >= WO + WC * P.hold && hb + 1 < W && P.n < CAP) may |= opens; } closable = first; ro = left - WO + WC; rc = first ? std::min(left, p * WL) : left;
            so = ro < LEAST; sc = rc < LEAST; lo = std::max(0, std::min({W - 2 - P.k, (left - WO) / WO, CAP - P.n - 1})); lc = std::max(0, std::min({W - 1 - P.k, (left - WC) / WO, CAP - P.n})); if (so || sc) std::fill(miss, miss + W, 0);
        } else {
            if (P.after < p && P.len < M) { if (hb && left >= WC) may |= 1; if (left >= WO && hb < W && P.n < CAP) may |= opens; } ro = left - WO; rc = left - WC; const int more = (p - P.after - 1) * WL; ro = std::min(ro, more); rc = std::min(rc, more);
        }
        P.ro = ro; P.rc = rc; room = rooms(ro, rc); return may || closable;
    }
    // from letters of the board with the insert to letters of the board
    u32 map(u32 v, int kind, int B) const {
        if (OPEN) return kind == FRESH ? v : (v & below(B)) | v >> B << (B + 1);
        if (kind == AGAIN) return v; if (kind == COLOUR) return (v & below(a)) | (v >> 1 & below(B) & ~below(a)) | (v >> a & 1) << B | (v & ~below(B + 1));
        return (v & below(a)) | (v >> 1 & ~below(a) & below(isnew + (fresh >= 2))) | (v >> a & 1) << isnew;           // a new colour: the colour of the insert or not, either will do
    }
    bool add(Cls& c, const Acc& x, bool lead_, bool nw_) {    // one more colour; false: no letter is left
        const u32 V = within(x.a, room); c.done = zero(x.a); c.lead = zero(x.l); c.nw = zero(x.n); if (!lead_) led |= map(within(x.l, room), c.kind, c.b); if (!nw_) nw |= map(within(x.n, room), c.kind, c.b); u32 lost = ~map(V, c.kind, c.b);
        if (!OPEN) { if (c.kind == FRESH && (!(V >> a & 1) || (fresh >= 2 && !(V >> (isnew + 1) & 1)))) lost |= 1u << isnew; may &= ~lost; return may; }
        if (first) closable &= V & 1; if (!so && !sc) return may || closable;
        // a colour without any beginning must be blocked by an interval that begins before the insert ends
        int w = 1; if (c.kind == COLOUR) lost &= ~(1u << c.b); else { w = fresh; if (w < 2) lost &= ~(1u << isnew); }
        for (int j = std::min(w, W); j > 0; j--) { if (j == 1 && c.kind == FRESH) lost &= ~(1u << isnew); for (int z = W - 1; z > 0; z--) miss[z] |= miss[z - 1] & lost; miss[0] |= lost; } return now() || closable;
    }
    u32 now() const { u32 q = may; if (OPEN) { if (so) q &= ~(miss[lo] & ~1u); if (sc) q &= ~(miss[lc] & 1u); } return q; }
    u32 letters(bool lead_, bool nw_, const Pos& P) const { u32 q = now(); if (!lead_) q &= led; if (!nw_) q &= nw | (OPEN && LEASTNEW <= P.ro ? ~1u : 0) | (OPEN && LEASTNEW <= P.rc ? 1u : 0); return q; }
};
static std::atomic<u64> ticket; static constexpr int LEVELS = 6; static int low_size[LEVELS];      // the windows up to these sizes are kept in trees of their own as well (see Level)
struct alignas(64) Walk {
    Stat st; Bag bag[LEVELS + 1], low[LEVELS], *out = bag; int lows = 0; std::vector<El> stack = std::vector<El>(1 << 15); int p = 0, split = 0; u64 mine = 0, seen = 0; bool all = false;
    bool turn() { if (seen++ != mine) return false; mine = ticket++; return true; }
    static void go(Pos& t, int r) {                           // the board gets letter r
        t.path = put(t.path, t.len, r); t.len++; if (!r) { t.hb--; t.size += WC; return; } const int at = t.hb + r - 1; if (at == t.ub) t.ub++; if (at >= t.k) t.k++; t.hb++; t.n++; t.size += WO;
    }
    // windows that start here
    static El* roots(El* t, Acc& x, int h, int room, u32 fl) { if (h < W) { if (T.rem[h] <= room) { *t = T.root[h]; t->fl = fl; x.add(*t++); } if (N.rem[h] <= room) { *t = N.root[h]; t->fl = fl | NEW; x.add(*t++); } } return t; }
    // boards that begin like P and have the insert later or here; b = beginnings of stored windows that end here
    void pre(const Pos& P, const El* b, int nb, const Acc& x, El* t) {
        const int left = SMAX - P.size, ro = left + WC, rc = left + WO; if (left < WC * P.hb) return; st.pre++; const __m128i room = rooms(ro, rc); const u32 D = zero(x.a), F = within(x.l, room), NW = within(x.n, room);
        u32 q = P.len < M ? F & below(P.ub - P.hb + 2) & ~D : 0; if (P.n >= CAP) q &= 1; if (!all) q &= NW | (LEASTNEW <= ro ? ~1u : 0) | (LEASTNEW <= rc ? 1u : 0);
        for (; q; q &= q - 1) {
            const int r = __builtin_ctz(q), lim = cap(r ? ro : rc); if (P.len + 1 == split && !turn()) continue; Acc y; El* o = t; for (int i = 0; i < nb; i++) if (b[i].need(r) <= lim) { *o = child(b[i], r); y.add(*o++); }
            Pos Q = P; go(Q, r); o = roots(o, y, Q.hb, r ? ro : rc, 0); st.made += o - t; pre(Q, t, o - t, y, o);
        }
        if (P.len >= split || turn()) place(P, b, nb, D, within(x.a, room), F, zero(x.l), NW, zero(x.n), ro, t);
    }
    void place(const Pos& P, const El* b, int nb, u32 D, u32 V, u32 F, u32 DF, u32 NW, u32 DN, int ro, El* t) {      // the insert begins here
        const int h = P.hb, closed = P.ub - h; if (h >= W) return; p = P.len; const u32 L = (below(closed + 1) & ~1u) | (P.ub < K ? 2u << closed : 0); const bool start = h + 1 < W && std::min(T.rem[h + 1], N.rem[h + 1]) <= ro; if (!L) return;
        if (!(F & L) && (p || !start)) return; if (!all && !(NW & L) && LEASTNEW > ro) return;
        if (ro < LEAST) { const u32 miss = L & ~V; if (miss && __builtin_popcount(miss & below(closed + 1)) + (miss >> (closed + 1) & 1) * (K - P.ub) > std::min({W - 1, (SMAX - P.size) / WO, CAP - P.n})) return; }
        const bool lead = DF & L, nw = all || (DN & L); Pos Q = P; Q.k = 0; Q.hold = h; Q.after = 0; Next<true> nx; if (!nx.init(Q, p)) return; Cls c[MAXK + 2]; int n = 0; El* o = t; const int lim = cap(ro);
        for (u32 q = L & ~D; q; q &= q - 1) {
            const int r = __builtin_ctz(q); Cls& z = c[n++]; z.e = o; z.kind = r > closed ? FRESH : COLOUR; z.b = r; Acc y; for (int i = 0; i < nb; i++) if (b[i].need(r) <= lim) { *o = child(b[i], r); y.add(*o++); }
            o = roots(o, y, h + 1, ro, p ? 0 : LEAD); z.n = o - z.e; if (!nx.add(z, y, lead, nw)) { st.made += o - t; return; }
        }
        st.made += o - t; const u32 q = nx.letters(lead, nw, Q) & ~D; if (q || nx.closable) rec<true>(Q, c, n, b, nb, o, lead, nw, q, nx.closable);
    }
    struct Part { u8 i, x, kind, b; };
    // the insert is open (OPEN) or closed; classes A have no complete window yet; b = beginnings of stored windows in the board without the insert; q = letters to try
    template <bool OPEN> void rec(const Pos& P, const Cls* A, int na, const El* b, int nb, El* top, bool lead, bool nw, u32 q, bool closable) {
        st.rec++; if (OPEN) { st.open++; if (closable) close_insert(P, A, na, b, nb, top, lead, nw); } const int hb = P.hb, h = hb + OPEN, isnew = P.ub - hb + 1, a = P.k - hb + 1, fresh = K - P.ub;
        for (; q; q &= q - 1) {
            const int r = __builtin_ctz(q), room = r ? P.ro : P.rc, lim = cap(room); bool ld = lead, nn = nw; Part g[2 * MAXK]; int ng = 0; st.tries++;
            auto cls = [&](int i, int x, int kind, int b0) { const Cls& c = A[i]; if (c.done >> x & 1) { ld |= c.lead >> x & 1; nn |= c.nw >> x & 1; } else g[ng++] = Part{(u8)i, (u8)x, (u8)kind, (u8)b0}; };        // class i goes on with letter x
            for (int i = 0; i < na; i++) {
                const Cls& c = A[i]; const int B = c.b, nb0 = !r ? B + 1 : B > r ? B - 1 : B;
                if (c.kind == FRESH) { if (r < isnew) cls(i, OPEN || r < a ? r : r + 1, FRESH, 0); else { if (!OPEN) cls(i, a, AGAIN, 0); if (fresh >= 2) cls(i, OPEN ? r : r + 1, FRESH, 0); } }
                else if (c.kind == AGAIN) cls(i, r, AGAIN, 0);
                else if (OPEN) { if (r != B) cls(i, r > B ? r - 1 : r, COLOUR, nb0); }
                else if (r == B) cls(i, a, AGAIN, 0); else cls(i, r >= a && r < B ? r + 1 : r, COLOUR, nb0);
            }
            Pos Q = P; go(Q, r); if (OPEN) Q.hold -= !r; else Q.after++; if (!OPEN && !ng) { if (ld && nn) emit(Q); continue; }
            Next<OPEN> nx; if (!nx.init(Q, p)) continue; Cls B[MAXK + 3]; El* o = top; bool ok = true; const int h2 = h + (r ? 1 : -1);
            for (int j = 0; j < ng; j++) {
                const Part& y = g[j]; const Cls& c = A[y.i]; Cls& z = B[j]; z.e = o; z.kind = y.kind; z.b = y.b; Acc x; for (int k = 0; k < c.n; k++) if (c.e[k].need(y.x) <= lim) { *o = child(c.e[k], y.x); x.add(*o++); }
                if (OPEN) o = roots(o, x, h2, room, 0); z.n = o - z.e; if (!nx.add(z, x, ld, nn)) { ok = false; break; }
            }
            st.made += o - top; if (!ok) continue; u32 q2 = nx.letters(ld, nn, Q); if (!q2 && !nx.closable) continue;
            const int br = SMAX - Q.size, bl = cap(br); Acc x; El* bb = o; for (int i = 0; i < nb; i++) if (b[i].need(r) <= bl) { *o = child(b[i], r); x.add(*o++); } o = roots(o, x, Q.hb, br, 0); st.made += o - bb; q2 &= ~zero(x.a);
            if (q2 || nx.closable) rec<OPEN>(Q, B, ng, bb, o - bb, o, ld, nn, q2, nx.closable);
        }
    }
    void close_insert(const Pos& P, const Cls* A, int na, const El* b, int nb, El* top, bool lead, bool nw) {
        int g[MAXK + 2], ng = 0; for (int i = 0; i < na; i++) if (A[i].done & 1) { lead |= A[i].lead & 1; nw |= A[i].nw & 1; } else g[ng++] = i; if (!ng) { if (lead && nw) emit(P); return; }
        Pos Q = P; Next<false> nx; if (!nx.init(Q, p)) return; Cls B[MAXK + 2]; El* o = top; const int lim = cap(P.rc); st.tries++;
        for (int j = 0; j < ng; j++) { const Cls& c = A[g[j]]; Cls& z = B[j]; z = c; z.e = o; Acc x; for (int k = 0; k < c.n; k++) if (c.e[k].need(0) <= lim) { *o = child(c.e[k], 0); x.add(*o++); } z.n = o - z.e; if (!nx.add(z, x, lead, nw)) { st.made += o - top; return; } }
        st.made += o - top; u32 q = nx.letters(lead, nw, Q); if (!q) return; __m128i m = _mm_set1_epi8(15); for (int i = 0; i < nb; i++) m = _mm_min_epu8(m, b[i].r); q &= ~zero(m); if (q) rec<false>(Q, B, ng, b, nb, o, lead, nw, q, false);
    }
    __attribute__((noinline)) void emit(const Pos& P) { st.emit++; const u128 k = P.path | (u32)P.len; found(rank_of(k), rank_of(mirror(decode(k))), P.size); }
    void found(u64 a, u64 b, int size) { auto add = [&](Bag& g) { g.push(a); if (b != a) g.push(b); }; add(*out); for (int j = 0; j < lows; j++) if (size <= low_size[j]) add(low[j]); }
    void run(bool full, int depth) {
        all = full; split = depth; seen = 0; mine = ticket++; st = Stat();
        for (int o = 0; o < W && o <= CAP; o++) { El* b = stack.data(); Acc x; El* t = roots(b, x, o, 98, LEAD); if (t == b) continue; Pos P{(u128)o << 124, (i8)o, (i8)o, 0, 0, 0, 0, 0, 0, (i8)o, (i16)(CTX * o)}; pre(P, b, t - b, x, t); }
    }
#endif
    // boards on which every interval overlaps the insert and all colours occur
    template <class F> static void immediate(int from, int to, F f) {
        for (int o = 0; o < W; o++) { Word w; u8 c[40]; for (int i = 0; i < o; i++) c[i] = i; w.o = o;
            auto go2 = [&](auto&& self, int cl, int n, u32 us) -> void {
                if (cl == o && us == below(K) && n <= CAP) { const int s = size_of(w); if (s >= from && s <= to) f(w); }
                if (w.m >= MAXM + 2) return; if (cl < o) { w.a[w.m++] = -1; self(self, cl + 1, n, us); w.m--; }
                if (n - cl + 1 < W && n - o < W - 1) for (int z = 0; z < K; z++) { if (z && z > __builtin_popcount(us)) break; bool ok = true; for (int i = cl; i < n; i++) ok &= c[i] != z; if (!ok) continue; c[n] = z; w.a[w.m++] = z; self(self, cl, n + 1, us | 1u << z); w.m--; }
            }; go2(go2, 0, o, below(o)); }
    }
};
// ---- updates of the tree
// goes through windows in order, with all beginnings of windows of the tree F that end at the same place; windows that contain one of F are left out
struct Pass {
    const Tree* F = &EMPTY; Builder& B; Cursor cur; std::vector<El> stack = std::vector<El>(1 << 12); std::vector<u128> own; bool lost = false; int mode = 0; const u128 *x = nullptr, *xe = nullptr; u128* list = nullptr; size_t kept = 0; Pass(Builder& b) : B(b) {}      // mode 0: only look, 1: build, 2: list
    void out(u128 k) { if (mode == 1) { while (x < xe && *x < k) B.add(*x++); B.add(k); } else if (mode == 2) *list++ = k, kept++; }
    // beginnings of windows of F that end after the first d letters of k; -1: one is complete. self: the word itself does not count
    int enter(u128 k, int d, bool self, int& h, int& left) {
        h = open_of(k); left = SMAX - CTX * h; int n = 0; El* e = stack.data(); if (!self && F->rem[h] < NONE) e[n++] = F->root[h];
        for (int i = 0; i < d; i++) { const int j = letter(k, i); int o = 0; for (int z = 0; z < n; z++) { const int y = e[z].need(j); if (!y) return -1; if (y < 15) e[o++] = child(e[z], j); } n = o; h += j ? 1 : -1; left -= j ? WO : WC; if (h < W && F->rem[h] < NONE) e[n++] = F->root[h]; }
        return n;
    }
    // node v at depth d, its children at place at; h open intervals, q closed colours, left = size a window can still have after it
    void rec(u64 v, u64 at, int q, u128 path, int d, int h, int left, const El* e, int n, El* t) {
        __m128i m = _mm_set1_epi8(15); for (int i = 0; i < n; i++) m = _mm_min_epu8(m, e[i].r); const u32 D = zero(m); int c = 0;
        for (int j = 0; j <= std::min(q + 1, 13); j++) {
            const int y = get_nib(v, j); if (y == 15) continue; const u128 k = put(path, d, j); if (D >> j & 1) { lost = true; if (!mode) return; c += y > 0; continue; } if (!y) { out(k | (u32)(d + 1)); continue; }
            const u64 a = place_of(at, c++), w = MEM[a], to = MEM[a & ~7ull] + (w >> 56); const int g = h + (j ? 1 : -1), l2 = left - (j ? WO : WC), lim = cap(l2); El* o = t; for (int i = 0; i < n; i++) if (e[i].need(j) <= lim) *o++ = child(e[i], j); if (g < W && F->rem[g] <= l2) *o++ = F->root[g];
            if (o == t && l2 < F->least && mode < 2) {        // nothing below can contain a window of F
                if (!mode) continue; while (x < xe && *x < k) B.add(*x++); if (!(x < xe && common(*x, k) > d)) { B.graft(k, d + 1, w, to); continue; } }
            rec(w, to, next_q(q, j), k, d + 1, g, l2, t, o - t, o); if (lost && !mode) return;
        }
    }
    void chunk(const Chunk& c, int D, bool self, int how) { mode = how; lost = false; kept = 0; int h, left; const u128 k = unprefix(c.pre, D); const int n = enter(k, D, self, h, left); if (n < 0) { lost = true; return; } rec(c.nib, c.kids, Builder::q_at(k, D), k, D, h, left, stack.data(), n, stack.data() + n); }
    bool contains(const Tree& X, u128 k, bool self) { F = &X; int h, left; return enter(k, len_of(k), self, h, left) < 0; }
    // the same for the windows of a sorted list, one after another; same = letters in common with the one before (-1 at the start); the word itself does not count
    int from[MAXM + 3], num[MAXM + 3], hh[MAXM + 3], ll[MAXM + 3], bad = NONE;
    bool holds(u128 k, int same) {
        const int m = len_of(k); if (same < 0) { same = 0; bad = NONE; from[0] = num[0] = 0; hh[0] = open_of(k); ll[0] = SMAX - CTX * hh[0]; } if (bad <= same) return true; bad = NONE;
        for (int i = same; i < m; i++) {
            const int j = letter(k, i), n = num[i], h = hh[i] + (j ? 1 : -1), left = ll[i] - (j ? WO : WC), lim = cap(left); const El* e = stack.data() + from[i]; El* o = stack.data() + from[i] + n; int c = 0;
            for (int z = 0; z < n; z++) { const int y = e[z].need(j); if (!y) { bad = i + 1; return true; } if (y <= lim) o[c++] = child(e[z], j); } if (h < W && F->rem[h] <= left) o[c++] = F->root[h]; from[i + 1] = from[i] + n; num[i + 1] = c; hh[i + 1] = h; ll[i + 1] = left;
        }
        return false;
    }
};
static std::vector<Pass*> pass;
// ---- windows just found
struct Group { u64 pre; size_t lo, hi; };                     // windows with the same first D letters
struct Found { Big<u64> a; std::vector<size_t> lo, hi, end; std::vector<u64> cut; size_t n = 0; void clear() { a.free(); lo.clear(); hi.clear(); end.clear(); cut.clear(); n = 0; } };      // sorted, in pieces: piece b = numbers lo[b]..hi[b]-1, all >= cut[b]
// takes the lists of the walks and sorts them; no piece ends inside a group
static void gather(const std::vector<Bag*>& bags, int D, Found& k) {
    k.clear(); size_t n = 0; struct Ref { Bag* g; size_t i; }; std::vector<Ref> bl; for (Bag* g : bags) { n += g->size(); for (size_t i = 0; i < g->b.size(); i++) if (g->len(i)) bl.push_back({g, i}); }
    const bool small = n < 30000; const size_t B0 = small ? 1 : std::min<size_t>(std::max<size_t>(THREADS * 8, n >> 15), 8000); std::vector<u64>& cut = k.cut; cut.push_back(0);
    if (B0 > 1) {
        const size_t every = std::max<size_t>(1, n / (B0 * 32)); std::vector<u64> smp; size_t left = every / 2; for (auto& r : bl) { const size_t m = r.g->len(r.i); size_t i = left; for (; i < m; i += every) smp.push_back(r.g->part(r.i)[i]); left = i - m; }
        std::sort(smp.begin(), smp.end()); for (size_t b = 1; b < B0; b++) { const u64 c = first_with(smp[smp.size() * b / B0], D); if (c > cut.back()) cut.push_back(c); }
    }
    const size_t B = cut.size(), P = small ? 1 : std::min<size_t>(bl.size(), THREADS * 4); const u64* cp = cut.data(); size_t top = 1; while (top * 2 <= B) top *= 2;
    auto where = [=](u64 v) { size_t p = 0; if (cp[B - top] <= v) p = B - top; for (size_t s = top / 2; s; s /= 2) p += cp[p + s] <= v ? s : 0; return p; };
    std::vector<std::vector<size_t>> c(P, std::vector<size_t>(B, 0)); tasks(P, [&](size_t t, int) { for (size_t j = bl.size() * t / P; j < bl.size() * (t + 1) / P; j++) { const u64* p = bl[j].g->part(bl[j].i); for (size_t i = 0, m = bl[j].g->len(bl[j].i); i < m; i++) c[t][where(p[i])]++; } }, small);
    k.lo.assign(B, 0); k.hi.assign(B, 0); k.end.assign(B, 0); { size_t s = 0; for (size_t b = 0; b < B; b++) { k.lo[b] = s; for (size_t t = 0; t < P; t++) { const size_t x = c[t][b]; c[t][b] = s; s += x; } k.end[b] = s; } } k.a.alloc(n, false);
    tasks(P, [&](size_t t, int) { auto& cc = c[t]; for (size_t j = bl.size() * t / P; j < bl.size() * (t + 1) / P; j++) { const u64* p = bl[j].g->part(bl[j].i); for (size_t i = 0, m = bl[j].g->len(bl[j].i); i < m; i++) k.a[cc[where(p[i])]++] = p[i]; bl[j].g->drop(bl[j].i); } }, small); for (Bag* g : bags) g->clear();
    std::atomic<size_t> all{0}; tasks(B, [&](size_t b, int) { u64 *p = k.a.p + k.lo[b], *e = k.a.p + k.end[b]; std::sort(p, e); e = std::unique(p, e); k.hi[b] = e - k.a.p; all += e - p; }, small); k.n = all;
}
static bool is_in(const Found& k, u64 v) { const size_t b = std::upper_bound(k.cut.begin(), k.cut.end(), v) - k.cut.begin() - 1; const u64 *p = k.a.p + k.lo[b], *e = k.a.p + k.hi[b]; p = std::lower_bound(p, e, v); return p < e && *p == v; }
// drops windows that begin with another one and cuts the list into groups; sh = windows with at most D letters
static void groups(Found& k, int D, std::vector<Group>& g, std::vector<u128>& sh) {
    const size_t B = k.lo.size(); std::vector<std::vector<Group>> gs(B); std::vector<std::vector<u128>> ss(B); std::vector<u64> stop(B, 0); const bool small = k.n < 30000;
    tasks(B, [&](size_t b, int) { if (k.lo[b] == k.hi[b]) return; Cursor c; c.go(k.a[k.lo[b]]); for (int l = 0; l < std::min(D, c.m); l++) if (is_in(k, c.lo[l])) { stop[b] = c.hi[l]; break; } }, small);      // a short window of an earlier piece
    tasks(B, [&](size_t b, int) {
        u64 end = stop[b], last = 0; size_t o = k.lo[b]; Cursor c; for (size_t j = k.lo[b]; j < k.hi[b]; j++) {
            const u64 v = k.a[j]; if (v < end) continue; c.go(v); end = c.hi[c.m]; if (c.m <= D) { ss[b].push_back(c.path); continue; } if (gs[b].empty() || v >= last) { gs[b].push_back({prefix(c.path, D), o, o}); last = c.hi[D]; } k.a[o++] = v; gs[b].back().hi = o; } k.hi[b] = o;
    }, small);
    for (auto& x : gs) g.insert(g.end(), x.begin(), x.end()); for (auto& x : ss) sh.insert(sh.end(), x.begin(), x.end());
}
// leaves out empty chunks if there are many, then builds the top
static void squeeze(Tree& X) {
    const size_t P = THREADS * 4, m = X.ch.size(); std::vector<size_t> at(P + 1, 0); const bool small = m < 3000; tasks(P, [&](size_t p, int) { size_t c = 0; for (size_t i = m * p / P; i < m * (p + 1) / P; i++) c += X.ch[i].n != 0; at[p + 1] = c; }, small); for (size_t p = 0; p < P; p++) at[p + 1] += at[p];
    if (at[P] + m / 8 < m) { Big<Chunk> o; o.alloc(at[P]); tasks(P, [&](size_t p, int) { size_t z = at[p]; for (size_t i = m * p / P; i < m * (p + 1) / P; i++) if (X.ch[i].n) o[z++] = X.ch[i]; }, small); X.ch.swap(o); } X.crown();
}
// the tree of the windows of k with a size below most
static void build(Tree& X, const Found& k, const std::vector<Group>& g, int most = NONE) {
    X.ch.alloc(g.size()); tasks(g.size(), [&](size_t i, int th) { X.ch[i] = Chunk(); X.ch[i].pre = g[i].pre; if (g[i].lo == g[i].hi) return; Pass& p = *pass[th]; Builder& B = p.B; Cursor& c = p.cur; c.m = -1; B.start(g[i].pre, X.D); for (size_t j = g[i].lo; j < g[i].hi; j++) { c.go(k.a[j]); if (c.sz[c.m] < most) B.add(c.path); } if (B.n) B.finish(X.ch[i]); }, k.n < 5000, 4); squeeze(X);
}
struct Change { size_t fresh = 0, kept = 0, gone = 0, rebuilt = 0; double t[5] = {}; };
static FILE* order_file = nullptr; static u64 order_n = 0;
static void write_order(const Found& k, const std::vector<Group>& g, const std::vector<u128>& sh, int skip) {
    std::vector<u64> v; for (u128 s : sh) if (size_of(decode(s)) > skip) v.push_back(old_rank(decode(s))); if (fwrite(v.data(), 8, v.size(), order_file) != v.size()) die("cannot write the order file"); order_n += v.size();
    for (size_t a = 0; a < g.size();) {
        size_t b = a, n = 0; std::vector<size_t> at; while (b < g.size() && n < 1 << 23) { at.push_back(n); n += g[b].hi - g[b].lo; b++; } Big<u64> o; o.alloc(n);
        tasks(b - a, [&](size_t i, int th) { Cursor& c = pass[th]->cur; c.m = -1; size_t z = at[i]; for (size_t j = g[a + i].lo; j < g[a + i].hi; j++) c.go(k.a[j]), o[z++] = c.sz[c.m] > skip ? old_rank(decode(c.path)) : ~0ull; }, n < 5000, 4);
        n = std::remove(o.p, o.p + n, ~0ull) - o.p; if (fwrite(o.p, 8, n, order_file) != n) die("cannot write the order file"); order_n += n; a = b;
    }
}
// also: a list that gets the new windows. skip: the order file has the windows up to this size already
// k = windows just found (none contains one of T or N). They become the new N, without those that contain a smaller one of them; the old N goes into T; what contains a window of k leaves T
static Change update(Found& k, Bag* also = nullptr, int skip = -1) {
    Change c; c.fresh = k.n; double t0 = now(); auto lap = [&](int i) { double t = now(); c.t[i] += t - t0; t0 = t; }; static Tree F; F.clear(); F.D = T.D; const int D = T.D; std::vector<Group> g; std::vector<u128> sh, all; const bool small = k.n < 5000;
    const int most = SA ? SMAX : NONE; if (k.n) { groups(k, D, g, all); for (u128 s : all) if (size_of(decode(s)) < most) F.sh.push_back(s); build(F, k, g, most); } lap(0);      // if end points count, no window contains one of the largest size
    if (F.n) tasks(g.size(), [&](size_t i, int th) { Pass& p = *pass[th]; p.F = &F; Cursor& u = p.cur; u.m = -1; size_t o = g[i].lo; int same = -1; for (size_t j = g[i].lo; j < g[i].hi; j++) { const u64 v = k.a[j]; const int s = u.go(v); if (!p.holds(u.path, j == g[i].lo ? same : s)) k.a[o++] = v; } g[i].hi = o; }, small, 4);
    for (u128 s : all) if (!F.n || !pass[0]->contains(F, s, true)) sh.push_back(s); for (auto& x : g) c.kept += x.hi - x.lo; c.kept += sh.size(); lap(1); if (order_file) write_order(k, g, sh, skip); if (also) { for (u128 s : sh) also->push(rank_of(s)); for (auto& x : g) for (size_t j = x.lo; j < x.hi; j++) also->push(k.a[j]); }
    // T with the windows of N, without those that contain one of F
    struct Job { int a, b; }; std::vector<Job> job; { size_t i = 0, j = 0; while (i < T.ch.size() || j < N.ch.size()) { const bool a = i < T.ch.size() && (j == N.ch.size() || T.ch[i].pre <= N.ch[j].pre), b = j < N.ch.size() && (i == T.ch.size() || N.ch[j].pre <= T.ch[i].pre); job.push_back({a ? (int)i : -1, b ? (int)j : -1}); i += a; j += b; } }
    Big<Chunk> nc; nc.alloc(job.size()); std::atomic<size_t> gone{0}, rebuilt{0};
    if (F.n || N.n) {
        tasks(job.size(), [&](size_t i, int th) {
            Pass& p = *pass[th]; p.F = &F; Chunk* a = job[i].a < 0 ? nullptr : &T.ch[job[i].a]; Chunk* b = job[i].b < 0 ? nullptr : &N.ch[job[i].b]; const size_t was = (a ? a->n : 0) + (b ? b->n : 0);
            nc[i] = Chunk(); if (!b) { p.chunk(*a, D, false, 0); if (!p.lost) { nc[i] = *a; return; } }
            rebuilt++; size_t m = 0; if (b) { if (p.own.size() < b->n) p.own.resize(b->n + b->n / 2); p.list = p.own.data(); p.chunk(*b, D, false, 2); m = p.kept; arena.release(b->at, b->words); b->words = 0; } p.x = p.own.data(); p.xe = p.x + m; p.B.start(a ? a->pre : b->pre, D); if (a) p.chunk(*a, D, false, 1); while (p.x < p.xe) p.B.add(*p.x++);
            if (a) arena.release(a->at, a->words); nc[i].pre = a ? a->pre : b->pre; if (p.B.n) p.B.finish(nc[i]); gone += was - p.B.n;       // everything is in B now, so the old piece can go first
        }, k.n + T.n + N.n < 5000, 4);
        { std::vector<u128> o; std::merge(T.sh.begin(), T.sh.end(), N.sh.begin(), N.sh.end(), std::back_inserter(o)); T.sh.clear(); for (u128 s : o) if (pass[0]->contains(F, s, false)) gone++; else T.sh.push_back(s); }
        T.ch.swap(nc); nc.free(); c.gone = gone; c.rebuilt = rebuilt; lap(2); squeeze(T); lap(3);
    }
    N.clear(); N.D = D; F.clear(); if (c.kept) { N.sh = sh; build(N, k, g); } k.clear(); lap(4); return c;
}
// all windows of T, in order: f(place in the list, window)
template <class F> static void each(F f) {
    std::vector<size_t> at(T.ch.size() + 1, T.sh.size()); for (size_t i = 0; i < T.ch.size(); i++) at[i + 1] = at[i] + T.ch[i].n; for (size_t i = 0; i < T.sh.size(); i++) f(i, T.sh[i]);
    tasks(T.ch.size(), [&](size_t i, int th) { Pass& p = *pass[th]; p.F = &EMPTY; std::vector<u128> v(T.ch[i].n); p.list = v.data(); p.chunk(T.ch[i], T.D, false, 2); for (size_t j = 0; j < v.size(); j++) f(at[i] + j, v[j]); }, T.n < 5000);
}
// one letter more in the chunks
static void deeper(Tree& X) {
    const int D = X.D; std::vector<std::vector<Chunk>> nc(X.ch.size()); std::vector<std::vector<u128>> ns(X.ch.size());
    tasks(X.ch.size(), [&](size_t i, int th) {
        Pass& p = *pass[th]; p.F = &EMPTY; std::vector<u128> v(X.ch[i].n); p.list = v.data(); p.chunk(X.ch[i], D, false, 2); arena.release(X.ch[i].at, X.ch[i].words); X.ch[i].words = 0;
        for (size_t a = 0; a < v.size();) { if (len_of(v[a]) <= D + 1) { ns[i].push_back(v[a++]); continue; } const u64 pre = prefix(v[a], D + 1); p.B.start(pre, D + 1); for (; a < v.size() && prefix(v[a], D + 1) == pre; a++) p.B.add(v[a]); nc[i].emplace_back(); nc[i].back().pre = pre; p.B.finish(nc[i].back()); }
    }, X.n < 5000);
    { size_t n = 0; for (auto& x : nc) n += x.size(); Big<Chunk> c; c.alloc(n); n = 0; for (auto& x : nc) for (Chunk& y : x) c[n++] = y; X.ch.swap(c); } for (auto& x : ns) X.sh.insert(X.sh.end(), x.begin(), x.end()); std::sort(X.sh.begin(), X.sh.end()); X.D = D + 1; X.crown();
}
// how many letters the windows of a chunk should have in common: a window should see about GROUP windows in its chunk
static int GROUP = 10000;
static int depth_for(const std::vector<Bag*>& bags) {
    size_t n = 0; for (Bag* g : bags) n += g->size(); if (n < 10000) return 1; std::vector<u64> s; const size_t every = n / 10000; size_t left = every / 2; for (Bag* g : bags) for (size_t i = 0; i < g->b.size(); i++) { const size_t m = g->len(i); size_t j = left; for (; j < m; j += every) s.push_back(g->part(i)[j]); left = j - m; }
    std::sort(s.begin(), s.end()); Cursor c; double pairs[14] = {}; int run[14] = {}; for (size_t i = 0; i <= s.size(); i++) { const int same = i < s.size() ? c.go(s[i]) : -1; for (int D = 1; D < 13; D++) if (same >= D) run[D]++; else pairs[D] += (double)run[D] * (run[D] - 1), run[D] = i < s.size(); }
    for (int D = 1; D < 12; D++) if (pairs[D] / s.size() / (s.size() - 1) * n < GROUP) return D; return 12;
}
static void deepen(int D, size_t more) { while (T.D < 12 && (T.D < D || (T.ch.size() && (T.n + N.n + more) / T.ch.size() > 2000 && T.n / T.ch.size() > 1000))) { if (N.D != T.D) die("trees"); deeper(T); deeper(N); } }
static void verify(const char* when) {                        // T against its own list: every window can be read from the root, sizes are right
    Big<u128> all; all.alloc(T.n); each([&](size_t i, u128 k) { all[i] = k; }); std::sort(all.p, all.p + all.n); size_t bad = 0; for (size_t i = 1; i < all.n; i++) bad += !(all[i - 1] < all[i]); if (bad) printf("%s: %zu windows twice\n", when, bad); bad = 0;
    for (size_t z = 0; z < all.n; z++) { const u128 k = all[z]; El e = T.root[open_of(k)]; const int m = len_of(k); int left = size_of(decode(k)) - CTX * open_of(k); if (T.rem[open_of(k)] > left) bad++; for (int i = 0; i < m; i++) { const int j = letter(k, i), y = e.need(j); left -= j ? WO : WC; if ((i == m - 1) != (y == 0) || y == 15 || (y && y > cap(left))) { if (bad++ < 3) printf("%s: %s letter %d: %d with %d left\n", when, text(decode(k)).c_str(), i, y, left); break; } if (y) e = child(e, j); } }
    if (bad) printf("%s: %zu of %zu windows wrong\n", when, bad, all.n);
}
static void save(const char* f) {
    if (!build_tables(M)) { printf("numbers too large for %s\n", f); return; } Big<u64> s; s.alloc(T.n); each([&](size_t i, u128 k) { s[i] = old_rank(decode(k)); }); const size_t P = THREADS; std::vector<size_t> at; for (size_t p = 0; p <= P; p++) at.push_back(s.n * p / P);
    tasks(P, [&](size_t p, int) { std::sort(s.p + at[p], s.p + at[p + 1]); }); for (size_t w = 1; w < P; w *= 2) tasks((P + 2 * w - 1) / (2 * w), [&](size_t q, int) { const size_t l = q * 2 * w, m = std::min(P, l + w), h = std::min(P, l + 2 * w); if (m < h) std::inplace_merge(s.p + at[l], s.p + at[m], s.p + at[h]); });
    FILE* o = fopen(f, "wb"); if (!o) { printf("cannot write %s\n", f); return; } u64 h[8] = {(u64)W, (u64)K, (u64)M, (u64)SA, (u64)SB, (u64)SMAX, 99, s.n}; bool ok = fwrite(h, 8, 8, o) == 8 && fwrite(s.p, 8, s.n, o) == s.n; ok = !fclose(o) && ok; printf("%s: %zu windows%s\n", f, s.n, ok ? "" : ", FAILED");
}
static void setup(int smax) {
    SMAX = smax; CTX = SB; WC = SA; WO = SA + SB; WL = std::max(WO, WC); M = 0; for (int o = 0; o < W; o++) for (int r = 0; r < W; r++) for (int up = 0; up <= 60; up++) { int down = o + up - r; if (down >= 0 && CTX * o + WO * up + WC * down <= SMAX) M = std::max(M, up + down); } if (M > MAXM) die("windows too long");
}
static size_t resident() { FILE* f = fopen("/proc/self/statm", "r"); long a = 0, b = 0; if (f) { if (fscanf(f, "%ld %ld", &a, &b) != 2) b = 0; fclose(f); } return (size_t)b * sysconf(_SC_PAGESIZE); }
static double peak() { struct rusage r; getrusage(RUSAGE_SELF, &r); 
#ifdef __APPLE__
    return r.ru_maxrss * 1e-9;
#else
    return r.ru_maxrss * 1024e-9;
#endif
}
// ---- rounds
static std::vector<Walk*> walk; static double tw, ts, tu[5], tsmall; static u64 emitted; static Stat total; static int rounds, small_rounds, logs = 1, checks = 0;
static bool has_win(const Found& k) { for (int o = 0; o < W; o++) if (k.n && is_in(k, croot[o])) return true; return false; }        // a window without letters
struct Round { Change c; Stat st; double walk, sort; size_t found; bool win; };
// The windows up to some smaller sizes have trees of their own. After every walk these boards are brought to an end first, the smallest ones before the others: a win on a
// small board shows up at once, and small windows make many larger ones unnecessary
struct Level { Tree t, n; Bag up; int was = 0, th = 1; }; static std::vector<Level*> lev; static bool below_top = false;
struct Inside { Level& L; bool b; int at; Inside(int lv) : L(*lev[lv]), b(below_top), at(walk[0]->out - walk[0]->bag) { L.was = SMAX; L.th = THREADS; swap(); setup(low_size[lv]); if (T.n < 100000) THREADS = std::min(THREADS, 8); below_top = true; out(lv + 1); } ~Inside() { swap(); setup(L.was); THREADS = L.th; below_top = b; out(at); } void swap() { T.swap(L.t); N.swap(L.n); } static void out(int i) { for (auto w : walk) w->out = w->bag + i; } };
static bool finish_level(int lv, Bag* also);
// one walk and the update; lv = number of smaller levels
static Round round(int lv, bool full, int from, int to, Bag* also) {
    Round R; const double t0 = now(); int depth = 0; if (THREADS > 1) for (depth = 1; depth <= T.D && T.nodes[depth] < 100ull * THREADS; depth++) ; ticket = 0; LEAST = std::min(T.least, N.least); LEASTNEW = N.least; for (auto w : walk) w->lows = lv; parallel([&](int th) { walk[th]->run(full, depth); }, false, full ? 1 << 20 : 1 + N.n / 16);
    if (full) Walk::immediate(from, to, [&](const Word& w) { const u128 k = encode(w); if (T.n && pass[0]->contains(T, k, false)) return; const u64 v = rank_of(k); walk[0]->found(v, v, size_of(w)); });
    std::vector<Bag*> bags; for (int i = 0; i < THREADS; i++) bags.push_back(walk[i]->out), R.st.add(walk[i]->st); const double t1 = now(); bool win = false; if (lv) { Bag* up = &lev[lv - 1]->up; win = finish_level(lv - 1, up); bags.push_back(up); }
    const double t2 = now(); Found k; if (!win) { size_t n = 0; for (Bag* g : bags) n += g->size(); deepen(depth_for(bags), n); gather(bags, T.D, k); win = has_win(k); } else for (Bag* g : bags) g->clear();
    const double t3 = now(); R.found = k.n; R.win = win; if (!win) R.c = update(k, also, lv ? low_size[lv - 1] : -1); R.walk = t1 - t0; R.sort = t3 - t2; if (!below_top) { tsmall += t2 - t1; tw += R.walk; ts += R.sort; for (int i = 0; i < 5; i++) tu[i] += R.c.t[i]; total.add(R.st); emitted += R.st.emit; } return R;
}
// the lists low[lv] have new windows for level lv: brings it to an end and gives all its new windows to the list also; true: Builder wins
static bool finish_level(int lv, Bag* also) {
    std::vector<Bag*> bags; size_t n = 0; for (auto w : walk) if (w->low[lv].size()) bags.push_back(&w->low[lv]), n += w->low[lv].size(); if (!n) return false; Inside in(lv); bool win = false; if (lv) { Bag* up = &lev[lv - 1]->up; win = finish_level(lv - 1, up); bags.push_back(up); n += up->size(); }
    if (win) { for (Bag* g : bags) g->clear(); return true; } Found k; deepen(depth_for(bags), n); gather(bags, T.D, k); if (has_win(k)) return true; Change c = update(k, also, lv ? low_size[lv - 1] : -1); while (c.kept) { small_rounds++; const Round r = round(lv, false, 0, 0, also); if (r.win) return true; c = r.c; } return false;
}
// the levels get their windows from the full tree
static void fill_levels() {
    std::vector<std::vector<Bag*>> b(lev.size()); auto take = [&] { each([&](size_t, u128 k) { static std::mutex mu; const int z = size_of(decode(k)); for (size_t j = 0; j < lev.size(); j++) if (z <= low_size[j]) { const u64 v = rank_of(k); std::lock_guard<std::mutex> g(mu); walk[0]->low[j].push(v); } }); }; take(); T.swap(N); take(); T.swap(N);      // N is empty unless a stopped run goes on
    FILE* f = order_file; order_file = nullptr;
    for (size_t j = 0; j < lev.size(); j++) { std::vector<Bag*> bp{&walk[0]->low[j]}; Inside in(j); T.clear(); N.clear(); T.D = N.D = depth_for(bp); T.crown(); if (bp[0]->size()) { Found k; gather(bp, T.D, k); update(k); Found none; update(none); } } order_file = f;
}
#ifndef NO_MAIN
int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: tree <omega> <C> <threads> board=N | ends=M | size=A,B,S  [from=S0] [most=N] [first=G,G,..] [load=FILE] [save=FILE] [order=FILE] [resume=FILE] [log=0/1/2] [check=1] [numa=1]\n"); return 2; }
    now(); W = atoi(argv[1]); K = atoi(argv[2]) - 1; THREADS = atoi(argv[3]); int last = 0, from = 0; std::vector<int> gaps{3}; const char *load = nullptr, *savef = nullptr, *order = nullptr, *resume = nullptr;
    for (int i = 4; i < argc; i++) { const char* a = argv[i]; auto val = [&](const char* k) { size_t n = strlen(k); return strncmp(a, k, n) ? nullptr : a + n; }; const char* v;
        if ((v = val("board="))) SA = 0, SB = 1, last = atoi(v) - 1; else if ((v = val("ends="))) SA = 1, SB = 0, last = atoi(v); else if ((v = val("size="))) { if (sscanf(v, "%d,%d,%d", &SA, &SB, &last) != 3) die("size=A,B,S"); }
        else if ((v = val("from="))) from = atoi(v); else if ((v = val("most="))) CAP = atoi(v) - 1; else if ((v = val("first="))) { gaps.clear(); for (const char* p = v; *p;) { const int g = atoi(p); if (g > 0) gaps.push_back(g); while (*p && *p++ != ',') ; } } else if ((v = val("load="))) load = v; else if ((v = val("save="))) savef = v; else if ((v = val("order="))) order = v; else if ((v = val("resume="))) resume = v; else if ((v = val("log="))) logs = atoi(v); else if ((v = val("check="))) checks = atoi(v);
        else if ((v = val("group="))) GROUP = atoi(v); else if ((v = val("numa="))) {
#ifdef __linux__
            unsigned long have[16] = {}; int mode; if (syscall(SYS_get_mempolicy, &mode, have, 1024, 0, 4 /* allowed nodes */) == 0) syscall(SYS_set_mempolicy, 3 /* interleave */, have, 1024);
#endif
        }
        else { fprintf(stderr, "unknown option %s\n", a); return 2; } }
    if (W < 2 || W > MAXW || K < W || K > MAXK || THREADS < 1) die("sizes out of range"); setvbuf(stdout, nullptr, _IOLBF, 0); arena.open(); pool.open(THREADS); for (int i = 0; i < THREADS; i++) builder.push_back(new Builder), walk.push_back(new Walk), pass.push_back(new Pass(*builder[i])); T.clear(); N.clear(); EMPTY.clear(); std::sort(gaps.rbegin(), gaps.rend()); if (gaps.size() > LEVELS) die("too many levels");
    setup(last); const int top_m = M; if (!count_tables(top_m)) die("numbers too large"); if (order) { if (!build_tables(top_m)) die("numbers too large for order="); order_file = fopen(order, "wb"); u64 h[8] = {}; if (!order_file || fwrite(h, 8, 8, order_file) != 8) die("cannot write the order file"); }
    if (!from) from = last;
    if (load) { FILE* in = fopen(load, "rb"); u64 h[8]; if (!in || fread(h, 8, 8, in) != 8 || h[0] != (u64)W || h[1] != (u64)K || h[3] != (u64)SA || h[4] != (u64)SB || (int)h[5] > last) die("load: other sizes"); if (!build_tables(h[2])) die("load"); std::vector<Bag> v(THREADS); std::vector<Bag*> vp; for (auto& x : v) vp.push_back(&x);
        for (size_t left = h[7]; left;) { Big<u64> a; a.alloc(std::min<size_t>(left, 1 << 24)); if (fread(a.p, 8, a.n, in) != a.n) die("load: short file"); left -= a.n; tasks(a.n, [&](size_t i, int th) { Word w; old_unrank(a[i], w); v[th].push(rank_of(w)); }, false, 4096); } fclose(in);
        setup(h[5]); T.D = N.D = depth_for(vp); Found k; gather(vp, T.D, k); std::vector<Group> g; groups(k, T.D, g, T.sh); build(T, k, g); k.clear(); from = SMAX + 1; if (order) build_tables(top_m); printf("%s: %zu windows, %.1fs\n", load, T.n, now()); if (last < from) from = last, setup(last); }
    if (resume) {                                             // goes on with the order file of a run that was stopped while it did the last size
        if (!build_tables(top_m)) die("numbers too large for resume="); order_file = nullptr; FILE* in = fopen(resume, "rb"); if (!in) die("resume: no file"); fseek(in, 0, SEEK_END); const size_t all = (ftell(in) - 64) / 8, tail = std::min<size_t>(all, 20000000); fseek(in, 64, SEEK_SET); setup(last); size_t at = 0;
        while (at < all) { const size_t n = std::min<size_t>(40000000, at < all - tail ? all - tail - at : all - at); std::vector<Bag> v(THREADS); std::vector<Bag*> vp; for (auto& x : v) vp.push_back(&x); { Big<u64> a; a.alloc(n); if (fread(a.p, 8, n, in) != n) die("resume: short file"); tasks(n, [&](size_t i, int th) { Word w; old_unrank(a[i], w); v[th].push(rank_of(w)); }, false, 4096);
                if (at + n == all) { std::sort(a.p, a.p + n); tasks(n, [&](size_t i, int th) { Word w; old_unrank(a[i], w); w = mirror(w); if (std::binary_search(a.p, a.p + n, old_rank(w))) return; const u128 k = encode(w); if (!pass[th]->contains(T, k, false) && !pass[th]->contains(N, k, false)) v[th].push(rank_of(k)); }, false, 4096); }        // the file may end between a window and its mirror image
                a.free(); }
            at += n; deepen(depth_for(vp), n); Found k; gather(vp, T.D, k); const Change c = update(k); if (checks) verify("resume"); printf("%s: %zu of %zu, kept %zu, dropped %zu, now %zu, %.1fs, %.2f GB\n", resume, at, all, c.kept, c.gone, T.n + N.n, now(), resident() / 1e9); }
        fclose(in); order_file = fopen(resume, "r+b"); if (!order_file || fseek(order_file, 64 + 8 * all, SEEK_SET)) die("resume: cannot write"); order_n = all; from = last; }
    bool won = false; const bool loaded = load || resume;
    for (int s = from; s <= last && !won; s++) {
        setup(s); { size_t n = 0; for (int g : gaps) if (s - g > 0) low_size[n++] = s - g; while (lev.size() < n) lev.push_back(new Level), lev.back()->t.clear(), lev.back()->n.clear(); while (lev.size() > n) lev.back()->t.clear(), lev.back()->n.clear(), delete lev.back(), lev.pop_back(); fill_levels(); }
        for (int r = 1;; r++) {
            rounds++; const double t0 = now(), s0 = tsmall; Round R = round(lev.size(), r == 1 && !resume, s == from && !loaded ? 0 : s, s, nullptr); if (R.win) { won = true; break; } const Change& c = R.c; if (checks) verify(("size " + std::to_string(s) + " round " + std::to_string(r)).c_str());
            if (logs > 1) printf("  size %d round %d: new %zu, kept %zu, older ones dropped %zu, now %zu | %zu of %zu chunks rebuilt | walk %.2fs small %.2fs sort %.2fs update %.2f %.2f %.2f %.2f %.2fs | %.1fs, %.2f GB, peak %.2f, trees %.2f in %.2f | pre %.3g rec %.3g (open %.3g) letters %.3g made %.3g found %.3g\n", s, r, c.fresh, c.kept, c.gone, T.n + N.n, c.rebuilt, T.ch.size(), R.walk, tsmall - s0, R.sort, c.t[0], c.t[1], c.t[2], c.t[3], c.t[4], now(), resident() / 1e9, peak(), arena.used * 8 / 1e9, arena.held() / 1e9, (double)R.st.pre, (double)R.st.rec, (double)R.st.open, (double)R.st.tries, (double)R.st.made, (double)R.st.emit);
            (void)t0; if (!c.fresh) break;
        }
        if (won) { FILE* f = order_file; order_file = nullptr; Found none; update(none); order_file = f; } if (logs) printf("size %d: %zu windows%s, %d rounds (%d small), %.2fs, peak %.2f GB (tree %.2f GB, %zu chunks of %d letters)\n", s, T.n, won ? " WIN" : "", rounds, small_rounds, now(), peak(), arena.used * 8 / 1e9, T.ch.size(), T.D);
    }
    std::atomic<u64> by[32] = {}; each([&](size_t, u128 k) { by[len_of(k)]++; }); printf("Builder %s | %zu windows:", won ? "WINS" : "LOSES", T.n); for (int i = 0; i < 32; i++) if (by[i]) printf(" %d:%llu", i, (unsigned long long)by[i]);
    printf(" | %d rounds, %llu found, %.2fs, peak %.2f GB: walk %.2f small boards %.2f sort %.2f found tree %.2f its tidy %.2f merge %.2f top %.2f new tree %.2f\n", rounds, (unsigned long long)emitted, now(), peak(), tw, tsmall, ts, tu[0], tu[1], tu[2], tu[3], tu[4]);
    printf("walk: pre %.3g rec %.3g (open %.3g) letters %.3g made %.3g\n", (double)total.pre, (double)total.rec, (double)total.open, (double)total.tries, (double)total.made);
    if (order_file) { u64 h[8] = {(u64)W, (u64)K, (u64)top_m, (u64)SA, (u64)SB, (u64)last, 99, order_n}; fseek(order_file, 0, SEEK_SET); if (fwrite(h, 8, 8, order_file) != 8 || fclose(order_file)) die("cannot write the order file"); } if (savef) save(savef); return 0;
}
#endif
