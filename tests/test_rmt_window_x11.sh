#!/bin/bash
# Separate display, DBus, config, music directory and dummy audio device.
set -eu
if [[ ${1-} == --session ]]; then
    [[ -n ${DISPLAY-} && -f $HOME/private-session && $HOME == "$SAUTI_VIRTUAL_RMT_TEST" ]]
    "$SAUTI_WINDOW" --view scope --frames 1200 2>"$HOME/window.log" &
    pid=$!
    trap 'kill "$pid" 2>/dev/null || true; cat "$HOME/window.log" >&2' EXIT
    # SDL may recreate the X window before the renderer becomes ready.
    for ((i=0;i<200;i++)); do
        grep -q 'Sauti: SDL renderer=' "$HOME/window.log" && break
        kill -0 "$pid"
        sleep 0.05
    done
    grep -q 'Sauti: SDL renderer=' "$HOME/window.log"
    "$HOME/client"
    wait "$pid"
    trap - EXIT
    cat "$HOME/window.log" >&2
    expected=2
    if [[ -n ${SAUTI_TEST_V2-} ]]; then expected=1; fi
    # v2 rejects a short list before retry. Active v0/v1 also reject
    # a malformed tuning table in an otherwise valid second map.
    test "$(grep -c 'Sauti: could not apply RMT map' "$HOME/window.log")" = "$expected"
    test "$(grep -c 'Sauti PCM: codec=rmt-experimental,' "$HOME/window.log")" = "$expected"
    touch "$HOME/passed"
    exit 0
fi
top=$(mktemp -d /tmp/sauti-rmt-window.XXXXXXXX)
cleanup(){
    # Allow the session's document portal to unmount its private FUSE tree.
    for ((i=0;i<50;i++)); do
        mountpoint -q "$top/run/doc" || break
        sleep 0.1
    done
    rm -rf --one-file-system -- "$top"
}
trap cleanup EXIT
export SAUTI_WINDOW=$(realpath "${1:-build/sauti_window}")
test -x "$SAUTI_WINDOW"
cc -std=c11 -O2 -Wall -Wextra -Werror tests/test_rmt_window_x11.c -o "$top/client" $(pkg-config --cflags --libs x11)
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY SESSION_MANAGER
export HOME=$top XDG_RUNTIME_DIR=$top/run XDG_CONFIG_HOME=$top/config XDG_CACHE_HOME=$top/cache XDG_DATA_HOME=$top/data
mkdir -p "$top/run" "$top/config/sayari-sauti" "$top/music"
chmod 700 "$top/run"
echo "$top/music" >"$top/config/sayari-sauti/default-folder"
touch "$top/private-session"
export SAUTI_VIRTUAL_RMT_TEST=$top LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy
cp "$0" "$top/session"
timeout -k 3 35 dbus-run-session -- kwin_wayland --virtual --width 1366 --height 900 --no-lockscreen --xwayland --exit-with-session "bash $top/session --session"
test -f "$top/passed"
