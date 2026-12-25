@echo off
rem Builds the app and plugins, then the installer, in build\full\installer. Close the app first.
rem Needs Inno Setup 6, from jrsoftware.org: installed as usual, or unpacked in tools\inno.
setlocal
cd /d "%~dp0.."
set "CMAKE=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set "CMAKE=cmake"
set "ISCC=%CD%\tools\inno\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" echo Inno Setup 6 was not found. & goto :failed
"%CMAKE%" -S . -B build/full || goto :failed
"%CMAKE%" --build build/full --config Release --parallel --target RadiophonicStudioApp RadiophonicStudio_VST3 RadiophonicStudioInstrument_VST3 || goto :failed
"%ISCC%" /Qp "installer\Radiophonic Studio.iss" || goto :failed
echo.
echo The installer is in %CD%\build\full\installer
if "%~1"=="" pause
exit /b 0
:failed
echo The installer has not been made.
if "%~1"=="" pause
exit /b 1
