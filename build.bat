@echo off
setlocal

rem ---------------------------------------------------------------------------
rem YRpp / Syringe headers.
rem Default: ../_tmp/gh/Phobos-YRpp relative to this script.
rem Override with:  set YRPP_DIR=<path>  before running.
rem ---------------------------------------------------------------------------
if not defined YRPP_DIR set "YRPP_DIR=%~dp0..\_tmp\gh\Phobos-YRpp"
if not exist "%YRPP_DIR%\Syringe.h" (
    echo [ERROR] Syringe.h / YRpp headers not found in "%YRPP_DIR%".
    echo         Set YRPP_DIR to the folder that contains Syringe.h.
    exit /b 1
)

rem ---------------------------------------------------------------------------
rem Locate Visual Studio via vswhere (any 2017+ installation with C++ tools).
rem ---------------------------------------------------------------------------
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo [ERROR] vswhere.exe not found. Install Visual Studio C++ Build Tools.
    exit /b 1
)

set "VCVARS="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if defined VSINSTALL if exist "%VSINSTALL%\VC\Auxiliary\Build\vcvars32.bat" set "VCVARS=%VSINSTALL%\VC\Auxiliary\Build\vcvars32.bat"

if not defined VCVARS (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSINSTALL=%%i"
    if defined VSINSTALL if exist "%VSINSTALL%\VC\Auxiliary\Build\vcvars32.bat" set "VCVARS=%VSINSTALL%\VC\Auxiliary\Build\vcvars32.bat"
)

if not defined VCVARS (
    echo [ERROR] vcvars32.bat not found. Install Visual Studio C++ Build Tools.
    exit /b 1
)

call "%VCVARS%" >nul 2>nul
if errorlevel 1 (
    echo [ERROR] vcvars32.bat failed to initialize.
    exit /b 1
)

cd /d "%~dp0"
cl /nologo /LD /O2 /EHsc /std:c++20 /GS- /MT /utf-8 /MAP ^
  /DSYR_VER=2 /DHAS_EXCEPTIONS=0 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS ^
  /D_WIN32_WINNT=0x0601 /DNTDDI_VERSION=0x06010000 ^
  /I "%YRPP_DIR%" ^
  TemporalExt.cpp ^
  /link /OUT:TemporalExt.dll /INCREMENTAL:NO /MAP:TemporalExt.map
if errorlevel 1 (
    echo [ERROR] build failed.
    exit /b 1
)
echo [OK] TemporalExt.dll built.
