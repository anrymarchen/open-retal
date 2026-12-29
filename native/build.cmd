@echo off
rem Builds the C version with the portable tools in toolchain\ and runs its tests.
rem Result: build\native\openretal.exe
setlocal
set "ROOT=%~dp0.."
set "PATH=%ROOT%\toolchain\w64\w64devkit\bin;%ROOT%\toolchain\cmake\cmake-4.5.2-windows-x86_64\bin;%PATH%"
cmake -S "%~dp0." -B "%ROOT%\build\native" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=gcc "-DCMAKE_PREFIX_PATH=%ROOT%\toolchain\sdl3\SDL3-3.4.22\x86_64-w64-mingw32" || exit /b 1
cmake --build "%ROOT%\build\native" || exit /b 1
ctest --test-dir "%ROOT%\build\native" --output-on-failure || exit /b 1
