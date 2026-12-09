@echo off
rem ==================================================================
rem  build.cmd - bouwt WiFi Monitor (wifimon.exe) met Qt 6.8.5 (H:\usr\qt6-6.8.x)
rem  Voor OS/2 CMD.EXE. Start vanuit de map gui\wifimon:
rem      build          gewone build
rem      build clean    alles opnieuw
rem  Resultaat komt in de map  dist  (logs: cmake.log, make.log)
rem ==================================================================
setlocal

if exist CMakeLists.txt goto inmap
echo  FOUT: start build.cmd vanuit de map gui\wifimon
goto fout
:inmap

rem --- Qt-map: pas zo nodig aan, of zet vooraf SET QTROOT=... ----------
if "%QTROOT%"=="" set QTROOT=H:\usr\qt6-6.8.x
set QTCMAKE=%QTROOT%\lib\cmake\Qt6

echo.
echo  ****************************************************
echo  *   WiFi Monitor bouwen  -  Qt 6.8.5               *
echo  ****************************************************
echo.

rem --- controles ------------------------------------------------------
if exist %QTCMAKE%\Qt6Config.cmake goto qtok
echo  FOUT: Qt 6.8.5 niet gevonden in %QTCMAKE%
echo        Zet de juiste map met:  SET QTROOT=x:\pad\naar\qt6
goto fout
:qtok
echo  [1/5] Qt6 gevonden: %QTCMAKE%

cmake --version >nul 2>&1
if not errorlevel 1 goto cmakeok
echo  FOUT: cmake niet gevonden.
goto fout
:cmakeok

rem --- schoonmaken -----------------------------------------------------
if "%1"=="clean" goto doclean
if "%1"=="CLEAN" goto doclean
echo  [2/5] Bestaande build hergebruiken ("build clean" = schoon)
goto doconf
:doclean
echo  [2/5] Oude build verwijderen (dist blijft: daar staan wifimon.conf en je profielen)
rm -rf build cmake.log make.log

rem --- configureren ----------------------------------------------------
:doconf
echo  [3/5] cmake configureren...
cmake -S . -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=%QTROOT% -DQt6_DIR=%QTCMAKE% >cmake.log 2>&1
if errorlevel 1 goto cmakefout
grep -qi "qt6-683" build/CMakeCache.txt
if errorlevel 1 goto compile
echo  LET OP: CMake verwijst nog naar je eigen Qt 6.8.3!
echo          Doe "build clean" en haal 6.8.3 uit PATH.
goto fout

rem --- compileren -----------------------------------------------------
:compile
echo  [4/5] Compileren...
if exist build\wifimon.exe del build\wifimon.exe
make -C build 2>&1 | tee make.log
if not exist build\wifimon.exe goto makefout

rem --- vertaling + dist ----------------------------------------------
echo  [5/5] Vertaling maken en dist vullen...
md dist >nul 2>&1
set LREL=
if exist %QTROOT%\bin\lrelease.exe set LREL=%QTROOT%\bin\lrelease.exe
if "%LREL%"=="" if exist %QTROOT%\libexec\lrelease.exe set LREL=%QTROOT%\libexec\lrelease.exe
if "%LREL%"=="" goto nolrel
%LREL% -silent wifimon_nl.ts -qm dist\wifimon_nl.qm
goto dist
:nolrel
echo  Waarschuwing: lrelease niet gevonden, programma blijft Engels.

:dist
copy build\wifimon.exe dist >nul
copy README.md dist >nul
copy wifimon.cmd dist >nul
copy wifimon.ico dist >nul
if not exist dist\wifimon.exe goto distfout

echo.
echo  ****************************************************
echo  *   KLAAR!                                         *
echo  ****************************************************
echo   Programma : dist\wifimon.exe
if exist dist\wifimon_nl.qm echo   Vertaling : dist\wifimon_nl.qm
echo.
echo   Starten   : dist\wifimon
echo.
goto einde

:cmakefout
echo.
echo  FOUT bij cmake. Laatste regels van cmake.log:
tail -20 cmake.log
goto fout

:makefout
echo.
echo  FOUT bij compileren. Volledige uitvoer: make.log
echo  Stuur make.log naar Claude.
goto fout

:distfout
echo.
echo  FOUT: kon dist niet vullen. Staat er een BESTAND dist? Doe: del dist
goto fout

:fout
echo.
echo  Build MISLUKT.
:einde
endlocal
