@echo off
rem Copyright (c) 2026 Madoi Mihoshi
rem MIT License. See LICENSE for details.
setlocal enabledelayedexpansion
rem ----------------------------------------------------------------------
rem  dist\Release にある各 *.vst3 について、
rem  C:\Program Files\Common Files\VST3\<名前>.vst3 にジャンクションを作る。
rem  一度作れば、以後は Release ビルドするだけで DAW などから最新版が見える。
rem  管理者権限が必要なので、権限が無ければ昇格して自分を起動し直す。
rem  引数に debug を付けると dist\Debug を指す。 remove を付けるとリンクを消す。
rem ----------------------------------------------------------------------

net session >nul 2>&1
if errorlevel 1 (
  echo 管理者権限で起動し直します...
  if "%~1"=="" (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  ) else (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -ArgumentList '%~1' -Verb RunAs"
  )
  exit /b
)

set "CFG=Release"
if /i "%~1"=="debug" set "CFG=Debug"
set "SRCDIR=%~dp0..\dist\%CFG%"
set "DSTDIR=%CommonProgramFiles%\VST3"

if /i "%~1"=="remove" (
  for /d %%D in ("%~dp0..\dist\Release\*.vst3" "%~dp0..\dist\Debug\*.vst3") do (
    if exist "%DSTDIR%\%%~nxD" (
      echo 削除: "%DSTDIR%\%%~nxD"
      rmdir "%DSTDIR%\%%~nxD"
    )
  )
  echo 終わりました。
  pause
  exit /b
)

if not exist "%SRCDIR%" (
  echo "%SRCDIR%" がありません。先に %CFG% 構成でビルドしてください。
  pause
  exit /b 1
)
if not exist "%DSTDIR%" mkdir "%DSTDIR%"

set "N=0"
for /d %%D in ("%SRCDIR%\*.vst3") do (
  set /a N+=1
  if exist "%DSTDIR%\%%~nxD" (
    rmdir "%DSTDIR%\%%~nxD" 2>nul || rmdir /s /q "%DSTDIR%\%%~nxD"
  )
  mklink /J "%DSTDIR%\%%~nxD" "%%~fD"
)
if "!N!"=="0" echo "%SRCDIR%" に .vst3 がありません。先にビルドしてください。
pause
