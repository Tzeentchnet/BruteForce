@echo off
setlocal
cd /d "%~dp0"
call :find_python
if not "%~1"=="" goto headless
if not defined PYTHON goto missing_python
if defined PYTHONW goto windowed
"%PYTHON%" "%~dp0tools\launcher.py"
if errorlevel 1 pause
goto :eof

:windowed
start "" "%PYTHONW%" "%~dp0tools\launcher.py"
goto :eof

:missing_python
call :report_missing
pause
exit /b 9009

:headless
rem Arguments such as --prepare or --play: run without the launcher window
rem and return its exit code, for other launchers.
if not defined PYTHON (
    call :report_missing
    exit /b 9009
)
"%PYTHON%" "%~dp0tools\launcher.py" %*
exit /b %errorlevel%

:report_missing
echo Missing: Python 3.10 or later. Install it from https://www.python.org/downloads/ , then close and reopen the program you started this from and try again.
goto :eof

:find_python
rem Use the first Python 3.10+ that runs: python.exe on PATH, then the py
rem launcher, which the python.org installer adds even when it leaves PATH
rem alone. Running each one rejects the Microsoft Store alias, which is on
rem PATH but is not Python.
set "PYTHON="
set "PYTHONW="
for %%C in ("python.exe" "py.exe -3") do (
    if not defined PYTHON (
        for /f "usebackq delims=" %%P in (`%%~C -c "import sys; print(sys.executable if sys.version_info >= (3, 10) else '')" 2^>nul`) do (
            if exist "%%P" set "PYTHON=%%P"
        )
    )
)
if not defined PYTHON goto :eof
for %%P in ("%PYTHON%") do if exist "%%~dpPpythonw.exe" set "PYTHONW=%%~dpPpythonw.exe"
goto :eof
