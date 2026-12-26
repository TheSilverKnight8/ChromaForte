#!/usr/bin/env bash
set -uo pipefail
export PATH="$(brew --prefix openssl@3)/bin:$PATH"
mkdir -p shots srv; N=0
ID=io.github.thesilverknight8.chromaforte
APP=/Applications/Chromaforte.app
say() { echo "== $(date +%T) $*"; }
shot() { N=$((N+1)); screencapture -x "shots/$(printf %02d $N)-$1.png" || true; }
ui() { osascript .github/rehearsal/ui.applescript "$@" 2>&1; }
pid() { pgrep -f "^$APP/Contents/MacOS/mscore" | head -1; }
version() { plutil -extract CFBundleVersion raw $APP/Contents/Info.plist; }
click() { # button, seconds
  for I in $(seq 1 "$2"); do
    P=$(pid); [ -n "$P" ] && [ "$(ui "$P" click "$1")" = clicked ] && { say "clicked $1"; return 0; }
    sleep 1
  done
  say "no button '$1'"; ui "$(pid)" list; shot "missing"; return 1
}
wait_version() { for I in $(seq 1 "$1"); do [ "$(version 2>/dev/null)" = 999 ] && return 0; sleep 1; done; return 1; }
# A real mouse click on one of the app's own buttons
press() {
  local AT; AT=$(ui "$(pid)" where "$1"); case "$AT" in c:*) cliclick "$AT"; say "pressed $1 at $AT";; *) say "no button '$1' to press"; return 1;; esac
}
has_setup() { ui "$(pid)" list | grep -q "window \[Getting started\]"; }
# Finishes the first launch setup, which would block the other windows
setup_done() {
  has_setup || { say "no first launch setup"; return 0; }
  press Finish; sleep 3; has_setup || { say "setup finished"; defaults domains | tr ',' '\n' | grep -i "silver\|chroma"; return 0; }
  shot setup-after-click; ui "$(pid)" front; ui "$(pid)" code 36; sleep 3; has_setup || { say "setup finished with Return"; return 0; }
  shot setup-stuck; say "setup still open"; return 1
}
logs() { log show --last 10m --style compact --predicate 'process == "mscore" OR process == "Autoupdate" OR process == "Updater"' 2>/dev/null | grep -i "sparkle" | tail -40; find ~/Library -name "MuseScore_*.log" -o -name "Chromaforte*.log" 2>/dev/null | tail -1 | xargs -I{} grep -i "sparkle" {} || true; }


cp dl/Chromaforte-*.dmg srv/new.dmg
cp dl/update_public_key.txt buildscripts/packaging/macOS/
UPDATE_SIGNING_KEY=$(cat dl/key.txt) bash buildscripts/packaging/macOS/make_appcast.sh srv/new.dmg 999 http://localhost:8000/new.dmg > srv/appcast.xml || exit 1
cat srv/appcast.xml
(cd srv && python3 -m http.server 8000 > ../shots/server.log 2>&1 &)

install_old() {
  local P; P=$(pid); [ -n "$P" ] && kill "$P" && sleep 2
  [ -d $APP ] && mv $APP "$(mktemp -d)/"
  hdiutil attach -quiet -nobrowse -mountpoint /tmp/mnt srv/new.dmg; ditto /tmp/mnt/Chromaforte.app $APP; hdiutil detach -quiet /tmp/mnt
  local L=$APP/Contents/Info.plist
  plutil -replace CFBundleVersion -string 1 $L
  plutil -replace CFBundleShortVersionString -string 0.0.1 $L
  plutil -replace SUFeedURL -string "$1" $L
  plutil -replace NSAppTransportSecurity -json '{"NSAllowsLocalNetworking":true}' $L
  codesign --force --sign - --entitlements buildscripts/packaging/macOS/entitlements.plist $APP
  codesign --verify --deep --strict $APP && say "old copy installed, version $(version)"
}
FAIL=0
brew install -q cliclick > /dev/null 2>&1
PART=.github/rehearsal/part-$1.sh; say "#### $PART"; source "$PART" || { FAIL=1; say "FAILED $PART"; logs; }
cat shots/server.log
exit $FAIL
