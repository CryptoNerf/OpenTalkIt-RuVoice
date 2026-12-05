#!/usr/bin/env bash
# scripts/smoke.sh RID
#
# Starts the app packaged by scripts/package.sh and checks that, after a few
# seconds, it is still running and has loaded libtispeech from its own
# package: the single-file executable, the native/ folder and the .app bundle
# all work. Linux needs Xvfb, as CI has no display.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RID="${1:?usage: smoke.sh RID}"
WAIT="${SMOKE_SECONDS:-15}"
LOG="$ROOT/dist/smoke-$RID.log"

case "$RID" in
    win-x64)   exe="$ROOT/dist/OpenTalkIt-RuVoice-windows-x64/OpenTalkIt.exe" ;;
    linux-x64) exe="$ROOT/dist/OpenTalkIt-RuVoice-linux-x64/OpenTalkIt" ;;
    osx-arm64) exe="$ROOT/dist/OpenTalkIt-RuVoice-macos-arm64/OpenTalkIt+RuVoice.app/Contents/MacOS/OpenTalkIt" ;;
    osx-x64)   exe="$ROOT/dist/OpenTalkIt-RuVoice-macos-x64/OpenTalkIt+RuVoice.app/Contents/MacOS/OpenTalkIt" ;;
    *) echo "smoke.sh: unsupported RID $RID" >&2; exit 2 ;;
esac
[[ -x "$exe" || "$RID" == win-* ]] || { echo "smoke.sh: $exe is missing or not executable" >&2; exit 1; }

if [[ "$RID" == linux-* && -z "${DISPLAY:-}" ]]; then
    Xvfb :99 -screen 0 1280x800x24 >/dev/null 2>&1 &
    export DISPLAY=:99
    sleep 2
fi

"$exe" >"$LOG" 2>&1 &
pid=$!
sleep "$WAIT"

fail() { echo "smoke.sh: $1" >&2; echo "--- app output:" >&2; cat "$LOG" >&2; exit 1; }
kill -0 "$pid" 2>/dev/null || fail "the app exited within ${WAIT}s"

case "$RID" in
    linux-*) grep -q 'native/libtispeech\.so' "/proc/$pid/maps" || fail "libtispeech.so from native/ is not loaded" ;;
    # Output captured first: grep -q stops reading early, and with pipefail
    # the writer's SIGPIPE would read as a failure.
    osx-*)   open_files="$(lsof -p "$pid")"
             grep -q 'Contents/MacOS/libtispeech\.dylib' <<<"$open_files" || fail "libtispeech.dylib from the bundle is not loaded" ;;
    win-*)   modules="$(tasklist //m libtispeech.dll)"
             grep -qi 'OpenTalkIt.exe' <<<"$modules" || fail "libtispeech.dll is not loaded" ;;
esac

kill "$pid" 2>/dev/null || true
[[ "$RID" == win-* ]] && taskkill //f //im OpenTalkIt.exe >/dev/null 2>&1 || true
echo "smoke.sh: $RID started and loaded libtispeech"
