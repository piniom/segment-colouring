# 14 colours with cliques of 8: what is known (31 December, 12:10)

Question: can Builder force 14 colours with cliques of at most 8 (`8 14`)? The Algorithm then has 13 colours. 13 colours can be forced (`8 13`, 16 end points). By Claude, no person has reviewed any of this, one program if nothing else is said.
S = end points in view, P = most pairwise disjoint intervals in a window, D as in ELEVEN.md. Programs: `limits.sh` in this folder makes `limits.cpp`; `pairs.cpp`, `triples.cpp`, `w814.sh`, `run_limits.sh` and the short proofs are in the project files, `window-solver/fourteen-eight/`.

**Short answer: open.** No win with up to 24 end points in view and P up to 5, but it behaves like the cases that were won, not like 6 11.

## The lists

| S | P = 3: windows | P = 5 or no limit: windows | nodes | |
|---|---|---|---|---|
| 18 | | 1,797,389 | 73,132 | |
| 19 | | 7,837,080 | 182,880 | |
| 20 | | 34,786,469 | 433,569 | |
| 21 | | 234,587,794 | 4,482,919 | |
| 22 | | 1,473,822,566 (P = 5: 1,473,822,398) | 19,380,793 | 5 minutes here, 5.2 GB |
| 23 | | 7,301,312,610 (P = 5) | 75,893,794 | tcs, 576 s, 53 GB |
| 24 | 15,845,740,040 | 37,028,482,038 (P = 5) | 324,271,801 | tcs, 1,958 s, 95 GB |

All lost. Nodes grow about 4.3 times per end point. Guess for more: S = 25 about 1.3 billion nodes (2 to 3 hours), S = 26 about 5.5 billion (10 hours), S = 27 about 23 billion (280 GB and more, 1.5 days), S = 28 does not fit into tcs. S = 25 is planned there.

## Small wins

- S = 21: ABCD | ABCD (4 common colours, same order). S = 22: ABC | ABC and ABC | BCA (3 common colours). Proofs with 48 and 154 positions, accepted by a second program that shares no code for the rules (`planchk`).
- Rows of three cliques: ABC | DEF | any order of ABC with S = 21, ABC | D | any order and ABC | DE | any order with S = 22. The outer cliques have exactly 3 intervals. If such a rule held at every distance, 8 14 would be won, because a long row of cliques of 3 has to repeat a set of colours.
- Pairs of neighbouring cliques that are won with P = 5, by number of common colours (0 to 3: always 2, 8, 15, 48 for S = 22, 23, 24):

| common colours | S = 22 | 23 | 24 |
|---|---|---|---|
| 4 | 80 | 94 | 106 |
| 5 | 212 | 240 | 268 |
| 6 | 195 | 197 | 205 |

  So up to S = 24 there is no new pair with only 2 common colours. With P = 3 fewer pairs are won (104 and 267 with 4 and 5 common colours at S = 24).
- Two neighbouring cliques of 7 with exactly 1 common colour are won at once (13 different colours), 6 | 7 without a common colour too.

## How many end points would a win need?

The least S for small rows in the finished cases, and for the empty board (last column):

| case | ABC, ABC | ABC, BCA | AB, AB | AB, BA | AB, C, AB | A, A | empty board |
|---|---|---|---|---|---|---|---|
| 4 7 | 6 | more than 8 | more than 8 | | | | 9 |
| 6 10 | 9 | 12 | 12 | 12 | 12 | more than 12 | 13 |
| 8 13 | 12 | 14 | 14 | more than 15 | more than 15 | more than 15 | 16 |
| 7 12 | 16 | 16 | 17 | 17 | 17 | more than 19 | 20 |
| 5 9 (P = 4, 5) | P = 3 is enough | 17 | 17 | 18 | 18 | | 20 (22 with P = 4) |
| 8 14 | 22 | 22 | more than 24 | more than 24 | more than 24 | more than 24 | more than 24 |

The step from ABC | ABC to the empty board is 3 to 4 end points, from AB | AB 1 to 3. That is where my estimate of about 28 for 8 14 comes from. It is no more than that.

## A pattern in all answers (a guess, only numbers)

Every known answer and bound fits this: Builder wins exactly when C <= (5w + 2) / 3 and C <= 2w - 1. For w = 3 to 12 that is 5, 7, 9, 10, 12, 14, 15, 17, 19, 20. Known: 5, 7, 9 exact; at least 10, 12, 13, 15, 16, 18, 20 for w = 6 to 12. 8 14 and 5 9 would lie exactly on
the border, 6 11 would be impossible, and w = 3k would give 5k colours (3 5, 6 10, 9 15 and 12 20 are won). It goes to 5w / 3 for large w; the best proof for every w (31 December, 12:00, another thread) gives floor((57w + 16) / 35), 1.6286w. It contradicts the golden ratio guess in ELEVEN.md, which is wrong for large w if that proof is right.
