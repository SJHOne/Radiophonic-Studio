@echo off
rem Copies both plugins to your own VST3 folder. No administrator rights needed. Close Cubase first.
set "DEST=%LOCALAPPDATA%\Programs\Common\VST3"
if not "%~1"=="" set "DEST=%~1"
set "FROM=%~dp0build\full"
call :copy "RadiophonicStudio_artefacts" "Radiophonic Studio.vst3" || goto :failed
call :copy "RadiophonicStudioInstrument_artefacts" "Radiophonic Studio Instrument.vst3" || goto :failed
echo.
echo Installed in %DEST%
echo If Cubase does not list them, rescan in Studio ^> VST Plug-in Manager.
if "%~1"=="" pause
exit /b 0
:copy
if not exist "%FROM%\%~1\Release\VST3\%~2" echo %~2 has not been built yet. See README.md. & exit /b 1
robocopy "%FROM%\%~1\Release\VST3\%~2" "%DEST%\%~2" /MIR /R:1 /W:1 /NJH /NJS /NDL /NFL >nul
if errorlevel 8 echo Could not copy %~2. Is Cubase still open? & exit /b 1
echo Copied %~2
exit /b 0
:failed
if "%~1"=="" pause
exit /b 1
