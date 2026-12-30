#!/bin/bash
# Makes limits.cpp from graph.cpp (branch claude/project-thread-q8qdk2, commit 8ac5589) and builds it.      ./limits.sh path/to/graph.cpp
# limits = graph with four more limits: alpha=P (at most P pairwise disjoint intervals), runs=R (beginnings and ends take turns at most R times), valley=V and row=D. The head of limits.cpp explains them.
#   ./limits 5 9 4 ends=30 from=8 alpha=3               Builder loses for good: 65,215 windows, 2 seconds
#   ./limits 8 13 4 ends=18 from=12 alpha=2             a win with at most 2 disjoint intervals, 4 seconds
#   ./limits 6 11 4 ends=42 from=10 runs=7              Builder loses for good: 5,399,540 windows, 9 seconds
# By Claude, not reviewed by a person.
set -e
here=$(cd "$(dirname "$0")" && pwd)
patch -s -o limits.cpp "$1" "$here/limits.patch"
g++ -O2 -march=native -std=c++17 -pthread limits.cpp -o limits
