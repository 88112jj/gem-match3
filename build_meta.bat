@echo off
rem ============================================================
rem  Build and run tests_meta.c  (C module extension: meta/rating/shop)
rem  Put tests_meta.c in the repo root, then double-click this file.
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
    echo [ERROR] MSVC not found. Run from "Developer Command Prompt for VS 2022"
    exit /b 1
)

:build
set "CFLAGS=/nologo /std:c11 /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc"
cl %CFLAGS% tests_meta.c src\meta.c src\shop.c src\controller.c src\state.c src\undo.c src\log.c src\board.c src\match.c src\graph.c /Fe:tests_meta.exe
if errorlevel 1 (
    echo [BUILD FAILED]
    exit /b 1
)

tests_meta.exe
exit /b %errorlevel%
