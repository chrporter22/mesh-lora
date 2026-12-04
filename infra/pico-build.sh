#!/bin/sh
set -e

usage() {
    echo "Usage: pico-build <firmware-directory>"
    echo "Example: pico-build firmware/pico-sensor"
    echo ""
    echo "Builds the firmware in <firmware-directory> using the Pico SDK."
    echo "Output UF2 is written to <firmware-directory>/build/."
}

if [ "$1" = "--help" ] || [ -z "$1" ]; then
    usage
    exit 0
fi

FIRMWARE_DIR="$1"

if [ ! -d "$FIRMWARE_DIR" ]; then
    echo "Error: directory '$FIRMWARE_DIR' does not exist" >&2
    exit 1
fi

if [ ! -f "$FIRMWARE_DIR/CMakeLists.txt" ]; then
    echo "Error: '$FIRMWARE_DIR/CMakeLists.txt' not found" >&2
    exit 1
fi

cd "$FIRMWARE_DIR"
mkdir -p build
cmake -G Ninja -B build -S . -DPICO_BOARD=pico_w
cmake --build build --config Release

echo ""
echo "Build complete. UF2 output:"
ls -la build/*.uf2 2>/dev/null || { echo "(no .uf2 files found)"; exit 1; }
