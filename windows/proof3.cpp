// Writes a strategy file for Builder from the winning windows in order of discovery (win3 or tree with order=FILE). The same as
// proof.cpp for very large files: 15 bytes per window instead of 40, several threads.
// Every window gets an insert that needs only windows found before it; windows that are needed anyway are free.
// The plan is made several times: a window gets the price that it really cost in the last plan (itself and its share of what it needs), and the
// smallest plan is used.
//   usage: proof3 <order file> <strategy file> <threads> [plans, 6] [plan file]
#define NO_MAIN
#include "win3.cpp"
#include <map>
#include <queue>
#include <unordered_map>
// windows with their place in the file (the first one counts)
struct Table {
    u64* k = nullptr; u32* r = nullptr; u64 n = 0; void reset(u64 slots) { n = slots; k = (u64*)big_alloc(n * 8); r = (u32*)big_alloc(n * 4); }
    u64 at(u64 x) const { return (u64)((u128)mix(x) * n >> 64); }
    void add(u64 x, u32 rank) { for (u64 i = at(x);; i = i + 1 == n ? 0 : i + 1) { u64 y = __atomic_load_n(k + i, __ATOMIC_ACQUIRE); if (!y && __atomic_compare_exchange_n(k + i, &y, x, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) y = x, __atomic_store_n(r + i, ~rank, __ATOMIC_RELEASE); else if (y == x) { u32 o = __atomic_load_n(r + i, __ATOMIC_ACQUIRE); while (o < ~rank && !__atomic_compare_exchange_n(r + i, &o, ~rank, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {} } if (y == x) return; } }
    u32 find(u64 x) const { for (u64 i = at(x);; i = i + 1 == n ? 0 : i + 1) { if (k[i] == x) return ~r[i]; if (!k[i]) return ~0u; } }
};
static Table all_, few_;                                      // everything; only what the plan needs
static u64 low_key(const Word& w) { Word c = Worker::canon(w); return std::min(rank_word(c), rank_word(mirror(c))); }
static u32 rank_of(u64 low, const Table& t = all_) { Word w; unrank(low, w); return std::min(t.find(low), t.find(rank_word(mirror(w)))); }   // when it (or its mirror image) was found
struct Factor { int b, e; u64 low; };                         // letters b..e-1 of the word
// all stored windows in a word
static void factors(const Word& f, std::vector<Factor>& out, const Table& t) {
    out.clear(); u8 q[MAXM + MAXW + 4]; int cl[MAXM + 6], nn[MAXM + 6], c0 = 0, n = f.o; for (int i = 0; i < n; i++) q[i] = i;
    for (int e = 0; e <= f.m; e++) { cl[e] = c0; nn[e] = n; if (e == f.m) break; if (f.a[e] < 0) c0++; else q[n++] = f.a[e]; }
    u64 keys[MAXM + 6]; for (int b = 0; b < f.m; b++) { if (nn[b] - cl[b] >= W) continue; Cur c; c.root(q + cl[b], nn[b] - cl[b], SMAX); int k = cl[b];
        for (int e = b; e < f.m && e - b < M; e++) { int z = f.a[e], j = z < 0 ? 0 : c.index(z); keys[e] = Worker::child_key(c, j); __builtin_prefetch(t.k + t.at(keys[e])); if (z < 0) c.pop(q[k++]); else c.push(z, j); if (nn[e + 1] - cl[e + 1] >= W) { keys[e] = 0; } }
        for (int e = b; e < f.m && e - b < M; e++) if (keys[e] && t.find(keys[e]) != ~0u) { Word x; unrank(keys[e], x); out.push_back({b, e + 1, std::min(keys[e], rank_word(mirror(x)))}); } }
}
// inserts of a window: cuts gl <= gr
static Word with_insert(const Word& w, int gl, int gr, int col) { Word f; f.o = w.o; f.m = 0; for (int e = 0; e <= w.m; e++) { if (e == gl) f.a[f.m++] = col; if (e == gr) f.a[f.m++] = -1; if (e < w.m) f.a[f.m++] = w.a[e]; } return f; }
template <class F> static void inserts(const Word& w, F go) {
    u8 q[MAXM + MAXW + 4]; int cl[MAXM + 4], nn[MAXM + 4], c0 = 0, n = w.o; for (int i = 0; i < n; i++) q[i] = i;
    for (int e = 0; e <= w.m; e++) { cl[e] = c0; nn[e] = n; if (e == w.m) break; if (w.a[e] < 0) c0++; else q[n++] = w.a[e]; } u32 used = 0; for (int i = 0; i < n; i++) used |= 1u << q[i];
    for (int gl = 0; gl <= w.m; gl++) for (int gr = gl; gr <= w.m && nn[gr] - cl[gr] < W; gr++) if (cl[gr] == nn[gl]) { u32 blk = 0; for (int i = cl[gl]; i < nn[gr]; i++) blk |= 1u << q[i]; u32 ids = used & ~blk; if (used != (1u << K) - 1) ids |= 1u << __builtin_ctz(~used); go(gl, gr, ids); }
}
struct Plan { int gl, gr; };                                  // for the orientation with the smaller number
static std::unordered_map<u64, Plan> plan; static const u64 EMPTY = ~0ull;
// ---- boards of the file: all intervals, walls
struct Pos { std::string ev; std::vector<int> col; int front, back; };       // ev: 'L' and 'R'
static std::string show(const Pos& p) { std::string s; std::map<int, char> nm; size_t up = 0, down = 0; for (size_t g = 0; g <= p.ev.size(); g++) { if ((int)g == p.front) s += '['; if ((int)g == p.back) s += ']'; if (g == p.ev.size()) break; int c = p.ev[g] == 'L' ? p.col[up++] : p.col[down++]; if (!nm.count(c)) { char z = 'a' + nm.size(); nm[c] = z; } s += p.ev[g] == 'L' ? (char)(nm[c] - 32) : nm[c]; } return s; }
static Pos flip(const Pos& p) { Pos q; q.ev.assign(p.ev.rbegin(), p.ev.rend()); for (auto& c : q.ev) c = c == 'L' ? 'R' : 'L'; q.col.assign(p.col.rbegin(), p.col.rend()); int n = p.ev.size(); q.front = n - p.back; q.back = n - p.front; return q; }
static Pos drop_first(const Pos& p) { Pos q; int e = p.ev.find('R'); q.ev = p.ev.substr(1, e - 1) + p.ev.substr(e + 1); q.col.assign(p.col.begin() + 1, p.col.end()); q.front = e - 1; q.back = p.back - 2; return q; }
// the part between the walls as a window; colours may be any small numbers
static Word window_of(const Pos& p) { Word w; w.o = p.front; w.m = 0; std::map<int, int> nm; for (int i = 0; i < w.o; i++) nm[p.col[i]] = i; int up = w.o; for (int g = p.front; g < p.back; g++) if (p.ev[g] == 'R') w.a[w.m++] = -1; else { int c = p.col[up++]; if (!nm.count(c)) { int k = nm.size(); nm[c] = k; } w.a[w.m++] = nm[c]; } return w; }
int main(int argc, char** argv) {
    FILE* in = fopen(argv[1], "rb"); u64 h[8]; if (!in || fread(h, 8, 8, in) != 8) return 2; W = h[0]; K = h[1]; M = h[2]; SA = h[3]; SB = h[4]; SMAX = h[5]; NCAP = h[6]; CTX = SB; WC = SA; WO = SA + SB; THREADS = atoi(argv[3]); 
    build_tables(); all_.reset(h[7] * 5 / 4 + 64); { std::vector<u64> k(1 << 22); u64 at = 0; for (u64 n; (n = fread(k.data(), 8, k.size(), in)) > 0; at += n) parallel(n, 4096, [&](int, u64 a, u64 b) { for (u64 i = a; i < b; i++) all_.add(k[i], at + i); }); fclose(in); if (at != h[7]) { printf("file is cut off\n"); return 2; } printf("%llu windows read\n", (unsigned long long)at); fflush(stdout); }
    // ---- which windows are needed, latest first
    struct Entry { Plan p; std::vector<u64> need; }; const int plans = argc > 4 ? atoi(argv[4]) : 6; std::unordered_map<u64, float> price; double level[33]; for (int i = 0; i < 33; i++) level[i] = std::pow(2.0, 0.3 * i); size_t least = ~(size_t)0;
    auto cost_of = [&](u64 x, u32 r) -> double { auto it = price.find(x); if (it != price.end()) return it->second; const double l = std::log2(2.0 + r); const int i = (int)l; return level[i] + (l - i) * (level[std::min(i + 1, 32)] - level[i]); };
    for (int round = 0; round < plans; round++) {
        std::unordered_map<u64, Entry> now; std::priority_queue<std::pair<u32, u64>> todo; todo.push({~0u, EMPTY}); now[EMPTY] = {{0, 0}, {}}; struct Job { u64 at; u32 bound; Plan p; std::vector<u64> need; }; std::vector<Job> job; std::vector<std::pair<u32, u64>> order;
        while (!todo.empty()) {
            job.clear(); const size_t most = std::max<size_t>(1, std::min<size_t>(todo.size() / 4, 4096)); while (!todo.empty() && job.size() < most) { job.push_back({todo.top().second, todo.top().first, {-1, -1}, {}}); todo.pop(); }
            parallel(job.size(), 1, [&](int, u64 a, u64 b) { std::vector<Factor> fs; for (u64 i = a; i < b; i++) { Job& J = job[i]; Word w; if (J.at == EMPTY) { w.o = 0; w.m = 0; } else unrank(J.at, w); double best = 1e300;
                auto look = [&](int gl, int gr, u32 ids) {
                    double cost = 1e-6 * (gr - gl); std::vector<u64> need;
                    for (; ids && cost < best; ids &= ids - 1) { Word f = with_insert(w, gl, gr, __builtin_ctz(ids)); factors(f, fs, all_); double b = 1e300; u64 bk = 0; for (auto& x : fs) { u32 r = rank_of(x.low); if (r >= J.bound) continue; bool have = now.count(x.low); for (u64 y : need) have |= y == x.low; double c = have ? 0 : cost_of(x.low, r); if (c < b) { b = c; bk = x.low; } } cost += b; need.push_back(bk); }
                    if (cost < best) { best = cost; J.p = {gl, gr}; J.need = need; }
                };
                auto old = plan.find(J.at); if (old != plan.end() && J.at != EMPTY) inserts(w, [&](int gl, int gr, u32 ids) { if (gl == old->second.gl && gr == old->second.gr) look(gl, gr, ids); });      // the last choice first: a good bound
                inserts(w, look);
            } });
            for (auto& J : job) { if (J.p.gl < 0) { Word w; if (J.at == EMPTY) { w.o = 0; w.m = 0; } else unrank(J.at, w); printf("no insert for %s, rank %u\n", text(w).c_str(), J.bound); return 1; } std::sort(J.need.begin(), J.need.end()); J.need.erase(std::unique(J.need.begin(), J.need.end()), J.need.end()); order.push_back({J.bound, J.at}); for (u64 x : J.need) if (now.emplace(x, Entry{{-1, -1}, {}}).second) todo.push({rank_of(x), x}); now[J.at] = {J.p, J.need}; }
            static u64 told = 0; if (order.size() > told + 50000) { told = order.size(); printf("  %zu windows planned, %zu to do\n", order.size(), todo.size()); fflush(stdout); } if (todo.empty()) told = 0;
        }
        printf("plan %d: %zu windows\n", round + 1, now.size()); fflush(stdout);
        // what every window cost, and the usual cost by place in the file for the others
        std::unordered_map<u64, u32> users; for (auto& [x, e] : now) for (u64 y : e.need) users[y]++; std::unordered_map<u64, double> t; std::sort(order.begin(), order.end()); double sum[33] = {}, num[33] = {}; for (auto& [r, x] : order) { double c = 1; for (u64 y : now[x].need) c += t[y] / users[y]; t[x] = c; if (x != EMPTY) { const int i = (int)std::log2(2.0 + r); sum[i] += c; num[i]++; } }
        for (int i = 0; i < 33; i++) if (num[i] > 0) level[i] = 0.5 * level[i] + 0.5 * 1.3 * sum[i] / num[i]; for (auto& [x, c] : t) { auto it = price.find(x); price[x] = it == price.end() ? c : 0.5 * it->second + 0.5 * c; }
        if (now.size() < least) { least = now.size(); plan.clear(); for (auto& [x, e] : now) plan[x] = e.p; }
    }
    few_.reset(plan.size() * 3 + 64); for (auto& [x, p] : plan) if (x != EMPTY) { Word w; unrank(x, w); const u32 r = rank_of(x); few_.add(x, r); few_.add(rank_word(mirror(w)), r); }
    int longest = 0; std::map<int, int> by; for (auto& [x, p] : plan) if (x != EMPTY) { Word w; unrank(x, w); by[w.m]++; longest = std::max(longest, w.m); } printf("%zu windows are needed (up to mirror images), by end points:", plan.size()); for (auto& [m, c] : by) printf(" %d:%d", m, c); printf("\n");
    if (argc > 5) { FILE* o = fopen(argv[5], "w"); std::vector<std::pair<u32, u64>> v; for (auto& [x, p] : plan) v.push_back({x == EMPTY ? ~0u : rank_of(x), x}); std::sort(v.begin(), v.end()); for (auto& [r, x] : v) { Word w; if (x == EMPTY) { w.o = w.m = 0; } else unrank(x, w); Plan p = plan[x]; std::string t = text(with_insert(w, p.gl, p.gr, 25)); fprintf(o, "%u %d %s %s\n", r, w.m, text(w).c_str(), t.c_str()); } fclose(o); }
    // ---- the file: boards with walls
    std::map<std::string, std::string> line; std::vector<Pos> open; Pos start; start.front = start.back = 0; open.push_back(start); size_t biggest = 0; u64 ins = 0, drops = 0;
    auto name = [&](const Pos& p) { return std::min(show(p), show(flip(p))); };
    line[name(start)] = ""; std::vector<Factor> fs;
    while (!open.empty()) {
        Pos p = open.back(); open.pop_back(); if (show(p) != name(p)) p = flip(p); std::string id = show(p); biggest = std::max(biggest, p.col.size()); auto want = [&](const Pos& q) { if (line.emplace(name(q), "").second) open.push_back(q); };
        // the cheapest needed window inside: no new windows here, only planned ones
        Word w = window_of(p); int gl, gr; if (p.col.empty()) { gl = gr = 0; } else {
            factors(w, fs, few_); const Factor* best = nullptr; u32 br = ~0u; for (auto& x : fs) { const u32 r = rank_of(x.low, few_); if (r < br) { br = r; best = &x; } } if (!best) { printf("no planned window in %s\n", id.c_str()); return 1; }
            int from = p.front + best->b, to = p.front + best->e, first = p.ev.find('R'), last = p.ev.rfind('L');
            if (from > first) { line[id] = ">"; drops++; want(drop_first(p)); continue; }
            if (to <= last) { line[id] = "<"; drops++; want(flip(drop_first(flip(p)))); continue; }
            Word x; unrank(best->low, x); Word here; { Pos q = p; q.front = from; q.back = to; here = Worker::canon(window_of(q)); } Plan pl = plan[best->low]; bool same = rank_word(here) == best->low; gl = same ? pl.gl : here.m - pl.gr; gr = same ? pl.gr : here.m - pl.gl; gl += from; gr += from;
        }
        line[id] = std::to_string(gl) + " " + std::to_string(gr); ins++;
        int a = std::count(p.ev.begin(), p.ev.begin() + gl, 'L'), z0 = gl - a, b = std::count(p.ev.begin(), p.ev.begin() + gr, 'L'); (void)z0; int closed = gl - a; u32 met = 0, used = 0; for (int i = closed; i < b; i++) met |= 1u << p.col[i]; for (int c : p.col) used |= 1u << c;
        u32 ids = used & ~met; if (__builtin_popcount(used) < K) ids |= 1u << __builtin_ctz(~used);
        for (; ids; ids &= ids - 1) { Pos q; q.ev = p.ev.substr(0, gl) + 'L' + p.ev.substr(gl, gr - gl) + 'R' + p.ev.substr(gr); q.col = p.col; q.col.insert(q.col.begin() + a, __builtin_ctz(ids)); q.front = p.front; q.back = p.back + 2; want(q); }
    }
    FILE* o = fopen(argv[2], "w"); fprintf(o, "%d %d\n", W, K + 1); for (auto& [a, b] : line) fprintf(o, "%s %s\n", a.c_str(), b.c_str()); fclose(o);
    printf("%s: %zu positions, %llu inserts and %llu drops, at most %zu intervals on the board\n", argv[2], line.size(), (unsigned long long)ins, (unsigned long long)drops, biggest);
}
