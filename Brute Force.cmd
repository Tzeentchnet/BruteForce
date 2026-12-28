@echo off
setlocal
cd /d "%~dp0"
call :find_python
if not "%~1"=="" goto headless
if not defined PYTHON goto missing_python
rem Start pythonw.exe from beside the Python found, so that no console stays
rem open. Without one, run the launcher in this console.
%PYTHON% -c "import os, subprocess, sys; subprocess.Popen([os.path.join(os.path.dirname(sys.executable), 'pythonw.exe'), sys.argv[1]])" "%~dp0tools\launcher.py" 2>nul
if not errorlevel 1 goto :eof
%PYTHON% "%~dp0tools\launcher.py"
if errorlevel 1 pause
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
%PYTHON% "%~dp0tools\launcher.py" %*
exit /b %errorlevel%

:report_missing
set "FOUND="
if defined OLD_PYTHON set "FOUND= (found only %OLD_PYTHON%)"
echo Missing: Python 3.10 or later%FOUND%. Install it from https://www.python.org/downloads/ , then close and reopen the program you started this from and try again.
goto :eof

:find_python
rem Use the first Python 3.10+ that runs: python.exe on PATH, then the py
rem launcher, which the python.org installer adds even when it leaves PATH
rem alone. Running each one rejects the Microsoft Store alias, which is on
rem PATH but is not Python.
rem PYTHON is the command, not the interpreter's path: Python and cmd can use
rem different code pages, which garbles a path with accented letters.
set "PYTHON="
set "OLD_PYTHON="
for %%C in ("python.exe" "py.exe -3") do if not defined PYTHON call :try_python %%~C
goto :eof

:try_python
for /f "usebackq tokens=1,2" %%A in (`%* -c "import sys; print(('ok ' if sys.version_info >= (3, 10) else 'old ') + sys.version.split()[0])" 2^>nul`) do (
    if "%%A"=="ok" set "PYTHON=%*"
    if "%%A"=="old" if not defined OLD_PYTHON set "OLD_PYTHON=%%B"
)
goto :eof
