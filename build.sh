#!/bin/bash
# StopWatch 7 in 1 (voice changer, vocoder, DJ scratch, tarot, astrology, pen factory, clock), with a pinned toolchain of its own (tools/.venv, .pio-core).
#   ./build.sh build                    compile (warnings in src/ are errors)
#   ./build.sh test                     host tests of the sound, the knob, the tarot and the astrology
#   ./build.sh preview                  draw the screen on the Mac -> tools/preview/out/*.png (needs SDL2 and ImageMagick or sips)
#   ./build.sh mac [port]               chip type and MAC only
#   ./build.sh backup [port]            read the whole flash (16 MB) into backup/
#   ./build.sh upload [port]            flash: only the MAC in allowed_mac.txt, never one in protected_macs.txt,
#                                       and only once a backup of that device exists
#   ./build.sh restore FILE [port]      write a backup back
#   ./build.sh site                     build, then put the browser installer together in .pio/site
#   ./build.sh publish                  send .pio/site to GitHub Pages (only what is committed)
set -euo pipefail
cd "$(dirname "$0")"
ROOT=$(pwd)
export PLATFORMIO_CORE_DIR="$ROOT/.pio-core"
VENV="$ROOT/tools/.venv"
PIO="$VENV/bin/pio"
SIZE=$((16 * 1024 * 1024))

macs() { grep -v '^#' "$1" 2>/dev/null | tr 'A-F' 'a-f' || true; }

ensure_pio() {
  if [ ! -x "$PIO" ]; then
    command -v uv >/dev/null || { echo "uv is required (https://docs.astral.sh/uv/)"; exit 1; }
    uv venv -q -p 3.13 "$VENV"
    uv pip install -q -p "$VENV/bin/python" "platformio==6.2.0"
  fi
}

find_port() {
  local p
  p=$(ls /dev/cu.usbmodem* 2>/dev/null || true)
  [ -n "$p" ] || { echo "no /dev/cu.usbmodem* port found (connect the StopWatch by USB)" >&2; exit 1; }
  [ "$(echo "$p" | wc -l)" -eq 1 ] || { echo "more than one device: name the port" >&2; echo "$p" >&2; exit 1; }
  echo "$p"
}

esptool() {
  local tool
  tool=$(ls -d "$PLATFORMIO_CORE_DIR"/packages/tool-esptoolpy* 2>/dev/null | head -1)
  [ -n "$tool" ] || { echo "run ./build.sh build first"; exit 1; }
  "$PLATFORMIO_CORE_DIR/penv/bin/python" "$tool/esptool.py" "$@"
}

read_mac() {  # sets MAC
  local port=$1 out chip
  out=$(esptool --port "$port" --chip auto --after hard_reset read_mac 2>&1) || { echo "$out"; exit 1; }
  chip=$(echo "$out" | sed -n 's/^Chip is \(ESP32-S3\).*/\1/p; s/^Chip type: *\(ESP32-S3\).*/\1/p' | head -1)
  MAC=$(echo "$out" | sed -n 's/^MAC: *\([0-9a-f:]*\).*/\1/p' | head -1 | tr 'A-F' 'a-f')
  echo "port=$port chip=${chip:-?} mac=${MAC:-?}"
  [ -n "$MAC" ] || { echo "$out"; echo "REFUSING: could not read the MAC"; exit 1; }
  [ "$chip" = "ESP32-S3" ] || { echo "REFUSING: not an ESP32-S3"; exit 1; }
}

check_device() {
  [ -f protected_macs.txt ] || { echo "REFUSING: protected_macs.txt is missing"; exit 1; }
  [ -n "$(macs allowed_mac.txt)" ] || { echo "REFUSING: no device chosen yet (allowed_mac.txt)"; exit 1; }
  read_mac "$1"
  ! macs protected_macs.txt | grep -qxF "$MAC" || { echo "REFUSING: protected device"; exit 1; }
  macs allowed_mac.txt | grep -qxF "$MAC" || { echo "REFUSING: not the device in allowed_mac.txt"; exit 1; }
}

# PlatformIO compares with the whole flash: a firmware too big for its partition would be written, and not start
fits() {
  local have room
  have=$(stat -f %z .pio/build/stopwatch/firmware.bin)
  room=$(($(sed -n 's/^app0,.*,  *\(0x[0-9A-Fa-f]*\) *$/\1/p' partitions.csv)))
  echo "firmware: $have of $room bytes, $((room - have)) left"
  [ "$room" -gt 0 ] && [ "$have" -le "$room" ] || { echo "REFUSING: the firmware does not fit into its partition"; exit 1; }
}

backup_of() { echo "backup/flash-$(echo "$1" | tr -d :)"; }

cmd=${1:-build}
case "$cmd" in
  build)
    ensure_pio
    mkdir -p .pio
    set +e
    "$PIO" run -e stopwatch 2>&1 | tee .pio/build.log
    status=${PIPESTATUS[0]}
    set -e
    echo "warnings: $(grep -c 'warning:' .pio/build.log || true) (full log: .pio/build.log)"
    [ "$status" -eq 0 ] || exit "$status"
    fits ;;
  test) ensure_pio; "$PIO" test -e native ;;
  preview) tools/preview/run.sh ;;
  mac) ensure_pio; read_mac "${2:-$(find_port)}" ;;
  backup)
    ensure_pio
    port=${2:-$(find_port)}
    read_mac "$port"
    mkdir -p backup
    f="$(backup_of "$MAC")-$(date +%Y%m%d-%H%M%S).bin"
    esptool --port "$port" --chip esp32s3 read_flash 0 "$SIZE" "$f.part"
    [ "$(stat -f %z "$f.part")" -eq "$SIZE" ] || { echo "the backup is incomplete"; exit 1; }
    mv "$f.part" "$f"
    ls -l "$f" ;;
  upload)
    ensure_pio
    port=${2:-$(find_port)}
    check_device "$port"
    ls "$(backup_of "$MAC")"-*.bin >/dev/null 2>&1 || { echo "REFUSING: no backup of this device yet (./build.sh backup)"; exit 1; }
    "$PIO" run -e stopwatch
    fits
    "$PIO" run -e stopwatch -t upload --upload-port "$port" ;;
  restore)
    ensure_pio
    f=${2:?which backup?}
    port=${3:-$(find_port)}
    [ "$(stat -f %z "$f")" -eq "$SIZE" ] || { echo "REFUSING: not a whole backup"; exit 1; }
    check_device "$port"
    case "$(basename "$f")" in "$(basename "$(backup_of "$MAC")")"-*) ;; *) echo "REFUSING: the backup of another device"; exit 1 ;; esac
    esptool --port "$port" --chip esp32s3 write_flash 0 "$f" ;;
  site)
    "$0" build
    python3 -I installer/make_site.py .pio/build/stopwatch "$(date +%Y.%m.%d)-$(git describe --always --dirty)" .pio/site
    echo "try it: python3 -m http.server -d .pio/site 8000, then http://localhost:8000 in Chrome" ;;
  publish)
    # One commit without history each time: old firmware does not pile up in the repository
    [ -f .pio/site/manifest.json ] || { echo "run ./build.sh site first"; exit 1; }
    version=$(sed -n 's/.*"version": "\(.*\)".*/\1/p' .pio/site/manifest.json)
    case "$version" in *-dirty) echo "REFUSING: built from uncommitted changes ($version). Commit, then ./build.sh site"; exit 1 ;; esac
    export GIT_INDEX_FILE="$ROOT/.pio/site.index"
    rm -f "$GIT_INDEX_FILE"
    GIT_WORK_TREE="$ROOT/.pio/site" git --git-dir="$(git rev-parse --absolute-git-dir)" add -A -f .
    commit=$(git commit-tree "$(git write-tree)" -m "Installer $version")
    rm -f "$GIT_INDEX_FILE"
    git push --force origin "$commit:refs/heads/gh-pages" ;;
  *) sed -n '2,13p' "$0"; exit 2 ;;
esac
