@echo off
rem ============================================================================
rem  Local release helper (bat): compute today's version -> build -> tag -> push
rem
rem    version format : vYY.M.D.N   (e.g. v26.12.26.0, first release of the day = .0)
rem    N is computed automatically from the tags already in this repository.
rem    Smoke build compiles both x64 and x86; pushing the tag makes GitHub
rem    Actions build both exes and create the Release with both attachments.
rem
rem  Usage: release.bat        (working tree must be clean and committed)
rem ============================================================================
setlocal EnableExtensions
set "ROOT=%~dp0"
pushd "%ROOT%"

rem ---- 1) must be inside a git repo with a clean working tree ----
git rev-parse --is-inside-work-tree >nul 2>nul
if errorlevel 1 (
  echo [release] not inside a git repository.
  popd & exit /b 1
)
set "DIRTY="
for /f "delims=" %%s in ('git status --porcelain') do set "DIRTY=1"
if defined DIRTY (
  echo [release] working tree is not clean - commit your changes first.
  popd & exit /b 1
)

rem ---- 2) compute next version for today: vYY.M.D.N ----
set "VER="
for /f "usebackq delims=" %%v in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%scripts\next-version.ps1"`) do set "VER=%%v"
if not defined VER (
  echo [release] failed to compute version.
  popd & exit /b 1
)
echo [release] version: %VER%

rem ---- 3) generate release version.h and compile locally as a smoke test ----
powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%scripts\gen-version.ps1" -Tag "%VER%"
if errorlevel 1 (
  echo [release] gen-version failed.
  popd & exit /b 1
)
call "%ROOT%build.bat" release
if errorlevel 1 (
  echo [release] build failed - tag not created.
  popd & exit /b 1
)

rem ---- 4) tag + push; GitHub Actions builds and publishes the Release ----
git tag -a "%VER%" -m "Release %VER%"
if errorlevel 1 (
  echo [release] git tag failed.
  popd & exit /b 1
)
git push origin "%VER%"
if errorlevel 1 (
  echo [release] git push tag failed.
  popd & exit /b 1
)
echo [release] %VER% pushed - GitHub Actions will build and publish the Release.
popd
endlocal
