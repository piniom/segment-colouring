# Rows of separate cliques with a limited view

By Claude, no person has reviewed it. The results are in `../ELEVEN.md`, section "Rows with new cliques in the gaps and a limited view". `w` = clique size, `K` = colours of the Algorithm, `m = w - k`, `k` = size of the cliques of the row.

    g++ -O2 -march=native -std=c++20 -pthread -DUNIT=4 -o rowview4 rowview.cpp
    ./rowview4 W K LIMIT m=M levels=1 elastic=1 marks=N from=1 threads=T [save=FILE] [load=FILE] [dump=FILE]      stable row, K = k + 2m - 2 colours for the other intervals
    g++ -O2 -march=native -std=c++20 -pthread -DUNIT=4 -o anyrow4 anyrow.cpp
    ./anyrow4 W K LIMIT marks=N from=1 threads=T [save=FILE] [dump=FILE]                                           row of single intervals of any colours, K = all colours of the Algorithm
    ./etree W K M DUMP OUT rounds seconds                                                                         short strategy for a stable row
    ./atree W K DUMP OUT rounds seconds "0 0 |1||1."                                                              short proof of a window of anyrow (here A | A)

`run_view.sh` goes on from the save until a win, a final loss or a memory limit. `gapfav.cpp` lists the pairs of neighbouring (w - 1)-cliques in a stable row that are won at once. `rowlim.cpp` and `anylim.cpp` have a limit on turns of beginnings and ends
(`turn0= turn1=`), which did not help.

Test numbers: `./rowview4 5 7 16 m=4 levels=1 elastic=1 marks=4 from=1` wins at 16 with 425, 2,154, 21,804, 147,020, 566,873, 2,369,362, 8,565,306, 13,148,960 windows for the limits 9 to 16. `./anyrow4 4 6 10 marks=5 from=1` wins the empty board at 10.

In the proofs `( A a )` are intervals of the row, capitals begin, small letters end, `[ ]` is the part that the window keeps, `*` and `+` are the ends of the new interval, the numbers at the end are the lines that are used.
