@echo off
rem ============================================================
rem  C module test script (controller / state / undo / log)
rem  Put this file and tests_controller.c in the repo root.
rem  Requires: src\board.c src\match.c src\graph.c (modules A and B)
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
    echo [ERROR] MSVC not found. Run this from "Developer Command Prompt for VS 2022",
    echo         or install MinGW and compile with gcc.
    exit /b 1
)

:build
cl /nologo /std:c11 /utf-8 /W3 /Isrc ^
   tests_controller.c ^
   src\controller.c src\state.c src\undo.c src\log.c ^
   src\board.c src\match.c src\graph.c ^
   /Fe:tests_controller.exe
if errorlevel 1 (
    echo [BUILD FAILED]
    exit /b 1
)

tests_controller.exe
exit /b %errorlevel%
