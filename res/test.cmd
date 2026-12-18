@echo off
setlocal

set "RES=%~dp0"
for %%I in ("%RES%..") do set "INI=%%~fI"

pushd "%INI%" >nul || exit /b 1

cmake --list-presets=all | findstr /C:"windows" >nul
if errorlevel 1 (
  echo windows workflow preset not available >&2
  popd
  exit /b 1
)

cmake --workflow windows
if errorlevel 1 goto fail

cmake --install "build\windows"
if errorlevel 1 goto fail

cmake -B "build\windows\import" --preset windows -DINI_IMPORT_TEST=ON
if errorlevel 1 goto fail

cmake --build "build\windows\import"
if errorlevel 1 goto fail

if not exist "build\windows\ini-format.exe" (
  echo ini-format.exe not found >&2
  goto fail
)

"build\windows\ini-format.exe" "res\test.ini"
if errorlevel 1 goto fail

popd
exit /b 0

:fail
popd
exit /b 1
