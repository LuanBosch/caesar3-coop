#!/usr/bin/env bash
# Tests on a Mac that the co-op app can replace itself with a newer release.
#
# Run from the top folder of the source after the app has been built (build/augustus.app).
# The app as it was built plays "the installed copy". The same source is then built once more as the
# next release number and offered by a small web server on this computer, as the download place.
# No game files are needed: the updater works before the game asks where Caesar 3 is.
#
# The last line says "UPDATE TEST PASSED" and the exit code is 0 when everything worked.
set -u

ROOT=$PWD
T=$ROOT/updtest
PORT=28765
URL=http://127.0.0.1:$PORT/
WORK="$HOME/Library/Application Support/augustus/augustus/coop-update"
APP=$T/Applications/augustus.app
BIN=$APP/Contents/MacOS/augustus
failures=0

check() {
    if [ "$1" = "$2" ]; then
        echo "ok      $3"
    else
        echo "FAILED  $3 (expected '$2', got '$1')"
        failures=$((failures + 1))
    fi
}

release_of() {
    strings -a "$1" | grep -o "coop release number [0-9]*" | sort -u | tr '\n' ' ' | sed 's/ $//'
}

install_the_old_copy() {
    rm -rf "$T/Applications"
    mkdir -p "$T/Applications"
    cp -R "$T/old/augustus.app" "$APP"
    rm -f "$WORK/result.txt"
}

wait_for_installer() {
    local seconds=0
    while [ ! -s "$WORK/result.txt" ] && [ $seconds -lt 90 ]; do
        sleep 1
        seconds=$((seconds + 1))
    done
    echo "        the installer took about $seconds s and says: $(cat "$WORK/result.txt" 2>/dev/null)"
    echo "        --- its log:"
    sed 's/^/        /' "$WORK/install.log" 2>/dev/null
}

rm -rf "$T"
mkdir -p "$T/server" "$T/old"
cp -R build/augustus.app "$T/old/augustus.app"
this_release=$(sed -n 's/^#define COOP_RELEASE \([0-9]*\)$/\1/p' src/multiplayer/release.h)
next_release=$((this_release + 1))
echo "the app as built is release $this_release: $(release_of "$T/old/augustus.app/Contents/MacOS/augustus")"
/usr/bin/codesign --verify --deep --strict "$T/old/augustus.app" > "$T/codesign-old.txt" 2>&1
signature_of_the_build=$?
echo "        signature check of the app as built: exit $signature_of_the_build $(cat "$T/codesign-old.txt")"

# --- the next release: the same source with the next number ---
cp src/multiplayer/release.h "$T/release.h.saved"
sed -i '' "s/^#define COOP_RELEASE .*/#define COOP_RELEASE $next_release/" src/multiplayer/release.h
(cd build && make -j4 > "$T/rebuild.log" 2>&1 && make install >> "$T/rebuild.log" 2>&1)
rebuilt=$?
cp "$T/release.h.saved" src/multiplayer/release.h
check $rebuilt 0 "the app builds once more as release $next_release"
if [ $rebuilt != 0 ]; then
    tail -30 "$T/rebuild.log"
    echo "UPDATE TEST FAILED"
    exit 1
fi
check "$(release_of build/augustus.app/Contents/MacOS/augustus)" "coop release number $next_release" \
    "that build calls itself release $next_release"
/usr/bin/ditto -c -k --keepParent build/augustus.app "$T/server/update-mac.zip"
size=$(stat -f %z "$T/server/update-mac.zip")
printf 'release=%s\nmac=update-mac.zip\nmac_size=%s\nwindows=update-windows.zip\nwindows_size=1\n' \
    "$next_release" "$size" > "$T/server/version.txt"
echo "        the download is $size bytes"
(cd "$T/server" && exec python3 -m http.server $PORT --bind 127.0.0.1 > "$T/server.log" 2>&1) &
server=$!
# The web server needs a moment to start, a long moment on a slow machine: wait until it answers
for attempt in $(seq 1 60); do
    if curl -fsS --max-time 2 "${URL}version.txt" > /dev/null 2>&1; then
        break
    fi
    sleep 1
done
check "$(curl -fsS "${URL}version.txt" | head -1)" "release=$next_release" "the download place on this computer answers"

# --- 1. looking for an update ---
install_the_old_copy
"$BIN" --coop-update-check --coop-update-url http://127.0.0.1:9/ > "$T/run-none.log" 2>&1
check $? 1 "a download place that does not answer is reported as such"
"$BIN" --coop-update-check --coop-update-url "$URL" > "$T/run-check.log" 2>&1
check $? 10 "the app sees that a newer release exists"
grep "Co-op update" "$T/run-check.log" | sed 's/^/        /'

# --- 2. installing it, without starting the game again ---
"$BIN" --coop-update-install --coop-update-no-restart --coop-update-url "$URL" > "$T/run-install.log" 2>&1
check $? 0 "the app downloads the release and hands over to the installer"
grep "Co-op update" "$T/run-install.log" | sed 's/^/        /'
wait_for_installer
check "$(cat "$WORK/result.txt" 2>/dev/null)" "installed" "the installer says it is done"
check "$(release_of "$BIN")" "coop release number $next_release" "the app in place is now the new release"
check "$(lipo -archs "$BIN")" "x86_64 arm64" "it still runs on both kinds of Mac"
/usr/bin/codesign --verify --deep --strict "$APP" > "$T/codesign-new.txt" 2>&1
check $? $signature_of_the_build "its signature checks out like that of a fresh build"
cat "$T/codesign-new.txt" | sed 's/^/        /'
check "$(ls -d "$APP.old" 2>/dev/null)" "" "nothing of the old app is left behind"
check "$(ls "$WORK" | sort | tr '\n' ' ')" "install.log install.sh result.txt " "the download was cleared away"
"$BIN" --coop-update-check --coop-update-url "$URL" > "$T/run-check-after.log" 2>&1
check $? 0 "the updated app finds nothing newer"
arch -x86_64 "$BIN" --coop-update-check --coop-update-url "$URL" > "$T/run-check-after-intel.log" 2>&1
check $? 0 "the same when it runs as an Intel program"

# --- 3. the whole update as an Intel program ---
install_the_old_copy
arch -x86_64 "$BIN" --coop-update-install --coop-update-no-restart --coop-update-url "$URL" > "$T/run-install-intel.log" 2>&1
check $? 0 "as an Intel program: download and hand-over"
wait_for_installer
check "$(release_of "$BIN")" "coop release number $next_release" "as an Intel program: the new release is in place"

# --- 4. with the game starting again afterwards ---
install_the_old_copy
"$BIN" --coop-update-install --coop-update-url "$URL" --windowed > "$T/run-install-restart.log" 2>&1
check $? 0 "with a restart: download and hand-over"
wait_for_installer
sleep 8
started=$(pgrep -f "$BIN" | head -1)
check "$([ -n "$started" ] && echo running)" "running" "the new app was started again"
if [ -n "$started" ]; then
    arguments=$(ps -o args= -p "$started")
    echo "        it runs as: $arguments"
    check "$(echo "$arguments" | grep -c -- '--windowed')" 1 "it got the arguments of the run before"
    check "$(echo "$arguments" | grep -c -- '--coop-update-install')" 0 "but not the order to update again"
    check "$(release_of "$BIN")" "coop release number $next_release" "and it is the new release"
    pkill -f "$BIN"
    pkill -f osascript 2>/dev/null
fi

# --- 5. a place where the app cannot replace itself ---
install_the_old_copy
chmod a-w "$T/Applications"
"$BIN" --coop-update-install --coop-update-no-restart --coop-update-url "$URL" > "$T/run-readonly.log" 2>&1
check $? 1 "in a read-only folder the app refuses to try"
grep "cannot replace itself" "$T/run-readonly.log" | sed 's/^/        /'
chmod u+w "$T/Applications"
check "$(release_of "$BIN")" "coop release number $this_release" "and stays as it was"

kill $server 2>/dev/null
if [ $failures = 0 ]; then
    echo "UPDATE TEST PASSED"
    exit 0
fi
echo "UPDATE TEST FAILED ($failures)"
exit 1
