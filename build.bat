@echo off
setlocal

rem ============================================================
rem  LinkScope command-line build script (Qt 6.11.1 MinGW_64)
rem  Usage: build.bat [debug|release]    default: release
rem  Steps: qmake -> mingw32-make -> windeployqt (copy Qt DLLs)
rem  gdb/openocd are auto-copied next to the exe by QMAKE_POST_LINK.
rem ============================================================

set "CONFIG=release"
if /i "%~1"=="debug" set "CONFIG=debug"

rem ===== Toolchain paths (edit these two lines for your machine) =====
set "QT_BIN=D:\Qt\6.11.1\mingw_64\bin"
set "MINGW_BIN=D:\Qt\Tools\mingw1310_64\bin"

if not exist "%QT_BIN%\qmake.exe" (
    echo [ERROR] qmake.exe not found: %QT_BIN%\qmake.exe
    echo         Edit QT_BIN at the top of this script to point to your Qt MinGW bin dir
    exit /b 1
)
if not exist "%MINGW_BIN%\mingw32-make.exe" (
    echo [ERROR] mingw32-make.exe not found: %MINGW_BIN%\mingw32-make.exe
    echo         Edit MINGW_BIN at the top of this script to point to your MinGW bin dir
    exit /b 1
)

rem Minimal PATH (Qt/MinGW/system only) so git-bash's sh.exe does not interfere with mingw32-make
set "PATH=%QT_BIN%;%MINGW_BIN%;%SystemRoot%\System32;%SystemRoot%"

set "SRC=%~dp0"
if "%SRC:~-1%"=="\" set "SRC=%SRC:~0,-1%"
set "BUILD=%SRC%\build_cmdline"

if not exist "%BUILD%" mkdir "%BUILD%"
pushd "%BUILD%"

echo [1/3] qmake  (CONFIG=%CONFIG%)
qmake.exe "%SRC%\LinkScope.pro" -spec win32-g++ "CONFIG+=%CONFIG%"
if errorlevel 1 ( echo. & echo [FAILED] qmake error & goto fail )

echo [2/3] mingw32-make -j%NUMBER_OF_PROCESSORS%
mingw32-make.exe -j%NUMBER_OF_PROCESSORS%
if errorlevel 1 ( echo. & echo [FAILED] make error & goto fail )

echo [3/3] windeployqt (copying Qt runtime DLLs next to exe)
windeployqt.exe --no-translations --no-system-d3d-compiler --no-opengl-sw "%BUILD%\LinkScope.exe"
if errorlevel 1 ( echo. & echo [FAILED] windeployqt error & goto fail )

rem Chinese translations for standard dialogs (QColorDialog etc.)
if not exist "%BUILD%\translations" mkdir "%BUILD%\translations"
if exist "%QT_BIN%\..\translations\qtbase_zh_CN.qm" copy /y "%QT_BIN%\..\translations\qtbase_zh_CN.qm" "%BUILD%\translations\" >nul
if exist "%QT_BIN%\..\translations\qt_zh_CN.qm" copy /y "%QT_BIN%\..\translations\qt_zh_CN.qm" "%BUILD%\translations\" >nul

echo.
echo ============================================================
echo  Build succeeded
echo  Output: %BUILD%\LinkScope.exe
echo ============================================================
popd
endlocal
exit /b 0

:fail
popd
endlocal
exit /b 1
