@echo off
rem Windows counterpart of build.sh, with MinGW-w64 (e.g. MSYS2's
rem mingw-w64-x86_64-toolchain and cmake on PATH). Same modes and build
rem directories; no ASan on Windows, so Debug and test only differ from
rem Release by -O0 and the asserts.
setlocal
set mode=%1
if "%mode%"=="" set mode=debug

if "%mode%"=="debug" (
    set build_dir=build
    set build_type=Debug
) else if "%mode%"=="release" (
    set build_dir=build-release
    set build_type=Release
) else if "%mode%"=="test" (
    cmake -B build-tests -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug -DSOLYPENGINE_GRAPHICS=OFF || exit /b 1
    cmake --build build-tests -j --target physics3d_tests ecs_tests || exit /b 1
    ctest --test-dir build-tests --output-on-failure
    exit /b
) else (
    echo Usage: %0 [debug^|release^|test] 1>&2
    exit /b 1
)

cmake -B %build_dir% -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=%build_type% || exit /b 1
cmake --build %build_dir% -j
