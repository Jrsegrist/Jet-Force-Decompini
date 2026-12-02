@echo off
rem The port's offline test runner, through WSL (Ubuntu): run.sh -> runner.py, with these arguments.
rem run_all.bat, run_one.bat and bless.bat call this. See docs\runner.md.
setlocal
set "HERE=%~dp0"
set "LX=%HERE%"
set "LX=%LX:\\wsl.localhost\Ubuntu=%"
set "LX=%LX:\\wsl$\Ubuntu=%"
set "OUT=%USERPROFILE%\JFGPortBuild\runner"
if "%LX%"=="%HERE%" (
  rem Not started from the WSL drive (a copy on the desktop, say): use the main checkout, ~/jetforcegemini.
  wsl -d Ubuntu --cd ~ -- bash jetforcegemini/port/runner/run.sh --out "%OUT%" %*
) else (
  wsl -d Ubuntu -- bash "%LX:\=/%run.sh" --out "%OUT%" %*
)
exit /b %ERRORLEVEL%
