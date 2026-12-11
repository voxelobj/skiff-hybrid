@echo off
rem SPDX-License-Identifier: GPL-3.0-only
cd /d "%~dp0"
if exist ".tools\venv\Scripts\python.exe" (
  ".tools\venv\Scripts\python.exe" tools\serve_browser.py
) else (
  py -3 tools\serve_browser.py
)
if errorlevel 1 pause
