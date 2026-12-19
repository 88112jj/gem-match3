@echo off
rem ============================================================
rem  Build and run D module shop tests: tests_shop.c + src/shop.c
rem  Run from repo root, or double-click this file (uses %~dp0).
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
    echo [ERROR] MSVC not found. Run from "Developer Command Prompt for VS 2022".
    exit /b 1
)

:build
cl /nologo /std:c11 /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc ^
   tests_shop.c src\shop.c /Fe:tests_shop.exe
if errorlevel 1 (
    echo [BUILD FAILED]
    exit /b 1
)

tests_shop.exe
exit /b %errorlevel%
