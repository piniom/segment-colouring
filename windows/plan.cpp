// Which windows does a win need? The first half of proof2 for order files that are larger than the memory: about 4 bytes per window of the file.
// Every window gets an insert that needs only windows found before it (earlier in the file); windows that are needed anyway are free.
//   usage: plan <order file> <threads> <plan file> [weight of a new window per doubling of its place, 0.3]
// Plan file: place, end points, window, window with the insert Z, in order of discovery; the last line is the empty board. strategy.cpp makes a strategy file from it.
#define NO_MAIN
#include "win3.cpp"
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <fcntl.h>
#include <unistd.h>
static const u64* rec; static u64 R; static int SH = 0;       // the numbers in the file, how many, 2^SH of them are a block
static const u64 EMPTY = ~0ull; static const u32 NONE = ~0u;
// one entry for a window and its mirror image: 32 bits of its hash and the first block in which it occurs. A wrong "yes" is possible (about 2 in a billion questions), so
// everything that a plan uses is looked up in the file as well
struct Small {
    u32* f = nullptr; u16* t = nullptr; u64 n = 0; void reset(u64 slots) { n = slots; f = (u32*)big_alloc(n * 4); t = (u16*)big_alloc(n * 2); }
    static u32 mark(u64 h) { return (u32)h ? (u32)h : 1; } u64 at(u64 h) const { return (u64)((u128)h * n >> 64); }
    void add(u64 low, u16 block) { const u64 h = mix(low); const u32 m = mark(h); const u16 v = ~block; for (u64 i = at(h);; i = i + 1 == n ? 0 : i + 1) { u32 y = __atomic_load_n(f + i, __ATOMIC_RELAXED); if (!y && __atomic_compare_exchange_n(f + i, &y, m, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) y = m; if (y == m) { u16 o = __atomic_load_n(t + i, __ATOMIC_RELAXED); while (o < v && !__atomic_compare_exchange_n(t + i, &o, v, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {} return; } } }
    void ask(u64 low) const { __builtin_prefetch(f + at(mix(low))); }
    u32 find(u64 low) const { const u64 h = mix(low); const u32 m = mark(h); for (u64 i = at(h);; i = i + 1 == n ? 0 : i + 1) { if (f[i] == m) return (u16)~t[i]; if (!f[i]) return NONE; } }
};
static Small all_;
static u64 other(u64 key) { Word w; unrank(key, w); return rank_word(mirror(w)); }
static u32 exact(u64 low, u32 block) { const u64 mir = other(low), a = (u64)block << SH, b = std::min<u64>(R, a + (1ull << SH)); for (u64 i = a; i < b; i += 16) { const u64 e = std::min(b, i + 16); u64 any = 0; for (u64 j = i; j < e; j++) any |= (rec[j] == low) | (rec[j] == mir); if (any) for (u64 j = i; j < e; j++) if (rec[j] == low || rec[j] == mir) return j; } return NONE; }
struct Keys { u64 k[MAXM + 4][MAXM + 4]; };                   // k[b][e]: number of the window of letters b..e-1, 0: cut with a full clique or too long
static void keys_of(const Word& f, int b1, int e0, Keys& K_) {
    u8 q[MAXM + MAXW + 4]; int cl[MAXM + 6], nn[MAXM + 6], c0 = 0, n = f.o; for (int i = 0; i < n; i++) q[i] = i;
    for (int e = 0; e <= f.m; e++) { cl[e] = c0; nn[e] = n; if (e == f.m) break; if (f.a[e] < 0) c0++; else q[n++] = f.a[e]; }
    for (int b = 0; b <= b1 && b < f.m; b++) { if (nn[b] - cl[b] >= W) { for (int e = b + 1; e <= f.m; e++) K_.k[b][e] = 0; continue; } Cur c; c.root(q + cl[b], nn[b] - cl[b], SMAX); int k = cl[b];
        for (int e = b; e < f.m; e++) { if (e - b >= M) { K_.k[b][e + 1] = 0; continue; } const int z = f.a[e], j = z < 0 ? 0 : c.index(z); K_.k[b][e + 1] = e + 1 >= e0 && nn[e + 1] - cl[e + 1] < W ? Worker::child_key(c, j) : 0; if (e - b + 1 >= M) continue; if (z < 0) c.pop(q[k++]); else c.push(z, j); } }
}
static Word with_insert(const Word& w, int gl, int gr, int col) { Word f; f.o = w.o; f.m = 0; for (int e = 0; e <= w.m; e++) { if (e == gl) f.a[f.m++] = col; if (e == gr) f.a[f.m++] = -1; if (e < w.m) f.a[f.m++] = w.a[e]; } return f; }
template <class F> static void inserts(const Word& w, F go) {
    u8 q[MAXM + MAXW + 4]; int cl[MAXM + 4], nn[MAXM + 4], c0 = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i;
    for (int e = 0; e <= w.m; e++) { cl[e] = c0; nn[e] = n; if (e == w.m) break; if (w.a[e] < 0) c0++; else q[n++] = w.a[e]; } u32 used = 0; for (int i = 0; i < n; i++) used |= 1u << q[i];
    for (int gl = 0; gl <= w.m; gl++) for (int gr = gl; gr <= w.m && nn[gr] - cl[gr] < W; gr++) if (cl[gr] == nn[gl]) { u32 blk = 0; for (int i = cl[gl]; i < nn[gr]; i++) blk |= 1u << q[i]; u32 ids = used & ~blk; if (used != (1u << K) - 1) ids |= 1u << __builtin_ctz(~used); go(gl, gr, ids); }
}
struct Entry { int gl, gr; u32 rank; };                       // for the orientation with the smaller number
struct Need { u64 low; u32 block, rank; };
struct Job { u64 at; u32 bound; int gl, gr; std::vector<Need> need; };
static std::unordered_map<u64, Entry> plan; static std::unordered_set<u64> bad; static std::mutex lock_;
struct Finder {                                               // all stored windows with a letter of the insert
    Keys a, b; u64 low[1024]; int n; std::vector<Need> hit;
    void go(const Word& f, int gl, int gr) {                  // the insert has the letters gl and gr + 1
        const Word g = mirror(f); keys_of(f, gr + 1, gl + 1, a); keys_of(g, f.m - gl - 1, f.m - gr - 1, b); n = 0; hit.clear();
        for (int x = 0; x <= gr + 1 && x < f.m; x++) for (int y = std::max(x + 1, gl + 1); y <= f.m; y++) { const u64 k = a.k[x][y]; if (!k) continue; const u64 l = std::min(k, b.k[f.m - y][f.m - x]); all_.ask(l); low[n++] = l; }
        for (int i = 0; i < n; i++) { const u32 c = all_.find(low[i]); if (c != NONE) hit.push_back({low[i], c, NONE}); }
    }
};
int main(int argc, char** argv) {
    int fd = open(argv[1], O_RDONLY); if (fd < 0) return 2; const u64 bytes = lseek(fd, 0, SEEK_END); const u64* h = (const u64*)mmap(nullptr, bytes, PROT_READ, MAP_SHARED, fd, 0); if (h == MAP_FAILED) return 2;
    W = h[0]; K = h[1]; M = h[2]; SA = h[3]; SB = h[4]; SMAX = h[5]; NCAP = h[6]; CTX = SB; WC = SA; WO = SA + SB; THREADS = atoi(argv[2]); const double weight = argc > 4 ? atof(argv[4]) : 0.3; rec = h + 8; R = h[7]; if ((bytes - 64) / 8 != R) { printf("file is cut off\n"); return 2; }
    build_tables(); while (R >> SH >= 65000) SH++; all_.reset(R / 2 * 4 / 3 + R / 64 + 64); const auto t0 = std::chrono::steady_clock::now(); auto secs = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }; std::atomic<u64> single{0};
    { std::vector<u64> k(1 << 24); u64 at = 0; lseek(fd, 64, SEEK_SET); while (at < R) { size_t want = std::min<u64>(k.size(), R - at) * 8, got = 0; while (got < want) { ssize_t x = read(fd, (char*)k.data() + got, want - got); if (x <= 0) return 2; got += x; } posix_fadvise(fd, 64 + at * 8, want, POSIX_FADV_DONTNEED);
        parallel(want / 8, 4096, [&](int, u64 a, u64 b) { std::vector<u64> l(b - a); for (u64 i = a; i < b; i++) { l[i - a] = std::min(k[i], other(k[i])); all_.ask(l[i - a]); } for (u64 i = a; i < b; i++) all_.add(l[i - a], (at + i) >> SH); }); at += want / 8; if (at >> 26 != (at - want / 8) >> 26) { printf("  %llu windows read, %.0f s\n", (unsigned long long)at, secs()); fflush(stdout); } } }
    u64 used = 0; for (u64 i = 0; i < all_.n; i += 97) used += all_.f[i] != 0; printf("%llu windows read, %.0f s, table %.0f%% full\n", (unsigned long long)R, secs(), 100.0 * used / (all_.n / 97.0)); fflush(stdout);
    // ---- latest first
    std::vector<double> cost_of(65536); for (u32 i = 0; i < 65536; i++) cost_of[i] = std::pow(2.0, weight * std::log2(2.0 + (((double)i + 0.5) * (1ull << SH)))); std::vector<Finder> finder(THREADS);
    std::priority_queue<std::pair<u32, u64>> todo; todo.push({NONE, EMPTY}); plan[EMPTY] = {0, 0, NONE}; std::vector<Job> job; u64 done = 0, told = 0, wrong = 0; double last = 0;
    while (!todo.empty()) {
        job.clear(); const size_t most = std::max<size_t>(1, std::min<size_t>(todo.size() / 4, 4096)); while (!todo.empty() && job.size() < most) { job.push_back({todo.top().second, todo.top().first, -1, -1, {}}); todo.pop(); }
        std::atomic<u64> no{0}; parallel(job.size(), 1, [&](int th, u64 a, u64 b) { Finder& F = finder[th]; for (u64 i = a; i < b; i++) for (bool again = true; again;) { again = false; Job& J = job[i]; J.gl = -1; J.need.clear(); Word w; if (J.at == EMPTY) { w.o = 0; w.m = 0; } else unrank(J.at, w); double best = 1e300; const u32 B = J.bound == NONE ? 65535 : J.bound >> SH; std::vector<Need> need;
            inserts(w, [&](int gl, int gr, u32 ids) {
                double cost = 1e-6 * (gr - gl); need.clear();
                for (; ids && cost < best; ids &= ids - 1) { const Word f = with_insert(w, gl, gr, __builtin_ctz(ids)); F.go(f, gl, gr); double lo = 1e300; Need nk{0, NONE, NONE};
                    for (Need x : F.hit) { if (x.block > B) continue; if (!bad.empty() && bad.count(x.low)) continue; auto it = plan.find(x.low); if (it != plan.end()) { if (it->second.rank >= J.bound) continue; x.rank = it->second.rank; } else if (x.block == B && (x.rank = exact(x.low, x.block)) >= J.bound) continue;
                        bool have = it != plan.end(); for (auto& y : need) have |= y.low == x.low; const double c = have ? 0 : cost_of[x.block]; if (c < lo) { lo = c; nk = x; } }
                    cost += lo; need.push_back(nk); }
                if (cost < best) { best = cost; J.gl = gl; J.gr = gr; J.need = need; }
            }); if (J.gl < 0) { no++; break; }
            for (auto& x : J.need) if (x.rank == NONE && (x.rank = exact(x.low, x.block)) == NONE) { std::lock_guard<std::mutex> g(lock_); bad.insert(x.low); again = true; } if (again) { std::lock_guard<std::mutex> g(lock_); wrong++; } } });
        if (no) { for (auto& J : job) if (J.gl < 0) { Word w; if (J.at == EMPTY) { w.o = 0; w.m = 0; } else unrank(J.at, w); printf("no insert for %s, place %u\n", text(w).c_str(), J.bound); } return 1; }
        for (auto& J : job) { auto& e = plan[J.at]; e.gl = J.gl; e.gr = J.gr; done++; for (auto& x : J.need) if (plan.emplace(x.low, Entry{-1, -1, x.rank}).second) todo.push({x.rank, x.low}); }
        if (secs() > last + 20) { last = secs(); printf("  %llu windows planned, %zu to do, place %u, %.0f s\n", (unsigned long long)done, todo.size(), job.back().bound, last); fflush(stdout); } (void)told;
    }
    std::vector<std::pair<u32, u64>> v; int by[32] = {}; for (auto& [x, p] : plan) { v.push_back({p.rank, x}); by[x == EMPTY ? 0 : x & 31]++; } std::sort(v.begin(), v.end());
    FILE* o = fopen(argv[3], "w"); if (!o) return 2; for (auto& [r, x] : v) { Word w; if (x == EMPTY) { w.o = w.m = 0; } else unrank(x, w); const Entry p = plan[x]; fprintf(o, "%u %d %s %s\n", r, w.m, text(w).c_str(), text(with_insert(w, p.gl, p.gr, 25)).c_str()); } fclose(o);
    printf("%zu windows are needed (up to mirror images), %llu wrong answers of the table, %.0f s, by end points:", plan.size(), (unsigned long long)wrong, secs()); for (int i = 0; i < 32; i++) if (by[i]) printf(" %d:%d", i, by[i]); printf("\n");
}
