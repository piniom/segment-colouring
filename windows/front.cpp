// For every length m: how many windows with m end points win, according to a file of smallest winning windows.
#define NO_MAIN
#include "win2.cpp"
static std::vector<u64> load(const char* file, int lg = 0) {
    FILE* in = fopen(file, "rb"); u64 h[8]; if (!in || fread(h, 8, 8, in) != 8) { fprintf(stderr, "cannot read %s\n", file); exit(2); }
    W = h[0]; K = h[1]; M = h[2]; SA = h[3]; SB = h[4]; SMAX = h[5]; NCAP = h[6]; CTX = SB; WC = SA; WO = SA + SB; std::vector<u64> k(h[7]); if (fread(k.data(), 8, k.size(), in) != k.size()) exit(2); fclose(in);
    build_tables(); if (!lg) { lg = 16; while ((1ull << lg) < k.size() * 2) lg++; } S_.reset(1ull << lg, 1ull << lg);
    parallel(k.size(), 1024, [&](int, u64 a, u64 b) { for (u64 i = a; i < b; i++) { Word w; unrank(k[i], w); S_.insert(k[i]); S_.add_marks(w); int s = size_of(w), l = least_.load(); while (s < l && !least_.compare_exchange_weak(l, s)) {} } }); return k;
}
#ifndef NO_FRONT
int main(int argc, char** argv) {
    int upto = atoi(argv[2]), from = argc > 4 ? atoi(argv[4]) : 1; THREADS = atoi(argv[3]); load(argv[1]); printf("%s:", argv[1]); std::vector<Worker> wk(THREADS);
    for (int m = from; m <= upto; m++) {
        std::vector<Word> parts; std::atomic<u64> all{0}, won{0}; int cut = std::min(m, 4);
        auto grow = [&](auto&& self, Word& w, u8* q, int cl, int n, int used, int to, auto&& done) -> void {
            if (w.m == to) { done(w, n - cl); return; } int h = n - cl;
            if (h) { w.a[w.m++] = -1; self(self, w, q, cl + 1, n, used, to, done); w.m--; }
            if (h < W) for (int c = 0; c <= used && c < K; c++) { bool ok = true; for (int i = cl; i < n; i++) ok &= q[i] != c; if (!ok) continue; q[n] = c; w.a[w.m++] = c; self(self, w, q, cl, n + 1, std::max(used, c + 1), to, done); w.m--; }
        };
        for (int o = 0; o < W; o++) { Word w; w.o = o; w.m = 0; u8 q[64]; for (int i = 0; i < o; i++) q[i] = i; grow(grow, w, q, 0, o, o, cut, [&](Word& x, int) { parts.push_back(x); }); }
        parallel(parts.size(), 1, [&](int t, u64 a, u64 b) { u64 c = 0, z = 0; for (u64 i = a; i < b; i++) { Word w = parts[i]; u8 q[64]; int cl = 0, n = w.o, u = w.o; for (int j = 0; j < n; j++) q[j] = j; for (int j = 0; j < w.m; j++) if (w.a[j] < 0) cl++; else { q[n++] = w.a[j]; u = std::max(u, w.a[j] + 1); } grow(grow, w, q, cl, n, u, m, [&](Word& x, int h) { if (h >= W) return; c++; z += wk[t].wins(x); }); } all += c; won += z; });
        printf(" %d:%llu/%llu(%.3g%%)", m, (unsigned long long)won, (unsigned long long)all, 100.0 * won / all); fflush(stdout);
    }
    printf("\n");
}
#endif
