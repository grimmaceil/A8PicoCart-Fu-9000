@echo off
rem Makes build\sndh2vgz.exe with Visual Studio 2022's C++ tools, wherever they are. Everything it needs is in this folder, and the .exe runs by itself (/MT).
rem NDEBUG: AtariAudio's asserts would stop at a spoiled tune.
setlocal
set VS=
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
for /f "delims=" %%i in ('vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set VS=%%i
if not defined VS echo Visual Studio 2022 with "Desktop development with C++" is not on this PC.& exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if not exist build md build
set A=atariaudio
cl /nologo /O2 /MT /EHsc /std:c++17 /w /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /I%A% /Izlib /Fobuild\ /Fe:build\sndh2vgz.exe sndh2vgz.cpp %A%\*.cpp %A%\external\*.cpp %A%\external\Musashi\*.cpp zlib\*.c
