@echo off
rem wifimon.cmd - starts WiFi Monitor with Qt 6.8.5 (H:\usr\qt6-6.8.x).
rem Plain CMD.EXE. Goes to the program directory first, so it also works from STARTUP.CMD.
rem Change WMDIR if WiFi Monitor lives somewhere else. Parameters are passed on, e.g.:  wifimon -mini
setlocal
set WMDIR=E:\mt7921-os2\gui\wifimon\dist
set QTROOT=H:\usr\qt6-6.8.x
E:
cd %WMDIR%
echo wifimon.cmd started: %1 %2 %3 >> %WMDIR%\wifimon.log
set BEGINLIBPATH=%QTROOT%\bin;%QTROOT%\lib
set QT_PLUGIN_PATH=%QTROOT%\plugins
set LANG=nl_NL
%WMDIR%\wifimon.exe %1 %2 %3
echo wifimon.exe ended >> %WMDIR%\wifimon.log
endlocal
