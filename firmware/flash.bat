@echo off
rem Double-click: flashes the .uf2 beside this file to the cart on USB, no BOOTSEL button. Or drag another .uf2 onto it.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0flash.ps1" %1
pause
