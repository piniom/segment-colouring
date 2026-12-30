#!/bin/bash
# One case (cliques of W, C colours) on a large machine, windows with more and more free end points, until Builder wins or the memory is not enough.
# usage: ./run_case.sh <W> <C> "<limits>" [threads] [memory limit in GB] [memory to leave free in GB]
#   ./run_case.sh 9 15 "17 19 20 21 22 23 24"        ./run_case.sh 8 14 "18 20 21 22 23 24 25 26 27"
# graph.cpp has to be in the same folder. Every limit gets its own log and its own saved state; a limit that has a finished log is not done again.
# It can be stopped and started again with the same command. For a clean stop: touch STOP, it ends within SLICE hours (0.5) with everything saved. After a kill at most the last
# SLICE hours are lost. When memory runs out it stops with the state saved, and goes on from there when it is started with a higher limit.
# On a win the needed windows are in <W>_<C>_<limit>.plan. An older state is deleted when the next limit is finished.
W=$1; C=$2; LIMITS=$3; THREADS=${4:-72}; MEM=${5:-500}; FREE=${6:-100}; SLICE=${SLICE:-0.5}
cd "$(dirname "$0")" || exit 1; rm -f STOP
[ -x graph ] || g++ -O2 -march=native -std=c++17 -pthread graph.cpp -o graph || exit 1
INTER=""; command -v numactl > /dev/null && INTER="numactl --interleave=all"
known() { case "$1" in 9_15_16) echo 1458996;; 9_15_17) echo 4203210;; 9_15_18) echo 21161707;; 9_15_19) echo 90371872;; 9_15_20) echo 555820761;; 8_14_16) echo 119171;; 8_14_17) echo 445993;; 8_14_18) echo 1797389;; 8_14_19) echo 7837080;; 8_14_20) echo 34786469;; 8_14_21) echo 234587794;; esac; }
memo() { local m=${MEMO:-0}; if [ $m = 0 ]; then if [ $1 -le 19 ]; then m=24; elif [ $1 -le 21 ]; then m=28; elif [ $1 -le 22 ]; then m=30; else m=31; fi; fi; echo $m; }
before=""
for M in $LIMITS; do
    out=${W}_${C}_$M; slice=$SLICE; round=""
    until grep -q "^Builder" $out.log 2> /dev/null; do
        start=""; if [ -s $out.part.st ]; then start="resume=$out.part.st"; elif [ -n "$before" ]; then start="resume=$before.st"; fi
        echo "$(date '+%F %T') $out starts ${start:-from the beginning}"
        nice -n 19 $INTER ./graph $W $C $THREADS ends=$M $start save=$out.new.st plan=$out.plan memo=$(memo $M) mem=$MEM free=$FREE hours=$slice log=2 >> $out.log 2>&1
        code=$?; if [ $code = 0 ]; then mv $out.new.st $out.st; rm -f $out.part.st; break; fi
        why=$(grep "^stopped in round" $out.log | tail -n 1)
        if [ $code = 3 ] && [ -s $out.new.st ]; then mv $out.new.st $out.part.st; else echo "$(date '+%F %T') $out ended with code $code: $(tail -n 2 $out.log)"; exit 1; fi
        echo "$(date '+%F %T') $out $why"
        if ! echo "$why" | grep -q "time limit"; then exit 1; fi
        if [ -e STOP ]; then echo "$(date '+%F %T') stopped as asked, the same command goes on from here"; exit 0; fi
        now=$(echo "$why" | grep -o "round [0-9]*"); [ "$now" = "$round" ] && slice=$(awk "BEGIN { print $slice * 2 }"); round=$now
    done
    got=$(grep "^Builder" $out.log | cut -d: -f1); echo "$(date '+%F %T') $out: $got, $(grep '^Builder' $out.log | grep -o '[0-9]* rounds, [0-9.]*s, peak [0-9.]* GB')"
    if echo "$got" | grep -q WINS; then echo "Builder WINS: cliques of $W, $C colours, $M end points"; exit 0; fi
    want=$(known $out); if [ -n "$want" ] && ! echo "$got" | grep -q "| $want windows"; then echo "WRONG NUMBER for $out, expected $want: everything stops"; exit 1; fi
    [ -n "$before" ] && rm -f $before.st; before=$out
done
echo "$(date '+%F %T') all done"
