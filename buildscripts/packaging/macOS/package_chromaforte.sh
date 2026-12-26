#!/usr/bin/env bash
# Turns the installed app (applebuild/mscore.app) into Chromaforte.app inside a disk image.
#
# Shorter than MuseScore's package.sh next to it: Chromaforte has no paid Apple certificate, so the app is signed
# "ad hoc". Macs with Apple chips refuse to run code with no signature at all. With this one, macOS asks the user to
# allow the app once, in System Settings > Privacy & Security.
set -euo pipefail

VERSION=$(sed -n 's/^set(CHROMAFORTE_VERSION "\(.*\)")/\1/p' version.cmake)
BUILD=${CHROMAFORTE_BUILD_NUMBER:-1} # an update has a higher one than the copy it replaces
UPDATE_PUBLIC_KEY=$(cat buildscripts/packaging/macOS/update_public_key.txt)
APP=applebuild/Chromaforte.app
DMG=applebuild/Chromaforte-$VERSION.dmg

rm -rf "$APP" "$DMG"
mv applebuild/mscore.app "$APP"

macdeployqt "$APP" -verbose=1 -qmldir=.

find "$APP/Contents" -type d -name "*.dSYM" -prune -exec rm -r {} +

# As in MuseScore's package.sh: keeps VST plugins from picking up these QML files
mv "$APP/Contents/Resources/qml" "$APP/Contents/Resources/qml_mu"
sed -i '' 's:Resources/qml:Resources/qml_mu:g' "$APP/Contents/Resources/qt.conf"

# "--deep" passes over the libraries in Resources, so those are signed one by one first
find "$APP/Contents" -type f \( -name "*.dylib" -o -name "*.so" \) -exec codesign --force --sign - {} +
codesign --force --deep --sign - --entitlements buildscripts/packaging/macOS/entitlements.plist "$APP"

# Updates (src/appshell/internal/platform/macos/macosappupdater.mm). The app looks for one each time it opens, and
# installs it only when told to. Sparkle keeps its makers' signature, so only the app around it is signed again.
ditto "$SPARKLE_DIR/Sparkle.framework" "$APP/Contents/Frameworks/Sparkle.framework"
cp "$SPARKLE_DIR/LICENSE" "$APP/Contents/Resources/Sparkle_License.txt"
PLIST=$APP/Contents/Info.plist
plutil -replace CFBundleVersion -string "$BUILD" "$PLIST"
plutil -replace SUFeedURL -string "https://github.com/TheSilverKnight8/ChromaForte/releases/latest/download/appcast.xml" "$PLIST"
plutil -replace SUPublicEDKey -string "$UPDATE_PUBLIC_KEY" "$PLIST"
plutil -replace SUVerifyUpdateBeforeExtraction -bool YES "$PLIST"
plutil -replace SUEnableAutomaticChecks -bool YES "$PLIST"
plutil -replace SUAllowsAutomaticUpdates -bool NO "$PLIST"
codesign --force --sign - --entitlements buildscripts/packaging/macOS/entitlements.plist "$APP"
codesign --verify --deep --strict --verbose=2 "$APP"

# Nothing may still point at the build machine, or the app would not open on another Mac.
# A library's own name is in the list too; that one does no harm.
OUTSIDE=$(find "$APP" -type f \( -name "*.dylib" -o -perm -u+x \) | while read -r FILE; do
    { otool -L "$FILE" 2>/dev/null || true; } | grep -E "^[[:space:]]+(/Users/|/opt/|/usr/local/)" | grep -vF "/$(basename "$FILE") " | sed "s|^|$FILE:|" || true
done)
if [ -n "$OUTSIDE" ]; then
    echo "error: the app depends on files outside itself"
    echo "$OUTSIDE"
    exit 1
fi

lipo -archs "$APP/Contents/MacOS/mscore"

# Start it once: writes its version and stops. Given up after two minutes, in case it waits for a click.
# Without Qt's variables, so that it has to find everything inside itself.
env -u QT_PLUGIN_PATH -u QML2_IMPORT_PATH -u QT_ROOT_DIR perl -e 'alarm 120; exec @ARGV' "$APP/Contents/MacOS/mscore" --version

STAGE=$(mktemp -d)
cp -Rp "$APP" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
hdiutil create -volname "Chromaforte $VERSION" -srcfolder "$STAGE" -fs HFS+ -format UDZO "$DMG"
rm -rf "$STAGE"

shasum -a 256 "$DMG"
