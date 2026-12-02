@echo off
rem Double-click: pick one or more scenarios by name, run them, open the report. See docs\runner.md.
title Port tests: chosen scenarios
setlocal
set "NAMES=%*"
if not "%NAMES%"=="" goto run
call "%~dp0runner.bat" list
echo.
set /p "NAMES=Type the scenario name(s) (the start of a name is enough), then Enter: "
if "%NAMES%"=="" goto done
:run
echo.
echo Add --watch after the names to see them at real speed, or --show to see the window at full speed.
call "%~dp0runner.bat" %NAMES%
:done
echo.
pause
