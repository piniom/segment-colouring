#!/bin/bash
# Rows of equal cliques, new cliques in the gaps allowed, at most N end points of the row in view (README.md in this folder).
#   bash run_view.sh W K M N LIMIT THREADS MAXGB
# One case with more and more end points, saved after every limit; started again it goes on from its save. It stops by itself when Builder wins,
# when the number of windows is the same for M + 2 limits in a row (then the loss is final) or when it holds more than MAXGB.
set -u; here=$(cd "$(dirname "$0")" && pwd); W=$1; K=$2; M=$3; N=$4; L=$5; T=$6; G=$7; name=view_${W}_${K}_${M}_n$N
[ -x rowview4 ] || g++ -O2 -march=native -std=c++20 -pthread -DUNIT=4 -o rowview4 "$here/rowview.cpp" || exit 1
load=; [ -s $name.sav ] && load=load=$name.sav
nice -n 19 ./rowview4 $W $K $L m=$M levels=1 elastic=1 marks=$N from=1 threads=$T save=$name.sav $load >> $name.log 2>&1 & p=$!
while kill -0 $p 2>/dev/null; do
  r=$(awk '/VmRSS/{print $2}' /proc/$p/status 2>/dev/null); [ -n "$r" ] && [ "$r" -gt $((G * 1000000)) ] && { echo "stopped: more than $G GB" >> $name.log; kill -9 $p; break; }
  same=$(awk '/round/{l=$2; s[l]=$7} /lost/{x[++n]=s[l]} END{c=1; for(i=n;i>1&&x[i]==x[i-1]&&x[i]>0;i--) c++; print n?c:0}' $name.log); [ "$same" -ge $((M + 2)) ] && { echo "stopped: nothing new for $same limits, final loss" >> $name.log; kill -9 $p; break; }
  sleep 5
done
wait $p 2>/dev/null; awk '/round/{k=$2; if (!(k in l)) o[n++]=k; l[k]=$0} END{for(i=0;i<n;i++) print l[o[i]]}' $name.log | tail -3 | cut -c1-200; grep -E "WON|stopped" $name.log
