#!/usr/bin/env bash
set -euo pipefail

repository_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
elf_path="${1:-.pio/build/cyd-emulator/firmware.elf}"
environment="${PIOENV:-${CYDEMU_ENVIRONMENT:-cyd-emulator}}"
emulator_revision="${CYDEMU_REVISION:-f85c98901f0d4cb4908c73dccabfa978f8f45f6d}"
emulator_repository="${CYDEMU_REPOSITORY:-https://github.com/chrisherczeg/CYD-Emulator.git}"
emulator_dir="${CYDEMU_DIR:-$repository_root/.cydemu/native-source}"

cd "$repository_root"

if ! command -v pio >/dev/null 2>&1; then
  echo "PlatformIO is required. Ensure 'pio' is on PATH." >&2
  exit 1
fi

if [[ "$(uname -s)" == "Darwin" ]]; then
  for tool in meson ninja pkg-config; do
    if ! command -v "$tool" >/dev/null 2>&1; then
      echo "Missing $tool. Install the build dependencies with:" >&2
      echo "  brew install meson ninja pkgconf libgcrypt glib pixman" >&2
      exit 1
    fi
  done
  if ! pkg-config --exists libgcrypt; then
    echo "Missing libgcrypt development files. Run:" >&2
    echo "  brew install libgcrypt" >&2
    exit 1
  fi
fi

pio run -e "$environment"

resolved_elf="$(cd "$(dirname "$elf_path")" && pwd)/$(basename "$elf_path")"
build_directory="$(dirname "$resolved_elf")"
for image in firmware.bin bootloader.bin partitions.bin; do
  if [[ ! -f "$build_directory/$image" ]]; then
    echo "Missing $image next to $resolved_elf." >&2
    exit 1
  fi
done

if [[ ! -d "$emulator_dir/.git" ]]; then
  mkdir -p "$emulator_dir"
  git -C "$emulator_dir" init --quiet
  git -C "$emulator_dir" remote add origin "$emulator_repository"
  git -C "$emulator_dir" fetch --quiet --depth 1 origin "$emulator_revision"
  git -C "$emulator_dir" checkout --quiet --detach FETCH_HEAD
fi

cydemu_root="$emulator_dir/cyd-emu"
"$cydemu_root/core/build.sh"

case "$(uname -s)" in
  Darwin)
    qemu_library="$cydemu_root/vendor/qemu/libqemu-xtensa.dylib"
    ;;
  Linux)
    qemu_library="$cydemu_root/vendor/qemu/libqemu-xtensa.so"
    ;;
  *)
    echo "Use tools/run-cyd-emulator.ps1 on Windows." >&2
    exit 1
    ;;
esac

if [[ ! -f "$qemu_library" ]]; then
  "$cydemu_root/tools/build-qemu-posix.sh"
fi

state_dir="$repository_root/.cydemu/state"
CYDEMU_STATE="$state_dir" \
  "$cydemu_root/cydemu.sh" --instance cyd-deck stop >/dev/null 2>&1 || true
CYDEMU_STATE="$state_dir" \
  "$cydemu_root/cydemu.sh" --instance cyd-deck start \
  --board esp32-2432s028r --no-wifi
CYDEMU_STATE="$state_dir" \
  "$cydemu_root/cydemu.sh" --instance cyd-deck flash \
  "$build_directory" --board esp32-2432s028r
CYDEMU_STATE="$state_dir" \
  "$cydemu_root/cydemu.sh" --instance cyd-deck view
