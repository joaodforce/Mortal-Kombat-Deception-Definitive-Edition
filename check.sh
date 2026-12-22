#!/bin/zsh
# Build with memory checks and run the loader without a window.
cd ${0:A:h}; SAN="-fsanitize=address,undefined -fno-sanitize=null,alignment,pointer-overflow,shift,signed-integer-overflow" OUT=scorpion-check OBJ=obj-check ./build.sh 2>&1 | tail -12
[[ " $* " == *" --shot "* || " $* " == *" --window-test "* ]] || exit 0   # anything else would open a window
SDL_AUDIODRIVER=dummy ./scorpion-check "$@" 2>&1 | grep -v "x\[" | head -${LINES_MAX:-34}
