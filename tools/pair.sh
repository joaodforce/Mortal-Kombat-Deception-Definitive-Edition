#!/bin/zsh
# Two copies of the game on this computer play each other online, muted and without a window:
#   tools/pair.sh [ticks] [mode] [line]      mode: 0 versus, 1 Puzzle, 2 Chess; line: ms one way, ms of jitter, percent lost, as 40,10,2
# MKD_FAST=4 makes it four times as fast.
# IN1 and IN2 are the two players' buttons, as for --input, or made up by buttons.py. The pictures of the end are in tmp/pair1.png and tmp/pair2.png.
cd ${0:A:h}/..; mkdir -p tmp
: ${IN1:=$(python3 tools/buttons.py 1 9000)} ${IN2:=$(python3 tools/buttons.py 2 9000)}
mkdir -p tmp/nosaves; export MKD_SAVES=$PWD/tmp/nosaves SDL_AUDIODRIVER=dummy MKD_ROUTER=${MKD_ROUTER:-none} MKD_LINE=${3:-0,0,0}
MKD_HOST=${2:-0} nice ./scorpion --screen 1 --run ${1:-1800} --input $IN1 --size 1280x720 ${=MORE} --shot tmp/pair1.png > tmp/pair1.txt 2>&1 &
MKD_JOIN=lan nice ./scorpion --screen 1 --run ${1:-1800} --input $IN2 --size ${SIZE2:-640x480} ${=MORE} --shot tmp/pair2.png > tmp/pair2.txt 2>&1 &
wait
for i in 1 2; do echo "player $i"; grep -v "^A\|^sound\|^arena\|^invite" tmp/pair$i.txt | tail -${LINES_MAX:-6}; done
