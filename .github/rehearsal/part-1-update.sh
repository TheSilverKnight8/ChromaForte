# Opens the old copy, takes the update it offers, and looks at what is running afterwards
part1() {
  install_old http://localhost:8000/appcast.xml
  open $APP; sleep 25; P=$(pid); say "running as $P"; shot opened; setup_done; shot setup-done; ui "$P" menu; ui "$P" list
  click "Install Update" 60 || return 1
  sleep 3; shot downloading
  click "Install and Relaunch" 180 || return 1
  sleep 2; shot installing
  wait_version 120 || { say "still version $(version)"; ui "$(pid)" list; return 1; }
  say "version on disk: $(version)"
  for I in $(seq 1 60); do Q=$(pid); [ -n "$Q" ] && [ "$Q" != "$P" ] && break; sleep 1; done
  sleep 20; say "running as $(pid), was $P"; shot relaunched; ui "$(pid)" list
  codesign --verify --deep --strict $APP && say "signature fine"; xattr -l $APP
  ui "$(pid)" menu
  [ -n "$Q" ] && [ "$Q" != "$P" ]
}
part1
