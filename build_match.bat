@echo off
rem ============================================================
rem  Build and run tests_match.c  (B module: match / graph)
rem  Put tests_match.c in the repo root, then double-click this file.
rem  Needs: src\match.c src\graph.c src\board.c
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
cl /nologo /std:c11 /utf-8 /W3 /Isrc ^
   tests_match.c ^
   src\match.c src\graph.c src\board.c ^
   /Fe:tests_match.exe
if errorlevel 1 (
    echo [BUILD FAILED]
    exit /b 1
)

tests_match.exe
exit /b %errorlevel%
