#!/bin/zsh
# Builds and signs the game as a Mac app that shares its saves through iCloud: MKD_TEAM=<your Apple team> mac-app/build.sh [folder for it]
# Run setup.py first. The app contains files from your discs, so it is only for you. ./scorpion is the same game without iCloud.
set -e; cd ${0:A:h}
: ${MKD_TEAM:?the ten letters and digits of your Apple developer team}
export MKD_TEAM MKD_APP_ID=${MKD_APP_ID:-local.$MKD_TEAM.mkdeception}
obj=${PWD:h}/obj; [[ ! -e ../data/gamecube ]] || obj+=-gamecube
export MKD_OBJECTS=$obj-icloud/objects.txt MKD_LIBS="$(pkg-config --libs sdl3) -Wl,-exported_symbol,_main -framework Foundation"
MKD_ICLOUD=1 ../build.sh
if command -v go > /dev/null; then ../tailnet/build.sh mac; else echo "without Go, the app has no built-in Tailscale"; fi
[[ -e ../icons/mkd.icns ]] || python3 ../tools/icon.py
xcodegen -q
xcodebuild -quiet -project MKDeception.xcodeproj -target MKDeception -configuration Release -allowProvisioningUpdates -allowProvisioningDeviceRegistration SYMROOT=$PWD/out OBJROOT=$PWD/out/work ${=MKD_XCODE:-} build
to=${1:-$HOME/Applications}; mkdir -p $to; app="$to/MK Deception.app"
if pgrep -qf "^$app/Contents/MacOS/"; then echo "the game is running; quit it and run this again"; exit 1; fi
rm -rf "$app.new"; cp -Rc "out/Release/MK Deception.app" "$app.new"; codesign --verify --strict "$app.new"
rm -rf "$app"; mv "$app.new" "$app"; rm -rf out/Release; echo "installed $app"
