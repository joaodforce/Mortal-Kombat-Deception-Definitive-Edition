#!/bin/zsh
# Compile the game and RenderWare sources, for a Mac or for Windows. For an Apple TV, iPhone or iPad, apple-tv/build.sh and ios/build.sh call this.
cd ${0:A:h}; DATA=${DATA:-data}; INC=(${=INC:-})
if [[ -e $DATA/gamecube ]]; then export DISC=MKD_GAMECUBE OBJ=${OBJ:-obj}-gamecube; else export DISC=MKD_PS2 OBJ=${OBJ:-obj}; fi     # whose files setup.py found
[[ $OSTYPE = (msys|cygwin)* ]] && TARGET=${TARGET:-windows}
export TARGET=${TARGET:-mac} CC=${CC:-clang} LIBS OBJDUMP
if [[ $TARGET = windows ]]; then       # in MSYS2's CLANG64 shell, or from elsewhere with CC for Windows and SDL's MinGW folder in WINSDL
  OBJ+=-windows; OUT=${OUT:-scorpion.exe}; OBJDUMP=${OBJDUMP:-llvm-objdump}; WINFLAGS=(-mno-ms-bitfields -mno-stack-arg-probe -D__USE_MINGW_ANSI_STDIO=1)
  if [[ -n ${WINSDL:-} ]]; then SDLFLAGS=-I$WINSDL/include; LIBS="-L$WINSDL/lib -lSDL3"; else SDLFLAGS=$(pkg-config --cflags sdl3); LIBS=$(pkg-config --libs sdl3); fi
  if (( $+commands[windres] )); then WINDRES=${WINDRES:-windres}; else WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}; fi
  LIBS+=" -Wl,--image-base=0x400000,--dynamicbase,--disable-high-entropy-va -Xlinker --stack=8388608,8388608 -mwindows -lws2_32 -liphlpapi -ladvapi32"       # every address in 32 bits, see compat/runtime/wide.h; the whole stack is there from the start, because without probes a function with much on it steps over the page that makes it grow
elif [[ $TARGET = appletv ]]; then       # only the objects: Xcode links them, because it also signs the app
  if [[ -n ${MKD_SIMULATOR:-} ]]; then CC="xcrun -sdk appletvsimulator clang -target arm64-apple-tvos17.0-simulator"; OBJ+=-appletv-simulator
  else CC="xcrun -sdk appletvos clang -target arm64-apple-tvos17.0"; OBJ+=-appletv; fi; WINFLAGS=()
  SDLFLAGS=-F$TVSDL; LIBS="-F$TVSDL -framework SDL3 -framework CoreFoundation -framework Foundation -framework Security -framework TVServices -framework AVFoundation"      # stubs.py would make placeholders for what is not named here
elif [[ $TARGET = ios ]]; then       # the same for an iPhone or iPad
  if [[ -n ${MKD_SIMULATOR:-} ]]; then CC="xcrun -sdk iphonesimulator clang -target arm64-apple-ios17.0-simulator"; OBJ+=-ios-simulator
  else CC="xcrun -sdk iphoneos clang -target arm64-apple-ios17.0"; OBJ+=-ios; fi; WINFLAGS=()
  SDLFLAGS="-F$IOSSDL -DMKD_PHONE=1"; LIBS="-F$IOSSDL -framework SDL3 -framework CoreFoundation -framework Foundation -framework Metal -framework CoreGraphics -framework CoreText"      # as for the Apple TV
else SDLFLAGS=$(pkg-config --cflags sdl3); LIBS="$(pkg-config --libs sdl3) -Wl,-exported_symbol,_main"; WINFLAGS=(); fi       # the game's own C++ new and delete must stay its own: seen from outside, they would replace the system's
[[ $TARGET = appletv ]] && LIBS+=" -lcompression"
if [[ -n ${MKD_ICLOUD:-} ]]; then OBJ+=-icloud; LIBS+=" -framework Foundation -framework CoreFoundation"; ICLOUD=(-DMKD_ICLOUD=1); else ICLOUD=(); fi     # saves are shared through iCloud; the app must be signed for it, see mac-app/
mkdir -p $OBJ; SAN=${SAN:-}; SDL=$SDLFLAGS
SAME=(-ffp-contract=off); for f in sin cos tan atan atan2 asin acos pow; do SAME+=(-D$f=same_$f -D${f}f=same_${f}f); done      # the same numbers on every computer, see src/maths.c
failed=$OBJ/failed; : > $failed   # a file that fails must not be linked from its old object
F=(-c -g -O1 $=SAN $SAME -fcommon $WINFLAGS -std=gnu99 -fno-strict-aliasing -fms-extensions -fwrapv -Wno-everything -Wpointer-to-int-cast -Wvoid-pointer-to-int-cast -Wint-to-pointer-cast -Wint-to-void-pointer-cast -Wint-conversion -Wincompatible-pointer-types -Wimplicit-function-declaration -Wshorten-64-to-32 -Wno-error -ferror-limit=0 -Icompat $INC -Igeninclude/host -Isrc -Igame/include -Igame/extern/gameware/include -Igame/extern/sdk/include -Igeninclude -D$DISC=1 -DGW_RW_VERSION=0x36003 -DGW_PLATFORM_GCN -DVERSION_GQNE5D -DBUILD_VERSION=0 -DNDEBUG=1 -DMKD_NATIVE=1)
SKIP=(dl2drend dlbrkpt dlconvrt dldevice dlraster dlrendst dlsprite dltexdic dltextur dltoken effectPipesGcn gclights gcmorph gcpipe geomcond geominst ibuffer im3dpipe instancegeom instanceskin instanceworld multiTexGcn multiTexGcnData multiTexGcnPipe native nbtGen nodeDolphinSubmitNoLight nodeGameCubeAtomicAllInOne nodeGameCubeWorldSectorAllInOne setup skingcn skingcnasm skingcng skinmatrixblend skinplatform vbuffer vtxdesc vtxfmt wrldpipe osintf)
GW=(); for f in game/extern/gameware/src/*.c; do b=${f:t:r}; (( ${SKIP[(Ie)$b]} )) || GW+=($f); done
GAME=(game/src/runtime/{mk_proc,mk_pdata,mk_vtbl,mk_anim,mk_obj,mk_plugins,mk_struct,anims,utils,instance,mk_cmdscript,script_functions,hashtable,mtRand2,cam,mk_pebble,fonts,image}.c ${${(f)"$(print -l game/src/libmkparticle/*.c)"}:#(*/gc_*|*/texture_bridge.c|*/VM*)} game/src/runtime/{mk_particle,mk_render}.c game/src/game/pfxscript.c game/src/runtime/mk_fileinfo.c game/src/platform/{joy,io,fog}.c game/src/game/{plyr,switch,controller,moves,reactions,ejb,jab,weapon,projectile,blood,ai,pwrbar,ncs,game,fx,fatality,sound}.c game/src/game/bgnd.c game/src/game/constrain.c game/src/game/collision.c game/src/game/bgnd_jmt.c game/src/game/{bgnd_jtb,bgnd_mab,bgnd_nbc,mab,nbc}.c game/src/game/cloth.c game/src/game/jmt.c game/src/game/jdn.c game/src/math/*.c game/src/game/{pselect,menu,acb,ladder,attract,ending,plyrprofile,settings,memcard,mcardmsg,konquest,konquest_interior,konquest_items,konquest_nav,konquest_npc,konquest_save,konquest_time,nis,konquest_missions,mk_chess,krypt,minigames,pz_moves,pz_fatality,pz_fighters}.c game/src/platform/gcmcardmsg.c game/src/runtime/ctype.c game/src/mwScreenEngine/*.cpp game/src/mw/mwScreenEngineGlue.cpp game/src/movie/MkMovies.cpp)
[[ $DISC = MKD_GAMECUBE ]] && GAME+=(game/src/game/{sound_assets,sound_settings}.c)     # numbers of its own; tools/sounds.py reads the PS2's
HOST=(src/main.c src/input.c src/buttons.c src/maths.c src/rewind.c src/net.c src/udp.c src/tailnet.c src/door.c src/online.c src/cursor.c src/renderer.c src/msl.c src/savefile.c src/savesync.c src/cloud.c src/files.c src/movie_file.c src/movies.c src/windows_host.c)   # these see SDL and not the game headers
SRC=($GW $GAME ${${(f)"$(print -l src/*.c src/*.cpp)"}:|HOST})
SRC=(${SRC:#src/(snapshot|touch|touchart).c}); HOST+=(src/snapshot.c)
print -l $SRC | xargs -P 8 -I{} ./compile.sh {} $F

$=CC -c -g -O2 -fstack-protector-strong $=SAN $WINFLAGS third_party/monocypher/monocypher.c -o $OBJ/monocypher.o || echo monocypher >> $failed
for f in third_party/miniupnpc/src/*.c; do $=CC -c -g -O2 -w -fstack-protector-strong $=SAN $WINFLAGS -DMINIUPNP_STATICLIB -DMINIUPNPC_GET_SRC_ADDR -Ithird_party/miniupnpc/include -Ithird_party/miniupnpc/src $f -o $OBJ/upnp_${f:t:r}.o || echo $f >> $failed; done
for f in $HOST; do $=CC -c -g -O2 -fstack-protector-strong -ffp-contract=off $=SAN $WINFLAGS -Wall $=SDL -Isrc -Ithird_party -Ithird_party/miniupnpc/include -DMINIUPNP_STATICLIB -D$DISC=1 $ICLOUD $f -o $OBJ/src_${f:t:r}.o || { echo FAIL $f; echo $f >> $failed; }; done
[[ -z $ICLOUD ]] || $=CC -c -g -O2 -fobjc-arc -Wall $=SDL -Isrc src/icloud.m -o $OBJ/src_icloud.o || { echo FAIL icloud; echo icloud >> $failed; }
[[ $TARGET != appletv ]] || $=CC -c -g -O2 -fobjc-arc -Wall -Isrc src/topshelf.m -o $OBJ/src_topshelf.o || { echo FAIL topshelf; echo topshelf >> $failed; }
[[ $TARGET != ios ]] || for f in touch touchart; do $=CC -c -g -O2 -Wall $=SDL -Isrc src/$f.c -o $OBJ/src_$f.o || { echo FAIL $f; echo $f >> $failed; }; done
[[ $TARGET != ios || -z ${MKD_SIMULATOR:-} ]] || $=CC -c -g -O2 -fobjc-arc -Wall ios/simulator.m -o $OBJ/src_simulator.o || { echo FAIL simulator; echo simulator >> $failed; }
if [[ -s $failed ]]; then echo "not linked"; exit 1; fi
grep -l "implicit-function\|int-conversion\|error:" $OBJ/*.log
python3 stubs.py $OBJ > $OBJ/stubs.c && $=CC $=SAN -c -g -w -fno-builtin $OBJ/stubs.c -o $OBJ/stubs.o
if [[ $TARGET = (appletv|ios) || -n $ICLOUD ]]; then print -l $PWD/$OBJ/*.o > $OBJ/objects.txt; exit; fi
[[ -e icons/mkd.ico ]] || python3 tools/icon.py $DATA       # setup.py makes the icons; a copy set up before it did gets them here
if [[ $TARGET = windows ]]; then print '1 ICON "icons/mkd.ico"' > $OBJ/icon.rc; $=WINDRES $OBJ/icon.rc $OBJ/icon.o || exit 1; fi      # Explorer shows the first icon in a program, and SDL gives it to the window
$=CC $=SAN $OBJ/*.o -o ${OUT:-scorpion} $=LIBS || exit 1
[[ $TARGET = windows || -n $SAN ]] || python3 tools/stage_pictures.py ${OUT:-scorpion}       # of Deadly Alliance's stages, if they are there
if [[ $TARGET = windows ]]; then       # what the program needs besides Windows goes next to it, so that it also starts with a double click
  if [[ -n ${WINSDL:-} ]]; then cp $WINSDL/bin/SDL3.dll ${OUT:h}/; else ldd $OUT | grep -i " $MINGW_PREFIX/" | while read -r name arrow file rest; do cp -u $file ${OUT:h}/; done; fi
fi
# Tailscale for playing over the internet is a program of its own, in Go. Without Go the game works, but has no line for it.
net=mkdnet; [[ $TARGET != windows ]] || net=mkdnet.exe
if [[ ! -e $net || -n $(find tailnet -name '*.go' -newer $net) ]]; then
  if ! command -v go > /dev/null; then echo "without Go there is no built-in Tailscale"; else echo "building the built-in Tailscale"; ./tailnet/build.sh ${${TARGET:#windows}:+mac}${(M)TARGET:#windows} || echo "no built-in Tailscale this time"; fi
fi
