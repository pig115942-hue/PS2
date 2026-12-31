#!/usr/bin/env bash
set -euo pipefail

# Build HARVEST & HAVOC for PlayStation 2 and package as ISO + CHD.
# Requirements: PS2SDK, gsKit, mkisofs (or genisoimage), and chdman (from MAME tools).

if [[ -z "${PS2SDK:-}" ]]; then
  echo "ERROR: PS2SDK environment variable is not set."
  echo "Install ps2dev/ps2toolchain and set PS2SDK and GSKIT."
  exit 1
fi

export GSKIT="${GSKIT:-$PS2SDK/gsKit}"

echo "[1/3] Compiling HARVEST.ELF..."
make clean
make all

echo "[2/3] Building bootable PS2 ISO..."
mkdir -p iso_root
cp HARVEST.ELF SYSTEM.CNF iso_root/

if command -v mkisofs >/dev/null 2>&1; then
  mkisofs -l -o HARVEST_HAVOC.iso -V HARVEST_HAVOC -sysid PLAYSTATION iso_root/
elif command -v genisoimage >/dev/null 2>&1; then
  genisoimage -l -o HARVEST_HAVOC.iso -V HARVEST_HAVOC -sysid PLAYSTATION iso_root/
else
  echo "ERROR: Neither mkisofs nor genisoimage found."
  exit 1
fi

echo "[3/3] Converting ISO to CHD..."
if command -v chdman >/dev/null 2>&1; then
  chdman createcd -i HARVEST_HAVOC.iso -o HARVEST_HAVOC.chd
  echo "Done! Generated HARVEST_HAVOC.chd"
else
  echo "WARNING: chdman not found. HARVEST_HAVOC.iso is ready."
  echo "Install mame-tools and run: chdman createcd -i HARVEST_HAVOC.iso -o HARVEST_HAVOC.chd"
fi
