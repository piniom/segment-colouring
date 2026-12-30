#!/bin/bash
# Makes rowg.cpp from graph.cpp (branch claude/project-thread-q8qdk2, commit 8ac5589) and builds it.      ./rowg.sh path/to/graph.cpp
# rowg = graph with one more limit, row=D: only windows are kept that are a row of separate groups plus at most D end points of other intervals. A row of separate groups = cliques one after the other,
# each one ends before the next one begins. ends=S still limits all end points. Every window that is found is a true win, so a win is a win; "loses" only means: not with these two limits.
#   ./rowg 6 10 4 ends=13 from=10 row=2                 a win, as with graph
#   ./rowg 6 11 4 ends=30 from=20 row=3                 8,077,085,275 windows in 4.9 million nodes, about two minutes
# Up to 40 end points, plan= and list= only up to 31. By Claude, not reviewed by a person.
set -e
cp "$1" rowg.cpp
SHAPE=$(cat <<'EOF'
// ---- which boards are looked at: only those that are a row of separate groups and at most ROWD end points of other intervals. Only the pattern of beginnings and ends counts, so this is a small machine:
// a state = for every way to say which open intervals belong to the row (bit i = the i-th oldest) and for "the group can still grow" / "it has begun to end" the least number of other end points so far
static int ROWD = -1; static std::vector<int> NB{0, 1}, NE{0, 1}; static int ST0[MAXW + 1];      // next state after a beginning and after an end, 0 = not allowed; first states
static void shape_tables(int d) {
    struct St { int h; std::vector<u8> c; }; const u8 INF = d + 1; std::vector<St> st; std::unordered_map<std::string, int> id;
    auto number = [&](St s) -> int {
        const int n = 1 << s.h; s.c[0] = std::min(s.c[0], s.c[n]); s.c[n] = INF; for (int p = 0; p < n; p++) if (s.c[p] <= s.c[n + p]) s.c[n + p] = INF; bool any = false; for (u8& x : s.c) { x = std::min(x, INF); any |= x < INF; } if (!any) return -1;
        std::string k((char*)s.c.data(), s.c.size()); auto it = id.find(k); if (it != id.end()) return it->second; id[k] = st.size(); st.push_back(s); return st.size() - 1; };
    std::vector<int> b, e, first(W + 1, -1); for (int o = 0; o < W; o++) { St s{o, std::vector<u8>(2 << o, INF)}; for (int p = 0; p < 1 << o; p++) s.c[p] = 0; first[o] = number(s); }
    for (size_t i = 0; i < st.size(); i++) {
        const St s = st[i]; const int n = 1 << s.h; int x = -1, y = -1;
        if (s.h < W) { St t{s.h + 1, std::vector<u8>(4 * n, INF)}; for (int ph = 0; ph < 2; ph++) for (int p = 0; p < n; p++) { const int c = s.c[ph * n + p]; if (c >= INF) continue; auto put = [&](int q, int v) { t.c[q] = std::min<int>(t.c[q], v); }; put(ph * 2 * n + p, c + 1); if (!ph) put(p | n, c); } x = number(t); }
        if (s.h) { St t{s.h - 1, std::vector<u8>(n, INF)}; for (int ph = 0; ph < 2; ph++) for (int p = 0; p < n; p++) { const int c = s.c[ph * n + p]; if (c >= INF) continue; const int q = p >> 1; if (p & 1) t.c[n / 2 + q] = std::min<int>(t.c[n / 2 + q], c); else t.c[ph * (n / 2) + q] = std::min<int>(t.c[ph * (n / 2) + q], c + 1); } y = number(t); }
        b.push_back(x); e.push_back(y);
    }
    // states after which the same can follow are one state
    const int n = st.size(); std::vector<int> cl(n, 0); int m = 1; for (;;) { std::unordered_map<u64, int> c; std::vector<int> z(n); for (int i = 0; i < n; i++) { const u64 k = ((u64)(cl[i] + 2) << 42) | (u64)(b[i] < 0 ? 1 : cl[b[i]] + 2) << 21 | (u64)(e[i] < 0 ? 1 : cl[e[i]] + 2); z[i] = c.emplace(k, c.size()).first->second; } cl = z; if ((int)c.size() == m) break; m = c.size(); }
    NB.assign(m + 1, 0); NE.assign(m + 1, 0); for (int i = 0; i < n; i++) { NB[cl[i] + 1] = b[i] < 0 ? 0 : cl[b[i]] + 1; NE[cl[i] + 1] = e[i] < 0 ? 0 : cl[e[i]] + 1; } for (int o = 0; o < W; o++) ST0[o] = first[o] < 0 ? 0 : cl[first[o]] + 1; printf("rows with at most %d other end points: %d states, %d after merging\n", d, n, m);
}
static inline u32 shape_letters(int fx) { return (NE[fx] ? 1u : 0) | (NB[fx] ? ~1u : 0); }
EOF
)
export SHAPE
p() { perl -0pi -e "$1" rowg.cpp; }
p 's/MAXM = 31, NONE = 99;/MAXM = 40, NONE = 99;/ or die "graph.cpp is another version"'
p 's/struct Pos \{ i8 hb, ub, k, hold, len, after, ro, rc, n; i16 size; i8 edge, p; \};/$ENV{SHAPE} . "\nstruct Pos { i8 hb, ub, k, hold, len, after, ro, rc, n; i16 size; i8 edge, p; int fx; };"/e or die "Pos"'
p 's/t\.len\+\+; if \(!r\) \{ t\.hb--;/t.len++; t.fx = r ? NB[t.fx] : NE[t.fx]; if (!r) { t.hb--;/ or die "go"'
p 's/P\.ro = ro; P\.rc = rc; return x\.may \|\| x\.closable;/x.may &= shape_letters(P.fx); P.ro = ro; P.rc = rc; return x.may || x.closable;/ or die "init"'
p 's/if \(P\.n >= CAP\) q &= 1; if \(!all\)/if (P.n >= CAP) q &= 1; q &= shape_letters(P.fx); if (!all)/ or die "pre"'
p 's/z = \(CAP < 99 \? P\.n : 0\) \| lim << 8;/z = (u64)((CAP < 99 ? P.n : 0) | lim << 8) | (u64)P.fx << 16;/ or die "name"'
p 's/\(i8\)o, \(i16\)\(CTX \* o\), 0, 0\};/(i8)o, (i16)(CTX * o), 0, 0, ROWD < 0 ? 1 : ST0[o]}; if (!t.P.fx) return NONE_;/ or die "run"'
p 's/else if \(\(v = val\("near="\)\)\)/else if ((v = val("row="))) ROWD = atoi(v); else if ((v = val("near=")))/ or die "option"'
p 's/turner\.open\(\);\n/turner.open(); if (ROWD >= 0) shape_tables(ROWD);\n/ or die "main"'
# numbers of windows hold at most 31 letters (only for plans and lists), the search itself can go further
p 's/int n = MAXM; while \(n && letter\(k, n - 1\) == 15\) n--; return n;/int n = 31; while (n && letter(k, n - 1) == 15) n--; return n;/ or die "len_of"'
p 's/\(\(u128\)1 << 4 \* \(MAXM - m\)\) - 1/((u128)1 << 4 * (31 - m)) - 1/ or die "ends_at"'
p 's/static u128 encode\(const Word& w\) \{ /static u128 encode(const Word& w) { if (w.m > 31) die("plans and lists of windows go up to 31 letters only"); / or die "encode"'
g++ -O2 -march=native -std=c++17 -pthread rowg.cpp -o rowg && echo "rowg is ready"
