@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0"
chcp 65001 >nul
set "hostip="
set "inputaddr="
set /p "inputaddr=请输入主机局域网 IPv4 地址，同机测试直接回车: "
for /f "delims=" %%I in ('powershell.exe -NoProfile -Command "$s=$env:inputaddr; if(-not $s){$s='127.0.0.1'}; if($s -match '^(127\.0\.0\.1|10\.\d{1,3}\.\d{1,3}\.\d{1,3}|192\.168\.\d{1,3}\.\d{1,3}|172\.(1[6-9]|2\d|3[01])\.\d{1,3}\.\d{1,3})$' -and ($s -as [ipaddress])){([ipaddress]$s).IPAddressToString}"') do set "hostip=%%I"
if not defined hostip (
 echo 地址无效。请使用主机的局域网 IPv4 地址。
 pause
 exit /b 1
)
start "" "wangyi.exe" -RaidLobbyUrl=%hostip%:7777 -windowed -ResX=1280 -ResY=720 -NoSplash
