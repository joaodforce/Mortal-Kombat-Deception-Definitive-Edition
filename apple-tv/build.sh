#!/bin/zsh
# Builds, signs and installs the Apple TV app: MKD_TEAM=<your Apple team> apple-tv/build.sh [name of the Apple TV]
# With MKD_ICLOUD=1 it shares its saves with the Mac app through iCloud, if both have the same MKD_APP_ID. That needs a paid account.
# Run setup.py first. The app contains files from your discs, so it is only for your own Apple TV.
set -e; cd ${0:A:h}
SDL_VERSION=3.4.22
: ${MKD_TEAM:?the ten letters and digits of your Apple developer team}
export MKD_TEAM MKD_APP_ID=${MKD_APP_ID:-local.$MKD_TEAM.mkdeception} MKD_ICLOUD=${MKD_ICLOUD:-}
export MKD_OBJ=obj-appletv${MKD_ICLOUD:+-icloud} MKD_ENTITLEMENTS=${MKD_ICLOUD:+../mac-app/saves.entitlements}
if [[ ! -d SDL3/SDL3.framework ]]; then
  echo "fetching SDL $SDL_VERSION"; mkdir -p SDL3/disc
  curl -fL -o SDL3/SDL3.dmg https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VERSION/SDL3-$SDL_VERSION.dmg
  hdiutil attach -quiet -nobrowse -readonly -mountpoint SDL3/disc SDL3/SDL3.dmg
  cp -R SDL3/disc/SDL3.xcframework/tvos-arm64/SDL3.framework SDL3/; hdiutil detach -quiet SDL3/disc; rm SDL3/SDL3.dmg
fi
[[ ! -e ../data/gamecube ]] || { echo "the Apple TV app needs both discs for now"; exit 1; }
[[ -e Assets.xcassets ]] || python3 ../tools/icon.py
TARGET=appletv TVSDL=$PWD/SDL3 ../build.sh
xcodegen -q
xcodebuild -quiet -project MKDeception.xcodeproj -target MKDeception -configuration Release -sdk appletvos -allowProvisioningUpdates SYMROOT=$PWD/out OBJROOT=$PWD/out/work ${=MKD_XCODE:-} build
app=out/Release-appletvos/MKDeception.app; echo "built apple-tv/$app"
[[ -z $1 ]] || xcrun devicectl device install app --device $1 $app
