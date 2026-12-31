// rowview.cpp = gaprow.cpp (window-solver/equal-rows) with more options. By Claude, not reviewed by a person. README.md in this folder has the commands and the test numbers.
// New here: the use of marks=N together with new groups in the gaps (elastic=1): a window has at most N own end points in view, so every list is FINITE and a loss is a final answer.
// elastic=1 levels=1 is the game with new groups in the gaps; elastic=3: new groups only at the ends of a window, elastic=4: only at its left end; solid=1: no intervals across a gap;
// won=FILE: these windows are won from the start (lines from gapfav.cpp or from dump=).
//
// The game on top of a row of equal groups, with many threads.
//
// Builder already has a long row of separate groups A B ... | A B ... | A B ... with M own colours in the same order. Every other interval has to meet all own colours (a rule for Builder only), so the own
// colours drop out of the game: the Algorithm has K = (all its colours) - M colours for the others. Cliques of at most W intervals, own ones included. The own end points cost nothing.
// The program collects all smallest winning windows with at most S end points of OTHER intervals inside. "WON" = the row of own groups alone is already a win.
//
// A window is a word of letters: 0 = the oldest other interval ends, r = one begins whose colour is the r-th of the closed colours (most recently used first), the last number = a new colour,
// 15 = the next own end point (M beginnings, M ends, and so on). Order of beginnings = order of ends for all intervals, so every other interval passes at least M own end points, and an own interval
// ends only when no other interval is open that may end already.
//
//   g++ -O2 -march=native -pthread -o equal equal.cpp          (-DUNIT=4 for more than 16 GB of nodes)
//   ./equal W K S own=M [marks=most own end points in a window] [threads=T] [from=S0] [show=c] [save=FILE] [load=FILE] [more=1]
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <sys/mman.h>
#include <sys/resource.h>
#include <pthread.h>
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
static int W, K, SMAX, NM = 99, THREADS = 1, OM = 1, PER = 2; static int CAP[16], NEED[16], EXACT = 1, CBG[16], CEN[16], CX = 5, MM = 2, CROSS = 1; static bool BEG[16]; static int ZB = 1, ZE = 1;   // OM own colours in every group, PER = 2 OM own end points in a period, CAP = how many others fit, NEED = own end points that an interval must pass
static const int MK = 15, MAXO = 12; static const u32 NEWC = 1u << 15, EDGE = 1u << 14, FIX = NEWC | EDGE, NONE = 0, EPS = 1, BUSY = 0xffffffffu; static const u8 LEAD = 1, FNEW = 2;
static double now() { static auto t0 = std::chrono::steady_clock::now(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
static inline u64 mix(u64 x) { x ^= x >> 32; x *= 0xd6e8feb86659fd93ull; x ^= x >> 29; x *= 0x9fb21c651e98df25ull; x ^= x >> 32; return x; }
template <class A> static A* room(size_t n) {
    void* p = mmap(nullptr, n * sizeof(A), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) { perror("mmap"); exit(2); }
    madvise(p, n * sizeof(A), MADV_HUGEPAGE); return (A*)p;
}
static thread_local int TH = 0;
struct alignas(64) Local { u64 sits = 0, used = 0; u32 at = 0, end = 0; u64 nodes = 0; }; static Local LOC[512];
template <class F> static void parallel(F f, int n) {
    struct A { F* f; int i; }; std::vector<A> as(n); std::vector<pthread_t> ts(n); pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 512ull << 20);
    for (int i = 0; i < n; i++) { as[i] = {&f, i}; pthread_create(&ts[i], &at, [](void* v) -> void* { A* a = (A*)v; TH = a->i; (*a->f)(a->i); return nullptr; }, &as[i]); } for (auto& t : ts) pthread_join(t, nullptr);
}
// ---- nodes: P[i] = letters (16 bits) | least cost (8 bits) << 16 | number of children << 24, then the children in the order of the letters; child EPS = complete
#ifndef UNIT
#define UNIT 1                                                // nodes begin at multiples of UNIT words: 1 = up to 16 GB of nodes, 2 = 32 GB, 4 = 64 GB
#endif
static u32* P; static std::atomic<u64> top_{2}; static std::atomic<u32>* HT; static u64 hmask; static int HBITS = 22; static std::atomic<int> full{0};
static inline u32* nd_(u32 n) { return P + (u64)n * UNIT; }
static inline int leastn(u32 n) { return n == NONE ? 99 : n == EPS ? 0 : (*nd_(n) >> 16 & 255); }
static inline u64 hash_node(const u32* w, int c) { u64 h = w[0]; for (int k = 1; k <= c; k++) h = mix(h ^ w[k]) + k; return mix(h); }
static u64 nodes_() { u64 s = 0; for (auto& l : LOC) s += l.nodes; return s; }
static void table(int bits) {                                 // new hash table, only between two walks
    std::atomic<u32>* old = HT; const u64 om = hmask; HT = room<std::atomic<u32>>(1ull << bits); hmask = (1ull << bits) - 1; HBITS = bits; if (!old) return;
    std::atomic<u64> at{0}; const u64 step = 1 << 16; parallel([&](int) { for (u64 s; (s = at.fetch_add(step)) <= om;) for (u64 i = s; i < s + step && i <= om; i++) { const u32 n = old[i]; if (!n) continue; u64 j = hash_node(nd_(n), *nd_(n) >> 24 & 31) & hmask; for (;; j = (j + 1) & hmask) { u32 z = 0; if (HT[j].compare_exchange_strong(z, n)) break; } } }, THREADS);
    munmap((void*)old, (om + 1) * 4);
}
static inline int phase(u32 n) { return *nd_(n) >> 29; }
static u32 make(const u32* ch, int a) {                              // ch[0..15], a = place
    u32 m = 0, w[18]; int c = 0, le = 99; for (int j = 0; j < 16; j++) if (ch[j] != NONE) { m |= 1u << j; w[++c] = ch[j]; le = std::min(le, leastn(ch[j]) + (j == MK ? 0 : j == 0 ? CEN[a] : CBG[a])); } if (!m) return NONE; w[0] = m | (u32)le << 16 | (u32)c << 24 | (u32)a << 29;
    Local& L = LOC[TH]; u32 mine = 0; const u32 len = (c + UNIT) / UNIT; for (u64 j = hash_node(w, c) & hmask, k = 0;; j = (j + 1) & hmask, k++) {
        if (k > 20000) { full = 1; return NONE; }              // table full: the step is done again with a larger one
        u32 n = HT[j].load(std::memory_order_acquire);
        if (!n) {
            if (!mine) { if ((u64)L.at + len > L.end) { const u64 s = top_.fetch_add(1 << 14); if (s + (1 << 14) > 0xfffffff0ull) { puts("too many nodes, build with a larger UNIT"); exit(3); } L.at = s; L.end = s + (1 << 14); } mine = L.at; memcpy(nd_(mine), w, 4 * (c + 1)); }
            if (HT[j].compare_exchange_strong(n, mine, std::memory_order_acq_rel)) { L.at += len; L.nodes++; if (k > 1000) full = 1; return mine; }
        }
        if (!memcmp(nd_(n), w, 4 * (c + 1))) return n;
    }
}
static inline u32 child(u32 n, int j) { const u32* x = nd_(n); const u32 m = *x & 0xffff; if (!(m >> j & 1)) return NONE; return x[1 + __builtin_popcount(m & ((1u << j) - 1))]; }
// ---- answers, 16 bytes each: a hash of 64 bits, 32 more bits of it, the answer (BUSY = somebody works on it)
static struct Memo {
    std::atomic<u64>* t = nullptr; u64 mask = 0; int bits = 0;
    void start(int b) { if (t) munmap((void*)t, (mask + 1) * 16); bits = b; mask = (1ull << b) - 1; t = room<std::atomic<u64>>(2 * (mask + 1)); for (auto& l : LOC) l.used = 0; }
    static u64 second(std::atomic<u64>& x) { u64 v; while (!(v = x.load(std::memory_order_acquire))) __builtin_ia32_pause(); return v; }
    // 0: not there and now reserved for me, 1: answer in r, 2: somebody works on it
    int look(u64 a, u64 c, u32& r, bool claim) { c |= 1ull << 32;
        for (u64 i = a & mask, k = 0;; i = (i + 1) & mask, k++) {
            if (k > 20000) { full = 2; return 0; }
            u64 v = t[2 * i].load(std::memory_order_acquire); if (!v) { if (!claim) return 0; if (t[2 * i].compare_exchange_strong(v, a, std::memory_order_acq_rel)) { t[2 * i + 1].store(c >> 32 << 32 | BUSY, std::memory_order_release); LOC[TH].used++; if (k > 2000) full = 2; return 0; } }
            if (v == a) { const u64 s = second(t[2 * i + 1]); if (s >> 32 == c >> 32) { r = (u32)s; return r == BUSY ? 2 : 1; } }
        }
    }
    void put(u64 a, u64 c, u32 r) { c |= 1ull << 32; for (u64 i = a & mask;; i = (i + 1) & mask) if (t[2 * i].load(std::memory_order_acquire) == a && second(t[2 * i + 1]) >> 32 == c >> 32) { t[2 * i + 1].store(c >> 32 << 32 | r, std::memory_order_release); return; } }
    u64 used() { u64 s = 0; for (auto& l : LOC) s += l.used; return s; }
} memo;
struct Pair { u32 a, b, op, r; }; static const int PB = 16; static thread_local Pair* PC = nullptr; static Pair* PCS[512];
static inline Pair& pair_(u32 a, u32 b, u32 op) { if (!PC) { if (!PCS[TH]) PCS[TH] = room<Pair>(1 << PB); PC = PCS[TH]; } return PC[mix((u64)a << 32 | b ^ op << 30) >> (64 - PB)]; }
static u32 unite(u32 a, u32 b) {
    if (a == NONE) return b; if (b == NONE || a == b) return a; if (a == EPS || b == EPS) return EPS; if (a > b) std::swap(a, b);
    { Pair& p = pair_(a, b, 1); if (p.a == a && p.b == b && p.op == 1) return p.r; } if (full) return NONE; u32 ch[16]; for (int j = 0; j < 16; j++) ch[j] = unite(child(a, j), child(b, j)); const u32 r = make(ch, phase(a)); if (!full) pair_(a, b, 1) = {a, b, 1, r}; return r;
}
// the same with the large table, for whole sets
static u32 both(u32 a, u32 b, bool minus) {
    if (minus) { if (a == NONE || b == NONE) return a; if (a == b || b == EPS) return NONE; if (a == EPS) return a; } else { if (a == NONE) return b; if (b == NONE || a == b) return a; if (a == EPS || b == EPS) return EPS; if (a > b) std::swap(a, b); }
    const u64 x = mix((u64)a << 32 | b) | 1, y = mix(x * 3 + minus) ^ (u64)(a * 7 + minus) << 32; u32 r; if (memo.look(x + 2 * minus, y, r, true) == 1) return r; if (full) return NONE;
    u32 ch[16]; const int s = TH * 5; for (int i = 0; i < 16; i++) { const int j = (i + s) & 15; ch[j] = both(child(a, j), child(b, j), minus); } r = make(ch, phase(a)); if (full) return NONE; memo.put(x + 2 * minus, y, r); return r;
}
// ELASTIC=1: Builder may put a new own group into a gap at a place where no other interval is open. So a window that needs one more whole period of own end points at such a place is won without it.
static int ELASTIC = 0, LV = 0, SOLID = 0, GCAP = 0;
// strict: windows of r (place 0, nothing else open) that begin with an untouched copy and go on with another untouched one (or end inside it): the same without one of them
static u32 strict_(u32 r, int skip) { u32 m = r; int t = 0; for (; t < skip + PER && m != NONE && m != EPS; t++) m = child(m, MK); if (m == NONE || (m == EPS && t <= skip)) return NONE; u32 c = m; for (int b = PER - 1; b >= 0; b--) { u32 ch[16]; for (int j = 0; j < 16; j++) ch[j] = NONE; ch[MK] = c; c = make(ch, b); } return c; }
static u32 close_(u32 n, int h, int a) {
    if (n == NONE || n == EPS) return n; const u64 x = mix((u64)n << 8 | (u64)h << 4 | (u64)a) ^ 0x5bd1e995ull, y = mix(x * 5 + 77) ^ (u64)(n * 13 + h * 16 + a) << 32; u32 r; if (memo.look(x | 1, y, r, true) == 1) return r; if (full) return NONE;
    u32 ch[16]; const int s = TH * 5; for (int i = 0; i < 16; i++) { const int j = (i + s) & 15; const u32 c = child(n, j); ch[j] = c == NONE ? NONE : close_(c, j == 0 ? h - 1 : j == MK ? h : h + 1, j == MK ? (a + 1) % PER : a); } if (full) return NONE; r = make(ch, a);
    if (ELASTIC == 2) { if (a == 0 && h == 0 && r != EPS) { const u32 z = strict_(r, PER); if (full) return NONE; if (z != NONE) r = both(r, z, false); } }
    else if (ELASTIC == 3) { if (a == 0 && h == 0 && r != EPS) { u32 m = n; for (int t = 0; t < PER && m != NONE && m != EPS; t++) m = child(m, MK); if (m == EPS) r = EPS; } }
    else if (ELASTIC == 4) { }
    else if (a == 0 && h == 0 && r != EPS) { u32 m = n; for (int t = 0; t < PER && m != NONE && m != EPS; t++) m = child(m, MK); if (m == EPS) r = EPS; else if (m != NONE) { const u32 z = close_(m, 0, 0); if (full) return NONE; r = both(r, z, false); } }
    if (full) return NONE; memo.put(x | 1, y, r); return r;
}
// ---- one walk
struct It { u32 n; u8 q, fl; u16 S; }; static inline u64 ord(const It& x) { return (u64)x.n << 16 | (u64)x.q << 8 | x.fl; }
struct LS {
    It a[700]; int n; LS() : n(0) {} void add(u32 nd, int q, int fl, u32 S) { if (n >= 700) { puts("list too long"); exit(3); } a[n++] = It{nd, (u8)q, (u8)fl, (u16)S}; }
    void norm() {
        if (n < 2) return; if (n < 24) { for (int i = 1; i < n; i++) { const It x = a[i]; const u64 o = ord(x); int j = i; for (; j > 0 && ord(a[j - 1]) > o; j--) a[j] = a[j - 1]; a[j] = x; } } else std::sort(a, a + n, [](const It& x, const It& y) { return ord(x) < ord(y); });
        int m = 0; for (int i = 1; i < n; i++) if (ord(a[i]) == ord(a[m])) a[m].S |= a[i].S; else a[++m] = a[i]; n = m + 1;
    }
};
static u32 T[MAXO][MAXO], N[MAXO][MAXO]; static int LE = 99, LN = 99; static bool all_ = false;      // old and new windows for every left cut; least cost of any window, of a new one; the limit is new, all windows count
static inline void roots(LS& l, int h, int a, int left, u32 S, int fl) {
    if (h >= W + 1) return; u32 t = T[h][a]; if (t != NONE && leastn(t) <= left) l.add(t, 0, fl, S); t = N[h][a]; if (t != NONE && leastn(t) <= left) l.add(t, 0, all_ ? fl : fl | FNEW, S);
}
static inline u32 moved(u32 m, int at) { const u32 b = (1u << at) - 1; return (m & ~(b * 2 + 1)) | (m & b) << 1 | (m >> at & 1); }
static int RR[16], QQ[16]; struct Pos { int h, a, ub, left, nm; bool first; int hold, k; int xneed; bool edge; u32 nd; int run = 0, lt = 0; };      // a = phase, nd = how many open intervals may end now, after 1, 2, ... own end points (3 bits each)
static void keyof(int kind, const Pos& p, const LS& l, u32 C, u32 E, bool nw, u64& a, u64& b) {
    const u64 z = (kind ? (u64)p.hold | (u64)p.k << 4 | (u64)p.xneed << 8 | (u64)p.edge << 12 : 0) | (u64)p.nd << 13 | (u64)p.run << 40 | (u64)p.lt << 46, y = ((u64)C | (u64)E << 16 | (u64)p.h << 32 | (u64)p.a << 36 | (u64)p.ub << 40 | (u64)p.left << 44 | (u64)p.nm << 50 | (u64)kind << 57 | (u64)nw << 59 | (u64)p.first << 60) ^ mix(z + 77);
    a = mix(y); b = mix(z + 0x1234567 * (y >> 7) + y); for (int i = 0; i < l.n; i++) { const u64 x = ord(l.a[i]) << 16 | l.a[i].S; a = mix(a ^ x) + 0x9e3779b97f4a7c15ull; b = mix(b + x * 0xd1342543de82ef95ull) ^ (a >> 13); } a |= 1;
}
struct Out { u32 dl = 0, doo = 0, dn = 0; };
static inline void go(const It& x, int j, u32 S, int left, LS& o, Out& d) {      // j is already the letter in the window's own counting
    const int jj = (j >= 1 && j != MK && j > x.q + 1) ? x.q + 1 : j; const u32 c = child(x.n, jj); if (c == NONE) return; if (c == EPS) { if (x.fl & LEAD) d.dl |= S; else d.doo |= S; if (x.fl & FNEW) d.dn |= S; return; } if (leastn(c) > left) return;
    int q = x.q; if (jj == 0) q++; else if (jj != MK && jj <= q) q--; o.add(c, q, x.fl, S);
}
static void settle(const Out& d, u32& C, u32& E, bool& nw, LS& o) {
    if (C & d.dn) nw = true; E = (E | (C & d.dl)) & ~d.doo; C &= ~(d.dl | d.doo); int m = 0; for (int i = 0; i < o.n; i++) { It x = o.a[i]; x.S &= (x.fl & LEAD) ? C : (C | E); if (x.S) o.a[m++] = x; } o.n = m;
}
static bool hopeless(bool open, const Pos& p, const LS& o, u32 C, u32 E, bool nw) {
    u32 al = 0, le = 0, fn = 0; for (int i = 0; i < o.n; i++) { al |= o.a[i].S; if (o.a[i].fl & LEAD) le |= o.a[i].S; if (o.a[i].fl & FNEW) fn = 1; } const u32 miss = C & ~al; if (!E && !le) return true;
    if (!nw && !fn && (!open || p.left + 1 < LN)) return true;      // no window of the last round can be used any more
    if (!miss) return false; if (!open) return true; if (p.left + 1 >= LE) return false; const int need = __builtin_popcount(miss & ~NEWC) + ((miss & NEWC) ? K - p.ub : 0); return need > ((CX & 3) ? std::min(p.left, W - 1 - p.k) : W - 1 - p.k);
}
struct Kid { int kind, j; Pos q; u32 C, E; bool nw; u64 a, b; LS o; };      // kind 0: the new interval comes later, 1: it is open, 2: it is over
static u32 solve(const Kid& k);
static inline u32 ask(const Kid& k, bool help, bool& wait) { u32 r; const int c = memo.look(k.a, k.b, r, true); wait = false; if (c == 1) return r; if (c == 2 && !help) { wait = true; return NONE; } if (full) return NONE; r = solve(k); if (!full) memo.put(k.a, k.b, r); return r; }
static void finish(Kid* kd, int n, u32* ch) {                 // answers of the n kids; those that other threads work on come last
    bool w; if (THREADS == 1) { for (int i = 0; i < n; i++) ch[kd[i].j] = ask(kd[i], true, w); return; }
    int late[20], m = 0; const int s = n ? (TH * 7 + (int)(LOC[TH].sits & 3)) % n : 0; for (int i = 0; i < n; i++) { const int x = i + s < n ? i + s : i + s - n; const u32 r = ask(kd[x], false, w); if (w) late[m++] = x; else ch[kd[x].j] = r; } for (int i = 0; i < m; i++) ch[kd[late[i]].j] = ask(kd[late[i]], true, w);
}
static inline void mark(Pos& q) { q.a = (q.a + 1) % PER; q.nm--; const u32 c = q.nd & 7; q.nd = (q.nd >> 3) + c; }
static u32 solve0(const Kid& me) {
    const Pos& p = me.q; const LS& l = me.o; u32 R = NONE; const int cl = p.ub - p.h; bool w;
    if (p.h < CAP[p.a] && BEG[p.a]) {                                     // the new interval begins here
        Kid k; Pos& q = k.q; q = p; q.hold = p.h; q.k = 0; q.xneed = NEED[p.a]; q.edge = p.first; LS& o = k.o; Out d; u32 C = 0; for (int i = p.h; i < p.ub; i++) C |= 1u << i; if (p.ub < K) C |= NEWC; u32 E = q.edge ? EDGE : 0; bool nw = all_;
        for (int i = 0; i < l.n; i++) { const It& x = l.a[i]; for (int r = 1; r <= std::min(x.q + 1, cl + 1); r++) { u32 S; if (r <= x.q) S = r <= cl ? 1u << (p.h + r - 1) : 0; else { S = 0; for (int y = r; y <= cl; y++) S |= 1u << (p.h + y - 1); if (p.ub < K) S |= NEWC; } if (r == cl + 1 && r <= x.q) S = 0; S &= C; if (S) go(x, r, S, p.left + 1, o, d); } }
        settle(d, C, E, nw, o); if (C | E) { roots(o, p.h + 1, p.a, p.left + 1, C | E, q.edge ? LEAD : 0); o.norm(); if (!hopeless(true, q, o, C, E, nw)) { k.kind = 1; k.C = C; k.E = E; k.nw = nw; keyof(1, q, o, C, E, nw, k.a, k.b); R = ask(k, true, w); } }
    }
    if (R == EPS) return R;
    Kid* kd = (Kid*)alloca(sizeof(Kid) * (cl + 4)); int n = 0; u32 ch[16] = {0};
    auto next = [&](int j) {
        Kid& k = kd[n]; Pos& q = k.q; q = p; q.first = false; int r = j; if (j == 0) { if (q.lt != 1) q.lt = 1, q.run++; if (q.run > RR[p.a]) return; q.h--; q.nd--; q.left -= CEN[p.a]; } else if (j == MK) { if ((int)(p.nd >> 3 & 7) > QQ[p.a]) return; mark(q); q.run = q.lt = 0; } else { if (q.lt != 2) q.lt = 2, q.run++; if (q.run > RR[p.a]) return;  const int at = p.h + r - 1; if (at == p.ub) q.ub++; q.h++; q.left -= CBG[p.a]; q.nd += 1u << 3 * NEED[q.a]; }
        if (q.left < 0) return; LS& o = k.o; o.n = 0; Out d; for (int i = 0; i < l.n; i++) go(l.a[i], j, 1, q.left + 2, o, d); if (d.dl | d.doo) return; bool le = false, fn = all_ || q.left + 2 >= LN; for (int i = 0; i < o.n; i++) { if (o.a[i].fl & LEAD) le = true; if (o.a[i].fl & FNEW) fn = true; } if (!le || !fn) return;
        roots(o, q.h, q.a, q.left + 2, 1, 0); o.norm(); k.kind = 0; k.j = j; k.C = k.E = 0; k.nw = false; keyof(0, q, o, 0, 0, false, k.a, k.b); n++;
    };
    if (p.h > 0 && (p.nd & 7)) next(0); if (p.h < CAP[p.a] && BEG[p.a]) for (int r = 1; r <= cl + (p.ub < K); r++) next(r); if (p.nm > 0 && p.h <= CAP[(p.a + 1) % PER] && !(p.nd & 7)) next(MK);
    finish(kd, n, ch); return unite(R, make(ch, p.a));
}
static u32 solve12(const Kid& me) {
    const Pos& p = me.q; const LS& l = me.o; const u32 C = me.C, E = me.E; const bool nw = me.nw, open = me.kind == 1; u32 R = NONE; const int cl = p.ub - p.h; bool w;
    if (open && p.hold == 0 && p.xneed == 0) {                // the new interval ends here
        Kid k; LS& o = k.o; Out d; for (int i = 0; i < l.n; i++) go(l.a[i], 0, l.a[i].S, p.left, o, d); u32 C2 = C, E2 = E; bool n2 = nw; settle(d, C2, E2, n2, o);
        if (!C2) R = E2 && n2 ? EPS : NONE; else { o.norm(); k.q = p; k.q.xneed = 0; if (!hopeless(false, k.q, o, C2, E2, n2)) { k.kind = 2; k.C = C2; k.E = E2; k.nw = n2; keyof(2, k.q, o, C2, E2, n2, k.a, k.b); R = ask(k, true, w); } }
    }
    if (R == EPS) return R;
    Kid* kd = (Kid*)alloca(sizeof(Kid) * (cl + 4)); int n = 0; u32 ch[16] = {0}; const u32 CE = C | E;
    auto next = [&](int r) {
        Kid& k = kd[n]; Pos& q = k.q; q = p; const int at = p.h + r - 1; u32 S1 = CE, S2 = 0, S3 = 0; int x2 = 0, x3 = 0;
        if (r == 0) { if (q.lt != 1) q.lt = 1, q.run++; if (q.run > RR[p.a]) return; q.h--; q.nd--; q.left -= CEN[p.a]; if (open) q.hold--; } else if (r == MK) { if ((int)(p.nd >> 3 & 7) > QQ[p.a]) return; mark(q); q.run = q.lt = 0; if (open && q.xneed) q.xneed--; }
        else { if (q.lt != 2) q.lt = 2, q.run++; if (q.run > RR[p.a]) return;
            const bool isnew = at == p.ub; const int fresh = K - p.ub; if (isnew) q.ub++; if (at >= p.k) q.k++; q.h++; q.left -= CBG[p.a]; q.nd += 1u << 3 * NEED[q.a]; const u32 low = (1u << at) - 1, high = ~(low * 2 + 1) & 0xffff;
            if (open) { S1 = CE & high; S2 = CE & low; x2 = r - 1; if (isnew && fresh < 2) S1 &= ~NEWC; if (isnew) S1 &= NEWC; }
            else if (at < p.k) S1 = CE; else { S1 = CE & low; S2 = CE & high; S3 = CE & (1u << at); x2 = r + 1; x3 = p.k - p.h + 1; if (isnew) { S2 = CE & NEWC; S3 = CE & NEWC; if (fresh < 2) S2 = 0; } }
        }
        if (q.left < 0) return; LS& o = k.o; o.n = 0; Out d; const bool ope = r != 0 && r != MK; const int rm = q.left + (open ? 1 : 0);
        auto mv = [&](u32 S) { return ope ? ((S & FIX) | (moved(S & ~FIX, at) & 0x3fff)) : S; };
        for (int i = 0; i < l.n; i++) { const It& x = l.a[i]; u32 s = x.S & S1; if (s) go(x, r, mv(s), rm, o, d); s = x.S & S2; if (s) go(x, x2, mv(s), rm, o, d); s = x.S & S3; if (s) go(x, x3, 1, rm, o, d); }
        u32 C2 = mv(C & (S1 | S2)), E2 = mv(E & (S1 | S2)) | (E & EDGE); if (C & S3) C2 |= 1; if (E & S3) E2 |= 1; bool n2 = nw; settle(d, C2, E2, n2, o); if (!(C2 | E2)) return; if (!open && !C2) { ch[r] = E2 && n2 ? EPS : NONE; return; }
        if (open) roots(o, q.h + 1, q.a, q.left + 1, C2 | E2, q.edge ? LEAD : 0); o.norm(); if (hopeless(open, q, o, C2, E2, n2)) return; k.kind = me.kind; k.j = r; k.C = C2; k.E = E2; k.nw = n2; keyof(k.kind, q, o, C2, E2, n2, k.a, k.b); n++;
    };
    if (p.h > 0 && (p.nd & 7) && (!open || p.hold > 0)) next(0); if (p.h + (open ? 1 : 0) < CAP[p.a] && BEG[p.a]) for (int r = 1; r <= cl + (p.ub < K); r++) next(r); if (p.nm > 0 && p.h + (open ? 1 : 0) <= CAP[(p.a + 1) % PER] && !(p.nd & 7) && !(open && !p.xneed)) next(MK);
    finish(kd, n, ch); return unite(R, make(ch, p.a));
}
static u32 solve(const Kid& k) { LOC[TH].sits++; return k.kind ? solve12(k) : solve0(k); }
// leaves out the windows that contain a smaller one
static u32 filter(u32 r, int h, int a, const LS& l, u64 x, u64 y);
static u32 filt(u32 r, int h, int a, const LS& l) { if (r == NONE || r == EPS) return r; Pos p{h, a, 0, 0, 0, false, 0, 0, 0, false, 0}; u64 x, y; keyof(3, p, l, r & 0xffff, r >> 16, false, x, y); u32 R; if (memo.look(x, y, R, true) == 1) return R; if (full) return NONE; R = filter(r, h, a, l, x, y); if (!full) memo.put(x, y, R); return R; }
static u32 filter(u32 r, int h, int a, const LS& l, u64, u64) {
    u32 ch[16] = {0}; const int s = TH * 5; for (int i = 0; i < 16; i++) {
        const int j = (i + s) & 15; const u32 c = child(r, j); if (c == NONE) continue; LS o; Out d; for (int t = 0; t < l.n; t++) go(l.a[t], j, 1, 98, o, d); if (d.dl | d.doo) continue; if (c == EPS) { ch[j] = EPS; continue; }
        int h2 = h, a2 = a; if (j == 0) h2--; else if (j == MK) a2 = (a2 + 1) % PER; else h2++; roots(o, h2, a2, 98, 1, 0); o.norm(); ch[j] = filt(c, h2, a2, o);
    }
    return make(ch, a);
}
static u64 count_(u32 n) {                                    // number of windows of a set, with the large table
    if (n == NONE) return 0; if (n == EPS) return 1; const u64 key = 1ull << 63 | n; u64 i = mix(n) & memo.mask, v; for (u64 k = 0;; i = (i + 1) & memo.mask, k++) { if (k > 20000) { full = 2; return 0; } v = memo.t[2 * i].load(); if (!v && memo.t[2 * i].compare_exchange_strong(v, key)) { LOC[TH].used++; if (k > 2000) full = 2; break; } if (v == key) { v = memo.t[2 * i + 1].load(); if (v) return v; break; } }
    if (full) return 0; u64 s = 0; const u32* x = nd_(n); const int c = *x >> 24 & 31, z = TH % c; for (int k = 0; k < c; k++) s += count_(x[1 + (k + z) % c]); memo.t[2 * i + 1].store(s); return s;
}
// copies the nodes of a set into the new space P; old = the space before
static u32* OLD; static u32 copy_(u32 n) {
    if (n == NONE || n == EPS) return n; const u64 key = 1ull << 63 | n; u64 i = mix(n) & memo.mask, v; for (u64 k = 0;; i = (i + 1) & memo.mask, k++) { if (k > 20000) { full = 2; return 0; } v = memo.t[2 * i].load(); if (!v && memo.t[2 * i].compare_exchange_strong(v, key)) { LOC[TH].used++; if (k > 2000) full = 2; break; } if (v == key) { v = memo.t[2 * i + 1].load(); if (v) return (u32)v; break; } }
    if (full) return NONE; const u32* x = OLD + (u64)n * UNIT; const u32 m = *x & 0xffff; const int c = *x >> 24 & 31, z = TH % c; u32 ch[16] = {0}, id[16]; for (int j = 0, k = 0; j < 16; j++) if (m >> j & 1) id[k++] = j; for (int k = 0; k < c; k++) { const int y = (k + z) % c; ch[id[y]] = copy_(x[1 + y]); } if (full) return NONE; const u32 r = make(ch, *x >> 29); memo.t[2 * i + 1].store(r); return r;
}
// ---- text
static std::string text(int o, int a, const std::vector<int>& w) {
    std::string s; int u = o; std::vector<int> q, cl; for (int i = 0; i < std::min(a, PER - a); i++) s += '('; for (int i = 0; i < o; i++) { q.push_back(i); s += (char)('A' + i); } s += '['; int ph = a;
    for (int j : w) if (j == 0) { const int c = q[0]; q.erase(q.begin()); s += (char)('a' + c); cl.insert(cl.begin(), c); } else if (j == MK) { s += ph < OM ? '(' : ')'; ph = (ph + 1) % PER; } else { int c; if (j <= (int)cl.size()) { c = cl[j - 1]; cl.erase(cl.begin() + j - 1); } else c = u++; q.push_back(c); s += (char)('A' + c); }
    s += ']'; for (int c : q) s += (char)('a' + c); return s;
}
static void show(u32 n, int o, int a, int lim, std::vector<int>& w, int& left) { if (n == NONE || left <= 0) return; if (n == EPS) { left--; printf("  %s\n", text(o, a, w).c_str()); return; } for (int j = 0; j < 16; j++) { const u32 c = child(n, j); if (c == NONE) continue; const int co = j == MK ? 0 : j == 0 ? CEN[phase(n)] : CBG[phase(n)]; if (leastn(c) + co > lim) continue; w.push_back(j); show(c, o, a, lim - co, w, left); w.pop_back(); } }
static FILE* DF = nullptr; static void dump(u32 n, int o, int a, int rd, std::vector<int>& w) { if (n == NONE) return; if (n == EPS) { fprintf(DF, "%d %d %d ", rd, o, a); for (int j : w) fputc(j == MK ? '|' : '0' + j, DF); fputs(".\n", DF); return; } for (int j = 0; j < 16; j++) { const u32 c = child(n, j); if (c == NONE) continue; w.push_back(j); dump(c, o, a, rd, w); w.pop_back(); } }
template <class F> static void cuts(F f) { for (int a = 0; a < PER; a++) for (int o = 0; o <= CAP[a]; o++) f(o, a); }
int main(int argc, char** argv) { for (int i = 0; i < 16; i++) RR[i] = QQ[i] = 63;
    if (argc < 4) { puts("equal W K S own=M [marks=N] [threads=T] [from=S0] [show=c] [dump=FILE] [save=FILE] [load=FILE] [table=bits] [more=1]"); return 1; }
    W = atoi(argv[1]); K = atoi(argv[2]); SMAX = atoi(argv[3]); int from = 0, sh = -1, tb = 22, go_on = 0; std::string save, load, won; for (int i = 4; i < argc; i++) {
        const std::string a = argv[i]; auto v = [&](const char* n, int& x) { if (a.rfind(n, 0) == 0) x = atoi(a.c_str() + strlen(n)); };
        v("m=", MM); v("turn0=", RR[0]); v("turn1=", RR[1]); v("pin0=", QQ[0]); v("pin1=", QQ[1]); v("solid=", SOLID); v("gcap=", GCAP); v("levels=", LV); v("elastic=", ELASTIC); v("cross=", CROSS); v("cx=", CX); v("zb=", ZB); v("ze=", ZE); v("marks=", NM); v("from=", from); v("show=", sh); v("table=", tb); v("threads=", THREADS); v("more=", go_on); if (a.rfind("dump=", 0) == 0) DF = fopen(a.c_str() + 5, "w"); if (a.rfind("save=", 0) == 0) save = a.substr(5); if (a.rfind("won=", 0) == 0) won = a.substr(4); if (a.rfind("load=", 0) == 0) load = a.substr(5);
    }
    THREADS = std::clamp(THREADS, 1, 500); P = room<u32>((u64)UNIT << 32); table(tb); OM = LV ? W - MM : CROSS ? 2 : 1; PER = 2 * OM; if (NM > 60) NM = 3 * PER; for (int a = 0; a < PER; a++) { NEED[a] = OM; BEG[a] = true; CBG[a] = ZB; CEN[a] = ZE; CAP[a] = a == 0 ? W : a == OM ? MM : W - 1; } if (LV) { for (int a = 0; a < PER; a++) { CAP[a] = W - std::min(a, PER - a); BEG[a] = a == 0 || (SOLID ? a == OM : a >= OM); } if (GCAP) CAP[0] = GCAP; } else if (CROSS) { BEG[1] = false; CBG[3] = CX & 3; CEN[1] = CX >> 2; }
    static std::vector<u32> PERM[MAXO][MAXO]; for (int a = 0; a < PER; a++) for (int o = 0; o <= CAP[a]; o++) {      // all ways how the intervals that are open at the left cut can have begun
        std::vector<int> c(OM + 1); auto rec = [&](auto& self, int i, int sum) -> void { if (i == OM) { c[i] = o - sum; if (o <= CAP[a] && (!c[i] || BEG[a])) { u32 nd = 0; for (int x = 0; x <= OM; x++) nd |= (u32)c[x] << 3 * x; PERM[o][a].push_back(nd); } return; } for (c[i] = 0; sum + c[i] <= std::min(o, CAP[(a + PER * 3 - OM + i) % PER]) && (!c[i] || BEG[(a + PER * 3 - OM + i) % PER]); c[i]++) self(self, i + 1, sum + c[i]); }; rec(rec, 0, 0); }
    if (!won.empty()) { FILE* f = fopen(won.c_str(), "r"); int o, a, cnt = 0; char w[200]; while (f && fscanf(f, "%d %d %199s", &o, &a, w) == 3) { std::vector<int> l; for (char* c = w; *c && *c != '.'; c++) l.push_back(*c == '|' ? MK : *c - '0'); std::vector<int> ph; int p = a; for (int j : l) { ph.push_back(p); if (j == MK) p = (p + 1) % PER; } u32 r = EPS; for (int i = (int)l.size() - 1; i >= 0; i--) { u32 ch[16] = {0}; ch[l[i]] = r; r = make(ch, ph[i]); } T[o][a] = unite(T[o][a], r); cnt++; if (DF) fprintf(DF, "0 %d %d %s.\n", o, a, w); } printf("%d windows given\n", cnt); }
    int goal = -1, gphase = 0; const int lim = SMAX; if (!from) from = lim;
    if (!load.empty()) {                                      // go on from a saved set, closed for limit h[3]
        FILE* f = fopen(load.c_str(), "rb"); u64 h[8]; if (!f || fread(h, sizeof h, 1, f) != 1 || h[0] != 0x31544e494f50ull || h[1] != (u64)W || h[2] != (u64)K || h[4] != (u64)NM || h[5] != (u64)OM || h[6] != UNIT) { puts("wrong file"); return 2; }
        if (fread(T, sizeof T, 1, f) != 1 || fread(N, sizeof N, 1, f) != 1 || fread(P, 4 * UNIT, h[7], f) != h[7]) { puts("file too short"); return 2; } fclose(f); top_ = h[7]; from = h[3] + 1; std::vector<u32> st; std::vector<bool> seen(h[7]); cuts([&](int o, int a) { st.push_back(T[o][a]); st.push_back(N[o][a]); }); std::vector<u32> all; while (!st.empty()) { const u32 n = st.back(); st.pop_back(); if (n < 2 || seen[n]) continue; seen[n] = true; all.push_back(n); const u32* x = nd_(n); for (u32 k = 1; k <= (*x >> 24 & 31); k++) st.push_back(x[k]); }
        while ((1ull << HBITS) < 3 * all.size()) { munmap((void*)HT, (hmask + 1) * 4); HT = nullptr; table(HBITS + 1); } LOC[0].nodes = all.size(); for (u32 n : all) { u64 j = hash_node(nd_(n), *nd_(n) >> 24 & 31) & hmask; while (HT[j]) j = (j + 1) & hmask; HT[j] = n; } printf("loaded: limit %llu, %zu nodes\n", (unsigned long long)h[3], all.size());
    }
    for (int s = from; s <= lim && goal < 0; s++) {
        SMAX = s; bool first = true;
        for (int rd = 1;; rd++) {
            all_ = first; LE = LN = 99; cuts([&](int o, int a) { LE = std::min({LE, leastn(T[o][a]), leastn(N[o][a])}); LN = std::min(LN, leastn(N[o][a])); }); if (rd == 1 && LE == 99) LE = 0; if (all_) LN = 0;
            static u32 R[MAXO][MAXO], U[MAXO][MAXO], T2[MAXO][MAXO], O[MAXO][MAXO], No[MAXO][MAXO], U1[MAXO][MAXO]; for (auto& l : LOC) l.sits = 0;
            std::vector<std::pair<int, int>> v; cuts([&](int o, int a) { if (o < CAP[a]) v.push_back({o, a}); }); const int n = v.size(); static int bits[5] = {18, 16, 16, 16, 16};      // size of the table for the walk, for unions, for the filter, for counting, for differences
            if (first && (s > from || !load.empty())) for (int& b : bits) b += 2;
            u64 walk = 0;      // situations looked at
            // f on all left cuts by all threads; when a table is full, once more with a larger one
            auto all = [&](int kind, auto f) {
                for (;;) { while ((1ull << HBITS) < 3 * nodes_()) table(HBITS + 1); memo.start(bits[kind]); full = 0; parallel([&](int) { for (int i = 0; i < n; i++) { auto [o, a] = v[(i + TH * 3) % n]; f(o, a); } }, THREADS); if (!full) break; printf("  table of %s full, this step is done again with a larger one\n", full == 1 ? "nodes" : "answers"); if (full == 1) table(HBITS + 1); else bits[kind]++; for (auto& l : LOC) l.sits = 0; }
                const u64 u = memo.used(); if (!kind) for (auto& l : LOC) walk += l.sits; bits[kind] = 16; while ((1ull << bits[kind]) < u + u / 2) bits[kind]++;
            };
            all(0, [&](int o, int a) { u32 sum = NONE; const auto& pv = PERM[o][a]; for (size_t i = 0; i < pv.size() && !full; i++) { Kid k; roots(k.o, o, a, 98, 1, LEAD); k.o.norm(); k.q = Pos{o, a, o, SMAX, NM, true, 0, 0, 0, false, pv[(i + TH) % pv.size()]}; k.kind = 0; k.C = k.E = 0; k.nw = false; keyof(0, k.q, k.o, 0, 0, false, k.a, k.b); bool w; const u32 r = ask(k, true, w); if (full) break; sum = unite(sum, r); } if (!full) R[o][a] = sum; }); const double t1 = now();
            if (ELASTIC) { static u32 R2[MAXO][MAXO]; memcpy(R2, R, sizeof R); all(1, [&](int o, int a) { u32 x = close_(R2[o][a], o, a); if (ELASTIC == 2) { if (o == 0 && a == 0) for (int b = 1; b < PER && !full && x != EPS; b++) { const u32 y = R2[0][b] == NONE ? NONE : close_(R2[0][b], 0, b); if (full || y == NONE) continue; const u32 z = strict_(y, PER - b); if (!full && z != NONE) x = both(x, z, false); } }
                else if (o == 0 && a == 0) for (int b = ELASTIC >= 3 ? 0 : 1; b < PER && !full && x != EPS; b++) { u32 m = R2[0][b]; for (int t = b; t < PER && m != NONE && m != EPS; t++) m = child(m, MK); if (m == EPS) x = EPS; else if (m != NONE) { const u32 z = close_(m, 0, 0); if (!full) x = both(x, z, false); } } if (!full) R[o][a] = x; }); }
            memcpy(O, T, sizeof T); memcpy(No, N, sizeof N); all(1, [&](int o, int a) { const u32 x = both(O[o][a], No[o][a], false), y = both(x, R[o][a], false); if (!full) { U1[o][a] = x; U[o][a] = y; } });      // old and new windows together
            memcpy(T, U, sizeof T); memset(N, 0, sizeof N); all(2, [&](int o, int a) { LS l; const u32 r = filt(U[o][a], o, a, l); if (!full) T2[o][a] = r; });                                                                // without those that contain a smaller one
            all(4, [&](int o, int a) { const u32 x = both(T2[o][a], U1[o][a], true), y = both(T2[o][a], x, true); if (!full) { U[o][a] = x; O[o][a] = y; } }); memcpy(N, U, sizeof N); memcpy(T, O, sizeof T);
            u64 c = 0, cn = 0; bool any = false; static u64 cc[2][MAXO][MAXO]; all(3, [&](int o, int a) { const u64 x = count_(T2[o][a]), y = count_(N[o][a]); if (!full) { cc[0][o][a] = x; cc[1][o][a] = y; } }); cuts([&](int o, int a) { if (o >= CAP[a]) return; if (N[o][a] != NONE) any = true; c += cc[0][o][a]; cn += cc[1][o][a]; if (DF) { std::vector<int> w; dump(N[o][a], o, a, s * 1000 + rd, w); } });
            struct rusage ru; getrusage(RUSAGE_SELF, &ru); printf("limit %d round %d: %llu new, %llu in all, %llu situations, %llu words of nodes, walk until %.1f s, end %.1f s, %.2f GB\n", s, rd, (unsigned long long)cn, (unsigned long long)c, (unsigned long long)walk, (unsigned long long)top_.load(), t1, now(), ru.ru_maxrss / 1048576.0); fflush(stdout); first = false;
            for (int a = 0; a < PER; a++) { u32 e = T2[0][a]; int k = 0; for (; e != NONE && e != EPS; k++) e = child(e, MK); if (e == EPS && (goal < 0 || k < goal)) { goal = k; gphase = a; } } if (goal >= 0 && !go_on) break; if (!any) break;      // is a row of own groups alone won?
        }
        {   // only the nodes that are still used
            const u64 before = top_; std::vector<std::pair<int, int>> v; cuts([&](int o, int a) { v.push_back({o, a}); }); OLD = P; static u32 X[2][MAXO][MAXO]; int b = 18; while ((1ull << b) < nodes_() / 2) b++; const int hb = HBITS;
            for (;; b++) { P = room<u32>((u64)UNIT << 32); munmap((void*)HT, (hmask + 1) * 4); HT = nullptr; table(std::max(22, std::min(hb, b + 1))); top_ = 2; for (auto& l : LOC) { l.at = l.end = 0; l.nodes = 0; } memo.start(b); full = 0; parallel([&](int) { const int n = v.size(); for (int i = 0; i < n; i++) { auto [o, a] = v[(i + TH * 3) % n]; const u32 x = copy_(T[o][a]), y = copy_(N[o][a]); if (!full) { X[0][o][a] = x; X[1][o][a] = y; } } }, THREADS); if (!full) break; munmap(P, (u64)UNIT << 34); }
            memcpy(T, X[0], sizeof T); memcpy(N, X[1], sizeof N); munmap(OLD, (u64)UNIT << 34); for (auto& p : PCS) if (p) { munmap(p, sizeof(Pair) << PB); p = nullptr; } printf("nodes: %llu words, %llu after cleaning, %.1f s\n", (unsigned long long)before * UNIT, (unsigned long long)top_ * UNIT, now());
            if (!save.empty()) { FILE* f = fopen((save + ".new").c_str(), "wb"); const u64 h[8] = {0x31544e494f50ull, (u64)W, (u64)K, (u64)s, (u64)NM, (u64)OM, UNIT, top_}; bool ok = f && fwrite(h, sizeof h, 1, f) == 1 && fwrite(T, sizeof T, 1, f) == 1 && fwrite(N, sizeof N, 1, f) == 1 && fwrite(P, 4 * UNIT, top_, f) == top_; if (f) ok = !fclose(f) && ok; if (ok) ok = !rename((save + ".new").c_str(), save.c_str()); puts(ok ? "saved" : "NOT saved"); }
        }
        if (goal >= 0) printf("cliques of %d, %d colours, limit %d: WON%s\n", W, K, s, (" with " + std::to_string(goal) + " own end points from phase " + std::to_string(gphase)).c_str()); else printf("cliques of %d, %d colours, limit %d: lost\n", W, K, s); fflush(stdout);
    }
    if (DF) fclose(DF); if (sh >= 0) cuts([&](int o, int a) { if (o >= CAP[a]) return; std::vector<int> w; int left = 400; show(unite(T[o][a], N[o][a]), o, a, sh, w, left); });
}
