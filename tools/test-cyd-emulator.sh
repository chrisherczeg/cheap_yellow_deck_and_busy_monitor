#!/usr/bin/env bash
set -euo pipefail

repository_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
emulator_dir="${CYDEMU_DIR:-$repository_root/.cydemu/native-source}/cyd-emu"
state_dir="$repository_root/.cydemu/state"
screenshot="$repository_root/.pio/build/cyd-emulator/screen.png"

launcher="$emulator_dir/cydemu.sh"
if [[ ! -x "$launcher" ]]; then
  echo "Emulator not installed. Run tools/run-cyd-emulator.sh first." >&2
  exit 1
fi

CYDEMU_STATE="$state_dir" "$launcher" --instance cyd-deck screenshot "$screenshot" \
  --scale 1 --settle 500
CYDEMU_STATE="$state_dir" "$launcher" --instance cyd-deck tap 240 160
CYDEMU_STATE="$state_dir" "$launcher" --instance cyd-deck wait 500
CYDEMU_STATE="$state_dir" "$launcher" --instance cyd-deck screenshot "$screenshot" \
  --scale 1 --settle 500
CYDEMU_STATE="$state_dir" "$launcher" --instance cyd-deck tap 35 35
CYDEMU_STATE="$state_dir" "$launcher" --instance cyd-deck wait 100
CYDEMU_STATE="$state_dir" "$launcher" --instance cyd-deck serial --tail 20

echo "Final emulator screenshot: $screenshot"
