@echo off
setlocal
cd /d "%~dp0"
rem A's special-move tests use B's match rules. Save tests use the actual map and shop.
where gcc >nul 2>nul
if errorlevel 1 goto msvc
gcc -std=c11 -Wall -Wextra -Isrc tests.c src/board.c src/match.c src/graph.c -o board_tests.exe
if errorlevel 1 exit /b 1
gcc -std=c11 -Wall -Wextra -Isrc tests_save.c src/save.c src/meta.c src/levelmap.c -o save_tests.exe
if errorlevel 1 exit /b 1
goto run
:msvc
cl /nologo /std:c11 /utf-8 /W3 /Isrc tests.c src\board.c src\match.c src\graph.c /Fe:board_tests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c11 /utf-8 /W3 /Isrc tests_save.c src\save.c src\meta.c src\levelmap.c /Fe:save_tests.exe
if errorlevel 1 exit /b 1
:run
board_tests.exe
if errorlevel 1 exit /b 1
save_tests.exe
exit /b %errorlevel%
