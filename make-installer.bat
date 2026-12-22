@echo off
setlocal
if not defined BUILD_DIR if not exist "%~dp0..\build\splat-workbench-full\CMakeCache.txt" (
    if exist "%~dp0..\build\splat-viewer-full\CMakeCache.txt" set "BUILD_DIR=%~dp0..\build\splat-viewer-full"
)
if not defined BUILD_DIR set "BUILD_DIR=%~dp0..\build\splat-workbench-full"
if not exist "%BUILD_DIR%\CMakeCache.txt" (
    echo No configured build. Run rebuild.bat first or set BUILD_DIR. 1>&2
    exit /b 1
)
cmake -S "%~dp0." -B "%BUILD_DIR%" || exit /b 1
cmake --build "%BUILD_DIR%" --config Release --target installer
exit /b %errorlevel%
