@echo off
setlocal
where uv >nul 2>nul
if errorlevel 1 (
	py "%~dp0build-package.py" %* -f --target win-clang
) else (
	uv run "%~dp0build-package.py" %* -f --target win-clang
)
set "rc=%errorlevel%"
timeout /t 5
exit /b %rc%
