@echo off
setlocal EnableExtensions EnableDelayedExpansion
set "ROOT=%~dp0"
pushd "%ROOT%"
if errorlevel 1 (
  echo [build] cannot enter "%ROOT%"
  exit /b 1
)

rem ---- locate vcvars64.bat ----
rem  NOTE: variables set inside a ( ... ) block must be read with !VAR!,
rem        otherwise cmd expands %VAR% at parse time while it is still empty.
set "VCVARS="
set "VSWHERE=!ProgramFiles(x86)!\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "!VSWHERE!" (
  set "VS_TMP=%TEMP%\donro_vspath.txt"
  "!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath > "!VS_TMP!" 2>nul
  for /f "usebackq delims=" %%i in ("!VS_TMP!") do (
    if not defined VCVARS if exist "%%i\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
  )
  del /q "!VS_TMP!" >nul 2>nul
)
if not defined VCVARS (
  for %%p in (
    "!ProgramFiles!\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles!\Microsoft Visual Studio\18\Professional\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles!\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles!\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles(x86)!\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles!\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles!\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles!\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles!\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles(x86)!\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    "!ProgramFiles(x86)!\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
  ) do (
    if not defined VCVARS if exist "%%~p" set "VCVARS=%%~p"
  )
)
if not defined VCVARS (
  echo [build] vcvars64.bat not found. Install Visual Studio Build Tools with the C++ workload.
  popd & exit /b 1
)
call "!VCVARS!" >nul
if errorlevel 1 (
  echo [build] failed to initialize MSVC environment: "!VCVARS!"
  popd & exit /b 1
)

rem ---- version header (generated, never committed) ----
rem   build.bat            -> dev build (version 0.0.0.0)
rem   build.bat release    -> use version.h already generated from a release tag
if /i not "%~1"=="release" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%scripts\gen-version.ps1" -Dev
  if errorlevel 1 (
    echo [build] failed to generate version.h.
    popd & exit /b 1
  )
)
if not exist "version.h" (
  echo [build] version.h missing - run scripts\gen-version.ps1 first.
  popd & exit /b 1
)

rem ---- compile ----
rc /nologo /fo resource.res resource.rc
if errorlevel 1 (
  echo [build] rc failed.
  popd & exit /b 1
)

cl /nologo /O1 /MT /utf-8 /EHsc /DUNICODE /D_UNICODE main.cpp resource.res /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib advapi32.lib winmm.lib /OUT:DonroMouseClicker.exe
if errorlevel 1 (
  echo [build] cl failed.
  popd & exit /b 1
)

del /q main.obj resource.res >nul 2>nul
for %%f in (DonroMouseClicker.exe) do echo [build] OK: %%~ff  %%~zf bytes
popd
endlocal
