@echo off
setlocal EnableExtensions EnableDelayedExpansion
set "ROOT=%~dp0"
pushd "%ROOT%"
if errorlevel 1 (
  echo [build] cannot enter "%ROOT%"
  exit /b 1
)

rem ============================================================================
rem  Usage:
rem    build.bat                dev build, both x64 and x86 (version 0.0.0.0)
rem    build.bat x64            dev build, x64 only
rem    build.bat x86            dev build, x86 only
rem    build.bat release        release build, both archs (uses existing version.h)
rem    build.bat x64 release    release build, x64 only
rem    build.bat x86 release    release build, x86 only
rem
rem  Outputs: DonroMouseClicker-x64.exe / DonroMouseClicker-x86.exe
rem  Each arch is compiled in a child cmd with its own vcvars environment.
rem ============================================================================

rem ---- internal child entry: "build.bat __arch <x64|x86>" ----
if /i "%~1"=="__arch" goto :build_one

rem ---- parse args ----
set "ARCH=all"
set "MODE=dev"
for %%a in (%*) do (
  if /i "%%~a"=="release" set "MODE=release"
  if /i "%%~a"=="x64"     set "ARCH=x64"
  if /i "%%~a"=="x86"     set "ARCH=x86"
  if /i "%%~a"=="all"     set "ARCH=all"
)

rem ---- version header (generated, never committed) ----
rem   dev     -> version 0.0.0.0 (regenerated on every local build)
rem   release -> version.h must already be generated from the release tag
if /i not "!MODE!"=="release" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%scripts\gen-version.ps1" -Dev
  if errorlevel 1 (
    echo [build] failed to generate version.h.
    popd & exit /b 1
  )
)
if not exist "version.h" (
  echo [build] version.h missing - run scripts\gen-version.ps1 -Tag ^<tag^> first.
  popd & exit /b 1
)

rem ---- dispatch per architecture ----
set "FAILED="
if /i "!ARCH!"=="all" (
  call :run_one x64
  if errorlevel 1 set "FAILED=1"
  call :run_one x86
  if errorlevel 1 set "FAILED=1"
) else (
  call :run_one !ARCH!
  if errorlevel 1 set "FAILED=1"
)
if defined FAILED (
  echo [build] FAILED
  popd & exit /b 1
)
popd
exit /b 0

:run_one
cmd /c ""%~f0" __arch %1"
exit /b %errorlevel%

rem ============================================================================
rem  Build one architecture in this (child) process
rem ============================================================================
:build_one
set "TARGET=%~2"
if /i not "!TARGET!"=="x64" if /i not "!TARGET!"=="x86" (
  echo [build] unknown architecture "!TARGET!" ^(expected x64 or x86^).
  popd & exit /b 1
)
if /i "!TARGET!"=="x64" (
  set "VCVARS_FILE=vcvars64.bat"
  set "OUT=DonroMouseClicker-x64.exe"
) else (
  set "VCVARS_FILE=vcvars32.bat"
  set "OUT=DonroMouseClicker-x86.exe"
)
if not exist "version.h" (
  echo [build] version.h missing.
  popd & exit /b 1
)

rem ---- locate vcvars64.bat / vcvars32.bat ----
rem  NOTE: variables set inside a ( ... ) block must be read with !VAR!,
rem        otherwise cmd expands %VAR% at parse time while it is still empty.
set "VCVARS="
set "VSWHERE=!ProgramFiles(x86)!\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "!VSWHERE!" (
  set "VS_TMP=%TEMP%\donro_vspath_!TARGET!.txt"
  "!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath > "!VS_TMP!" 2>nul
  for /f "usebackq delims=" %%i in ("!VS_TMP!") do (
    if not defined VCVARS if exist "%%i\VC\Auxiliary\Build\!VCVARS_FILE!" set "VCVARS=%%i\VC\Auxiliary\Build\!VCVARS_FILE!"
  )
  del /q "!VS_TMP!" >nul 2>nul
)
if not defined VCVARS (
  for %%p in (
    "!ProgramFiles!\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles!\Microsoft Visual Studio\18\Professional\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles!\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles!\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles(x86)!\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles!\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles!\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles!\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles!\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles(x86)!\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\!VCVARS_FILE!"
    "!ProgramFiles(x86)!\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\!VCVARS_FILE!"
  ) do (
    if not defined VCVARS if exist "%%~p" set "VCVARS=%%~p"
  )
)
if not defined VCVARS (
  echo [build] !VCVARS_FILE! not found. Install Visual Studio Build Tools with the C++ workload.
  popd & exit /b 1
)
call "!VCVARS!" >nul
if errorlevel 1 (
  echo [build] failed to initialize MSVC environment: "!VCVARS!"
  popd & exit /b 1
)

rem ---- compile ----
rc /nologo /fo resource.res resource.rc
if errorlevel 1 (
  echo [build] rc failed ^(!TARGET!^).
  popd & exit /b 1
)

cl /nologo /O1 /MT /utf-8 /EHsc /DUNICODE /D_UNICODE main.cpp resource.res /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib advapi32.lib winmm.lib /OUT:!OUT!
if errorlevel 1 (
  echo [build] cl failed ^(!TARGET!^).
  del /q main.obj resource.res >nul 2>nul
  popd & exit /b 1
)

del /q main.obj resource.res >nul 2>nul
for %%f in (!OUT!) do echo [build] OK: %%~ff  %%~zf bytes  [!TARGET!]
popd
exit /b 0
