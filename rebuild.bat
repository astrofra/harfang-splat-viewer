@echo off
setlocal EnableExtensions DisableDelayedExpansion

rem Build the Windows x64 Release app and its bundled CUDA trainer.
for %%I in ("%~dp0.") do set "REPO=%%~fI"
for %%I in ("%REPO%\..") do set "WORK=%%~fI"
if not defined HG_DIST set "HG_DIST=%WORK%\install"
if not defined INSTALL_DIR set "INSTALL_DIR=%WORK%\install"
set "APP_DIR=%INSTALL_DIR%\splat-workbench"
if not defined BUILD_JOBS set "BUILD_JOBS=6"
if not defined VIEWER_GPU_TESTS set "VIEWER_GPU_TESTS=ON"

rem Reuse the pre-rename build tree and its LibTorch and OpenCV downloads.
if not defined BUILD_DIR if not exist "%WORK%\build\splat-workbench-full\CMakeCache.txt" (
    if exist "%WORK%\build\splat-viewer-full\CMakeCache.txt" set "BUILD_DIR=%WORK%\build\splat-viewer-full"
)
if not defined BUILD_DIR set "BUILD_DIR=%WORK%\build\splat-workbench-full"

rem CUDA 13.0 can use MSVC 14.44 even when the app builds with VS 2026.
if not defined VIEWER_OPENSPLAT_MSVC_DIR (
    for /d %%I in ("%WORK%\deps\msvc-14.44\Contents\VC\Tools\MSVC\14.44.*") do (
        if exist "%%I\bin\Hostx64\x64\cl.exe" set "VIEWER_OPENSPLAT_MSVC_DIR=%%I"
    )
)

echo [1/4] Configuring Splat Workbench in "%BUILD_DIR%"
cmake -S "%REPO%" -B "%BUILD_DIR%" -A x64 ^
    -DCMAKE_CONFIGURATION_TYPES=Release "-DCMAKE_INSTALL_PREFIX=%APP_DIR%" ^
    "-DHG_DIST=%HG_DIST%" -DBUILD_TESTING=ON "-DVIEWER_GPU_TESTS=%VIEWER_GPU_TESTS%" ^
    -DVIEWER_BUNDLE_OPENSPLAT=ON "-DVIEWER_OPENSPLAT_MSVC_DIR=%VIEWER_OPENSPLAT_MSVC_DIR%"
if errorlevel 1 exit /b %errorlevel%

echo [2/4] Rebuilding Release with OpenSplat and CUDA
cmake --build "%BUILD_DIR%" --config Release --clean-first --parallel "%BUILD_JOBS%"
if errorlevel 1 exit /b %errorlevel%

echo [3/4] Running tests
ctest --test-dir "%BUILD_DIR%" -C Release --output-on-failure --no-tests=error
if errorlevel 1 exit /b %errorlevel%

echo [4/4] Installing in "%APP_DIR%"
cmake --install "%BUILD_DIR%" --config Release --component viewer
if errorlevel 1 exit /b %errorlevel%
if not exist "%APP_DIR%\splat-workbench.exe" (
    echo Missing "%APP_DIR%\splat-workbench.exe" after installation. 1>&2
    exit /b 1
)
echo Ready to run "%APP_DIR%\splat-workbench.exe"
exit /b 0
