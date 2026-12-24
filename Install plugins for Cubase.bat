@echo off
rem Copies both plugins to your own VST3 folder. No administrator rights needed.
rem Waits for Cubase to be closed, and copies nothing until both plugins can be replaced.
rem A folder given as an argument is used instead, without waiting; the tests use this.
set "DEST=%LOCALAPPDATA%\Programs\Common\VST3"
if not "%~1"=="" set "DEST=%~1"
set "FROM=%~dp0build\full"
:check
set "BUSY="
if not "%~1"=="" goto :files
"%SystemRoot%\System32\tasklist.exe" /NH /FI "IMAGENAME eq Cubase*" 2>nul | "%SystemRoot%\System32\find.exe" /I "Cubase" >nul
if not errorlevel 1 set "BUSY=Cubase is still running."
:files
if not defined BUSY call :free "Radiophonic Studio.vst3" || set "BUSY=Another program is using the plugin Radiophonic Studio."
if not defined BUSY call :free "Radiophonic Studio Instrument.vst3" || set "BUSY=Another program is using the plugin Radiophonic Studio Instrument."
if not defined BUSY goto :install
echo.
echo %BUSY% Nothing has been copied yet.
if not "%~1"=="" exit /b 1
echo Save your work and close it. If its window has already gone, look for it in Task Manager.
echo Then press a key here to try again, or close this window to give up.
pause >nul
goto :check
:install
call :copy "RadiophonicStudio_artefacts" "Radiophonic Studio.vst3" || goto :failed
call :copy "RadiophonicStudioInstrument_artefacts" "Radiophonic Studio Instrument.vst3" || goto :failed
echo.
echo Installed in %DEST%
echo If Cubase does not list them, rescan in Studio ^> VST Plug-in Manager.
if "%~1"=="" pause
exit /b 0
:free
rem Opens the installed plugin for writing, without changing it. This fails while a program has it loaded.
if not exist "%DEST%\%~1\Contents\x86_64-win\%~1" exit /b 0
(>>"%DEST%\%~1\Contents\x86_64-win\%~1" (call )) 2>nul && exit /b 0
exit /b 1
:copy
if not exist "%FROM%\%~1\Release\VST3\%~2" echo %~2 has not been built yet. See README.md. & exit /b 1
robocopy "%FROM%\%~1\Release\VST3\%~2" "%DEST%\%~2" /MIR /R:1 /W:1 /NJH /NJS /NDL /NFL >nul
if errorlevel 8 echo Could not copy %~2. Is a program still using it? & exit /b 1
echo Copied %~2
exit /b 0
:failed
if "%~1"=="" pause
exit /b 1
