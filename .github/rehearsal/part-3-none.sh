# Nothing newer, no list at all, and an update that was tampered with
part3() {
  sed 's|<sparkle:version>999<|<sparkle:version>1<|' srv/appcast.xml > srv/same.xml
  install_old http://localhost:8000/same.xml; open $APP; sleep 25; P=$(pid); setup_done || return 1
  say "nothing newer, at startup:"; ui "$P" list
  ui "$P" choose "Check for Updates"; sleep 5; say "nothing newer, from the menu:"; ui "$P" list; shot up-to-date; click OK 5
  install_old http://localhost:8000/missing.xml; open $APP; sleep 25; P=$(pid); setup_done || return 1
  say "no list, at startup:"; ui "$P" list
  ui "$P" choose "Check for Updates"; sleep 5; say "no list, from the menu:"; ui "$P" list; shot no-list
  cp srv/new.dmg srv/bad.dmg; printf 'X' | dd of=srv/bad.dmg bs=1 seek=1000000 conv=notrunc 2>/dev/null
  sed 's|/new.dmg|/bad.dmg|' srv/appcast.xml > srv/bad.xml
  install_old http://localhost:8000/bad.xml; open $APP; sleep 25; P=$(pid); setup_done || return 1
  click "Install Update" 60 || return 1
  sleep 30; say "tampered:"; ui "$P" list; shot tampered
  [ "$(version)" = 1 ] && say "tampered update refused"
}
part3
