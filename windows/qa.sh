#!/bin/bash
# Installs the plugin with the installer, opens the real OBS and takes pictures
# of a few test moments. Only for GitHub's machines: it overwrites OBS's settings.
set -euo pipefail
cd "$(dirname "$0")/.."
[ "${GITHUB_ACTIONS:-}" = true ] || { echo "Only for GitHub's machines"; exit 1; }
QA=build/qa; PICTURES=build/windows/pictures; CONFIG="$(cygpath "$APPDATA")/obs-studio"
mkdir -p $QA $PICTURES "$CONFIG/plugin_config/obs-websocket" "$CONFIG/basic/profiles/QA" "$CONFIG/basic/scenes"

MSYS2_ARG_CONV_EXCL='*' build/raw-poker-obs-*-windows.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
find /c/ProgramData/obs-studio/plugins/raw-poker -type f | head -8

printf '[General]\nEnableAutoUpdates=false\nLastVersion=553648131\nPre33.0Migrated=true\n' > "$CONFIG/global.ini"
printf '[General]\nFirstRun=true\nConfirmOnExit=false\n[Basic]\nProfile=QA\nProfileDir=QA\nSceneCollection=QA\nSceneCollectionFile=QA.json\n' > "$CONFIG/user.ini"
printf '[General]\nName=QA\n[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1920\nOutputCY=1080\n' > "$CONFIG/basic/profiles/QA/basic.ini"
openssl rand -hex 16 | tr -d '\r\n' > $QA/password
echo "{\"auth_required\":true,\"first_load\":false,\"server_enabled\":true,\"server_password\":\"$(cat $QA/password)\",\"server_port\":4477}" \
  > "$CONFIG/plugin_config/obs-websocket/config.json"

show_log() { cat "$CONFIG"/logs/*.txt 2>/dev/null | grep -iE 'raw-poker|adapter|error|fail|effect|D3D|crash' | head -60; }
# If something hangs, this shows what each thread was doing.
show_threads() {
  local id; id=$(tasklist //FI "IMAGENAME eq obs64.exe" //FO CSV //NH | cut -d'"' -f4)
  MSYS2_ARG_CONV_EXCL='*' timeout 60 "/c/Program Files (x86)/Windows Kits/10/Debuggers/x64/cdb.exe" -pv -p "$id" \
    -y 'build\windows\raw-poker-symbols' -c '~*k 14;qd' 2>&1 | grep -vE 'ModLoad|^$' | cut -c1-150 > $PICTURES/threads.txt || true
  grep -B12 -A6 'raw_poker' $PICTURES/threads.txt | head -90
}
finish() { local code=$?; [ $code = 0 ] || { echo "--- threads"; show_threads; }; echo "--- log"; show_log; }
trap finish EXIT

(cd build/windows/obs/bin/64bit && exec ./obs64.exe --multi --disable-updater --disable-missing-files-check --disable-shutdown-check) &
for _ in $(seq 60); do (echo > /dev/tcp/127.0.0.1/4477) 2>/dev/null && break; sleep 1; done
sleep 3

ask() { node qa/obs.mjs "$@"; }
ask CreateScene '{"sceneName":"QA"}' SetCurrentProgramScene '{"sceneName":"QA"}' \
  CreateInput '{"sceneName":"QA","inputName":"T","inputKind":"raw_poker_table"}' GetVersion '{}' | cut -c1-200
picture() { sleep 3; ask GetStats '{}'; ask SaveSourceScreenshot "{\"sourceName\":\"QA\",\"imageFormat\":\"png\",\"imageFilePath\":\"$(cygpath -m "$PWD/$PICTURES/$1.png")\"}"; }
for moment in flop river_bet showdown; do
  ask SetInputSettings "{\"inputName\":\"T\",\"inputSettings\":{\"show\":\"$moment\"}}"
  picture $moment
done
# A made-up key: proves that we reach the real server, encrypted and all.
ask SetInputSettings '{"inputName":"T","inputSettings":{"show":"live","link":"made-up-key-for-testing-only"}}'
sleep 5; picture made_up_key
taskkill //IM obs64.exe > /dev/null; sleep 5
show_log | grep -q 'raw-poker\] goodbye' || { echo "OBS didn't close properly"; exit 1; }
