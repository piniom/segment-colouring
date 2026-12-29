// Window solver for the bounded on-line proper interval colouring game.
// Question: can Builder force C colours with cliques of at most W?
//
// A board is a word: every interval gives a left end and, later, a right end; intervals close in the
// order in which they open. A window is a part of that word between two cuts. Known at the left cut:
// the open intervals, in order, with colours. Builder plays inside the window only, so a win of a
// window is a win of every board that contains it. The program stores the smallest winning windows.
// A window wins when Builder has an insert after which, for every colour the Algorithm can choose,
// the word contains a stored window. Windows are limited in size:
//    size = A * (end points in the window) + B * (intervals that meet the window)
// A=0, B=1 is the board of N intervals (size at most N-1); A=1, B=0 limits the end points only.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <sys/mman.h>
using u64 = uint64_t; using u32 = uint32_t; using u16 = uint16_t; using u8 = uint8_t; using i8 = int8_t; using u128 = unsigned __int128;

static constexpr int MAXW = 10, MAXK = 15, MAXM = 30;
static int W, K, M, THREADS = 1;                              // largest clique, colours of the Algorithm, longest window (end points)
static bool TRIM = true, DELTA = false, NEWS = false, LOG = false;      // DELTA: only what a new window takes part in; NEWS: keep a list of new windows; LOG: keep all windows in order of discovery
static std::atomic<u32> clock_{0};
static bool ONEFIT = false;                                   // the filter answers for the full size only (goal-directed search)
static int MULT = 99, MINCOL = 0, FROMSIZE = 0;                // optional: store only windows in which no colour occurs more than MULT times, with at least MINCOL colours (from size FROMSIZE on)
static int SA = 1, SB = 0, SMAX, CTX, WO, WC, NCAP = 99;      // size: weights of an open interval at the left cut, a left end, a right end; NCAP: most intervals in a window

template <class F> static void parallel(u64 n, u64 step, F f) {
    std::atomic<u64> next{0}; std::vector<std::thread> pool;
    for (int t = 0; t < THREADS; t++) pool.emplace_back([&, t] { for (u64 a; (a = next.fetch_add(step)) < n;) f(t, a, std::min(n, a + step)); });
    for (auto& t : pool) t.join();
}
static void* big_alloc(u64 bytes) {
    void* q = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (q == MAP_FAILED) { fprintf(stderr, "out of memory (%.1f GiB)\n", bytes / 1073741824.0); exit(3); }
    madvise(q, bytes, MADV_HUGEPAGE); return q;
}

// ---- numbers of windows ---------------------------------------------------------------------
// Letters: 0 = right end of the oldest open interval; then left ends: the closed colours in order of
// their names, then a new colour. A window is numbered by its first completion to M letters.
struct Off { u64 close, one; };
static u64 cnt_[MAXW + 2][MAXK + 2][MAXM + 2]; static Off off_[MAXW + 2][MAXK + 2][MAXM + 2]; static u64 root_[MAXW + 2];
static void build_tables() {
    for (int h = 0; h <= W; h++) for (int u = 0; u <= K; u++) cnt_[h][u][0] = 1;
    for (int r = 1; r <= M; r++) for (int h = 0; h <= W; h++) for (int u = h; u <= K; u++) {
        u64 c = h ? cnt_[h - 1][u][r - 1] : 0, o = h < W ? cnt_[h + 1][u][r - 1] : 0; off_[h][u][r] = {c, o};
        cnt_[h][u][r] = c + (h < W ? (u - h) * o + (u < K ? cnt_[h + 1][u + 1][r - 1] : 0) : 0);
    }
    u64 at = 0; for (int h = 0; h < W; h++) { root_[h] = at; at += cnt_[h][h][M]; } root_[W] = at;
    if (at >> 58) { fprintf(stderr, "numbers too large\n"); exit(2); }
}
static inline int nib(u64 w, int i) { return w >> (4 * i) & 15; }
static inline u64 mix(u64 k) { k *= 0x9E3779B97F4A7C15ull; k ^= k >> 32; k *= 0xD6E8FEB86659FD93ull; return k ^ k >> 29; }
struct Cur {                                                  // a window that grows to the right
    u64 v, name, inv; u16 open, named; u8 h, u, len, fit;     // number; colour->name; name->colour; open names; named colours; how many open, used, letters, largest size of use
    u64 key() const { return v << 5 | len; }
    void root(const u8* col, int n, int fit_) { v = root_[n]; name = inv = ~0ull; named = 0; for (int i = 0; i < n; i++) { name ^= (u64)(15 ^ i) << (4 * col[i]); inv ^= (u64)(15 ^ col[i]) << (4 * i); named |= 1u << col[i]; } open = (1u << n) - 1; h = u = n; len = 0; fit = fit_; }
    int index(int z) const { int nm = nib(name, z); return nm == 15 ? 1 + u - h : 1 + __builtin_popcount(~open & ((1u << nm) - 1)); }     // letter number of a left end with colour z
    void push(int z, int j) {
        const Off& o = off_[h][u][M - len]; int nm = nib(name, z); if (nm == 15) { nm = u++; name ^= (u64)(15 ^ nm) << (4 * z); inv ^= (u64)(15 ^ z) << (4 * nm); named |= 1u << z; }
        v += o.close + (u64)(j - 1) * o.one; open |= 1u << nm; h++; len++;
    }
    void pop(int c) { open &= ~(1u << nib(name, c)); h--; len++; }
    void rename(int a, int b) { int nm = nib(name, a); name |= (u64)15 << (4 * a); name ^= (u64)(15 ^ nm) << (4 * b); inv ^= (u64)(a ^ b) << (4 * nm); named = (named & ~(1u << a)) | 1u << b; }
};
struct Word { int o = 0, m = 0; i8 a[MAXM + 4]; };            // o open intervals with colours 0..o-1; letters: -1 = right end, else colour of a left end
static void unrank(u64 key, Word& w) {
    w.m = key & 31; u64 v = key >> 5; int o = 0; while (root_[o + 1] <= v) o++; v -= root_[o]; w.o = o; int h = o, u = o; u32 open = (1u << o) - 1; u8 q[MAXM + MAXW]; int cl = 0, n = o; for (int i = 0; i < o; i++) q[i] = i;
    for (int i = 0; i < w.m; i++) {
        const Off& f = off_[h][u][M - i];
        if (v < f.close) { w.a[i] = -1; open &= ~(1u << q[cl++]); h--; continue; }
        v -= f.close; int j = f.one ? (int)std::min<u64>(v / f.one, u - h) : 0, c; v -= j * f.one;
        if (j < u - h) { int z = j; for (c = 0;; c++) if (!(open >> c & 1) && z-- == 0) break; } else c = u++;
        w.a[i] = c; open |= 1u << c; q[n++] = c; h++;
    }
}
static u64 rank_word(const Word& w) {                         // colours may have any names
    Cur c; u8 q[MAXM + MAXW]; int cl = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i; c.root(q, n, 0);
    for (int i = 0; i < w.m; i++) if (w.a[i] < 0) c.pop(q[cl++]); else { c.push(w.a[i], c.index(w.a[i])); q[n++] = w.a[i]; }
    return c.key();
}
static Word mirror(const Word& w) {
    u8 q[MAXM + MAXW]; int cl = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i; i8 end[MAXM]; for (int i = 0; i < w.m; i++) if (w.a[i] < 0) end[i] = q[cl++]; else { q[n++] = w.a[i]; end[i] = -1; }
    int nm[16], u = 0; std::fill(nm, nm + 16, -1); Word r; r.o = n - cl; r.m = w.m; for (int i = n - 1; i >= cl; i--) nm[q[i]] = u++;
    for (int i = w.m - 1, j = 0; i >= 0; i--, j++) { if (end[i] < 0) r.a[j] = -1; else { if (nm[(int)end[i]] < 0) nm[(int)end[i]] = u++; r.a[j] = nm[(int)end[i]]; } }
    return r;
}
static std::string text(const Word& w) { std::string s; u8 q[MAXM + MAXW]; int cl = 0, n = w.o; for (int i = 0; i < n; i++) { q[i] = i; s += (char)('A' + i); } s += '['; for (int i = 0; i < w.m; i++) if (w.a[i] < 0) s += (char)('a' + q[cl++]); else { q[n++] = w.a[i]; s += (char)('A' + w.a[i]); } s += ']'; for (; cl < n; cl++) s += (char)('a' + q[cl]); return s; }
static int size_of(const Word& w) { int s = CTX * w.o; for (int i = 0; i < w.m; i++) s += w.a[i] < 0 ? WC : WO; return s; }

// ---- the stored windows -----------------------------------------------------------------------
// A hash set of numbers, and a filter that tells which letters can follow a beginning such that a
// stored window of size at most fit comes out. All letters of one question lie in one 64-bit word.
struct Store {
    std::atomic<int> least{99};                                // smallest size of a window in it
    u64* t = nullptr; u64 lines = 0; std::atomic<u64> count{0}; std::atomic<u64>* f = nullptr; u64 words = 0; std::atomic<u64> marks{0};
    void drop() { if (t) munmap(t, lines * 64 + 64); if (f) munmap(f, words * 8 + 64); t = nullptr; f = nullptr; least = 99; }
    void lower(int s) { int l = least.load(); while (s < l && !least.compare_exchange_weak(l, s)) {} }
    void reset(u64 slots, u64 w) { drop(); lines = slots / 8; t = (u64*)big_alloc(lines * 64 + 64); words = w; f = (std::atomic<u64>*)big_alloc(w * 8 + 64); count = 0; marks = 0; }
    u64* line(u64 k) const { return t + ((u64)((u128)mix(k) * lines >> 64)) * 8; }
    bool has(u64 k) const { for (u64* p = line(k);;) { for (int i = 0; i < 8; i++) { u64 x = __atomic_load_n(p + i, __ATOMIC_RELAXED); if (x == k) return true; if (!x) return false; } p += 8; if (p == t + lines * 8) p = t; } }
    bool insert(u64 k) { for (u64* p = line(k);;) { for (int i = 0; i < 8; i++) { u64 x = __atomic_load_n(p + i, __ATOMIC_RELAXED); if (!x && __atomic_compare_exchange_n(p + i, &x, k, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) { count.fetch_add(1, std::memory_order_relaxed); return true; } if (x == k) return false; } p += 8; if (p == t + lines * 8) p = t; } }
    struct Ask { u64 at; u8 b, d1, d2; };
    Ask ask(u64 key, int fit) const { u64 h = mix(key ^ (u64)(fit + 1) << 58) * 0x9E3779B97F4A7C15ull; h ^= h >> 31; return {(u64)((u128)h * words >> 64), (u8)(h & 63), (u8)(1 + (h >> 6 & 31)), (u8)(33 + (h >> 11 & 15) + (h >> 15 & 15))}; }
    void fetch(const Ask& q) const { __builtin_prefetch(&f[q.at]); }
    static u64 rotr(u64 x, int r) { r &= 63; return r ? x >> r | x << (64 - r) : x; }
    u32 read(const Ask& q) const { u64 w = f[q.at].load(std::memory_order_relaxed); return (u32)rotr(w & rotr(w, q.d1) & rotr(w, q.d2), q.b); }   // low half: letters that lead on, high half: letters that complete a window
    void mark(u64 key, int fit, int bit) { Ask q = ask(key, fit); u64 z = rotr(1ull << bit, 64 - q.b), m = z | rotr(z, 64 - q.d1) | rotr(z, 64 - q.d2); if ((f[q.at].load(std::memory_order_relaxed) & m) != m) { f[q.at].fetch_or(m, std::memory_order_relaxed); marks.fetch_add(1, std::memory_order_relaxed); } }
    void add_marks(const Word& w) {
        int size = size_of(w);
        for (int fit = ONEFIT ? SMAX : size; fit <= SMAX; fit++) { Cur c; u8 q[MAXM + MAXW]; int cl = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i; c.root(q, n, fit);
            for (int i = 0; i < w.m; i++) { int j = w.a[i] < 0 ? 0 : c.index(w.a[i]); mark(c.key(), fit, i == w.m - 1 ? 16 + j : j); if (w.a[i] < 0) c.pop(q[cl++]); else { c.push(w.a[i], j); q[n++] = w.a[i]; } } }
    }
};
static Store S_, N_;                                          // all windows; the windows that came since the last pass over all windows
static std::atomic<bool> won_{false}, pause_{false}; static u64 room_ = 0;   // pause_: the table is nearly full, clean up first

// ---- work waiting to be done, small windows first -----------------------------------------------
struct Queue { std::mutex mu; std::vector<std::vector<u64>> chunks; std::atomic<u64> n{0}, keys{0}; };
static constexpr u64 FULL = 1ull << 63;                        // in a pass over new windows: this one was found just now, try all
static constexpr int NQ = 2048; static int level_of(int size, int m) { return size * 32 + m; }
static Queue queue_[NQ]; static std::atomic<long long> waiting_{0};

struct Stats { u64 worked = 0, stale = 0, pairs = 0, classes = 0, nodes = 0, steps = 0, looks = 0, emitted = 0, found = 0, trimmed = 0; void add(const Stats& o) { u64* a = &worked; const u64* b = &o.worked; for (int i = 0; i < 10; i++) a[i] += b[i]; } };

struct Live { Cur c; u32 mask; };                             // window that can still become a stored one, letters that can follow
struct Worker {
    Stats st; std::vector<u64> buf[NQ]; const Store* T = &S_; std::vector<u64> news; std::vector<u64> diary; FILE* book = nullptr;      // T: the store that is asked; news: windows found since the last pass began
    struct Cls { u8 id; bool fresh; int n; Live l[MAXM + 4]; };
    struct Level { int nb, nc; Live bare[MAXM + 4]; Cls cls[MAXK + 2]; }; std::vector<Level> level = std::vector<Level>(MAXM + 6);
    // the word with the insert: intervals in order of opening
    u8 col[MAXM + MAXW + 4]; Word w;                          // w: the word without the insert
    u32 read(const Cur& c) const { return T->read(T->ask(c.key(), c.fit)); }
    // letters (bit 15 = right end, bit c = left end of colour c) that keep l alive
    static u32 letters(const Live& l) {
        u32 a = (l.mask | l.mask >> 16) & 0xFFFF, y = (a & 1) << 15; const Cur& c = l.c; if (!(a >> 1)) return y; int j = 1; for (u32 q = ~c.open & ((1u << c.u) - 1); q; q &= q - 1, j++) if (a >> j & 1) y |= 1u << nib(c.inv, __builtin_ctz(q));
        if (a >> j & 1) y |= ((1u << K) - 1) & ~c.named; return y;
    }
    static u64 child_key(const Cur& c, int j) { if (!j) return c.v << 5 | (c.len + 1); const Off& o = off_[c.h][c.u][M - c.len]; return (c.v + o.close + (u64)(j - 1) * o.one) << 5 | (c.len + 1); }
    // moves all windows one letter on: z = colour of a left end or -1 with cc = colour that closes. True: one of them is complete.
    bool advance(Live* l, int& n, int z, int cc, Live* to) {
        int o = 0; Store::Ask q[MAXM + 4];
        for (int i = 0; i < n; i++) {
            const Cur& c = l[i].c; int j = z < 0 ? 0 : c.index(z); st.steps++;
            if (l[i].mask >> (16 + j) & 1) { st.looks++; if (T->has(child_key(c, j))) return true; }
            if (!(l[i].mask >> j & 1)) continue;
            Live& t = to[o]; if (&t != &l[i]) t.c = c; if (z < 0) t.c.pop(cc); else t.c.push(z, j); q[o] = T->ask(t.c.key(), t.c.fit); T->fetch(q[o]); o++;
        }
        n = o; o = 0; for (int i = 0; i < n; i++) { u32 m = T->read(q[i]); if (!m) continue; if (o != i) to[o].c = to[i].c; to[o++].mask = m; } n = o; return false;
    }
    bool start(Live& l, const u8* c, int n, int fit) { if (fit < T->least.load(std::memory_order_relaxed)) return false; l.c.root(c, n, std::min(fit, SMAX)); l.mask = read(l.c); return l.mask; }

    // ---- one stored window E as the leftmost window that is used
    Word E; int cl_[MAXM + 2], nn_[MAXM + 2], sz_[MAXM + 2], op_[MAXM + MAXW], cp_[MAXM + MAXW]; Live pre[MAXM + 2][MAXM + 2]; int reach[MAXM + 2], from_[MAXM + 4]; u32 occ_[MAXK + 2]; u8 ecol[MAXM + MAXW + 4]; int en;
    bool prepare(u64 key) { layout(key); return scan(); }     // false: E contains a smaller stored window
    void layout(u64 key) {
        unrank(key, E); std::fill(occ_, occ_ + K, 0u); for (int e = 0; e < E.m; e++) if (E.a[e] >= 0) occ_[(int)E.a[e]] |= 1u << e; int cl = 0, n = E.o, s = CTX * E.o; for (int i = 0; i < n; i++) { ecol[i] = i; op_[i] = -1; }
        for (int p = 0;; p++) { cl_[p] = cl; nn_[p] = n; sz_[p] = s; if (p == E.m) break; if (E.a[p] < 0) { cp_[cl++] = p; s += WC; } else { op_[n] = p; ecol[n++] = E.a[p]; s += WO; } } for (int i = cl; i < n; i++) cp_[i] = -1; en = n;
    }
    bool scan() {
        int live[MAXM + 2], k = 0; Store::Ask ask[MAXM + 2];
        for (int e = 0; e < E.m; e++) {
            { int h = nn_[e] - cl_[e]; reach[e] = -1; if (h < W && start(pre[e][e], ecol + cl_[e], h, SMAX + WO + WC - sz_[e] + CTX * h)) { reach[e] = e; live[k++] = e; } }
            const int z = E.a[e]; int o = 0;
            for (int i = 0; i < k; i++) {
                const int b = live[i]; Live& l = pre[b][e]; const int j = z < 0 ? 0 : l.c.index(z); st.steps++;
                if (l.mask >> (16 + j) & 1 && !(b == 0 && e == E.m - 1)) { st.looks++; if (S_.has(child_key(l.c, j))) return false; }
                if ((e == E.m - 1 && b == 0) || !(l.mask >> j & 1)) continue;
                Live& t = pre[b][e + 1]; t.c = l.c; if (z < 0) t.c.pop(ecol[cl_[e]]); else t.c.push(z, j); ask[o] = S_.ask(t.c.key(), t.c.fit); S_.fetch(ask[o]); live[o++] = b;
            }
            k = o; o = 0; for (int i = 0; i < k; i++) { const int b = live[i]; if (!(pre[b][e + 1].mask = S_.read(ask[i]))) continue; reach[b] = e + 1; live[o++] = b; } k = o;
        }
        { const int h = nn_[E.m] - cl_[E.m]; reach[E.m] = h < W && start(pre[E.m][E.m], ecol + cl_[E.m], h, SMAX + WO + WC - sz_[E.m] + CTX * h) ? E.m : -1; } return true;
    }
    // the same beginnings in the store of new windows
    Live pre2[MAXM + 2][MAXM + 2]; int reach2[MAXM + 2];
    void prepare_new() {
        T = &N_; for (int s = 0; s <= E.m; s++) { reach2[s] = -1; const int h = nn_[s] - cl_[s]; if (h >= W || !start(pre2[s][s], ecol + cl_[s], h, SMAX + WO + WC - sz_[s] + CTX * h)) continue; reach2[s] = s;
            for (int e = s; e < E.m && !(s == 0 && e == E.m - 1); e++) { const Live& l = pre2[s][e]; const int z = E.a[e], j = z < 0 ? 0 : l.c.index(z); st.steps++; if (!(l.mask >> j & 1)) break; Live& t = pre2[s][e + 1]; t.c = l.c; if (z < 0) t.c.pop(ecol[cl_[e]]); else t.c.push(z, j); if (!(t.mask = read(t.c))) break; reach2[s] = e + 1; } }
        T = &S_;
    }
    // beginnings of stored windows at the right end of E when insert x has colour id; true: a stored window is complete inside E
    bool walk(int x, int id, const Live (*pre)[MAXM + 2], const int* reach, Live* L, int& n) {
        const int m = E.m, p = op_[x], q = cp_[x] >= 0 ? cp_[x] : m, c0 = ecol[x]; const bool before = p < 0; n = 0; u8 join[MAXM + 4]; int nj = 0, first = m;
        auto next = [&](int c, int after) { u32 z = c < K ? occ_[c] >> (after + 1) : 0; return z ? after + 1 + __builtin_ctz(z) : m; };      // windows of E stay the same under another colour of the insert until this or the old colour occurs again
        const int later = std::min(next(c0, p), next(id, p));
        if (!before) for (int s = 0; s <= p; s++) if (reach[s] >= p) { const u16 nm = pre[s][p].c.named; int e = (nm >> c0 & 1) || (nm >> id & 1) ? p : later; if (reach[s] < e) continue; join[nj] = e; from_[nj++] = s; first = std::min(first, e); }
        for (int s = p + 1; s <= q; s++) if (reach[s] >= later) { join[nj] = later; from_[nj++] = s; first = std::min(first, later); }
        if (before && start(L[0], ecol, E.o - 1, SMAX + WO + WC - (sz_[0] - CTX) + CTX * (E.o - 1))) { n = 1; if (advance(L, n, id, 0, L)) return true; if (n) first = 0; }
        for (int e = first; e <= m; e++) {
            for (int i = 0; i < nj; i++) if (join[i] == e) { L[n] = pre[from_[i]][e]; if (e > p) L[n].c.rename(c0, id); n++; }
            if (e == m) break; int z = E.a[e]; if (advance(L, n, e == p ? id : z, z < 0 ? (e == q ? id : ecol[cl_[e]]) : 0, L)) return true;
        }
        return false;
    }
    // can a new window take part when x is the insert?
    bool hope(int x) {
        const int m = E.m, p = op_[x], q = cp_[x] >= 0 ? cp_[x] : m; const bool closed = cp_[x] >= 0;
        if (!closed && SMAX + WO + WC - sz_[m] + CTX * (en - cl_[m]) >= N_.least.load(std::memory_order_relaxed)) return true;
        const int own = ecol[x], upto = closed ? nn_[q] : en, from = p < 0 ? 0 : cl_[p]; const u32 all = (1u << K) - 1; u32 used = 0, blocked = 0; for (int i = 0; i < en; i++) if (i != x) { used |= 1u << ecol[i]; if (i >= from && i < upto) blocked |= 1u << ecol[i]; }
        Live L[MAXM + 4]; int n; T = &N_; bool yes = used != all && (used >> own & 1) && (walk(x, K, pre2, reach2, L, n) || n);
        for (u32 c = used & ~blocked & ~(1u << own); c && !yes; c &= c - 1) yes = walk(x, __builtin_ctz(c), pre2, reach2, L, n) || n;
        T = &S_; return yes;
    }
    struct State { int cl, n, x; bool open; u32 used; int size, len; };      // closed, intervals, the insert, is it open, colours of the others, size and letters of w
    void process(u64 key) {
        const bool part = DELTA && !(key & FULL); layout(key & ~FULL); const int x0 = E.o ? E.o - 1 : 0; u32 yes = ~0u;                       // the interval E.o - 1 as the insert: it opens just before E
        if (part) { prepare_new(); yes = 0; for (int x = x0; x < en; x++) if (hope(x)) yes |= 1u << (x - x0); if (!yes) { st.worked++; return; } }
        if (!scan()) { st.stale++; return; } st.worked++;
        for (int x = E.o; x < en; x++) if (yes >> (x - x0) & 1) attempt(x);
        if (E.o && (yes & 1)) attempt(E.o - 1);
    }
    void attempt(int x) {
        st.pairs++; const int m = E.m, p = op_[x], q = cp_[x] >= 0 ? cp_[x] : m; const bool closed = cp_[x] >= 0, before = p < 0;   // before: opens at the left cut of E
        int own = ecol[x]; u32 used = 0, blocked = 0, all = (1u << K) - 1; int upto = closed ? nn_[q] : en, from = before ? 0 : cl_[p];
        for (int i = 0; i < en; i++) if (i != x) { used |= 1u << ecol[i]; if (i >= from && i < upto) blocked |= 1u << ecol[i]; }
        // sizes of the parts of w before a cut: E without the insert
        const int base = before ? -CTX : 0; Level& lv = level[0]; memcpy(col, ecol, en); u8 ctx[MAXW + 2];
        auto wsize = [&](int s) { return sz_[s] + base - (!before && s > p ? WO : 0) - (closed && s > q ? WC : 0); };
        // ---- the other colours of the insert
        lv.nc = 0; int hopeless = 0, freec = __builtin_popcount(all & ~used); const int rb = upto - x - 1, wm = wsize(m);
        const int rest = closed ? 0 : std::min(W - 1 - rb, (SMAX - wm) / std::max(1, WO));
        auto one = [&](int id, bool fresh) -> bool {          // false: this insert cannot win
            st.classes++; Cls& c = lv.cls[lv.nc]; c.id = id; c.fresh = fresh; int n; if (walk(x, id, pre, reach, c.l, n)) return true;
            c.n = n; lv.nc++;
            if (!n) { if (closed) return false; hopeless += fresh ? freec : 1; if (hopeless > rest && wm - CTX * (en - cl_[m]) - WC > SMAX - S_.least.load(std::memory_order_relaxed)) return false; }
            return true;
        };
        if (used != all && (used >> own & 1) && !one(K, true)) return;
        for (u32 c = used & ~blocked & ~(1u << own); c; c &= c - 1) if (!one(__builtin_ctz(c), false)) return;
        // ---- the board without the insert: does it win already?
        lv.nb = 0; int nb = 0; Live* B = lv.bare;
        if (before) { if (start(B[0], ecol, E.o - 1, SMAX - wsize(0) + CTX * (E.o - 1))) nb = 1; } else for (int s = 0; s <= p; s++) if (reach[s] >= p) B[nb++] = pre[s][p];
        for (int e = p + 1; e < m; e++) {
            if (e > p + 1 && e < q) { int h = 0; for (int i = cl_[e]; i < nn_[e]; i++) if (i != x) ctx[h++] = ecol[i]; if (h < W && start(B[nb], ctx, h, SMAX - wsize(e) + CTX * h)) nb++; }
            if (closed && e == q) continue;
            int z = E.a[e]; if (advance(B, nb, z, z < 0 ? ecol[cl_[e]] : 0, B)) return;
        }
        if (!closed && m > p + 1) { int h = 0; for (int i = cl_[m]; i < nn_[m]; i++) if (i != x) ctx[h++] = ecol[i]; if (h < W && start(B[nb], ctx, h, SMAX - wsize(m) + CTX * h)) nb++; }
        lv.nb = nb;
        // the word so far, without the insert
        w.o = before ? E.o - 1 : E.o; w.m = 0; for (int e = 0; e < m; e++) if (e != p && !(closed && e == q)) w.a[w.m++] = E.a[e];
        gl_ = before ? 0 : p; gr_ = closed ? q - (before ? 0 : 1) : -1;
        if (!lv.nc && closed) { emit(); return; }
        State s{cl_[m], en, x, !closed, used, wm, w.m}; expand(s, 0);
    }
    // ---- one more letter to the right
    void expand(const State& s, int d) {
        st.nodes++; Level& lv = level[d]; const int h = s.n - s.cl; const u32 all = (1u << K) - 1; u32 want[MAXK + 2];
        for (int i = 0; i < lv.nc; i++) { u32 y = 0; for (int k = 0; k < lv.cls[i].n; k++) y |= letters(lv.cls[i].l[k]); want[i] = y; }
        const int freec = __builtin_popcount(all & ~s.used), g = freec ? __builtin_ctz(all & ~s.used) : -1, rb = s.n - s.x - 1; const int least = S_.least.load(std::memory_order_relaxed);
        if (h) {
            bool cx = s.open && s.cl == s.x; int size = s.size + (cx ? 0 : WC);
            if (size <= SMAX) {
                bool xo = s.open && !cx, anew = xo && SMAX + WC - size + CTX * (h - 1) >= least; int bad = 0; for (int i = 0; i < lv.nc; i++) if (!(want[i] >> 15 & 1)) bad += lv.cls[i].fresh ? freec : 1;
                if (!bad || anew || (xo && bad <= std::min(W - 1 - rb, (SMAX - size) / WO))) child(s, d, -1, cx, false);
            }
        }
        if (h < W && s.size + WO <= SMAX && s.n - 1 < NCAP) {
            u32 busy = 0; for (int i = s.cl; i < s.n; i++) if (i != s.x) busy |= 1u << col[i];
            u32 cand = s.used & ~busy; if (g >= 0) cand |= 1u << g; const int size = s.size + WO; const bool anew = s.open && h + 1 < W && SMAX + WC - size + CTX * (h + 1) >= least; const int rest = s.open ? std::min(W - 2 - rb, (SMAX - size) / WO) : 0;
            for (; cand; cand &= cand - 1) {
                int z = __builtin_ctz(cand); bool nw = z == g; int bad = 0;
                if (!anew) for (int i = 0; i < lv.nc && bad <= rest; i++) { const Cls& c = lv.cls[i];
                    if (!c.fresh) bad += !(s.open && z == c.id) && !(want[i] >> z & 1);
                    else if (!nw) bad += want[i] >> z & 1 ? 0 : freec;
                    else bad += (!s.open && !(want[i] >> K & 1) ? 99 : 0) + (freec > 1 && !(want[i] >> z & 1) ? freec - 1 : 0); }
                if (bad <= rest || anew) child(s, d, z, false, nw);
            }
        }
    }
    void child(const State& s, int d, int z, bool cx, bool nw) {
        Level& a = level[d]; Level& b = level[d + 1]; const int cc = z < 0 ? col[s.cl] : 0;
        State t = s; if (z < 0) { t.cl++; if (cx) { t.open = false; gr_ = s.len; } else { t.size += WC; t.len++; } } else { col[t.n++] = z; t.used |= 1u << z; t.size += WO; t.len++; }
        if (cx) { b.nb = a.nb; memcpy(b.bare, a.bare, a.nb * sizeof(Live)); } else { b.nb = a.nb; if (advance(a.bare, b.nb, z, cc, b.bare)) return; w.a[s.len] = z; }
        w.m = t.len; const int h = t.n - t.cl; u8 ctx[MAXW + 2]; b.nc = 0; const u32 all = (1u << K) - 1; const int freec = __builtin_popcount(all & ~s.used);
        const bool anew = t.open && h < W; Live extra; bool has_extra = false;
        if (anew) { int k = 0; for (int i = t.cl; i < t.n; i++) if (i != t.x) ctx[k++] = col[i]; if (start(b.bare[b.nb], ctx, k, SMAX - t.size + CTX * k)) b.nb++; for (int i = 0; i < h; i++) ctx[i] = col[t.cl + i]; ctx[t.x - t.cl] = K; has_extra = start(extra, ctx, h, SMAX + WC - t.size + CTX * h); }
        int hopeless = 0; const int fr2 = __builtin_popcount(all & ~t.used), rest = t.open ? std::min(W - 1 - (t.n - t.x - 1), (SMAX - t.size) / WO) : 0;
        for (int i = 0; i < a.nc; i++) {
            Cls& c = a.cls[i];
            if (!c.fresh && s.open && z == c.id) continue;    // the new interval blocks this colour
            for (int part = 0; part < (c.fresh && nw ? 2 : 1); part++) {
                Cls& e = b.cls[b.nc]; e.id = c.id; e.fresh = c.fresh; e.n = c.n; bool done;
                if (c.fresh && nw) {
                    if (part == 0) { if (s.open) continue; done = advance(c.l, e.n, K, 0, e.l); e.id = z; e.fresh = false; if (!done) for (int k = 0; k < e.n; k++) e.l[k].c.rename(K, z); }      // the insert has the new colour too
                    else { if (freec < 2) continue; done = advance(c.l, e.n, z, 0, e.l); }
                } else done = advance(c.l, e.n, z, cx ? c.id : cc, e.l);
                if (done) continue;
                if (has_extra) { e.l[e.n] = extra; if (e.id != K) e.l[e.n].c.rename(K, e.id); e.n++; }
                if (!e.n) { if (!t.open) return; hopeless += e.fresh ? fr2 : 1; if (hopeless > rest && SMAX + WC - t.size + CTX * h - (WC ? WC : 0) < S_.least.load(std::memory_order_relaxed)) return; }
                b.nc++;
            }
        }
        if (!b.nc && !t.open) { emit(); return; }
        expand(t, d + 1);
    }
    // w wins by the insert with its left end at cut gl and its right end at cut gr. Moves the left cut to the right as far as that insert allows.
    int trim(int gl, int gr) {
        int start_ = gl; u8 q[MAXM + MAXW + 4]; int cl[MAXM + 4], nn[MAXM + 4], c0 = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i; u32 used = (1u << n) - 1, blk = 0; int x = -1;
        // the word with the insert; colour of the insert is filled in later
        i8 a[MAXM + 6]; u8 c[MAXM + MAXW + 6]; for (int i = 0; i < n; i++) c[i] = i; int m = 0;
        for (int e = 0;; e++) {
            if (e == gl) { cl[m] = c0; nn[m] = n; for (int i = c0; i < n; i++) blk |= 1u << c[i]; x = n; c[n++] = 15; a[m++] = 14; }
            if (e == gr) { cl[m] = c0; nn[m] = n; c0++; a[m++] = -1; }
            cl[m] = c0; nn[m] = n; if (e == w.m) break;
            if (w.a[e] < 0) c0++; else { c[n++] = w.a[e]; used |= 1u << w.a[e]; if (x >= 0 && c0 <= x) blk |= 1u << w.a[e]; } a[m++] = w.a[e];
        }
        const u32 all = (1u << K) - 1; u32 ids = used & ~blk; if (used != all) ids |= 1u << K; u8 ctx[MAXW + 2];
        for (; ids && start_ > 0; ids &= ids - 1) { int id = __builtin_ctz(ids); a[gl] = id; c[x] = id; bool found = false;
            for (int b = start_; b > 0 && !found; b--) {                     // cuts after the left end of the insert do not limit the left cut
                int h = nn[b] - cl[b]; if (h >= W) continue; for (int i = 0; i < h; i++) ctx[i] = c[cl[b] + i]; Live l; if (!start(l, ctx, h, SMAX)) continue; int k = cl[b];
                for (int e = b; e < m; e++) { int z = a[e], j = z < 0 ? 0 : l.c.index(z); st.steps++; if (l.mask >> (16 + j) & 1) { st.looks++; if (S_.has(child_key(l.c, j))) { found = true; start_ = b; break; } } if (!(l.mask >> j & 1)) break; if (z < 0) l.c.pop(c[k++]); else l.c.push(z, j); l.mask = read(l.c); if (!l.mask) break; }
            }
            if (!found) {                                     // a window that starts after the left end of the insert?
                bool later = false; Live L[MAXM + 6]; int k = 0; for (int e = gl + 1; e < m && !later; e++) { int h = nn[e] - cl[e]; if (h < W) { for (int i = 0; i < h; i++) ctx[i] = c[cl[e] + i]; if (e <= m) if (start(L[k], ctx, h, SMAX)) k++; } int z = a[e]; later = advance(L, k, z, z < 0 ? c[cl[e]] : 0, L); }
                if (!later) start_ = 0;
            }
        }
        return start_;
    }
    void cut_left(int by) {                                   // drops the first letters of w and names the colours again
        u8 q[MAXM + MAXW + 4]; int cl = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i; for (int e = 0; e < by; e++) if (w.a[e] < 0) cl++; else q[n++] = w.a[e];
        int nm[16], u = 0; std::fill(nm, nm + 16, -1); for (int i = cl; i < n; i++) nm[q[i]] = u++; Word r; r.o = n - cl; r.m = w.m - by; for (int e = by; e < w.m; e++) { int c = w.a[e]; if (c >= 0) { if (nm[c] < 0) nm[c] = u++; c = nm[c]; } r.a[e - by] = c; } w = r;
    }
    int gl_ = -1, gr_ = -1;                                   // cuts of w where the insert has its ends
    void emit() {
        st.emitted++; if (w.m == 0) { won_ = true; return; }
        if (TRIM && gl_ > 0) { int by = trim(gl_, gr_); if (by) { Word keep = w; cut_left(by); st.trimmed++; put(); w = keep; return; } }
        put();
    }
    void put() {
        if (MULT < 99 || MINCOL) { int c[16] = {}, u = 0, m = 0; for (int i = 0; i < w.o; i++) c[i]++; for (int i = 0; i < w.m; i++) if (w.a[i] >= 0) c[(int)w.a[i]]++; for (int x : c) { u += x > 0; m = std::max(m, x); } if ((m > MULT || u < MINCOL) && size_of(w) >= FROMSIZE) return; }
        Word r = canon(w); u64 k = rank_word(r); if (S_.has(k) || wins(r)) return; Word mm = mirror(r); u64 k2 = rank_word(mm); store(r, k); if (k2 != k) store(mm, k2);
    }
    static Word canon(const Word& a) { Word r = a; int nm[16], u = 0; std::fill(nm, nm + 16, -1); for (int i = 0; i < a.o; i++) nm[i] = u++; for (int i = 0; i < a.m; i++) if (a.a[i] >= 0) { int c = a.a[i]; if (nm[c] < 0) nm[c] = u++; r.a[i] = nm[c]; } return r; }
    void store(const Word& r, u64 k) {
        const u32 now = LOG ? clock_.fetch_add(1) : 0; if (!S_.insert(k)) return; if (LOG) { diary.push_back(now); diary.push_back(k); if (book && diary.size() >= 1 << 16) { fwrite(diary.data(), 8, diary.size(), book); diary.clear(); } } st.found++; S_.add_marks(r); int s = size_of(r); S_.lower(s);
        if (NEWS) news.push_back(k); s = level_of(s, r.m); buf[s].push_back(DELTA ? k | FULL : k); if (buf[s].size() >= 64) flush(s);
    }
    void flush(int s) { if (buf[s].empty()) return; Queue& q = queue_[s]; { std::lock_guard<std::mutex> g(q.mu); waiting_ += (long long)buf[s].size(); q.keys += buf[s].size(); q.chunks.push_back(std::move(buf[s])); } q.n++; buf[s].clear(); }
    void flush() { for (int s = 0; s < NQ; s++) flush(s); }
    bool take(std::vector<u64>& c) { for (int s = 0; s < NQ; s++) { Queue& q = queue_[s]; if (!q.n.load(std::memory_order_relaxed)) continue; std::lock_guard<std::mutex> g(q.mu); if (q.chunks.empty()) continue; c = std::move(q.chunks.back()); q.chunks.pop_back(); q.n--; q.keys -= c.size(); return true; } return false; }
    void run() {                                              // until no work is left anywhere
        std::vector<u64> c;
        for (;;) {
            if (won_ || pause_) return;
            if (S_.count.load(std::memory_order_relaxed) > room_) { pause_ = true; flush(); return; }
            if (!take(c)) { flush(); if (take(c)) {} else if (waiting_.load() <= 0) return; else { std::this_thread::sleep_for(std::chrono::microseconds(50)); continue; } }
            for (u64 k : c) { process(k); if (won_) return; } flush(); waiting_ -= (long long)c.size();
        }
    }
    // ---- boards on which every interval overlaps the insert, which spans the whole window
    void neighbours() {
        for (int o = 0; o < W; o++) {
            for (int i = 0; i < o; i++) col[i] = i; w.o = o; w.m = 0;
            auto rec = [&](auto&& self, int cl, int n, u32 used) -> void {
                if (cl == o && n > 0) check(o, used);
                if (cl < o) { w.a[w.m++] = -1; self(self, cl + 1, n, used); w.m--; }
                if (n - cl + 1 < W && n - o < W - 1) for (int c = 0; c < K; c++) { if (c && c > __builtin_popcount(used)) break; bool ok = true; for (int i = cl; i < n; i++) ok &= col[i] != c; if (!ok) continue; col[n] = c; w.a[w.m++] = c; self(self, cl, n + 1, used | 1u << c); w.m--; }
            };
            rec(rec, 0, o, (1u << o) - 1);
        }
    }
    void check(int o, u32 used) {                             // the insert overlaps everything: only colours that do not occur are left
        if (size_of(w) > SMAX) return; Word keep = w; if (used != (1u << K) - 1) {
            Word f = w; f.m = w.m + 2; f.a[0] = K; memcpy(f.a + 1, w.a, w.m); f.a[f.m - 1] = -1; if (!wins(f)) return;
        }
        if (wins(keep)) return; w = keep; gl_ = 0; emit(); w = keep;
    }
    bool wins(const Word& f) {                                // does the word contain a stored window?
        u8 q[MAXM + MAXW + 4]; int cl = 0, n = f.o; for (int i = 0; i < n; i++) q[i] = i; Live L[MAXM + 6]; int k = 0;
        for (int e = 0; e < f.m; e++) { if (n - cl < W && start(L[k], q + cl, n - cl, SMAX)) k++; int z = f.a[e]; if (advance(L, k, z, z < 0 ? q[cl] : 0, L)) return true; if (z < 0) cl++; else q[n++] = z; }
        return false;
    }
};
#ifndef NO_MAIN
#include <csignal>
static volatile std::sig_atomic_t signal_ = 0;
int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: win3 <omega> <C> <threads> board=N | ends=M | size=A,B,S  [cap=N] [from=S0] [load=FILE] [add=FILE] [save=FILE] [passes=P] [letters=L] [slots=lg] [words=lg] [order=FILE] [log=seconds] [delta=0/1]\n"); return 2; }
    W = atoi(argv[1]); K = atoi(argv[2]) - 1; THREADS = atoi(argv[3]); std::string save, order, load, add; int lg = 20, lw = 20, from = 0, most = 100, letters = 0; double every = 30; bool use_delta = true, parts = false;
    for (int i = 4; i < argc; i++) { std::string a = argv[i]; auto val = [&](const char* k) -> const char* { size_t n = strlen(k); return a.compare(0, n, k) == 0 ? a.c_str() + n : nullptr; }; const char* v;
        if ((v = val("board="))) { SA = 0; SB = 1; SMAX = atoi(v) - 1; } else if ((v = val("ends="))) { SA = 1; SB = 0; SMAX = atoi(v); } else if ((v = val("size="))) { if (sscanf(v, "%d,%d,%d", &SA, &SB, &SMAX) != 3) return 2; }
        else if ((v = val("cap="))) NCAP = atoi(v) - 1; else if ((v = val("slots="))) lg = atoi(v); else if ((v = val("words="))) lw = atoi(v); else if ((v = val("save="))) save = v; else if ((v = val("load="))) load = v; else if ((v = val("add="))) add = v; else if ((v = val("letters="))) letters = atoi(v); else if ((v = val("delta="))) use_delta = atoi(v); else if ((v = val("trim="))) TRIM = atoi(v); else if ((v = val("from="))) from = atoi(v); else if ((v = val("mult="))) MULT = atoi(v); else if ((v = val("mincol="))) MINCOL = atoi(v); else if ((v = val("fsize="))) FROMSIZE = atoi(v); else if ((v = val("passes="))) most = atoi(v); else if ((v = val("order="))) order = v; else if ((v = val("parts="))) parts = atoi(v); else if ((v = val("log="))) every = atof(v); else { fprintf(stderr, "unknown option %s\n", argv[i]); return 2; } }
    CTX = SB; WC = SA; WO = SA + SB; if (WO < 1 || W > MAXW || K > MAXK || SMAX > 60) return 2;
    // longest window: with o open intervals at the left cut and r at the right cut
    M = letters; for (int o = 0; o < W; o++) for (int r = 0; r < W; r++) for (int up = 0; up <= MAXM; up++) { int down = o + up - r; if (down >= 0 && up + down <= MAXM + 8 && CTX * o + WO * up + WC * down <= SMAX && o + up <= NCAP) M = std::max(M, up + down); }
    if (M > MAXM) { fprintf(stderr, "windows too long (%d)\n", M); return 2; }
    build_tables(); auto t0 = std::chrono::steady_clock::now(); auto secs = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    printf("omega=%d C=%d, size %d x end points + %d x intervals at most %d, windows of at most %d end points\n", W, K + 1, SA, SB, SMAX, M); std::vector<Worker> wk(THREADS); int passes = 0; const int last = SMAX;
    std::vector<std::vector<u64>> keep(THREADS);              // the smallest windows, spread over the threads
    auto write = [&](const std::string& file, const std::vector<std::vector<u64>>& r) { std::string part = file + ".part"; FILE* o = fopen(part.c_str(), "wb"); if (!o) { printf("  cannot write %s\n", part.c_str()); return; } u64 n = 0; for (auto& k : r) n += k.size(); u64 h[8] = {(u64)W, (u64)K, (u64)M, (u64)SA, (u64)SB, (u64)SMAX, (u64)NCAP, n}; bool ok = fwrite(h, 8, 8, o) == 8; for (auto& k : r) ok &= fwrite(k.data(), 8, k.size(), o) == k.size(); ok &= !fclose(o); if (ok) ok = !rename(part.c_str(), file.c_str()); printf("  %s %s: %llu windows, size %d, %.1fs\n", ok ? "saved" : "COULD NOT SAVE", file.c_str(), (unsigned long long)n, SMAX, secs()); fflush(stdout); };
    // a saved file: the same omega, C and kind of size, any limit. The numbers of windows depend on M, so they are made again.
    auto read = [&](const std::string& file, std::vector<std::vector<u64>>& to, u64* h, u64& all) {      // windows of size at most last
        FILE* in = fopen(file.c_str(), "rb"); if (!in || fread(h, 8, 8, in) != 8 || (int)h[0] != W || (int)h[1] != K) { fprintf(stderr, "%s does not fit\n", file.c_str()); return false; }
        const int mine = M; std::vector<u64> k(1 << 22); std::vector<Word> w(k.size());
        for (u64 n; (n = fread(k.data(), 8, k.size(), in)) > 0; all += n) { M = h[2]; build_tables(); parallel(n, 4096, [&](int, u64 a, u64 b) { for (u64 i = a; i < b; i++) unrank(k[i], w[i]); }); M = mine; build_tables(); parallel(n, 4096, [&](int t, u64 a, u64 b) { for (u64 i = a; i < b; i++) if (size_of(w[i]) <= last && w[i].m <= M) to[t].push_back(rank_word(w[i])); }); }
        fclose(in); if (all != h[7]) { fprintf(stderr, "%s is cut off\n", file.c_str()); return false; } return true;
    };
    u64 loaded = 0; if (!load.empty()) {
        u64 h[8]; if (!read(load, keep, h, loaded)) return 2; if ((int)h[3] != SA || (int)h[4] != SB) h[5] = 0;       // another kind of size: only a source of wins from = std::min(last, std::max<int>(from, h[5] + ((int)h[5] < last))); if (!add.empty()) from = last; printf("  loaded %llu windows of size at most %d, %.1fs\n", (unsigned long long)loaded, (int)h[5], secs()); fflush(stdout);
    }
    while ((1ull << lg) < loaded * 5 / 2) lg++; while ((1ull << lw) < loaded * 5 / 2) lw++; S_.reset(1ull << lg, 1ull << lw); LOG = !order.empty(); if (LOG && parts) for (int t = 0; t < THREADS; t++) wk[t].book = fopen((order + "." + std::to_string(t)).c_str(), "wb"); room_ = (1ull << lg) / 4 * 3;
    signal(SIGTERM, [](int) { signal_ = 1; }); signal(SIGINT, [](int) { signal_ = 1; });
    std::atomic<bool> stop{false}; std::thread watch([&] { double next = every; while (!stop) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); if (signal_) pause_ = true; if (secs() < next) continue; next += every; u64 q[64] = {}; for (int s = 0; s < NQ; s++) q[s / 32] += queue_[s].keys; printf("  %.0fs: %llu stored, %lld waiting, filter %.0f%% |", secs(), (unsigned long long)S_.count, (long long)waiting_, 100.0 * S_.marks * 3 / 64 / S_.words); for (int s = 0; s < 64; s++) if (q[s]) printf(" %d:%lluk", s, (unsigned long long)q[s] / 1000); printf("\n"); fflush(stdout); } });
    auto work = [&] { std::vector<std::thread> pool; for (auto& x : wk) pool.emplace_back([&x] { x.run(); }); for (auto& t : pool) t.join(); };
    auto report = [&](const std::string& what) { Stats s; for (auto& x : wk) { s.add(x.st); x.st = Stats(); } printf("  %s: %.1fs, %llu stored | worked %.3g stale %.3g pairs %.3g classes %.3g nodes %.3g steps %.3g looks %.3g emitted %.3g found %.3g trimmed %.3g\n", what.c_str(), secs(), (unsigned long long)S_.count, (double)s.worked, (double)s.stale, (double)s.pairs, (double)s.classes, (double)s.nodes, (double)s.steps, (double)s.looks, (double)s.emitted, (double)s.found, (double)s.trimmed); fflush(stdout); return s.found; };
    auto smallest = [&] { for (auto& k : keep) k.clear(); parallel(S_.lines * 8, 4096, [&](int t, u64 a, u64 b) { for (u64 i = a; i < b; i++) if (u64 k = S_.t[i]) if (wk[t].prepare(k)) keep[t].push_back(k); }); };
    // builds the table again from the windows in keep; again: all of them become work
    auto build = [&](bool again) {
        u64 n = 0; for (auto& k : keep) n += k.size(); while ((1ull << lg) < n * 5 / 2) { lg++; lw = std::max(lw, lg); } S_.reset(1ull << lg, 1ull << lw); room_ = (1ull << lg) / 4 * 3; if (again) { for (auto& q : queue_) { q.chunks.clear(); q.n = 0; q.keys = 0; } waiting_ = 0; }
        parallel(THREADS, 1, [&](int, u64 a, u64 b) { for (u64 t = a; t < b; t++) { for (u64 k : keep[t]) { Word x; unrank(k, x); S_.insert(k); S_.add_marks(x); S_.lower(size_of(x)); if (again) { int s = level_of(size_of(x), x.m); wk[t].buf[s].push_back(k); if (wk[t].buf[s].size() >= 64) wk[t].flush(s); } } wk[t].flush(); std::vector<u64>().swap(keep[t]); } });
        printf("  tidied: %.1fs, %llu windows kept, table of 2^%d\n", secs(), (unsigned long long)n, lg); fflush(stdout);
    };
    auto tidy = [&](bool again) { smallest(); if (!save.empty() && again) write(save, keep); build(again); };
    auto finish = [&] { for (;;) { work(); if (won_ || signal_ || !pause_) return; pause_ = false; tidy(false); } };
    auto quit = [&] { printf("  stopped by a signal\n"); smallest(); if (!save.empty()) write(save, keep); stop = true; watch.join(); return 1; };
    if (from) SMAX = std::min(from, last); if (loaded) build(true);
    // add=: windows from another search join a set that is closed at this limit; only what they change is tried
    std::vector<u64> news; bool fresh = false; if (!add.empty()) {
        u64 h[8], all = 0; if (!read(add, keep, h, all)) return 2; for (auto& k : keep) { for (u64 x : k) { Word w; unrank(x, w); if (S_.has(x) || wk[0].wins(w)) continue; S_.insert(x); S_.add_marks(w); S_.lower(size_of(w)); news.push_back(x); } k.clear(); } printf("  added %zu of %llu windows, %.1fs\n", news.size(), (unsigned long long)all, secs()); passes = 1; fresh = true;
    } else for (;;) { NEWS = false; wk[0].neighbours(); wk[0].flush(); finish(); if (signal_) return quit(); report("first, size " + std::to_string(SMAX)); if (won_ || SMAX == last) break; smallest(); if (!save.empty()) write(save, keep); SMAX++; build(true); }
    // Try everything again until nothing new comes. The first pass tries all; a later pass tries only what a window can take part in that was found since the last pass began.
    while (!won_ && passes < most) {
        tidy(true); DELTA = use_delta && passes > 0; if (DELTA) {
            u64 n = 0; for (u64 k : news) n += S_.has(k); int l = 12; while ((1ull << l) < n * 4) l++; N_.reset(1ull << l, 1ull << (l + 1)); parallel(news.size(), 256, [&](int, u64 a, u64 b) { for (u64 i = a; i < b; i++) if (S_.has(news[i])) { Word x; unrank(news[i], x); N_.insert(news[i]); N_.add_marks(x); N_.lower(size_of(x)); } });
        }
        if (fresh) { for (u64 k : news) if (S_.has(k)) { Word x; unrank(k, x); wk[0].buf[level_of(size_of(x), x.m)].push_back(k | FULL); } fresh = false; }
        passes++; NEWS = true; for (auto& x : wk) x.news.clear(); wk[0].neighbours(); wk[0].flush(); finish(); if (signal_) return quit(); u64 found = report(DELTA ? "pass over new ones" : "full pass"); news.clear(); for (auto& x : wk) news.insert(news.end(), x.news.begin(), x.news.end()); if (!found) break;
    }
    stop = true; watch.join(); printf("omega=%d C=%d size=%d,%d,%d: Builder %s | %d passes | %.1fs\n", W, K + 1, SA, SB, SMAX, won_ ? "WINS" : most > 99 ? "LOSES" : "has no win yet", passes, secs());
    if (LOG && parts) { for (auto& x : wk) { fwrite(x.diary.data(), 8, x.diary.size(), x.book); fclose(x.book); x.diary = {}; } }                       // parts=1: one file per thread, pairs of (time, window), for very large runs
    else if (LOG) {                                           // all windows in the order in which they were found (for a proof)
        std::vector<std::pair<u32, u64>> all; for (auto& x : wk) { for (size_t i = 0; i < x.diary.size(); i += 2) all.push_back({(u32)x.diary[i], x.diary[i + 1]}); x.diary = {}; } std::sort(all.begin(), all.end());
        FILE* o = fopen(order.c_str(), "wb"); u64 h[8] = {(u64)W, (u64)K, (u64)M, (u64)SA, (u64)SB, (u64)SMAX, (u64)NCAP, all.size()}; fwrite(h, 8, 8, o); for (auto& x : all) fwrite(&x.second, 8, 1, o); fclose(o); printf("  %zu windows in order of discovery written\n", all.size());
    }
    smallest(); u64 by[64] = {}, n = 0; for (auto& k : keep) for (u64 x : k) by[x & 31]++, n++;
    printf("  smallest winning windows (both orientations): %llu, by end points:", (unsigned long long)n); for (int i = 0; i < 64; i++) if (by[i]) printf(" %d:%llu", i, (unsigned long long)by[i]); printf("\n");
    if (!save.empty()) write(save, keep);
}
#endif
