#!/bin/zsh
# Builds, signs and installs the Apple TV app: MKD_TEAM=<your Apple team> apple-tv/build.sh [name of the Apple TV]
# The first time, add MKD_REGISTER=1: Xcode may then register the app and your Apple TV with your developer account.
# With MKD_ICLOUD=1 it shares its saves with the Mac app through iCloud, if both have the same MKD_APP_ID. That needs a paid account.
# With MKD_SIMULATOR=1 it is for the simulator that is running, and needs no team.
# Run setup.py first. The app contains files from your discs, so it is only for your own Apple TV.
set -e; cd ${0:A:h}
SDL_VERSION=3.4.22
sim=${MKD_SIMULATOR:-}
[[ -n $sim ]] && MKD_TEAM=${MKD_TEAM:-SIMULATOR0} MKD_ICLOUD=
: ${MKD_TEAM:?the ten letters and digits of your Apple developer team}
export MKD_TEAM MKD_APP_ID=${MKD_APP_ID:-local.$MKD_TEAM.mkdeception} MKD_ICLOUD=${MKD_ICLOUD:-} MKD_SDL=SDL3${sim:+-simulator}
export MKD_OBJ=obj-appletv${sim:+-simulator}${MKD_ICLOUD:+-icloud} MKD_ENTITLEMENTS=${MKD_ICLOUD:+../mac-app/saves.entitlements}
if [[ ! -d $MKD_SDL/SDL3.framework ]]; then
  echo "fetching SDL $SDL_VERSION"; mkdir -p $MKD_SDL/disc; slice=tvos-arm64; [[ -z $sim ]] || slice=tvos-arm64_x86_64-simulator
  curl -fL -o $MKD_SDL/SDL3.dmg https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VERSION/SDL3-$SDL_VERSION.dmg
  hdiutil attach -quiet -nobrowse -readonly -mountpoint $MKD_SDL/disc $MKD_SDL/SDL3.dmg
  cp -R $MKD_SDL/disc/SDL3.xcframework/$slice/SDL3.framework $MKD_SDL/; hdiutil detach -quiet $MKD_SDL/disc; rm $MKD_SDL/SDL3.dmg
fi
[[ ! -e ../data/gamecube ]] || { echo "the Apple TV app needs both discs for now"; exit 1; }
[[ -e Assets.xcassets ]] || python3 ../tools/icon.py
if [[ ! -e shelf/pictures/krypt.jpg ]]; then       # the game draws the shortcuts' pictures, so it has to run here once
  [[ -x ../scorpion ]] || MKD_ICLOUD= ../build.sh
  swift shelf/pictures.swift
fi
TARGET=appletv TVSDL=$PWD/$MKD_SDL ../build.sh
xcodegen -q
sdk=appletvos; how=(); [[ -z ${MKD_REGISTER:-} ]] || how=(-allowProvisioningUpdates)
[[ -z $sim ]] || { sdk=appletvsimulator; how=(CODE_SIGN_IDENTITY=- ARCHS=arm64); }
xcodebuild -quiet -project MKDeception.xcodeproj -target MKDeception -configuration Release -sdk $sdk $how SYMROOT=$PWD/out OBJROOT=$PWD/out/work ${=MKD_XCODE:-} build ||
  { [[ -n $sim$MKD_REGISTER ]] || echo "if a profile is missing, run this again with MKD_REGISTER=1"; exit 1; }
app=out/Release-$sdk/MKDeception.app; echo "built apple-tv/$app"
if [[ -n $sim ]]; then xcrun simctl install booted $app; elif [[ -n $1 ]]; then xcrun devicectl device install app --device $1 $app; fi
