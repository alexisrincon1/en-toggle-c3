#!/bin/bash
# Build and flash the soil probe power controller over USB without leaving secrets on disk.
# secrets.h (Wi-Fi + the soil_power MQTT login) is copied
# onto a throwaway RAM disk for the build.
set -e
SKETCH="$(cd "$(dirname "$0")" && pwd)"
FQBN="esp32:esp32:esp32c3:CDCOnBoot=cdc"
SECRETS=${SECRETS:-$(dirname "$0")/secrets.h}

[ -f "$SECRETS" ] || { echo "secrets.h not found: copy secrets.h.example to secrets.h and fill it in"; exit 1; }
PORT=$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)
[ -n "$PORT" ] || { echo "Board not found on USB - plug the C3 into this Mac (5V rail disconnected)"; exit 1; }

# 1 GB RAM disk (2097152 x 512-byte sectors)
DEV=$(hdiutil attach -nomount ram://2097152 | awk '{print $1}')
cleanup() { hdiutil detach "$DEV" -force >/dev/null 2>&1 || true; }
trap cleanup EXIT
diskutil erasevolume APFS EnBuild "$DEV" >/dev/null
RAM=/Volumes/EnBuild

mkdir -p "$RAM/en_toggle_c3"
cp "$SKETCH/en_toggle_c3.ino" "$SECRETS" "$RAM/en_toggle_c3/"

arduino-cli compile --upload -p "$PORT" --fqbn "$FQBN" --build-path "$RAM/build" "$RAM/en_toggle_c3"
echo "flashed $PORT"
