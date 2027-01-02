#!/bin/bash

# Debug (default): ASan on, little optimization (-DSOLYPENGINE_FAST_DEBUG=OFF: none) — for day-to-day dev, catches
# memory bugs. Release: -O3, no ASan — for judging real perf/game feel.
# Test: Debug (ASan) without the graphics library (no raylib download or
# build), builds and runs only the headless tests.
# Kept in separate build directories so switching back and forth never
# needs a clean rebuild (see top-level CMakeLists.txt).
# Editor: the engine opens in the editor, the game is played from it. -O2,
# no ASan; scenes and shaders are read from the source tree, as in Debug.
usage() {
    cat <<EOF
Usage: $0 [debug|release|editor|package|test] [target...]

  debug    (default) -O1 and AddressSanitizer, in build/
  release  -O3, without the editor: to ship, in build-release/
  editor   opens in the editor, with a Play button; -O2, in build-editor/
  package  one executable with the renderer, the game, its plugins and its
           files in it, to hand out: dist/bullethell, or that of the game
           named after it (package tactical); -O3, in build-package/
  test     builds and runs the headless tests, in build-tests/

The first three give ./solypengine, to run from the repo root. The package
runs from anywhere. With targets (bullethell...), they build only
those with the engine and the renderer: no other game, nor the tests.
Environment: JOBS, files compiled at once (default: what the free RAM allows,
from 2 to 8).
Examples: $0 debug bullethell
          JOBS=8 $0 editor
EOF
}

mode="${1:-debug}"

# How many files are compiled at once. Never a bare -j: make then starts
# them all together, and each compiler takes up to several hundred MB (a
# PC with 12 cores and 15 GB of RAM froze on it).
# One for each free GB, 3 GB left to the rest.
free_gb="$(awk '/^MemAvailable/ { print int($2 / 1048576) }' /proc/meminfo 2>/dev/null)"
jobs="$(( ${free_gb:-7} - 3 ))"
jobs="$(( jobs < 2 ? 2 : jobs > 8 ? 8 : jobs ))"
jobs="${JOBS:-$jobs}"

options=()
case "$mode" in
    -h|--help)
        usage
        exit 0
        ;;
    debug)
        build_dir="build"
        build_type="Debug"
        ;;
    release)
        build_dir="build-release"
        build_type="Release"
        # Explicit: directories made before remember it on.
        options=(-DSOLYPENGINE_EDITOR=OFF)
        ;;
    editor)
        build_dir="build-editor"
        build_type="RelWithDebInfo"
        options=(-DSOLYPENGINE_EDITOR_BUILD=ON)
        ;;
    package)
        # One directory per game: going from one to the other rebuilds nothing.
        game="${2:-bullethell}"
        build_dir="build-package"
        [ "$game" != bullethell ] && build_dir="build-package-$game"
        cmake -B "$build_dir" -DCMAKE_BUILD_TYPE=Release -DSOLYPENGINE_EDITOR=OFF -DSOLYPENGINE_ASCII=OFF \
            -DSOLYPENGINE_PACKAGE=ON -DSOLYPENGINE_PACKAGE_GAME="$game" || exit 1
        cmake --build "$build_dir" -j "$jobs" --target engine || exit 1
        ls -lh dist/
        exit 0
        ;;
    test)
        cmake -B build-tests -DCMAKE_BUILD_TYPE=Debug -DSOLYPENGINE_GRAPHICS=OFF || exit 1
        # building_tests is tactical's, a repository cloned here or not.
        tactical_tests=()
        [ -f tactical/CMakeLists.txt ] && tactical_tests=(building_tests)
        cmake --build build-tests -j "$jobs" --target physics3d_tests ecs_tests network_tests render_tests scene_tests scenes_tests ui_tests audio_tests animation_tests dungeon_tests "${tactical_tests[@]}" crypt_tests steam_tests mock_steam || exit 1
        exec ctest --test-dir build-tests --output-on-failure
        ;;
    *)
        usage >&2
        exit 1
        ;;
esac

cmake -B "$build_dir" -DCMAKE_BUILD_TYPE="$build_type" "${options[@]}" || exit 1
targets=("${@:2}")
[ "${#targets[@]}" -gt 0 ] && targets=(--target engine graphics "${targets[@]}")
cmake --build "$build_dir" -j "$jobs" "${targets[@]}"
