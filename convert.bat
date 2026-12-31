@echo off
cd /d "%~dp0"
where py >nul 2>nul && (py -3 converter\server.py %* & goto end)
where python >nul 2>nul && (python converter\server.py %* & goto end)
echo Python 3 is missing: https://www.python.org/downloads/
:end
pause
