@echo off
rem Double-click: keep the pictures of the last run as the references ("this is what it should look like").
rem Look at the report first: only bless pictures that are right. See docs\runner.md.
title Port tests: bless the last run's pictures
setlocal
set "NAMES=%*"
if not "%NAMES%"=="" goto bless
echo This keeps the checkpoint pictures of the LAST run as the references that later runs are compared with.
echo Only do this after checking in the report that the pictures look right.
echo.
call "%~dp0runner.bat" list
echo.
set /p "NAMES=Type the scenario name(s) to bless, or ALL for every scenario, then Enter (empty: cancel): "
if "%NAMES%"=="" goto done
if /i "%NAMES%"=="ALL" set "NAMES="
:bless
call "%~dp0runner.bat" bless %NAMES%
:done
echo.
pause
