@echo off
rem The Windows package, from what is committed only, so that no game file can get in.
rem Result: build\release\openretal-0.7.8-windows-x64.zip
setlocal
set "ROOT=%~dp0.."
set "OUT=%ROOT%\build\release"
set "NAME=openretal-0.7.8-windows-x64"
set "SDL=%ROOT%\toolchain\sdl3\SDL3-3.4.22"
set "MUNT=%ROOT%\toolchain\munt"
set "PATH=%ROOT%\toolchain\w64\w64devkit\bin;%ROOT%\toolchain\cmake\cmake-4.5.2-windows-x86_64\bin;%PATH%"
if not exist "%MUNT%\mt32emu\CMakeLists.txt" (echo toolchain\munt is missing: the source of Munt, tag munt_2_8_4. & exit /b 1)
if exist "%OUT%" (echo Move or delete build\release first. & exit /b 1)
mkdir "%OUT%\source" "%OUT%\%NAME%" || exit /b 1
git -C "%ROOT%" archive -o "%OUT%\source.zip" HEAD || exit /b 1
%SystemRoot%\System32\tar.exe -xf "%OUT%\source.zip" -C "%OUT%\source" || exit /b 1
cmake -S "%OUT%\source\native" -B "%OUT%\build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ "-DMUNT=%MUNT%" "-DCMAKE_PREFIX_PATH=%SDL%\x86_64-w64-mingw32" || exit /b 1
cmake --build "%OUT%\build" || exit /b 1
ctest --test-dir "%OUT%\build" -j 4 --output-on-failure || exit /b 1
copy /y "%OUT%\build\openretal.exe" "%OUT%\%NAME%" >nul || exit /b 1
copy /y "%OUT%\build\SDL3.dll" "%OUT%\%NAME%" >nul || exit /b 1
copy /y "%OUT%\source\README.md" "%OUT%\%NAME%" >nul || exit /b 1
copy /y "%OUT%\source\LICENSE" "%OUT%\%NAME%\LICENSE.txt" >nul || exit /b 1
copy /y "%SDL%\LICENSE.txt" "%OUT%\%NAME%\LICENSE-SDL.txt" >nul || exit /b 1
copy /y "%MUNT%\mt32emu\COPYING.LESSER.txt" "%OUT%\%NAME%\LICENSE-MUNT.txt" >nul || exit /b 1
xcopy /e /i /q "%OUT%\source\docs\images" "%OUT%\%NAME%\docs\images" >nul || exit /b 1
xcopy /e /i /q "%OUT%\source\game" "%OUT%\%NAME%\game" >nul || exit /b 1
xcopy /e /i /q "%OUT%\source\mt32" "%OUT%\%NAME%\mt32" >nul || exit /b 1
xcopy /e /i /q "%OUT%\source\override" "%OUT%\%NAME%\override" >nul || exit /b 1
%SystemRoot%\System32\tar.exe -a -cf "%OUT%\%NAME%.zip" -C "%OUT%" "%NAME%" || exit /b 1
echo Done: build\release\%NAME%.zip
