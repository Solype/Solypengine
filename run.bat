@echo off
rem Runs the engine built by build.bat. With no argument, picks the raylib
rem renderer so there is no prompt; any argument replaces that default and
rem is passed as is (run.bat --renderer=ascii, run.bat --headless).
rem MinGW's bin must be on PATH (libstdc++-6.dll...).
setlocal
rem Plugins and assets are looked up relative to the repo root.
cd /d "%~dp0"

if not exist solypengine.exe (
    echo solypengine.exe not found: run build.bat first. 1>&2
    exit /b 1
)

rem Full path: cmd skips the current directory when
rem NoDefaultCurrentDirectoryInExePath is set.
if "%~1"=="" (
    "%~dp0solypengine.exe" --renderer=graphics
) else (
    "%~dp0solypengine.exe" %*
)
