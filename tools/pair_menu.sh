#!/bin/zsh
# Two muted copies on this computer that find each other by the menu: MK ONLINE, host, join. pair_menu.sh ticks "host's buttons" "guest's buttons" [line]
# TICKS2: the guest stops earlier.
# HOW=lan or invite picks how the guest joins, KIND=0, 1 or 2 what is hosted. The buttons count from tick 620, when the match has begun.
cd ${0:A:h}/..; mkdir -p tmp/nosaves
export SDL_AUDIODRIVER=dummy MKD_ROUTER=${MKD_ROUTER:-none} MKD_LINE=${4:-0,0,0} MKD_PACED=1 MKD_CLIPBOARD=$PWD/tmp/clipboard.txt MKD_SAVES=$PWD/tmp/nosaves
rm -f tmp/clipboard.txt
steps() { local t=$1; shift; for b in $@; do print -n "$t:$b,$((t+4)):-,"; t=$((t+14)); done }
online="d d d d 3"
to=(d d d 3); [[ ${HOW:-invite} = lan ]] && to=(d d d d 3)
later() { python3 -c 'import sys; print(",".join("%d:%s" % (int(p.split(":")[0]) + 620, p.split(":")[1]) for p in sys.argv[1].split(",") if p))' "$1"; }
host=(); repeat ${KIND:-0} host+=(d); host+=(3)
A="$(steps 100 ${=online})$(steps 330 $host)$(later "$2")"
B="$(steps 100 ${=online})$(steps 460 $to)$(later "$3")"
nice ./scorpion --screen 1 --run $1 --input "$A" --size ${SIZE1:-1280x720} --shot tmp/pair1.png ${=MORE} > tmp/pair1.txt 2>&1 &
nice ./scorpion --screen 1 --run ${TICKS2:-$1} --input "$B" --size ${SIZE2:-640x480} --shot tmp/pair2.png ${=MORE} > tmp/pair2.txt 2>&1 &
wait
for i in 1 2; do echo "player $i"; tail -${LINES_MAX:-4} tmp/pair$i.txt; done
