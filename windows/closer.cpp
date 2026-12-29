// More windows for a closed list. A list is closed when every window that wins within the limit is in it or contains one of its windows. Here some windows are added (they count as won from now on, so the
// Algorithm promises never to allow them), everything that follows is found, and the answer is whether the Algorithm can still keep all promises: "holds", or "falls" if the empty board is won in the end.
// One question takes milliseconds, because only boards that can use a new window are looked at. Undo is free: a list is only a few numbers.
//   g++ -O2 -march=native -std=c++17 -pthread closer.cpp -o closer          (graph.cpp has to be in the same folder)
//   ./closer 6 11 4 ends=18 ask=windows.txt bad=falls.txt                   each window for itself
//   ./closer 6 11 4 ends=18 ask=windows.txt bad=falls.txt add=1             one after the other; those that hold stay in the list, those that fall join the bad ones
// To use it in another program: #define GRAPH_LIB, #include "graph.cpp", then the part above main
#ifndef GRAPH_LIB
#define GRAPH_LIB
#include "graph.cpp"
#endif
#include <sys/wait.h>
// Windows that must not be won: with each of them the empty board is won too. They are kept by numbers of letters, because one of them can begin with another one. The long ones are the useful ones: a window falls as soon as a part of it is won
struct Bad {
    Tree t[MAXM + 1]; u64 n = 0; Bad() { for (Tree& x : t) more_trees.push_back(&x); } ~Bad() { for (Tree& x : t) more_trees.erase(std::find(more_trees.begin(), more_trees.end(), &x)); } Bad(const Bad&) = delete;
    void add(const Word& w) { join_trees(t[w.m], both_ways(w)); n++; }
    bool hit(const Tree& k) const {                           // is a window of k a part of one of them (or the empty board)?
        if (k.win()) return true; if (k.empty()) return false; for (int m = std::max(1, k.least); m <= M; m++) if (!t[m].empty()) { Tree b = t[m]; without(b, k, false); for (int o = 0; o < W; o++) if (!(b.root[o] == t[m].root[o])) return true; } return false; }
};
struct Closing { u64 calls = 0, rounds = 0; double limit = 0, filter = 0.01; } closing;      // limit: seconds for one call, 0 = none
// adds the windows of `add` (with their mirror images in it) to the closed list T and closes it again. 1: done; 0: a bad window or the empty board is won now; -1: no time or no room. After 0 and -1 T is what it was
static int close_again(const Tree& add, const Bad& bad) {
    const Tree T0 = T; Tree k = add; without(k, k, true); without(k, T, false); closing.calls++; const double t0 = now(); auto back = [&](int r) { T = T0; N.clear(); return r; };
    while (!k.empty()) {
        if (bad.hit(k)) return back(0); if (closing.limit && now() - t0 > closing.limit) return back(-1); closing.rounds++; N = k; N.fix(); LEAST = std::min(T.least, N.least); LEASTNEW = N.least;
        const double a = now(); memo.start(Memo::WALK); std::vector<std::array<Res, MAXW + 1>> out(THREADS); parallel([&](int th) { walk[th]->run(false, out[th].data()); }); const double walked = now() - a; k.clear(); for (int o = 0; o < W; o++) k.root[o] = out[0][o]; k.fix(); join_trees(T, N);
        without(k, T, false); if (HALF && !k.empty() && !k.win()) { without(k, k, true); Tree m; memo.start(Memo::MIRROR); turner.run(k, m); join_trees(k, m); } without(k, k, true); if (stop) { stop = 0; return back(-1); }
        if (walked > 3 * closing.filter && !k.win()) { const double b = now(); without(T, k, false); closing.filter = now() - b; }      // T may contain windows that contain a smaller one; when a closing takes long, they cost more than taking them out
    }
    N.clear(); return 1;
}
static void tidy(bool always = true) { if (always) without(T, T, true); if (store.blocks() > store.mask / 3 || store.top > std::max<u64>(4 * live_words, 1 << 24)) { N.clear(); collect(); } }      // the smallest windows only; old nodes go. Copies of T are lost then, except those in more_trees
// the closed list without promises, or with some from the start
static bool close_first(const Tree& more) { T.clear(); N.clear(); Tree q; Walk::immediate(0, SMAX, q); join_trees(q, more); static const Bad none; const bool ok = close_again(q, none) == 1; if (ok) tidy(); return ok; }
// which of these windows hold, each for itself? Several processes at once, each with one thread, on copies of everything
static std::vector<int> hold_each(const std::vector<Word>& w, const Bad& bad, int procs) {
    int* out = (int*)mmap(nullptr, 4 * w.size() + 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); auto* at = (std::atomic<u32>*)(out + w.size()); std::fill(out, out + w.size(), -1); *at = 0; fflush(stdout); std::vector<pid_t> kids;
    for (int p = 0; p < procs; p++) { const pid_t c = fork(); if (c < 0) break; if (!c) { THREADS = 1; const Tree T0 = T; for (u32 i; (i = (*at)++) < w.size();) { out[i] = close_again(both_ways(w[i]), bad); T = T0; if (stop || store.blocks() > store.mask / 2) break; } _exit(0); } kids.push_back(c); }
    for (pid_t c : kids) waitpid(c, nullptr, 0); std::vector<int> r(out, out + w.size()); munmap(out, 4 * w.size() + 4096); return r;
}
#ifndef CLOSER_LIB
int main(int argc, char** argv) {
    if (argc < 6) { fprintf(stderr, "usage: closer <omega> <C> <threads> ends=M ask=WINDOW|FILE [won=WINDOW|FILE] [near=D] [bad=WINDOW|FILE] [add=1] [each=1] [seconds=S] [memo=B] [table=B]\n"); return 2; }
    now(); W = atoi(argv[1]); K = atoi(argv[2]) - 1; THREADS = atoi(argv[3]); int last = 0, near_d = 0, mb = 24, tb = 26; bool add = false, each = false; const char *ask = nullptr; std::vector<Word> won, badw;
    for (int i = 4; i < argc; i++) { const char* a = argv[i]; auto val = [&](const char* k) { size_t n = strlen(k); return strncmp(a, k, n) ? nullptr : a + n; }; const char* v;
        if ((v = val("ends="))) last = atoi(v); else if ((v = val("ask="))) ask = v; else if ((v = val("won="))) each_window(v, [&](const Word& w) { won.push_back(w); }); else if ((v = val("near="))) near_d = atoi(v); else if ((v = val("bad="))) each_window(v, [&](const Word& w) { badw.push_back(w); });
        else if ((v = val("add="))) add = atoi(v); else if ((v = val("each="))) each = atoi(v); else if ((v = val("seconds="))) closing.limit = atof(v); else if ((v = val("memo="))) mb = atoi(v); else if ((v = val("table="))) tb = atoi(v); else { fprintf(stderr, "unknown option %s\n", a); return 2; } }
    if (W < 2 || W > MAXW || K < W || K > MAXK || THREADS < 1 || !ask || last < 1) die("sizes out of range"); setvbuf(stdout, nullptr, _IOLBF, 0); letters_for(K + 1); store.open(tb, 36); memo.open(mb); if (!each) pool.open(THREADS); const int procs = THREADS; if (each) THREADS = 1;
    for (int i = 0; i < procs; i++) walk.push_back(new Walk), walk[i]->me = i, filter.push_back(new Filter), filter[i]->me = i; turner.open(); SA = 1; SB = 0; setup(last); auto count = [&] { memo.start(Memo::COUNT); return (unsigned long long)counter.all(T); };
    { Tree q; if (near_d) Walk::near_ones(near_d, SMAX, q); for (auto& w : won) join_trees(q, both_ways(w)); if (!close_first(q)) { printf("the empty board is won from the start\n"); return 1; } } printf("start: %llu windows, %.2f s\n", count(), now());
    Bad bad; for (auto& w : badw) bad.add(w); std::vector<Word> q; each_window(ask, [&](const Word& w) { q.push_back(w); }); const char* say[3] = {"unknown", "falls", "holds"}; u64 n[3] = {};
    if (each) { const auto r = hold_each(q, bad, procs); for (size_t i = 0; i < q.size(); i++) printf("%s %s\n", say[r[i] + 1], text(q[i]).c_str()), n[r[i] + 1]++; }
    else for (const Word& w : q) { const double t = now(); const u64 r0 = closing.rounds; Tree T0 = T; more_trees.push_back(&T0); const int r = close_again(both_ways(w), bad); const double t1 = now(); u64 c = 0; if (r == 1) { tidy(); c = count(); } if (r == 0) bad.add(w); if (!add) T = T0; T.fix(); tidy(false); more_trees.pop_back(); n[r + 1]++; printf("%s %s %llu windows, %llu rounds, %.4f s\n", say[r + 1], text(w).c_str(), (unsigned long long)c, (unsigned long long)(closing.rounds - r0), t1 - t); }
    printf("%llu hold, %llu fall, %llu unknown, %.2f s\n", (unsigned long long)n[2], (unsigned long long)n[1], (unsigned long long)n[0], now()); fflush(stdout); _exit(0);
}
#endif
