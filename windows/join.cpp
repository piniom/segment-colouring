// order files one after the other, same numbering: join <out> <omega> <colours of the Algorithm> <M> <file> [file ...]
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <vector>
int main(int argc, char** argv) {
    typedef uint64_t u64; u64 M = atoi(argv[4]), h[8] = {(u64)atoi(argv[2]), (u64)atoi(argv[3]), M, 1, 0, M, 99, 0}; FILE* o = fopen(argv[1], "wb"); fwrite(h, 8, 8, o); std::vector<u64> k(1 << 20); u64 all = 0;
    for (int i = 5; i < argc; i++) { FILE* f = fopen(argv[i], "rb"); u64 g[8]; if (fread(g, 8, 8, f) != 8) return 1; if (g[2] && g[2] != M) { printf("%s has another numbering (%llu)\n", argv[i], (unsigned long long)g[2]); return 1; } u64 n0 = all; for (size_t n; (n = fread(k.data(), 8, k.size(), f)) > 0; all += n) fwrite(k.data(), 8, n, o); fclose(f); printf("%s: %llu windows\n", argv[i], (unsigned long long)(all - n0)); }
    h[7] = all; fseek(o, 0, SEEK_SET); fwrite(h, 8, 8, o); fclose(o); printf("%llu windows in all\n", (unsigned long long)all);
}
