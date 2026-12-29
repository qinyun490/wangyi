@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0"
chcp 65001 >nul
echo 只在一台电脑上开服，以下是本机可选地址。
powershell.exe -NoProfile -Command "[Net.Dns]::GetHostAddresses([Net.Dns]::GetHostName()) | Where-Object AddressFamily -eq InterNetwork | ForEach-Object IPAddressToString"
set "hostip="
set "inputaddr="
set /p "inputaddr=请输入主机局域网 IPv4 地址，同机测试直接回车: "
for /f "delims=" %%I in ('powershell.exe -NoProfile -Command "$s=$env:inputaddr; if(-not $s){$s='127.0.0.1'}; if($s -match '^(127\.0\.0\.1|10\.\d{1,3}\.\d{1,3}\.\d{1,3}|192\.168\.\d{1,3}\.\d{1,3}|172\.(1[6-9]|2\d|3[01])\.\d{1,3}\.\d{1,3})$' -and ($s -as [ipaddress])){([ipaddress]$s).IPAddressToString}"') do set "hostip=%%I"
if not defined hostip (
 echo 地址无效。请使用主机的局域网 IPv4 地址。
 pause
 exit /b 1
)
echo 双人大厅 %hostip%:7777。请保留服务器窗口，结束后在日志窗口输入 quit。
"wangyi\Binaries\Win64\wangyi.exe" "/Game/地图/营地/L_营地?listen" -RaidHost -port=7777 -MULTIHOME=%hostip% -ini:Engine:[HTTPServer.Listeners]:DefaultBindAddress=%hostip% -nullrhi -nosound -log -NoSplash -RaidPlayerCount=2 -RaidPublicHost=%hostip% -RaidServerExe="%~dp0wangyi\Binaries\Win64\wangyi.exe"
if errorlevel 1 pause
