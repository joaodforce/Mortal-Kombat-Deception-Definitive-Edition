#!/bin/zsh
# Compile the game and RenderWare sources for this Mac.
cd ${0:A:h}; DATA=${DATA:-data}; INC=(${=INC:-})
if [[ -e $DATA/gamecube ]]; then export DISC=MKD_GAMECUBE OBJ=${OBJ:-obj}-gamecube; else export DISC=MKD_PS2 OBJ=${OBJ:-obj}; fi     # whose files setup.py found
mkdir -p $OBJ; SAN=${SAN:-}; SDL=$(pkg-config --cflags sdl3)
failed=$OBJ/failed; : > $failed   # a file that fails must not be linked from its old object
F=(-c -g -O1 $=SAN -std=gnu99 -fno-strict-aliasing -fms-extensions -fwrapv -Wno-everything -Wpointer-to-int-cast -Wvoid-pointer-to-int-cast -Wint-to-pointer-cast -Wint-to-void-pointer-cast -Wint-conversion -Wincompatible-pointer-types -Wimplicit-function-declaration -Wshorten-64-to-32 -Wno-error -ferror-limit=0 -Icompat $INC -Igeninclude/host -Isrc -Igame/include -Igame/extern/gameware/include -Igame/extern/sdk/include -Igeninclude -D$DISC=1 -DGW_RW_VERSION=0x36003 -DGW_PLATFORM_GCN -DVERSION_GQNE5D -DBUILD_VERSION=0 -DNDEBUG=1 -DMKD_NATIVE=1)
SKIP=(dl2drend dlbrkpt dlconvrt dldevice dlraster dlrendst dlsprite dltexdic dltextur dltoken effectPipesGcn gclights gcmorph gcpipe geomcond geominst ibuffer im3dpipe instancegeom instanceskin instanceworld multiTexGcn multiTexGcnData multiTexGcnPipe native nbtGen nodeDolphinSubmitNoLight nodeGameCubeAtomicAllInOne nodeGameCubeWorldSectorAllInOne setup skingcn skingcnasm skingcng skinmatrixblend skinplatform vbuffer vtxdesc vtxfmt wrldpipe osintf)
GW=(); for f in game/extern/gameware/src/*.c; do b=${f:t:r}; (( ${SKIP[(Ie)$b]} )) || GW+=($f); done
GAME=(game/src/runtime/{mk_proc,mk_pdata,mk_vtbl,mk_anim,mk_obj,mk_plugins,mk_struct,anims,utils,instance,mk_cmdscript,script_functions,hashtable,mtRand2,cam,mk_pebble,fonts,image}.c ${${(f)"$(print -l game/src/libmkparticle/*.c)"}:#(*/gc_*|*/texture_bridge.c|*/VM*)} game/src/runtime/{mk_particle,mk_render}.c game/src/game/pfxscript.c game/src/runtime/mk_fileinfo.c game/src/platform/{joy,io,fog}.c game/src/game/{plyr,switch,controller,moves,reactions,ejb,jab,weapon,projectile,blood,ai,pwrbar,ncs,game,fx,fatality,sound}.c game/src/game/bgnd.c game/src/game/constrain.c game/src/game/collision.c game/src/game/bgnd_jmt.c game/src/game/{bgnd_jtb,bgnd_mab,bgnd_nbc,mab,nbc}.c game/src/game/cloth.c game/src/game/jmt.c game/src/game/jdn.c game/src/math/*.c game/src/game/{pselect,menu,acb}.c game/src/runtime/ctype.c game/src/mwScreenEngine/*.cpp game/src/mw/mwScreenEngineGlue.cpp)
[[ $DISC = MKD_GAMECUBE ]] && GAME+=(game/src/game/{sound_assets,sound_settings}.c)     # numbers of its own; tools/sounds.py reads the PS2's
HOST=(src/main.c src/renderer.c src/msl.c)   # these see SDL and not the game headers
SRC=($GW $GAME ${${(f)"$(print -l src/*.c src/*.cpp)"}:|HOST})
SRC=(${SRC:#src/snapshot.c}); HOST+=(src/snapshot.c)
print -l $SRC | xargs -P 8 -I{} ./compile.sh {} $F

for f in $HOST; do clang -c -g -O2 $=SAN -Wall $=SDL -Isrc -D$DISC=1 $f -o $OBJ/src_${f:t:r}.o || { echo FAIL $f; echo $f >> $failed; }; done
if [[ -s $failed ]]; then echo "not linked"; exit 1; fi
grep -l "implicit-function\|int-conversion\|error:" $OBJ/*.log
python3 stubs.py $OBJ > $OBJ/stubs.c && clang $=SAN -c -g -w -fno-builtin $OBJ/stubs.c -o $OBJ/stubs.o
clang $=SAN $OBJ/*.o -o ${OUT:-scorpion} $(pkg-config --libs sdl3)
