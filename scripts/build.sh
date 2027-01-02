#!/usr/bin/env bash
# Build the T1101 UEFI boot image (Mu-Silicium + t1101Pkg).
# Used locally and by .github/workflows/build.yml.
#
#   scripts/build.sh [DEBUG|RELEASE]
#
# Requirements: Linux x86_64, git, python3 (3.11+), sudo on Debian/Ubuntu for
# apt packages. Downloads Mu-Silicium + submodules into work/ (about 5 GB) and
# leaves the image at out/Mu-t1101.img + out/Mu-t1101.img.sha256.
# No stock ROM files are needed or used: the build is source-only.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${WORK:-$ROOT/work}
MU=$WORK/Mu-Silicium
VENV=$WORK/venv
MU_REPO=https://github.com/Project-Silicium/Mu-Silicium.git
MU_PIN=990ac6e0c4fdfcc2af6976f1c93e76b9b1eade67
TARGET=${1:-DEBUG}
OUT=$ROOT/out

log() { printf '==> %s\n' "$*"; }

# 1. System packages (Debian/Ubuntu; skip when not available).
if [ -r /etc/debian_version ]; then
  MISSING=""
  for tool in git python3 clang lld llvm-objcopy aarch64-linux-gnu-gcc iasl dtc; do
    command -v "$tool" >/dev/null 2>&1 || MISSING="$MISSING $tool"
  done
  if [ -n "$MISSING" ] || ! dpkg -s uuid-dev >/dev/null 2>&1 || ! dpkg -s nasm >/dev/null 2>&1; then
    log "installing build packages ($MISSING uuid-dev nasm ...)"
    sudo apt-get update -qq
    sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq \
      git ca-certificates curl python3 python3-venv python3-pip \
      build-essential uuid-dev nasm lld clang llvm binutils-aarch64-linux-gnu \
      gcc-aarch64-linux-gnu iasl device-tree-compiler gettext mono-devel
  fi
fi
for tool in git python3 clang make; do
  command -v "$tool" >/dev/null 2>&1 || { echo "missing required tool: $tool" >&2; exit 1; }
done

# 2. Fetch Mu-Silicium at the pinned commit + submodules.
if [ ! -d "$MU/.git" ]; then
  log "cloning Mu-Silicium"
  mkdir -p "$MU"
  git -C "$MU" init -q
  git -C "$MU" remote add origin "$MU_REPO" 2>/dev/null || true
  git -C "$MU" fetch -q --depth 1 origin "$MU_PIN"
  git -C "$MU" checkout -q FETCH_HEAD
elif [ "$(git -C "$MU" rev-parse HEAD 2>/dev/null || true)" != "$MU_PIN" ]; then
  log "checking out pinned Mu-Silicium $MU_PIN"
  git -C "$MU" fetch -q --depth 1 origin "$MU_PIN"
  git -C "$MU" checkout -q FETCH_HEAD
fi
log "syncing Mu-Silicium submodules (this downloads several GB on first run)"
git -C "$MU" submodule update --init --recursive --depth 1 2>/dev/null \
  || git -C "$MU" submodule update --init --recursive

# 3. Python build environment.
if [ ! -x "$VENV/bin/python3" ]; then
  log "creating python venv"
  python3 -m venv "$VENV"
fi
# shellcheck disable=SC1091
. "$VENV/bin/activate"
python3 -m pip install -q -r "$MU/pip-requirements.txt"
export CLANGPDB_AARCH64_PREFIX=aarch64-linux-gnu-

# 4. Overlay the T1101 target + device config.
log "overlaying T1101 platform files"
mkdir -p "$MU/Platforms/Tecno"
rm -rf "$MU/Platforms/Tecno/t1101Pkg"
cp -a "$ROOT/platform/Tecno/t1101Pkg" "$MU/Platforms/Tecno/t1101Pkg"
cp "$ROOT/Resources/Configs/t1101.toml" "$MU/Resources/Configs/t1101.toml"

# 4b. Override upstream files with T1101-specific versions.
cp "$ROOT/platform/Tecno/t1101Pkg/overrides/SimpleFb.c" \
   "$MU/Silicon/Silicium/SiliciumPkg/Drivers/SimpleFbDxe/SimpleFb.c"
cp "$ROOT/platform/Tecno/t1101Pkg/overrides/FrameBufferSerialPortLib.c" \
   "$MU/Silicon/Silicium/SiliciumPkg/Library/FrameBufferSerialPortLib/FrameBufferSerialPortLib.c"
cp "$ROOT/platform/Tecno/t1101Pkg/overrides/PlatformHelper.S" \
   "$MU/Silicon/MediaTek/MT6789Pkg/Library/PlatformSecLib/AArch64/PlatformHelper.S"

# Add T1101 SCSI sense-key diagnostics and longer UFS HCE recovery waits
# to the pinned Mu_Basecore sources.
python3 "$ROOT/scripts/patch_scsi_sense.py" \
  "$MU/Mu_Basecore/MdeModulePkg/Bus/Scsi/ScsiDiskDxe/ScsiDisk.c"
python3 "$ROOT/scripts/patch_ufs_hce_timeout.py" \
  "$MU/Mu_Basecore/MdeModulePkg/Bus/Ufs/UfsPassThruDxe/UfsPassThruHci.c"
python3 "$ROOT/scripts/patch_ufs_task_attr.py" \
  "$MU/Mu_Basecore/MdeModulePkg/Bus/Ufs/UfsPassThruDxe/UfsPassThruHci.c"
python3 "$ROOT/scripts/patch_ufs_nop_debug.py" \
  "$MU/Mu_Basecore/MdeModulePkg/Bus/Ufs/UfsPassThruDxe/UfsPassThruHci.c"

grep -q "T1101GetFrameBufferStride" \
  "$MU/Silicon/Silicium/SiliciumPkg/Library/FrameBufferSerialPortLib/FrameBufferSerialPortLib.c" \
  || { echo "FrameBufferSerial override was not applied" >&2; exit 1; }

# 5. Build.
log "building Mu-t1101.img ($TARGET)"
cd "$MU"
python3 build_uefi.py -d t1101 -r "$TARGET" -c

# 6. Collect output.
[ -f "$MU/Mu-t1101.img" ] || { echo "build finished but Mu-t1101.img is missing" >&2; exit 1; }

# 6b. Structural checks on the UEFI FD (before gzip packing).
FD=$(find "$MU/Build/t1101Pkg" -name SILICIUM_UEFI.fd -print -quit 2>/dev/null || true)
if [ -n "$FD" ]; then
  log "checking $FD"
  grep -aq "atag,videolfb-fb_base_l" "$FD" || { echo "FDT framebuffer parser missing from FD" >&2; exit 1; }
  for drv in MsdcDxe EmmcDxe SdDxe; do
    if grep -aq "$drv" "$FD"; then echo "unexpected storage driver $drv in FD" >&2; exit 1; fi
  done
  log "FD checks passed (FDT parser present; no MSDC/eMMC/SD driver)"
fi

mkdir -p "$OUT"
cp "$MU/Mu-t1101.img" "$OUT/Mu-t1101.img"
(cd "$OUT" && sha256sum Mu-t1101.img >Mu-t1101.img.sha256)
log "built $OUT/Mu-t1101.img ($(stat -c %s "$OUT/Mu-t1101.img") bytes)"
cat "$OUT/Mu-t1101.img.sha256"
