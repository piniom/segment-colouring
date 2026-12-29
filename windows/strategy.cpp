// A strategy file for Builder from a list of needed windows (plan file of plan, proof2, proof3 or slim). The second half of proof2 with several threads and
// little memory: positions are written as soon as they are known, only a 64-bit hash of each stays in memory.
//   usage: strategy <plan file> <omega> <C> <threads> <strategy file>        The lines come in no order; "sort" puts them in one.
#define NO_MAIN
#include "win3.cpp"
#include <queue>
struct Rule { int gl, gr; };                                  // cuts of the insert, for the orientation with the smaller number
static std::vector<Rule> rule; static std::vector<u64> tk; static std::vector<u32> tv; static u64 TN;      // number of a window (both orientations) -> line of the plan
static void put(u64 x, u32 v) { for (u64 i = (u64)((u128)mix(x) * TN >> 64);; i = i + 1 == TN ? 0 : i + 1) { if (!tk[i]) { tk[i] = x; tv[i] = v; return; } if (tk[i] == x) { tv[i] = std::min(tv[i], v); return; } } }
static u32 get(u64 x) { for (u64 i = (u64)((u128)mix(x) * TN >> 64);; i = i + 1 == TN ? 0 : i + 1) { if (tk[i] == x) return tv[i]; if (!tk[i]) return ~0u; } }
static constexpr int MOST = 25;                               // most intervals on a board
struct Pos { u8 n, front, back; u8 col[MOST]; u64 ev; };      // intervals, walls, colours in order; bit g of ev: end g is a left end
static bool left_end(const Pos& p, int g) { return p.ev >> g & 1; }
static int show(const Pos& p, char* s) { int k = 0, up = 0, down = 0, nm[32], u = 0; std::fill(nm, nm + 32, -1); for (int g = 0; g <= 2 * p.n; g++) { if (g == p.front) s[k++] = '['; if (g == p.back) s[k++] = ']'; if (g == 2 * p.n) break; const bool L = left_end(p, g); const int c = L ? p.col[up++] : p.col[down++]; if (nm[c] < 0) nm[c] = u++; s[k++] = (L ? 'A' : 'a') + nm[c]; } s[k] = 0; return k; }
static Pos flip(const Pos& p) { Pos q{}; q.n = p.n; const int m = 2 * p.n; for (int g = 0; g < m; g++) if (!left_end(p, m - 1 - g)) q.ev |= 1ull << g; for (int i = 0; i < p.n; i++) q.col[i] = p.col[p.n - 1 - i]; q.front = m - p.back; q.back = m - p.front; return q; }
static Pos drop_first(const Pos& p) { Pos q{}; q.n = p.n - 1; int e = 0; while (left_end(p, e)) e++; const u64 low = p.ev >> 1 & ((1ull << (e - 1)) - 1), high = p.ev >> (e + 1); q.ev = low | high << (e - 1); for (int i = 1; i < p.n; i++) q.col[i - 1] = p.col[i]; q.front = e - 1; q.back = p.back - 2; return q; }
static Pos insert(const Pos& p, int gl, int gr, int c) { if (p.n == MOST) { printf("more than %d intervals on the board\n", MOST); exit(2); } Pos q{}; q.n = p.n + 1; const u64 a = p.ev & ((1ull << gl) - 1), b = p.ev >> gl & ((1ull << (gr - gl)) - 1), d = p.ev >> gr; q.ev = a | 1ull << gl | b << (gl + 1) | d << (gr + 2); const int at = __builtin_popcountll(a); for (int i = 0; i < at; i++) q.col[i] = p.col[i]; q.col[at] = c; for (int i = at; i < p.n; i++) q.col[i + 1] = p.col[i]; q.front = p.front; q.back = p.back + 2; return q; }
static u64 hash_of(const char* s, int n) { u64 h = 0x9E3779B97F4A7C15ull * (n + 1); for (int i = 0; i < n; i += 8) { u64 x = 0; memcpy(&x, s + i, std::min(8, n - i)); h = (h ^ x) * 0xD6E8FEB86659FD93ull; h ^= h >> 32; h *= 0x9E3779B97F4A7C15ull; h ^= h >> 29; } return h ? h : 1; }
struct Shard { std::mutex m; std::vector<u64> t = std::vector<u64>(1024); u64 n = 0; bool add(u64 h) { std::lock_guard<std::mutex> g(m); if (2 * n > t.size()) { std::vector<u64> o(t.size() * 2); for (u64 x : t) if (x) { u64 i = x >> 12 & (o.size() - 1); while (o[i]) i = (i + 1) & (o.size() - 1); o[i] = x; } t.swap(o); } u64 i = h >> 12 & (t.size() - 1); while (t[i]) { if (t[i] == h) return false; i = (i + 1) & (t.size() - 1); } t[i] = h; n++; return true; } };
static std::vector<Shard> seen(4096);
static Word read_word(const char* s, int& gl, int& gr) {      // AB[abC]c; Z = the insert (not part of the word)
    Word w; w.o = w.m = 0; gl = gr = -1; std::vector<int> open; bool in = false; for (; *s && *s != ']' && *s != ' ' && *s != '\n'; s++) { if (*s == '[') { in = true; continue; } if (*s == 'Z') { gl = w.m; continue; } if (*s == 'z') { gr = w.m; continue; } if (*s >= 'A' && *s <= 'Z') { if (in) w.a[w.m++] = *s - 'A'; else w.o++; } else w.a[w.m++] = -1; } return w; }
int main(int argc, char** argv) {
    if (argc < 6) return 2; W = atoi(argv[2]); K = atoi(argv[3]) - 1; THREADS = atoi(argv[4]); std::vector<std::pair<Word, Rule>> v; { FILE* f = fopen(argv[1], "r"); if (!f) return 2; char line[512], a[128], b[128]; unsigned long long r; int m; while (fgets(line, 512, f)) { if (sscanf(line, "%llu %d %127s %127s", &r, &m, a, b) != 4) return 2; int gl, gr; Word w = read_word(a, gl, gr); read_word(b, gl, gr); if (w.m != m || gl < 0 || gr < gl) { printf("cannot read %s", line); return 2; } M = std::max(M, m); v.push_back({w, {gl, gr}}); } fclose(f); }
    SMAX = M; CTX = 0; WC = WO = 1; build_tables(); TN = v.size() * 4 + 64; tk.resize(TN); tv.resize(TN); rule.resize(v.size()); Rule start{-1, -1};
    for (u32 i = 0; i < v.size(); i++) { const Word& w = v[i].first; Rule r = v[i].second; if (!w.o && !w.m) { start = r; continue; } const u64 a = rank_word(w), b = rank_word(mirror(w)); if (b < a) r = {w.m - r.gr, w.m - r.gl}; rule[i] = r; put(a, i); put(b, i); } if (start.gl < 0) { printf("the empty board is not in the plan\n"); return 1; } v.clear(); v.shrink_to_fit();
    FILE* o = fopen(argv[5], "w"); if (!o) return 2; fprintf(o, "%d %d\n", W, K + 1); std::mutex out; std::vector<Pos> now(1), next; now[0] = Pos{}; { char s[8]; seen[0].n = 0; const u64 h = hash_of(s, show(now[0], s)); seen[h & 4095].add(h); } std::atomic<u64> ins{0}, drops{0}, bad{0}; u64 total = 0, steps = 0; int biggest = 0; const auto t0 = std::chrono::steady_clock::now(); double last = 0;
    std::vector<std::string> buf(THREADS); std::vector<std::vector<Pos>> mine(THREADS); std::vector<int> big(THREADS);
    while (!now.empty() && !bad) {
        total += now.size(); parallel(now.size(), 64, [&](int th, u64 a0, u64 b0) { char s1[2 * MOST + 4], s2[2 * MOST + 4]; for (u64 at = a0; at < b0; at++) {
            Pos p = now[at]; { const Pos f = flip(p); show(p, s1); show(f, s2); if (strcmp(s2, s1) < 0) p = f, strcpy(s1, s2); } big[th] = std::max<int>(big[th], p.n);
            auto want = [&](const Pos& q) { char x[2 * MOST + 4], y[2 * MOST + 4]; const int n = show(q, x); show(flip(q), y); const u64 h = hash_of(strcmp(y, x) < 0 ? y : x, n); if (seen[h & 4095].add(h)) mine[th].push_back(q); };
            int gl = start.gl, gr = start.gr; if (p.n) {
                // the earliest window of the plan between the walls
                struct { int o, m; i8 a[2 * MOST + 4]; } w; w.o = p.front; w.m = p.back - p.front; { int up = p.front; for (int g = p.front; g < p.back; g++) w.a[g - p.front] = left_end(p, g) ? p.col[up++] : -1; } u8 q[MOST + 4]; int cl[2 * MOST + 4], nn[2 * MOST + 4], c0 = 0, n = p.front; for (int i = 0; i < n; i++) q[i] = p.col[i];
                for (int e = 0; e <= w.m; e++) { cl[e] = c0; nn[e] = n; if (e == w.m) break; if (w.a[e] < 0) c0++; else q[n++] = w.a[e]; } u32 best = ~0u; int bb = 0, be = 0; u64 bk = 0;
                for (int b = 0; b < w.m; b++) { if (nn[b] - cl[b] >= W) continue; Cur c; c.root(q + cl[b], nn[b] - cl[b], SMAX); int k = cl[b]; for (int e = b; e < w.m && e - b < M; e++) { const int z = w.a[e], j = z < 0 ? 0 : c.index(z); if (nn[e + 1] - cl[e + 1] < W) { const u64 key = Worker::child_key(c, j); const u32 r = get(key); if (r < best) best = r, bb = b, be = e + 1, bk = key; } if (e - b + 1 >= M) break; if (z < 0) c.pop(q[k++]); else c.push(z, j); } }
                if (best == ~0u) { bad++; printf("no planned window in %s\n", s1); return; } int first = 0; while (left_end(p, first)) first++; int lastL = 2 * p.n - 1; while (!left_end(p, lastL)) lastL--; const int from = p.front + bb, to = p.front + be;
                if (from > first) { buf[th] += s1; buf[th] += " >\n"; drops++; want(drop_first(p)); continue; }
                if (to <= lastL) { buf[th] += s1; buf[th] += " <\n"; drops++; want(flip(drop_first(flip(p)))); continue; }
                Word x; unrank(bk, x); const Rule r = rule[best]; const bool same = bk <= rank_word(mirror(x)); gl = from + (same ? r.gl : x.m - r.gr); gr = from + (same ? r.gr : x.m - r.gl);
            }
            buf[th] += s1; buf[th] += ' '; buf[th] += std::to_string(gl); buf[th] += ' '; buf[th] += std::to_string(gr); buf[th] += '\n'; ins++;
            const int begun = __builtin_popcountll(p.ev & ((1ull << gr) - 1)), closed = gl - __builtin_popcountll(p.ev & ((1ull << gl) - 1)); u32 met = 0, used = 0; for (int i = closed; i < begun; i++) met |= 1u << p.col[i]; for (int i = 0; i < p.n; i++) used |= 1u << p.col[i];
            u32 ids = used & ~met; if (__builtin_popcount(used) < K) ids |= 1u << __builtin_ctz(~used); for (; ids; ids &= ids - 1) want(insert(p, gl, gr, __builtin_ctz(ids)));
        } if (buf[th].size() > 1 << 20) { std::lock_guard<std::mutex> g(out); fwrite(buf[th].data(), 1, buf[th].size(), o); buf[th].clear(); } });
        now.clear(); for (auto& x : mine) { now.insert(now.end(), x.begin(), x.end()); x.clear(); } steps++; const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); if (t > last + 20) { last = t; printf("  step %llu: %llu positions written, %zu open, %.0f s\n", (unsigned long long)steps, (unsigned long long)total, now.size(), t); fflush(stdout); }
    }
    for (auto& b : buf) fwrite(b.data(), 1, b.size(), o); if (fclose(o)) { printf("cannot write\n"); return 1; } if (bad) return 1; for (int b : big) biggest = std::max(biggest, b);
    printf("%s: %llu positions, %llu inserts and %llu drops, at most %d intervals on the board, at most %llu moves\n", argv[5], (unsigned long long)total, (unsigned long long)ins, (unsigned long long)drops, biggest, (unsigned long long)steps);
}
