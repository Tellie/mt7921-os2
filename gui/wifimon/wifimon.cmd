@echo off
rem wifimon.cmd - starts WiFi Monitor with Qt 6.8.5 (H:\usr\qt6-6.8.x)
rem Put this next to wifimon.exe. Parameters are passed on, e.g.:  wifimon -mini
setlocal
set QTROOT=H:\usr\qt6-6.8.x
set BEGINLIBPATH=%QTROOT%\bin;%QTROOT%\lib;%BEGINLIBPATH%
set QT_PLUGIN_PATH=%QTROOT%\plugins
set LANG=nl_NL
wifimon.exe %1 %2 %3
endlocal
