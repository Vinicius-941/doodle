@echo off
setlocal
if exist "%~dp0DoodleStudio.ps1" (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0DoodleStudio.ps1" %*
) else (
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\DoodleStudio.ps1" %*
)
