// Looks for a small set of windows that proves the win: slim <plan file> <rounds> <seed> <order file> [order file ...]
// The windows of all files are put together (the files may have different limits), and the order in them is not used. All moves of all windows are written down once (small order files only), then plans are made again and again with prices learned from the last ones.
#define NO_MAIN
#include "win3.cpp"
#include <map>
#include <queue>
#include <unordered_map>
#include <random>
struct Factor { int b, e; u64 low; };
static std::unordered_map<u64, u32> id; static std::vector<Word> win; static std::vector<u32> rnk;
static u64 low_key(const Word& w) { Word c = Worker::canon(w); return std::min(rank_word(c), rank_word(mirror(c))); }
static Word cut(const Word& f, int b, int e) { Word x; int cl = 0, n = f.o; int q[64]; for (int i = 0; i < n; i++) q[i] = i; for (int i = 0; i < b; i++) if (f.a[i] < 0) cl++; else q[n++] = f.a[i]; x.o = n - cl; if (x.o >= W) { x.m = -1; return x; } int nm[40]; std::fill(nm, nm + 40, -1); int u = 0; for (int i = cl; i < n; i++) nm[q[i]] = u++; x.m = 0; int open = x.o; for (int i = b; i < e; i++) if (f.a[i] < 0) { if (!open) { } x.a[x.m++] = -1; open--; } else { int c = f.a[i]; if (nm[c] < 0) nm[c] = u++; x.a[x.m++] = nm[c]; open++; } if (open >= W) x.m = -1; return x; }
static Word with_insert(const Word& w, int gl, int gr, int col) { Word f; f.o = w.o; f.m = 0; for (int e = 0; e <= w.m; e++) { if (e == gl) f.a[f.m++] = col; if (e == gr) f.a[f.m++] = -1; if (e < w.m) f.a[f.m++] = w.a[e]; } return f; }
struct Move { int gl, gr; std::vector<std::vector<u32>> need; };       // for every colour the windows that answer it
static std::vector<std::vector<Move>> mv;
int main(int argc, char** argv) {
    if (argc < 5) { printf("usage: slim <plan file> <rounds> <seed> <order file> [order file ...]\n"); return 2; } THREADS = 1; std::vector<Word> all; int longest = 0;
    for (int a = 4; a < argc; a++) { FILE* in = fopen(argv[a], "rb"); u64 h[8]; if (!in || fread(h, 8, 8, in) != 8) return 2; W = h[0]; K = h[1]; M = h[2]; SA = h[3]; SB = h[4]; NCAP = h[6]; longest = std::max(longest, M); build_tables(); std::vector<u64> k(h[7]); if (fread(k.data(), 8, k.size(), in) != k.size()) return 2; fclose(in); for (u64 x : k) { Word w; unrank(x, w); all.push_back(w); } }
    M = SMAX = longest; CTX = SB; WC = SA; WO = SA + SB; build_tables();
    for (const Word& w : all) { const u64 k = rank_word(w), x = std::min(k, rank_word(mirror(w))); if (id.emplace(x, win.size()).second) { Word z; unrank(x, z); win.push_back(z); } } { Word e; e.o = e.m = 0; win.push_back(e); } const u32 N = win.size(), top = N - 1; printf("%u windows\n", N); rnk.resize(N);
    mv.resize(N); u64 nm = 0; for (u32 x = 0; x < N; x++) { const Word& w = win[x]; u8 q[80]; int cl[48], nn[48], c0 = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i; for (int e = 0; e <= w.m; e++) { cl[e] = c0; nn[e] = n; if (e == w.m) break; if (w.a[e] < 0) c0++; else q[n++] = w.a[e]; } u32 used = 0; for (int i = 0; i < n; i++) used |= 1u << q[i];
        for (int gl = 0; gl <= w.m; gl++) for (int gr = gl; gr <= w.m && nn[gr] - cl[gr] < W; gr++) if (cl[gr] == nn[gl]) { u32 blk = 0; for (int i = cl[gl]; i < nn[gr]; i++) blk |= 1u << q[i]; u32 ids = used & ~blk; if (used != (1u << K) - 1) ids |= 1u << __builtin_ctz(~used); Move m; m.gl = gl; m.gr = gr; bool ok = true;
            for (; ids && ok; ids &= ids - 1) { Word f = with_insert(w, gl, gr, __builtin_ctz(ids)); std::vector<u32> v; for (int b = 0; b <= gr + 1; b++) for (int e = std::max(b + 1, gl + 1); e <= f.m; e++) { if (e - b > M) break; Word s = cut(f, b, e); if (s.m < 0) continue; if (size_of(s) > SMAX) continue; auto it = id.find(low_key(s)); if (it != id.end() && it->second != x) v.push_back(it->second); } std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end()); if (v.empty()) ok = false; m.need.push_back(v); }
            if (ok) { std::sort(m.need.begin(), m.need.end(), [](auto& a, auto& b) { return a.size() < b.size(); }); mv[x].push_back(m), nm++; } }
    }
    // in how many rounds every window wins; ties are broken by chance, and a window may use only windows that come before it
    std::mt19937 rng(atoi(argv[3])); std::vector<int> lv(N, 1 << 20); for (bool more = true; more;) { more = false; for (u32 x = 0; x < N; x++) for (auto& m : mv[x]) { int c = 0; for (auto& v : m.need) { int b = 1 << 20; for (u32 y : v) b = std::min(b, lv[y]); c = std::max(c, b); } if (c + 1 < lv[x]) lv[x] = c + 1, more = true; } }
    if (lv[top] >= 1 << 20) { printf("the empty board does not follow\n"); return 1; } { std::vector<u32> o(N); for (u32 x = 0; x < N; x++) o[x] = x; std::shuffle(o.begin(), o.end(), rng); std::stable_sort(o.begin(), o.end(), [&](u32 a, u32 b) { return lv[a] < lv[b]; }); for (u32 i = 0; i < N; i++) rnk[o[i]] = i; rnk[top] = ~0u; printf("the empty board wins in %d rounds\n", lv[top]); }
    for (u32 x = 0; x < N; x++) { auto& M_ = mv[x]; size_t n = 0; for (auto& m : M_) { bool ok = true; for (auto& v : m.need) { v.erase(std::remove_if(v.begin(), v.end(), [&](u32 y) { return rnk[y] >= rnk[x]; }), v.end()); ok &= !v.empty(); } if (ok) M_[n++] = m; } M_.resize(n); std::sort(M_.begin(), M_.end(), [](const Move& a, const Move& b) { return a.need.size() < b.need.size(); }); }
    printf("%llu moves\n", (unsigned long long)nm); fflush(stdout);
    std::vector<double> price(N); for (u32 x = 0; x < N; x++) price[x] = 1 + 0.3 * std::pow(1.0 + rnk[x], 0.3); price[top] = 1; std::vector<int> plan(N, -1), best; size_t most = N; std::vector<u8> in_(N); const int rounds = atoi(argv[2]); std::vector<std::vector<u32>> need(N); std::vector<int> users(N);
    for (int r = 0; r < rounds; r++) {
        std::fill(in_.begin(), in_.end(), 0); std::priority_queue<std::pair<u32, u32>> todo; todo.push({rnk[top], top}); in_[top] = 1; std::vector<u32> order; const double noise = r ? 0.3 * (1 - (double)r / rounds) + 0.02 : 0; std::uniform_real_distribution<double> U(-noise, noise); std::fill(users.begin(), users.end(), 0);
        while (!todo.empty()) { const u32 x = todo.top().second; todo.pop(); order.push_back(x); double bc = 1e300; int bi = -1; std::vector<u32> bn, nd; for (size_t i = 0; i < mv[x].size(); i++) { double c = 0; nd.clear(); for (auto& v : mv[x][i].need) { double b = 1e300; u32 bk = 0; for (u32 y : v) { double z = in_[y] || std::find(nd.begin(), nd.end(), y) != nd.end() ? 0 : price[y] * (1 + U(rng)); if (z < b) b = z, bk = y; } c += b; if (std::find(nd.begin(), nd.end(), bk) == nd.end()) nd.push_back(bk); if (c >= bc) break; } if (c < bc) bc = c, bi = i, bn = nd; }
            plan[x] = bi; need[x] = bn; for (u32 y : bn) { users[y]++; if (!in_[y]) in_[y] = 1, todo.push({rnk[y], y}); } }
        // prices: what a window really cost, shared by its users
        std::vector<double> t(N, 0); for (size_t i = order.size(); i-- > 0;) { const u32 x = order[i]; t[x] = 1; for (u32 y : need[x]) t[x] += t[y] / users[y]; } const double a = 0.5; for (u32 x : order) price[x] = (1 - a) * price[x] + a * t[x];
        if (order.size() < most) { most = order.size(); best = plan; for (u32 x = 0; x < N; x++) if (!in_[x]) best[x] = -1; printf("round %d: %zu windows\n", r, most); fflush(stdout); }
    }
    FILE* o = fopen(argv[1], "w"); std::vector<u32> s; for (u32 x = 0; x < N; x++) if (best[x] >= 0) s.push_back(x); std::sort(s.begin(), s.end(), [](u32 a, u32 b) { return rnk[a] < rnk[b]; }); for (u32 x : s) fprintf(o, "%u %d %s %s\n", rnk[x], win[x].m, text(win[x]).c_str(), text(with_insert(win[x], mv[x][best[x]].gl, mv[x][best[x]].gr, 25)).c_str()); fclose(o); printf("%zu windows in %s\n", s.size(), argv[1]);
}
