// Counts the positions with few intervals that win because of a file of windows: all boards with n intervals and all walls.
// usage: count <file> <largest n> <threads>
#define NO_MAIN
#include "win2.cpp"
int main(int argc, char** argv) {
    FILE* in = fopen(argv[1], "rb"); u64 h[8]; if (!in || fread(h, 8, 8, in) != 8) return 2; W = h[0]; K = h[1]; M = h[2]; SA = h[3]; SB = h[4]; SMAX = h[5]; NCAP = h[6]; CTX = SB; WC = SA; WO = SA + SB;
    std::vector<u64> k(h[7]); if (fread(k.data(), 8, k.size(), in) != k.size()) return 2; fclose(in); int S = atoi(argv[2]); THREADS = atoi(argv[3]); build_tables(); int lg = 20; while ((1ull << lg) < k.size() * 5 / 2) lg++; S_.reset(1ull << lg, 1ull << lg);
    parallel(k.size(), 4096, [&](int, u64 a, u64 b) { for (u64 i = a; i < b; i++) { Word w; unrank(k[i], w); S_.insert(k[i]); S_.add_marks(w); int s = size_of(w), l = least_.load(); while (s < l && !least_.compare_exchange_weak(l, s)) {} } });
    printf("%s:", argv[1]);
    for (int n = 1; n <= S; n++) {
        struct Part { Word w; int cl, used, open; u32 on; u8 q[MAXM + MAXW]; }; std::vector<Part> parts; std::atomic<u64> wins{0}, all{0};
        // letters of a complete board: n left ends and n right ends
        auto grow = [&](auto&& self, Part& p, int left, int stop, auto&& done) -> void {
            if (p.w.m == stop || (left == n && p.open == 0)) { done(p, left); return; }
            if (p.open) { p.w.a[p.w.m++] = -1; u32 on = p.on; p.on &= ~(1u << p.q[p.cl]); p.cl++; p.open--; self(self, p, left, stop, done); p.open++; p.cl--; p.on = on; p.w.m--; }
            if (left < n && p.open < W) for (int c = 0; c <= p.used && c < K; c++) if (!(p.on >> c & 1)) { int us = p.used; p.w.a[p.w.m++] = c; p.q[left] = c; p.on |= 1u << c; p.used = std::max(us, c + 1); p.open++; self(self, p, left + 1, stop, done); p.open--; p.used = us; p.on &= ~(1u << c); p.w.m--; }
        };
        std::vector<int> lefts; Part z{}; grow(grow, z, 0, std::min(2 * n, 8), [&](Part& p, int left) { parts.push_back(p); lefts.push_back(left); });
        std::vector<Worker> wk(THREADS);
        parallel(parts.size(), 1, [&](int t, u64 a, u64 b) { u64 w1 = 0, w2 = 0; Worker& w = wk[t]; for (u64 i = a; i < b; i++) { Part p = parts[i]; grow(grow, p, lefts[i], 2 * n, [&](Part& p, int) {
            const Word& f = p.w; int lead = 0, trail = 0; while (f.a[lead] >= 0) lead++; while (f.a[f.m - 1 - trail] < 0) trail++; lead = std::min(lead, W - 1); trail = std::min(trail, W - 1);
            for (int F0 = 0; F0 <= lead; F0++) {              // the first cut at which a stored window is complete
                int m = 2 * n - F0, end = 99; Live L[MAXM + 6]; int k = 0, cl = 0, nn = F0; for (int e = 0; e < m; e++) { if (nn - cl < W && w.start(L[k], p.q + cl, nn - cl, SMAX)) k++; int z = f.a[F0 + e]; if (w.advance(L, k, z, z < 0 ? p.q[cl] : 0, L)) { end = F0 + e + 1; break; } if (z < 0) cl++; else nn++; }
                for (int B0 = 0; B0 <= trail && F0 + B0 <= 2 * n; B0++) { w2++; w1 += 2 * n - B0 >= end; }
            } }); } wins += w1; all += w2; });
        printf(" %d:%llu/%llu", n, (unsigned long long)wins, (unsigned long long)all); fflush(stdout);
    }
    printf("\n");
}
