#!/bin/zsh
# Builds and signs the game as a Mac app that shares its saves through iCloud: MKD_TEAM=<your Apple team> mac-app/build.sh
# Run setup.py first. The app reads the data folder next to it, so leave it where it is made. ./scorpion does the same without iCloud.
set -e; cd ${0:A:h}
: ${MKD_TEAM:?the ten letters and digits of your Apple developer team}
export MKD_TEAM MKD_APP_ID=${MKD_APP_ID:-local.$MKD_TEAM.mkdeception}
obj=${PWD:h}/obj; [[ ! -e ../data/gamecube ]] || obj+=-gamecube
export MKD_OBJECTS=$obj-icloud/objects.txt MKD_LIBS="$(pkg-config --libs sdl3) -Wl,-exported_symbol,_main -framework Foundation"
MKD_ICLOUD=1 ../build.sh
xcodegen -q
xcodebuild -quiet -project MKDeception.xcodeproj -target MKDeception -configuration Release -allowProvisioningUpdates -allowProvisioningDeviceRegistration SYMROOT=$PWD/out OBJROOT=$PWD/out/work ${=MKD_XCODE:-} build
rm -rf "../MK Deception.app"; mv "out/Release/MK Deception.app" ..; echo "built MK Deception.app"
