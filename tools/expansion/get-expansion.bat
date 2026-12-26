@echo off
rem Makes expansion.pak (the new Pokemon) next to the game. Nothing is installed:
rem what it needs goes in a temporary folder, deleted at the end.
setlocal
set "GAME=%~dp0"
set "WORK=%TEMP%\phg-expansion"
set "PATH=%SystemRoot%\System32;%PATH%"
set "PYTHONUTF8=1"
set "PYTHONPATH=%WORK%\lib"
title Expansion pack
echo This downloads about 200 MB and takes a few minutes.
if exist "%WORK%" rmdir /s /q "%WORK%"
mkdir "%WORK%\python" || goto failed
echo Downloading Python...
curl.exe -L --fail --retry 3 -s -S -o "%WORK%\python.zip" https://www.nuget.org/api/v2/package/python/3.13.1 || goto failed
tar.exe -xf "%WORK%\python.zip" -C "%WORK%\python" || goto failed
echo Downloading the tools...
"%WORK%\python\tools\python.exe" -m pip install --quiet --disable-pip-version-check --no-cache-dir --only-binary :all: --target "%WORK%\lib" -r "%GAME%expansion\requirements.txt" || goto failed
"%WORK%\python\tools\python.exe" "%GAME%expansion\get_pack.py" "%GAME%expansion.pak" "%WORK%\work" || goto failed
rmdir /s /q "%WORK%"
echo Start the game: the new Pokemon are in.
if not defined CI pause
exit /b 0
:failed
echo.
echo It did not work. Check the internet connection and try again.
if exist "%WORK%" rmdir /s /q "%WORK%"
if not defined CI pause
exit /b 1
