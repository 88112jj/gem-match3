@echo off
rem ============================================================
rem  Build the full game (v0.1 minimal playable UI)
rem  Usage: run from repo root, or double-click (uses %~dp0)
rem ============================================================
setlocal
cd /d "%~dp0"

where cl >nul 2>nul
if errorlevel 1 goto :find_vs
goto :build

:find_vs
set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if exist "%VCVARS%" (
    call "%VCVARS%" >nul 2>&1
) else (
    echo [ERROR] MSVC not found.
    exit /b 1
)

:build
cl /nologo /std:c11 /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc ^
   src\main.c src\ui_win32.c ^
   src\controller.c src\state.c src\undo.c src\log.c ^
   src\board.c src\match.c src\graph.c ^
   src\meta.c src\shop.c src\levelmap.c src\save.c ^
   /Fe:game.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib winmm.lib
if errorlevel 1 (
    echo [BUILD FAILED]
    exit /b 1
)
echo [OK] game.exe built. Double-click it to play.
