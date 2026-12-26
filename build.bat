@echo off
setlocal

rem ---------------------------------------------------------------------------
rem TemporalExt build script (one click: build.bat)
rem
rem Requirements:
rem   - YRpp headers (Syringe.h + Helpers/Macro.h). By default the script looks
rem     for ..\_tmp\gh\Phobos-YRpp relative to this script. Override with:
rem         set YRPP_DIR=<path to the folder that contains Syringe.h>
rem   - Visual Studio 2017+ C++ build tools (x86 host/target via vcvars32.bat),
rem     located through vswhere.exe. No machine-specific absolute path is stored
rem     in this script.
rem
rem Output: TemporalExt.dll in this folder. All intermediate files go to build\.
rem ---------------------------------------------------------------------------
if not defined YRPP_DIR set "YRPP_DIR=%~dp0..\_tmp\gh\Phobos-YRpp"
if not exist "%YRPP_DIR%\Syringe.h" (
    echo [ERROR] Syringe.h not found in "%YRPP_DIR%".
    echo         Set YRPP_DIR to the folder that contains Syringe.h.
    exit /b 1
)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo [ERROR] vswhere.exe not found. Install Visual Studio C++ Build Tools.
    exit /b 1
)

set "VSINSTALL="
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
if not exist build mkdir build

set "SOURCES="
set "SOURCES=%SOURCES% src\Entry.cpp"
set "SOURCES=%SOURCES% src\Core\Log.cpp"
set "SOURCES=%SOURCES% src\Core\IniReader.cpp"
set "SOURCES=%SOURCES% src\Core\TechnoUtils.cpp"
set "SOURCES=%SOURCES% src\Config\DamageConfig.cpp"
set "SOURCES=%SOURCES% src\Config\DisplayConfig.cpp"
set "SOURCES=%SOURCES% src\Features\TemporalDamage\TemporalState.cpp"
set "SOURCES=%SOURCES% src\Features\TemporalDamage\TargetElimination.cpp"
set "SOURCES=%SOURCES% src\Features\TemporalDamage\ImpactSettlement.cpp"
set "SOURCES=%SOURCES% src\Features\TemporalDamage\InterruptSettlement.cpp"
set "SOURCES=%SOURCES% src\Features\TemporalDisplay\TemporalDisplay.cpp"
set "SOURCES=%SOURCES% src\Hooks\HookRegistry.cpp"

cl /nologo /LD /O2 /EHsc /std:c++20 /GS- /MT /utf-8 /MAP ^
  /Fdbuild\TemporalExt.pdb /Fo:build\ ^
  /DSYR_VER=2 /DHAS_EXCEPTIONS=0 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS ^
  /D_WIN32_WINNT=0x0601 /DNTDDI_VERSION=0x06010000 ^
  /I "%YRPP_DIR%" /I src ^
  %SOURCES% ^
  /link /OUT:TemporalExt.dll /IMPLIB:build\TemporalExt.lib /INCREMENTAL:NO ^
  /MAP:build\TemporalExt.map /PDB:build\TemporalExt.pdb
if errorlevel 1 (
    echo [ERROR] build failed.
    exit /b 1
)

rem Optional sanity check: dump the .syhks hook table with pefile if Python is present.
echo [OK] TemporalExt.dll built.
endlocal
