@echo off
rem Double-click: play the game in the window and keep what you do with controller 1 as a new scenario.
rem See docs\runner.md, "Recording your own input".
title Port tests: record a scenario
setlocal
call "%~dp0runner.bat" list
echo.
set /p "NAME=A name for the new scenario (letters, digits, - and _; e.g. 06_my_walk): "
if "%NAME%"=="" goto done
set /p "FROM=Start where one of the scenarios above ends? Its name, or just Enter to start from the boot: "
echo.
echo In the window: play with the keyboard or a game controller; F12 marks a checkpoint; Esc or closing the window ends.
if "%FROM%"=="" (
  call "%~dp0runner.bat" record "%NAME%"
) else (
  call "%~dp0runner.bat" record "%NAME%" --from "%FROM%"
)
:done
echo.
pause
