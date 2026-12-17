#!/bin/sh
# Builds the SPK with the SynoCommunity toolchain.
# The spksrc tree lives in a Docker volume: toolchains cannot be unpacked onto a macOS bind mount
# (read-only directories in the archives, case-insensitive file system). The volume of
# CrystalDiskInfo for DSM (cdi-spksrc) is reused by default, so toolchains are downloaded once.
# On a machine without it, set SPKSRC to a clone of https://github.com/SynoCommunity/spksrc.
# usage: tools/build_spk.sh [ARCH]      ARCH defaults to x64-7.1 (XPEnology / DIY boxes with a PCIe slot)
set -e
ARCH="${1:-x64-7.1}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="ghcr.io/synocommunity/spksrc:latest"
VOLUME="${SPKSRC_VOLUME:-cdi-spksrc}"
SPKSRC="${SPKSRC:-$ROOT/spksrc}"

mkdir -p "$ROOT/build/spk"
set --   # the spksrc clone, when there is one (its path may contain spaces)
[ -d "$SPKSRC" ] && set -- -v "$SPKSRC:/host:ro"
docker run --rm --platform linux/amd64 \
    -v "$VOLUME":/spksrc -v "$ROOT/build/spksrc":/pkg:ro -v "$ROOT/build/spk":/out \
    "$@" \
    -e ARCH="$ARCH" -w /spksrc "$IMAGE" sh -ec '
        if [ ! -f /spksrc/mk/spksrc.spk.mk ]; then
            [ -d /host ] || { echo "empty spksrc volume: set SPKSRC to a clone of SynoCommunity/spksrc"; exit 1; }
            echo "== first run: copying the spksrc tree into the volume"
            tar -C /host --exclude="./.git" --exclude="work*" --exclude="./packages" -cf - . | tar -C /spksrc -xf -
        fi
        rm -rf /spksrc/cross/storageadapter /spksrc/spk/storageadapter /spksrc/distrib/storageadapter-dsm-*.tar.gz /spksrc/packages/storageadapter_*.spk
        cp -r /pkg/cross/storageadapter /spksrc/cross/
        cp -r /pkg/spk/storageadapter /spksrc/spk/
        cd /spksrc/spk/storageadapter
        make "arch-$ARCH"
        cp /spksrc/packages/storageadapter_*.spk /out/
    '
ls -l "$ROOT/build/spk"
