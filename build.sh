#!/bin/bash

# Debug (default): ASan on, no optimization — for day-to-day dev, catches
# memory bugs. Release: -O3, no ASan — for judging real perf/game feel.
# Test: Debug (ASan) without the graphics library (no raylib download or
# build), builds and runs only the headless tests.
# Kept in separate build directories so switching back and forth never
# needs a clean rebuild (see top-level CMakeLists.txt).
mode="${1:-debug}"

# How many files are compiled at once. Never a bare -j: make then starts
# them all together, and each compiler takes up to several hundred MB (a
# PC with 12 cores and 15 GB of RAM froze on it).
jobs="${JOBS:-4}"

case "$mode" in
    debug)
        build_dir="build"
        build_type="Debug"
        ;;
    release)
        build_dir="build-release"
        build_type="Release"
        ;;
    test)
        cmake -B build-tests -DCMAKE_BUILD_TYPE=Debug -DSOLYPENGINE_GRAPHICS=OFF || exit 1
        cmake --build build-tests -j "$jobs" --target physics3d_tests ecs_tests network_tests render_tests scene_tests || exit 1
        exec ctest --test-dir build-tests --output-on-failure
        ;;
    *)
        echo "Usage: $0 [debug|release|test]" >&2
        exit 1
        ;;
esac

cmake -B "$build_dir" -DCMAKE_BUILD_TYPE="$build_type"
cmake --build "$build_dir" -j "$jobs"
