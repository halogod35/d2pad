@echo off
rem uninstall.cmd - remove d2pad on Windows without Git Bash: restore the original
rem ijl11.dll from _orig\, delete ijl11o.dll and d2pad.ini.default. Keeps your
rem d2pad.ini, the logs, and _orig\. Run with the game closed.
rem
rem   uninstall.cmd [GAME_DIR]      (GAME_DIR found as in install.cmd; it also works
rem                                  when started from the game folder itself)
setlocal EnableExtensions EnableDelayedExpansion
rem the original ijl11.dll: 1.13c / 1.13d (unsigned) or 1.14d (same code, Blizzard-signed)
set "ORIG_SHA=5a0b1c4e5d91fd67a1ad23e5ce869899b79a7282cb6e5533dc5c074eb59306ec"
set "ORIG_SHA2=e9a77903b1aa13465b3d82a8e99d7fa726fec849735127c663d7f0f5a38bf3c1"
set "HERE=%~dp0"
if "%HERE:~-1%"=="\" set "HERE=%HERE:~0,-1%"

set "GAME=%~1"
if not defined GAME for %%D in ("%HERE%\.." "%HERE%\..\.." "%CD%" "%CD%\.." "%HERE%") do if not defined GAME if exist "%%~D\Game.exe" for %%I in ("%%~D") do set "GAME=%%~fI"
if not defined GAME (
  echo uninstall: ERROR: Game.exe not found.
  echo   Run uninstall.cmd from the d2pad folder inside the game folder, or pass the
  echo   game folder:   uninstall.cmd "C:\path\to\Diablo II"
  exit /b 1
)
for %%I in ("%GAME%") do set "GAME=%%~fI"
if not exist "%GAME%\Game.exe" (echo uninstall: ERROR: "%GAME%" has no Game.exe - not a Diablo II folder & exit /b 1)
echo uninstall: game folder "%GAME%"

tasklist /fi "imagename eq Game.exe" 2>nul | findstr /b /i "Game.exe" >nul && (echo uninstall: ERROR: Game.exe is running - close it first & exit /b 1)

pushd "%GAME%" || exit /b 1
if not exist _orig\ijl11.dll (echo uninstall: ERROR: _orig\ijl11.dll missing - nothing to restore from & goto :fail)
call :sha _orig\ijl11.dll OH
if /i not "!OH!"=="%ORIG_SHA%" if /i not "!OH!"=="%ORIG_SHA2%" (echo uninstall: ERROR: _orig\ijl11.dll SHA256 mismatch - refusing to restore & goto :fail)
copy /y _orig\ijl11.dll ijl11.dll >nul || goto :fail
call :sha ijl11.dll H
if /i not "!H!"=="!OH!" (echo uninstall: ERROR: restored ijl11.dll SHA256 mismatch & goto :fail)
if exist ijl11o.dll del /f ijl11o.dll
if exist d2pad.ini.default del /f d2pad.ini.default
echo uninstall: OK - ijl11.dll restored (!OH!), ijl11o.dll and d2pad.ini.default removed
if exist d2pad.ini echo   kept: d2pad.ini (your settings)
popd
exit /b 0
:fail
popd
exit /b 1

:sha
set "%2="
for /f "skip=1 delims=" %%h in ('certutil -hashfile "%~1" SHA256 2^>nul') do if not defined %2 set "%2=%%h"
if not defined %2 (echo uninstall: ERROR: certutil could not hash %~1 & set "%2=none")
set "%2=!%2: =!"
exit /b 0
