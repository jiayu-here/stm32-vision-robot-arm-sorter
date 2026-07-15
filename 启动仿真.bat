@echo off
chcp 65001 >nul
cd /d "%~dp0"
if not exist "pc_app\.venv\Scripts\python.exe" (
  echo First run: installing the Python environment...
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup_env.ps1"
  if errorlevel 1 pause & exit /b 1
)
set "PYTHONPATH=%~dp0pc_app"
"%~dp0pc_app\.venv\Scripts\python.exe" -m arm_sorter --simulate
