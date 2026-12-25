#!/usr/bin/env bash
# Clean Release build of Meridian into ./build
# Usage: ./build.sh

set -e

PROJECT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$PROJECT_DIR/build"

echo "==> Fixing file timestamps to avoid ninja clock-skew..."
# Source files dated in the future make ninja configure again and again.
find "$PROJECT_DIR/src" "$PROJECT_DIR/qml" \
     "$PROJECT_DIR/CMakeLists.txt" \
     -type f \( -name "*.cpp" -o -name "*.h" -o -name "*.qml" -o -name "CMakeLists.txt" \) \
     -exec touch {} +

echo "==> Removing stale build directory..."
rm -rf "$BUILD_DIR"

echo "==> Configuring..."
cmake -S "$PROJECT_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release

echo "==> Building..."
cmake --build "$BUILD_DIR" --parallel "$(nproc)"

echo ""
echo "==> Done. Run with:"
echo "    $BUILD_DIR/bin/Meridian"
