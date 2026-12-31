// All favourable neighbours inside a row of stable blocks, for any number of colours.
// Row: blocks X = x1..xk (same colours everywhere), other intervals pass k own end points. t = k + m - 1.
// L = the t intervals open at the left cut, R = the t intervals open at the right cut, nothing else in between.
// Favourable: common colours form a complete anti-diagonal (word of 2t letters with a period p, t <= p <= 2t, no other repeats).
// Overlaps l_i r_j only for i + j <= t - c, c = number of common colours.
//   ./gapfav k m > file        format of gapw: open others, phase, word (0 = oldest other ends, r = r-th closed colour or new, | = own end point)
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <set>
#include <algorithm>
using namespace std;
static int k, m, t, W, PER; static set<string> out;
struct It { int own; int col; int pass; };   // own = index 0..k-1 or -1, col for others, pass = own end points passed
struct St { vector<It> L, R; int gone; int ph; vector<int> closed; int used; vector<pair<int,int>> ov; string w; int o0, a0; };
static void done(const St& s) {
    // colours of L from far to near: L[0..t-1], R near to far: R[0..t-1]
    vector<int> word; auto c = [&](const It& x) { return x.own >= 0 ? -1 - x.own : x.col; }; for (auto& x : s.L) word.push_back(c(x)); for (auto& x : s.R) word.push_back(c(x)); int p = 0, cnt = 0;
    for (int i = 0; i < 2 * t; i++) for (int j = i + 1; j < 2 * t; j++) if (word[i] == word[j]) { if (!p) p = j - i; if (p != j - i) return; cnt++; }
    if (cnt && (p < t || cnt != 2 * t - p)) return; const int lim = t - cnt; for (auto& q : s.ov) if (q.first + q.second > lim) return;
    out.insert(to_string(s.o0) + " " + to_string(s.a0) + " " + s.w + ".");
}
static void go(St& s) {
    if (s.gone == t && (int)s.R.size() == t) { done(s); return; }
    // open intervals in order: L[gone..], R
    auto oldest = [&]() -> const It* { if (s.gone < t) return &s.L[s.gone]; return nullptr; };
    const It* f = oldest();
    // oldest other among open ones that belongs to L (nothing of R may end)
    // 1. the first open interval of L ends if it is another one that passed k own end points
    if (f && f->own < 0 && f->pass >= k) { St n = s; n.closed.insert(n.closed.begin(), f->col); n.gone++; n.w += '0'; go(n); }
    // 2. next own end point
    {
        const bool beg = s.ph < k; bool ok = true; St n = s; 
        if (beg) { if ((int)s.R.size() >= t) ok = false; else { for (int i = s.gone; i < t; i++) n.ov.push_back({t - i, (int)s.R.size() + 1}); n.R.push_back({s.ph, 0, 0}); } }
        else { if (!f || f->own != s.ph - k) ok = false; else n.gone++; }      // an own interval ends: it has to be the first open one
        if (ok) { for (auto& x : n.L) if (x.own < 0) x.pass++; for (auto& x : n.R) if (x.own < 0) x.pass++; n.ph = (s.ph + 1) % PER; n.w += '|'; 
            for (auto& q : n.ov) if (q.first + q.second > t) ok = false; if (ok) go(n); }
    }
    // 3. another interval begins
    if ((int)s.R.size() < t) {
        for (int r = 1; r <= (int)s.closed.size() + 1; r++) {
            St n = s; int col; if (r <= (int)s.closed.size()) { col = s.closed[r - 1]; n.closed.erase(n.closed.begin() + r - 1); } else col = n.used++;
            bool ok = true; for (int i = s.gone; i < t; i++) { n.ov.push_back({t - i, (int)s.R.size() + 1}); if (t - i + (int)s.R.size() + 1 > t) ok = false; } if (!ok) break;
            n.R.push_back({-1, col, 0}); n.w += (char)('0' + r); go(n);
        }
    }
}
int main(int c, char** v) {
    k = atoi(v[1]); m = atoi(v[2]); t = k + m - 1; W = k + m; PER = 2 * k;
    for (int a = 0; a < PER; a++) {
        const int own = min(a, PER - a), o = t - own; if (o < 0) continue;
        // order of L: own ones open at phase a, others with their numbers of passed own end points (decreasing in the order of beginnings)
        // an other that passed p own end points began at phase a - p. Own x_i began at the step from phase i to i + 1.
        vector<int> ps(o); auto rec = [&](auto& self, int i, int maxp) -> void {
            if (i == o) {
                // build the order by time of beginning: own x_i (i in open set) began after passing: number of own end points since its beginning (itself not counted)
                struct E { int age2; It x; }; vector<E> e; if (a <= k) for (int q = 0; q < a; q++) e.push_back({2 * (a - q) - 1, {q, 0, 0}}); else for (int q = a - k; q < k; q++) e.push_back({2 * (a - q) - 1, {q, 0, 0}});
                for (int j = 0; j < o; j++) e.push_back({2 * ps[j], {-1, j, ps[j]}}); stable_sort(e.begin(), e.end(), [](const E& x, const E& y) { return x.age2 > y.age2; });
                St s; int num = 0; for (auto& x : e) { It y = x.x; if (y.own < 0) y.col = num++; s.L.push_back(y); } s.gone = 0; s.ph = a; s.used = o; s.o0 = o; s.a0 = a; go(s); return;
            }
            for (int p = maxp; p >= 0; p--) { ps[i] = p; self(self, i + 1, p); }
        }; rec(rec, 0, k);
    }
    for (auto& s : out) puts(s.c_str()); fprintf(stderr, "%zu windows\n", out.size());
}
