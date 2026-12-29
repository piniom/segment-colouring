// small windows in an order file, also while it is being written: peek <file> <omega> <colours of the Algorithm> <M> <largest m to print> [skip]
#define NO_MAIN
#include "win3.cpp"
int main(int argc, char** argv) {
    W = atoi(argv[2]); K = atoi(argv[3]); M = atoi(argv[4]); SA = 1; SB = 0; CTX = 0; WC = WO = 1; SMAX = M; THREADS = 1; build_tables(); const int big = atoi(argv[5]); FILE* f = fopen(argv[1], "rb"); u64 skip = argc > 6 ? atoll(argv[6]) : 0; fseek(f, 64 + 8 * skip, SEEK_SET); std::vector<u64> k(1 << 20); u64 at = skip, by[32] = {};
    for (size_t n; (n = fread(k.data(), 8, k.size(), f)) > 0; at += n) for (size_t i = 0; i < n; i++) { const int m = k[i] & 31; by[m]++; if (m <= big) { Word w; unrank(k[i], w); printf("%llu %d %s\n", (unsigned long long)(at + i), m, text(w).c_str()); } }
    printf("%llu windows, by end points:", (unsigned long long)at); for (int i = 0; i < 32; i++) if (by[i]) printf(" %d:%llu", i, (unsigned long long)by[i]); printf("\n");
}
