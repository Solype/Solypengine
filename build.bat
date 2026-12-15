@echo off
rem Windows counterpart of build.sh, with MinGW-w64 (e.g. MSYS2's
rem mingw-w64-x86_64-toolchain and cmake on PATH). Same modes and build
rem directories; no ASan on Windows, so Debug and test only differ from
rem Release by -O0 and the asserts.
setlocal
rem Build directories and outputs are relative to the repo root, whatever
rem directory this is called from.
cd /d "%~dp0"

rem Fail early with a hint instead of a cryptic CMake error.
where cmake >nul 2>&1
if errorlevel 1 (
    echo cmake not found on PATH: install MinGW-w64 ^(MSYS2 or WinLibs, both ship cmake^) and add its bin directory to PATH. 1>&2
    exit /b 1
)
where g++ >nul 2>&1
if errorlevel 1 (
    echo g++ not found on PATH: install MinGW-w64 ^(MSYS2 or WinLibs^) and add its bin directory to PATH. MSVC is not supported. 1>&2
    exit /b 1
)
where mingw32-make >nul 2>&1
if errorlevel 1 (
    echo mingw32-make not found on PATH: it ships with MinGW-w64, add its bin directory to PATH. 1>&2
    exit /b 1
)

rem Files compiled at once. Never a bare -j: make then starts them all
rem together, which fills the RAM.
if "%JOBS%"=="" set JOBS=4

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
    cmake --build build-tests -j %JOBS% --target physics3d_tests ecs_tests network_tests render_tests scene_tests || exit /b 1
    ctest --test-dir build-tests --output-on-failure
    exit /b
) else (
    echo Usage: %0 [debug^|release^|test] 1>&2
    exit /b 1
)

cmake -B %build_dir% -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=%build_type% || exit /b 1
cmake --build %build_dir% -j %JOBS%
