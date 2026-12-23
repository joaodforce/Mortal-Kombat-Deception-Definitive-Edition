#!/bin/sh
# compile.sh file flags...: one source file to ${OBJ:-obj}/, noting it in ${OBJ:-obj}/failed if it does not compile
f=$1; shift
o=${OBJ:-obj}/$(echo $f | tr / _ | sed "s/\.c$//; s/\.cpp$//")
case $f in src/match.c|src/screens.cpp|game/*) ;; *) set -- "$@" -include src/heap.h;; esac
case $TARGET in windows) set -- "$@" -include src/windows_game.h;; esac
# the C code numbers sounds as the GameCube does, and so do that disc's files (game/src/game/sound.c);
# Konquest's own code holds the numbers of both versions
case $DISC:$f in MKD_GAMECUBE:*|*:game/src/game/sound.c|*:game/src/runtime/script_functions.c|*:game/src/game/konquest.c|*:game/src/game/konquest_npc.c|*:game/src/game/nis.c) ;; *)
  for n in snd_req snd_req_vol snd_req_delay pan_snd_req pan_vol_snd_req pan_vol_pitch_snd_req set_snd_vol random_snd_req random_snd_req_delay pan_vol_pitch_random_snd_req; do set -- "$@" -D$n=source_$n; done;; esac
CC=${CC:-clang}
case $f in *.cpp) CC="$(echo "$CC" | sed "s/clang/clang++/") -fwritable-strings -fno-exceptions -fno-rtti -fno-threadsafe-statics -nostdinc++"; n=$#; for a in "$@"; do case $a in -std=*) a=-std=gnu++98;; esac; set -- "$@" "$a"; done; shift $n;; esac
$CC "$@" $f -o $o.o 2>$o.log || { echo FAIL $f; grep error: $o.log | head -5; echo $f >> ${OBJ:-obj}/failed; }
