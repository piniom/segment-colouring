// Turns a list of needed windows (plan file of plan, proof2, proof3 or slim) into a proof with line numbers for check_proof.
//   usage: write_proof <plan file> <omega> <C> <threads> <proof file>
#define NO_MAIN
#include "win3.cpp"
static std::vector<u64> tk; static std::vector<u32> tv; static u64 TN;      // number of a window (both orientations) -> line
static void put(u64 x, u32 v) { for (u64 i = (u64)((u128)mix(x) * TN >> 64);; i = i + 1 == TN ? 0 : i + 1) { if (!tk[i]) { tk[i] = x; tv[i] = v; return; } if (tk[i] == x) { tv[i] = std::min(tv[i], v); return; } } }
static u32 get(u64 x) { for (u64 i = (u64)((u128)mix(x) * TN >> 64);; i = i + 1 == TN ? 0 : i + 1) { if (tk[i] == x) return tv[i]; if (!tk[i]) return ~0u; } }
static Word read_word(const char* s, int& gl, int& gr) {      // AB[abC]c; Z = the insert (not part of the word)
    Word w; w.o = w.m = 0; gl = gr = -1; bool in = false; for (; *s && *s != ']'; s++) { if (*s == '[') { in = true; continue; } if (*s == 'Z') { gl = w.m; continue; } if (*s == 'z') { gr = w.m; continue; } if (*s >= 'A' && *s <= 'Z') { if (in) w.a[w.m++] = *s - 'A'; else w.o++; } else w.a[w.m++] = -1; } return w; }
int main(int argc, char** argv) {
    if (argc < 6) return 2; W = atoi(argv[2]); K = atoi(argv[3]) - 1; THREADS = atoi(argv[4]); struct Line { std::string a, b; Word w; int gl, gr; }; std::vector<Line> v; { FILE* f = fopen(argv[1], "r"); if (!f) return 2; char line[512], a[128], b[128]; unsigned long long r; int m; while (fgets(line, 512, f)) { if (sscanf(line, "%llu %d %127s %127s", &r, &m, a, b) != 4) return 2; Line l; l.a = a; l.b = b; l.w = read_word(a, l.gl, l.gr); read_word(b, l.gl, l.gr); M = std::max(M, m); v.push_back(l); } fclose(f); }
    SMAX = M; CTX = 0; WC = WO = 1; build_tables(); TN = v.size() * 4 + 64; tk.resize(TN); tv.resize(TN); for (u32 i = 0; i < v.size(); i++) if (v[i].w.o || v[i].w.m) { put(rank_word(v[i].w), i); put(rank_word(mirror(v[i].w)), i); }
    std::vector<std::string> out(v.size()); std::atomic<u64> bad{0};
    parallel(v.size(), 64, [&](int, u64 a0, u64 b0) { for (u64 at = a0; at < b0; at++) {
        const Line& l = v[at]; const Word& w = l.w; std::string s = std::to_string(at + 1) + " " + l.a + " " + l.b; u8 q[MAXM + MAXW + 4]; int cl[MAXM + 6], nn[MAXM + 6], c0 = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i;
        for (int e = 0; e <= w.m; e++) { cl[e] = c0; nn[e] = n; if (e == w.m) break; if (w.a[e] < 0) c0++; else q[n++] = w.a[e]; } u32 used = 0, met = 0; for (int i = 0; i < n; i++) used |= 1u << q[i]; for (int i = cl[l.gl]; i < nn[l.gr]; i++) met |= 1u << q[i];
        u32 ids = used & ~met; const u32 fresh = __builtin_popcount(used) < K ? 1u << __builtin_ctz(~used) : 0;
        for (u32 left = ids | fresh; left; left &= left - 1) { const int col = __builtin_ctz(left); Word f; f.o = w.o; f.m = 0; for (int e = 0; e <= w.m; e++) { if (e == l.gl) f.a[f.m++] = col; if (e == l.gr) f.a[f.m++] = -1; if (e < w.m) f.a[f.m++] = w.a[e]; }
            int cl2[MAXM + 6], nn2[MAXM + 6], c1 = 0, k2 = f.o; u8 p[MAXM + MAXW + 4]; for (int i = 0; i < k2; i++) p[i] = i; for (int e = 0; e <= f.m; e++) { cl2[e] = c1; nn2[e] = k2; if (e == f.m) break; if (f.a[e] < 0) c1++; else p[k2++] = f.a[e]; } u32 best = ~0u;
            for (int b = 0; b <= l.gr + 1 && b < f.m; b++) { if (nn2[b] - cl2[b] >= W) continue; Cur c; c.root(p + cl2[b], nn2[b] - cl2[b], SMAX); int k = cl2[b]; for (int e = b; e < f.m && e - b < M; e++) { const int z = f.a[e], j = z < 0 ? 0 : c.index(z); if (nn2[e + 1] - cl2[e + 1] < W) best = std::min(best, get(Worker::child_key(c, j))); if (e - b + 1 >= M) break; if (z < 0) c.pop(p[k++]); else c.push(z, j); } }
            if (best >= at) { bad++; continue; } s += ' '; s += (1u << col) == fresh ? std::string("new") : std::string(1, (char)('A' + col)); s += ':' + std::to_string(best + 1); }
        out[at] = s + "\n"; } });
    if (bad) { printf("%llu answers have no earlier window\n", (unsigned long long)bad); return 1; }
    FILE* o = fopen(argv[5], "w"); if (!o) return 2; fprintf(o, "%d %d\n", W, K + 1); for (auto& s : out) fwrite(s.data(), 1, s.size(), o); if (fclose(o)) return 1; printf("%s: %zu lines\n", argv[5], out.size());
}
