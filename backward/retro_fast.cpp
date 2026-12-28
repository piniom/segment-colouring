// Exact retrograde solver for the bounded on-line proper interval colouring game, with ONE BIT
// per state.
//
// Every state (coloured board + the two limits) gets a number from a counting table, so no
// hash table and no stored keys are needed.
//   1. One pass over all boards finds the immediate wins: an insert that meets all C - 1 colours.
//   2. Wins are propagated backwards. When a state becomes winning, only its parents (states
//      with a move into it) are examined again, until nothing changes. The result is the least
//      fixpoint, so both answers (win and loss) are exact for this board size.
//   3. With "check", a last full pass applies the winning rule to every state that is not
//      marked. If none of them wins, the unmarked states are a trap for Builder: a proof of the
//      loss that does not depend on how steps 1 and 2 were done.
//
//   usage: retro <omega> <C> <N> [threads] [check] [boards] [all] [last=R] [save=FILE] [state=FILE]
//     omega  largest clique Builder may create
//     C      colours Builder wants to force (the Algorithm has C - 1)
//     N      board size: at N segments Builder must drop one before inserting
//     check  run step 3; boards: also count the boards that win with open limits;
//     all    when Builder wins, go on until every winning state is marked
//     last   stop after round R, that is, with every win in at most R inserts
//     save   write one byte per state: 0, or the round in which it was found to win
//     state  keep the work in this file after every round, and go on from there if it exists
//
// Only states with fewer than N segments are stored. A state with N segments allows no
// insert, so it is as good for Builder as the better of its two reductions.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <sys/mman.h>
using u64 = uint64_t;

static int OMEGA, K, N, THREADS;           // K = C - 1 colours for the Algorithm
static constexpr int MAXN = 15;

// n segments in order; bit p of word = 1 when event p is a left end; f (b) = events outside
// the front (back) limit. Colours may have any names below K.
struct State { int n = 0, f = 0, b = 0; uint32_t word = 0; uint8_t col[MAXN + 1] = {}; };

// tail[r][h][u]: ways to finish a board (and pick its back limit) with r left ends still to
// come, h segments open, u colours used. tail[0][h][.] = choices of the back limit.
static u64 tail_[MAXN + 1][9][17];
static u64 first_[MAXN + 1][9];            // start of the block "n segments, first run = L"
static u64 size_[MAXN + 1];                // number of states with exactly n segments
static u64 base_[MAXN + 2];                // first index of the states with n segments
static int limits(int run) { return std::min(run, OMEGA - 1) + 1; }

static void build_tables() {
    for (int h = 0; h <= OMEGA; h++) for (int u = 0; u <= K; u++) tail_[0][h][u] = limits(h);
    for (int r = 1; r <= N; r++) for (int h = 0; h <= OMEGA; h++) for (int u = h; u <= K; u++) {
        u64 w = h > 0 ? tail_[r][h - 1][u] : 0;
        if (h < OMEGA) {
            w += (u64)(u - h) * tail_[r - 1][h + 1][u];
            if (u < K) w += tail_[r - 1][h + 1][u + 1];
        }
        tail_[r][h][u] = w;
    }
    size_[0] = 1; base_[0] = 0; base_[1] = 1;
    for (int n = 1; n <= N; n++) {
        u64 at = 0;
        for (int L = 1; L <= std::min({n, OMEGA, K}); L++) {
            first_[n][L] = at;
            at += (u64)limits(L) * (n == L ? tail_[0][L][L] : tail_[n - L][L - 1][L]);
        }
        size_[n] = at; base_[n + 1] = base_[n] + at;
    }
}
static u64 rank_of(const State& s) {
    if (s.n == 0) return 0;
    int L = __builtin_ctz(~s.word);
    int8_t name[16]; std::fill(name, name + 16, -1);
    uint32_t open = 0; int used = 0;
    for (int i = 0; i < L; i++) { name[s.col[i]] = used; open |= 1u << used++; }
    u64 at = base_[s.n] + first_[s.n][L];
    int left = s.n - L;
    if (left == 0) return at + (u64)s.f * tail_[0][L][L] + s.b;
    at += (u64)s.f * tail_[left][L - 1][L];
    open &= ~1u;                                       // the first right end closes segment 0
    int h = L - 1, i = L, closed = 1;
    for (int p = L + 1;; p++) {
        if (!(s.word >> p & 1)) { open &= ~(1u << name[s.col[closed++]]); h--; continue; }
        if (h > 0) at += tail_[left][h - 1][used];      // everything that puts a right end here
        int c = name[s.col[i]];
        if (c < 0) {
            at += (u64)(used - h) * tail_[left - 1][h + 1][used];
            name[s.col[i]] = c = used++;
        } else at += (u64)__builtin_popcount(~open & ((1u << c) - 1)) * tail_[left - 1][h + 1][used];
        open |= 1u << c; h++; i++;
        if (--left == 0) return at + s.b;
    }
}
static State state_of(u64 at) {
    State s;
    if (at == 0) return s;
    int n = 1; while (at >= base_[n + 1]) n++;
    at -= base_[n]; s.n = n;
    int L = std::min({n, OMEGA, K}); while (at < first_[n][L]) L--;
    at -= first_[n][L];
    uint32_t open = 0; int used = 0;
    for (int i = 0; i < L; i++) { s.word |= 1u << i; s.col[i] = used; open |= 1u << used++; }
    int left = n - L;
    u64 block = left == 0 ? tail_[0][L][L] : tail_[left][L - 1][L];
    s.f = (int)(at / block); at %= block;
    if (left == 0) { s.b = (int)at; return s; }
    open &= ~1u;
    int h = L - 1, i = L, closed = 1;
    for (int p = L + 1;; p++) {
        u64 down = h > 0 ? tail_[left][h - 1][used] : 0;
        if (at < down) { open &= ~(1u << s.col[closed++]); h--; continue; }
        at -= down;
        u64 old = tail_[left - 1][h + 1][used];
        int free = used - h, c;
        if (old && at < (u64)free * old) {
            int k = (int)(at / old); at %= old;
            for (c = 0;; c++) if (!(open >> c & 1) && k-- == 0) break;
        } else { at -= (u64)free * old; c = used++; }
        s.word |= 1u << p; s.col[i++] = c; open |= 1u << c; h++;
        if (--left == 0) { s.b = (int)at; return s; }
    }
}
static State mirror(const State& s) {
    State t; t.n = s.n; t.f = s.b; t.b = s.f;
    for (int p = 0; p < 2 * s.n; p++) if (!(s.word >> p & 1)) t.word |= 1u << (2 * s.n - 1 - p);
    for (int i = 0; i < s.n; i++) t.col[i] = s.col[s.n - 1 - i];
    return t;
}
static State drop_first(const State& s) {
    int e = __builtin_ctz(~s.word);                    // the first right end
    State t; t.n = s.n - 1;
    uint32_t low = s.word >> 1 & ((1u << (e - 1)) - 1), high = s.word >> (e + 1);
    t.word = low | high << (e - 1);
    for (int i = 1; i < s.n; i++) t.col[i - 1] = s.col[i];
    t.f = e - 1; t.b = std::min(s.b, 2 * t.n - t.f);
    return t;
}
static State drop_last(const State& s) {
    int len = 2 * s.n, q = len - 1; while (!(s.word >> q & 1)) q--;   // the last left end
    State t; t.n = s.n - 1;
    uint32_t low = s.word & ((1u << q) - 1), high = s.word >> (q + 1);
    t.word = low | high << q;                          // the last right end is a zero bit
    for (int i = 0; i < t.n; i++) t.col[i] = s.col[i];
    t.b = len - 2 - q; t.f = std::min(s.f, 2 * t.n - t.b);
    return t;
}

// Sparse variant: the winning states are kept in two lock-free hash sets instead of bit arrays,
// so memory follows the number of wins and not the number of states.
struct Sparse {
    std::atomic<u64>* tab = nullptr; u64 mask = 0; std::atomic<u64> count{0}; int limit = 80; std::atomic<bool> full{false};
    void init(int lg) {
        size_t huge = 1 << 21, size = ((size_t)8 << lg); if (size < huge) size = huge;
        void* p = aligned_alloc(huge, size); if (!p) { fprintf(stderr, "not enough memory\n"); exit(2); }
        madvise(p, size, MADV_HUGEPAGE); memset(p, 0, size); tab = static_cast<std::atomic<u64>*>(p); mask = ((u64)1 << lg) - 1;
    }
    static u64 h(u64 x) { x ^= x >> 31; x *= 0x9e3779b97f4a7c15ULL; x ^= x >> 29; x *= 0xbf58476d1ce4e5b9ULL; x ^= x >> 32; return x; }
    static constexpr u64 LOW = ((u64)1 << 48) - 1;
    bool has(u64 k) const { return level(k) != 0; }
    int level(u64 k) const { for (u64 at = h(k) & mask;; at = (at + 1) & mask) { u64 v = tab[at].load(std::memory_order_relaxed); if ((v & LOW) == k + 1) return (int)(v >> 48); if (v == 0) return 0; } }
    bool add(u64 k, int round) {                        // true if k was not there
        u64 mine = (k + 1) | (u64)round << 48;
        if (count.load(std::memory_order_relaxed) * 100 > (mask + 1) * (u64)limit) { full.store(true, std::memory_order_relaxed); return false; }
        for (u64 at = h(k) & mask;; at = (at + 1) & mask) {
            u64 v = tab[at].load(std::memory_order_relaxed);
            if ((v & LOW) == k + 1) return false;
            if (v == 0) { if (tab[at].compare_exchange_strong(v, mine)) { count.fetch_add(1); return true; } if ((v & LOW) == k + 1) return false; }
        }
    }
};
static int now_round = 1, last_round = 99;
static Sparse won_set, fresh_set; static Sparse* bits = &won_set;
static bool won(u64 k) { return won_set.has(k); }
static void set_won(u64 k) { won_set.add(k, now_round + 1); }
static bool good(const State& t) {
    if (t.n < N) return won(rank_of(t));
    return won(rank_of(drop_first(t))) || won(rank_of(drop_last(t)));
}
// One application of the rule: a reduction to a winning state, or an insert after which every
// allowed colour gives a winning state.
static bool wins_now(const State& s) {
    if (s.n > 0 && (won(rank_of(drop_first(s))) || won(rank_of(drop_last(s))))) return true;
    int len = 2 * s.n, hi = len - s.b;
    int st[2 * MAXN + 2]; st[0] = 0;
    for (int p = 0; p < len; p++) st[p + 1] = st[p] + (s.word >> p & 1);
    int used = 0; for (int i = 0; i < s.n; i++) used |= 1 << s.col[i];
    for (int i = s.f; i <= hi; i++) {
        int rank = st[i];
        for (int j = i; j <= hi; j++) {
            int ends = j - st[j];
            if (st[j] - ends >= OMEGA) break;
            if (ends < rank) continue;
            if (ends > rank) break;
            int bad = 0; for (int k = i - st[i]; k < st[j]; k++) bad |= 1 << s.col[k];
            State t; t.n = s.n + 1; t.f = s.f; t.b = s.b;
            t.word = (s.word & ((1u << i) - 1)) | 1u << i | (s.word >> i & ((1u << (j - i)) - 1)) << (i + 1)
                   | (j < 32 ? s.word >> j : 0) << (j + 2);
            for (int k = 0; k < rank; k++) t.col[k] = s.col[k];
            for (int k = rank; k < s.n; k++) t.col[k + 1] = s.col[k];
            bool all = true, fresh = false;
            for (int c = 0; c < K && all; c++) {
                if (bad >> c & 1) continue;
                if (!(used >> c & 1)) { if (fresh) continue; fresh = true; }
                t.col[rank] = c;
                all = good(t);
            }
            if (all) return true;
        }
    }
    return false;
}
template <class F> static void parallel(u64 n, u64 step, F f) {
    std::atomic<u64> next{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < THREADS; t++) pool.emplace_back([&, t] { for (u64 a; (a = next.fetch_add(step)) < n;) f(t, a, std::min(n, a + step)); });
    for (auto& t : pool) t.join();
}
static int lead_run(const State& s) { return __builtin_ctz(~s.word); }
static int trail_run(const State& s) { int q = 2 * s.n - 1, r = 0; while (q >= 0 && !(s.word >> q & 1)) { q--; r++; } return r; }

using List = std::vector<u64>;
static std::unique_ptr<uint8_t[]> level;                 // with "save": the round in which a win was found
static std::string level_file, state_file;
static Sparse* fresh_bits = &fresh_set;
// Marks s and its mirror image in the given bit array; true if they were not marked before.
static bool mark(Sparse* where, const State& s, List& out) {
    u64 x = rank_of(s), y = rank_of(mirror(s));
    if (x > y) std::swap(x, y);
    if (!where->add(x, now_round)) return false;
    if (y != x && where == bits) where->add(y, now_round);
    out.push_back(x);
    return true;
}
// t is winning. Every state from which one insert leads to t is examined.
static void insert_parents(const State& t, List& out) {
    int len = 2 * t.n, lpos[MAXN + 1], rpos[MAXN + 1], a = 0, z = 0;
    for (int p = 0; p < len; p++) if (t.word >> p & 1) lpos[a++] = p; else rpos[z++] = p;
    for (int i = 0; i < t.n; i++) {
        int l = lpos[i], r = rpos[i];
        if (l < t.f || r > len - 1 - t.b) continue;             // not inside the limits: not an insert
        State p; p.n = t.n - 1; p.f = t.f; p.b = t.b;
        uint32_t low = t.word & ((1u << l) - 1), mid = t.word >> (l + 1) & ((1u << (r - l - 1)) - 1), high = r + 1 < 32 ? t.word >> (r + 1) : 0;
        p.word = low | mid << l | high << (r - 1);
        for (int k = 0; k < i; k++) p.col[k] = t.col[k];
        for (int k = i + 1; k < t.n; k++) p.col[k - 1] = t.col[k];
        if (won(rank_of(p))) continue;
        int bad = 0, used = 0, known = t.col[i];                // the answer "known" leads to t, which wins
        for (int k = 0; k < t.n; k++) if (k != i) { used |= 1 << t.col[k]; if (lpos[k] < r && rpos[k] > l) bad |= 1 << t.col[k]; }
        State c = t; bool all = true, fresh = !(used >> known & 1);
        for (int q = 0; q < K && all; q++) {
            if ((bad >> q & 1) || q == known) continue;
            if (!(used >> q & 1)) { if (fresh) continue; fresh = true; }
            c.col[i] = q;
            all = good(c);
        }
        if (all) mark(fresh_bits, p, out);
    }
}
static u64 canonical(const State& s) { return std::min(rank_of(s), rank_of(mirror(s))); }
// t is winning and t.n < N - 1. Every state whose front reduction is t is winning too, with the
// same number of inserts: marks all of them.
static void front_parents(const State& t, List& out) {
    if (t.f + 1 > OMEGA || t.n + 1 >= N) return;
    State s; s.n = t.n + 1;
    s.word = 1u | (t.word & ((1u << t.f) - 1)) << 1 | (t.word >> t.f) << (t.f + 2);
    for (int k = 0; k < t.n; k++) s.col[k + 1] = t.col[k];
    int bad = 0, used = 0;
    for (int k = 0; k < t.n; k++) { used |= 1 << t.col[k]; if (k < t.f) bad |= 1 << t.col[k]; }
    int fmax = std::min(lead_run(s), OMEGA - 1), bmax = std::min(trail_run(s), OMEGA - 1);
    bool fresh = false;
    for (int q = 0; q < K; q++) {
        if (bad >> q & 1) continue;
        if (!(used >> q & 1)) { if (fresh) continue; fresh = true; }
        s.col[0] = q;
        for (s.b = 0; s.b <= bmax; s.b++) {
            if (std::min(s.b, 2 * t.n - t.f) != t.b) continue;
            for (s.f = 0; s.f <= fmax && s.f + s.b <= 2 * s.n; s.f++) mark(bits, s, out);
        }
    }
}
// t is winning and t.n = N - 1. Every full board s whose front reduction is t wins, whatever its
// front limit f is. Full boards are not stored, so the states with an insert into them are
// examined here. Two facts save work:
//   * if an insert does not win with front limit f, it does not win with a larger f either;
//   * when both reductions of s win, only the one with the smaller number handles s.
static void full_front_parents(const State& t, List& out) {
    if (t.f + 1 > OMEGA || t.n + 1 != N) return;
    State s; s.n = N;
    s.word = 1u | (t.word & ((1u << t.f) - 1)) << 1 | (t.word >> t.f) << (t.f + 2);
    for (int k = 0; k < t.n; k++) s.col[k + 1] = t.col[k];
    int len = 2 * N, lpos[MAXN + 1], rpos[MAXN + 1], a = 0, z = 0;
    for (int p = 0; p < len; p++) if (s.word >> p & 1) lpos[a++] = p; else rpos[z++] = p;
    int near = 0, seen = 0;
    for (int k = 0; k < t.n; k++) { seen |= 1 << t.col[k]; if (k < t.f) near |= 1 << t.col[k]; }
    int fmax = std::min(lead_run(s), OMEGA - 1), bmax = std::min(trail_run(s), OMEGA - 1);
    u64 mine = canonical(t);
    bool new_colour = false;
    for (int q0 = 0; q0 < K; q0++) {
        if (near >> q0 & 1) continue;
        if (!(seen >> q0 & 1)) { if (new_colour) continue; new_colour = true; }
        s.col[0] = q0;
        for (s.b = 0; s.b <= bmax; s.b++) {
            if (std::min(s.b, 2 * t.n - t.f) != t.b) continue;
            int skip = 0, last = std::min(fmax, len - s.b);
            for (s.f = 0; s.f <= last; s.f++) {
                State other = drop_last(s);
                if (!won(rank_of(other))) break;                    // nor with a larger front limit
                if (canonical(other) < mine) skip |= 1 << s.f;
            }
            // segment 0 is left out: without it the board is t with an open front, which wins
            for (int i = 1; i < N; i++) {
                int l = lpos[i], r = rpos[i];
                if (r > len - 1 - s.b) continue;
                State p; p.n = N - 1; p.b = s.b;
                uint32_t low = s.word & ((1u << l) - 1), mid = s.word >> (l + 1) & ((1u << (r - l - 1)) - 1), high = r + 1 < 32 ? s.word >> (r + 1) : 0;
                p.word = low | mid << l | high << (r - 1);
                for (int k = 0; k < i; k++) p.col[k] = s.col[k];
                for (int k = i + 1; k < N; k++) p.col[k - 1] = s.col[k];
                int bad = 0, used = 0, known = s.col[i];
                for (int k = 0; k < N; k++) if (k != i) { used |= 1 << s.col[k]; if (lpos[k] < r && rpos[k] > l) bad |= 1 << s.col[k]; }
                int answers = 0; bool fresh = !(used >> known & 1);
                for (int q = 0; q < K; q++) {
                    if ((bad >> q & 1) || q == known) continue;
                    if (!(used >> q & 1)) { if (fresh) continue; fresh = true; }
                    answers |= 1 << q;
                }
                State c = s; int always = 0;                        // answers that win through the front reduction
                bool asked = false;
                for (p.f = 0; p.f <= last && p.f <= l; p.f++) {
                    if (skip >> p.f & 1) continue;
                    if (won(rank_of(p))) continue;
                    if (!asked) {
                        asked = true;
                        for (int q = 0; q < K; q++) if (answers >> q & 1) { c.col[i] = q; if (won(rank_of(drop_first(c)))) always |= 1 << q; }
                    }
                    bool all = true;
                    c.f = p.f;
                    for (int q = 0; q < K && all; q++) if ((answers & ~always) >> q & 1) { c.col[i] = q; all = won(rank_of(drop_last(c))); }
                    if (!all) break;
                    mark(fresh_bits, p, out);
                }
            }
        }
    }
}

// ---- forward search from the empty board into the wins that the backward rounds have marked ----
static Sparse fail_set;                                 // canonical state -> most inserts for which the search failed
static int fail_get(u64 k) { return fail_set.level(k); }
static void fail_put(u64 k, int d) {
    if (fail_set.add(k, d)) return;
    for (u64 at = Sparse::h(k) & fail_set.mask;; at = (at + 1) & fail_set.mask) {
        u64 v = fail_set.tab[at].load(std::memory_order_relaxed);
        if (v == 0) return;
        if ((v & Sparse::LOW) == k + 1) { while ((int)(v >> 48) < d && !fail_set.tab[at].compare_exchange_weak(v, (k + 1) | (u64)d << 48)) {} return; }
    }
}
static std::atomic<bool> fwd_stop{false};
static std::atomic<u64> fwd_nodes{0}, fwd_wins{0};
static int level_of_any(const State& t) {
    if (t.n < N) return won_set.level(rank_of(t));
    int a = won_set.level(rank_of(drop_first(t))), b = won_set.level(rank_of(drop_last(t)));
    return !a ? b : !b ? a : std::min(a, b);
}
static bool record_win(const State& s, int lv) { won_set.add(rank_of(s), lv); won_set.add(rank_of(mirror(s)), lv); if (won_set.full.load(std::memory_order_relaxed)) { fwd_stop = true; return false; } fwd_wins++; return true; }
struct Rng { u64 x; uint32_t next() { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (uint32_t)(x >> 16); } };
static thread_local Rng rng;
static bool fsolve(const State& s, int d);
static bool fsolve_any(const State& t, int d) {         // a full board may only drop
    if (t.n < N) return fsolve(t, d);
    return fsolve(drop_first(t), d) || fsolve(drop_last(t), d);
}
static bool fsolve(const State& s, int d) {
    if (won_set.level(rank_of(s))) return true;
    if (d == 0 || fwd_stop.load(std::memory_order_relaxed)) return false;
    u64 key = canonical(s);
    if (fail_get(key) >= d) return false;
    fwd_nodes.fetch_add(1, std::memory_order_relaxed);
    if (s.n > 0) { int a = won_set.level(rank_of(drop_first(s))), b = won_set.level(rank_of(drop_last(s))); if (a || b) return record_win(s, !a ? b : !b ? a : std::min(a, b)); }
    struct Mv { int i, j, open; uint32_t order; };
    Mv moves[512]; int count = 0;
    int len = 2 * s.n, hi = len - s.b, st[2 * MAXN + 2]; st[0] = 0;
    for (int p = 0; p < len; p++) st[p + 1] = st[p] + (s.word >> p & 1);
    int used = 0; for (int i = 0; i < s.n; i++) used |= 1 << s.col[i];
    auto child = [&](int i, int j, State& t, int& bad) {
        int rank = st[i]; bad = 0; for (int k = i - st[i]; k < st[j]; k++) bad |= 1 << s.col[k];
        t = State(); t.n = s.n + 1; t.f = s.f; t.b = s.b;
        t.word = (s.word & ((1u << i) - 1)) | 1u << i | (s.word >> i & ((1u << (j - i)) - 1)) << (i + 1) | (j < 32 ? s.word >> j : 0) << (j + 2);
        for (int k = 0; k < rank; k++) t.col[k] = s.col[k];
        for (int k = rank; k < s.n; k++) t.col[k + 1] = s.col[k];
        return rank;
    };
    for (int i = s.f; i <= hi; i++) for (int j = i; j <= hi; j++) {
        int ends = j - st[j];
        if (st[j] - ends >= OMEGA) break;
        if (ends < st[i]) continue;
        if (ends > st[i]) break;
        State t; int bad, rank = child(i, j, t, bad), open = 0, top = 0; bool fresh = false, dead = false;
        for (int c = 0; c < K && !dead; c++) {
            if (bad >> c & 1) continue;
            if (!(used >> c & 1)) { if (fresh) continue; fresh = true; }
            t.col[rank] = c; int v = level_of_any(t);
            if (v) { top = std::max(top, v); continue; }
            if (d == 1) { dead = true; break; }
            if (t.n < N) { if (fail_get(canonical(t)) >= d - 1) dead = true; }
            else if (fail_get(canonical(drop_first(t))) >= d - 1 && fail_get(canonical(drop_last(t))) >= d - 1) dead = true;
            open++;
        }
        if (dead) continue;
        if (open == 0) return record_win(s, top + 1);
        if (count < 512) moves[count++] = {i, j, open, (uint32_t)open << 16 | (rng.next() & 0xffff)};
    }
    std::sort(moves, moves + count, [](const Mv& a, const Mv& b) { return a.order < b.order; });
    for (int m = 0; m < count; m++) {
        State t; int bad, rank = child(moves[m].i, moves[m].j, t, bad), top = 0; bool fresh = false, all = true;
        for (int c = 0; c < K && all; c++) {
            if (bad >> c & 1) continue;
            if (!(used >> c & 1)) { if (fresh) continue; fresh = true; }
            t.col[rank] = c;
            all = fsolve_any(t, d - 1);
            if (all) top = std::max(top, level_of_any(t));
        }
        if (fwd_stop.load(std::memory_order_relaxed)) return false;
        if (all) return record_win(s, top + 1);
    }
    fail_put(key, d);
    return false;
}
int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: retro <omega> <C> <N> [threads] [check] [boards] [all] [last=R] [save=FILE] [state=FILE]\n"); return 2; }
    OMEGA = atoi(argv[1]); K = atoi(argv[2]) - 1; N = atoi(argv[3]);
    THREADS = argc > 4 ? atoi(argv[4]) : (int)std::thread::hardware_concurrency();
    bool check = false, count_boards = false, all_wins = false;
    for (int i = 5; i < argc; i++) { if (std::string(argv[i]) == "check") check = true; else if (std::string(argv[i]) == "boards") count_boards = true; else if (std::string(argv[i]) == "all") all_wins = true; else if (std::string(argv[i]).rfind("last=", 0) == 0) last_round = atoi(argv[i] + 5); else if (std::string(argv[i]).rfind("save=", 0) == 0) level_file = argv[i] + 5; else if (std::string(argv[i]).rfind("state=", 0) == 0) state_file = argv[i] + 6; }
    if (OMEGA < 1 || OMEGA > 8 || K < 1 || K > 15 || N < 1 || N > 15) { fprintf(stderr, "out of range\n"); return 2; }
    auto t0 = std::chrono::steady_clock::now();
    auto secs = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    build_tables();
    u64 total = base_[N];
    int LG = 28; for (int i = 5; i < argc; i++) if (std::string(argv[i]).rfind("lg=", 0) == 0) LG = atoi(argv[i] + 3);
    won_set.init(LG); fresh_set.init(LG - 1);
    printf("omega=%d C=%d N=%d: %llu states below the board size (both orientations), %.1f MB\n", OMEGA, K + 1, N, (unsigned long long)total, total / 8e6);
    fflush(stdout);

    if (!level_file.empty()) level.reset(new uint8_t[total]());
    std::vector<List> found(THREADS); List layer; u64 head[4] = {}; bool resumed = false;
    // 1. Immediate wins, generated directly: every arrangement of n segments, every insert that
    //    meets at least K segments, and every colouring that puts all K colours on those segments.
    std::atomic<u64> boards{0};
    for (int n = K; n < N; n++) {
        std::vector<uint32_t> words;
        {   // all arrangements: n left ends and n right ends, never more than OMEGA open
            struct Rec { static void go(int n, int p, int ups, int open, uint32_t w, std::vector<uint32_t>& out) {
                if (p == 2 * n) { out.push_back(w); return; }
                if (ups < n && open < OMEGA) go(n, p + 1, ups + 1, open + 1, w | 1u << p, out);
                if (open > 0) go(n, p + 1, ups, open - 1, w, out);
            } };
            Rec::go(n, 0, 0, 0, 0, words);
        }
        parallel(words.size(), 16, [&](int t, u64 a, u64 b) {
            for (u64 x = a; x < b; x++) {
                State s; s.n = n; s.word = words[x];
                int len = 2 * n, st[2 * MAXN + 2], lpos[MAXN + 1], rpos[MAXN + 1], na = 0, nz = 0; st[0] = 0;
                for (int p = 0; p < len; p++) { st[p + 1] = st[p] + (s.word >> p & 1); if (s.word >> p & 1) lpos[na++] = p; else rpos[nz++] = p; }
                int L = lead_run(s), choices = limits(trail_run(s));
                int conflict[MAXN + 1];                           // earlier segments that overlap segment k
                for (int k = 0; k < n; k++) { conflict[k] = 0; for (int m = 0; m < k; m++) if (rpos[m] > lpos[k]) conflict[k] |= 1 << m; }
                for (int i = 0; i <= len; i++) for (int j = i; j <= len; j++) {
                    int ends = j - st[j];
                    if (st[j] - ends >= OMEGA) break;
                    if (ends < st[i]) continue;
                    if (ends > st[i]) break;
                    int from = i - st[i], to = st[j];
                    if (to - from < K) continue;
                    // colour segments 0..n-1 in order, names by first appearance
                    int k = 0, used[MAXN + 2], seen[MAXN + 2], next[MAXN + 1]; used[0] = 0; seen[0] = 0; next[0] = 0;
                    while (k >= 0) {
                        if (k == n) {
                            if (__builtin_popcount(seen[n]) == K) {
                                State w = s;
                                for (w.f = 0; w.f <= std::min({i, L, OMEGA - 1}); w.f++)
                                    for (w.b = 0; w.b < choices && w.b <= len - j; w.b++) mark(bits, w, found[t]);
                            }
                            k--; continue;
                        }
                        int bad = 0; for (int m = 0; m < k; m++) if (conflict[k] >> m & 1) bad |= 1 << s.col[m];
                        int c = next[k], top = std::min(used[k] + 1, K);
                        while (c < top && (bad >> c & 1)) c++;
                        if (c >= top) { k--; continue; }
                        next[k] = c + 1; s.col[k] = c;
                        used[k + 1] = std::max(used[k], c + 1);
                        seen[k + 1] = seen[k] | ((k >= from && k < to) ? 1 << c : 0);
                        int left = to - std::max(k + 1, from);     // segments of the insert still to colour
                        if (K - __builtin_popcount(seen[k + 1]) > std::max(left, 0)) continue;
                        k++; next[k] = 0;
                    }
                }
            }
        });
    }
    auto gather = [&](List& into) { for (auto& f : found) { into.insert(into.end(), f.begin(), f.end()); List().swap(f); } };
    if (!resumed) { gather(layer); printf("  generated (%llu), immediate wins: %zu states up to mirror, %.1fs\n", (unsigned long long)boards.load(), layer.size(), secs()); }
    fflush(stdout);

    // 2. Backward propagation. Round k holds the states from which Builder needs exactly k
    //    inserts; reductions are free, so their parents join the same round first.
    int round = 1, start_won = 0;
    if (resumed) { round = (int)head[1]; start_won = (int)head[2]; }
    for (; !layer.empty(); round++) {
        double at = secs(); now_round = round;
        for (size_t done = 0; done < layer.size();) {
            size_t from = done; done = layer.size();
            parallel(done - from, 256, [&](int t, u64 a, u64 b) {
                for (u64 x = a; x < b; x++) { State s = state_of(layer[from + x]); front_parents(s, found[t]); front_parents(mirror(s), found[t]); }
            });
            gather(layer);
        }
        if (won_set.full || fresh_set.full) break;
        if (!start_won && won(0)) start_won = round;
        if (round == last_round) { printf("  stopping after round %d: %zu states up to mirror\n", round, layer.size()); break; }
        if (start_won && !all_wins) { printf("  the empty board wins in round %d, stopping\n", round); break; }
        parallel(layer.size(), 64, [&](int t, u64 a, u64 b) {
            for (u64 x = a; x < b; x++) { State s = state_of(layer[x]); insert_parents(s, found[t]); full_front_parents(s, found[t]); full_front_parents(mirror(s), found[t]); }
        });
        size_t size = layer.size();
        layer.clear(); gather(layer);
        parallel(layer.size(), 4096, [&](int, u64 a, u64 b) { for (u64 x = a; x < b; x++) { u64 y = rank_of(mirror(state_of(layer[x]))); if (level) level[layer[x]] = level[y] = round + 1; set_won(layer[x]); set_won(y); } });
        printf("  %2d inserts: %zu winning states up to mirror, %.1fs\n", round, size, secs() - at); fflush(stdout);
        if (won_set.full || fresh_set.full) break;
    }
    u64 wins = won_set.count.load();
    bool cut = won_set.full || fresh_set.full || (!start_won && round == last_round && !layer.empty());   // backward rounds incomplete
    if (won_set.full || fresh_set.full) printf("  TABLE FULL in round %d: the backward rounds are incomplete (every stored win is still a win)\n", round);
    printf("omega=%d C=%d N=%d: Builder %s", OMEGA, K + 1, N, start_won ? "WINS" : cut ? "UNDECIDED after the backward rounds" : "LOSES");
    if (start_won) printf(" in %d inserts", start_won);
    printf(" | winning states: %llu of %llu | %.1fs\n", (unsigned long long)wins, (unsigned long long)total, secs());
    u64 per[MAXN + 1] = {};
    for (u64 at = 0; at <= won_set.mask; at++) { u64 v = won_set.tab[at].load() & Sparse::LOW; if (v) { int n = 1; while (v - 1 >= base_[n + 1]) n++; per[n]++; } }
    for (int n = 0; n < N; n++) if (per[n]) printf("  %2d segments: %llu of %llu states win\n", n, (unsigned long long)per[n], (unsigned long long)size_[n]);
    fflush(stdout);
    std::string out_file; for (int i = 5; i < argc; i++) if (std::string(argv[i]).rfind("strategy=", 0) == 0) out_file = argv[i] + 9;
    int fwd = 0, flg = 28; for (int i = 5; i < argc; i++) { if (std::string(argv[i]).rfind("fwd=", 0) == 0) fwd = atoi(argv[i] + 4); if (std::string(argv[i]).rfind("flg=", 0) == 0) flg = atoi(argv[i] + 4); }
    if (!start_won && !cut) { printf("RESULT: LOSS (Builder cannot force %d colours on board %d; no closing check)\n", K + 1, N); return 0; }
    if (!start_won && !fwd) { printf("RESULT: UNDECIDED (backward rounds incomplete and no forward search asked for; use a larger lg or fwd=D)\n"); return 4; }
    if (!start_won && fwd) {
        fail_set.init(flg); fail_set.limit = 70; won_set.limit = 95; won_set.full = false;
        for (int d = 1; d <= fwd && !start_won; d++) {
            double at = secs(); fwd_stop = false; fwd_nodes = 0; std::atomic<bool> answer{false};
            std::vector<std::thread> pool;
            for (int t = 0; t < THREADS; t++) pool.emplace_back([&, t] {
                rng.x = 88172645463325252ull + 1234567ull * (t + 1) * (d + 1);
                bool w = fsolve(State(), d); if (!fwd_stop.exchange(true)) answer = w;
            });
            for (auto& t : pool) t.join();
            if (answer) start_won = won_set.level(0);
            if (won_set.full) { printf("RESULT: UNDECIDED (table full during the forward search at %d inserts; use a larger lg)\n", d); return 4; }
            printf("  forward, %2d inserts to a known win: %s, %llu positions searched, %llu new wins, %llu failures stored, %.1fs\n", d, answer ? "YES" : "no", (unsigned long long)fwd_nodes.load(), (unsigned long long)fwd_wins.load(), (unsigned long long)fail_set.count.load(), secs() - at); fflush(stdout);
        }
        printf("forward search: Builder %s\n", start_won ? "WINS" : "has no win within this limit"); fflush(stdout);
        if (!start_won) { printf("RESULT: UNDECIDED (no win within %d forward inserts)\n", fwd); return 4; }
    }
    printf("RESULT: WIN (Builder forces %d colours with cliques of %d on board %d)\n", K + 1, OMEGA, N); fflush(stdout);
    if (out_file.empty()) return 0;
    u64 max_lines = 50000000; for (int i = 5; i < argc; i++) if (std::string(argv[i]).rfind("maxlines=", 0) == 0) max_lines = strtoull(argv[i] + 9, nullptr, 10);
    // A strategy file: from the empty board, one move per position. A drop must not raise the level,
    // an insert must lower it for every answer. Full boards have the level of their better drop.
    auto level_of = [&](const State& t) -> int {
        if (t.n < N) return won_set.level(rank_of(t));
        int a = won_set.level(rank_of(drop_first(t))), b = won_set.level(rank_of(drop_last(t)));
        return !a ? b : !b ? a : std::min(a, b);
    };
    auto text = [&](const State& t) {
        std::string r; int len = 2 * t.n, a = 0, z = 0, name[17], used = 0; std::fill(name, name + 17, -1);
        for (int p = 0; p <= len; p++) {
            if (p == t.f) r += '[';
            if (p == len - t.b) r += ']';
            if (p == len) break;
            if (t.word >> p & 1) { int c = t.col[a++]; if (name[c] < 0) name[c] = used++; r += char('A' + name[c]); }
            else r += char('a' + name[t.col[z++]]);
        }
        return r;
    };
    FILE* out = fopen(out_file.c_str(), "w"); fprintf(out, "%d %d\n", OMEGA, K + 1);
    Sparse done; int dlg = 16; while (((u64)1 << dlg) < won_set.count.load() * 2 + 1024) dlg++; done.init(std::min(dlg, 31));
    std::vector<State> queue; queue.push_back(State()); done.add(0, 1);
    u64 n_ins = 0, n_drop = 0; int deepest = 0;
    auto want = [&](const State& t) { if (done.add(canonical(t), 1)) queue.push_back(t); };
    for (size_t q = 0; q < queue.size(); q++) {
        if (queue.size() > max_lines) { fclose(out); remove(out_file.c_str()); printf("STRATEGY NOT WRITTEN: more than %llu positions (the win stands; raise maxlines=)\n", (unsigned long long)max_lines); return 5; }
        State s = queue[q]; int l = level_of(s); deepest = std::max(deepest, l);
        if (!l) { printf("no level for %s\n", text(s).c_str()); return 1; }
        if (s.n > 0) {
            State a = drop_first(s), b = drop_last(s); int la = won_set.level(rank_of(a)), lb = won_set.level(rank_of(b));
            bool ua = la && la <= l, ub = lb && lb <= l;
            if (ua || ub) {
                bool first = ua && (!ub || la <= lb);
                fprintf(out, "%s %c\n", text(s).c_str(), first ? '>' : '<'); n_drop++; want(first ? a : b); continue;
            }
        }
        int len = 2 * s.n, hi = len - s.b, st[2 * MAXN + 2]; st[0] = 0; bool found_move = false;
        for (int p = 0; p < len; p++) st[p + 1] = st[p] + (s.word >> p & 1);
        int used = 0; for (int i = 0; i < s.n; i++) used |= 1 << s.col[i];
        for (int i = s.f; i <= hi && !found_move; i++) {
            int rank = st[i];
            for (int j = i; j <= hi && !found_move; j++) {
                int ends = j - st[j];
                if (st[j] - ends >= OMEGA) break;
                if (ends < rank) continue;
                if (ends > rank) break;
                int bad = 0; for (int k = i - st[i]; k < st[j]; k++) bad |= 1 << s.col[k];
                State t; t.n = s.n + 1; t.f = s.f; t.b = s.b;
                t.word = (s.word & ((1u << i) - 1)) | 1u << i | (s.word >> i & ((1u << (j - i)) - 1)) << (i + 1) | (j < 32 ? s.word >> j : 0) << (j + 2);
                for (int k = 0; k < rank; k++) t.col[k] = s.col[k];
                for (int k = rank; k < s.n; k++) t.col[k + 1] = s.col[k];
                bool all = true, fresh = false; std::vector<State> kids;
                for (int c = 0; c < K && all; c++) {
                    if (bad >> c & 1) continue;
                    if (!(used >> c & 1)) { if (fresh) continue; fresh = true; }
                    t.col[rank] = c; int v = level_of(t);
                    all = v && v < l; kids.push_back(t);
                }
                if (!all) continue;
                found_move = true; fprintf(out, "%s %d %d\n", text(s).c_str(), i, j); n_ins++;
                for (auto& k : kids) want(k);
            }
        }
        if (!found_move) { printf("no move for %s, level %d\n", text(s).c_str(), l); return 1; }
    }
    fclose(out);
    printf("STRATEGY WRITTEN %s: %zu positions, %llu inserts and %llu drops\n", out_file.c_str(), queue.size(), (unsigned long long)n_ins, (unsigned long long)n_drop);
}
