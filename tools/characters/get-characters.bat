@echo off
rem Puts the pictures of Red, Lucas and Dawn in the folder "characters" next to
rem the game (less than 100 KB). Nothing is installed.
setlocal
cd /d "%~dp0" || goto failed
set "PATH=%SystemRoot%\System32;%PATH%"
set "PLATINUM=https://raw.githubusercontent.com/pret/pokeplatinum/53a3daa83a339dfc24df91c96593765b8e658c1a/res/graphics/field_sprites/player/player_"
set "REDS=https://raw.githubusercontent.com/Slawter666/pokeemerald/7f82213934f9a831a5517766e89612e26c45cd97/graphics"
title Characters
if exist characters.tmp rmdir /s /q characters.tmp
mkdir characters.tmp\lucas characters.tmp\dawn characters.tmp\red || goto failed
echo Downloading Lucas...
call :sinnoh lucas m || goto failed
echo Downloading Dawn...
call :sinnoh dawn f || goto failed
echo Downloading Red...
for %%P in (walk:walking run:running bike:bike surf:surfing ball:field_move water:watering fish:fishing) do for /f "tokens=1,2 delims=:" %%A in ("%%P") do (
    call :get red\%%A "%REDS%/event_objects/pics/people/red/%%B" || goto failed
)
call :get red\back "%REDS%/trainers/back_pics/red_back_pic" || goto failed
(
echo Lucas and Dawn: Pokemon Platinum, from https://github.com/pret/pokeplatinum
echo Red: Pokemon HeartGold; running, cycling, fishing and the like by tebited15,
echo from https://github.com/Slawter666/pokeemerald ^(branch costume^)
echo Red's back in battle: Pokemon FireRed, from the same place
echo For playing, not for selling.
) > characters.tmp\credits.txt
if exist characters rmdir /s /q characters
move characters.tmp characters >nul || goto failed
echo Done. Start the game: they are in the Player tab.
if not defined CI pause
exit /b 0

:sinnoh
call :get %1\walk "%PLATINUM%%2" || exit /b 1
for %%P in (bike:bike surf:surf ball:holding_pokeball water:sprayduck fish:fishing phone:poketch save:save heal:pokecenter_heal) do for /f "tokens=1,2 delims=:" %%A in ("%%P") do (
    call :get %1\%%A "%PLATINUM%%2_%%B" || exit /b 1
)
exit /b 0

:get
curl.exe -L --fail --retry 3 -s -S -o "characters.tmp\%~1.png" "%~2.png"
exit /b %ERRORLEVEL%

:failed
echo.
echo It did not work. Check the internet connection and try again.
if exist characters.tmp rmdir /s /q characters.tmp
if not defined CI pause
exit /b 1
