// Backward solver for large boards of the bounded on-line proper interval colouring game.
// It answers one question: can Builder force C colours on a board of N intervals?
// Same game and same moves as retro.cpp, with four changes that save memory and time:
//   * one bit array instead of two. There are no rounds: a position that turns out to be won is
//     marked at once and put on a work list, until nothing is left to do. The set that comes
//     out is the same least fixpoint, but the number of inserts of a win is not known.
//   * a position whose back limit is larger than its front limit is stored as its mirror image;
//   * "peaks=P" stores only boards with at most P maximal cliques. Builder then has fewer
//     positions to use, so a win is a real win, but a loss says nothing about other boards;
//   * the immediate wins are generated directly (from retro_fast.cpp).
//
//   usage: big <omega> <C> <N> <threads> [peaks=P] [check] [count] [state=FILE] [every=MINUTES]
//     check  after a loss: apply the winning rule to every unmarked position (a proof of the loss)
//     count  print the number of won positions per number of intervals, as retro.cpp does
//     state  save the work in this file every so many minutes (default 30) and go on from it
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
using u64 = uint64_t;

static int OMEGA, K, N, THREADS, PEAKS;    // K = C - 1 colours for the Algorithm
static constexpr int MAXN = 15;

// n segments in order; bit p of word = 1 when event p is a left end; f (b) = events outside
// the front (back) limit. Colours may have any names below K.
struct State { int n = 0, f = 0, b = 0; uint32_t word = 0; uint8_t col[MAXN + 1] = {}; };

// tail_[f][r][h][u][q][e]: ways to finish a board and pick a back limit of at most f, with r left
// ends still to come, h segments open, u colours used and q more cliques allowed. e = 1 when the
// last event was a left end.
static u64 tail_[8][MAXN + 1][9][17][MAXN + 1][2];
static u64 none_;                          // number given to boards with too many cliques; never won
static u64 first_[MAXN + 1][9][8];         // start of the block "n segments, first run = L, front limit = f"
static u64 base_[MAXN + 2];                // first index of the states with n segments

static void build_tables() {
    for (int f = 0; f < OMEGA; f++) {
        for (int h = 0; h <= OMEGA; h++) for (int u = 0; u <= K; u++) for (int q = 0; q <= PEAKS; q++) for (int e = 0; e < 2; e++) tail_[f][0][h][u][q][e] = std::min({h, OMEGA - 1, f}) + 1;
        for (int r = 1; r <= N; r++) for (int h = 0; h <= OMEGA; h++) for (int u = h; u <= K; u++) for (int q = 0; q <= PEAKS; q++) for (int e = 0; e < 2; e++) {
            u64 w = h > 0 ? tail_[f][r][h - 1][u][q][0] : 0;
            if (h < OMEGA && (e || q)) {
                int q2 = e ? q : q - 1;
                w += (u64)(u - h) * tail_[f][r - 1][h + 1][u][q2][1];
                if (u < K) w += tail_[f][r - 1][h + 1][u + 1][q2][1];
            }
            tail_[f][r][h][u][q][e] = w;
        }
    }
    base_[0] = 0; base_[1] = 1;
    for (int n = 1; n <= N; n++) {
        u64 at = 0;
        for (int L = 1; L <= std::min({n, OMEGA, K}); L++) for (int f = 0; f <= std::min(L, OMEGA - 1); f++) {
            first_[n][L][f] = at;
            at += n == L ? tail_[f][0][L][L][0][1] : tail_[f][n - L][L - 1][L][PEAKS - 1][0];
        }
        base_[n + 1] = base_[n] + at;
    }
}
static State mirror(const State& s);
static u64 rank_of(const State& given) {
    if (given.n == 0) return 0;
    if (__builtin_popcount(given.word & ~(given.word >> 1)) > PEAKS) return none_;
    if (given.f < given.b) return rank_of(mirror(given));
    const State& s = given; const auto& tail = tail_[s.f];
    int L = __builtin_ctz(~s.word), q = PEAKS - 1, e = 0;
    int8_t name[16]; std::fill(name, name + 16, -1);
    uint32_t open = 0; int used = 0;
    for (int i = 0; i < L; i++) { name[s.col[i]] = used; open |= 1u << used++; }
    u64 at = base_[s.n] + first_[s.n][L][s.f];
    int left = s.n - L;
    if (left == 0) return at + s.b;
    open &= ~1u;                                       // the first right end closes segment 0
    int h = L - 1, i = L, closed = 1;
    for (int p = L + 1;; p++) {
        if (!(s.word >> p & 1)) { open &= ~(1u << name[s.col[closed++]]); h--; e = 0; continue; }
        if (h > 0) at += tail[left][h - 1][used][q][0];      // everything that puts a right end here
        if (!e) q--;
        e = 1;
        int c = name[s.col[i]];
        if (c < 0) {
            at += (u64)(used - h) * tail[left - 1][h + 1][used][q][1];
            name[s.col[i]] = c = used++;
        } else at += (u64)__builtin_popcount(~open & ((1u << c) - 1)) * tail[left - 1][h + 1][used][q][1];
        open |= 1u << c; h++; i++;
        if (--left == 0) return at + s.b;
    }
}
static State state_of(u64 at) {
    State s;
    if (at == 0) return s;
    int n = 1; while (at >= base_[n + 1]) n++;
    at -= base_[n]; s.n = n;
    int L = std::min({n, OMEGA, K}); while (at < first_[n][L][0]) L--;
    s.f = std::min(L, OMEGA - 1); while (at < first_[n][L][s.f]) s.f--;
    at -= first_[n][L][s.f]; const auto& tail = tail_[s.f];
    uint32_t open = 0; int used = 0;
    for (int i = 0; i < L; i++) { s.word |= 1u << i; s.col[i] = used; open |= 1u << used++; }
    int left = n - L;
    if (left == 0) { s.b = (int)at; return s; }
    open &= ~1u;
    int h = L - 1, i = L, closed = 1, q = PEAKS - 1, e = 0;
    for (int p = L + 1;; p++) {
        u64 down = h > 0 ? tail[left][h - 1][used][q][0] : 0;
        if (at < down) { open &= ~(1u << s.col[closed++]); h--; e = 0; continue; }
        at -= down;
        if (!e) q--;
        e = 1;
        u64 old = tail[left - 1][h + 1][used][q][1];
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

// Huge pages (Linux) save most of the time that random access to large arrays spends on address translation.
static std::atomic<u64>* bit_array(u64 bits_needed) {
    size_t huge = 1 << 21, size = (bits_needed / 64 + 1) * 8 / huge * huge + huge;
    void* p = aligned_alloc(huge, size); if (!p) { fprintf(stderr, "not enough memory\n"); exit(2); }
    madvise(p, size, MADV_HUGEPAGE); memset(p, 0, size); return static_cast<std::atomic<u64>*>(p);
}
static std::atomic<u64>* bits;
static bool won(u64 k) { return bits[k >> 6].load() >> (k & 63) & 1; }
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
static int lead_run(const State& s) { return __builtin_ctz(~s.word); }
static int trail_run(const State& s) { int q = 2 * s.n - 1, r = 0; while (q >= 0 && !(s.word >> q & 1)) { q--; r++; } return r; }

using List = std::vector<u64>;
static std::atomic<bool> start_won{false};
// Marks s and its mirror image. The thread that marks a position first puts it on its work list.
// The two marks and the reads in won() are sequentially consistent: when the last two answers to
// an insert are marked by two threads at once, at least one of them sees both.
static bool mark(const State& s, List& out) {
    u64 x = rank_of(s), y = s.f == s.b ? rank_of(mirror(s)) : x;
    if (x == none_) return false;
    if (x > y) std::swap(x, y);
    u64 bit = 1ull << (x & 63);
    if (bits[x >> 6].load() & bit) return false;
    if (bits[x >> 6].fetch_or(bit) & bit) return false;
    if (y != x) bits[y >> 6].fetch_or(1ull << (y & 63));
    if (x == 0) start_won = true;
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
        if (all) mark(p, out);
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
            for (s.f = 0; s.f <= fmax && s.f + s.b <= 2 * s.n; s.f++) mark(s, out);
        }
    }
}
// t is winning and t.n = N - 1. Every full board s whose front reduction is t wins, whatever its
// front limit f is. Full boards are not stored, so the states with an insert into them are
// examined here. Two facts save work:
//   * a board with front limit f is also won with a smaller f, and that is marked sooner or later;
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
                if (!won(rank_of(other))) break;                    // skipping less is always safe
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
                    if (!all) continue;                 // a larger front limit may be marked already
                    mark(p, out);
                }
            }
        }
    }
}
// Every immediate win on the arrangement "word" of n segments: an insert that meets at least K
// segments, and every colouring that puts all K colours on those segments.
static void immediate_wins(int n, uint32_t word, List& out) {
    State s; s.n = n; s.word = word;
    int len = 2 * n, st[2 * MAXN + 2], lpos[MAXN + 1], rpos[MAXN + 1], na = 0, nz = 0; st[0] = 0;
    for (int p = 0; p < len; p++) { st[p + 1] = st[p] + (s.word >> p & 1); if (s.word >> p & 1) lpos[na++] = p; else rpos[nz++] = p; }
    int L = lead_run(s), T = std::min(trail_run(s), OMEGA - 1);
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
                        for (w.b = 0; w.b <= std::min(T, len - j); w.b++) mark(w, out);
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
// Saves need room for two files, the old one and the new one. This reserves that room for a moment
// and gives it back, so that a full disk or a quota shows up before the work and not after hours.
static bool room_for_saves(const std::string& file, u64 bytes) {
    std::vector<std::string> names = {file + ".room"};
    if (access(file.c_str(), F_OK) != 0) names.push_back(file + ".room2");      // no save yet: room for both
    bool ok = true;
    for (auto& name : names) {
        int fd = open(name.c_str(), O_CREAT | O_WRONLY | O_TRUNC, 0644);
        if (fd < 0 || posix_fallocate(fd, 0, (off_t)bytes) != 0) ok = false;
        if (fd >= 0) close(fd);
        if (!ok) break;
    }
    for (auto& name : names) unlink(name.c_str());
    return ok;
}

static void arrangements(int n, int p, int ups, int open, uint32_t w, std::vector<std::pair<int, uint32_t>>& out) {
    if (p == 2 * n) { if (__builtin_popcount(w & ~(w >> 1)) <= PEAKS) out.push_back({n, w}); return; }
    if (ups < n && open < OMEGA) arrangements(n, p + 1, ups + 1, open + 1, w | 1u << p, out);
    if (open > 0) arrangements(n, p + 1, ups, open - 1, w, out);
}
template <class F> static void parallel(u64 n, u64 step, F f) {
    std::atomic<u64> next{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < THREADS; t++) pool.emplace_back([&] { for (u64 a; (a = next.fetch_add(step)) < n;) f(a, std::min(n, a + step)); });
    for (auto& t : pool) t.join();
}

// The work: arrangements that have not been scanned yet, and won positions whose parents have not
// been examined. Threads keep a list of their own and share the rest here.
static std::mutex lock; static std::condition_variable wake;
static std::vector<List> shared; static std::vector<std::pair<int, uint32_t>> words; static size_t next_word = 0;
static int idle = 0, parked = 0, alive = 0; static bool finished = false; static std::atomic<bool> pause_all{false};
static std::atomic<int> hungry{0};
static std::atomic<u64> examined{0};
static constexpr size_t PIECE = 2048;

static void worker() {
    List mine, piece; u64 count = 0;
    for (;;) {
        if (start_won || pause_all) {
            std::unique_lock<std::mutex> hold(lock);
            if (!mine.empty()) { shared.push_back(std::move(mine)); mine = List(); }
            if (start_won) { finished = true; wake.notify_all(); }
            if (finished) break;
            parked++; wake.notify_all(); wake.wait(hold, [] { return !pause_all || finished; }); parked--; wake.notify_all();
            continue;
        }
        if (mine.empty()) {
            std::unique_lock<std::mutex> hold(lock);
            if (finished) break;
            if (!shared.empty()) { mine = std::move(shared.back()); shared.pop_back(); }
            else if (next_word < words.size()) { auto w = words[next_word++]; hold.unlock(); immediate_wins(w.first, w.second, mine); }
            else {
                if (++idle == alive) { finished = true; wake.notify_all(); break; }
                hungry++; wake.wait(hold, [] { return finished || !shared.empty() || pause_all; }); hungry--; idle--;
            }
            continue;
        }
        if (mine.size() > PIECE * 64 || (mine.size() > 1 && hungry > 0)) {      // give the older half away
            size_t half = std::min(mine.size() / 2, PIECE * 32);
            piece.assign(mine.begin(), mine.begin() + half); mine.erase(mine.begin(), mine.begin() + half);
            std::lock_guard<std::mutex> hold(lock); shared.push_back(std::move(piece)); piece = List(); wake.notify_one();
        }
        for (int z = 0; z < 64 && !mine.empty(); z++) {
            State s = state_of(mine.back()); mine.pop_back(); State m = mirror(s);
            front_parents(s, mine); front_parents(m, mine);
            insert_parents(s, mine); full_front_parents(s, mine); full_front_parents(m, mine);
            count++;
        }
        if (count >= 4096) { examined += count; count = 0; }
    }
    examined += count;
    std::lock_guard<std::mutex> hold(lock); alive--; wake.notify_all();
}

int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: big <omega> <C> <N> <threads> [peaks=P] [check] [count] [state=FILE] [every=MINUTES]\n"); return 2; }
    OMEGA = atoi(argv[1]); K = atoi(argv[2]) - 1; N = atoi(argv[3]); THREADS = atoi(argv[4]); PEAKS = N;
    bool check = false, count = false; std::string file; double every = 30;
    for (int i = 5; i < argc; i++) {
        std::string a = argv[i];
        if (a == "check") check = true; else if (a == "count") count = true;
        else if (a.rfind("peaks=", 0) == 0) PEAKS = std::min(N, atoi(argv[i] + 6));
        else if (a.rfind("state=", 0) == 0) file = a.substr(6);
        else if (a.rfind("every=", 0) == 0) every = atof(argv[i] + 6);
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 2; }
    }
    if (OMEGA < 2 || OMEGA > 7 || K < 1 || K > 14 || N < 2 || N > 15 || PEAKS < 1 || THREADS < 1) { fprintf(stderr, "out of range\n"); return 2; }
    auto t0 = std::chrono::steady_clock::now();
    auto secs = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    build_tables();
    u64 total = base_[N], cells = total / 64 + 1; none_ = total;
    printf("omega=%d C=%d N=%d, at most %d cliques: %llu stored positions, %.1f GB\n", OMEGA, K + 1, N, PEAKS, (unsigned long long)total, total / 8e9); fflush(stdout);
    if (!file.empty() && !room_for_saves(file, cells * 8 + (64 << 20))) {
        fprintf(stderr, "no room for the saves: %s needs 2 x %.1f GB. Choose another place for state=, or leave it out\n", file.c_str(), cells * 8 / 1e9); return 2;
    }
    bits = bit_array(total);
    for (int n = K; n < N; n++) arrangements(n, 0, 0, 0, 0, words);
    // larger boards first: they are the slowest, and most of the work starts there
    std::reverse(words.begin(), words.end());
    u64 head[4] = {};                                   // positions, next arrangement, open positions, peaks
    if (FILE* in = file.empty() ? nullptr : fopen(file.c_str(), "rb")) {
        bool ok = fread(head, 8, 4, in) == 4 && head[0] == total && head[3] == (u64)PEAKS && fread(bits, 8, cells, in) == cells;
        for (u64 left = ok ? head[2] : 0; ok && left;) { List l(std::min<u64>(left, 1 << 16)); ok = fread(l.data(), 8, l.size(), in) == l.size(); left -= l.size(); shared.push_back(std::move(l)); }
        fclose(in); if (!ok) { fprintf(stderr, "cannot go on from %s\n", file.c_str()); return 2; }
        next_word = head[1]; printf("  going on from %s: %llu open positions\n", file.c_str(), (unsigned long long)head[2]);
    }
    alive = THREADS; std::vector<std::thread> pool; for (int t = 0; t < THREADS; t++) pool.emplace_back(worker);
    double saved = secs();
    for (std::unique_lock<std::mutex> hold(lock); alive;) {
        wake.wait_for(hold, std::chrono::seconds(60), [] { return alive == 0; });
        if (!alive) break;
        if (secs() - saved < every * 60) continue;
        u64 open = 0;
        if (!file.empty()) {
            pause_all = true; wake.notify_all(); wake.wait(hold, [] { return parked == alive || finished; });
            if (finished) { pause_all = false; wake.notify_all(); continue; }
            for (auto& l : shared) open += l.size();
            std::string next = file + ".new"; FILE* o = fopen(next.c_str(), "wb"); u64 h[4] = {total, next_word, open, (u64)PEAKS};
            bool ok = o && fwrite(h, 8, 4, o) == 4 && fwrite(bits, 8, cells, o) == cells;
            for (auto& l : shared) ok = ok && fwrite(l.data(), 8, l.size(), o) == l.size();
            if (o && fclose(o)) ok = false;
            if (!ok || rename(next.c_str(), file.c_str())) fprintf(stderr, "could not write %s\n", file.c_str());
            pause_all = false; wake.notify_all(); wake.wait(hold, [] { return parked == 0; });
        }
        saved = secs();
        printf("  %.0f min: %zu of %zu arrangements scanned, %llu won positions examined, %llu waiting\n", secs() / 60, next_word, words.size(), (unsigned long long)examined.load(), (unsigned long long)open); fflush(stdout);
    }
    for (auto& t : pool) t.join();
    printf("omega=%d C=%d N=%d peaks=%d: Builder %s | %llu won positions examined | %.1fs\n", OMEGA, K + 1, N, PEAKS, start_won ? "WINS" : "LOSES", (unsigned long long)examined.load(), secs()); fflush(stdout);
    if (count) {                                        // both orientations, comparable with retro.cpp
        std::vector<std::atomic<u64>> c(MAXN + 1); for (auto& v : c) v = 0;
        parallel(cells, 4096, [&](u64 a, u64 b) {
            u64 mine[MAXN + 1] = {};
            for (u64 x = a; x < b; x++) for (u64 v = bits[x].load(); v; v &= v - 1) { State s = state_of(x * 64 + __builtin_ctzll(v)); mine[s.n] += s.f == s.b ? 1 : 2; }
            for (int n = 0; n <= MAXN; n++) c[n] += mine[n];
        });
        u64 all = 0; for (int n = 0; n < N; n++) { all += c[n]; if (c[n]) printf("  %2d segments: %llu states win\n", n, (unsigned long long)c[n].load()); }
        printf("  winning states: %llu\n", (unsigned long long)all); fflush(stdout);
    }
    if (!check || start_won) return 0;
    std::atomic<u64> broken{0};
    parallel(total, 4096, [&](u64 a, u64 b) { for (u64 x = a; x < b; x++) if (!won(x) && wins_now(state_of(x))) broken++; });
    printf("  trap check: %llu violations, %.1fs -> %s\n", (unsigned long long)broken.load(), secs(), broken ? "FAILED" : "loss PROVED");
}
