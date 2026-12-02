@echo off
rem Double-click: build if needed, run every scenario, open the report. See docs\runner.md.
title Port tests: all scenarios
call "%~dp0runner.bat" %*
echo.
pause
