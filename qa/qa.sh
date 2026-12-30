#!/bin/zsh
# A second OBS for testing, with its own settings in build/qa. It never touches
# your own OBS's scenes, settings or plugins.
#
#   qa.sh start            install the newest build and start it
#   qa.sh fresh            the same, but with no scenes
#   qa.sh stop
#   qa.sh ask Request '{}' send it a request (see the obs-websocket docs)
#   qa.sh shot WORD FILE   take a picture of the window with WORD in its title
#   qa.sh key CODE         press a key in it: 36 is Return, 53 is Esc
set -e
cd "${0:A:h}/.."
QA="$PWD/build/qa"
SUPPORT="$QA/home/Library/Application Support"
OBS="$SUPPORT/obs-studio"

pid() { cat "$QA/pid" 2>/dev/null; }
is_running() { [[ -n "$(pid)" ]] && ps -o command= -p "$(pid)" | grep -q 'OBS --multi'; }

first_time() {
  mkdir -p "$OBS/plugins" "$OBS/plugin_config/obs-websocket" "$OBS/basic/profiles/QA" "$OBS/basic/scenes"
  swiftc qa/win.swift -o "$QA/win"
  swiftc qa/key.swift -o "$QA/key"
  print -l '[General]' EnableAutoUpdates=false MacOSPermissionsDialogLastShown=1 LastVersion=553648131 Pre33.0Migrated=true \
    '[Locations]' "Configuration=$SUPPORT" "SceneCollections=$SUPPORT" "Profiles=$SUPPORT" "PluginManagerSettings=$SUPPORT" > "$OBS/global.ini"
  print -l '[General]' FirstRun=true ConfirmOnExit=false '[Basic]' Profile=QA ProfileDir=QA SceneCollection=QA \
    SceneCollectionFile=QA.json > "$OBS/user.ini"
  print -l '[General]' Name=QA '[Video]' BaseCX=1920 BaseCY=1080 OutputCX=1920 OutputCY=1080 > "$OBS/basic/profiles/QA/basic.ini"
  umask 077
  openssl rand -hex 16 | tr -d '\n' > "$QA/password"
  print "{\"auth_required\":true,\"first_load\":false,\"server_enabled\":true,\"server_password\":\"$(<"$QA/password")\",\"server_port\":4477}" \
    > "$OBS/plugin_config/obs-websocket/config.json"
}

stop() {
  is_running || return 0
  kill "$(pid)"
  for i in {1..40}; do is_running || return 0; sleep 0.25; done
  echo "The test OBS didn't stop"; return 1
}

case "$1" in
start | fresh)
  make -s build/raw-poker.plugin
  stop
  [[ "$1" == fresh ]] && rm -rf "$OBS/basic/scenes/"*(N)
  [[ -f "$QA/password" ]] || first_time
  rm -rf "$OBS/plugins/raw-poker.plugin"
  cp -R build/raw-poker.plugin "$OBS/plugins/"
  CFFIXED_USER_HOME="$QA/home" HOME="$QA/home" nohup /Applications/OBS.app/Contents/MacOS/OBS \
    --multi --disable-updater --disable-missing-files-check > "$QA/log.txt" 2>&1 &
  echo $! > "$QA/pid"
  for i in {1..60}; do lsof -nP -a -p $! -iTCP:4477 -sTCP:LISTEN >/dev/null && break; sleep 0.25; done
  sleep 2; grep raw-poker "$QA/log.txt" ;;
stop) stop ;;
ask) node qa/obs.mjs "${@:2}" ;;
key) "$QA/key" "$(pid)" "$2" ;;
shot) screencapture -x -o -l"$("$QA/win" "$(pid)" | grep "$2" | head -1 | cut -d' ' -f1)" "$3" ;;
*) sed -n '2,11p' "$0" ;;
esac
