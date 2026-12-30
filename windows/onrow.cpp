// The game on top of a given row. The row is a fixed set of own intervals, for example ABCabcDEFdefABCabc (capital letter = begins, small letter = ends). They are on the board from the start and cost nothing.
// All other intervals of Builder are free as usual: order of beginnings = order of ends, cliques of at most W, the Algorithm has K colours. A window is a part of the board between two cuts; its size is the number of end points of OTHER intervals in it.
// see=Q: every other interval has to meet at least Q own intervals (a rule for Builder only, so a win is still a win).
//   g++ -O2 -march=native -pthread -o onrow onrow.cpp
//   ./onrow W K S ROW [see=Q] [threads=T] [from=S0] [show=c] [dump=FILE] [save=FILE] [load=FILE]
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
static int W, K, SMAX, THREADS = 1;
static const int MK = 15; static const u32 NEWC = 1u << 15, EDGE = 1u << 14, FIX = NEWC | EDGE, NONE = 0, EPS = 1, BUSY = 0xffffffffu; static const u8 LEAD = 1, FNEW = 2;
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
// ---- nodes: P[i] = letters (16 bits) | least cost (8 bits) << 16 | number of children (5 bits) << 24 | flags, then the children in the order of the letters; child EPS = complete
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
    std::atomic<u64> at{0}; const u64 step = 1 << 16; parallel([&](int) { for (u64 s; (s = at.fetch_add(step)) <= om;) for (u64 i = s; i < s + step && i <= om; i++) { const u32 n = old[i]; if (!n) continue; u64 j = hash_node(nd_(n), (*nd_(n) >> 24 & 31)) & hmask; for (;; j = (j + 1) & hmask) { u32 z = 0; if (HT[j].compare_exchange_strong(z, n)) break; } } }, THREADS);
    munmap((void*)old, (om + 1) * 4);
}
static const u32 F0 = 1u << 29, FA = 1u << 30;               // F0: here the letter 0 costs nothing (an own interval ends), FA: no letter costs anything (the colour of an own interval that begins)
static inline int cost(u32 fl, int j) { return j == MK || (fl & FA) || (j == 0 && (fl & F0)) ? 0 : 1; }
static u32 make(const u32* ch, u32 fl) {                      // ch[0..15]
    u32 m = 0, w[18]; int c = 0, le = 99; for (int j = 0; j < 16; j++) if (ch[j] != NONE) { m |= 1u << j; w[++c] = ch[j]; le = std::min(le, leastn(ch[j]) + cost(fl, j)); } if (!m) return NONE; w[0] = m | (u32)le << 16 | (u32)c << 24 | fl;
    Local& L = LOC[TH]; u32 mine = 0; const u32 len = (c + UNIT) / UNIT; for (u64 j = hash_node(w, c) & hmask, k = 0;; j = (j + 1) & hmask, k++) {
        u32 n = HT[j].load(std::memory_order_acquire);
        if (!n) {
            if (!mine) { if ((u64)L.at + len > L.end) { const u64 s = top_.fetch_add(1 << 14); if (s + (1 << 14) > 0xfffffff0ull) { puts("too many nodes, build with a larger UNIT"); exit(3); } L.at = s; L.end = s + (1 << 14); } mine = L.at; memcpy(nd_(mine), w, 4 * (c + 1)); }
            if (HT[j].compare_exchange_strong(n, mine, std::memory_order_acq_rel)) { L.at += len; L.nodes++; if (k > 1000) full = 1; return mine; }
        }
        if (!memcmp(nd_(n), w, 4 * (c + 1))) return n;
    }
}
static inline u32 flags(u32 n) { return *nd_(n) & (F0 | FA); }
static inline u32 child(u32 n, int j) { const u32* x = nd_(n); const u32 m = *x & 0xffff; if (!(m >> j & 1)) return NONE; return x[1 + __builtin_popcount(m & ((1u << j) - 1))]; }
// ---- answers, 16 bytes each: a hash of 64 bits, 32 more bits of it, the answer (BUSY = somebody works on it)
static struct Memo {
    std::atomic<u64>* t = nullptr; u64 mask = 0; int bits = 0;
    void start(int b) { if (t) munmap((void*)t, (mask + 1) * 16); bits = b; mask = (1ull << b) - 1; t = room<std::atomic<u64>>(2 * (mask + 1)); for (auto& l : LOC) l.used = 0; }
    static u64 second(std::atomic<u64>& x) { u64 v; while (!(v = x.load(std::memory_order_acquire))) __builtin_ia32_pause(); return v; }
    // 0: not there and now reserved for me, 1: answer in r, 2: somebody works on it
    int look(u64 a, u64 c, u32& r, bool claim) {
        for (u64 i = a & mask, k = 0;; i = (i + 1) & mask, k++) {
            u64 v = t[2 * i].load(std::memory_order_acquire); if (!v) { if (!claim) return 0; if (t[2 * i].compare_exchange_strong(v, a, std::memory_order_acq_rel)) { t[2 * i + 1].store(c >> 32 << 32 | BUSY, std::memory_order_release); LOC[TH].used++; if (k > 2000) full = 2; return 0; } }
            if (v == a) { const u64 s = second(t[2 * i + 1]); if (s >> 32 == c >> 32) { r = (u32)s; return r == BUSY ? 2 : 1; } }
        }
    }
    void put(u64 a, u64 c, u32 r) { for (u64 i = a & mask;; i = (i + 1) & mask) if (t[2 * i].load(std::memory_order_acquire) == a && second(t[2 * i + 1]) >> 32 == c >> 32) { t[2 * i + 1].store(c >> 32 << 32 | r, std::memory_order_release); return; } }
    u64 used() { u64 s = 0; for (auto& l : LOC) s += l.used; return s; }
} memo;
struct Pair { u32 a, b, op, r; }; static const int PB = 16; static thread_local Pair* PC = nullptr; static Pair* PCS[512];
static inline Pair& pair_(u32 a, u32 b, u32 op) { if (!PC) { if (!PCS[TH]) PCS[TH] = room<Pair>(1 << PB); PC = PCS[TH]; } return PC[mix((u64)a << 32 | b ^ op << 30) >> (64 - PB)]; }
static u32 unite(u32 a, u32 b) {
    if (a == NONE) return b; if (b == NONE || a == b) return a; if (a == EPS || b == EPS) return EPS; if (a > b) std::swap(a, b);
    { Pair& p = pair_(a, b, 1); if (p.a == a && p.b == b && p.op == 1) return p.r; } u32 ch[16]; for (int j = 0; j < 16; j++) ch[j] = unite(child(a, j), child(b, j)); const u32 r = make(ch, flags(a)); pair_(a, b, 1) = {a, b, 1, r}; return r;
}
// the same with the large table, for whole sets
static u32 both(u32 a, u32 b, bool minus) {
    if (minus) { if (a == NONE || b == NONE) return a; if (a == b || b == EPS) return NONE; if (a == EPS) return a; } else { if (a == NONE) return b; if (b == NONE || a == b) return a; if (a == EPS || b == EPS) return EPS; if (a > b) std::swap(a, b); }
    const u64 x = mix((u64)a << 32 | b) | 1, y = mix(x * 3 + minus) ^ (u64)(a * 7 + minus) << 32; u32 r; if (memo.look(x + 2 * minus, y, r, true) == 1) return r; if (full) return NONE;
    u32 ch[16]; const int s = TH * 5; for (int i = 0; i < 16; i++) { const int j = (i + s) & 15; ch[j] = both(child(a, j), child(b, j), minus); } r = make(ch, flags(a)); memo.put(x + 2 * minus, y, r); return r;
}
// ---- the row: L own end points; EV = name of the own interval that begins, -1 = the oldest own interval ends
static const int ML = 64; static int L, Q = 0, EV[ML + 1], WAIT[ML + 1], AHEAD[ML + 1], AL[ML + 1], TS[ML], TE[ML], OWN = 0; static u32 FUT[ML + 1]; static std::string ROW;
// WAIT[p] = own end points that an interval beginning at p has to pass before it can end, -1 = nothing may begin here; AL = own intervals open at p; AHEAD = own beginnings that an interval open at p can still meet; FUT = names that begin again at p or later
struct It { u32 n; u8 q, fl; u16 S; }; static inline u64 ord(const It& x) { return (u64)x.n << 16 | (u64)x.q << 8 | x.fl; }
static const int LMAX = 1000;
struct LS {
    It a[LMAX]; int n; LS() : n(0) {} void add(u32 nd, int q, int fl, u32 S) { if (n >= LMAX) { puts("list too long"); exit(3); } a[n++] = It{nd, (u8)q, (u8)fl, (u16)S}; }
    void norm() {
        if (n < 2) return; if (n < 24) { for (int i = 1; i < n; i++) { const It x = a[i]; const u64 o = ord(x); int j = i; for (; j > 0 && ord(a[j - 1]) > o; j--) a[j] = a[j - 1]; a[j] = x; } } else std::sort(a, a + n, [](const It& x, const It& y) { return ord(x) < ord(y); });
        int m = 0; for (int i = 1; i < n; i++) if (ord(a[i]) == ord(a[m])) a[m].S |= a[i].S; else a[++m] = a[i]; n = m + 1;
    }
};
// left cut = place p in the row and the open intervals, newest first, 1 = own: number 1 << h | pattern
static u32 T[ML + 1][256], N[ML + 1][256]; static int LE = 99, LN = 99; static bool all_ = false;      // old and new windows for every left cut; least cost of any window, of a new one; the limit is new, all windows count
static inline void roots(LS& l, int p, int h, u32 pat, int left, u32 S, int fl) {
    if (h > W) return; const u32 i = 1u << h | pat; u32 t = T[p][i]; if (t != NONE && leastn(t) <= left) l.add(t, 0, fl, S); t = N[p][i]; if (t != NONE && leastn(t) <= left) l.add(t, 0, all_ ? fl : fl | FNEW, S);
}
static inline u32 moved(u32 m, int at) { const u32 b = (1u << at) - 1; return (m & ~(b * 2 + 1)) | (m & b) << 1 | (m >> at & 1); }
// p = place in the row, h = open intervals, pat = which of them are own (bit 0 = the newest), nd = how many of the others may end now, after 1, 2, ... own end points (3 bits each)
// nm = for each name the number of its colour (4 bits, 15 = not known here), nk = colours that belong to a name
struct Pos { int h, p, ub, left; bool first, edge; int hold, k, xneed; u32 pat; u64 nd, nm; u32 nk; };
static const u64 NONAME = ~0ull;
static inline int nameof(const Pos& q, int n) { return q.nm >> 4 * n & 15; }
static inline void clean(Pos& q) {                            // names that do not begin again are forgotten; which colours have a name matters only as long as a name without colour is still to come
    const u32 f = FUT[q.p]; bool open = false; for (int n = 0; n < 12; n++) if (f >> n & 1) { if (nameof(q, n) == 15) open = true; } else q.nm |= 15ull << 4 * n; if (!open) q.nk = 0;
}
static inline void begins(Pos& q, int at, int name) {         // colour number at begins; name = -1: another interval
    u64 m = 0; for (int n = 0; n < 16; n++) { u64 v = q.nm >> 4 * n & 15; if (v != 15) v = v == (u64)at ? 0 : v < (u64)at ? v + 1 : v; m |= v << 4 * n; } q.nm = m; q.nk = moved(q.nk, at); if (at == q.ub) q.ub++; q.h++;
    if (name >= 0) { q.nm = (q.nm & ~(15ull << 4 * name)); q.nk |= 1; q.pat = q.pat << 1 | 1; } else { q.pat <<= 1; q.nd += 1ull << 3 * WAIT[q.p]; q.left--; }
}
static inline void passed(Pos& q) { q.p++; const u64 c = q.nd & 7; q.nd = (q.nd >> 3) + c; }      // one own end point further
static void keyof(int kind, const Pos& p, const LS& l, u32 C, u32 E, bool nw, u64& a, u64& b) {
    const u64 x = (u64)C | (u64)E << 16 | (u64)p.h << 32 | (u64)p.p << 36 | (u64)p.ub << 43 | (u64)p.left << 47 | (u64)kind << 53 | (u64)nw << 55 | (u64)p.first << 56 | (u64)p.pat << 57, y = p.nd | (u64)p.nk << 48, z = kind ? (u64)p.hold | (u64)p.k << 4 | (u64)p.xneed << 8 | (u64)p.edge << 13 : 0;
    a = mix(x ^ mix(p.nm + 0x9e3779b97f4a7c15ull)) + mix(y ^ mix(z + 77)); b = mix(a ^ p.nm * 0xd1342543de82ef95ull) + mix(x + y * 0x9fb21c651e98df25ull) + z; for (int i = 0; i < l.n; i++) { const u64 v = ord(l.a[i]) << 16 | l.a[i].S; a = mix(a ^ v) + 0x9e3779b97f4a7c15ull; b = mix(b + v * 0xd1342543de82ef95ull) ^ (a >> 13); } a |= 1;
}
struct Out { u32 dl = 0, doo = 0, dn = 0; };
static inline void go(const It& x, int j, bool own, u32 S, int left, LS& o, Out& d) {      // j = letter in the window's own counting: 0 = the oldest open interval ends, r = the r-th closed colour begins; own = an own interval begins
    const int jj = j > x.q + 1 ? x.q + 1 : j; u32 c = x.n; if (own && (c = child(c, MK)) == NONE) return; c = child(c, jj); if (c == NONE) return; if (c == EPS) { if (x.fl & LEAD) d.dl |= S; else d.doo |= S; if (x.fl & FNEW) d.dn |= S; return; } if (leastn(c) > left) return;
    int q = x.q; if (jj == 0) q++; else if (jj <= q) q--; o.add(c, q, x.fl, S);
}
static void settle(const Out& d, u32& C, u32& E, bool& nw, LS& o) {
    if (C & d.dn) nw = true; E = (E | (C & d.dl)) & ~d.doo; C &= ~(d.dl | d.doo); int m = 0; for (int i = 0; i < o.n; i++) { It x = o.a[i]; x.S &= (x.fl & LEAD) ? C : (C | E); if (x.S) o.a[m++] = x; } o.n = m;
}
static bool hopeless(bool open, const Pos& p, const LS& o, u32 C, u32 E, bool nw) {
    u32 al = 0, le = 0, fn = 0; for (int i = 0; i < o.n; i++) { al |= o.a[i].S; if (o.a[i].fl & LEAD) le |= o.a[i].S; if (o.a[i].fl & FNEW) fn = 1; } const u32 miss = C & ~al; if (!E && !le) return true;
    if (!nw && !fn && (!open || p.left + 1 < LN)) return true;      // no window of the last round can be used any more
    if (!miss) return false; if (!open) return true; if (p.left + 1 >= LE) return false; const int need = __builtin_popcount(miss & ~NEWC) + ((miss & NEWC) ? K - p.ub : 0); return need > std::min(p.left + AHEAD[p.p], W - 1 - p.k);
}
struct Kid { int kind, j; Pos q; u32 C, E; bool nw; u64 a, b; LS o; };      // kind 0: the new interval comes later, 1: it is open, 2: it is over; j + 16 = the colour of an own interval
static u32 solve(const Kid& k);
static inline u32 ask(const Kid& k, bool help, bool& wait) { u32 r; const int c = memo.look(k.a, k.b, r, true); wait = false; if (c == 1) return r; if (c == 2 && !help) { wait = true; return NONE; } if (full) return NONE; r = solve(k); if (!full) memo.put(k.a, k.b, r); return r; }
static void finish(Kid* kd, int n, u32* ch) {                 // answers of the n kids; those that other threads work on come last
    bool w; if (THREADS == 1) { for (int i = 0; i < n; i++) ch[kd[i].j] = ask(kd[i], true, w); return; }
    int late[40], m = 0; const int s = n ? (TH * 7 + (int)(LOC[TH].sits & 3)) % n : 0; for (int i = 0; i < n; i++) { const int x = i + s < n ? i + s : i + s - n; const u32 r = ask(kd[x], false, w); if (w) late[m++] = x; else ch[kd[x].j] = r; } for (int i = 0; i < m; i++) ch[kd[late[i]].j] = ask(kd[late[i]], true, w);
}
static inline bool oldest_own(const Pos& p) { return p.h > 0 && (p.pat >> (p.h - 1) & 1); }
static inline void ends(Pos& q) { q.h--; const bool own = q.pat >> q.h & 1; q.pat &= ~(1u << q.h); if (own) passed(q); else { q.nd--; q.left--; } }
// all next letters of the board: f(j, own, at, name)
template <class F> static inline void letters(const Pos& p, bool open, F f) {
    const int cl = p.ub - p.h, hh = p.h + (open ? 1 : 0); const int e = p.p < L ? EV[p.p] : -2;
    if (p.h > 0 && (!open || p.hold > 0)) { if (oldest_own(p)) { if (e == -1) f(0, true, 0, -1); } else if (p.left > 0 && (p.nd & 7)) f(0, false, 0, -1); }
    if (hh >= W) return;
    if (WAIT[p.p] >= 0 && p.left > 0) { u32 no = 0; for (int i = p.p; i < p.p + WAIT[p.p]; i++) if (EV[i] >= 0) { const int c = nameof(p, EV[i]); if (c < 15) no |= 1u << c; } for (int r = 1; r <= cl + (p.ub < K); r++) if (!(no >> (p.h + r - 1) & 1)) f(r, false, p.h + r - 1, -1); }
    if (e >= 0) { const int c = nameof(p, e); if (c < 15) { if (c >= p.h) f(c - p.h + 1, true, c, e); } else for (int r = 1; r <= cl + (p.ub < K); r++) if (!(p.nk >> (p.h + r - 1) & 1)) f(r, true, p.h + r - 1, e); }
}
static inline u32 flag_of(const Pos& p) { return oldest_own(p) ? F0 : 0; }
static u32 join(u32* ch, const Pos& p) { ch[MK] = make(ch + 16, FA); return make(ch, flag_of(p)); }
static u32 solve0(const Kid& me) {
    const Pos& p = me.q; const LS& l = me.o; u32 R = NONE; const int cl = p.ub - p.h; bool w;
    if (p.h < W && WAIT[p.p] >= 0) {                          // the new interval begins here
        Kid k; Pos& q = k.q; q = p; q.hold = p.h; q.k = 0; q.xneed = WAIT[p.p]; q.edge = p.first; LS& o = k.o; Out d; u32 C = 0; for (int i = p.h; i < p.ub; i++) C |= 1u << i; if (p.ub < K) C |= NEWC; u32 E = q.edge ? EDGE : 0; bool nw = all_;
        for (int i = p.p; i < p.p + WAIT[p.p]; i++) if (EV[i] >= 0) { const int c = nameof(p, EV[i]); if (c < 15) C &= ~(1u << c); }      // colours of own intervals that it will meet
        for (int i = 0; i < l.n; i++) { const It& x = l.a[i]; for (int r = 1; r <= std::min(x.q + 1, cl + 1); r++) { u32 S; if (r <= x.q) S = r <= cl ? 1u << (p.h + r - 1) : 0; else { S = 0; for (int y = r; y <= cl; y++) S |= 1u << (p.h + y - 1); if (p.ub < K) S |= NEWC; } if (r == cl + 1 && r <= x.q) S = 0; S &= C; if (S) go(x, r, false, S, p.left + 1, o, d); } }
        settle(d, C, E, nw, o); if (C | E) { roots(o, p.p, p.h + 1, p.pat << 1, p.left + 1, C | E, q.edge ? LEAD : 0); o.norm(); if (!hopeless(true, q, o, C, E, nw)) { k.kind = 1; k.C = C; k.E = E; k.nw = nw; keyof(1, q, o, C, E, nw, k.a, k.b); R = ask(k, true, w); } }
    }
    if (R == EPS) return R;
    Kid* kd = (Kid*)alloca(sizeof(Kid) * (2 * cl + 6)); int n = 0; u32 ch[32] = {0};
    letters(p, false, [&](int r, bool own, int at, int name) {
        Kid& k = kd[n]; Pos& q = k.q; q = p; q.first = false; if (r == 0) ends(q); else { begins(q, at, name); if (own) passed(q); } if (own) clean(q);
        LS& o = k.o; o.n = 0; Out d; for (int i = 0; i < l.n; i++) go(l.a[i], r, own && r, 1, q.left + 2, o, d); if (d.dl | d.doo) return; bool le = false, fn = all_ || q.left + 2 >= LN; for (int i = 0; i < o.n; i++) { if (o.a[i].fl & LEAD) le = true; if (o.a[i].fl & FNEW) fn = true; } if (!le || !fn) return;
        roots(o, q.p, q.h, q.pat, q.left + 2, 1, 0); o.norm(); k.kind = 0; k.j = own && r ? r + 16 : r; k.C = k.E = 0; k.nw = false; keyof(0, q, o, 0, 0, false, k.a, k.b); n++;
    });
    finish(kd, n, ch); return unite(R, join(ch, p));
}
static u32 solve12(const Kid& me) {
    const Pos& p = me.q; const LS& l = me.o; const u32 C = me.C, E = me.E; const bool nw = me.nw, open = me.kind == 1; u32 R = NONE; const int cl = p.ub - p.h; bool w;
    if (open && p.hold == 0 && p.xneed == 0) {                // the new interval ends here
        Kid k; LS& o = k.o; Out d; for (int i = 0; i < l.n; i++) go(l.a[i], 0, false, l.a[i].S, p.left, o, d); u32 C2 = C, E2 = E; bool n2 = nw; settle(d, C2, E2, n2, o);
        if (!C2) R = E2 && n2 ? EPS : NONE; else { o.norm(); k.q = p; if (!hopeless(false, k.q, o, C2, E2, n2)) { k.kind = 2; k.C = C2; k.E = E2; k.nw = n2; keyof(2, k.q, o, C2, E2, n2, k.a, k.b); R = ask(k, true, w); } }
    }
    if (R == EPS) return R;
    Kid* kd = (Kid*)alloca(sizeof(Kid) * (2 * cl + 6)); int n = 0; u32 ch[32] = {0}; const u32 CE = C | E;
    letters(p, open, [&](int r, bool own, int at, int name) {
        Kid& k = kd[n]; Pos& q = k.q; q = p; u32 S1 = CE, S2 = 0, S3 = 0; int x2 = 0, x3 = 0;
        if (r == 0) { ends(q); if (open) q.hold--; }
        else {
            const bool isnew = at == p.ub; const int fresh = K - p.ub; if (at >= p.k) q.k++; const u32 low = (1u << at) - 1, high = ~(low * 2 + 1) & 0xffff;
            if (open) { S1 = CE & high; S2 = CE & low; x2 = r - 1; if (isnew && fresh < 2) S1 &= ~NEWC; if (isnew) S1 &= NEWC; }
            else if (at < p.k) S1 = CE; else { S1 = CE & low; S2 = CE & high; S3 = CE & (1u << at); x2 = r + 1; x3 = p.k - p.h + 1; if (isnew) { S2 = CE & NEWC; S3 = CE & NEWC; if (fresh < 2) S2 = 0; } }
            begins(q, at, name); if (own) passed(q);
        }
        if (own) { clean(q); if (open && q.xneed) q.xneed--; }
        if (open && q.left < q.hold - __builtin_popcount(q.pat >> (q.h - q.hold))) return; LS& o = k.o; o.n = 0; Out d; const bool ope = r != 0, ob = own && r; const int rm = q.left + (open ? 1 : 0);
        auto mv = [&](u32 S) { return ope ? ((S & FIX) | (moved(S & ~FIX, at) & 0x3fff)) : S; };
        for (int i = 0; i < l.n; i++) { const It& x = l.a[i]; u32 s = x.S & S1; if (s) go(x, r, ob, mv(s), rm, o, d); s = x.S & S2; if (s) go(x, x2, ob, mv(s), rm, o, d); s = x.S & S3; if (s) go(x, x3, ob, 1, rm, o, d); }
        u32 C2 = mv(C & (S1 | S2)), E2 = mv(E & (S1 | S2)) | (E & EDGE); if (C & S3) C2 |= 1; if (E & S3) E2 |= 1; bool n2 = nw; settle(d, C2, E2, n2, o); if (!(C2 | E2)) return; const int j = ob ? r + 16 : r; if (!open && !C2) { ch[j] = E2 && n2 ? EPS : NONE; return; }
        if (open) roots(o, q.p, q.h + 1, (q.pat >> q.k) << (q.k + 1) | (q.pat & ((1u << q.k) - 1)), q.left + 1, C2 | E2, q.edge ? LEAD : 0); o.norm(); if (hopeless(open, q, o, C2, E2, n2)) return; k.kind = me.kind; k.j = j; k.C = C2; k.E = E2; k.nw = n2; keyof(k.kind, q, o, C2, E2, n2, k.a, k.b); n++;
    });
    finish(kd, n, ch); return unite(R, join(ch, p));
}
static u32 solve(const Kid& k) { LOC[TH].sits++; return k.kind ? solve12(k) : solve0(k); }
// leaves out the windows that contain a smaller one
static u32 filt(u32 r, int p, int h, u32 pat, const LS& l);
static u32 filter(u32 r, int p, int h, u32 pat, const LS& l) {
    u32 ch[32] = {0}; const int s = TH * 5; const u32 m = child(r, MK); auto one = [&](u32 c, int j, bool own) {
        if (c == NONE) return; LS o; Out d; for (int t = 0; t < l.n; t++) go(l.a[t], j, own, 1, 98, o, d); if (d.dl | d.doo) return; const int to = own ? j + 16 : j; if (c == EPS) { ch[to] = EPS; return; }
        int p2 = p, h2 = h; u32 pt = pat; if (j == 0) { h2--; if (pt >> h2 & 1) p2++; pt &= ~(1u << h2); } else { h2++; pt = pt << 1 | (own ? 1 : 0); if (own) p2++; } roots(o, p2, h2, pt, 98, 1, 0); o.norm(); ch[to] = filt(c, p2, h2, pt, o);
    };
    for (int i = 0; i < 16; i++) { const int j = (i + s) & 15; if (j != MK) one(child(r, j), j, false); if (m != NONE) one(child(m, j), j, true); } ch[MK] = make(ch + 16, FA); return make(ch, flags(r));
}
static u32 filt(u32 r, int p, int h, u32 pat, const LS& l) {
    if (r == NONE || r == EPS) return r; Pos q{h, p, 0, 0, false, false, 0, 0, 0, pat, 0, 0, 0}; u64 x, y; keyof(3, q, l, r & 0xffff, r >> 16, false, x, y); u32 R; if (memo.look(x, y, R, true) == 1) return R; if (full) return NONE; R = filter(r, p, h, pat, l); if (!full) memo.put(x, y, R); return R;
}
static u64 count_(u32 n) {                                    // number of windows of a set, with the large table
    if (n == NONE) return 0; if (n == EPS) return 1; const u64 key = 1ull << 63 | n; u64 i = mix(n) & memo.mask, v; for (u64 k = 0;; i = (i + 1) & memo.mask, k++) { v = memo.t[2 * i].load(); if (!v && memo.t[2 * i].compare_exchange_strong(v, key)) { LOC[TH].used++; if (k > 2000) full = 2; break; } if (v == key) { v = memo.t[2 * i + 1].load(); if (v) return v; break; } }
    if (full) return 0; u64 s = 0; const u32* x = nd_(n); const int c = *x >> 24 & 31, z = TH % c; for (int k = 0; k < c; k++) s += count_(x[1 + (k + z) % c]); memo.t[2 * i + 1].store(s); return s;
}
// copies the nodes of a set into the new space P; old = the space before
static u32* OLD; static u32 copy_(u32 n) {
    if (n == NONE || n == EPS) return n; const u64 key = 1ull << 63 | n; u64 i = mix(n) & memo.mask, v; for (u64 k = 0;; i = (i + 1) & memo.mask, k++) { v = memo.t[2 * i].load(); if (!v && memo.t[2 * i].compare_exchange_strong(v, key)) { LOC[TH].used++; if (k > 2000) full = 2; break; } if (v == key) { v = memo.t[2 * i + 1].load(); if (v) return (u32)v; break; } }
    if (full) return NONE; const u32* x = OLD + (u64)n * UNIT; const u32 m = *x & 0xffff, fl = *x & (F0 | FA); const int c = *x >> 24 & 31, z = TH % c; u32 ch[16] = {0}, id[16]; for (int j = 0, k = 0; j < 16; j++) if (m >> j & 1) id[k++] = j; for (int k = 0; k < c; k++) { const int y = (k + z) % c; ch[id[y]] = copy_(x[1 + y]); } if (full) return NONE; const u32 r = make(ch, fl); memo.t[2 * i + 1].store(r); return r;
}
// ---- text: own intervals with their names, the others with letters from the end of the alphabet backwards? no: colours of others = numbers in the order of appearance, own colours = capital letters
struct Cut { int p, h; u32 pat; std::vector<u64> nd; };
static std::vector<Cut> cuts_;
static std::string text(const Cut& c, const std::vector<int>& w) {      // letters + 16 = colour of an own interval
    std::string s; std::vector<int> col; std::vector<std::string> nm; int u = 0; std::string own; int k = 0; for (int i = 0; i < c.p; i++) if (EV[i] >= 0) k++; const int al = AL[c.p]; k -= al; auto name = [&](int e) { return std::string(1, (char)('A' + e)); }; std::vector<int> es; for (int i = 0; i < L; i++) if (EV[i] >= 0) es.push_back(EV[i]);
    std::vector<std::pair<int, bool>> open; std::vector<int> order; for (int i = c.h - 1; i >= 0; i--) { const bool o = c.pat >> i & 1; nm.push_back(o ? name(es[k++]) : std::string(1, (char)('1' + u++))); open.push_back({(int)nm.size() - 1, o}); order.insert(order.begin(), (int)nm.size() - 1); s += nm.back(); }
    s += "["; int p = c.p; for (int j : w) { if (j == 0) { auto x = open[0]; open.erase(open.begin()); s += x.second ? "/" + nm[x.first] : "." + nm[x.first]; if (x.second) p++; continue; } const bool o = j >= 16; const int r = o ? j - 16 : j; const int hh = open.size(); int id; if (hh + r - 1 < (int)order.size()) { id = order[hh + r - 1]; order.erase(order.begin() + hh + r - 1); } else { nm.push_back(o ? "" : std::string(1, (char)('1' + u++))); id = nm.size() - 1; } if (o) { if (nm[id].empty()) nm[id] = name(EV[p]); else if (nm[id] != name(EV[p])) nm[id] += "=" + name(EV[p]); p++; } order.insert(order.begin(), id); open.push_back({id, o}); s += (o ? " (" : " ") + nm[id]; }
    return s + "] at " + std::to_string(c.p);
}
static void show(u32 n, const Cut& c, int lim, std::vector<int>& w, int& left) { if (n == NONE || left <= 0) return; if (n == EPS) { left--; printf("  %s\n", text(c, w).c_str()); return; } const u32 fl = flags(n); for (int j = 0; j < 16; j++) { const u32 x = child(n, j); if (x == NONE) continue; if (j == MK && !(fl & FA)) { show(x, c, lim, w, left); continue; } const int co = cost(fl, j); if (leastn(x) + co > lim) continue; w.push_back(fl & FA ? j + 16 : j); show(x, c, lim - co, w, left); w.pop_back(); } }
static void read_row(const std::string& s) {
    std::vector<int> q; std::string names; for (char ch : s) if (isalpha(ch)) { const char u = toupper(ch); size_t i = names.find(u); if (i == std::string::npos) { i = names.size(); names += u; } if (isupper(ch)) { EV[L] = u - 'A'; TS[OWN++] = L++; q.push_back(u - 'A'); } else { if (q.empty() || q[0] != u - 'A') { puts("row: the oldest open interval has to end first"); exit(2); } TE[OWN - q.size()] = L; EV[L++] = -1; q.erase(q.begin()); } if (L >= ML - 1) { puts("row too long"); exit(2); } } if (!q.empty()) { puts("row: every own interval has to end"); exit(2); }
    for (int p = 0; p <= L; p++) {
        int st = 0, en = 0; for (int k = 0; k < OWN; k++) { if (TS[k] < p) st++; if (TE[k] < p) en++; } AL[p] = st - en; FUT[p] = 0; for (int i = p; i < L; i++) if (EV[i] >= 0) FUT[p] |= 1u << EV[i];
        int ready = p; bool ok = AL[p] < W; if (st > en) ready = std::max(ready, TE[st - 1] + 1); if (Q) { if (en + Q > OWN) ok = false; else ready = std::max(ready, TS[en + Q - 1] + 1); } const int dl = st < OWN ? TE[st] : L; if (ready > dl) ok = false; WAIT[p] = ok ? ready - p : -1; if (WAIT[p] > 20) { puts("too long a wait"); exit(2); } AHEAD[p] = 0; for (int i = p; i < dl; i++) if (EV[i] >= 0) AHEAD[p]++;
    }
    EV[L] = -1;
}
static void all_cuts() {                                      // every way how other intervals can be open at a place of the row
    for (int p = 0; p <= L; p++) {
        std::vector<int> st; for (int t = 0; t <= p; t++) { if (WAIT[t] < 0) continue; int s = 0; for (int k = 0; k < OWN; k++) if (TS[k] < t) s++; if (p <= (s < OWN ? TE[s] : L)) st.push_back(t); }
        std::vector<std::vector<std::pair<u32, u64>>> found(W + 1); std::vector<int> cur; auto rec = [&](auto& self, size_t i) -> void {
            { bool ok = true; for (int t = 0; t <= p && ok; t++) { int c = AL[t]; for (int x : cur) if (x <= t) c++; if (c > W) ok = false; } if (!ok) return;
              std::vector<std::pair<int, int>> v; for (int x : cur) v.push_back({2 * x, 0}); for (int k = 0; k < OWN; k++) if (TS[k] < p && TE[k] >= p) v.push_back({2 * TS[k] + 1, 1}); std::sort(v.begin(), v.end()); u32 pat = 0; for (auto& x : v) pat = pat << 1 | x.second; u64 nd = 0; for (int x : cur) nd += 1ull << 3 * std::max(0, x + WAIT[x] - p); found[v.size()].push_back({pat, nd}); }
            if ((int)cur.size() + AL[p] >= W) return; for (size_t j = i; j < st.size(); j++) { cur.push_back(st[j]); self(self, j); cur.pop_back(); } }; rec(rec, 0);
        for (int h = 0; h <= W; h++) { auto& f = found[h]; std::sort(f.begin(), f.end()); f.erase(std::unique(f.begin(), f.end()), f.end()); for (size_t i = 0; i < f.size(); i++) { if (!i || f[i].first != f[i - 1].first) cuts_.push_back({p, h, f[i].first, {}}); cuts_.back().nd.push_back(f[i].second); } }
    }
}
int main(int argc, char** argv) {
    if (argc < 5) { puts("onrow W K S ROW [see=Q] [threads=T] [from=S0] [show=c] [save=FILE] [load=FILE] [table=bits] [more=1]"); return 1; }
    W = atoi(argv[1]); K = atoi(argv[2]); SMAX = atoi(argv[3]); ROW = argv[4]; int from = 0, sh = -1, tb = 22, go_on = 0; std::string save, load; for (int i = 5; i < argc; i++) {
        const std::string a = argv[i]; auto v = [&](const char* n, int& x) { if (a.rfind(n, 0) == 0) x = atoi(a.c_str() + strlen(n)); };
        v("see=", Q); v("from=", from); v("show=", sh); v("table=", tb); v("threads=", THREADS); v("more=", go_on); if (a.rfind("save=", 0) == 0) save = a.substr(5); if (a.rfind("load=", 0) == 0) load = a.substr(5);
    }
    read_row(ROW); all_cuts(); { size_t x = 0; for (auto& c : cuts_) x += c.nd.size(); printf("row %s: %d own intervals, %zu left cuts, %zu with all ways\n", ROW.c_str(), OWN, cuts_.size(), x); }
    THREADS = std::clamp(THREADS, 1, 500); P = room<u32>((u64)UNIT << 32); table(tb); int goal = 0; const int lim = SMAX; if (!from) from = lim; const u64 rowh = std::hash<std::string>()(ROW);
    if (!load.empty()) {                                      // go on from a saved set, closed for limit h[3]
        FILE* f = fopen(load.c_str(), "rb"); u64 h[8]; if (!f || fread(h, sizeof h, 1, f) != 1 || h[0] != 0x314b53ull || h[1] != (u64)W || h[2] != (u64)K || h[4] != rowh || h[5] != (u64)Q || h[6] != UNIT) { puts("wrong file"); return 2; }
        if (fread(T, sizeof T, 1, f) != 1 || fread(N, sizeof N, 1, f) != 1 || fread(P, 4 * UNIT, h[7], f) != h[7]) { puts("file too short"); return 2; } fclose(f); top_ = h[7]; from = h[3] + 1; std::vector<u32> st; std::vector<bool> seen(h[7]); for (auto& c : cuts_) { st.push_back(T[c.p][1u << c.h | c.pat]); st.push_back(N[c.p][1u << c.h | c.pat]); } std::vector<u32> all; while (!st.empty()) { const u32 n = st.back(); st.pop_back(); if (n < 2 || seen[n]) continue; seen[n] = true; all.push_back(n); const u32* x = nd_(n); for (u32 k = 1; k <= (*x >> 24 & 31); k++) st.push_back(x[k]); }
        while ((1ull << HBITS) < 3 * all.size()) { munmap((void*)HT, (hmask + 1) * 4); HT = nullptr; table(HBITS + 1); } LOC[0].nodes = all.size(); for (u32 n : all) { u64 j = hash_node(nd_(n), *nd_(n) >> 24 & 31) & hmask; while (HT[j]) j = (j + 1) & hmask; HT[j] = n; } printf("loaded: limit %llu, %zu nodes\n", (unsigned long long)h[3], all.size());
    }
    const int nc = cuts_.size(); auto tt = [&](u32 (&X)[ML + 1][256], int i) -> u32& { return X[cuts_[i].p][1u << cuts_[i].h | cuts_[i].pat]; };
    for (int s = from; s <= lim && !goal; s++) {
        SMAX = s; bool first = true;
        for (int rd = 1;; rd++) {
            all_ = first; LE = LN = 99; for (int i = 0; i < nc; i++) { LE = std::min({LE, leastn(tt(T, i)), leastn(tt(N, i))}); LN = std::min(LN, leastn(tt(N, i))); } if (rd == 1 && LE == 99) LE = 0; if (all_) LN = 0;
            static std::vector<u32> R, U, T2, O, U1; R.assign(nc, NONE); U = T2 = O = U1 = R; for (auto& l : LOC) l.sits = 0;
            std::vector<int> v; for (int i = 0; i < nc; i++) if (cuts_[i].h < W) v.push_back(i); const int n = v.size(); static int bits[5] = {18, 16, 16, 16, 16};      // size of the table for the walk, for unions, for the filter, for counting, for differences
            if (first && (s > from || !load.empty())) for (int& b : bits) b += 2;
            u64 walk = 0;      // situations looked at
            // f on all left cuts by all threads; when a table is full, once more with a larger one
            auto all = [&](int kind, auto f) {
                for (;;) { while ((1ull << HBITS) < 3 * nodes_()) table(HBITS + 1); memo.start(bits[kind]); full = 0; parallel([&](int) { const int s0 = n * TH / THREADS; for (int i = 0; i < n && !full; i++) f(v[(i + s0) % n]); }, THREADS); if (!full) break; if (full == 1) table(HBITS + 1); else bits[kind]++; for (auto& l : LOC) l.sits = 0; }
                const u64 u = memo.used(); if (!kind) for (auto& l : LOC) walk += l.sits; bits[kind] = 16; while ((1ull << bits[kind]) < u + u / 2) bits[kind]++;
            };
            all(0, [&](int i) { const Cut& c = cuts_[i]; u32 sum = NONE; bool w; for (size_t y = 0; y < c.nd.size() && !full; y++) {
                Kid k; Pos& q = k.q; q = Pos{c.h, c.p, c.h, SMAX, true, false, 0, 0, 0, c.pat, c.nd[(y + TH) % c.nd.size()], NONAME, 0}; int st = 0; for (int e = 0; e < OWN; e++) if (TS[e] < c.p) st++; for (int b = 0; b < c.h; b++) if (c.pat >> b & 1) { st--; q.nm = (q.nm & ~(15ull << 4 * EV[TS[st]])) | (u64)b << 4 * EV[TS[st]]; q.nk |= 1u << b; } clean(q);
                roots(k.o, c.p, c.h, c.pat, 98, 1, LEAD); k.o.norm(); k.kind = 0; k.C = k.E = 0; k.nw = false; keyof(0, q, k.o, 0, 0, false, k.a, k.b); const u32 r = ask(k, true, w); if (full) break; sum = unite(sum, r); } if (!full) R[i] = sum; }); const double t1 = now();
            all(1, [&](int i) { const u32 x = both(tt(T, i), tt(N, i), false), y = both(x, R[i], false); if (!full) { U1[i] = x; U[i] = y; } });      // old and new windows together
            for (int i = 0; i < nc; i++) { tt(T, i) = U[i]; tt(N, i) = NONE; } all(2, [&](int i) { LS l; const Cut& c = cuts_[i]; const u32 r = filt(U[i], c.p, c.h, c.pat, l); if (!full) T2[i] = r; });                                                                // without those that contain a smaller one
            all(4, [&](int i) { const u32 x = both(T2[i], U1[i], true), y = both(T2[i], x, true); if (!full) { U[i] = x; O[i] = y; } }); for (int i = 0; i < nc; i++) { tt(N, i) = U[i]; tt(T, i) = O[i]; }
            u64 c = 0, cn = 0; bool any = false; std::vector<u64> c0(nc), c1(nc); all(3, [&](int i) { const u64 x = count_(T2[i]), y = count_(U[i]); if (!full) { c0[i] = x; c1[i] = y; } }); for (int i = 0; i < nc; i++) { if (U[i] != NONE) any = true; c += c0[i]; cn += c1[i]; }
            struct rusage ru; getrusage(RUSAGE_SELF, &ru); printf("limit %d round %d: %llu new, %llu in all, %llu situations, %llu words of nodes, walk until %.1f s, end %.1f s, %.2f GB\n", s, rd, (unsigned long long)cn, (unsigned long long)c, (unsigned long long)walk, (unsigned long long)top_.load(), t1, now(), ru.ru_maxrss / 1048576.0); fflush(stdout); first = false;
            for (int i = 0; i < nc; i++) if (__builtin_popcount(cuts_[i].pat) == cuts_[i].h && leastn(T2[i]) == 0) { if (!goal) { printf("the row alone is won:\n"); std::vector<int> w; int left = 5; show(T2[i], cuts_[i], 0, w, left); } goal = 1; } if (goal && !go_on) break; if (!any) break;
        }
        {   // only the nodes that are still used
            const u64 before = top_; OLD = P; static std::vector<u32> X[2]; X[0].assign(nc, NONE); X[1] = X[0]; int b = 18; while ((1ull << b) < nodes_() / 2) b++; const int hb = HBITS;
            for (;; b++) { P = room<u32>((u64)UNIT << 32); munmap((void*)HT, (hmask + 1) * 4); HT = nullptr; table(std::max(22, std::min(hb, b + 1))); top_ = 2; for (auto& l : LOC) { l.at = l.end = 0; l.nodes = 0; } memo.start(b); full = 0; parallel([&](int) { const int s0 = nc * TH / THREADS; for (int y = 0; y < nc; y++) { const int i = (y + s0) % nc; const u32 x = copy_(tt(T, i)), z = copy_(tt(N, i)); if (!full) { X[0][i] = x; X[1][i] = z; } } }, THREADS); if (!full) break; munmap(P, (u64)UNIT << 34); }
            for (int i = 0; i < nc; i++) { tt(T, i) = X[0][i]; tt(N, i) = X[1][i]; } munmap(OLD, (u64)UNIT << 34); for (auto& p : PCS) if (p) { munmap(p, sizeof(Pair) << PB); p = nullptr; } printf("nodes: %llu words, %llu after cleaning, %.1f s\n", (unsigned long long)before * UNIT, (unsigned long long)top_ * UNIT, now());
            if (!save.empty()) { FILE* f = fopen((save + ".new").c_str(), "wb"); const u64 h[8] = {0x314b53ull, (u64)W, (u64)K, (u64)s, rowh, (u64)Q, UNIT, top_}; bool ok = f && fwrite(h, sizeof h, 1, f) == 1 && fwrite(T, sizeof T, 1, f) == 1 && fwrite(N, sizeof N, 1, f) == 1 && fwrite(P, 4 * UNIT, top_, f) == top_; if (f) ok = !fclose(f) && ok; if (ok) ok = !rename((save + ".new").c_str(), save.c_str()); puts(ok ? "saved" : "NOT saved"); }
        }
        printf("cliques of %d, %d colours, row %s, limit %d: %s\n", W, K, ROW.c_str(), s, goal ? "WON" : "lost"); fflush(stdout);
    }
    if (sh >= 0) for (int i = 0; i < nc; i++) { std::vector<int> w; int left = 400; show(unite(tt(T, i), tt(N, i)), cuts_[i], sh, w, left); }
}
