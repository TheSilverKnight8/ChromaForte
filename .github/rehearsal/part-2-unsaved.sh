# An unsaved score: the update asks about it; Cancel keeps the app open, and the update goes in when it is quit
part2() {
  install_old http://localhost:8000/appcast.xml
  cp .github/rehearsal/score.mscz /tmp/Amazing.mscz; S1=$(shasum /tmp/Amazing.mscz)
  open -a $APP /tmp/Amazing.mscz; sleep 30; P=$(pid); say "running as $P"; shot score-opened; setup_done || return 1; ui "$P" list
  click "Remind Me Later" 30 || return 1
  osascript -e 'tell application "Finder" to get bounds of window of desktop'; sips -g pixelWidth shots/01-*.png | tail -1
  sleep 1; ui "$P" front; cliclick c:94,80; sleep 3; shot score-tab; cliclick c:600,600; sleep 1; ui "$P" command a; sleep 1; ui "$P" code 126; sleep 2; shot score-changed; ui "$P" list
  ui "$P" choose "Check for Updates"
  click "Install Update" 60 || return 1
  click "Install and Relaunch" 180 || return 1
  sleep 6; shot question; ui "$P" list
  ui "$P" front; ui "$P" code 53; sleep 5; shot cancelled
  [ "$(pid)" = "$P" ] && [ "$(version)" = 1 ] && say "still open and still the old version" || { say "pid $(pid), version $(version)"; return 1; }
  ui "$P" front; ui "$P" command q; sleep 4; shot quit-question; ui "$P" list
  press "Don't save" || press "Don’t save" || press "Don't Save"
  sleep 2; shot after-dont-save
  wait_version 60 || { say "still version $(version)"; shot not-updated; return 1; }
  sleep 20; say "version $(version), running as '$(pid)', was $P"; shot after
  [ "$S1" = "$(shasum /tmp/Amazing.mscz)" ] && say "score file unchanged"
}
part2
