@echo off
chcp 936 >nul
cd /d "%~dp0ДњТы\ThreeTower\x64\Release"
start "" "ThreeTower.exe" --game --new
