@echo off
setlocal DisableDelayedExpansion
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Explicit launch only. No system Python, activation or automatic installs.
set "base=%~dp0"
if "%base:~0,2%"=="\\" goto missing
set "env=%base%.venv"
if not exist "%env%\pyvenv.cfg" set "env=%base%..\.venv"
if not exist "%env%\pyvenv.cfg" goto missing
if not exist "%env%\Scripts\python.exe" goto missing
"%env%\Scripts\python.exe" -E -s -X utf8 "%base%lab.py"
if not errorlevel 1 exit /b 0
echo BAWK could not start. Check the local Python environment and Tk.
goto failed
:missing
echo No local .venv found inside BAWK or its parent. See BAWK\README.md.
:failed
pause
exit /b 1
