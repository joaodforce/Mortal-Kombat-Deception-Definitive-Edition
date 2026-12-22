#!/bin/sh
# After changing files under game/, writes the changes back to patches/.
cd "$(dirname "$0")/.."
git -C game diff --ignore-submodules c35b04f -- src include > patches/mk-deception.patch
git -C game/extern/gameware diff -U0 3bf7a4b > patches/gameware.patch
