@echo off
rem Double-click to play: go into SourceCode (assets use relative paths), then start game.exe
cd /d "%~dp0SourceCode"
start "" "game.exe"
