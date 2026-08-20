@echo off
setlocal
set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
set "ROOT=%~dp0..\.."
set "BUILD=%ROOT%\build\injector"
set "CMAKE=C:\Qt\Tools\CMake_64\bin\cmake.exe"
call "%VCVARS%" || exit /b 1
"%CMAKE%" --build "%BUILD%" --target turbometabot_injector
if errorlevel 1 exit /b 1
copy /Y "%BUILD%\output\dsp_turbometabot_injector.dll" "C:\Program Files\DAZ 3D\DAZStudio6\plugins\dsp_turbometabot_injector.dll"
if errorlevel 1 (
  echo DEPLOY FAILED - close Daz Studio
  exit /b 1
)
copy /Y "%ROOT%\injector\config\compatibilities\Compatibilities.xml" "C:\Program Files\DAZ 3D\DAZStudio6\plugins\Compatibilities.xml" >nul
copy /Y "%ROOT%\injector\config\content_types\ContentTypes.txt" "C:\Program Files\DAZ 3D\DAZStudio6\plugins\ContentTypes.txt" >nul
copy /Y "%ROOT%\injector\config\categories\Categories.txt" "C:\Program Files\DAZ 3D\DAZStudio6\plugins\Categories.txt" >nul
copy /Y "%ROOT%\injector\plugin\InjectorReview.dsa" "%USERPROFILE%\Documents\DAZ 3D\Studio\My Library\Scripts\turbometabot\InjectorReview.dsa" >nul 2>nul
copy /Y "%ROOT%\injector\config\compatibilities\Compatibilities.xml" "%USERPROFILE%\Documents\DAZ 3D\Studio\My Library\Scripts\turbometabot\Compatibilities.xml" >nul 2>nul
copy /Y "%ROOT%\injector\config\content_types\ContentTypes.txt" "%USERPROFILE%\Documents\DAZ 3D\Studio\My Library\Scripts\turbometabot\ContentTypes.txt" >nul 2>nul
copy /Y "%ROOT%\injector\config\categories\Categories.txt" "%USERPROFILE%\Documents\DAZ 3D\Studio\My Library\Scripts\turbometabot\Categories.txt" >nul 2>nul
echo PLUGIN_OK
