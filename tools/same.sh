#!/bin/zsh
# Does a fight stay the same when it goes back and plays ticks again, as online play does? Every arena, muted, without a window:
#   tools/same.sh [ticks] [arena...]
# With MKD_KEEP=folder it only plays each fight straight and keeps what the ticks came to, to compare with another computer's (diff -r).
cd ${0:A:h}/..; export SDL_AUDIODRIVER=dummy MKD_AGREE=1
ticks=${1:-1800}; shift
work=${MKD_KEEP:-$(mktemp -d)}; mkdir -p $work
one() {
  local p=(${=1}); local a=${p[2]//\#/ } b=${p[3]//\#/ }; [[ -z $only || " $only " == *" $p[1] "* ]] || return
  local how=(--arena data/$p[1].ssf --fight "$a" "$b" --run $ticks --input any$p[4] --input2 any$p[5] --shot $work/$p[1].png)
  nice ./scorpion $how 2>&1 | grep "^A " > $work/$p[1].txt
  if [[ -z $MKD_KEEP ]]; then
    MKD_BACK=7 nice ./scorpion $how 2>&1 | grep "^A " > $work/$p[1].back
    if [[ -s $work/$p[1].txt ]] && cmp -s $work/$p[1].txt $work/$p[1].back; then echo "$p[1]: the same"; else echo "$p[1]: DIFFERENT, from $(cmp $work/$p[1].txt $work/$p[1].back | sed 's/.*line/line/')"; fi
  fi
  rm -f $work/$p[1].png $work/$p[1].back; [[ -n $MKD_KEEP ]] || rm -f $work/$p[1].txt
}
only="$*"; all=("${(@f)$(<tools/same.txt)}")
for ((i = 1; i <= $#all; i += 2)); do one $all[i] & [[ -n $all[i+1] ]] && one $all[i+1] & wait; done
