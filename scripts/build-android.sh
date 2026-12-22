#!/usr/bin/env bash
# Android APK. Run inside nix-shell.
#   scripts/build-android.sh [debug]        -> android/app/build/outputs/apk/phone/debug/app-phone-debug.apk
#   scripts/build-android.sh release        -> .../apk/phone/release/app-phone-release.apk, signed with the release key
#                                              when FPVDROID_KEYSTORE is set, else with the debug key
#   scripts/build-android.sh release quest  -> .../apk/quest/release/app-quest-release.apk: the Meta Quest app
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
type=${1:-debug}
device=${2:-phone}
case $device-$type in
  phone-debug | phone-release | quest-debug | quest-release) task=assemble${device^}${type^} ;;
  *) echo "usage: $0 [debug|release] [phone|quest]" >&2; exit 2 ;;
esac
cd "$ROOT/android" && gradle --no-daemon -q "$task"
ls -la "$ROOT/android/app/build/outputs/apk/$device/$type/app-$device-$type.apk"
