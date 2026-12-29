@echo off
rem Starts the C version. God mode is chosen in the launcher (Extras) or the F10 menu.
if not exist "%~dp0build\native\openretal.exe" call "%~dp0native\build.cmd"
start "" "%~dp0build\native\openretal.exe" --root "%~dp0." %*
