@echo off
REM Build TurboMetaBot Metadata Browser plugin (Daz Studio 6 SDK).
REM Works from cmd.exe (Command Prompt). Initializes MSVC x64 automatically.

setlocal

set "ROOT=%~dp0.."
set "SDK=%ROOT%\plugin"
set "BUILD=%ROOT%\build\ds6-plugin"
set "DAZ=C:\Program Files\DAZ 3D\DAZStudio6"
set "QT=C:\Qt\6.10.3\msvc2022_64\lib\cmake\Qt6"
set "CMAKE=C:\Qt\Tools\CMake_64\bin\cmake.exe"
set "NINJA=C:\Qt\Tools\Ninja\ninja.exe"

REM --- Initialize MSVC x64 (VS 2026 uses vcvars64.bat; VS 2022 uses vcvarsamd64.bat) ---
set "VCVARS="
if exist "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" (
  set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
) else if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsamd64.bat" (
  set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsamd64.bat"
) else if exist "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsamd64.bat" (
  set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsamd64.bat"
)

if not defined VCVARS (
  echo ERROR: Could not find vcvars64.bat or vcvarsamd64.bat under Program Files\Microsoft Visual Studio
  echo Install "Desktop development with C++" or MSVC x64 build tools, then retry.
  exit /b 1
)

echo Using: %VCVARS%
call "%VCVARS%"
if errorlevel 1 (
  echo ERROR: vcvars failed.
  exit /b 1
)

where cl >nul 2>&1
if errorlevel 1 (
  echo ERROR: cl.exe not on PATH after vcvars.
  exit /b 1
)

if not exist "%NINJA%" (
  echo ERROR: ninja.exe not found at %NINJA%
  exit /b 1
)

echo.
echo === Configure (Ninja + MSVC x64) ===
if exist "%BUILD%\CMakeCache.txt" (
  echo Reusing existing build folder: %BUILD%
) else (
  echo Fresh build folder: %BUILD%
)
REM Note: -A x64 is only for "Visual Studio" generator, NOT Ninja.
"%CMAKE%" -S "%SDK%" -B "%BUILD%" -G Ninja ^
  -DCMAKE_BUILD_TYPE=RelWithDebInfo ^
  -DTCP_RELEASE_BUILD=OFF ^
  -DCMAKE_MAKE_PROGRAM="%NINJA%" ^
  -DDAZ_STUDIO_EXE_DIR="%DAZ%" ^
  -DQt6_DIR="%QT%"
if errorlevel 1 (
  echo.
  echo Configure FAILED.
  echo If you previously configured with different options, delete the build folder and retry:
  echo   rmdir /s /q "%BUILD%"
  exit /b 1
)

echo.
echo === Build turbometabot_metadata ===
"%CMAKE%" --build "%BUILD%" --target turbometabot_metadata
if errorlevel 1 (
  echo Build FAILED.
  exit /b 1
)

set "BUILT=%BUILD%\output\dsp_turbometabot_metadata.dll"
set "DEPLOY=%DAZ%\plugins\dsp_turbometabot_metadata.dll"

echo.
echo === Deploy to Daz Studio ===
if not exist "%BUILT%" (
  echo ERROR: Built DLL not found at:
  echo   %BUILT%
  exit /b 1
)

echo Built:  %BUILT%
echo Deploy: %DEPLOY%

copy /Y "%BUILT%" "%DEPLOY%" >nul
if errorlevel 1 (
  echo.
  echo DEPLOY FAILED - could not copy into Program Files.
  echo Common fixes:
  echo   1. Close Daz Studio completely ^(DLL may be locked^)
  echo   2. Run this Command Prompt as Administrator
  echo.
  echo Build succeeded; deploy manually:
  echo   copy /Y "%BUILT%" "%DEPLOY%"
  exit /b 1
)

echo Deploy OK.

set "SQLDRIVER_DST=%DAZ%\sqldrivers\qsqlpsql.dll"
if exist "%SQLDRIVER_DST%" (
  echo CMS SQL driver: qsqlpsql.dll already in Daz sqldrivers ^(no copy needed^).
) else (
  set "SQLDRIVER_SRC=C:\Qt\6.10.3\msvc2022_64\plugins\sqldrivers\qsqlpsql.dll"
  if exist "%SQLDRIVER_SRC%" (
    if not exist "%DAZ%\sqldrivers" mkdir "%DAZ%\sqldrivers"
    copy /Y "%SQLDRIVER_SRC%" "%SQLDRIVER_DST%" >nul
    if errorlevel 1 (
      echo WARNING: qsqlpsql.dll missing in Daz sqldrivers; copy failed ^(close Daz or run as Admin^).
    ) else (
      echo Deploy: qsqlpsql.dll -^> %DAZ%\sqldrivers
    )
  )
)

echo Restart Daz Studio, then run scripts\probes\plugin_gallery_probe.dsa
exit /b 0
