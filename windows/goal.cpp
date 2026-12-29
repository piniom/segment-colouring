// Goal-directed search with a file of windows as known wins. Question: does Builder win a given window (or the empty board)?
// Best-first search over positions: cost of a position = least sum, over its inserts, of the costs of the answers that are
// still open. Every proved position is cut down to a smallest window, which joins the known wins at once.
//   usage: goal <file.win> <threads> <visits per goal> [letters=L] [c0=x] [b1=x] [b2=x] [root] [small=m] [file=goals.txt] [show=1]
#define NO_MAIN
#include "win3.cpp"
#include <map>
#include <unordered_map>
#ifndef NKID
#define NKID 12
#endif
struct Edge { u8 gl, gr; u16 open; float q; int kid[NKID]; };             // cuts of the insert, colours that are not refuted yet, their nodes (-1: not made)
struct Node { Word p; float cost; u8 state; std::vector<Edge> e; };       // state 0: looked at, no edges kept; 1: open; 2: won
static std::atomic<bool> over_{false}; static bool PP = false, REL = false, ORACLE = false; static double C0 = 1, B0 = -3.38, B1 = 1, B2 = 0.55, B3 = 0;
struct Model {                                                // log odds of a win: quadratic in the features
    int n = 0, nc = 0; std::vector<float> mu, sd, b; std::vector<int> c;
    bool load(const char* f) { FILE* i = fopen(f, "r"); double x; auto get = [&] { if (fscanf(i, "%lf", &x) != 1) x = 0; return x; }; if (!i) return false; n = get(); for (int k = 0; k < n; k++) mu.push_back(get()); for (int k = 0; k < n; k++) sd.push_back(get()); nc = get(); for (int k = 0; k < nc; k++) c.push_back(get()); for (int k = 0; k < 1 + n + nc * (nc + 1) / 2; k++) b.push_back(get()); fclose(i); return true; }
    float odds(const float* x) const { float z[32], s = b[0]; for (int i = 0; i < n; i++) { z[i + 1] = (x[i + 1] - mu[i]) / sd[i]; s += b[i + 1] * z[i + 1]; } const float* q = &b[n + 1]; for (int i = 0; i < nc; i++) { const float zi = z[c[i]]; for (int j = i; j < nc; j++) s += *q++ * zi * z[c[j]]; } return s; }
};
static Model model_;
// boosted trees (exported by trees.py): sum of the leaf values = log odds of a win
struct Trees {
    struct Cut { int f; float at; int l, r; }; std::vector<Cut> c; std::vector<int> root; std::vector<float> leaf;                     // l, r: next cut, or ~leaf
    bool load(const char* name) { FILE* i = fopen(name, "r"); if (!i) return false; int nt, nc, nl; if (fscanf(i, "%d %d %d", &nt, &nc, &nl) != 3) return false; root.resize(nt); c.resize(nc); leaf.resize(nl); bool ok = true; for (int& x : root) ok &= fscanf(i, "%d", &x) == 1; for (auto& x : c) ok &= fscanf(i, "%d %f %d %d", &x.f, &x.at, &x.l, &x.r) == 4; for (float& x : leaf) ok &= fscanf(i, "%f", &x) == 1; fclose(i); return ok; }
    float odds(const float* x) const { float s = 0; for (int n : root) { while (n >= 0) { const Cut& k = c[n]; n = x[k.f] <= k.at ? k.l : k.r; } s += leaf[~n]; } return s; }
};
static Trees trees_;
struct Seeker : Worker {
    // ---- all inserts of p with the colours that do not lead to a stored window. True: one of them has none left (gl, gr).
    Live base[MAXM + 2][MAXM + 2]; int nbase[MAXM + 2];
    bool look(const Word& p, std::vector<Edge>& out, int& wl, int& wr) {
        u8 q[MAXM + MAXW + 4]; int cl[MAXM + 4], nn[MAXM + 4], c0 = 0, n = p.o, u = p.o; for (int i = 0; i < n; i++) q[i] = i; out.clear();
        for (int e = 0;; e++) { cl[e] = c0; nn[e] = n; if (e == p.m) break; if (p.a[e] < 0) c0++; else { q[n++] = p.a[e]; u = std::max(u, p.a[e] + 1); } }
        const u32 cand = (1u << std::min(K, u + 1)) - 1; const int m = p.m;
        { int k = 0; Live* L = base[0]; for (int e = 0; e <= m; e++) { L = base[e]; if (e) { k = nbase[e - 1]; const int z = p.a[e - 1]; advance(base[e - 1], k, z, z < 0 ? q[cl[e - 1]] : 0, L); } if (nn[e] - cl[e] < W && start(L[k], q + cl[e], nn[e] - cl[e], SMAX)) k++; nbase[e] = k; } }
        u16 ref[MAXM + 2]; bool can[MAXM + 2]; u16 blk[MAXM + 2]; Live L[MAXM + 4], R[MAXM + 4]; u8 ctx[MAXW + 2];
        for (int gl = 0; gl <= m; gl++) {
            const int x = nn[gl]; if (x - cl[gl] >= W) continue; int last = gl - 1; u32 b = 0; for (int i = cl[gl]; i < x; i++) b |= 1u << q[i];
            for (int e = gl; e <= m; e++) { if (nn[e] - cl[e] >= W || cl[e] > x) break; if (e > gl && p.a[e - 1] >= 0) b |= 1u << p.a[e - 1]; can[e] = cl[e] == x; blk[e] = b; ref[e] = 0; last = e; }
            bool any = false; for (int e = gl; e <= last; e++) any |= can[e]; if (!any) continue;
            for (u32 cs = cand & ~blk[gl]; cs; cs &= cs - 1) {
                const int c = __builtin_ctz(cs); int k = nbase[gl]; if (advance(base[gl], k, c, 0, L)) { for (int e = gl; e <= last; e++) ref[e] |= 1u << c; continue; }
                for (int e = gl;; e++) {
                    { int h = 0; for (int i = cl[e]; i < nn[e]; i++) { if (i == x) ctx[h++] = c; ctx[h++] = q[i]; } if (nn[e] == x) ctx[h++] = c; if (h < W && start(L[k], ctx, h, SMAX)) k++; }
                    if (can[e]) { int j = k; bool done = advance(L, j, -1, c, R); for (int i = e; i < m && j && !done; i++) { const int z = p.a[i]; done = advance(R, j, z, z < 0 ? q[cl[i]] : 0, R); } if (done) ref[e] |= 1u << c; }
                    if (e == last || blk[e + 1] >> c & 1) break; const int z = p.a[e]; if (advance(L, k, z, z < 0 ? q[cl[e]] : 0, L)) { for (int i = e + 1; i <= last; i++) ref[i] |= 1u << c; break; }
                }
            }
            for (int e = gl; e <= last; e++) if (can[e]) { Edge d; d.gl = gl; d.gr = e; d.open = cand & ~blk[e] & ~ref[e]; if (!d.open) { wl = gl; wr = e; return true; } for (int& z : d.kid) z = -1; d.q = -1; out.push_back(d); }
        }
        return false;
    }
    static Word insert(const Word& p, int gl, int gr, int c) { Word f; f.o = p.o; f.m = 0; for (int e = 0; e <= p.m; e++) { if (e == gl) f.a[f.m++] = c; if (e == gr) f.a[f.m++] = -1; if (e < p.m) f.a[f.m++] = p.a[e]; } return f; }
    int first(const Word& f) { u8 q[MAXM + MAXW + 4]; int cl = 0, n = f.o; for (int i = 0; i < n; i++) q[i] = i; Live L[MAXM + 6]; int k = 0; for (int e = 0; e < f.m; e++) { if (n - cl < W && start(L[k], q + cl, n - cl, SMAX)) k++; int z = f.a[e]; if (advance(L, k, z, z < 0 ? q[cl] : 0, L)) return e + 1; if (z < 0) cl++; else q[n++] = z; } return 99; }
    u64 learned = 0; u64 bysize[40] = {}; std::vector<u64> fresh_;
    // p wins by the insert gl, gr: store a smallest window
    void learn(const Word& p, int gl, int gr) {
        int u = p.o; for (int i = 0; i < p.m; i++) u = std::max(u, p.a[i] + 1); u8 q[MAXM + MAXW + 4]; int cl = 0, n = p.o; u32 blk = 0; for (int i = 0; i < n; i++) q[i] = i; for (int e = 0; e < gr; e++) { if (e == gl) for (int i = cl; i < n; i++) blk |= 1u << q[i]; if (p.a[e] < 0) cl++; else { q[n++] = p.a[e]; if (e >= gl) blk |= 1u << p.a[e]; } } if (gl == gr) for (int i = cl; i < n; i++) blk |= 1u << q[i];
        int end = gr; for (u32 cs = ((1u << std::min(K, u + 1)) - 1) & ~blk; cs; cs &= cs - 1) { int f = first(insert(p, gl, gr, __builtin_ctz(cs))); if (f > 90) { fprintf(stderr, "learn: not won\n"); return; } end = std::max(end, f - 2); }
        w = p; w.m = end; if (gl > 0) { int by = trim(gl, gr); if (by) cut_left(by); }
        if (!w.m) { won_ = true; return; } Word r = canon(w); if (wins(r)) return; Word mm = mirror(r); u64 k = rank_word(r), k2 = rank_word(mm); if (S_.insert(k)) { S_.add_marks(r); S_.lower(r.m); learned++; bysize[r.m]++; fresh_.push_back(k); } if (k2 != k && S_.insert(k2)) S_.add_marks(mm), fresh_.push_back(k2);
    }
    // ---- the search
    std::vector<Node> t; std::unordered_map<u64, int> seen; u64 visits = 0; std::vector<Edge> tmp;
    static u64 hash(const Word& a) { Word r = canon(a), b = canon(mirror(r)); auto h = [](const Word& w) { u64 z = w.o * 1000003ull + w.m; for (int i = 0; i < w.m; i++) z = mix(z ^ (u64)(w.a[i] + 2) << 40) + i; return z; }; u64 x = h(r), y = h(b); return x < y ? x : y; }
    // a guess of the effort: 1 + 1 / odds of a win, fitted on cliques of 5 with 9 colours (15 end points known, wins with 17)
    float guess(const std::vector<Edge>& v, const Word& p) const { return model_.n || trees_.root.size() ? 1 + std::exp(-std::max(-30.0, std::min(30.0, value(v, p) * B1))) : guess0(v, p); }
    float guess0(const std::vector<Edge>& v, const Word& p) const { int c[10] = {}; for (auto& e : v) c[std::min(9, __builtin_popcount(e.open))]++; double full = 0; for (int i = 0, g = p.o; i < p.m; i++) { g += p.a[i] < 0 ? -1 : 1; full += g; } double z = B0 + 1.46 * std::log1p(c[1]) + 0.98 * std::log1p(c[2]) + 0.07 * std::log1p(c[3]) - 0.71 * std::log1p(c[4]) + 0.93 * std::log1p(c[5]) + B2 * (p.m - 10) - 3.71 * (p.m ? full / p.m : 0) * 4 / (W - 1); return 1 + std::exp(-z * B1); }
    // features of a position after a look at all its inserts
    static constexpr int NX = 24;
    static void traits(const std::vector<Edge>& v, const Word& p, float* x) {
        int c[8] = {}, places[3] = {}, lastl[3] = {-1, -1, -1}, meet1 = 0, meet2 = 0, few = 0, fresh1 = 0; int cl[MAXM + 2], nn[MAXM + 2]; cl[0] = 0; nn[0] = p.o; int u = p.o; for (int i = 0; i < p.m; i++) { cl[i + 1] = cl[i] + (p.a[i] < 0); nn[i + 1] = nn[i] + (p.a[i] >= 0); u = std::max(u, p.a[i] + 1); }
        int full = 0, zero = 0, top = 0; for (int i = 1; i <= p.m; i++) { int h = nn[i] - cl[i]; full += h; if (i < p.m) zero += h == 0, top += h >= W - 1; }
        for (auto& e : v) { int k = std::min(7, __builtin_popcount(e.open)); c[k]++; int meet = nn[e.gr] - cl[e.gl]; if (k <= 2) { if (lastl[k] != e.gl) places[k]++, lastl[k] = e.gl; } if (k == 1) { meet1 = std::max(meet1, meet); fresh1 += u < K && (e.open >> u & 1); } if (k == 2) meet2 = std::max(meet2, meet); few += meet <= 3; }
        const int r = nn[p.m] - cl[p.m]; float* y = x; *y++ = 1; *y++ = std::log1p(c[1]); *y++ = std::log1p(c[2]); *y++ = std::log1p(c[3]); *y++ = std::log1p(c[4]); *y++ = std::log1p(c[5]); *y++ = std::log1p(c[6] + c[7]); *y++ = std::log1p(places[1]); *y++ = std::log1p(places[2]); *y++ = meet1; *y++ = meet2; *y++ = std::log1p(fresh1); *y++ = p.m / 10.0f; *y++ = p.m ? (float)full / p.m / (W - 1) : 0; *y++ = zero; *y++ = top; *y++ = u; *y++ = p.o + r; *y++ = std::min(p.o, r); *y++ = nn[p.m]; *y++ = std::log1p((float)v.size()); *y++ = std::log1p(few); while (y < x + NX) *y++ = 0;
    }
    // more features, for the trees
    static constexpr int NR = 68;
    static void rich(const std::vector<Edge>& v, const Word& p, float* x) {
        int cl[MAXM + 2], nn[MAXM + 2], often[32] = {}; cl[0] = 0; nn[0] = p.o; int u = p.o; for (int i = 0; i < p.o; i++) often[i]++; for (int i = 0; i < p.m; i++) { cl[i + 1] = cl[i] + (p.a[i] < 0); nn[i + 1] = nn[i] + (p.a[i] >= 0); if (p.a[i] >= 0) often[p.a[i]]++; u = std::max(u, p.a[i] + 1); }
        std::fill(x, x + NR, 0.0f); int full = 0, zero = 0, top = 0; for (int i = 1; i <= p.m; i++) { int h = nn[i] - cl[i]; full += h; if (i < p.m) zero += h == 0, top += h >= W - 1; } const int r = nn[p.m] - cl[p.m];
        x[0] = p.m; x[1] = std::max(p.o, r); x[2] = std::min(p.o, r); x[3] = u; x[4] = nn[p.m]; x[5] = full; x[6] = zero; x[7] = top; x[8] = v.size(); int last1 = -1, last2 = -1, at1 = 0, end1 = -1, end2 = -1, here = 0, best = 0; u32 forced = 0; float meet1 = 0, meet2 = 0, low1 = 9;
        // inserts by left cut, then by right cut: count those with one or two open answers that do not overlap each other
        std::vector<const Edge*> e; e.reserve(v.size()); for (auto& z : v) e.push_back(&z); std::sort(e.begin(), e.end(), [](const Edge* a, const Edge* b) { return a->gr != b->gr ? a->gr < b->gr : a->gl > b->gl; });
        for (const Edge* z : e) { const int k = std::min(8, __builtin_popcount(z->open)), meet = nn[z->gr] - cl[z->gl], hl = nn[z->gl] - cl[z->gl], hr = nn[z->gr] - cl[z->gr]; const bool f = u < K && (z->open >> u & 1); x[9 + (k - 1) * 4 + std::min(3, std::max(0, meet - 1) / 2)]++; if (f) x[41 + k - 1]++;
            if (k == 1) { forced |= z->open; meet1 = std::max<float>(meet1, meet); low1 = std::min<float>(low1, meet); if (z->gl >= end1) end1 = z->gr + (z->gr == z->gl), x[51]++; if (hl < W - 1 && hr < W - 1) x[53]++; if (z->gr == at1) here++; else at1 = z->gr, here = 1; best = std::max(best, here); if (last1 != z->gr) x[49]++, last1 = z->gr; }
            if (k <= 2) { if (z->gl >= end2) end2 = z->gr + (z->gr == z->gl), x[52]++; if (k == 2) { meet2 = std::max<float>(meet2, meet); if (last2 != z->gr) x[50]++, last2 = z->gr; } } }
        x[54] = meet1; x[55] = meet2; x[56] = low1; x[57] = __builtin_popcount(forced); x[58] = best; for (int i = 0; i < u; i++) x[59] += often[i] >= 2, x[60] += often[i] >= 3, x[61] = std::max<float>(x[61], often[i]);
        // repeated parts of the word
        for (int P = 2; P < p.m; P++) { int run = 0, most = 0; for (int i = 0; i + P < p.m; i++) { run = p.a[i] == p.a[i + P] ? run + 1 : 0; most = std::max(most, run); } if (P >= 3) x[62] = std::max<float>(x[62], most); if (P >= 4) x[63] = std::max<float>(x[63], (float)most / P); if (P == 4) x[64] = most; if (P == 6) x[65] = most; if (P == 8) x[66] = most; if (P == 2) x[67] = most; }
    }
    float value(const std::vector<Edge>& v, const Word& p) const { if (trees_.root.size()) { float x[NR]; rich(v, p, x); return trees_.odds(x); } float x[NX]; traits(v, p, x); return model_.odds(x); }
    std::vector<float> sample; double sample_share = 0;       // for training: label (wins in the better file), features
    double dump_share = 0; std::string dumped; u64 rng = 88172645463325252ull;
    bool sure(const Word& p) { T = &N_; bool win = wins(p); T = &S_; return win; }
    int make(const Word& a) {                                 // the node of a position
        Word p = canon(a); u64 h = hash(p); auto it = seen.find(h); if (it != seen.end()) return it->second; int id = t.size(); seen[h] = id; t.push_back({p, 1, 0, {}}); visits++; int gl, gr;
        if (wins(p)) { t[id].state = 2; t[id].cost = 0; } else if (look(p, tmp, gl, gr)) { learn(p, gl, gr); t[id].state = 2; t[id].cost = 0; } else { if (sample_share > 0) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; if ((rng >> 11) * 0x1p-53 < sample_share) { float x[NR]; rich(tmp, p, x); sample.push_back(sure(p)); sample.insert(sample.end(), x, x + NR); } } if (dump_share > 0) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; if ((rng >> 11) * 0x1p-53 < dump_share) { T = &N_; bool win = wins(p); T = &S_; float x[NX]; traits(tmp, p, x); char s[64]; dumped += win ? '1' : '0'; for (float y : x) { snprintf(s, 64, " %.3g", y); dumped += s; } dumped += '\n'; } }
            std::sort(tmp.begin(), tmp.end(), [](const Edge& x, const Edge& y) { return __builtin_popcount(x.open) < __builtin_popcount(y.open); }); t[id].cost = ORACLE ? (sure(p) ? 1 : 1e6) : guess(tmp, p); t[id].state = p.m + 2 <= SMAX ? 1 : 3; if (t[id].state == 3) t[id].cost = 1e9; else { if (REL) for (auto& e : tmp) e.q = std::max(1.0, C0 * t[id].cost * std::pow(B2, __builtin_popcount(e.open) - 1)); t[id].e = tmp; } }
        return id;
    }
    // makes the most promising unexplored part of node id better known; true: won
    bool improve(int id, int depth) {
        if (t[id].state == 2) return true; if (t[id].state == 3 || depth > 60) return false; if (depth && wins(t[id].p)) { t[id].state = 2; t[id].cost = 0; return true; }
        double best = 1e18; int bi = -1; const int ne = t[id].e.size();
        auto price = [&](const Edge& e) { double s = 0; int i = 0; for (u32 o = e.open; o; o &= o - 1, i++) { int k = e.kid[i]; s += k < 0 ? (REL ? e.q : C0) : t[k].cost; } return s; };
        for (int i = 0; i < ne; i++) { double s = price(t[id].e[i]); if (s < best) best = s, bi = i; if (!REL && best <= C0) break; }
        if (bi < 0 || best >= 1e9) { t[id].state = 3; t[id].cost = 1e9; return false; }
        // the hardest answer first
        int bk = -1; double hard = -1; { Edge& e = t[id].e[bi]; int i = 0; for (u32 o = e.open; o; o &= o - 1, i++) if (e.kid[i] < 0) { bk = i; break; } else if (t[e.kid[i]].cost > hard) hard = t[e.kid[i]].cost, bk = i; }
        int c = -1; { u32 o = t[id].e[bi].open; for (int i = 0; i < bk; i++) o &= o - 1; c = __builtin_ctz(o); } bool won;
        if (t[id].e[bi].kid[bk] < 0) { const Edge e = t[id].e[bi]; int k = make(insert(t[id].p, e.gl, e.gr, c)); t[id].e[bi].kid[bk] = k; won = t[k].state == 2; } else won = improve(t[id].e[bi].kid[bk], depth + 1);
        Edge& e = t[id].e[bi];
        if (won) { int kid[NKID], j = 0, i = 0; u32 left = 0; for (u32 o = e.open; o; o &= o - 1, i++) if (i != bk) { kid[j++] = e.kid[i]; left |= o & -o; } e.open = left; for (int z = 0; z < NKID; z++) e.kid[z] = z < j ? kid[z] : -1; if (!left) { learn(t[id].p, e.gl, e.gr); t[id].state = 2; t[id].cost = 0; t[id].e.clear(); t[id].e.shrink_to_fit(); return true; } }
        best = 1e18; for (auto& x : t[id].e) best = std::min(best, price(x)); t[id].cost = std::max(best, 1.0); return false;
    }
    // ---- the same with chances instead of costs: a position wins if one of its inserts does, an insert wins if all open answers do
    float chance(const Edge& e) const { const int u = __builtin_popcount(e.open); float c = 1; int i = 0; for (u32 o = e.open; o; o &= o - 1, i++) c *= e.kid[i] < 0 ? std::pow(e.q, 1.0f / u) : t[e.kid[i]].cost; return c; }
    void prior(int id) {                                      // spreads the chance of the position over its inserts
        Node& n = t[id]; double z = model_.n ? value(n.e, n.p) : -std::log(std::max(1e-9f, guess0(n.e, n.p) - 1)); double P = 1 / (1 + std::exp(-(z * B1 + B3))); P = std::min(0.98, std::max(1e-7, P)); double sum = 0; auto wt = [&](int u) { return u == 1 ? 1.0 : std::pow(B2, u - 1); }; for (auto& e : n.e) sum += wt(__builtin_popcount(e.open)); for (auto& e : n.e) e.q = 1 - std::pow(1 - P, wt(__builtin_popcount(e.open)) / sum); n.cost = P;
    }
    bool improve2(int id, int depth) {
        if (t[id].state == 2) return true; if (t[id].state == 3 || depth > 60) return false; if (depth && wins(t[id].p)) { t[id].state = 2; t[id].cost = 1; return true; }
        if (t[id].e.size() && t[id].e[0].q < 0) prior(id);
        float best = -1; int bi = -1; const int ne = t[id].e.size(); for (int i = 0; i < ne; i++) { float c = chance(t[id].e[i]); if (c > best) best = c, bi = i; } if (bi < 0 || best <= 0) { t[id].state = 3; t[id].cost = 0; return false; }
        int bk = -1; float low = 2; { Edge& e = t[id].e[bi]; int i = 0; for (u32 o = e.open; o; o &= o - 1, i++) if (e.kid[i] < 0) { bk = i; break; } else if (t[e.kid[i]].cost < low) low = t[e.kid[i]].cost, bk = i; }
        u32 o = t[id].e[bi].open; for (int i = 0; i < bk; i++) o &= o - 1; const int c = __builtin_ctz(o); bool won;
        if (t[id].e[bi].kid[bk] < 0) { const Edge e = t[id].e[bi]; const u64 before = visits; int k = make(insert(t[id].p, e.gl, e.gr, c)); t[id].e[bi].kid[bk] = k; won = t[k].state == 2; if (t[k].state == 3) t[k].cost = 0; else if (!won && visits > before) prior(k); } else won = improve2(t[id].e[bi].kid[bk], depth + 1);
        Edge& e = t[id].e[bi];
        if (won) { int kid[NKID], j = 0, i = 0; u32 left = 0; const int u = __builtin_popcount(e.open); for (u32 o = e.open; o; o &= o - 1, i++) if (i != bk) { kid[j++] = e.kid[i]; left |= o & -o; } e.open = left; e.q = std::pow(e.q, (u - 1.0f) / u); for (int z = 0; z < NKID; z++) e.kid[z] = z < j ? kid[z] : -1; if (!left) { learn(t[id].p, e.gl, e.gr); t[id].state = 2; t[id].cost = 1; t[id].e.clear(); t[id].e.shrink_to_fit(); return true; } }
        double none = 1; for (auto& x : t[id].e) none *= 1 - std::min(0.999f, chance(x)); t[id].cost = std::min(0.999, 1 - none); return false;
    }
    bool solve(const Word& goal, u64 most) { t.clear(); seen.clear(); u64 from = visits; int r = make(goal); if (PP && t[r].state == 1) prior(r); while (t[r].state == 1 && visits - from < most && !won_ && !over_) if (PP ? improve2(r, 0) : improve(r, 0)) break; return t[r].state == 2 || won_; }
};
static std::vector<u64> read_file(const char* name, int letters) {
    FILE* in = fopen(name, "rb"); u64 h[8]; if (!in || fread(h, 8, 8, in) != 8) { fprintf(stderr, "cannot read %s\n", name); exit(2); } W = h[0]; K = h[1]; M = h[2]; SA = h[3]; SB = h[4]; CTX = 0; WC = WO = 1; SA = 1; SB = 0;
    std::vector<u64> k(h[7]); if (fread(k.data(), 8, k.size(), in) != k.size()) exit(2); fclose(in); const int old = M, now = std::max(letters, M); std::vector<Word> w(k.size()); build_tables(); parallel(k.size(), 4096, [&](int, u64 a, u64 b) { for (u64 i = a; i < b; i++) unrank(k[i], w[i]); }); M = now; (void)old; build_tables(); SMAX = M;
    parallel(k.size(), 4096, [&](int, u64 a, u64 b) { for (u64 i = a; i < b; i++) k[i] = rank_word(w[i]); }); return k;
}
#ifndef NO_GOAL
int main(int argc, char** argv) {
    THREADS = atoi(argv[2]); u64 most = atoll(argv[3]); int letters = 26, small = 0, many = 0, cut = 0; std::string save, better, dump, news, tries; std::vector<std::string> also; double limit = 1e9, theta = 2.5; double share = 0.1; bool root = false, show = false; std::string file; for (int i = 4; i < argc; i++) { std::string a = argv[i]; auto val = [&](const char* k) -> const char* { size_t n = strlen(k); return a.compare(0, n, k) == 0 ? a.c_str() + n : nullptr; }; const char* v;
        if ((v = val("letters="))) letters = atoi(v); else if ((v = val("c0="))) C0 = atof(v); else if ((v = val("b0="))) B0 = atof(v); else if ((v = val("b1="))) B1 = atof(v); else if ((v = val("b2="))) B2 = atof(v); else if ((v = val("b3="))) B3 = atof(v); else if ((v = val("pp="))) PP = atoi(v); else if ((v = val("rel="))) REL = atoi(v); else if ((v = val("also="))) also.push_back(v); else if ((v = val("news="))) news = v; else if ((v = val("tries="))) tries = v; else if ((v = val("time="))) limit = atof(v); else if ((v = val("theta="))) theta = atof(v); else if ((v = val("oracle="))) ORACLE = atoi(v); else if ((v = val("trees="))) { if (!trees_.load(v)) return 2; } else if (a == "root") root = true; else if ((v = val("small="))) small = atoi(v); else if ((v = val("file="))) file = v; else if ((v = val("show="))) show = atoi(v); else if ((v = val("auto="))) many = atoi(v); else if ((v = val("save="))) save = v; else if ((v = val("cut="))) cut = atoi(v); else if ((v = val("better="))) better = v; else if ((v = val("dump="))) dump = v; else if ((v = val("share="))) share = atof(v); else if ((v = val("model="))) { if (!model_.load(v)) return 2; } }
    std::vector<u64> k = read_file(argv[1], letters), extra; for (auto& f : also) { const int m0 = M; if (FILE* t = fopen(f.c_str(), "rb")) fclose(t); else continue; std::vector<u64> x = read_file(f.c_str(), letters); if (M != m0) { fprintf(stderr, "letters too small\n"); return 2; } extra.insert(extra.end(), x.begin(), x.end()); } const u64 basic = k.size(); if (!news.empty()) std::sort(k.begin(), k.end()); int lg = 22; while ((1ull << lg) < (k.size() + extra.size()) * 4) lg++; S_.reset(1ull << lg, 1ull << lg); ONEFIT = true;
    parallel(k.size(), 4096, [&](int, u64 a, u64 b) { for (u64 i = a; i < b; i++) { Word x; unrank(k[i], x); S_.insert(k[i]); S_.add_marks(x); S_.lower(x.m); } }); for (u64 x : extra) if (!std::binary_search(k.begin(), k.end(), x)) { Word w; unrank(x, w); if (S_.insert(x)) { S_.add_marks(w); S_.lower(w.m); } } (void)basic; auto t0 = std::chrono::steady_clock::now(); auto secs = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    if (!better.empty()) { auto h = [&] { return 0; }; (void)h; int keepM = M; std::vector<u64> b = read_file(better.c_str(), letters); if (M != keepM) { fprintf(stderr, "letters too small\n"); return 2; } int l = 20; while ((1ull << l) < b.size() * 3) l++; N_.reset(1ull << l, 1ull << l); parallel(b.size(), 4096, [&](int, u64 a, u64 e) { for (u64 i = a; i < e; i++) { Word x; unrank(b[i], x); N_.insert(b[i]); N_.add_marks(x); N_.lower(x.m); } }); }
    std::vector<Seeker> wk(THREADS); std::vector<Word> goals; std::vector<float> first_guess; std::vector<double> budget; std::vector<std::pair<u64, double>> used; if (!dump.empty()) for (auto& x : wk) x.dump_share = share; if (root) goals.push_back(Word());
    if (!file.empty()) { FILE* f = fopen(file.c_str(), "r"); char s[200]; while (f && fscanf(f, "%199s", s) == 1) { Word x; int i = 0; for (; s[i] && s[i] != '['; i++) x.o++; for (i++; s[i] && s[i] != ']'; i++) x.a[x.m++] = s[i] >= 'a' ? -1 : s[i] - 'A'; goals.push_back(Worker::canon(x)); } if (f) fclose(f); }
    if (many) {                                               // the most promising windows with 8 to small end points that do not win yet
        std::vector<Word> parts; std::vector<int> goal_m; auto grow = [&](auto&& self, Word& w, u8* q, int cl, int n, int used, int to, auto&& done) -> void { if (w.m == to) { done(w, n - cl); return; } int h = n - cl; if (h) { w.a[w.m++] = -1; self(self, w, q, cl + 1, n, used, to, done); w.m--; } if (h < W) for (int c = 0; c <= used && c < K; c++) { bool ok = true; for (int i = cl; i < n; i++) ok &= q[i] != c; if (!ok) continue; q[n] = c; w.a[w.m++] = c; self(self, w, q, cl, n + 1, std::max(used, c + 1), to, done); w.m--; } };
        for (int m = 8; m <= small; m++) for (int o = 0; o < W; o++) { Word w; w.o = o; w.m = 0; u8 q[64]; for (int i = 0; i < o; i++) q[i] = i; grow(grow, w, q, 0, o, o, 4, [&](Word& x, int) { parts.push_back(x); goal_m.push_back(m); }); }
        std::unordered_map<u64, float> spent; if (!tries.empty()) if (FILE* f = fopen(tries.c_str(), "rb")) { struct { u64 h; double v; } x; while (fread(&x, 16, 1, f) == 1) spent[x.h] = x.v; fclose(f); }
        std::vector<std::vector<std::pair<float, Word>>> best(THREADS); std::mutex mu; std::vector<std::pair<float, Word>> all;
        parallel(parts.size(), 1, [&](int t, u64 a, u64) { Seeker& S = wk[t]; Word w = parts[a]; u8 q[64]; int cl = 0, n = w.o, u = w.o; for (int j = 0; j < n; j++) q[j] = j; for (int j = 0; j < w.m; j++) if (w.a[j] < 0) cl++; else { q[n++] = w.a[j]; u = std::max(u, w.a[j] + 1); } std::vector<Edge> v; auto& B = best[t];
            grow(grow, w, q, cl, n, u, goal_m[a], [&](Word& x, int h) { if (h >= W || S.wins(x)) return; Word r = Worker::canon(x); if (rank_word(mirror(r)) < rank_word(r)) return; int gl, gr; if (S.look(r, v, gl, gr)) { S.learn(r, gl, gr); return; } float score = S.guess0(v, r); if (!tries.empty()) { auto it = spent.find(Seeker::hash(r)); score *= std::pow(theta, r.m - 11) * std::sqrt(1 + (it == spent.end() ? 0 : it->second) / most); } B.push_back({score, r}); if ((int)B.size() > 4 * many) { std::nth_element(B.begin(), B.begin() + many, B.end(), [](auto& x, auto& y) { return x.first < y.first; }); B.resize(many); } }); });
        for (auto& b : best) all.insert(all.end(), b.begin(), b.end()); std::sort(all.begin(), all.end(), [](auto& x, auto& y) { return x.first < y.first; }); if ((int)all.size() > many) all.resize(many); for (auto& x : all) goals.push_back(x.second), first_guess.push_back(x.first); if (!tries.empty()) for (auto& g : goals) { auto it = spent.find(Seeker::hash(g)); budget.push_back(it == spent.end() ? most : 3 * it->second); } std::map<int, int> by; for (auto& x : goals) by[x.m]++; printf("%zu goals chosen, %.1fs, guess %.2f to %.2f, by end points:", goals.size(), secs(), all[0].first, all.back().first); for (auto& [m, c] : by) printf(" %d:%d", m, c); printf("\n"); fflush(stdout);
    }
    std::atomic<u64> solved{0}, done{0}; std::mutex mu; std::vector<double> cost; u64 wins_by[40] = {}, done_by[40] = {}; std::atomic<bool> ready{false}; std::thread clock([&] { while (!ready) { std::this_thread::sleep_for(std::chrono::milliseconds(50)); if (secs() > limit) over_ = true; } });
    parallel(goals.size(), 1, [&](int t, u64 a, u64) { if (over_ || secs() > limit) { over_ = true; return; } u64 v = wk[t].visits; const double b = a < budget.size() ? budget[a] : most; bool r = wk[t].solve(goals[a], b); solved += r; done++; v = wk[t].visits - v; std::lock_guard<std::mutex> g(mu); wins_by[goals[a].m] += r && v > 1; done_by[goals[a].m]++; if (!r && !over_) used.push_back({Seeker::hash(goals[a]), b}); if (r) cost.push_back(v); if (show) printf("%s %s after %llu positions, %.1fs, cost %.0f, guess %.3f\n", text(goals[a]).c_str(), r ? "WON" : "open", (unsigned long long)v, secs(), wk[t].t[0].cost, a < first_guess.size() ? first_guess[a] : 0.f), fflush(stdout); });
    ready = true; clock.join(); if (!tries.empty()) { FILE* f = fopen(tries.c_str(), "ab"); for (auto& x : used) { struct { u64 h; double v; } y{x.first, x.second}; fwrite(&y, 16, 1, f); } fclose(f); } printf("  goals won by search:"); for (int i = 0; i < 40; i++) if (done_by[i]) printf(" %d:%llu/%llu", i, (unsigned long long)wins_by[i], (unsigned long long)done_by[i]); printf("\n");
    u64 v = 0, l = 0, by[40] = {}; for (auto& x : wk) { v += x.visits; l += x.learned; for (int i = 0; i < 40; i++) by[i] += x.bysize[i]; } std::sort(cost.begin(), cost.end()); printf("%llu of %zu goals won, %llu positions, %llu windows learned, %.1fs (%.2f ms per position)", (unsigned long long)solved, goals.size(), (unsigned long long)v, (unsigned long long)l, secs(), 1000 * secs() * THREADS / std::max<u64>(1, v)); if (!cost.empty()) printf(", positions per solved goal: middle %.0f, 90%% %.0f", cost[cost.size() / 2], cost[cost.size() * 9 / 10]); printf("\n  learned by end points:"); for (int i = 0; i < 40; i++) if (by[i]) printf(" %d:%llu", i, (unsigned long long)by[i]); printf("\n");
    if (!save.empty()) { ONEFIT = true; std::vector<std::vector<u64>> keep(THREADS); parallel(S_.lines * 8, 4096, [&](int t, u64 a, u64 b) { for (u64 i = a; i < b; i++) if (u64 k = S_.t[i]) if (!cut || (int)(k & 31) <= cut) if (wk[t].prepare(k)) keep[t].push_back(k); }); FILE* o = fopen(save.c_str(), "wb"); u64 n = 0; for (auto& k : keep) n += k.size(); u64 h[8] = {(u64)W, (u64)K, (u64)M, 1, 0, (u64)(cut ? cut : M), 99, n}; fwrite(h, 8, 8, o); for (auto& k : keep) fwrite(k.data(), 8, k.size(), o); fclose(o); printf("  %llu windows saved\n", (unsigned long long)n); }
    if (!dump.empty()) { FILE* o = fopen(dump.c_str(), "w"); for (auto& x : wk) fputs(x.dumped.c_str(), o); fclose(o); }
    if (!news.empty()) {                                      // windows that are not in the first file: learned now or before
        std::vector<u64> all = extra, keep; for (auto& x : wk) all.insert(all.end(), x.fresh_.begin(), x.fresh_.end()); std::sort(all.begin(), all.end()); all.erase(std::unique(all.begin(), all.end()), all.end()); for (u64 x : all) if (!std::binary_search(k.begin(), k.end(), x) && wk[0].prepare(x)) keep.push_back(x);
        FILE* o = fopen(news.c_str(), "wb"); u64 h[8] = {(u64)W, (u64)K, (u64)M, 1, 0, (u64)M, 99, keep.size()}; fwrite(h, 8, 8, o); fwrite(keep.data(), 8, keep.size(), o); fclose(o); printf("  %zu learned windows kept\n", keep.size());
    }
}
#endif
