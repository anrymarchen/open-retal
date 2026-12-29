@echo off
rem Play the original with sound (AdLib music).
cd /d "%~dp0"
start "" "dosbox\dosbox-staging-v0.83.1\dosbox.exe" --noprimaryconf --nolocalconf --conf original-play.conf --noconsole
