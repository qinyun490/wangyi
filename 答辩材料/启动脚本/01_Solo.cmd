@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0"
chcp 65001 >nul
start "" "wangyi.exe" -SoloRaid -windowed -ResX=1280 -ResY=720 -NoSplash
