@echo off
rem Builds AutoClick.exe with llvm-mingw / MinGW-w64 (g++ must be on PATH).
setlocal
cd /d "%~dp0"

if not exist build mkdir build

echo [1/2] resources
windres -I res res\app.rc -O coff -o build\app.res || goto :error

echo [2/2] compiling
g++ src\ui.cpp src\engine.cpp src\macro.cpp build\app.res -o build\AutoClick.exe ^
    -std=c++17 -municode -mwindows -O2 -DNDEBUG -DUNICODE -D_UNICODE ^
    -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -finput-charset=UTF-8 ^
    -ffunction-sections -fdata-sections -Wl,--gc-sections -s ^
    -static -static-libgcc -static-libstdc++ ^
    -lgdiplus -ldwmapi -lwinmm -lcomdlg32 -lshell32 -luser32 -lgdi32 -lole32 || goto :error

echo.
echo Done: build\AutoClick.exe
goto :eof

:error
echo.
echo Build failed.
exit /b 1
