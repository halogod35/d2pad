@echo off
rem install.cmd - install d2pad (controller support) into Diablo II LoD on
rem Windows, without Git Bash. Plain cmd.exe + certutil (built into Windows) for
rem the hash checks.
rem
rem   install.cmd [GAME_DIR]
rem
rem GAME_DIR = the Diablo II folder (with Game.exe). Default: found automatically -
rem the folder above this script's folder (unzip the d2pad folder INSIDE the game
rem folder; also one level higher, for an unzip tool that added a second folder),
rem else the current folder or the one above it. Identifies the game's patch by the
rem SHA256 of D2Win.dll (Game.exe without one), prints it, and installs the release
rem build: ijl11.dll next to this script (release package: one DLL for 1.13c, 1.13d,
rem and 1.14d), else bin\<patch>\ijl11.dll (1.2.0 development packages, one per patch),
rem else ..\build\release\ijl11.dll, else ..\build\<patch>\release\ijl11.dll (source
rem tree). An unknown patch, or one the DLL does not support, is refused before
rem anything is changed.
rem Run with the game closed. Same steps as install.sh:
rem   1. original ijl11.dll -> _orig\ijl11.dll (once, SHA256 checked)
rem   2. _orig\ijl11.dll -> ijl11o.dll      3. d2pad's ijl11.dll -> ijl11.dll
rem   4. d2pad.ini.default written; d2pad.ini only created if it does not exist
setlocal EnableExtensions EnableDelayedExpansion
rem the original ijl11.dll: 1.13c / 1.13d (unsigned) or 1.14d (same code, Blizzard-signed)
set "ORIG_SHA=5a0b1c4e5d91fd67a1ad23e5ce869899b79a7282cb6e5533dc5c074eb59306ec"
set "ORIG_SHA2=e9a77903b1aa13465b3d82a8e99d7fa726fec849735127c663d7f0f5a38bf3c1"
set "HERE=%~dp0"
if "%HERE:~-1%"=="\" set "HERE=%HERE:~0,-1%"

set "GAME=%~1"
set "HOW=given on the command line"
if not defined GAME for %%D in ("%HERE%\.." "%HERE%\..\.." "%CD%" "%CD%\.." "%HERE%") do if not defined GAME if exist "%%~D\Game.exe" for %%I in ("%%~D") do set "GAME=%%~fI"& set "HOW=found automatically"
if not defined GAME (
  echo install: ERROR: Game.exe not found.
  echo   Looked in the folder above "%HERE%", the one above that, "%CD%", and its parent.
  echo   Unzip the d2pad package INSIDE the Diablo II folder ^(next to Game.exe^) and run
  echo   install.cmd from the d2pad folder, or pass the game folder:
  echo       install.cmd "C:\path\to\Diablo II"
  exit /b 1
)
for %%I in ("%GAME%") do set "GAME=%%~fI"
if not exist "%GAME%\Game.exe" (echo install: ERROR: "%GAME%" has no Game.exe - not a Diablo II folder & exit /b 1)
if /i "%GAME%"=="%HERE%" goto :in_game_folder

echo install: game folder "%GAME%" ^(%HOW%^)

rem which game patch? (d2pad checks it again at start-up and stays off in any other)
set "PATCH="
set "PH="
set "PFILE=Game.exe"
if exist "%GAME%\D2Win.dll" set "PFILE=D2Win.dll"
call :sha "%GAME%\!PFILE!" PH
if "!PFILE!"=="D2Win.dll" (
  if /i "!PH!"=="a9afb52d5116f77534f3e83eeb71e6d2d980a6b1c59be5dd38d503c2334730fb" set "PATCH=1.13c"
  if /i "!PH!"=="7a08cd22d8f881dc55a9bc4c97d16b5d4ab4054ff4ca5acaa368a0d014210266" set "PATCH=1.13d"
)
if "!PFILE!"=="Game.exe" (
  if /i "!PH!"=="74fe9c092a521f7710392548c82f81544e531107db2358617e83818874db40a2" set "PATCH=1.13c"
  if /i "!PH!"=="6ca6f345c11f47eaf6dc629457ec2ea0020fa7fba4aa9bb2248f911b66870ddd" set "PATCH=1.13d"
  if /i "!PH!"=="631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf" set "PATCH=1.14d"
)
if not defined PATCH (
  echo install: ERROR: unknown Diablo II version in "%GAME%" - !PFILE! SHA256 !PH!
  echo   d2pad knows the original Blizzard files of 1.13c, 1.13d, and 1.14d. Nothing was changed.
  exit /b 1
)
echo install: game patch !PATCH! ^(!PFILE! SHA256 !PH!^)
set "PDIR=!PATCH:.=!"

rem the build: ijl11.dll here (package), bin\<patch>\ (older package), source tree
set "INI=%HERE%\d2pad.ini"
set "SRC="
if exist "%HERE%\ijl11.dll" set "SRC=%HERE%\ijl11.dll"
if not defined SRC if exist "%HERE%\bin\" set "SRC=%HERE%\bin\!PATCH!\ijl11.dll"
if not defined SRC set "INI=%HERE%\..\config\d2pad.ini"
if not defined SRC if exist "%HERE%\..\build\release\ijl11.dll" set "SRC=%HERE%\..\build\release\ijl11.dll"
if not defined SRC set "SRC=%HERE%\..\build\!PDIR!\release\ijl11.dll"
if not exist "!SRC!" (echo install: ERROR: no d2pad build for !PATCH! here ^("!SRC!"^). Nothing was changed. & exit /b 1)
findstr /m /c:"ijl11 proxy" "!SRC!" >nul 2>&1 || (echo install: ERROR: "!SRC!" is not d2pad & exit /b 1)
rem the patches the build supports: "d2pad <version> for 1.13c, 1.13d, 1.14d (" in it
rem ("for 1.13d (" in a one-patch build; builds without a list are 1.13c only)
set "DOK="
rem (no ^ in these patterns: delayed expansion would eat it)
findstr /m /r /c:"d2pad [0-9][0-9A-Za-z.+-]* for [0-9a-z., ]*!PATCH!" "!SRC!" >nul 2>&1 && set "DOK=1"
if not defined DOK if "!PATCH!"=="1.13c" (findstr /m /r /c:"d2pad [0-9][0-9A-Za-z.+-]* for [0-9]" "!SRC!" >nul 2>&1 || set "DOK=1")
if not defined DOK (echo install: ERROR: "!SRC!" does not support !PATCH!. Nothing was changed. & exit /b 1)
echo install: d2pad build "!SRC!" supports !PATCH!
if not exist "!INI!" (echo install: ERROR: "!INI!" missing & exit /b 1)
tasklist /fi "imagename eq Game.exe" 2>nul | findstr /b /i "Game.exe" >nul && (echo install: ERROR: Game.exe is running - close it first & exit /b 1)

pushd "%GAME%" || exit /b 1
if not exist _orig mkdir _orig
if exist _orig\ijl11.dll goto :have_backup
if not exist ijl11.dll (echo install: ERROR: ijl11.dll not found and no backup in _orig & goto :fail)
call :sha ijl11.dll H
if /i not "!H!"=="%ORIG_SHA%" if /i not "!H!"=="%ORIG_SHA2%" (echo install: ERROR: ijl11.dll SHA256 !H! is not the original 1.13c / 1.13d / 1.14d file - not touching it & goto :fail)
copy /y ijl11.dll _orig\ijl11.dll >nul || goto :fail
echo install: backed up the original ijl11.dll to _orig\
:have_backup
call :sha _orig\ijl11.dll OH
if /i not "!OH!"=="%ORIG_SHA%" if /i not "!OH!"=="%ORIG_SHA2%" (echo install: ERROR: _orig\ijl11.dll SHA256 mismatch - the backup is not the original & goto :fail)
if not exist ijl11.dll goto :copy
call :sha ijl11.dll H
if /i "!H!"=="%ORIG_SHA%" goto :copy
if /i "!H!"=="%ORIG_SHA2%" goto :copy
findstr /m /c:"ijl11 proxy" ijl11.dll >nul 2>&1 || (echo install: ERROR: ijl11.dll is neither the original nor d2pad - not overwriting & goto :fail)
:copy
copy /y _orig\ijl11.dll ijl11o.dll >nul || goto :fail
call :sha ijl11o.dll H
if /i not "!H!"=="!OH!" (echo install: ERROR: ijl11o.dll hash mismatch after copy & goto :fail)
copy /y "%SRC%" ijl11.dll >nul || goto :fail
fc /b "%SRC%" ijl11.dll >nul || (echo install: ERROR: proxy copy verify failed & goto :fail)
copy /y "%INI%" d2pad.ini.default >nul || goto :fail
if exist d2pad.ini (echo install: kept your d2pad.ini ^(the shipped defaults are in d2pad.ini.default^)) else (copy /y "%INI%" d2pad.ini >nul & echo install: created d2pad.ini ^(default settings^))
call :sha ijl11.dll H
echo install: OK ^(release build for !PATCH!^) in "%GAME%"
echo   ijl11.dll  = d2pad    !H!
echo   ijl11o.dll = original !OH!
popd
exit /b 0
:fail
popd
exit /b 1

rem install.cmd sits in the game folder itself (copied out of the package)
:in_game_folder
set "PKG="
for /d %%P in ("%GAME%\d2pad*") do if not defined PKG if exist "%%~fP\install.cmd" if exist "%%~fP\ijl11.dll" set "PKG=%%~fP"
for /d %%P in ("%GAME%\d2pad*") do if not defined PKG if exist "%%~fP\install.cmd" if exist "%%~fP\bin\" set "PKG=%%~fP"
echo install: ERROR: install.cmd was started from the game folder itself ("%GAME%").
echo   Run it from the d2pad folder instead: the package has its own ijl11.dll, which
echo   must never be copied loose into the game folder ^(it would replace the game's
echo   original ijl11.dll^).
if defined PKG echo   The d2pad folder is "%PKG%" - run:   "%PKG%\install.cmd"
if not defined PKG echo   Unzip the package inside the game folder ^(it makes a d2pad-version folder^) and run install.cmd from there.
echo   Then delete the install.cmd / uninstall.cmd copies from the game folder.
if not exist "%GAME%\_orig\ijl11.dll" findstr /m /c:"ijl11 proxy" "%GAME%\ijl11.dll" >nul 2>&1 && echo   WARNING: the game folder's ijl11.dll is d2pad and _orig\ has no backup: the original was overwritten. Restore it from your game install first.
exit /b 1

rem :sha file var - SHA256 of file (lower case, no spaces) via certutil
:sha
set "%2="
for /f "skip=1 delims=" %%h in ('certutil -hashfile "%~1" SHA256 2^>nul') do if not defined %2 set "%2=%%h"
if not defined %2 (echo install: ERROR: certutil could not hash %~1 & set "%2=none")
set "%2=!%2: =!"
exit /b 0
