@echo off
rem Copyright (c) 2026 Madoi Mihoshi
rem MIT License. See LICENSE for details.
rem Builds Release|x64 and creates the installer in build\installer.
rem   make-installer.cmd                  version from installer\*.iss
rem   make-installer.cmd -Version 0.2.0   other version
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0make-installer.ps1" %*
if errorlevel 1 echo FAILED
pause
