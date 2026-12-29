#!/bin/bash
# 11 colours with cliques of 6 on a large machine, windows with more and more free end points.
#   part 1: windows in which a colour comes back within 2 intervals count as won from the start (near=2). Does Builder win then?
#   part 2: the plain list
# usage: ./run_611.sh [threads] [memory limit in GB] [memory to leave free in GB]
# graph.cpp has to be in the same folder. Every limit gets its own log and its own saved state; a limit that has a finished log is not done again.
THREADS=${1:-72}; MEM=${2:-500}; FREE=${3:-100}; NEAR=${NEAR:-"22 24 25 26 27 28"}; PLAIN=${PLAIN:-"22 25 26 27 28"}
cd "$(dirname "$0")" || exit 1
[ -x graph ] || g++ -O2 -march=native -std=c++17 -pthread graph.cpp -o graph || exit 1
INTER=""; command -v numactl > /dev/null && INTER="numactl --interleave=all"
known() { case "$1" in near2_22) echo 155115222;; near2_24) echo 2964726304;; plain_22) echo 156602306;; plain_25) echo 8346296895;; esac; }
memo() { local m=${MEMO:-0}; if [ $m = 0 ]; then if [ $1 -le 22 ]; then m=26; elif [ $1 -le 24 ]; then m=28; elif [ $1 -le 26 ]; then m=30; else m=31; fi; fi; echo $m; }
series() {                                                    # name, options for the first limit, limits
    local name=$1 first=$2 before="" M out want got; shift 2
    for M in "$@"; do
        out=${name}_$M
        if ! grep -q "^Builder" $out.log 2> /dev/null; then
            local start="$first"; [ -n "$before" ] && start="resume=$before.st"
            echo "$(date '+%F %T') $out starts"
            nice -n 19 $INTER ./graph 6 11 $THREADS ends=$M $start save=$out.st memo=$(memo $M) mem=$MEM free=$FREE hours=12 log=2 > $out.log 2>&1
            local code=$?; if [ $code != 0 ]; then echo "$(date '+%F %T') $out stopped, code $code: $(tail -n 2 $out.log)"; return 1; fi
        fi
        got=$(grep "^Builder" $out.log | cut -d: -f1); echo "$(date '+%F %T') $out: $got, $(grep '^Builder' $out.log | grep -o '[0-9]* rounds, [0-9.]*s, peak [0-9.]* GB')"
        want=$(known $out); if [ -n "$want" ] && ! echo "$got" | grep -q "| $want windows"; then echo "WRONG NUMBER for $out, expected $want: everything stops"; exit 1; fi
        if echo "$got" | grep -q WINS; then echo "Builder WINS at $M ($name)"; return 0; fi
        before=$out
    done
}
series near2 near=2 $NEAR
series plain "" $PLAIN
echo "$(date '+%F %T') all done"
