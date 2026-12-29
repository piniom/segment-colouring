// Text of all windows of a file: rank, end points, text
#define NO_MAIN
#include "win2.cpp"
int main(int argc, char** argv) { FILE* in = fopen(argv[1], "rb"); u64 h[8]; if (!in || fread(h, 8, 8, in) != 8) return 2; W = h[0]; K = h[1]; M = h[2]; SA = h[3]; SB = h[4]; SMAX = h[5]; NCAP = h[6]; CTX = SB; WC = SA; WO = SA + SB; build_tables(); for (u64 i = 0, x; i < h[7] && fread(&x, 8, 1, in) == 1; i++) { Word w; unrank(x, w); printf("%llu %d %s\n", (unsigned long long)i, w.m, text(w).c_str()); } }
