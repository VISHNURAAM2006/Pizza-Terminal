@echo off
REM Compile server.c with MinGW GCC on Windows
REM This requires MinGW-w64 or similar to be installed

echo Attempting to compile server.c...

REM Try MinGW
if exist "C:\MinGW\bin\gcc.exe" (
    "C:\MinGW\bin\gcc.exe" server.c -o server.exe -lws2_32 -lpthread
    if exist server.exe (
        echo Build successful! Created server.exe
        echo Run with: server.exe
        exit /b 0
    )
)

REM Try MinGW-w64
if exist "C:\mingw-w64\x86_64-w64-mingw32\bin\gcc.exe" (
    "C:\mingw-w64\x86_64-w64-mingw32\bin\gcc.exe" server.c -o server.exe -lws2_32 -lpthread
    if exist server.exe (
        echo Build successful! Created server.exe
        echo Run with: server.exe
        exit /b 0
    )
)

REM Try system GCC (if in PATH)
gcc server.c -o server.exe -lws2_32 -lpthread
if exist server.exe (
    echo Build successful! Created server.exe
    echo Run with: server.exe
    exit /b 0
)

echo.
echo ERROR: Could not find GCC compiler!
echo.
echo Please install MinGW-w64 from: https://www.mingw-w64.org/
echo Or use:
echo   - TDM-GCC: https://jmeubank.github.io/tdm-gcc/
echo   - Visual Studio Build Tools (for MSVC)
echo.
exit /b 1
