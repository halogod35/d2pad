@echo off
rem install.cmd - install d2pad (controller support) into Diablo II LoD 1.13c on
rem Windows, without Git Bash. Plain cmd.exe + certutil (built into Windows) for
rem the hash checks.
rem
rem   install.cmd [GAME_DIR]
rem
rem GAME_DIR = the Diablo II folder (with Game.exe). Default: the parent of this
rem script's folder (unpack the d2pad folder INSIDE the game folder), else the
rem current folder. Installs the release build: ijl11.dll next to this script
rem (release package), else ..\build\release\ijl11.dll (source tree).
rem Run with the game closed. Same steps as install.sh:
rem   1. original ijl11.dll -> _orig\ijl11.dll (once, SHA256 checked)
rem   2. _orig\ijl11.dll -> ijl11o.dll      3. d2pad's ijl11.dll -> ijl11.dll
rem   4. d2pad.ini.default written; d2pad.ini only created if it does not exist
setlocal EnableExtensions EnableDelayedExpansion
set "ORIG_SHA=5a0b1c4e5d91fd67a1ad23e5ce869899b79a7282cb6e5533dc5c074eb59306ec"
set "HERE=%~dp0"
if "%HERE:~-1%"=="\" set "HERE=%HERE:~0,-1%"

set "GAME=%~1"
if not defined GAME if exist "%HERE%\..\Game.exe" for %%I in ("%HERE%\..") do set "GAME=%%~fI"
if not defined GAME if exist "%CD%\Game.exe" set "GAME=%CD%"
if not defined GAME (echo install: ERROR: Game.exe not found - run: install.cmd "C:\path\to\Diablo II" & exit /b 1)
for %%I in ("%GAME%") do set "GAME=%%~fI"
if not exist "%GAME%\Game.exe" (echo install: ERROR: "%GAME%" has no Game.exe & exit /b 1)
if /i "%GAME%"=="%HERE%" (echo install: ERROR: keep the d2pad files in their own folder, not in the game folder itself & exit /b 1)

set "SRC=%HERE%\ijl11.dll"
set "INI=%HERE%\d2pad.ini"
if not exist "%SRC%" (
  set "SRC=%HERE%\..\build\release\ijl11.dll"
  set "INI=%HERE%\..\config\d2pad.ini"
)
if not exist "%SRC%" (echo install: ERROR: d2pad's ijl11.dll not found next to this script or in ..\build\release & exit /b 1)
findstr /m /c:"ijl11 proxy" "%SRC%" >nul 2>&1 || (echo install: ERROR: "%SRC%" is not d2pad & exit /b 1)
if not exist "%INI%" (echo install: ERROR: "%INI%" missing & exit /b 1)

tasklist /fi "imagename eq Game.exe" 2>nul | findstr /b /i "Game.exe" >nul && (echo install: ERROR: Game.exe is running - close it first & exit /b 1)

pushd "%GAME%" || exit /b 1
if not exist _orig mkdir _orig
if exist _orig\ijl11.dll goto :have_backup
if not exist ijl11.dll (echo install: ERROR: ijl11.dll not found and no backup in _orig & goto :fail)
call :sha ijl11.dll H
if /i not "!H!"=="%ORIG_SHA%" (echo install: ERROR: ijl11.dll SHA256 !H! is not the original 1.13c file - not touching it & goto :fail)
copy /y ijl11.dll _orig\ijl11.dll >nul || goto :fail
echo install: backed up the original ijl11.dll to _orig\
:have_backup
call :sha _orig\ijl11.dll H
if /i not "!H!"=="%ORIG_SHA%" (echo install: ERROR: _orig\ijl11.dll SHA256 mismatch - the backup is not the original & goto :fail)
if not exist ijl11.dll goto :copy
call :sha ijl11.dll H
if /i "!H!"=="%ORIG_SHA%" goto :copy
findstr /m /c:"ijl11 proxy" ijl11.dll >nul 2>&1 || (echo install: ERROR: ijl11.dll is neither the original nor d2pad - not overwriting & goto :fail)
:copy
copy /y _orig\ijl11.dll ijl11o.dll >nul || goto :fail
call :sha ijl11o.dll H
if /i not "!H!"=="%ORIG_SHA%" (echo install: ERROR: ijl11o.dll hash mismatch after copy & goto :fail)
copy /y "%SRC%" ijl11.dll >nul || goto :fail
fc /b "%SRC%" ijl11.dll >nul || (echo install: ERROR: proxy copy verify failed & goto :fail)
copy /y "%INI%" d2pad.ini.default >nul || goto :fail
if exist d2pad.ini (echo install: kept your d2pad.ini ^(the shipped defaults are in d2pad.ini.default^)) else (copy /y "%INI%" d2pad.ini >nul & echo install: created d2pad.ini ^(default settings^))
call :sha ijl11.dll H
echo install: OK in "%GAME%"
echo   ijl11.dll  = d2pad    !H!
echo   ijl11o.dll = original %ORIG_SHA%
popd
exit /b 0
:fail
popd
exit /b 1

rem :sha file var - SHA256 of file (lower case, no spaces) via certutil
:sha
set "%2="
for /f "skip=1 delims=" %%h in ('certutil -hashfile "%~1" SHA256 2^>nul') do if not defined %2 set "%2=%%h"
if not defined %2 (echo install: ERROR: certutil could not hash %~1 & set "%2=none")
set "%2=!%2: =!"
exit /b 0
