@echo off
rem Jet Force Gemini (native Windows port): play with the settings in jfg.ini (docs/play.md).
cd /d "%~dp0"
jfg_stage2.exe --play %*
if errorlevel 1 pause
