@echo off
rem ==================================================================
rem  build.cmd - bouwt WiFi Monitor (wifimon.exe) met Qt 6.8.5 (RPM)
rem  Voor OS/2 CMD.EXE. Start vanuit de map gui\wifimon:
rem      build          gewone build
rem      build clean    alles opnieuw
rem  Resultaat komt in de map  dist
rem ==================================================================
setlocal

if exist CMakeLists.txt goto inmap
echo  FOUT: start build.cmd vanuit de map gui\wifimon
goto fout
:inmap

if "%UNIXROOT%"=="" set UNIXROOT=C:
set QTCMAKE=%UNIXROOT%/usr/lib/cmake/Qt6

echo.
echo  ****************************************************
echo  *   WiFi Monitor bouwen  -  Qt 6.8.5               *
echo  ****************************************************
echo.

rem --- controles ------------------------------------------------------
if exist %UNIXROOT%\usr\lib\cmake\Qt6\Qt6Config.cmake goto qtok
echo  FOUT: Qt 6.8.5 niet gevonden in %UNIXROOT%\usr\lib\cmake\Qt6
echo        Installeer qt6-base-devel en qt6-tools via ANPM/yum.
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
echo  [2/5] Oude build en dist verwijderen...
rm -rf build dist

rem --- configureren ----------------------------------------------------
:doconf
if not exist build\nul md build
cd build
echo  [3/5] cmake configureren...
cmake .. -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=%UNIXROOT%/usr -DQt6_DIR=%QTCMAKE% >cmake.log 2>&1
if errorlevel 1 goto cmakefout
grep -qi "qt6-683" CMakeCache.txt
if errorlevel 1 goto compile
echo  LET OP: CMake verwijst nog naar je eigen Qt 6.8.3!
echo          Doe "build clean" en haal 6.8.3 uit PATH.
cd ..
goto fout

rem --- compileren -----------------------------------------------------
:compile
echo  [4/5] Compileren...
if exist wifimon.exe del wifimon.exe
make 2>&1 | tee make.log
if not exist wifimon.exe goto makefout

rem --- vertaling + dist ----------------------------------------------
echo  [5/5] Vertaling maken en dist vullen...
set LREL=
if exist %UNIXROOT%\usr\lib\qt6\bin\lrelease.exe set LREL=%UNIXROOT%\usr\lib\qt6\bin\lrelease.exe
if "%LREL%"=="" if exist %UNIXROOT%\usr\bin\lrelease-qt6.exe set LREL=%UNIXROOT%\usr\bin\lrelease-qt6.exe
if "%LREL%"=="" if exist %UNIXROOT%\usr\bin\lrelease.exe set LREL=%UNIXROOT%\usr\bin\lrelease.exe
if "%LREL%"=="" goto nolrel
%LREL% -silent ..\wifimon_nl.ts -qm wifimon_nl.qm
goto dist
:nolrel
echo  Waarschuwing: lrelease niet gevonden, programma blijft Engels.

:dist
cd ..
if not exist dist\nul md dist
copy build\wifimon.exe dist >nul
if exist build\wifimon_nl.qm copy build\wifimon_nl.qm dist >nul
copy README.md dist >nul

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
echo  FOUT bij cmake. Laatste regels van build\cmake.log:
tail -20 cmake.log
cd ..
goto fout

:makefout
echo.
echo  FOUT bij compileren. Volledige uitvoer: build\make.log
echo  Stuur make.log naar Claude.
cd ..
goto fout

:fout
echo.
echo  Build MISLUKT.
:einde
endlocal
