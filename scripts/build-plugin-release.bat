@echo off

REM Build TurboMetaBot Metadata Browser — RELEASE (product UI).

REM Close Daz Studio before deploy. Run as Administrator if copy to Program Files fails.



setlocal EnableDelayedExpansion



set "ROOT=%~dp0.."

set "SDK=%ROOT%\plugin"

set "BUILD=%ROOT%\build\ds6-plugin-release"

set "DAZ=C:\Program Files\DAZ 3D\DAZStudio6"

set "QT=C:\Qt\6.10.3\msvc2022_64\lib\cmake\Qt6"

set "CMAKE=C:\Qt\Tools\CMake_64\bin\cmake.exe"

set "NINJA=C:\Qt\Tools\Ninja\ninja.exe"

set "RELEASE_DIR=%ROOT%\releases\v1.0.5.1"



set "VCVARS="

if exist "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" (

  set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"

) else if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsamd64.bat" (

  set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsamd64.bat"

) else if exist "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsamd64.bat" (

  set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsamd64.bat"

)



if not defined VCVARS (

  echo ERROR: Could not find vcvars64.bat or vcvarsamd64.bat

  exit /b 1

)



echo Using: %VCVARS%

call "%VCVARS%"

if errorlevel 1 exit /b 1



echo.

echo === Configure (Release + TCP_RELEASE_BUILD=ON) ===

"%CMAKE%" -S "%SDK%" -B "%BUILD%" -G Ninja ^

  -DCMAKE_BUILD_TYPE=Release ^

  -DTCP_RELEASE_BUILD=ON ^

  -DCMAKE_MAKE_PROGRAM="%NINJA%" ^

  -DDAZ_STUDIO_EXE_DIR="%DAZ%" ^

  -DQt6_DIR="%QT%"

if errorlevel 1 exit /b 1



echo.

echo === Build turbometabot_metadata (Release) ===

"%CMAKE%" --build "%BUILD%" --target turbometabot_metadata

if errorlevel 1 exit /b 1



set "BUILT=%BUILD%\output\dsp_turbometabot_metadata.dll"

set "DEPLOY=%DAZ%\plugins\dsp_turbometabot_metadata.dll"



if not exist "%BUILT%" (

  echo ERROR: Built DLL not found at %BUILT%

  exit /b 1

)



echo.

echo === Stage release package ===

if not exist "%RELEASE_DIR%" mkdir "%RELEASE_DIR%"

copy /Y "%BUILT%" "%RELEASE_DIR%\dsp_turbometabot_metadata.dll" >nul

if errorlevel 1 exit /b 1

copy /Y "%ROOT%\scripts\phase2\TurboMetaBot.dsa" "%RELEASE_DIR%\TurboMetaBot.dsa" >nul

copy /Y "%ROOT%\scripts\phase2\figure_filter_list.json" "%RELEASE_DIR%\figure_filter_list.json" >nul

copy /Y "%ROOT%\resources\TurboMetaBot.png" "%RELEASE_DIR%\TurboMetaBot.png" >nul

copy /Y "%ROOT%\resources\TurboMetaBot.tip.png" "%RELEASE_DIR%\TurboMetaBot.tip.png" >nul

copy /Y "%ROOT%\resources\TurboMetaBot.png" "%ROOT%\scripts\phase2\TurboMetaBot.png" >nul

copy /Y "%ROOT%\resources\TurboMetaBot.tip.png" "%ROOT%\scripts\phase2\TurboMetaBot.tip.png" >nul



echo Staged: %RELEASE_DIR%\dsp_turbometabot_metadata.dll



echo.

echo === Deploy to Daz Studio (plugins) ===

set "DLL_DEPLOY_OK=1"

copy /Y "%BUILT%" "%DEPLOY%" >nul

if errorlevel 1 (

  set "DLL_DEPLOY_OK=0"

  echo DEPLOY FAILED - close Daz Studio or run as Administrator.

  echo Release DLL is still in: %RELEASE_DIR%

) else (

  echo Deploy OK: %DEPLOY%

)



echo.

echo === Deploy launcher scripts (My Library) ===

set "MYLIB=%USERPROFILE%\Documents\DAZ 3D\Studio\My Library\Scripts"

set "LAUNCHER_SRC=%ROOT%\scripts\phase2"

set "DEPLOY_SCRIPT_ERR=0"

for %%D in (turbometabot turbocontent) do (

  set "DEST=!MYLIB!\%%D"

  if not exist "!DEST!" mkdir "!DEST!"

  copy /Y "%LAUNCHER_SRC%\TurboMetaBot.dsa" "!DEST!\TurboMetaBot.dsa" >nul

  if exist "!DEST!\pose_browser.dsa" del /Q "!DEST!\pose_browser.dsa"

  if errorlevel 1 set "DEPLOY_SCRIPT_ERR=1"

  copy /Y "%LAUNCHER_SRC%\figure_filter_list.json" "!DEST!\figure_filter_list.json" >nul

  if errorlevel 1 set "DEPLOY_SCRIPT_ERR=1"

  copy /Y "%LAUNCHER_SRC%\TurboMetaBot.png" "!DEST!\TurboMetaBot.png" >nul

  if errorlevel 1 set "DEPLOY_SCRIPT_ERR=1"

  copy /Y "%LAUNCHER_SRC%\TurboMetaBot.tip.png" "!DEST!\TurboMetaBot.tip.png" >nul

  if errorlevel 1 set "DEPLOY_SCRIPT_ERR=1"

  echo Scripts: !DEST!

)

if "%DEPLOY_SCRIPT_ERR%"=="1" (

  echo WARN: One or more script copies failed.

)



echo.

echo TurboMetaBot Metadata Browser v1.0.5.1 - see getPluginApiRevision() after restart.

echo Launch: My Library / Scripts / turbometabot / TurboMetaBot.dsa

if "%DLL_DEPLOY_OK%"=="0" exit /b 1

exit /b 0

