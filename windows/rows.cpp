// Builder's smallest wins in the coarse game (rows of groups): the board is a row of groups. A group is a clique of which only the set of colours counts; a wall between two groups has
// room for a number of further intervals that cross it (open = nothing has crossed it yet). Won windows are found round by round, starting with two full groups with all colours.
// Rules, results and test numbers: ROWS.md.
//   g++ -O2 -march=native -std=c++17 -pthread rows.cpp -o rows
//   ./rows <omega> <2 omega - 2> <largest size of a window> [threads=N] [mode=2] [groups=most groups] [show=N] [rounds=N] [time=s] [out=FILE]
// Size of a window: mode=2 (normal) the sum over its inner walls of the sizes of the two groups; mode=1 the number of intervals; mode=0 the number of intervals that its groups lack.
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
#include <map>
#include <set>
#include <unordered_set>
#include <chrono>
#include <thread>
#include <atomic>
typedef uint64_t u64; typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
static double now() { static auto t0 = std::chrono::steady_clock::now(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
static inline int pc(u32 x) { return __builtin_popcount(x); }
static int W, C, N, G = 30, TH = 1; static const int MB = 31;
// a window: s[0], s[n] = what the outer walls must be (0 = anything, W = open), s[i] = room that is needed between group i-1 and group i
struct Win { u8 n = 0; u8 s[MB + 1]; u16 e[MB]; };
static int MODE = 2, SLACK = 1, OWN = 0;                       // how a window is measured: 0 = missing intervals, 1 = intervals, 2 = end points between the first and the last cut
static inline int first_(int g) { return MODE == 0 ? W - 1 - g : MODE == 1 ? g : 0; }
static inline int step_(int last, int g) { return MODE == 0 ? W - 1 - g : MODE == 1 ? g : last + g; }
static int size_of(const Win& w) { int k = first_(pc(w.e[0])); for (int i = 1; i < w.n; i++) k += step_(pc(w.e[i - 1]), pc(w.e[i])); return k; }
static void norm(Win& t) { u32 inc[16]; for (int c = 0; c < C; c++) { inc[c] = 0; for (int i = 0; i < t.n; i++) if (t.e[i] >> c & 1) inc[c] |= 1u << (MB - 1 - i); } std::sort(inc, inc + C, [](u32 a, u32 b) { return a > b; }); for (int i = 0; i < t.n; i++) { t.e[i] = 0; for (int c = 0; c < C; c++) if (inc[c] >> (MB - 1 - i) & 1) t.e[i] |= (u16)(1u << c); } }
static Win mirror(const Win& s) { Win r; r.n = s.n; for (int i = 0; i < s.n; i++) r.e[i] = s.e[s.n - 1 - i]; for (int i = 0; i <= s.n; i++) r.s[i] = s.s[s.n - i]; norm(r); return r; }
static int cmp(const Win& a, const Win& b) { if (a.n != b.n) return (int)a.n - b.n; for (int i = 0; i < a.n; i++) if (a.e[i] != b.e[i]) return (int)a.e[i] - b.e[i]; for (int i = 0; i <= a.n; i++) if (a.s[i] != b.s[i]) return (int)a.s[i] - b.s[i]; return 0; }
static void canon(Win& s) { norm(s); const Win r = mirror(s); if (cmp(r, s) < 0) s = r; }
struct Less { bool operator()(const Win& a, const Win& b) const { return cmp(a, b) < 0; } };
static std::string show(const Win& s) { std::string t; for (int i = 0; i <= s.n; i++) { t += s.s[i] == W ? " | " : s.s[i] == 0 ? " # " : " -" + std::to_string(s.s[i]) + "- "; if (i < s.n) for (int c = 0; c < C; c++) if (s.e[i] >> c & 1) t += (char)('A' + c); } return t; }
static inline u64 mum(u64 a, u64 b) { const __uint128_t r = (__uint128_t)a * b; return (u64)r ^ (u64)(r >> 64); }
// ---------------------------------------------------------------- the known windows as a tree. A group is written as the number of colours it takes from every class; a class = colours that were in the same groups so far, in a fixed order
struct Edge { u64 v; u32 to; u8 s, size; }; struct Node { std::vector<Edge> e; u8 term = 0; u8 rest = 250; };      // term: 1 = a window ends here, 2 = one ends here if the next wall is open; rest = missing intervals to the end, at least
static inline int cnt(u64 v) { int k = 0; for (; v; v >>= 4) k += v & 15; return k; }
struct Tree { std::vector<Node> p; Tree() { p.resize(1); }
    u32 child(u32 x, int s, u64 v) { for (auto& e : p[x].e) if (e.s == s && e.v == v) return e.to; p.push_back(Node()); p[x].e.push_back(Edge{v, (u32)p.size() - 1, (u8)s, (u8)cnt(v)}); return (u32)p.size() - 1; }
    void add_(const Win& w) { std::vector<u32> cl{(1u << C) - 1}; u32 x = 0; int k = size_of(w); p[0].rest = (u8)std::min((int)p[0].rest, k); for (int i = 0; i < w.n; i++) { u64 v = 0; std::vector<u32> nc; for (size_t j = 0; j < cl.size(); j++) { const u32 in = cl[j] & w.e[i], out = cl[j] & ~(u32)w.e[i]; v |= (u64)pc(in) << 4 * j; if (in) nc.push_back(in); if (out) nc.push_back(out); } x = child(x, w.s[i], v); cl = nc; k -= i ? step_(pc(w.e[i - 1]), pc(w.e[i])) : first_(pc(w.e[0])); p[x].rest = (u8)std::min((int)p[x].rest, k); } p[x].term |= w.s[w.n] == W ? 2 : 1; if (w.s[w.n] != W) p[x].rest = 0; }
    void add(const Win& w) { add_(w); add_(mirror(w)); }
    void sort() { for (auto& n : p) std::sort(n.e.begin(), n.e.end(), [](const Edge& a, const Edge& b) { return a.v != b.v ? a.v < b.v : a.s < b.s; }); } };
static Tree T, F;                                               // all but the new ones; the new ones
struct Cls { u8 n = 1; u8 z[14] = {0}; u16 last = 0; };          // classes of the colours of the board: sizes, and which are in the last group
struct Match { u32 x; u8 wc, lead, fresh; u64 map; bool operator<(const Match& o) const { if (x != o.x) return x < o.x; if (map != o.map) return map < o.map; if (wc != o.wc) return wc < o.wc; if (fresh != o.fresh) return fresh < o.fresh; return lead < o.lead; } bool operator==(const Match& o) const { return x == o.x && map == o.map && wc == o.wc && lead == o.lead && fresh == o.fresh; } };
static inline const Node& node(const Match& m) { return m.fresh ? F.p[m.x] : T.p[m.x]; }
struct Split { Cls c; signed char in[14], out[14]; };
static inline int at(u64 v, int j) { return (int)(v >> 4 * j & 15); }
static Split split(const Cls& a, u64 g) { Split r; r.c.n = 0; r.c.last = 0; for (int j = 0; j < a.n; j++) { const int i = at(g, j), o = a.z[j] - i; r.in[j] = r.out[j] = -1; if (i) r.in[j] = (signed char)r.c.n, r.c.last |= (u16)(1u << r.c.n), r.c.z[r.c.n++] = (u8)i; if (o) r.out[j] = (signed char)r.c.n, r.c.z[r.c.n++] = (u8)o; } return r; }
static u64 vec(const Cls& a, const Match& m, int q, bool cv, bool cw, u64 g, const Split& sp, u64& map, int& wc) {
    int in[16] = {0}, tot[16] = {0}; for (int j = 0; j < a.n; j++) { const int w = at(m.map, j), me = j == q; in[w] += at(g, j) - (me && cv); tot[w] += a.z[j] - me; } if (q >= 0) tot[m.wc]++, in[m.wc] += cw;
    int ii[16], oi[16], k = 0; u64 v = 0; for (int w = 0; w < 16; w++) { ii[w] = oi[w] = 0; if (!tot[w]) continue; v |= (u64)in[w] << 4 * w; if (in[w]) ii[w] = k++; if (tot[w] > in[w]) oi[w] = k++; }
    map = 0; for (int j = 0; j < a.n; j++) { const int w = at(m.map, j); const bool me = j == q; if (sp.in[j] >= 0 && at(g, j) > (me && cv)) map |= (u64)ii[w] << 4 * sp.in[j]; if (sp.out[j] >= 0 && a.z[j] - at(g, j) > (me && !cv)) map |= (u64)oi[w] << 4 * sp.out[j]; } wc = q >= 0 ? (cw ? ii[m.wc] : oi[m.wc]) : 0; return v; }
static u64 own(const Cls& a, const Match& m, int q, u64& map, int& wc) { int tot[16] = {0}; for (int j = 0; j < a.n; j++) tot[at(m.map, j)] += a.z[j] - (j == q); tot[m.wc]++; int ii = 0, oi[16], k = 0; for (int w = 0; w < 16; w++) { oi[w] = 0; if (!tot[w]) continue; if (w == m.wc) ii = k++; if (tot[w] > (w == m.wc)) oi[w] = k++; } map = 0; for (int j = 0; j < a.n; j++) if (a.z[j] > (j == q)) map |= (u64)oi[at(m.map, j)] << 4 * j; wc = ii; return (u64)1 << 4 * m.wc; }
static inline void follow(const Match& m, int room, u64 v, u64 map, int wc, int left, std::vector<Match>& out) { const std::vector<Edge>& E = node(m).e; size_t lo = 0, hi = E.size(); while (lo < hi) { const size_t k = (lo + hi) / 2; if (E[k].v < v) lo = k + 1; else hi = k; } for (; lo < E.size() && E[lo].v == v && E[lo].s <= room; lo++) { const Match r{E[lo].to, (u8)wc, m.lead, m.fresh, map}; if (node(r).rest <= left) out.push_back(r); } }
struct Cand { int q; std::vector<Match> m; bool done = false, fresh = false, lead = false; };
static bool finish(Cand& c, bool open) { bool any = false, old = false, non = false; for (auto& m : c.m) { const int t = node(m).term; if ((t & 1) || (open && (t & 2))) any = true, old |= !m.fresh, non |= !m.lead; } if (any) c.done = true, c.fresh = !old, c.lead = !non, c.m.clear(); return any; }
struct Step { u8 s; u64 v; };
struct Board { int n = 0; Step v[MB]; int size = 0; Cls c; std::vector<Match> p; };     // the board so far and the matches of the board itself
static Win win_of(const Board& b, int ro) { Win w; w.n = (u8)b.n; std::vector<u32> cl{(1u << C) - 1}; for (int i = 0; i < b.n; i++) { u32 g = 0; std::vector<u32> nc; for (size_t j = 0; j < cl.size(); j++) { u32 in = 0, r = cl[j]; for (int k = at(b.v[i].v, (int)j); k--;) in |= r & -r, r &= r - 1; g |= in; if (in) nc.push_back(in); if (r) nc.push_back(r); } w.s[i] = b.v[i].s; w.e[i] = (u16)g; cl = nc; } w.s[w.n] = (u8)ro; canon(w); return w; }
static bool closed_hit(const std::vector<Match>& p, bool open) { for (auto& m : p) { const int t = node(m).term; if ((t & 1) || (open && (t & 2))) return true; } return false; }
static double LIMIT = 1e9; static std::atomic<bool> late{false};
struct Task { Board before, b; int s0; };
struct Worker {
    std::set<Win, Less> found; std::unordered_set<u64> dead; u64 tried = 0, saved = 0; std::vector<std::vector<Cand>> pool;
    static Match start(int f, bool lead) { return Match{0, 0, (u8)lead, (u8)f, 0}; }
    static int cost(const Board& b, int g) { return b.size + (b.n ? step_(cnt(b.v[b.n - 1].v), g) : first_(g)); }
    static void grow(const Board& b, int s, u64 g, const Split& sp, std::vector<Match>& out, int more = 0) { out.clear(); u64 map; int wc; const int left = N - cost(b, cnt(g)) + more; for (auto& m : b.p) { const u64 v = vec(b.c, m, -1, false, false, g, sp, map, wc); follow(m, s, v, map, wc, left, out); } for (int f = 0; f < 2; f++) { const Match a = start(f, b.n == 0); const u64 v = vec(b.c, a, -1, false, false, g, sp, map, wc); follow(a, s, v, map, wc, left, out); } }
    // all next groups that fit a match: numbers of colours from the classes of the board. c is a colour of class q, in the group of the board (cv), of the board with the insert (cw)
    static void sets(const Cls& a, const Match& m, int q, bool cv, bool cw, u64 v, std::vector<u64>& out) {
        out.assign(1, 0); int need[16]; for (int w = 0; w < 16; w++) need[w] = at(v, w); if (q >= 0) { if (need[m.wc] < cw) { out.clear(); return; } need[m.wc] -= cw; }
        for (int w = 0; w < 16; w++) { std::vector<std::pair<u64, int>> cur; for (u64 x : out) cur.push_back({x, need[w]}); for (int j = 0; j < a.n; j++) { const int n = a.z[j] - (j == q); if (at(m.map, j) != w || (!n && !(j == q && cv))) continue; std::vector<std::pair<u64, int>> nx; for (auto& x : cur) for (int k = 0; k <= n && k <= x.second; k++) nx.push_back({x.first + ((u64)(k + (j == q && cv)) << 4 * j), x.second - k}); cur.swap(nx); } out.clear(); for (auto& x : cur) if (!x.second) out.push_back(x.first); }
        if (q >= 0 && cv) for (auto& x : out) if (!at(x, q)) x += (u64)1 << 4 * q; }
    void emit(const Board& b, int ro) { found.insert(win_of(b, ro)); }
    bool right(const Board& b, std::vector<Cand>& cs, bool open) {
        if ((++tried & 255) == 0 && now() > LIMIT) late = true; if (late) return true; bool all = true, fresh = false, lead = false; const int left = N - b.size + SLACK; for (auto& c : cs) all &= c.done, fresh |= c.done && c.fresh, lead |= c.done && c.lead;
        if (!fresh || !lead) { bool f = fresh, l = lead; for (auto& c : cs) for (auto& m : c.m) f |= m.fresh, l |= m.lead; if (!f || !l) return false; }
        if (all) { emit(b, open ? W : 0); return true; }
        bool some = false; { bool ok = true, fr = fresh, le = lead; for (auto& c : cs) if (!c.done) { bool any = false, old = false, non = false; for (auto& m : c.m) if (node(m).term & 2) any = true, old |= !m.fresh, non |= !m.lead; ok &= any; fr |= any && !old; le |= any && !non; } if (ok && fr && le) { if (!closed_hit(b.p, true)) emit(b, W), some = true; return true; } }
        if (b.n >= G) return false; const Cand* best = nullptr; for (auto& c : cs) if (!c.done && (!best || c.m.size() < best->m.size())) best = &c;
        u64 h = 0x9e3779b97f4a7c15ull; auto add = [&](u64 x) { h = mum(h ^ x, 0xe7037ed1a0b428dbull); }; add((u64)left << 32 | (u64)open << 24 | b.c.last); u64 z = 0; for (int j = 0; j < b.c.n; j++) z = z << 4 | b.c.z[j]; add(z); for (auto& m : b.p) { add((u64)m.x << 3 | m.fresh); add(m.map); } for (auto& c : cs) { add(0x77000000ull | c.q << 4 | c.done << 2 | c.fresh << 1 | c.lead); for (auto& m : c.m) { add((u64)m.x << 16 | m.wc << 4 | m.lead << 1 | m.fresh); add(m.map); } }
        if (dead.count(h)) { saved++; return false; }
        std::vector<std::pair<int, u64>> next; std::vector<u64> gs; for (auto& m : best->m) for (auto& e : node(m).e) { if (e.s >= W && !open && false) continue; if (node(Match{e.to, 0, 0, m.fresh, 0}).rest > left) continue; for (int in = 0; in < 2; in++) { if (in && !at(e.v, m.wc)) continue; sets(b.c, m, best->q, in, in, e.v, gs); for (u64 g : gs) next.push_back({open ? W : (int)e.s, g}); } }
        std::sort(next.begin(), next.end()); next.erase(std::unique(next.begin(), next.end()), next.end());
        for (auto& nx : next) { const int s = nx.first; const u64 g = nx.second; const int ng = cnt(g); if (!g || ng > W - 1 || cost(b, ng) > N) continue; bool bad = false; for (int j = 0; j < b.c.n; j++) bad |= at(g, j) > b.c.z[j] || (s < W && (b.c.last >> j & 1) && at(g, j)); if (bad) continue; if (s == W && closed_hit(b.p, true)) continue;
            Board d; d.n = b.n; memcpy(d.v, b.v, sizeof(Step) * b.n); d.v[d.n++] = Step{(u8)s, g}; d.size = cost(b, ng); const Split sp = split(b.c, g); d.c = sp.c; grow(b, s, g, sp, d.p); if (closed_hit(d.p, false)) continue; const int l2 = N - d.size + SLACK;
            std::vector<Cand> nc; bool ok = true; for (auto& c0 : cs) { Cand c; c.q = c0.q; c.done = c0.done; c.fresh = c0.fresh; c.lead = c0.lead; if (!c.done && s == W) { Cand t = c0; if (finish(t, true)) c.done = true, c.fresh = t.fresh, c.lead = t.lead; } for (int in = 0; in < 2 && ok; in++) { const int q = in ? sp.in[c.q] : sp.out[c.q]; if (q < 0) continue; Cand x; x.q = q; if (c.done) { x.done = true; x.fresh = c.fresh; x.lead = c.lead; nc.push_back(std::move(x)); continue; } u64 map; int wc; for (auto& m : c0.m) { const u64 v = vec(b.c, m, c.q, in, in, g, sp, map, wc); follow(m, s, v, map, wc, l2, x.m); } if (!finish(x, false)) { if (x.m.empty()) ok = false; std::sort(x.m.begin(), x.m.end()); x.m.erase(std::unique(x.m.begin(), x.m.end()), x.m.end()); } nc.push_back(std::move(x)); } if (!ok) break; }
            if (ok) some |= right(d, nc, false); }
        if (!some && !late) dead.insert(h); return some;
    }
    void move_here(const Board& before, int s0, const Board& b) {
        const u64 X = b.v[b.n - 1].v; const int nx = cnt(X), i = b.n, left = N - b.size + SLACK; const Split sp = split(before.c, X); u64 map; int wc; if (nx > W - 1) return;
        std::vector<std::vector<Match>> ml(b.c.n), mr(b.c.n), mid(b.c.n); for (int j = 0; j < before.c.n; j++) { if (sp.out[j] < 0) continue; const int q = sp.out[j]; std::vector<Match> src = before.p; for (int f = 0; f < 2; f++) src.push_back(start(f, before.n == 0)); for (auto m : src) { m.wc = (u8)at(m.map, j); const u64 v = vec(before.c, m, j, false, true, X, sp, map, wc); follow(m, s0, v, map, wc, left, ml[q]); } }
        for (int q = 0; q < b.c.n; q++) for (auto m : b.p) { m.wc = (u8)at(m.map, q); mr[q].push_back(m); } auto inX = [&](int q) { return b.c.last >> q & 1; };
        const bool first = b.n == 1; auto alone = [&](int q, int room, std::vector<Match>& out) { for (auto& m : mr[q]) { const u64 v = own(b.c, m, q, map, wc); follow(m, room, v, map, wc, left, out); } for (int f = 0; f < 2; f++) { const Match m = start(f, first && room < W); const u64 v = own(b.c, m, q, map, wc); follow(m, room == W ? W : 0, v, map, wc, left, out); } };
        if (!closed_hit(b.p, true)) for (int kind = 1; kind <= 2; kind++) { std::vector<Cand> cs; bool ok = true; for (int q = 0; q < b.c.n && ok; q++) { if (kind == 1 && inX(q)) continue; Cand c; c.q = q; if (kind == 1) { c.m = ml[q]; alone(q, W - 1 - nx, c.m); } else alone(q, W, c.m); if (!finish(c, true) && c.m.empty()) ok = false; cs.push_back(std::move(c)); } if (ok && !cs.empty()) right(b, cs, true); }
        if (i >= G) return; std::vector<std::pair<int, u64>> next; std::vector<u64> gs;
        for (int q = 0; q < b.c.n; q++) { if (inX(q)) continue; alone(q, W - 1 - nx, mid[q]);
            for (auto& m : ml[q]) for (auto& e : node(m).e) { if (e.s >= W || e.s > W - 1 - e.size) continue; sets(b.c, m, q, false, false, e.v, gs); for (u64 g : gs) next.push_back({e.s + 1, g}); }
            for (auto& m : mr[q]) for (auto& e : node(m).e) { if (e.s > W - 1 - nx || !at(e.v, m.wc)) continue; sets(b.c, m, q, false, true, e.v, gs); for (u64 g : gs) next.push_back({e.s + 1, g}); }
            for (int f = 0; f < 2; f++) { const Match a = start(f, false); for (auto& e : node(a).e) if (e.s == 0) { sets(b.c, a, q, false, true, e.v, gs); for (u64 g : gs) next.push_back({1, g}); } }
            for (auto& m : mid[q]) for (auto& e : node(m).e) { if (e.s >= W || e.s > W - 1 - e.size) continue; sets(b.c, m, q, false, false, e.v, gs); for (u64 g : gs) next.push_back({W, g}); } }
        std::sort(next.begin(), next.end()); next.erase(std::unique(next.begin(), next.end()), next.end());
        for (auto& y : next) { const int s = y.first; const u64 g = y.second; const int ng = cnt(g); if (!g || ng > W - 1 || cost(b, ng) > N) continue; bool bad = false; for (int j = 0; j < b.c.n; j++) bad |= at(g, j) > b.c.z[j] || (inX(j) && at(g, j)); if (bad) continue; if (s == W && closed_hit(b.p, true)) continue;
            const Split s2 = split(b.c, g); Board d; d.n = b.n; memcpy(d.v, b.v, sizeof(Step) * b.n); d.v[d.n++] = Step{(u8)s, g}; d.size = cost(b, ng); d.c = s2.c; grow(b, s, g, s2, d.p); if (closed_hit(d.p, false)) continue; const int l2 = N - d.size + SLACK;
            const int rl = std::min(s - 1, W - 1 - ng), rr = std::min(s - 1, W - 1 - nx); std::vector<Cand> cs; bool ok = true;
            for (int q = 0; q < b.c.n && ok; q++) { if (inX(q)) continue; const int nq = s2.out[q]; if (nq < 0) continue; Cand c; c.q = nq; auto put = [&](Cand& t) { if (!finish(t, false)) return; if (!c.done) c.done = true, c.fresh = t.fresh, c.lead = t.lead; else c.fresh &= t.fresh, c.lead &= t.lead; }; { Cand t; t.q = q; t.m = ml[q]; put(t); }
                std::vector<Match> o; for (auto& m : ml[q]) { const u64 v = vec(b.c, m, q, false, false, g, s2, map, wc); follow(m, rl, v, map, wc, l2, o); } for (auto& m : mr[q]) { const u64 v = vec(b.c, m, q, false, true, g, s2, map, wc); follow(m, rr, v, map, wc, l2, o); } for (int f = 0; f < 2; f++) { const Match a = start(f, first); const u64 v = vec(b.c, a, q, false, true, g, s2, map, wc); follow(a, 0, v, map, wc, l2, o); }
                if (s == W) { Cand z; z.q = q; z.m = mid[q]; put(z); for (auto& m : mid[q]) { const u64 v = vec(b.c, m, q, false, false, g, s2, map, wc); follow(m, W - 1 - ng, v, map, wc, l2, o); } }
                { Cand e; e.q = nq; e.m = o; put(e); } if (!c.done) { std::sort(o.begin(), o.end()); o.erase(std::unique(o.begin(), o.end()), o.end()); c.m = std::move(o); if (c.m.empty()) ok = false; } cs.push_back(std::move(c)); }
            if (ok && !cs.empty()) right(d, cs, false); }
    }
};
static void walk(const Board& b, std::vector<Task>& tasks) {
    if (b.n >= G) return; std::set<std::pair<int, u64>> whole, less; std::vector<u64> gs; std::vector<Match> lead; if (!b.n) { lead.push_back(Worker::start(0, true)); lead.push_back(Worker::start(1, true)); } else for (auto& m : b.p) if (m.lead) lead.push_back(m);
    for (auto& m : lead) for (auto& e : node(m).e) { if (node(Match{e.to, 0, 0, m.fresh, 0}).rest + b.size > N + OWN) continue; Worker::sets(b.c, m, -1, false, false, e.v, gs); for (u64 g : gs) { whole.insert({e.s, g}); for (int j = 0; j < b.c.n; j++) if (at(g, j) && g != (u64)1 << 4 * j) less.insert({e.s, g - ((u64)1 << 4 * j)}); } }
    for (auto& w : whole) less.erase(w);
    for (int k = 0; k < 2; k++) for (auto& nx : k ? less : whole) { const int s = nx.first; const u64 g = nx.second; const int ng = cnt(g); if (!g || ng > W - 1 || Worker::cost(b, ng) > N) continue; bool bad = false; for (int j = 0; j < b.c.n; j++) bad |= at(g, j) > b.c.z[j] || (b.n && s < W && (b.c.last >> j & 1) && at(g, j)); if (bad) continue; if (b.n && s == W && closed_hit(b.p, true)) continue;
        Board d; d.n = b.n; memcpy(d.v, b.v, sizeof(Step) * b.n); d.v[d.n++] = Step{(u8)s, g}; d.size = Worker::cost(b, ng); const Split sp = split(b.c, g); d.c = sp.c; Worker::grow(b, s, g, sp, d.p, OWN); if (closed_hit(d.p, false)) continue; tasks.push_back(Task{b, d, s}); if (!k) { bool l = false; for (auto& m : d.p) l |= m.lead; if (l) walk(d, tasks); } }
}
static bool contains(const Win& v, const Tree& t, bool proper) {
    struct M { u32 x; u64 map; int l; }; Cls c; c.n = 1; c.z[0] = (u8)C; std::vector<u32> cl{(1u << C) - 1}; std::vector<M> p, q; for (int i = 0; i < v.n; i++) { u64 g = 0; std::vector<u32> nc; for (size_t j = 0; j < cl.size(); j++) { const u32 in = cl[j] & v.e[i], out = cl[j] & ~(u32)v.e[i]; g |= (u64)pc(in) << 4 * j; if (in) nc.push_back(in); if (out) nc.push_back(out); } cl = nc; const Split sp = split(c, g); q.clear(); p.push_back(M{0, 0, i});
        for (auto& m : p) { const Match a{m.x, 0, 0, 0, m.map}; u64 map; int wc; const u64 k = vec(c, a, -1, false, false, g, sp, map, wc); for (auto& e : t.p[m.x].e) if (e.v == k && e.s <= v.s[i]) q.push_back(M{e.to, map, e.s < v.s[i] && m.l == 0 ? 1000 : m.l}); }
        for (auto& m : q) { const int term = t.p[m.x].term; const bool end = i + 1 == v.n; if (term & 1) { if (!proper || !end || m.l || v.s[v.n]) return true; } if ((term & 2) && v.s[i + 1] == W) { if (!proper || !end || m.l) return true; } } p = q; c = sp.c; } return false; }
int main(int argc, char** argv) {
    W = atoi(argv[1]); C = atoi(argv[2]); N = atoi(argv[3]); int show_ = 0, rounds = 1000000; std::string out; for (int i = 4; i < argc; i++) { if (!strncmp(argv[i], "groups=", 7)) G = atoi(argv[i] + 7); if (!strncmp(argv[i], "show=", 5)) show_ = atoi(argv[i] + 5); if (!strncmp(argv[i], "rounds=", 7)) rounds = atoi(argv[i] + 7); if (!strncmp(argv[i], "time=", 5)) LIMIT = atof(argv[i] + 5); if (!strncmp(argv[i], "out=", 4)) out = argv[i] + 4; if (!strncmp(argv[i], "mode=", 5)) MODE = atoi(argv[i] + 5); if (!strncmp(argv[i], "threads=", 8)) TH = atoi(argv[i] + 8); }
    G = std::min(G, MB - 1); OWN = MODE == 0 ? std::max(1, W - 2) : 3; SLACK = MODE == 2 ? 1 : 1; if (C != 2 * W - 2) { printf("only for 2 omega - 2 colours\n"); return 1; } now(); std::map<Win, int, Less> all; std::vector<Win> fresh; bool won = false; { Win w; w.n = 2; w.s[0] = w.s[2] = 0; w.s[1] = 1; w.e[0] = (u16)((1u << (W - 1)) - 1); w.e[1] = (u16)(w.e[0] << (W - 1)); canon(w); all[w] = 1; fresh.push_back(w); }
    auto write = [&]() { if (out.empty()) return; const std::string tmp = out + ".new"; FILE* f = fopen(tmp.c_str(), "w"); if (!f) { printf("cannot write %s\n", tmp.c_str()); return; } for (auto& a : all) { fprintf(f, "%d %d", a.second, a.first.n); for (int i = 0; i <= a.first.n; i++) fprintf(f, " %d", a.first.s[i]); for (int i = 0; i < a.first.n; i++) fprintf(f, " %d", a.first.e[i]); fputs("\n", f); } if (!fclose(f)) rename(tmp.c_str(), out.c_str()); };
    int r = 1; u64 steps = 0, saved = 0; for (; r < rounds; r++) { T = Tree(); F = Tree(); for (auto& a : all) if (a.second < r) T.add(a.first); for (auto& w : fresh) F.add(w); T.sort(); F.sort(); std::vector<Task> tasks; Board b; b.c.n = 1; b.c.z[0] = (u8)C; walk(b, tasks);
        std::vector<Worker> ws(TH); std::vector<std::thread> th; std::atomic<size_t> next{0}; for (int k = 0; k < TH; k++) th.emplace_back([&, k]() { for (size_t i; (i = next++) < tasks.size() && !late;) ws[k].move_here(tasks[i].before, tasks[i].s0, tasks[i].b); }); for (auto& t : th) t.join(); if (late) break; std::set<Win, Less> found; for (auto& w : ws) found.insert(w.found.begin(), w.found.end()), steps += w.tried, saved += w.saved;
        std::vector<Win> cand(found.begin(), found.end()); Tree nt; for (auto& w : cand) nt.add(w); nt.sort(); fresh.clear(); for (auto& w : cand) if (!contains(w, nt, true)) fresh.push_back(w); if (fresh.empty()) break;
        Tree ft; for (auto& w : fresh) ft.add(w); for (auto i = all.begin(); i != all.end();) if (contains(i->first, ft, false)) i = all.erase(i); else ++i; std::map<int, int> by; int fewest = 99, few = 99; for (auto& w : fresh) { all[w] = r + 1; by[size_of(w)]++; int k = 0; for (int i = 0; i < w.n; i++) k += pc(w.e[i]); fewest = std::min(fewest, k); few = std::min(few, (int)w.n); if (w.n == 1 && pc(w.e[0]) == 1) won = true; }
        printf("round %2d: %zu new of %zu, %zu in all, %zu tasks, %llu steps, %llu saved, %.1f s | least %d intervals, %d groups |", r + 1, fresh.size(), cand.size(), all.size(), tasks.size(), (unsigned long long)steps, (unsigned long long)saved, now(), fewest, few); for (auto& x : by) printf(" %d:%d", x.first, x.second); puts(""); fflush(stdout); write(); if (won) break; }
    printf("cliques of %d, %d colours, at most %d %s: %s, %zu smallest wins, %d rounds, %.1f s\n", W, C, N, MODE == 0 ? "missing intervals" : MODE == 1 ? "intervals" : "end points", won ? "WON" : late ? "stopped" : "lost", all.size(), r, now());
    if (show_) { std::vector<std::pair<int, Win>> o; for (auto& a : all) o.push_back({a.second, a.first}); std::stable_sort(o.begin(), o.end(), [](const std::pair<int, Win>& a, const std::pair<int, Win>& b) { return a.first < b.first; }); for (int i = 0; i < show_ && i < (int)o.size(); i++) printf("  r%d (%d) %s\n", o[i].first, size_of(o[i].second), show(o[i].second).c_str()); }
    if (getenv("COVER")) { Tree at_; for (auto& a : all) at_.add(a.first); at_.sort(); FILE* f = fopen(getenv("COVER"), "r"); int rr, n; int miss = 0, tot = 0; while (fscanf(f, "%d %d", &rr, &n) == 2) { Win w; w.n = (u8)n; int x; for (int i = 0; i <= n; i++) if (fscanf(f, "%d", &x) == 1) w.s[i] = (u8)x; for (int i = 0; i < n; i++) if (fscanf(f, "%d", &x) == 1) w.e[i] = (u16)x; tot++; if (size_of(w) <= N && !contains(w, at_, false)) { if (miss++ < 15) printf("  not covered: r%d (%d) %s\n", rr, size_of(w), show(w).c_str()); } } printf("  %d of %d not covered\n", miss, tot); fclose(f); }
}
