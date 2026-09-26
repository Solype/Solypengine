#!/bin/bash

# Debug (default): ASan on, no optimization — for day-to-day dev, catches
# memory bugs. Release: -O3, no ASan — for judging real perf/game feel.
# Kept in separate build directories so switching back and forth never
# needs a clean rebuild (see top-level CMakeLists.txt).
mode="${1:-debug}"

case "$mode" in
    debug)
        build_dir="build"
        build_type="Debug"
        ;;
    release)
        build_dir="build-release"
        build_type="Release"
        ;;
    *)
        echo "Usage: $0 [debug|release]" >&2
        exit 1
        ;;
esac

cmake -B "$build_dir" -DCMAKE_BUILD_TYPE="$build_type"
cmake --build "$build_dir" -j
