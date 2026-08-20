@echo off
REM Build TurboMetaBot Injector (standalone app + optional Daz review plugin).
REM Works from cmd.exe. Initializes MSVC x64 automatically.

setlocal EnableDelayedExpansion

set "ROOT=%~dp0..\.."
set "SRC=%ROOT%\injector"
set "BUILD=%ROOT%\build\injector"
set "DAZ=C:\Program Files\DAZ 3D\DAZStudio6"
set "QT=C:\Qt\6.10.3\msvc2022_64\lib\cmake\Qt6"
set "QT_BIN=C:\Qt\6.10.3\msvc2022_64\bin"
set "CMAKE=C:\Qt\Tools\CMake_64\bin\cmake.exe"
set "NINJA=C:\Qt\Tools\Ninja\ninja.exe"
set "SCRIPT_DEPLOY=%USERPROFILE%\Documents\DAZ 3D\Studio\My Library\Scripts\turbometabot"
set "APP_EXE=%BUILD%\output\TurboMetaBotInjector.exe"

REM Optional: pass "app" to skip the Daz plugin (no SDK / no deploy).
set "MODE=%~1"
if /I "%MODE%"=="app" (
  set "PLUGIN_FLAG=-DTMBI_BUILD_PLUGIN=OFF"
) else (
  set "PLUGIN_FLAG=-DTMBI_BUILD_PLUGIN=ON"
)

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
echo === Configure Injector (Ninja + MSVC x64) ===
"%CMAKE%" -S "%SRC%" -B "%BUILD%" -G Ninja ^
  -DCMAKE_BUILD_TYPE=RelWithDebInfo ^
  -DCMAKE_MAKE_PROGRAM="%NINJA%" ^
  -DDAZ_STUDIO_EXE_DIR="%DAZ%" ^
  -DQt6_DIR="%QT%" ^
  %PLUGIN_FLAG%
if errorlevel 1 (
  echo.
  echo Configure FAILED.
  echo If options changed, delete the build folder and retry:
  echo   rmdir /s /q "%BUILD%"
  exit /b 1
)

echo.
echo === Build tmbi_app ===
"%CMAKE%" --build "%BUILD%" --target tmbi_app
if errorlevel 1 (
  echo Build FAILED ^(app^).
  exit /b 1
)

echo.
echo === windeployqt ^(Qt runtime next to the exe^) ===
if not exist "%QT_BIN%\windeployqt.exe" (
  echo ERROR: windeployqt.exe not found at %QT_BIN%
  exit /b 1
)
"%QT_BIN%\windeployqt.exe" --release --no-translations --no-compiler-runtime "%APP_EXE%"
if errorlevel 1 (
  echo WARNING: windeployqt reported an error — app may still miss Qt DLLs.
) else (
  echo Deploy OK: Qt runtime beside %APP_EXE%
)

set "PLUGIN_BUILT=0"
if /I not "%MODE%"=="app" (
  findstr /C:"turbometabot_injector" "%BUILD%\build.ninja" >nul 2>&1
  if errorlevel 1 (
    echo.
    echo Plugin skipped — Daz SDK not found under reference\ ^(see reference\README.md^).
  ) else (
    echo.
    echo === Build turbometabot_injector plugin ===
    "%CMAKE%" --build "%BUILD%" --target turbometabot_injector
    if errorlevel 1 (
      echo Build FAILED ^(plugin^).
      exit /b 1
    )

    set "BUILT=%BUILD%\output\dsp_turbometabot_injector.dll"
    set "DEPLOY=%DAZ%\plugins\dsp_turbometabot_injector.dll"
    echo.
    echo === Deploy plugin to Daz Studio ===
    if not exist "!BUILT!" (
      echo ERROR: Built DLL not found at !BUILT!
      exit /b 1
    )
    copy /Y "!BUILT!" "!DEPLOY!" >nul
    if errorlevel 1 (
      echo DEPLOY FAILED - close Daz Studio or run as Administrator.
      echo Build succeeded; deploy manually:
      echo   copy /Y "!BUILT!" "!DEPLOY!"
    ) else (
      echo Deploy OK: !DEPLOY!
      set "PLUGIN_BUILT=1"
      copy /Y "%SRC%\config\compatibilities\Compatibilities.xml" "%DAZ%\plugins\Compatibilities.xml" >nul
      if errorlevel 1 (
        echo WARNING: could not copy Compatibilities.xml beside plugin
      ) else (
        echo Deploy OK: %DAZ%\plugins\Compatibilities.xml
      )
      copy /Y "%SRC%\config\content_types\ContentTypes.txt" "%DAZ%\plugins\ContentTypes.txt" >nul
      if errorlevel 1 (
        echo WARNING: could not copy ContentTypes.txt beside plugin
      ) else (
        echo Deploy OK: %DAZ%\plugins\ContentTypes.txt
      )
      copy /Y "%SRC%\config\categories\Categories.txt" "%DAZ%\plugins\Categories.txt" >nul
      if errorlevel 1 (
        echo WARNING: could not copy Categories.txt beside plugin
      ) else (
        echo Deploy OK: %DAZ%\plugins\Categories.txt
      )
    )
  )
)

echo.
echo === Deploy inference rule pack beside exe ===
set "PACK_SRC=%SRC%\config\inference"
set "PACK_DST=%BUILD%\output\config\inference"
if not exist "%PACK_DST%" mkdir "%PACK_DST%"
robocopy "%PACK_SRC%" "%PACK_DST%" /E /NFL /NDL /NJH /NJS /nc /ns /np >nul
if errorlevel 8 (
  echo WARNING: could not copy rule pack from:
  echo   %PACK_SRC%
  echo to:
  echo   %PACK_DST%
) else (
  echo Deploy OK: %PACK_DST%
)

echo.
echo === Deploy vendor catalog beside exe ===
if not exist "%BUILD%\output\config" mkdir "%BUILD%\output\config"
copy /Y "%SRC%\config\vendors.yaml" "%BUILD%\output\config\vendors.yaml" >nul
if errorlevel 1 (
  echo WARNING: could not copy vendors.yaml
) else (
  echo Deploy OK: %BUILD%\output\config\vendors.yaml
)

echo.
echo App: %APP_EXE%

echo.
echo === Deploy launcher script to My Library ===
if not exist "%SCRIPT_DEPLOY%" mkdir "%SCRIPT_DEPLOY%"
copy /Y "%SRC%\plugin\InjectorReview.dsa" "%SCRIPT_DEPLOY%\InjectorReview.dsa" >nul
if errorlevel 1 (
  echo WARNING: could not copy InjectorReview.dsa to:
  echo   %SCRIPT_DEPLOY%
) else (
  echo Deploy OK: %SCRIPT_DEPLOY%\InjectorReview.dsa
)
copy /Y "%SRC%\config\compatibilities\Compatibilities.xml" "%SCRIPT_DEPLOY%\Compatibilities.xml" >nul
if errorlevel 1 (
  echo WARNING: could not copy Compatibilities.xml to Scripts\turbometabot
) else (
  echo Deploy OK: %SCRIPT_DEPLOY%\Compatibilities.xml
)
copy /Y "%SRC%\config\content_types\ContentTypes.txt" "%SCRIPT_DEPLOY%\ContentTypes.txt" >nul
if errorlevel 1 (
  echo WARNING: could not copy ContentTypes.txt to Scripts\turbometabot
) else (
  echo Deploy OK: %SCRIPT_DEPLOY%\ContentTypes.txt
)
copy /Y "%SRC%\config\categories\Categories.txt" "%SCRIPT_DEPLOY%\Categories.txt" >nul
if errorlevel 1 (
  echo WARNING: could not copy Categories.txt to Scripts\turbometabot
) else (
  echo Deploy OK: %SCRIPT_DEPLOY%\Categories.txt
)

echo Done.
exit /b 0
