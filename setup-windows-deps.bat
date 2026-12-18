@echo off
setlocal EnableExtensions

rem Downloads SDL3 / SDL3_ttf VC development packages for Windows (MSVC x64).
rem Requires: curl, tar, certutil (included with Windows 10/11).
rem Run from anywhere; files are placed under the repo's deps\ directory.

set "SCRIPT_DIR=%~dp0"
set "DEPS_DIR=%SCRIPT_DIR%deps"

rem If changing a version, also update its SHA-256 value.
if "%SDL3_VERSION%"=="" set "SDL3_VERSION=3.4.22"
if "%SDL3_TTF_VERSION%"=="" set "SDL3_TTF_VERSION=3.2.2"
if "%SDL3_SHA256%"=="" set "SDL3_SHA256=8e2abf2c6a0d91593b1cc9af6da5368f916da7fc8defae1bb1921247ba30954b"
if "%SDL3_TTF_SHA256%"=="" set "SDL3_TTF_SHA256=67805c5babfc49ca0c56882dc9b8cabbcdd1e6f9edde10ddac91ddb38f3afb8c"

set "SDL3_ZIP=SDL3-devel-%SDL3_VERSION%-VC.zip"
set "SDL3_URL=https://github.com/libsdl-org/SDL/releases/download/release-%SDL3_VERSION%/%SDL3_ZIP%"
set "SDL3_TTF_ZIP=SDL3_ttf-devel-%SDL3_TTF_VERSION%-VC.zip"
set "SDL3_TTF_URL=https://github.com/libsdl-org/SDL_ttf/releases/download/release-%SDL3_TTF_VERSION%/%SDL3_TTF_ZIP%"

where certutil >nul 2>nul
if errorlevel 1 (
  echo Error: certutil is required to verify downloaded files.
  exit /b 1
)

if not exist "%DEPS_DIR%" mkdir "%DEPS_DIR%"

call :fetch "SDL3" "%SDL3_VERSION%" "%SDL3_URL%" "%DEPS_DIR%\%SDL3_ZIP%" "%DEPS_DIR%\SDL3-%SDL3_VERSION%" "%SDL3_SHA256%"
if errorlevel 1 exit /b 1

call :fetch "SDL3_ttf" "%SDL3_TTF_VERSION%" "%SDL3_TTF_URL%" "%DEPS_DIR%\%SDL3_TTF_ZIP%" "%DEPS_DIR%\SDL3_ttf-%SDL3_TTF_VERSION%" "%SDL3_TTF_SHA256%"
if errorlevel 1 exit /b 1

echo.
echo Done.
echo.
echo Configure example:
echo   cmake -S . -B build-windows-x64 -A x64 -DSDL3_DIR="deps\SDL3-%SDL3_VERSION%\cmake" -DSDL3_ttf_DIR="deps\SDL3_ttf-%SDL3_TTF_VERSION%\cmake"
echo   cmake --build build-windows-x64 --config Debug
echo.
echo Note: If the extracted layout differs, point SDL3_DIR/SDL3_ttf_DIR to the
echo directory containing SDL3Config.cmake / SDL3_ttfConfig.cmake.
exit /b 0

:fetch
set "NAME=%~1"
set "VERSION=%~2"
set "URL=%~3"
set "ZIP=%~4"
set "DEST=%~5"
set "EXPECTED_SHA256=%~6"

if exist "%DEST%\cmake" (
  echo %NAME% %VERSION% already exists: %DEST%
  exit /b 0
)

echo Downloading %NAME% %VERSION%...
curl -L --fail --retry 3 -o "%ZIP%" "%URL%"
if errorlevel 1 (
  echo Failed to download %URL%
  exit /b 1
)

set "ACTUAL_SHA256="
for /f "skip=1 tokens=1" %%H in ('certutil -hashfile "%ZIP%" SHA256 2^>nul') do if not defined ACTUAL_SHA256 set "ACTUAL_SHA256=%%H"
if /i not "%ACTUAL_SHA256%"=="%EXPECTED_SHA256%" (
  echo Error: SHA-256 verification failed for %ZIP%.
  echo Expected: %EXPECTED_SHA256%
  echo Actual:   %ACTUAL_SHA256%
  del /q "%ZIP%" >nul 2>nul
  exit /b 1
)
echo SHA-256 verified.

echo Extracting %ZIP%...
tar -xf "%ZIP%" -C "%DEPS_DIR%"
if errorlevel 1 (
  echo Failed to extract %ZIP%
  exit /b 1
)

del /q "%ZIP%" >nul 2>nul

if not exist "%DEST%\cmake" (
  echo Warning: expected cmake directory not found: %DEST%\cmake
  echo Check the extracted contents under %DEPS_DIR%.
)

echo %NAME% %VERSION% ready.
exit /b 0
