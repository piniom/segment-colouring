// windows with at most m end points from an order file, as a file of windows: pick <order file> <omega> <colours of the Algorithm> <M> <m> <out.win> [only the first N windows of the file]
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <vector>
int main(int argc, char** argv) {
    typedef uint64_t u64; FILE* f = fopen(argv[1], "rb"); const int most = atoi(argv[5]); fseek(f, 64, SEEK_SET); std::vector<u64> k(1 << 20), keep; u64 left = argc > 7 ? strtoull(argv[7], nullptr, 10) : ~0ull; for (size_t n; (n = fread(k.data(), 8, k.size(), f)) > 0;) for (size_t i = 0; i < n && left; i++, left--) if ((int)(k[i] & 31) <= most) keep.push_back(k[i]);
    u64 M = atoi(argv[4]), h[8] = {(u64)atoi(argv[2]), (u64)atoi(argv[3]), M, 1, 0, (u64)most, 99, keep.size()}; FILE* o = fopen(argv[6], "wb"); fwrite(h, 8, 8, o); fwrite(keep.data(), 8, keep.size(), o); fclose(o); printf("%zu windows\n", keep.size());
}
