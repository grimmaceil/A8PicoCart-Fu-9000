@echo off
rem Double-click wrapper: drag a video clip onto this file to make an .A8V next to it.
rem Options (start/end seconds, preview) are in convert.ps1: run it from PowerShell.
if "%~1"=="" (
  echo Drag a video clip onto convert.bat, or run:  convert.bat CLIP.mp4
  pause
  exit /b 1
)
rem into the clip's folder (the file goes next to it), so the clip is its name there
cd /d "%~dp1"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0convert.ps1" "%~nx1" %2 %3 %4 %5 %6 %7 %8 %9
pause
