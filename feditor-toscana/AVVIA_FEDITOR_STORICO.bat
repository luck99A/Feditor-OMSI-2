@echo off
powershell.exe -NoProfile -File "%~dp0AVVIA_FEDITOR_STORICO.ps1"
if errorlevel 1 pause
