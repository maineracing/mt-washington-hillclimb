@echo off
call "%~dp0platforms\windows\VehicleLab.cmd" hill
if errorlevel 1 (
  pause
  exit /b 1
)
