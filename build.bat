@echo off
rem Windows counterpart of build.sh, with MinGW-w64 (e.g. MSYS2's
rem mingw-w64-x86_64-toolchain and cmake on PATH). Same modes and build
rem directories; no ASan on Windows, so Debug and test only differ from
rem Release by -O1 and the asserts.
setlocal
set mode=%1
if "%mode%"=="" set mode=debug
if "%mode%"=="-h" goto help
if "%mode%"=="--help" goto help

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

rem WinLibs' cmake has no root certificates: its https downloads (json) fail.
rem Lend it those of Git for Windows, unless SSL_CERT_FILE is already set.
if "%SSL_CERT_FILE%"=="" for /f "delims=" %%G in ('where git 2^>nul') do (
    if exist "%%~dpG..\mingw64\etc\ssl\certs\ca-bundle.crt" set "SSL_CERT_FILE=%%~dpG..\mingw64\etc\ssl\certs\ca-bundle.crt"
)

set options=
if "%mode%"=="debug" (
    set build_dir=build
    set build_type=Debug
) else if "%mode%"=="release" (
    set build_dir=build-release
    set build_type=Release
    set options=-DSOLYPENGINE_EDITOR=OFF
) else if "%mode%"=="editor" (
    set build_dir=build-editor
    set build_type=RelWithDebInfo
    set options=-DSOLYPENGINE_EDITOR_BUILD=ON
) else if "%mode%"=="package" (
    goto package
) else if "%mode%"=="test" (
    cmake -B build-tests -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug -DSOLYPENGINE_GRAPHICS=OFF || exit /b 1
    rem building_tests is tactical's, a repository cloned here or not.
    set tactical_tests=
    if exist tactical\CMakeLists.txt set tactical_tests=building_tests
    call cmake --build build-tests -j %JOBS% --target physics3d_tests ecs_tests network_tests render_tests scene_tests scenes_tests ui_tests audio_tests animation_tests dungeon_tests crypt_tests %%tactical_tests%% || exit /b 1
    ctest --test-dir build-tests --output-on-failure
    exit /b
) else (
    echo Usage: %0 [debug^|release^|editor^|package^|test] 1>&2
    exit /b 1
)

cmake -B %build_dir% -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=%build_type% %options% || exit /b 1
cmake --build %build_dir% -j %JOBS%
exit /b

rem One directory per game: going from one to the other rebuilds nothing.
:package
set game=%2
if "%game%"=="" set game=bullethell
set build_dir=build-package
if not "%game%"=="bullethell" set build_dir=build-package-%game%
cmake -B %build_dir% -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DSOLYPENGINE_EDITOR=OFF -DSOLYPENGINE_ASCII=OFF -DSOLYPENGINE_PACKAGE=ON -DSOLYPENGINE_PACKAGE_GAME=%game% || exit /b 1
cmake --build %build_dir% -j %JOBS% --target engine || exit /b 1
echo.
echo The package: %~dp0dist\%game%.exe
exit /b 0

:help
echo Usage: %0 [debug^|release^|editor^|package^|test]
echo.
echo   debug    (default) no optimization, in build\
echo   release  -O3, without the editor: to ship, in build-release\
echo   editor   opens in the editor, with a Play button; -O2, in build-editor\
echo   package  one executable with everything in it, to hand out: dist\bullethell.exe,
echo            or that of the game named after it: %0 package tactical
echo   test     builds and runs the headless tests, in build-tests\
echo.
echo Environment: JOBS, files compiled at once (default 4: each takes RAM).
echo Example: %0 editor
exit /b 0
