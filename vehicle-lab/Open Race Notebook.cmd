@echo off
python -B "%~dp0scripts\notebook.py" %*
if errorlevel 1 pause
