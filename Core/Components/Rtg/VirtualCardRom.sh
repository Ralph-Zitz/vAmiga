#!/bin/sh
# Assembles the driver of the virtual graphics card (needs podman or docker)
set -e
cd "$(dirname "$0")"
run=$(command -v podman || command -v docker)
inc=/opt/m68k-amigaos/m68k-amigaos
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp VirtualCardRom.s "$tmp"
"$run" run --rm --network none -v "$tmp:/w" -w /w --entrypoint /opt/m68k-amigaos/bin/vasmm68k_mot \
    docker.io/amigadev/crosstools:m68k-amigaos \
    -quiet -spaces -Fbin -m68020 -no-opt -I$inc/include -I$inc/ndk-include -o rom.bin VirtualCardRom.s
{
    echo "// Driver of the virtual graphics card"
    echo "// Generated from VirtualCardRom.s by VirtualCardRom.sh"
    echo
    echo "#pragma once"
    echo
    echo "namespace vamiga {"
    echo
    echo "const u8 virtualCardRom[] = {"
    echo
    od -An -v -tx1 "$tmp/rom.bin" | sed 's/ \(..\)/ 0x\1,/g; s/^/   /'
    echo "};"
    echo
    echo "}"
} > VirtualCardRom.h
