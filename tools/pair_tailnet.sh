#!/bin/zsh
# Two muted copies on this computer play each other through the built-in Tailscale, on a made-up Tailscale network without any account:
#   tools/pair_tailnet.sh [ticks] [mode] [line]      as pair.sh. tmp/nettest is the test of tailnet/, compiled (tailnet/test.sh).
cd ${0:A:h}/..; N=tmp/tailnet_at; rm -rf tmp/tail1 tmp/tail2 $N; mkdir -p tmp/tail1 tmp/tail2; : > tmp/pair1.txt
MKDNET_SERVE=$PWD/$N tmp/nettest -test.run TestServe > tmp/nettest.txt 2>&1 &
trap 'rm -f '$PWD/$N EXIT
for i in {1..50}; do [[ -s $N ]] && break; sleep .1; done
export MKDNET_CONTROL=$(<$N) MKD_TAILNET=only SDL_AUDIODRIVER=dummy MKD_ROUTER=none MKD_LINE=${3:-0,0,0}
MKD_SAVES=$PWD/tmp/tail1 MKD_HOST=${2:-0} nice ./scorpion --screen 1 --run ${1:-1800} --input "$(python3 tools/buttons.py ${SEED:-1} ${1:-1800} ${WILD:-700})" --size 1280x720 --shot tmp/pair1.png > tmp/pair1.txt 2>&1 &
one=$!
for i in {1..300}; do grep -q "^invite\|not on" tmp/pair1.txt && break; sleep .1; done
MKD_SAVES=$PWD/tmp/tail2 MKD_JOIN=$(sed -n 's/invite: //p' tmp/pair1.txt) nice ./scorpion --screen 1 --run ${1:-1800} --input "$(python3 tools/buttons.py $((${SEED:-1}+1)) ${1:-1800} ${WILD:-700})" --size 640x480 --shot tmp/pair2.png > tmp/pair2.txt 2>&1 &
wait $one $!
for i in 1 2; do echo "player $i"; grep -v "^A\|^sound\|^arena\|^invite" tmp/pair$i.txt | tail -4; done
