#!/usr/bin/env bash
# Build the T1101 SAN_UEFI I image (source-only, GitHub Actions friendly).
# This uses the public RennsProject SAN_UEFI core at a pinned commit plus the
# T1101 device tree committed in san/ in this repository.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-$ROOT/work}
SAN=$WORK/SAN_UEFI
OUT=$ROOT/out
SAN_REPO=https://github.com/ahsanihlwn/SAN_UEFI.git
SAN_PIN=c3abd50cb84a3ca9c0ad773f1a44cf4a67d8f4c3

log() { printf '==> %s\n' "$*"; }

# 1. System packages (Debian/Ubuntu CI or local).
if [ -r /etc/debian_version ]; then
  log "checking build packages"
  if ! dpkg -s uuid-dev nasm clang lld llvm acpica-tools device-tree-compiler >/dev/null 2>&1; then
    sudo apt-get update -qq
    sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq \
      git python3 python3-venv python3-pip build-essential uuid-dev nasm \
      clang lld llvm binutils-aarch64-linux-gnu gcc-aarch64-linux-gnu \
      acpica-tools device-tree-compiler
  fi
fi

# 2. Fetch pinned SAN_UEFI + submodules.
if [ ! -d "$SAN/.git" ]; then
  log "cloning SAN_UEFI"
  mkdir -p "$SAN"
  git -C "$SAN" init -q
  git -C "$SAN" remote add origin "$SAN_REPO" 2>/dev/null || true
  git -C "$SAN" fetch -q --depth 1 origin "$SAN_PIN"
  git -C "$SAN" checkout -q FETCH_HEAD
elif [ "$(git -C "$SAN" rev-parse HEAD 2>/dev/null || true)" != "$SAN_PIN" ]; then
  log "checking out pinned SAN_UEFI $SAN_PIN"
  git -C "$SAN" fetch -q --depth 1 origin "$SAN_PIN"
  git -C "$SAN" checkout -q FETCH_HEAD
fi
git -C "$SAN" submodule update --init --recursive --depth 1

# 3. Overlay T1101 board configuration and stride patch.
log "overlaying T1101 SAN device tree"
cp "$ROOT/san/board.sancfg" "$SAN/board.sancfg"
mkdir -p "$SAN/device/tecno"
rm -rf "$SAN/device/tecno/t1101"
cp -a "$ROOT/san/device/tecno/t1101" "$SAN/device/tecno/t1101"
python3 "$ROOT/scripts/patch_san_simplefb.py" \
  "$SAN/Silicon/MediaTek/MediaTekPkg/Drivers/SimpleFbDxe/SimpleFbDxe.c"
python3 "$ROOT/scripts/patch_san_prepi_align.py" \
  "$SAN/tools/san_codegen.py"
python3 "$ROOT/scripts/patch_san_no_uart_poll.py" \
  "$SAN/Silicon/MediaTek/MediaTekPkg/MediaTekCommonDsc.inc"
python3 "$ROOT/scripts/patch_san_prepi_fb_diag.py" \
  "$SAN/core/SanCorePkg/PrePi/PrePi.c" \
  "$SAN/core/SanCorePkg/PrePi/ModuleEntryPoint.S"

# 4. Validate and build.
log "validating SAN_UEFI config"
python3 "$SAN/san.py" --device tecno/t1101 validate

log "building SAN_UEFI for T1101"
python3 "$SAN/san.py" --device tecno/t1101 build-uefi --revision 001

IMG=$SAN/out/t1101/001/boot-SAN-I-t1101.img
[ -f "$IMG" ] || { echo "SAN build finished without $IMG" >&2; exit 1; }
size=$(stat -c %s "$IMG")
log "SAN boot image size: $size bytes"
[ "$size" -le 67108864 ] || { echo "SAN boot image exceeds 64 MiB boot_a" >&2; exit 1; }

mkdir -p "$OUT"
cp "$IMG" "$OUT/SAN-t1101.img"
(cd "$OUT" && sha256sum SAN-t1101.img >SAN-t1101.img.sha256)
log "built $OUT/SAN-t1101.img"
cat "$OUT/SAN-t1101.img.sha256"

# 5b. Mu-style raw-FD Android image: bypass the generic SAN BootShim and gzip
# the EDK2 FD directly. The FD is linked at the board's fd_base (0x40000000),
# matching the proven Mu/MediaTek kernel load address.
FD="$(find "$SAN/out/t1101/001" -type f -name 'T1101_UEFI.fd' 2>/dev/null | head -n 1)"
if [ -n "$FD" ] && [ -f "$FD" ]; then
  python3 "$ROOT/scripts/mk_raw_android_boot.py" \
    --fd "$FD" --template "$IMG" --out "$OUT/SAN-t1101-rawfd.img"
  (cd "$OUT" && sha256sum SAN-t1101-rawfd.img >SAN-t1101-rawfd.img.sha256)
  cat "$OUT/SAN-t1101-rawfd.img.sha256"
else
  log "WARNING: T1101_UEFI.fd not found under $SAN/out/t1101/001; skipping raw-FD image"
fi
