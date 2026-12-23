#!/bin/zsh
# The network code under attack, with memory checks: run.sh [seconds] [seed]
cd ${0:A:h}; O=../../tmp/attack; mkdir -p $O
F=(-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all $(pkg-config --cflags sdl3) -I../../src -I../../third_party); L=($(pkg-config --libs sdl3))
clang $F -c ../../third_party/monocypher/monocypher.c -o $O/mono.o && clang $F -c -DSIDE=host_ -DIS_HOST=1 side.c -o $O/host.o && clang $F -c -DSIDE=guest_ -DIS_HOST=0 side.c -o $O/guest.o && clang $F attack.c $O/{host,guest,mono}.o -o $O/attack $L && clang $F player.c -o $O/player $L || exit 1
MKD_FAST=20 $O/attack ${1:-20} ${2:-1} & $O/player ${1:-20} ${2:-1} & wait
